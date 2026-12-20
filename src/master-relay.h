#ifndef TTDJ_MASTER_RELAY_H
#define TTDJ_MASTER_RELAY_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// Private, fixed-length broadcast for the Mac relay on the isolated DJ LAN.
enum { TTDJ_MASTER_PORT = 49154, TTDJ_MASTER_BYTES = 16 };
enum { MON_MASTER_UNKNOWN, MON_MASTER_OTHER, MON_MASTER_NO_GRID, MON_MASTER_READY };

typedef struct {
    uint32_t sequence;
    uint8_t player, role;
    bool handoff;
} mon_master;

static inline void encode_master(uint8_t data[TTDJ_MASTER_BYTES], const mon_master *s)
{
    memcpy(data, "TTDJMST1", 8);
    data[8] = s->player;
    data[9] = s->role;
    data[10] = s->handoff;
    data[11] = 0;
    for (unsigned i = 0; i < 4; ++i) data[12+i] = s->sequence >> (24 - 8*i);
}

static inline bool decode_master(const uint8_t data[TTDJ_MASTER_BYTES], mon_master *s)
{
    if (memcmp(data, "TTDJMST1", 8) || data[8] < 1 || data[8] > 2 ||
        data[9] > MON_MASTER_READY || data[10] > 1 || data[11]) return false;
    *s = (mon_master){.player=data[8], .role=data[9], .handoff=data[10],
        .sequence=((uint32_t)data[12] << 24) | ((uint32_t)data[13] << 16) |
                  ((uint32_t)data[14] << 8) | data[15]};
    return true;
}
#endif
