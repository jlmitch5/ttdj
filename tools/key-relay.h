// Bench-only broadcast format consumed by receive_key in src/frame.c.
#pragma once
#include "key.h"
#include <stdint.h>
#include <string.h>

static void encode_key(uint8_t data[20], uint8_t player, uint8_t original,
                       uint8_t mt, uint32_t track, uint32_t speed)
{
    memcpy(data, "TTDJKEY1", 8);
    data[8] = player;
    data[9] = original;
    data[10] = mt;
    data[11] = 0;
    for (unsigned i=0; i<4; ++i) {
        data[12+i] = track >> (24 - 8*i);
        data[16+i] = speed >> (24 - 8*i);
    }
}
