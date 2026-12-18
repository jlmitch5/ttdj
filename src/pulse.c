#include "diagnostic.h"

// Foreground starts a pulse with interrupts masked. Only the 1 ms timer
// advances the countdown, including when USB goes quiet or disconnects.
enum { HIGH_TICKS = 10, GUARD_TICKS = 50 };
static volatile uint8_t remaining;

int pulse_start(uint8_t position)
{
    if (remaining || position < 1 || position > 4) return 0;
    remaining = GUARD_TICKS;
    set_triggers(1, position == 1);
    return 1;
}

void pulse_tick(void *unused)
{
    (void)unused;
    if (remaining && --remaining == GUARD_TICKS - HIGH_TICKS)
        set_triggers(0, 0);
}
