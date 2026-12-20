#ifndef TTDJ_DECK_RELAY_H
#define TTDJ_DECK_RELAY_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "key.h"

enum { TTDJ_DECK_PORT = 49155, TTDJ_DECK_BYTES = 28 };
enum { MON_UNKNOWN, MON_PLAY, MON_PAUSE, MON_CUE, MON_END, MON_UNLOAD, MON_LOOPING };

typedef struct {
    uint32_t track;
    uint8_t source, slot, type;
} mon_identity;

typedef struct {
    mon_identity identity;
    uint32_t speed, sequence;
    uint8_t player, transport, key, mt;
} mon_deck_report;

static inline void encode_deck(uint8_t data[TTDJ_DECK_BYTES], const mon_deck_report *s)
{
    memcpy(data, "TTDJDEK1", 8);
    data[8] = s->player;
    data[9] = s->transport;
    data[10] = s->key;
    data[11] = s->mt;
    data[12] = s->identity.source;
    data[13] = s->identity.slot;
    data[14] = s->identity.type;
    data[15] = 0;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned shift = 24 - 8*i;
        data[16+i] = s->identity.track >> shift;
        data[20+i] = s->speed >> shift;
        data[24+i] = s->sequence >> shift;
    }
}

static inline uint32_t deck_be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static inline bool decode_deck(const uint8_t data[TTDJ_DECK_BYTES], mon_deck_report *s)
{
    uint32_t track = deck_be32(data + 16);
    uint32_t speed = deck_be32(data + 20);
    if (memcmp(data, "TTDJDEK1", 8) || data[8] < 1 || data[8] > 2 ||
        data[9] > MON_LOOPING || (data[10] >= 24 && data[10] != KEY_UNKNOWN) ||
        (data[11] > 1 && data[11] != KEY_UNKNOWN) || data[15] || speed > 0x200000u ||
        (track && (!data[12] || data[12] > 2 || !data[13] || !data[14] || data[9] == MON_UNLOAD)) ||
        (!track && (data[10] != KEY_UNKNOWN || data[12] || data[13] || data[14]))) return false;
    *s = (mon_deck_report){.identity={.track=track, .source=data[12], .slot=data[13], .type=data[14]},
        .speed=speed, .sequence=deck_be32(data + 24), .player=data[8], .transport=data[9],
        .key=data[10], .mt=data[11]};
    return true;
}
#endif
