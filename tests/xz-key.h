#pragma once
#include <stdint.h>

// Synthetic Ethernet/IPv4/UDP envelope. The last 20 bytes are the exact
// Stage 7 helper preview for deck 2, track 147, Bm, +5.10%, MT unknown.
// Keep this independent of the encoder so wire-format drift is visible.
static const uint8_t xz_key[62] = {
    255,255,255,255,255,255, [12]=8, [14]=0x45, [17]=48, [23]=17,
    [36]=0xc0,1, [39]=28,
    [42]='T','T','D','J','K','E','Y','1', 2,11,255,0, 0,0,0,147, 0,0x10,0xd0,0xe5
};
