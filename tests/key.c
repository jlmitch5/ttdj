#include "key.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    track_key k;
    key_update(&k, key_parse("Bm"), 0x10cccd, KEY_UNKNOWN);
    assert(!strcmp(key_code(k.original), "10A") && !strcmp(key_name(k.original), "Bm"));
    assert(k.mt == KEY_UNKNOWN && !strcmp(key_name(k.nearest), "Cm") && k.cents == -16);
    key_update(&k, key_parse("10A"), 0x10cccd, 1);
    assert(k.nearest == k.original && k.cents == 0);
    key_update(&k, key_parse("10A"), 0x10cccd, 0);
    assert(!strcmp(key_code(k.nearest), "5A") && k.cents == -16);
    for (uint8_t i = 0; i < 24; ++i) {
        assert(key_parse(key_name(i)) == i);
        assert(key_parse(key_code(i)) == i);
        assert(!strcmp(key_code(i), key_code(key_parse(key_name(i)))));
    }
    assert(key_parse("A minor") == key_parse("8A"));
    assert(key_parse("C") == key_parse("8B"));
    assert(key_parse("G♯m") == key_parse("1A"));
    assert(key_parse("B♭") == key_parse("6B"));
    assert(key_parse("F#") == key_parse("2B"));
    assert(key_parse("Dbm") == key_parse("12A"));
    assert(key_parse("13A") == KEY_UNKNOWN && key_parse("H") == KEY_UNKNOWN);
    assert(key_parse("") == KEY_UNKNOWN && key_parse("unknown") == KEY_UNKNOWN);
    int cents;
    assert(key_varispeed(9, 0x10cccd, &cents) == 10 && cents == -16);
    assert(key_varispeed(9, 0x100000, &cents) == 9 && cents == 0);
    assert(key_varispeed(12, 0x200000, &cents) == 12 && !cents);
    assert(key_varispeed(0, 0, &cents) == KEY_UNKNOWN);
    assert(key_varispeed(KEY_UNKNOWN, 0x100000, &cents) == KEY_UNKNOWN);
    for (unsigned speed = 1; speed <= 0x200000; speed += 211) {
        uint8_t input = speed % 24;
        uint8_t result = key_varispeed(input, speed, &cents);
        assert(result / 12 == input / 12 && abs(cents) <= 50);
        double target = 1200 * log2(speed / 1048576.0);
        double actual = 100 * ((int)result - input) + cents;
        assert(fabs(remainder(actual - target, 1200)) < 0.503);
    }
    puts("PASS 24 keys in both formats, accidentals, invalid keys, Q20 speed vs log2");
}
