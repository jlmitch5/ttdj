#ifndef TTDJ_KEY_H
#define TTDJ_KEY_H
#include <stdint.h>

// Pitch classes start at C. The upper 12 values represent major keys.
enum { KEY_UNKNOWN = 255 };
typedef struct {
    uint32_t speed;
    uint8_t original;
    uint8_t mt; // 0 off, 1 on, 255 unknown
    uint8_t nearest;
    int cents;
} track_key;

void key_update(track_key *out, uint8_t original, uint32_t speed, uint8_t mt);
uint8_t key_parse(const char *name);
const char *key_name(uint8_t key);
const char *key_code(uint8_t key);
uint8_t key_varispeed(uint8_t key, uint32_t speed, int *cents);
#endif
