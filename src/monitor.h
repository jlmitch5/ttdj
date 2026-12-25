#ifndef TTDJ_MONITOR_H
#define TTDJ_MONITOR_H
#include <stdbool.h>
#include <stdint.h>
#include "diagnostic.h"
#include "deck-relay.h"
#include "master-relay.h"

enum { MON_TIME_MASK = 0x7fffffff, MON_STATUS_MS = 750, MON_REQUEST_MS = 900,
       MON_REPEAT_MS = 50, MON_HIGH_MS = 10, MON_GUARD_MS = 50, MON_NOTE_MS = 650,
       MIN_BPM100 = 1000, MAX_BPM100 = 30000 };
enum { MON_LOST, MON_ACQ, MON_LOCK, MON_HOLD, MON_SLEW, MON_MUTE };
enum { MON_KEY_NONE, MON_KEY_WAIT, MON_KEY_DONE, MON_KEY_FAILED, MON_KEY_TIMEOUT };
enum { MON_NOTE_NONE, MON_REVERSE, MON_JUMP, MON_JOG, MON_LOOP };
enum { MON_MASTER = 1, MON_SYNC = 2, MON_AIR = 4 };
enum { MON_FP = 65536 };

typedef struct {
    uint32_t beat_at, status_at, note_at, speed, beat_speed, beat_gap_ms, position_ms, cue_ms;
    uint32_t beats, statuses, repeats, invalid, stale, failed, generation, key_at;
    mon_identity identity;
    track_key key;
    uint16_t base;
    uint32_t bpm100;
    uint8_t position, transport, known, flags, note, run, mt, metadata, manual_mt;
    bool beat_valid, status_valid, stop_latched, speed_known, cue_known;
} mon_deck;

// Keep the observed MT value intact. The XZ has no live pitch-lock report.
static inline bool mon_mt_local(const mon_deck *d)
{
    return d->manual_mt != KEY_UNKNOWN || d->mt == KEY_UNKNOWN;
}

static inline uint8_t mon_mt(const mon_deck *d)
{
    if (d->manual_mt != KEY_UNKNOWN) return d->manual_mt;
    return d->mt == KEY_UNKNOWN ? 1 : d->mt;
}

typedef struct {
    mon_identity identity;
    uint32_t session, generation, token, at;
    uint8_t player;
} mon_request;

typedef struct {
    uint32_t period, age, tr1, tr2, local_beats;
    int32_t error;
    uint8_t player, state, position;
    bool muted, manual, keep;
} mon_clock;

typedef struct {
    uint8_t target, tracked, mt;
    int8_t target_cents, tracked_cents;
    bool visible;
    bool slewing;
} mon_pitch;

// CV1 uses the Doepfer A-110 range-zero convention: 0 V is C1
// (32.703 Hz), so C4 is 3.000 V and A4 is 3.750 V.
uint16_t monitor_cv1_code(const mon_pitch *pitch);
void monitor_cv1_update(const mon_pitch *pitch);

enum { VBUS_OK, VBUS_PENDING, VBUS_LOW, VBUS_REPEATED, VBUS_LOST, VBUS_UNKNOWN };
typedef struct {
    uint32_t count, at;
    uint8_t warning;
} mon_vbus;

typedef struct {
    mon_deck deck[2];
    mon_clock clock;
    mon_pitch pitch;
    mon_vbus vbus;
    mon_run_state run;
    uint32_t session, now;
    uint32_t master_age[2];
    uint8_t master_role[2], master_target;
    bool usb, auto_master, master_wait;
} mon_snapshot;

static inline uint32_t mon_age(uint32_t now, uint32_t at)
{
    return (now - at) & MON_TIME_MASK;
}

static inline bool mon_beat_fresh(const mon_deck *d, uint32_t now)
{
    return d->beat_valid && mon_age(now, d->beat_at) < (9000000u + d->bpm100 - 1) / d->bpm100;
}

void monitor_link(uint32_t session, bool ready);
bool ecm_monitor_current(unsigned session);
void ecm_power_start(void);
void ecm_vbus_snapshot(mon_vbus *out);
void monitor_observe(const dj_beat *beat, uint16_t base, uint32_t speed, uint32_t at);
bool decode_master_frame(const uint8_t *frame, unsigned size, mon_master *out);
bool decode_deck_frame(const uint8_t *frame, unsigned size, mon_deck_report *out);
void monitor_relay_master(const mon_master *s, uint32_t at);
void monitor_relay_deck(const mon_deck_report *s, uint32_t at);
void monitor_invalid(unsigned player);
void monitor_service(uint32_t now);
void monitor_select(uint16_t adc);
bool monitor_front_edge(bool down, uint32_t now);
uint8_t monitor_mt_target(uint32_t now);
uint8_t monitor_toggle_mt(uint32_t now);
void monitor_snapshot(mon_snapshot *out, uint32_t now);
mon_run_state monitor_run_state(void);

void clock_follow(uint8_t player, bool stop);
void clock_observe(const mon_deck *d, uint32_t at, bool jump, unsigned session);
void clock_lost(void);
void monitor_tick(void *unused);
void clock_snapshot(mon_clock *out, uint32_t now);

#ifdef TTDJ_MONITOR_SIM
typedef struct {
    mon_identity identity;
    uint32_t speed, position_ms, cue_ms;
    uint8_t transport, known, flags, mt, motion;
    bool speed_known, cue_known;
} mon_status;
void monitor_status(unsigned player, const mon_status *status, uint32_t at);
void monitor_reply(const mon_request *id, unsigned key, uint32_t now);
void monitor_request(mon_request *out);
void monitor_policy(bool keep);
void monitor_mute(bool mute);
void monitor_override(void);
void clock_policy(bool keep);
void clock_mute(bool mute);
#endif

enum { MON_FIELD_SOURCE, MON_FIELD_CLOCK, MON_FIELD_RATE, MON_FIELD_HEALTH,
       MON_FIELD_PLAYER, MON_FIELD_SELECTED, MON_FIELD_MASTER, MON_FIELD_NOTE,
       MON_FIELD_TRANSPORT, MON_FIELD_POSITION, MON_FIELD_BPM, MON_FIELD_KEY,
       MON_FIELD_CAMELOT, MON_FIELD_MT, MON_FIELD_IF, MON_FIELD_EST, MON_FIELD_CENTS,
       MON_FIELD_SOUNDING_KEY };
typedef struct {
    uint8_t id, player, x, y, w;
} mon_field;

void monitor_render(const mon_snapshot *s);
bool monitor_oled_step(void);
#ifdef TTDJ_MONITOR_SIM
const mon_field *monitor_field(unsigned i);
const char *monitor_value(unsigned i);
#endif
#endif
