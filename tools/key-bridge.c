// XDJ-XZ key relay for a private DJ link. No control messages or filesystem access.
#include "djlink.h"
#include "key-relay.h"
#include <arpa/inet.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

unsigned bench_interface;
static int udp;
static int preview;

typedef struct {
    uint32_t id;
    uint8_t source, slot, type, key;
    uint64_t retry, last_seen;
} deck;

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

int main(int argc, char **argv)
{
    preview = argc == 3 && !strcmp(argv[1],"--query");
    if (argc != 3 || (!preview && strcmp(argv[1],"--relay")) || !(bench_interface = if_nametoindex(argv[2]))) {
        fprintf(stderr,"usage: key-bridge --query|--relay <isolated XZ interface>\n");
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
    cfg.device_name = "TTDJ key relay";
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
    deck decks[3] = {0};
    unsigned sent = 0, seen = 0, changed = 0;
    while (djl_now_ms() - start < (preview ? 25000 : 60000)) {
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
            if (now > start + events[i].time_ms + 800) continue;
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
    printf("Software player %d, status mask %u, changed during lookup %u\n",
           djl_own_number(ctx),seen,changed);
    djl_context_destroy(ctx);
    close(udp);
    printf("%u key updates %s\n",sent,preview ? "previewed" : "sent");
    return sent ? 0 : 1;
}
