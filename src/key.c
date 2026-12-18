#include "key.h"
#include <string.h>

static const char names[24][4] = {
    "Cm","C#m","Dm","Ebm","Em","Fm","F#m","Gm","Abm","Am","Bbm","Bm",
    "C","Db","D","Eb","E","F","F#","G","Ab","A","Bb","B"
};
static const char codes[24][4] = {
    "5A","12A","7A","2A","9A","4A","11A","6A","1A","8A","3A","10A",
    "8B","3B","10B","5B","12B","7B","2B","9B","4B","11B","6B","1B"
};

const char *key_name(uint8_t key) { return key < 24 ? names[key] : "--"; }
const char *key_code(uint8_t key) { return key < 24 ? codes[key] : "--"; }

uint8_t key_parse(const char *s)
{
    if (!s || !*s) return KEY_UNKNOWN;
    for (unsigned i = 0; i < 24; ++i)
        if (!strcmp(s, codes[i])) return i;

    static const int root[] = {9,11,0,2,4,5,7};
    if (*s < 'A' || *s > 'G') return KEY_UNKNOWN;
    int note = root[*s++ - 'A'];
    if (*s == '#' || !strncmp(s, "♯", 3)) {
        ++note;
        s += *s == '#' ? 1 : 3;
    } else if (*s == 'b' || !strncmp(s, "♭", 3)) {
        --note;
        s += *s == 'b' ? 1 : 3;
    }
    while (*s == ' ') ++s;
    int major = !*s || !strcmp(s,"maj") || !strcmp(s,"Major") || !strcmp(s,"major");
    if (!major && strcmp(s,"m") && strcmp(s,"min") && strcmp(s,"Minor") && strcmp(s,"minor"))
        return KEY_UNKNOWN;
    return (note + 12) % 12 + 12 * major;
}

// 1200 * log2(Q20 speed / unity), rounded to cents. Binary logarithm
// by repeated squaring, with 20 fractional bits and no libm on AVR32.
uint8_t key_varispeed(uint8_t key, uint32_t speed, int *cents)
{
    *cents = 0;
    if (key >= 24 || !speed || speed > 0x200000) return KEY_UNKNOWN;
    int octaves = 0;
    while (speed < 0x100000) { speed <<= 1; --octaves; }
    if (speed == 0x200000) { speed >>= 1; ++octaves; }
    uint32_t x = speed << 10;
    unsigned fraction = 0;
    for (int i = 0; i < 20; ++i) {
        x = ((uint64_t)x * x) >> 30;
        fraction <<= 1;
        if (x >= 0x80000000u) { x >>= 1; ++fraction; }
    }
    int delta = octaves * 1200 + (int)((fraction * 1200u + 524288u) >> 20);
    int steps = (delta + (delta < 0 ? -50 : 50)) / 100;
    *cents = delta - steps * 100;
    return key / 12 * 12 + (key % 12 + 12 + steps % 12) % 12;
}

void key_update(track_key *out, uint8_t original, uint32_t speed, uint8_t mt)
{
    out->original = original;
    out->mt = mt;
    out->speed = speed;
    // With MT unknown this is only the MT-off hypothesis, labelled on the OLED.
    out->nearest = key_varispeed(original, mt == 1 ? 0x100000 : speed, &out->cents);
}
