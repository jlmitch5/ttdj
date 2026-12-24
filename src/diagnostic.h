#ifndef TTDJ_DIAGNOSTIC_H
#define TTDJ_DIAGNOSTIC_H
#include <stdbool.h>
#include <stdint.h>
#include "key.h"

typedef enum {
    MON_RUN_UNKNOWN = 0, MON_RUN_HIGH, MON_RUN_LOW
} mon_run_state;

typedef enum {
    ECM_TX_DISABLED, ECM_TX_IDLE, ECM_TX_PENDING, ECM_TX_SENT,
    ECM_TX_STALL, ECM_TX_TIMEOUT, ECM_TX_ABORTED, ECM_TX_SHORT, ECM_TX_ERROR,
    ECM_TX_INVALID, ECM_TX_BUSY, ECM_TX_REJECTED
} ecm_tx_result;

#ifdef TTDJ_STAGE8B
typedef struct {
    uint16_t remaining;
    uint8_t banks;
    bool frozen, nak, writable, out_ready, dma_enabled;
} bench_out_snapshot;

void ecm_out_progress(uint32_t token, const char *step);
void ecm_out_timeout(uint32_t token, bench_out_snapshot snapshot);

typedef struct {
    ecm_tx_result submit, completion;
    uint32_t elapsed_ms;
    uint16_t bytes;
    uint8_t usb_status;
    bool attempted, completed;
    const char *progress;
    bench_out_snapshot timeout;
#ifdef TTDJ_DEFER_IN
    const char *rearm_step;
    uint32_t solo_ms;
#endif
} bench_tx_report;
#endif

typedef struct {
    const char *step, *error, *speed;
    uint8_t code, index, config, control, data, alt, endpoint, packet;
#ifdef TTDJ_STAGE8B
    const char *bench;
    uint8_t mac[6], out_endpoint, out_packet;
    bool mac_valid;
    bench_tx_report tx;
#endif
} usb_display;

typedef struct {
    uint32_t bpm100;
    uint8_t player, position;
} dj_beat;

typedef struct {
    uint32_t frames, matches, dropped;
    uint8_t id, last;
    uint32_t beats, downbeats;
    dj_beat beat;
    track_key key;
    uint32_t key_time;
    uint8_t key_valid;
} counters;

// Single foreground caller. Opt in again after each USB connection.
// Submit copies an untagged Ethernet frame (60–1514 bytes, without FCS).
// PENDING means submit accepted the frame. Use status() for its outcome.
bool ecm_tx_enable(void);
ecm_tx_result ecm_tx_submit(const uint8_t *frame, unsigned size);
ecm_tx_result ecm_tx_status(void);

void ecm_snapshot(usb_display *out);
uint32_t clock_ms(void);
int receive_key(counters *counts, const uint8_t *frame, unsigned size, uint32_t now);
void ecm_poll(counters *counts);
#ifdef TTDJ_STAGE8B
void ecm_bench_poll(void);
#endif
void select_run(counters *counts, uint16_t adc);
uint8_t selected_player(const counters *counts);
void set_triggers(int quarter, int downbeat);
void set_run_output(mon_run_state run);
int pulse_start(uint8_t position);
void pulse_tick(void *unused);
uint8_t match_frame(const uint8_t *frame, unsigned size, uint8_t id);
int decode_beat(const uint8_t *frame, unsigned size, dj_beat *out);
#ifdef TTDJ_DECK_MONITOR
int decode_monitor_beat(const uint8_t *frame, unsigned size, dj_beat *out,
                        uint16_t *base_out, uint32_t *speed_out);
#endif
#endif
