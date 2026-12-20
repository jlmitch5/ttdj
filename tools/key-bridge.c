// XDJ-XZ observation relay for a private DJ link.
#include "djlink.h"
#include "deck-relay.h"
#include "key-relay.h"
#include "master-relay.h"
#include <arpa/inet.h>
#include <net/if.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

unsigned bench_interface;
static int udp;
static int preview;
static volatile sig_atomic_t stopping;

static void stop(int signum)
{
    (void)signum;
    stopping = 1;
}

typedef struct {
    uint32_t id, generation;
    uint8_t source, slot, type, key;
    uint64_t retry, last_seen;
} deck;

static struct {
    deck pending;
    uint32_t active, completed;
    uint8_t key;
    bool queued;
} key_jobs[2];
static pthread_mutex_t key_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t key_work = PTHREAD_COND_INITIALIZER;
static bool key_stop;

static int matches(const deck *d, const djl_cdj_status *s)
{
    return d->id == s->rekordbox_id && d->source == s->track_device &&
           d->slot == s->track_slot && d->type == s->track_type;
}

static void publish(unsigned player, const deck *d, uint32_t speed, uint8_t mt)
{
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(49153),
                             .sin_addr.s_addr = INADDR_BROADCAST};
    uint8_t data[20];
    encode_key(data,player,d->key,mt,d->id,speed);
    if (preview) {
        if (d->key < 24) {
            printf("P%u packet ",player);
            for (size_t i=0; i<sizeof data; ++i) printf("%02x",data[i]);
            puts("");
        }
        return;
    }
    if (sendto(udp,data,sizeof data,0,(struct sockaddr *)&to,sizeof to) != sizeof data) {
        perror("key send");
        exit(1);
    }
}

static bool publish_master(const djl_cdj_status *s, uint32_t sequence)
{
    mon_master status = {.player=s->number, .sequence=sequence,
        .handoff=s->master_handoff != 0 && s->master_handoff != 0xff};
    if (!s->master && s->master_meaningful == 0) status.role = MON_MASTER_OTHER;
    if (s->master) status.role = s->master_meaningful == 1 && s->playing
        ? MON_MASTER_READY : MON_MASTER_NO_GRID;
    uint8_t data[TTDJ_MASTER_BYTES];
    encode_master(data, &status);
    struct sockaddr_in to = {.sin_family=AF_INET, .sin_port=htons(TTDJ_MASTER_PORT),
                             .sin_addr.s_addr=INADDR_BROADCAST};
    if (sendto(udp,data,sizeof data,0,(struct sockaddr *)&to,sizeof to) == sizeof data)
        return true;
    perror("master relay send");
    return false;
}

static uint8_t lookup(djl_context *ctx, const deck *d)
{
    djl_device_info source;
    if (djl_device_by_number(ctx,d->source,&source) != DJL_OK ||
        strncmp(source.name,"XDJ-XZ",6)) return KEY_UNKNOWN;
    djl_db *db = NULL;
    if (djl_db_open(ctx,d->source,&db) != DJL_OK) return KEY_UNKNOWN;
    djl_track_info info = {0};
    djl_err result = djl_db_track_metadata(db,d->slot,d->type,d->id,&info);
    djl_db_close(db);
    return result == DJL_OK ? key_parse(info.key) : KEY_UNKNOWN;
}

static void *key_worker(void *arg)
{
    djl_context *ctx = arg;
    unsigned next = 0;
    pthread_mutex_lock(&key_lock);
    while (!key_stop) {
        unsigned i = key_jobs[next].queued ? next : next ^ 1;
        if (!key_jobs[i].queued) {
            pthread_cond_wait(&key_work, &key_lock);
            continue;
        }
        deck request = key_jobs[i].pending;
        key_jobs[i].queued = false;
        key_jobs[i].active = request.generation;
        next = i ^ 1;
        pthread_mutex_unlock(&key_lock);
        uint8_t key = lookup(ctx, &request);
        pthread_mutex_lock(&key_lock);
        key_jobs[i].active = 0;
        key_jobs[i].completed = request.generation;
        key_jobs[i].key = key;
    }
    pthread_mutex_unlock(&key_lock);
    return NULL;
}

static void update_deck(deck *d, const djl_cdj_status *s, uint64_t at)
{
    unsigned i = s->number - 1;
    bool loaded = s->rekordbox_id && s->track_device >= 1 && s->track_device <= 2 &&
        s->track_slot && s->track_type && s->play_state1 != DJL_PLAY1_NO_TRACK;
    if (!d->last_seen || at - d->last_seen >= 750 || (loaded ? !matches(d, s) : d->id != 0)) {
        *d = (deck){.id=loaded ? s->rekordbox_id : 0,
            .source=loaded ? s->track_device : 0, .slot=loaded ? s->track_slot : 0,
            .type=loaded ? s->track_type : 0, .key=KEY_UNKNOWN, .generation=d->generation + 1};
    }
    d->last_seen = at;
    pthread_mutex_lock(&key_lock);
    if (key_jobs[i].queued && key_jobs[i].pending.generation != d->generation)
        key_jobs[i].queued = false;
    if (d->id && key_jobs[i].completed == d->generation) {
        d->key = key_jobs[i].key;
        key_jobs[i].completed = 0;
    }
    if (d->id && d->type == DJL_TRACK_REKORDBOX && d->key == KEY_UNKNOWN &&
        at >= d->retry && !key_jobs[i].queued && key_jobs[i].active != d->generation) {
        d->retry = at + 5000;
        key_jobs[i].pending = *d;
        key_jobs[i].queued = true;
        pthread_cond_signal(&key_work);
    }
    pthread_mutex_unlock(&key_lock);
}

static mon_deck_report deck_report(const djl_cdj_status *s, const deck *d, uint32_t sequence)
{
    uint8_t transport = s->playing ? MON_PLAY : MON_UNKNOWN;
    switch (s->play_state1) {
    case DJL_PLAY1_NO_TRACK: transport = MON_UNLOAD; break;
    case DJL_PLAY1_PLAYING:
    case DJL_PLAY1_CUE_PLAY: transport = MON_PLAY; break;
    case DJL_PLAY1_LOOPING: transport = MON_LOOPING; break;
    case DJL_PLAY1_PAUSED: transport = MON_PAUSE; break;
    case DJL_PLAY1_PAUSED_CUE: transport = MON_CUE; break;
    case DJL_PLAY1_ENDED: transport = MON_END; break;
    }
    return (mon_deck_report){.player=s->number, .transport=transport, .key=d->key,
        .identity={.track=d->id, .source=d->source, .slot=d->slot, .type=d->type},
        .speed=s->pitch1 <= 0x200000u ? s->pitch1 : 0, .sequence=sequence,
        .mt=s->has_extended && s->packet_len > 0x158 && s->master_tempo <= 1
            ? s->master_tempo : KEY_UNKNOWN};
}

static bool publish_deck(const mon_deck_report *s)
{
    struct sockaddr_in to = {.sin_family=AF_INET, .sin_port=htons(TTDJ_DECK_PORT),
                             .sin_addr.s_addr=INADDR_BROADCAST};
    uint8_t data[TTDJ_DECK_BYTES];
    encode_deck(data, s);
    if (sendto(udp, data, sizeof data, 0, (struct sockaddr *)&to, sizeof to) == sizeof data)
        return true;
    perror("deck relay send");
    return false;
}

int main(int argc, char **argv)
{
    preview = argc == 3 && !strcmp(argv[1],"--query");
    bool monitor = argc == 3 && !strcmp(argv[1],"--monitor");
    bool master = monitor || (argc == 3 && !strcmp(argv[1],"--master"));
    if (argc != 3 || (!master && !preview && strcmp(argv[1],"--relay")) ||
        !(bench_interface = if_nametoindex(argv[2]))) {
        fprintf(stderr,"usage: key-bridge --query|--relay|--master|--monitor <isolated XZ interface>\n");
        return 2;
    }
    int one=1;
    udp = socket(AF_INET,SOCK_DGRAM,0);
    if (udp < 0 || setsockopt(udp,IPPROTO_IP,IP_BOUND_IF,&bench_interface,sizeof bench_interface) ||
        setsockopt(udp,SOL_SOCKET,SO_BROADCAST,&one,sizeof one)) {
        perror("key socket");
        return 2;
    }
    djl_config cfg;
    djl_config_defaults(&cfg);
    cfg.device_name = master ? "TTDJ master relay" : "TTDJ key relay";
    cfg.interface_name = argv[2];
    cfg.preferred_number = 3;
    cfg.auto_metadata = cfg.allow_media_access = cfg.send_status = false;
    djl_context *ctx = NULL;
    if (djl_context_create(&cfg,&ctx) != DJL_OK) return 2;
    uint64_t start = djl_now_ms();
    if (djl_context_start(ctx) != DJL_OK) {
        djl_context_destroy(ctx);
        return 2;
    }
    pthread_t worker;
    if (monitor && pthread_create(&worker, NULL, key_worker, ctx)) {
        djl_context_destroy(ctx);
        return 2;
    }
    if (master) {
        signal(SIGINT, stop);
        signal(SIGTERM, stop);
    }
    deck decks[3] = {0};
    unsigned sent = 0, reports = 0, seen = 0, changed = 0;
    while (!stopping && (master || djl_now_ms() - start < (preview ? 25000 : 60000))) {
        djl_event events[32];
        int n = djl_poll(ctx,events,32,200);
        if (n < 0) break;
        for (int i=0; i<n; ++i) {
            if (events[i].kind != DJL_EV_CDJ_STATUS) continue;
            const djl_cdj_status *s = &events[i].u.cdj_status;
            unsigned p = s->number;
            if (p<1 || p>2 || strncmp(s->name,"XDJ-XZ",6)) continue;
            if (!(seen & (1u<<p))) {
                printf("Saw P%u status, source %u slot %u type %u ID %u\n",
                       p,s->track_device,s->track_slot,s->track_type,s->rekordbox_id);
                seen |= 1u<<p;
            }
            if (!djl_is_online(ctx) || djl_own_number(ctx)<3 || djl_own_number(ctx)>4) continue;
            uint64_t now = djl_now_ms();
            uint64_t sampled = start + events[i].time_ms;
            if (now > sampled + (master ? 250 : 800)) continue;
            if (master) {
                sent += publish_master(s, (uint32_t)sampled);
                if (monitor) {
                    deck *d = decks + p;
                    update_deck(d, s, sampled);
                    mon_deck_report report = deck_report(s, d, (uint32_t)sampled);
                    reports += publish_deck(&report);
                }
                continue;
            }
            deck *d = decks + p;
            if (!matches(d,s) || !d->last_seen || now-d->last_seen >= 1500) {
                *d = (deck){.id=s->rekordbox_id,.slot=s->track_slot,.source=s->track_device,
                            .type=s->track_type,.key=KEY_UNKNOWN};
                publish(p,d,0,KEY_UNKNOWN);
            }
            d->last_seen = now;
            if (!d->id || d->source<1 || d->source>2 || d->type!=DJL_TRACK_REKORDBOX)
                continue;
            if (d->key==KEY_UNKNOWN && now>=d->retry) {
                uint8_t found = lookup(ctx,d);
                djl_cdj_status latest;
                if (djl_cdj_status_for(ctx,p,&latest)==DJL_OK && !matches(d,&latest)) {
                    ++changed;
                    continue;
                }
                d->retry = djl_now_ms()+5000;
                d->key = found;
                printf("P%u source %u slot %u track %u: %s %s\n",
                    p,d->source,d->slot,d->id,key_code(found),key_name(found));
                fflush(stdout);
                continue; // only pair a key with fresh speed data
            }
            if (d->key==KEY_UNKNOWN) continue;
            publish(p,d,s->pitch1,KEY_UNKNOWN);
            ++sent;
            if (preview) break;
        }
        if (preview && sent) break;
    }
    if (monitor) {
        pthread_mutex_lock(&key_lock);
        key_stop = true;
        pthread_cond_signal(&key_work);
        pthread_mutex_unlock(&key_lock);
        pthread_join(worker, NULL);
        printf("%u deck updates sent\n", reports);
    }
    printf("Software player %d, status mask %u, changed during lookup %u\n",
           djl_own_number(ctx),seen,changed);
    djl_context_destroy(ctx);
    close(udp);
    printf("%u %s updates %s\n",sent,master ? "master" : "key",preview ? "previewed" : "sent");
    return sent ? 0 : 1;
}
