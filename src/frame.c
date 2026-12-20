#include "diagnostic.h"
#include <string.h>
#ifdef TTDJ_DECK_MONITOR
#include "monitor.h"
#endif

uint8_t selected_player(const counters *counts)
{
    // Share the existing hysteretic 00-99 knob with the short-packet test.
    return 1 + counts->id * 6 / 100;
}

void select_run(counters *counts, uint16_t adc)
{
    // Eight ADC counts of hysteresis on either side of a bin edge.
    int32_t scaled = (int32_t)adc * 100;
    int32_t low = (int32_t)counts->id * 4096;
    if (scaled >= low - 800 && scaled < low + 4096 + 800) return;
    uint8_t previous = selected_player(counts);
    counts->id = scaled / 4096;
    if (previous != selected_player(counts)) {
        counts->beats = counts->downbeats = 0;
        counts->beat = (dj_beat){0};
        counts->key_valid = 0;
    }
    counts->last = 0;
    counts->matches = 0;
}

static unsigned be16(const uint8_t *p)
{
    return (p[0] << 8) | p[1];
}

static const uint8_t *udp_payload(const uint8_t *frame, unsigned size,
                                  unsigned port, unsigned length)
{
    if (size < 14 + 20 || memcmp(frame, "\xff\xff\xff\xff\xff\xff", 6)
        || be16(frame + 12) != 0x0800) return 0;

    const uint8_t *ip = frame + 14;
    unsigned header = (ip[0] & 15) * 4;
    unsigned total = be16(ip + 2);
    // Untagged, unfragmented UDP. Ethernet padding is outside total.
    if ((ip[0] >> 4) != 4 || header < 20 || ip[9] != 17 ||
        (be16(ip + 6) & 0xbfff) || total > size - 14 ||
        total != header + 8 + length) return NULL;

    const uint8_t *udp = ip + header;
    if (be16(udp + 2) != port || be16(udp + 4) != total - header) return NULL;
    return udp + 8;
}

#ifdef TTDJ_DECK_MONITOR
bool decode_master_frame(const uint8_t *frame, unsigned size, mon_master *out)
{
    const uint8_t *p = udp_payload(frame, size, TTDJ_MASTER_PORT, TTDJ_MASTER_BYTES);
    return p && decode_master(p, out);
}

bool decode_deck_frame(const uint8_t *frame, unsigned size, mon_deck_report *out)
{
    const uint8_t *p = udp_payload(frame, size, TTDJ_DECK_PORT, TTDJ_DECK_BYTES);
    return p && decode_deck(p, out);
}
#endif

// A private, versioned test message. A missing key or unload explicitly
// clears this player's display. No metadata message can start a pulse.
int receive_key(counters *counts, const uint8_t *frame, unsigned size, uint32_t now)
{
    const uint8_t *p = udp_payload(frame, size, 49153, 20);
    if (!p || memcmp(p, "TTDJKEY1", 8)) return 0;
    if (p[8] != selected_player(counts)) return 1;
    uint32_t speed = ((uint32_t)be16(p + 16) << 16) | be16(p + 18);
    counts->key_valid = p[9] < 24 && (p[10] <= 1 || p[10] == KEY_UNKNOWN)
        && p[11] == 0 && (be16(p + 12) || be16(p + 14)) && speed <= 0x200000;
    if (counts->key_valid) {
        key_update(&counts->key, p[9], speed, p[10]);
        counts->key_time = now;
    }
    return 1;
}

uint8_t match_frame(const uint8_t *frame, unsigned size, uint8_t id)
{
    const uint8_t *p = udp_payload(frame, size, 49152, 9);
    if (!p) return 0;
    if (memcmp(p, "TTDJ-", 5) || p[5] != '0' + id / 10 ||
        p[6] != '0' + id % 10 || p[7] != '-' || p[8] < '1' || p[8] > '3')
        return 0;
    return p[8] - '0';
}

// Classic PRO DJ LINK beat, offsets from the UDP payload (Deep Symmetry, beats).
// Player selection and trigger generation follow validation.
#ifdef TTDJ_DECK_MONITOR
int decode_monitor_beat(const uint8_t *frame, unsigned size, dj_beat *out,
                        uint16_t *base_out, uint32_t *speed_out)
#else
int decode_beat(const uint8_t *frame, unsigned size, dj_beat *out)
#endif
{
    const uint8_t *p = udp_payload(frame, size, 50001, 96);
    if (!p || memcmp(p, "Qspt1WmJOL", 10) || p[10] != 0x28) return 0;

    uint8_t player = p[0x21], position = p[0x5c];
#ifdef TTDJ_DECK_MONITOR
    out->player = player == p[0x5f] ? player : 0;
#endif
    if (p[0x1f] != 1 || p[0x20] != 0 || be16(p + 0x22) != 60) return 0;
    if (player < 1 || player > 6 || player != p[0x5f] ||
        position < 1 || position > 4) return 0;

    unsigned base = be16(p + 0x5a);
    uint32_t speed = ((uint32_t)be16(p + 0x54) << 16) | be16(p + 0x56);
    if (!base || base == 0xffff || !speed || speed > 0x200000) return 0;
    // Q20 speed, round to nearest hundredth without floating point.
    uint32_t bpm100 = ((uint64_t)base * speed + 0x80000) >> 20;
    if (!bpm100) return 0;
    *out = (dj_beat){ .bpm100=bpm100, .player=player, .position=position };
#ifdef TTDJ_DECK_MONITOR
    *base_out = base;
    *speed_out = speed;
#endif
    return 1;
}
