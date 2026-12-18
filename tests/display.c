// Run the real foreground loop with a scripted clock, knob and USB poll.
// Capture text at the font boundary. No AVR32 SDK, display or network I/O.
#include "compiler.h"
#include "diagnostic.h"
#include "xz-key.h"
#include <stdio.h>
#include <string.h>

typedef int softTimer_t;
typedef struct { unsigned w, h, len, y; uint8_t *data; } region;
static const unsigned _hardware_knob_ids[] = {0};
static const unsigned _hardware_gate_output_pins[] = {0,1,2,3};
#define _HARDWARE_GATE_OUTPUT_COUNT 4
static uint16_t knob = 1024;
static uint32_t ms = 0x80000000u - 700;
static char lines[8][22];
#ifdef TTDJ_OLED_HOLD
static unsigned draws;
#endif
#if defined(TTDJ_OLED_HOLD) || defined(TTDJ_OLED_SLICE)
static bool passive, fault;
#endif
#ifdef TTDJ_OLED_SLICE
static unsigned polls, last_work, writes, pending_y = 64;
static uint8_t *source;
static void screen_draw_region(unsigned x, unsigned y, unsigned w, unsigned h, uint8_t *data)
{
    assert(polls > last_work && x == 0 && w == 128 && h == 1);
    assert(y < 64 && y == pending_y && data == source + (y % 8) * 128);
    last_work = polls;
    pending_y = (y % 8 == 7) ? 64 : y + 1;
    ++writes;
}
#endif

static uint32_t get_ticks(void) { return ms; }
static void adc_convert(uint16_t (*values)[4]) { (*values)[0] = knob; }
static void capture(const region *r, const char *s)
{
#ifdef TTDJ_OLED_HOLD
    ++draws;
#endif
#ifdef TTDJ_OLED_SLICE
    assert(polls > last_work && pending_y == 64);
    last_work = polls;
    pending_y = r->y;
    source = r->data;
#endif
    assert(r->y % 8 == 0 && r->y < 64 && strlen(s) < sizeof lines[0]);
    strcpy(lines[r->y / 8], s);
}

#define sysclk_init() ((void)0)
#define init_gpio() ((void)0)
#define init_spi() ((void)0)
#define init_dacs() ((void)0)
#define init_adc() ((void)0)
#define irq_initialize_vectors() ((void)0)
#define INTC_register_interrupt(...) ((void)0)
#define timer_add(timer, ...) ((void)(timer))
#define init_tc() ((void)0)
#define cpu_irq_enable() ((void)0)
#define init_oled() ((void)0)
#define init_usb_host() ((void)0)
#define gpio_set_pin_high(pin) assert(0 && "metadata raised a gate")
#define gpio_set_pin_low(pin) ((void)(pin))
#define region_fill(...) ((void)0)
#define font_string_region_clip(r, s, ...) capture(r, s)
#define region_draw(...) ((void)0)
#include "../src/diagnostic.c"

#ifdef TTDJ_STAGE8B
static bench_tx_report report_tx;
void ecm_bench_poll(void)
{
#ifdef TTDJ_OLED_SLICE
    ++polls;
#endif
}

static void render(void)
{
    refresh(0);
#ifdef TTDJ_OLED_SLICE
    for (unsigned i = 0; i < 72; ++i) {
        ecm_bench_poll();
        oled_step();
    }
    assert(!dirty && scan == 8);
#endif
}
#endif

void ecm_snapshot(usb_display *d)
{
    *d = (usb_display){.speed="FS", .step="RX", .error="-"};
#if defined(TTDJ_OLED_HOLD) || defined(TTDJ_OLED_SLICE)
    if (passive) d->bench = "PASSIVE";
    if (fault) { d->error = "VBUS"; d->code = 1; }
#endif
#ifdef TTDJ_STAGE8B
    if (report_tx.attempted) {
        d->bench = "TX ERR";
        d->tx = report_tx;
        d->out_endpoint = 2;
        d->out_packet = 64;
    }
#endif
}

static void expect(const char *key, const char *detail)
{
    assert(!strcmp(lines[5], key));
    assert(!strcmp(lines[7], detail));
}

void ecm_poll(counters *c)
{
    static unsigned step;
    uint8_t other[sizeof xz_key];
#ifdef TTDJ_OLED_SLICE
    // Let the real main loop service RX and TX between display steps.
    assert(polls < 500);
    if (dirty || scan < 8) return;
    if (!step) assert(writes == 64 && polls == 72);
#endif
    switch (step++) {
    case 0:
        expect("KEY --", "DROP 0");
        assert(receive_key(c, xz_key, sizeof xz_key, clock_ms()));
        ms += 100;
        break;
    case 1:
        expect("KEY 10A Bm MT?", "IF OFF 5A Cm -14c");
        ms = (ms + 1300) & 0x7fffffffu; // age 1400, past board timer rollover
        break;
    case 2:
        expect("KEY 10A Bm MT?", "IF OFF 5A Cm -14c");
        memcpy(other, xz_key, sizeof other);
        other[42 + 8] = 1;
        assert(receive_key(c, other, sizeof other, clock_ms()));
        ms += 100;
        break;
    case 3:
        expect("KEY --", "DROP 0"); // P1 traffic cannot extend P2's 1500 ms lease
        assert(!c->key_valid);
        assert(receive_key(c, xz_key, sizeof xz_key, clock_ms()));
        ms += 1499;
        break;
    case 4:
        expect("KEY 10A Bm MT?", "IF OFF 5A Cm -14c");
        assert(receive_key(c, xz_key, sizeof xz_key, clock_ms()));
        knob = 0;
        ms += 100;
        break;
    case 5:
        assert(selected_player(c) == 1 && !c->key_valid);
        expect("KEY --", "DROP 0");
        puts("PASS Stage 7 OLED text, conditional estimate, 1499/1500 ms expiry, timer wrap and deck change");
#ifdef TTDJ_STAGE8B
        report_tx = (bench_tx_report){.attempted=true, .submit=ECM_TX_REJECTED};
        render();
        assert(!strcmp(lines[3], "Q11 NO CALLBACK") && !strcmp(lines[4], "MS0"));
        report_tx = (bench_tx_report){
            .attempted=true, .completed=true, .submit=ECM_TX_PENDING,
            .completion=ECM_TX_TIMEOUT, .usb_status=7, .bytes=64, .elapsed_ms=500,
            .progress="BANK", .timeout={.banks=1, .nak=true},
#ifdef TTDJ_DEFER_IN
            .rearm_step="BANK", .solo_ms=17,
#endif
        };
        render();
#ifdef TTDJ_DEFER_IN
#ifdef TTDJ_OLED_HOLD
        assert(!strcmp(lines[0], "TTDJ 8B H1 P1 ID00 ."));
#elif defined(TTDJ_OLED_SLICE)
        assert(!strcmp(lines[0], "TTDJ 8B I1 P1 ID00 ."));
#elif defined(TTDJ_REPORT)
        assert(!strcmp(lines[0], "TTDJ 8B R1 P1 ID00 ."));
#else
        assert(!strcmp(lines[0], "TTDJ 8B GAP P1 ID00 ."));
#endif
        assert(!strcmp(lines[6], "OUT2/64 17ms BANK"));
#endif
        assert(!strcmp(lines[1], "FS OK RX TX ERR"));
        assert(!strcmp(lines[3], "Q2 C5 USB7 BANK") && !strcmp(lines[4], "B64 MS500 D0 L0"));
        assert(!strcmp(lines[2], "ERR - 0 K1F0N1W0R0"));
        puts("PASS Stage 8B OLED transmit diagnostics");
#ifdef TTDJ_OLED_SLICE
        // No redraw for identical snapshots, even after leaving PASSIVE.
        writes = 0;
        render();
        assert(writes == 0);
        report_tx = (bench_tx_report){0};
        passive = true;
        render();
        assert(!strcmp(lines[1], "FS OK RX PASSIVE"));
        writes = 0;
        render();
        assert(writes == 0);
        refresh(1);
        assert(dirty == 1); // marker only
        ecm_bench_poll(); oled_step();
        ecm_bench_poll(); oled_step();
        assert(writes == 1);
        refresh(0); // newer title arrives during the previous transfer
        assert(dirty == 1);
        for (unsigned i = 0; i < 16; ++i) { ecm_bench_poll(); oled_step(); }
        assert(writes == 16 && pending_y == 64 && !dirty);
        assert(!strcmp(lines[0], "TTDJ 8B I1 P1 ID00 ."));
        fault = true;
        render();
        assert(writes == 32 && !strcmp(lines[2], "ERR VBUS 1"));
        fault = false;
        render();
        assert(writes == 48 && !strcmp(lines[2], "ERR - 0"));
        c->beat = (dj_beat){.position=1, .player=1, .bpm100=12700};
        c->beats = c->downbeats = 1;
        render();
        assert(!strcmp(lines[3], "PLAYER 1 BEAT 1") && !strcmp(lines[4], "BPM 127.00"));
        assert(!strcmp(lines[6], "TR1 1 TR2 1"));
        assert(writes == 72);
        puts("PASS I1 changed lines, one scanline per poll, interrupted update, faults and live beat display");
#endif
#ifdef TTDJ_OLED_HOLD
        report_tx = (bench_tx_report){0};
        passive = true;
        draws = 0;
        refresh(0);
        assert(draws == 8 && !strcmp(lines[3], "OLED HOLD") && !lines[7][0]);
        assert(!strcmp(lines[1], "FS OK RX PASSIVE") && !strcmp(lines[2], "ERR - 0"));
        c->beats = 1;
        for (unsigned i = 0; i < 700; ++i) refresh(i);
        assert(draws == 8);
        select_run(c, 1024);
        refresh(0);
        assert(draws == 16 && !strncmp(lines[0], "TTDJ 8B H1 P2", 13));
        fault = true;
        refresh(0);
        assert(draws == 24 && !strcmp(lines[2], "ERR VBUS 1"));
        fault = false;
        refresh(0);
        assert(draws == 32 && !strcmp(lines[3], "OLED HOLD"));
        passive = false;
        refresh(0);
        assert(draws == 40 && strcmp(lines[3], "OLED HOLD"));
        puts("PASS H1 no periodic OLED writes across 700 passive refreshes, player change and fault recovery");
#endif
#endif
        exit(0);
    default:
        abort();
    }
}
