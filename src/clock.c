#ifdef TTDJ_DECK_MONITOR
#include "compiler.h"
#include "monitor.h"

enum { MIN_BPM100 = 3000, MAX_BPM100 = 30000, TRACK_PHASE_DIVISOR = 8, SLEW_PHASE_DIVISOR = 4,
       CHANGE_DIVISOR = 50, LOCK_MS = 10, UNLOCK_MS = 15, LOCK_RATE_DIVISOR = 400,
       LOCK_BEATS = 3, UNLOCK_BEATS = 3 };

static struct {
    uint32_t period, at, tr1, tr2, local_beats;
    int32_t until, error;
    uint8_t player, state, next, run, guard;
    bool stop, manual, keep, bar_pending;
} clock = {.player=1};

static int32_t clip(int32_t n, int32_t limit)
{
    if (n < -limit) return -limit;
    return n > limit ? limit : n;
}

static uint32_t magnitude(int32_t n) { return n < 0 ? -n : n; }
static bool muted(void) { return clock.manual || (clock.stop && !clock.keep); }

static void edge(void)
{
    if (!muted() && !clock.guard) {
        bool down = clock.next == 1;
        set_triggers(1, down);
        clock.guard = MON_GUARD_MS;
        ++clock.tr1;
        clock.tr2 += down;
    }
    ++clock.local_beats;
    clock.next = clock.next % 4 + 1;
}

void monitor_tick(void *unused)
{
    (void)unused;
    if (clock.guard && --clock.guard == MON_GUARD_MS - MON_HIGH_MS)
        set_triggers(0, 0);
    if (!clock.period) return;
    if (clock.state != MON_HOLD &&
        mon_age(clock_ms(), clock.at) >= (clock.period + clock.period / 2 + MON_FP - 1) / MON_FP) {
        clock.state = MON_HOLD;
        clock.run = 0;
        clock.bar_pending = true;
    }
    clock.until -= MON_FP;
    if (clock.until <= 0) {
        clock.until += clock.period; // keep sub-tick remainder
        edge();
    }
}

void clock_follow(uint8_t player, bool stop)
{
    irqflags_t flags = cpu_irq_save();
    if (clock.player != player) {
        clock.player = player;
        if (clock.period) clock.state = MON_SLEW;
        clock.run = 0;
        clock.bar_pending = true;
    }
    clock.stop = stop;
    cpu_irq_restore(flags);
}

void clock_lost(void)
{
    irqflags_t flags = cpu_irq_save();
    if (clock.period) clock.state = MON_HOLD;
    clock.run = 0;
    clock.bar_pending = true;
    cpu_irq_restore(flags);
}

void clock_observe(const mon_deck *d, uint32_t at, bool jump, unsigned session)
{
    if (d->bpm100 < MIN_BPM100 || d->bpm100 > MAX_BPM100) return;
    // Keep the deck's full Q20 precision. All divisions and correction math
    // run here, outside the timer and outside the interrupt lock.
    uint64_t rate = (uint64_t)d->base * d->beat_speed;
    uint32_t target = ((6000000ULL << 36) + rate / 2) / rate;
    irqflags_t flags = cpu_irq_save();
    if (!ecm_monitor_current(session)) {
        cpu_irq_restore(flags);
        return;
    }
    uint32_t now = clock_ms();
    uint32_t delay = mon_age(now, at);
    if (!clock.period) {
        if (delay >= target / MON_FP / 2) {
            cpu_irq_restore(flags);
            return;
        }
        clock.at = at;
        clock.period = target;
        clock.until = target - delay * MON_FP;
        clock.state = MON_ACQ;
        clock.run = 1;
        clock.next = d->position;
        edge();
        cpu_irq_restore(flags);
        return;
    }
    if (delay > 3 * (clock.period / MON_FP)) {
        cpu_irq_restore(flags);
        return;
    }
    uint32_t period = clock.period, edge_serial = clock.local_beats;
    int32_t to_next = clock.until;
    unsigned run = clock.run, state = clock.state;
    cpu_irq_restore(flags);

    int32_t distance = to_next + (int32_t)(delay * MON_FP);
    int32_t p = (int32_t)period;
    int32_t error = (-distance) % p;
    if (error < -p / 2) error += p;
    bool nearest_next = distance <= p / 2;
    int32_t limit = p / CHANGE_DIVISOR;
    int32_t delta = clip((int32_t)target - p, limit);
    uint32_t grid_ms = (target + MON_FP / 2) / MON_FP;
    bool cadence = d->run >= 2 && d->beat_gap_ms < grid_ms + grid_ms / 4;
    bool tempo = magnitude((int32_t)target - p) <= target / LOCK_RATE_DIVISOR;
    uint32_t phase = magnitude(error);
    if (state == MON_LOCK) {
        // Count consecutive disagreements while locked. Source changes,
        // jumps and tempo shifts still begin reacquisition immediately.
        run = !cadence || phase > UNLOCK_MS * MON_FP ? run + 1 : 0;
        if (jump || !tempo || run == UNLOCK_BEATS) {
            state = MON_SLEW;
            run = 0;
        }
    } else {
        if (jump || state == MON_HOLD) state = MON_SLEW;
        run = !jump && cadence && tempo && phase <= LOCK_MS * MON_FP ? run + 1 : 0;
        if (run == LOCK_BEATS) {
            state = MON_LOCK;
            run = 0;
        }
    }
    int32_t correction = clip(error / (state == MON_LOCK ? TRACK_PHASE_DIVISOR : SLEW_PHASE_DIVISOR), limit);

    flags = cpu_irq_save();
    if (clock.local_beats == edge_serial && ecm_monitor_current(session)) {
        clock.at = at;
        clock.error = error;
        clock.state = state;
        clock.run = run;
        clock.period = period + delta;
        // Apply a phase nudge only to a future schedulable edge.
        int32_t earliest = (int32_t)clock.guard * MON_FP;
        if (earliest < MON_FP) earliest = MON_FP;
        if (clock.until > earliest) {
            int32_t adjust = correction;
            if (clock.until + adjust < earliest) adjust = earliest - clock.until;
            clock.until += adjust;
        }
        if (jump) clock.bar_pending = true;
        if (clock.bar_pending && state == MON_LOCK && d->position == 1) {
            clock.next = nearest_next ? 1 : 2;
            clock.bar_pending = false;
        }
    }
    cpu_irq_restore(flags);
}

void clock_snapshot(mon_clock *out, uint32_t now)
{
    irqflags_t flags = cpu_irq_save();
    bool mute = muted();
    *out = (mon_clock){.period=clock.period,
        .age=clock.period ? mon_age(now, clock.at) : UINT32_MAX,
        .tr1=clock.tr1, .tr2=clock.tr2, .local_beats=clock.local_beats,
        .error=clock.error, .player=clock.player, .state=mute ? MON_MUTE : clock.state,
        .position=clock.next, .muted=mute, .manual=clock.manual, .keep=clock.keep};
    cpu_irq_restore(flags);
}

#ifdef TTDJ_MONITOR_SIM
void clock_policy(bool keep)
{
    irqflags_t flags = cpu_irq_save();
    clock.keep = keep;
    cpu_irq_restore(flags);
}

void clock_mute(bool mute)
{
    irqflags_t flags = cpu_irq_save();
    clock.manual = mute;
    cpu_irq_restore(flags);
}
#endif
#endif
