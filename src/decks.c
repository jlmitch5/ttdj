#ifdef TTDJ_DECK_MONITOR
#include "monitor.h"

static mon_deck decks[2] = {
    {.key={.original=KEY_UNKNOWN, .nearest=KEY_UNKNOWN}, .mt=KEY_UNKNOWN, .manual_mt=KEY_UNKNOWN},
    {.key={.original=KEY_UNKNOWN, .nearest=KEY_UNKNOWN}, .mt=KEY_UNKNOWN, .manual_mt=KEY_UNKNOWN}
};
static struct {
    mon_master report;
    uint32_t at;
    bool valid, relayed;
} masters[2];
static uint32_t deck_sequence[2];
static bool deck_relayed[2];
enum { KNOB_AUTO, KNOB_P1, KNOB_P2, KNOB_LEFT=1365, KNOB_RIGHT=2731, KNOB_MARGIN=8 };
static uint8_t knob_mode = KNOB_P1;
static uint8_t selected = 1;
static bool master_wait;
static bool online;
static uint32_t session;
enum { KEY_OCTAVE = 1200, KEY_SEMITONE = 100, KEY_GLIDE_MS_PER_CENT = 10 };
static struct {
    uint32_t start_at;
    int16_t start, delta;
    uint8_t target, mode, mt;
    int8_t cents;
    bool visible;
} pitch = {.target=KEY_UNKNOWN};
#ifdef TTDJ_MONITOR_SIM
static mon_request request;
static uint32_t next_request;
#endif

static bool master_fresh(unsigned i, uint32_t now)
{
    return masters[i].valid && mon_age(now, masters[i].at) < MON_STATUS_MS;
}

static uint8_t reported_master(uint32_t now)
{
    // An overlap or an incomplete handoff can put two master flags on the
    // wire. Wait for fresh, affirmative and negative evidence as a pair.
    if (!master_fresh(0, now) || !master_fresh(1, now) ||
        masters[0].report.handoff || masters[1].report.handoff) return 0;
    uint8_t p1 = masters[0].report.role, p2 = masters[1].report.role;
    if (p1 >= MON_MASTER_NO_GRID && p2 == MON_MASTER_OTHER) return 1;
    if (p2 >= MON_MASTER_NO_GRID && p1 == MON_MASTER_OTHER) return 2;
    return 0;
}

static uint8_t master_candidate(uint32_t now)
{
    uint8_t p = reported_master(now);
    return p && masters[p - 1].report.role == MON_MASTER_READY ? p : 0;
}

static void auto_service(uint32_t now)
{
    if (knob_mode != KNOB_AUTO || master_wait) return;
    if (master_candidate(now) != selected) {
        master_wait = true;
        clock_lost();
    }
}

static void record_master(const mon_master *s, uint32_t at, bool relay)
{
    unsigned i = s->player - 1;
    uint32_t now = clock_ms();
    if (mon_age(now, at) >= MON_STATUS_MS) { ++decks[i].stale; return; }
    if (relay && masters[i].relayed) {
        uint32_t step = s->sequence - masters[i].report.sequence;
        if (!step || step >= 0x80000000u) { ++decks[i].stale; return; }
    }
    if (!relay && masters[i].relayed) return;
    masters[i].report = *s;
    masters[i].at = at;
    masters[i].valid = true;
    masters[i].relayed = relay;
    auto_service(now);
}

void monitor_relay_master(const mon_master *s, uint32_t at)
{
    if (online && s->player >= 1 && s->player <= 2) record_master(s, at, true);
}

static void forget_status(mon_deck *d)
{
#ifdef TTDJ_MONITOR_SIM
    if (request.player && d == &decks[request.player - 1]) request.player = 0;
#endif
    ++d->generation;
    d->status_valid = d->speed_known = d->cue_known = false;
    d->identity = (mon_identity){0};
    d->transport = d->known = d->flags = 0;
    d->mt = KEY_UNKNOWN;
    d->metadata = MON_KEY_NONE;
    d->key = (track_key){.original=KEY_UNKNOWN, .nearest=KEY_UNKNOWN, .mt=KEY_UNKNOWN};
}

static bool same_identity(mon_identity a, mon_identity b)
{
    return a.track == b.track && a.source == b.source && a.slot == b.slot && a.type == b.type;
}

void monitor_relay_deck(const mon_deck_report *s, uint32_t at)
{
    if (!online || s->player < 1 || s->player > 2) return;
    unsigned i = s->player - 1;
    mon_deck *d = &decks[i];
    uint32_t step = s->sequence - deck_sequence[i];
    if (mon_age(clock_ms(), at) >= MON_STATUS_MS ||
        (deck_relayed[i] && (!step || step >= 0x80000000u))) {
        ++d->stale;
        return;
    }
    deck_relayed[i] = true;
    deck_sequence[i] = s->sequence;
    if (!d->status_valid || !same_identity(d->identity, s->identity)) forget_status(d);

    // Live transport feeds the display. Only the existing master and beat paths
    // drive the clock, including when a deck pauses or the relay disappears.
    d->status_valid = d->speed_known = true;
    d->status_at = at;
    ++d->statuses;
    d->identity = s->identity;
    d->transport = s->transport;
    d->mt = s->mt;
    d->speed = s->speed;
    d->metadata = s->key == KEY_UNKNOWN ? MON_KEY_NONE : MON_KEY_DONE;
    if (d->key.original != s->key || d->key.speed != s->speed || d->key.mt != mon_mt(d))
        key_update(&d->key, s->key, s->speed, mon_mt(d));
    if (s->key != KEY_UNKNOWN) d->key_at = at;
}

mon_run_state monitor_run_state(void)
{
    if (!online || master_wait) return MON_RUN_UNKNOWN;
    const mon_deck *d = &decks[selected - 1];
    if (!d->status_valid || mon_age(clock_ms(), d->status_at) >= MON_STATUS_MS)
        return MON_RUN_UNKNOWN;
    return d->transport == MON_PLAY || d->transport == MON_LOOPING ?
        MON_RUN_HIGH : MON_RUN_LOW;
}

void monitor_link(uint32_t generation, bool ready)
{
    if (generation == session && ready == online) return;
    // Invalidate the load generation even on a fault within one USB session.
    session = generation;
    online = ready;
    for (unsigned i = 0; i < 2; ++i) {
        mon_deck *d = &decks[i];
        masters[i].valid = masters[i].relayed = false;
        deck_relayed[i] = false;
        d->beat_valid = false;
        d->run = d->note = 0;
        forget_status(d);
    }
    master_wait = knob_mode == KNOB_AUTO;
    clock_lost();
}

void monitor_select(uint16_t adc)
{
    uint8_t mode = knob_mode;
    if (adc < KNOB_LEFT - KNOB_MARGIN) mode = KNOB_P1;
    else if (adc >= KNOB_RIGHT + KNOB_MARGIN) mode = KNOB_P2;
    else if (adc >= KNOB_LEFT + KNOB_MARGIN && adc < KNOB_RIGHT - KNOB_MARGIN)
        mode = KNOB_AUTO;
    if (knob_mode == mode) return;
    knob_mode = mode;
    master_wait = mode == KNOB_AUTO;
    if (master_wait) clock_lost();
    else {
        selected = mode;
        clock_follow(selected, decks[selected - 1].stop_latched);
    }
}

static void update_key(mon_deck *d)
{
    if (d->key.original == KEY_UNKNOWN) return;
    if (d->key.speed != d->speed || d->key.mt != mon_mt(d))
        key_update(&d->key, d->key.original, d->speed, mon_mt(d));
}

// Poll in the foreground. Require a stable release after boot and after each tap.
bool monitor_front_edge(bool down, uint32_t now)
{
    static bool raw = true, held = true;
    static uint32_t changed;
    if (raw != down) {
        raw = down;
        changed = now;
    }
    if (held == raw || mon_age(now, changed) < 20) return false;
    held = raw;
    return held;
}

uint8_t monitor_mt_target(uint32_t now)
{
    // A paused master can still be identified. The clock separately requires
    // a usable beat grid and may be holding its previous source.
    return knob_mode == KNOB_AUTO ? reported_master(now) : selected;
}

uint8_t monitor_toggle_mt(uint32_t now)
{
    uint8_t p = monitor_mt_target(now);
    if (!p) return 0;
    mon_deck *d = &decks[p - 1];
    d->manual_mt = !mon_mt(d);
    update_key(d);
    return p;
}

static int interpolated_pitch(uint32_t now)
{
    int elapsed = mon_age(now, pitch.start_at) / KEY_GLIDE_MS_PER_CENT;
    int distance = pitch.delta < 0 ? -pitch.delta : pitch.delta;
    if (elapsed > distance) elapsed = distance;
    return pitch.start + (pitch.delta < 0 ? -elapsed : elapsed);
}

static void pitch_follow(uint32_t now)
{
    if (pitch.delta && interpolated_pitch(now) == pitch.start + pitch.delta) {
        pitch.start = (pitch.start + pitch.delta + KEY_OCTAVE) % KEY_OCTAVE;
        pitch.delta = 0;
    }
    const mon_deck *d = &decks[selected - 1];
    bool fresh = d->status_valid && mon_age(now, d->status_at) < MON_STATUS_MS;
    bool actual_speed = d->speed && (d->speed_known || mon_beat_fresh(d, now));
    uint8_t key = KEY_UNKNOWN;
    int cents = 0;
    if (fresh && mon_mt(d)) key = d->key.original;
    else if (fresh && actual_speed) {
        key = d->key.nearest;
        cents = d->key.cents;
    }
    if (master_wait) {
        mon_clock c;
        clock_snapshot(&c, now);
        if (!c.period) key = KEY_UNKNOWN;
    }
    pitch.visible = key != KEY_UNKNOWN;
    if (!pitch.visible) return;
    pitch.mt = mon_mt(d);
    if (key == pitch.target && cents == pitch.cents) return;

    int goal = (key % 12) * KEY_SEMITONE + cents;
    int current = pitch.target == KEY_UNKNOWN ? goal : interpolated_pitch(now);
    int delta = (goal - current) % KEY_OCTAVE;
    if (delta > KEY_OCTAVE / 2) delta -= KEY_OCTAVE;
    if (delta < -KEY_OCTAVE / 2) delta += KEY_OCTAVE;
    // Normalize each transition to pitch class. The reference can cross
    // the octave boundary without taking the long way around.
    pitch.start = (current + KEY_OCTAVE) % KEY_OCTAVE;
    pitch.delta = delta;
    pitch.start_at = now;
    pitch.target = key;
    pitch.mode = key / 12 * 12;
    pitch.cents = cents;
}

uint16_t monitor_cv1_code(const mon_pitch *p)
{
    if (!p->visible || p->target >= 24 || p->target_cents < -50 ||
        p->target_cents > 50) return 0;
    // 1 V/octave is 83.333 mV/semitone and one cent is 0.8333 mV.
    // Work in tenths of a millivolt to preserve the fractional semitone
    // before quantizing to the driver's 16383-count 10 V range.
    int32_t millivolts_x10 = 30000 + (int32_t)(p->target % 12) * 833 +
        (int32_t)p->target_cents * 100 / 12;
    if (millivolts_x10 < 0) return 0;
    return ((uint32_t)millivolts_x10 * 16383u + 5000u) / 100000u;
}

static mon_pitch pitch_snapshot(uint32_t now)
{
    if (!pitch.visible) return (mon_pitch){.target=KEY_UNKNOWN, .tracked=KEY_UNKNOWN, .mt=KEY_UNKNOWN};
    int current = interpolated_pitch(now);
    if (current == pitch.start + pitch.delta)
        return (mon_pitch){.target=pitch.target, .target_cents=pitch.cents, .mt=pitch.mt,
            .tracked=pitch.target, .tracked_cents=pitch.cents, .visible=true};
    int normalized = (current + KEY_OCTAVE) % KEY_OCTAVE;
    int nearest = (normalized + KEY_SEMITONE / 2) / KEY_SEMITONE;
    return (mon_pitch){.target=pitch.target, .target_cents=pitch.cents, .mt=pitch.mt,
        .tracked=pitch.mode + nearest % 12, .tracked_cents=normalized - nearest * KEY_SEMITONE,
        .visible=true, .slewing=true};
}

void monitor_invalid(unsigned player)
{
    if (player == 1 || player == 2) ++decks[player-1].invalid;
}

void monitor_observe(const dj_beat *beat, uint16_t base, uint32_t speed, uint32_t at)
{
    if (!online || beat->player < 1 || beat->player > 2) return;
    mon_deck *d = &decks[beat->player - 1];
    uint32_t gap = d->beat_valid ? mon_age(at, d->beat_at) : UINT32_MAX;
    if (gap > MON_TIME_MASK / 2 && d->beat_valid) { ++d->invalid; return; }
    if (gap < MON_REPEAT_MS) { ++d->repeats; return; }
    bool jump = false;
    if (beat->bpm100 < MIN_BPM100 || beat->bpm100 > MAX_BPM100) { ++d->invalid; return; }
    if (d->beat_valid) {
        uint32_t period = 6000000u / beat->bpm100;
        if (gap <= 8 * period) {
            uint32_t steps = (gap + period / 2) / period;
            if (!steps || (d->position - 1 + steps) % 4 + 1 != beat->position) {
                jump = true;
                if (!d->note) { d->note = MON_JUMP; d->note_at = at; }
            }
        }
    }
    d->run = jump || !d->beat_valid ? 1 : (d->run < 4 ? d->run + 1 : 4);
    d->beat_at = at;
    d->beat_gap_ms = gap;
    d->beat_valid = true;
    d->position = beat->position;
    d->bpm100 = beat->bpm100;
    d->base = base;
    // The beat preserves its own speed even when a newer status reports
    // zero or a different effective speed for key estimation.
    d->beat_speed = speed;
    ++d->beats;
    if (knob_mode == KNOB_AUTO) {
        uint32_t now = clock_ms();
        auto_service(now);
        if (master_wait && master_candidate(now) == beat->player && d->run >= 2 &&
            gap < (9000000u + d->bpm100 - 1) / d->bpm100) {
            master_wait = false;
            selected = beat->player;
            clock_follow(selected, d->stop_latched);
        }
    }
    if (!master_wait && selected == beat->player) clock_observe(d, at, jump, session);
    if (!d->status_valid || !d->speed_known) d->speed = speed;
    update_key(d);
}

void monitor_service(uint32_t now)
{
    auto_service(now);
    for (unsigned i = 0; i < 2; ++i) {
        mon_deck *d = &decks[i];
        if (!master_fresh(i, now)) masters[i].valid = false;
        if (d->status_valid && mon_age(now, d->status_at) >= MON_STATUS_MS)
            forget_status(d);
        if (d->note && mon_age(now, d->note_at) >= MON_NOTE_MS) d->note = 0;
        // Retire timestamps before half-range comparisons become ambiguous.
        // Keep the counters and the independent oscillator through the gap.
        if (d->beat_valid && mon_age(now, d->beat_at) >= MON_TIME_MASK / 2)
            d->beat_valid = false;
    }
#ifdef TTDJ_MONITOR_SIM
    if (request.player && mon_age(now, request.at) >= MON_REQUEST_MS) {
        mon_deck *d = &decks[request.player - 1];
        d->metadata = MON_KEY_TIMEOUT;
        ++d->failed;
        request.player = 0;
    }
    if (online && !request.player) {
        for (unsigned i = 0; i < 2; ++i) {
            mon_deck *d = &decks[i];
            if (deck_relayed[i] || !d->status_valid || !d->identity.track || d->metadata != MON_KEY_NONE) continue;
            d->metadata = MON_KEY_WAIT;
            request = (mon_request){.identity=d->identity, .session=session,
                .generation=d->generation, .token=++next_request, .at=now, .player=i+1};
            break;
        }
    }
#endif
    pitch_follow(now);
}

void monitor_snapshot(mon_snapshot *out, uint32_t now)
{
    for (unsigned i = 0; i < 2; ++i) {
        mon_deck *d = &out->deck[i];
        *d = decks[i];
        uint8_t role = master_fresh(i, now) ? masters[i].report.role : MON_MASTER_UNKNOWN;
        out->master_role[i] = role;
        out->master_age[i] = masters[i].valid ? mon_age(now, masters[i].at) : UINT32_MAX;
        d->known = (d->known & ~MON_MASTER) | (role != MON_MASTER_UNKNOWN ? MON_MASTER : 0);
        d->flags = (d->flags & ~MON_MASTER) | (role >= MON_MASTER_NO_GRID ? MON_MASTER : 0);
    }
    clock_snapshot(&out->clock, now);
    ecm_vbus_snapshot(&out->vbus);
    out->pitch = pitch_snapshot(now);
    out->session = session;
    out->usb = online;
    out->now = now;
    out->auto_master = knob_mode == KNOB_AUTO;
    out->master_wait = master_wait;
    out->master_target = master_candidate(now);
    out->run = monitor_run_state();
}

#ifdef TTDJ_MONITOR_SIM
void monitor_status(unsigned player, const mon_status *s, uint32_t at)
{
    if (!online || player < 1 || player > 2) return;
    mon_deck *d = &decks[player - 1];
    if (mon_age(clock_ms(), at) >= MON_STATUS_MS ||
        (d->status_valid && mon_age(at, d->status_at) > MON_TIME_MASK / 2)) {
        ++d->stale;
        return;
    }
    if (s->transport > MON_UNLOAD || (s->known & ~7u) || (s->flags & ~s->known) ||
        (s->mt > 1 && s->mt != KEY_UNKNOWN) || s->speed > 0x200000u || s->motion > MON_LOOP ||
        (s->identity.track && (!s->identity.source || s->identity.source > 6 ||
                             !s->identity.slot || !s->identity.type))) {
        ++d->invalid;
        return;
    }
    bool same = d->status_valid && same_identity(d->identity, s->identity);
    if (!same || (s->transport == MON_UNLOAD && d->identity.track)) {
        forget_status(d);
    } else {
        int64_t moved = (int64_t)s->position_ms - d->position_ms;
        uint32_t elapsed = mon_age(at, d->status_at);
        uint8_t note = s->motion;
        if (!note && d->transport == MON_PLAY && s->transport == MON_PLAY) {
            bool at_cue = s->cue_known && s->position_ms == s->cue_ms;
            if (moved < -60) note = at_cue ? MON_JUMP : MON_REVERSE;
            if (moved > 180 + 2 * (int32_t)elapsed) note = MON_JUMP;
        }
        if (note) { d->note = note; d->note_at = at; }
    }
    d->status_valid = true;
    d->status_at = at;
    ++d->statuses;
    d->identity = s->transport == MON_UNLOAD ? (mon_identity){0} : s->identity;
    d->transport = s->transport;
    d->known = s->known;
    d->flags = s->flags;
    d->mt = s->mt;
    d->position_ms = s->position_ms;
    d->cue_ms = s->cue_ms;
    d->cue_known = s->cue_known;
    d->speed_known = s->speed_known;
    d->speed = s->speed_known ? s->speed : mon_beat_fresh(d, at) ? d->beat_speed : 0;
    if (s->transport == MON_PLAY) d->stop_latched = false;
    if (s->transport >= MON_PAUSE) d->stop_latched = true;
    if (selected == player) clock_follow(selected, d->stop_latched);
    mon_master master = {.player=player,
        .role=!(s->known & MON_MASTER) ? MON_MASTER_UNKNOWN :
              !(s->flags & MON_MASTER) ? MON_MASTER_OTHER :
              s->transport == MON_PLAY ? MON_MASTER_READY : MON_MASTER_NO_GRID};
    record_master(&master, at, false);
    update_key(d);
}

void monitor_reply(const mon_request *reply, unsigned key, uint32_t now)
{
    if (reply->player < 1 || reply->player > 2) return;
    mon_deck *d = &decks[reply->player - 1];
    if (!online || !d->status_valid || mon_age(now, d->status_at) >= MON_STATUS_MS ||
        reply->player != request.player || reply->session != session ||
        reply->generation != d->generation || reply->token != request.token ||
        !same_identity(reply->identity, d->identity) || mon_age(now, request.at) >= MON_REQUEST_MS) {
        ++d->stale;
        return;
    }
    request.player = 0;
    if (key >= 24) { ++d->failed; d->metadata = MON_KEY_FAILED; return; }
    key_update(&d->key, key, d->speed, mon_mt(d));
    d->key_at = now;
    d->metadata = MON_KEY_DONE;
}

void monitor_request(mon_request *out) { *out = request; }
void monitor_policy(bool keep) { clock_policy(keep); }
void monitor_mute(bool mute) { clock_mute(mute); }
void monitor_override(void)
{
    decks[selected - 1].stop_latched = false;
    clock_follow(selected, false);
}
#endif
#endif
