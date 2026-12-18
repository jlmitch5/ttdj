// Bounded macOS XDJ-XZ bench check. Only use on a dedicated Ethernet link.
// Use the pinned libdjlink for player discovery and a single metadata request per deck.
#include "djlink.h"
#include <net/if.h>
#include <stdio.h>
#include <string.h>

unsigned bench_interface;

int main(int argc, char **argv)
{
    if (argc != 3 || strcmp(argv[1], "--join") || !(bench_interface = if_nametoindex(argv[2]))) {
        fprintf(stderr, "usage: key-probe --join <isolated wired interface>\n");
        return 2;
    }
    djl_config cfg;
    djl_config_defaults(&cfg);
    cfg.device_name = "TTDJ key test";
    cfg.interface_name = argv[2];
    cfg.preferred_number = 3;
    cfg.auto_metadata = cfg.allow_media_access = cfg.send_status = false;
    djl_context *ctx = NULL;
    if (djl_context_create(&cfg, &ctx) != DJL_OK) return 2;
    if (djl_context_start(ctx) != DJL_OK) {
        djl_context_destroy(ctx);
        return 2;
    }
    unsigned seen = 0, attempted = 0;
    uint64_t end = djl_now_ms() + 18000;
    while (djl_now_ms() < end) {
        djl_event ev[32];
        int n = djl_poll(ctx, ev, 32, 200);
        if (n < 0) break;
        for (int i = 0; i < n; ++i) {
            if (ev[i].kind != DJL_EV_CDJ_STATUS) continue;
            djl_cdj_status *s = &ev[i].u.cdj_status;
            unsigned p = s->number;
            if (p < 1 || p > 2 || strncmp(s->name, "XDJ-XZ", 6)) continue;
            if (!(seen & (1u<<p))) {
                printf("P%u status %u bytes, firmware %.4s, source %u slot %u type %u track %u\n",
                       p, s->packet_len, s->firmware, s->track_device,
                       s->track_slot, s->track_type, s->rekordbox_id);
                if (s->has_extended)
                    printf("P%u extended MT=%u key fields=%02x %02x %02x shift=%lld\n",
                           p,s->master_tempo,s->key_note,s->key_major,s->key_accidental,
                           (long long)s->key_shift_cents);
                seen |= 1u<<p;
            }
            if (!djl_is_online(ctx) || djl_own_number(ctx)<3 || djl_own_number(ctx)>4 ||
                !s->rekordbox_id || s->track_type != DJL_TRACK_REKORDBOX ||
                s->track_device < 1 || s->track_device > 2 || (attempted & (1u<<p))) continue;
            djl_device_info device;
            if (djl_device_by_number(ctx,s->track_device,&device)!=DJL_OK ||
                strncmp(device.name, "XDJ-XZ", 6)) continue;
            attempted |= 1u<<p;
            djl_db *db = NULL;
            djl_err rc = djl_db_open(ctx,s->track_device,&db);
            if (rc == DJL_OK) {
                djl_track_info info = {0};
                rc = djl_db_track_metadata(db,s->track_slot,s->track_type,s->rekordbox_id,&info);
                if (rc == DJL_OK) printf("P%u metadata key %.16s\n",p,info.key[0] ? info.key : "(empty)");
                djl_db_close(db);
            }
            if (rc != DJL_OK) printf("P%u metadata query error %d\n",p,rc);
        }
        if (attempted == 6) break;
    }
    printf("Software player %d, XZ status mask %u, query mask %u\n",djl_own_number(ctx),seen,attempted);
    djl_context_destroy(ctx);
    return seen ? 0 : 1;
}
