// Offline board. No imports from the browser, hardware or OS.
// A new WebAssembly instance provides power-on state, including file statics.
#include "compiler.h"
#include "diagnostic.h"
#include "font.h"
#ifdef TTDJ_DECK_MONITOR
#include "monitor.h"
#else
#include "xz-key.h"
#endif
#include <string.h>

#ifdef __wasm__
void *memcpy(void *dst, const void *src, size_t n)
{
    for (size_t i = 0; i < n; ++i) ((uint8_t *)dst)[i] = ((const uint8_t *)src)[i];
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    for (size_t i = 0; i < n; ++i) ((uint8_t *)dst)[i] = c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const uint8_t *p = a, *q = b;
    for (size_t i = 0; i < n; ++i)
        if (p[i] != q[i]) return p[i] - q[i];
    return 0;
}

int strncmp(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        int d = (unsigned char)a[i] - (unsigned char)b[i];
        if (d || !a[i]) return d;
    }
    return 0;
}

int strcmp(const char *a, const char *b) { return strncmp(a, b, SIZE_MAX); }
#endif

static uint8_t oled[128 * 64], gates[4];
#ifdef TTDJ_DECK_MONITOR
static uint16_t cv[4], physical_cv[4];
static bool sim_vbus_high = true, sim_host_mode = true;
#define Is_otg_vbus_high() sim_vbus_high
#define Is_otg_id_host() sim_host_mode
#define init_dacs() (memset(cv, 0, sizeof cv), memset(physical_cv, 0, sizeof physical_cv))
void dac_set_value_noslew(uint8_t n, uint16_t v) { cv[n] = v; }
void dac_update_now(void) { memcpy(physical_cv, cv, sizeof cv); }
#else
#define init_dacs()
#endif
static uint32_t now, elapsed;
static uint16_t knob;
static bool draw_enabled = true;
void region_fill(region *r, u8 c) { memset(r->data, c, r->len); }
void screen_draw_region(u8 x, u8 y, u8 w, u8 h, u8 *data)
{
    if (x + w > 128 || y + h > 64) __builtin_trap();
    for (unsigned i = 0; i < h; ++i)
        memcpy(oled + (y + i) * 128 + x, data + i * w, w);
}

// Keep the board-only startup code out of the linked module, as in tests/display.c.
typedef int softTimer_t;
static const unsigned _hardware_knob_ids[] = {0};
static const unsigned _hardware_gate_output_pins[] = {0,1,2,3};
#define _HARDWARE_GATE_OUTPUT_COUNT 4
#define gpio_set_pin_high(pin) (gates[pin] = 1)
#define gpio_set_pin_low(pin) (gates[pin] = 0)
// The unused physical loop sees a released active-low switch. The UI supplies
// debounced presses through the monitor adapter.
#define gpio_get_pin_value(pin) 1
static uint32_t get_ticks(void) { return now; }
#define adc_convert(values) ((*(values))[0] = knob)
#define sysclk_init()
#define init_gpio()
#define init_spi()
#define init_adc()
#define irq_initialize_vectors()
#define INTC_register_interrupt(...)
#define timer_add(timer, ...) ((void)(timer))
#define init_tc()
#define cpu_irq_enable()
#define init_oled()
#define init_usb_host()
#define main unused_board_main
#include "../../src/diagnostic.c"
#undef main
#include "../../src/ecm.c"

// A passive, already configured full-speed adapter. Only accept receive jobs.
#ifdef TTDJ_DECK_MONITOR
static unsigned tx_submissions;
#endif
bool uhd_ep_run_tagged(usb_add_t add, usb_ep_t ep, bool short_packet, uint8_t *buf,
                       iram_size_t n, uint16_t timeout, uhd_tagged_callback_t done,
                       uint32_t token)
{
    (void)timeout;
#ifdef TTDJ_DECK_MONITOR
    if (!(ep & 0x80)) ++tx_submissions;
#endif
    return add == address && ep == display.endpoint && short_packet &&
           buf == packet && n == sizeof packet && done == complete && token == rx_token;
}

static void inject(const uint8_t *data, unsigned size)
{
    unsigned n;
    do {
        if (!busy || !ready) __builtin_trap();
        n = size < sizeof packet ? size : sizeof packet;
        memcpy(packet, data, n);
        complete(address, display.endpoint, UHD_TRANS_NOERROR, n, rx_token);
        ecm_poll(&counts);
        data += n;
        size -= n;
    } while (n == sizeof packet);
}

#ifdef __wasm__
#define API(name) __attribute__((export_name(#name)))
#else
#define API(name)
#endif
API(screen) uint8_t *screen(void) { return oled; }
API(set_display) void set_display(int enabled) { draw_enabled = enabled != 0; }
API(pins) unsigned pins(void)
{
    return gates[0] | (gates[1] << 1) | (gates[2] << 2) | (gates[3] << 3);
}
API(turn) void turn(uint16_t adc) { knob = adc; }

enum { EDGE_CAPACITY = 128 };
static uint32_t edges[EDGE_CAPACITY][2];
static unsigned edge_count, overflow;
static unsigned previous_pins;
static void capture_edges(void)
{
    unsigned mask = pins();
    if (mask == previous_pins) return;
    previous_pins = mask;
    if (edge_count == EDGE_CAPACITY) { ++overflow; return; }
    edges[edge_count][0] = elapsed;
    edges[edge_count++][1] = mask;
}
API(edge_data) const void *edge_data(void) { return edges; }
API(edge_count) unsigned read_edge_count(void) { return edge_count; }
API(edge_clear) void edge_clear(void) { edge_count = 0; }
API(edge_overflow) unsigned edge_overflow(void) { return overflow; }

// Only the original 96-byte UDP payload is supplied by the replay.
static uint8_t frame[42 + 96] = {
    255,255,255,255,255,255, [12]=8, [14]=0x45, [17]=124, [23]=17,
    [36]=0xc3,0x51, [39]=104
};
API(payload) uint8_t *payload(void) { return frame + 42; }

#ifndef TTDJ_DECK_MONITOR
API(line) const char *line(unsigned i) { return wanted[i]; }
API(player) unsigned player(void) { return selected_player(&counts); }
API(run_id) unsigned run_id(void) { return counts.id; }
API(tr1) unsigned tr1(void) { return counts.beats; }
API(tr2) unsigned tr2(void) { return counts.downbeats; }
// Let regression tests observe the underlying state without parsing OLED text.
API(position) unsigned position(void) { return counts.beat.position; }
API(bpm100) unsigned bpm100(void) { return counts.beat.bpm100; }
API(original) unsigned original(void) { return counts.key_valid ? counts.key.original : KEY_UNKNOWN; }
API(estimate) unsigned estimate(void) { return counts.key_valid ? counts.key.nearest : KEY_UNKNOWN; }
API(cents) int cents(void) { return counts.key_valid ? counts.key.cents : 0; }
API(master_tempo) unsigned master_tempo(void) { return counts.key_valid ? counts.key.mt : KEY_UNKNOWN; }

// Mirror the 100 ms foreground cadence. Finish all queued scanlines in
// virtual time. Paused inspection can request an additional refresh.
API(sample) void sample(void)
{
    if (now - counts.key_time >= 1500) counts.key_valid = 0;
    select_run(&counts, knob);
    if (!draw_enabled) return;
    refresh(now / 500);
    while (dirty || scan < 8) oled_step();
}

API(link) void set_link(unsigned up)
{
    if (busy) complete(address, display.endpoint, UHD_TRANS_ABORTED, 0, rx_token);
    if (!up) {
        ecm_connection(false);
        ecm_poll(&counts);
        return;
    }
    ecm_connection(true);
    address = 1;
    active = ready = true;
    display = (usb_display){.speed="FS", .step="RX", .error="-", .index=1,
        .config=2, .data=1, .alt=1, .endpoint=0x81, .packet=64};
    tx_endpoint = 2;
    tx_mps = 64;
    bench_state = BENCH_PASSIVE;
    bench_result = "PASSIVE";
    ecm_poll(&counts);
}

API(boot) void boot(uint16_t adc)
{
    set_link(1);
    turn(adc);
    sample();
}

API(advance) uint32_t advance(uint32_t target_ms)
{
    while (now < target_ms && edge_count < EDGE_CAPACITY) {
        elapsed = ++now;
        pulse_tick(NULL);
        if (now % 100 == 0) sample();
        capture_edges();
    }
    return elapsed;
}

API(beat) unsigned beat(void)
{
    if (!ready || !busy) return 0;
    unsigned before = counts.beats;
    inject(frame, sizeof frame);
    capture_edges();
    return counts.beats != before ? pins() : 0;
}

API(key) void key(void) { if (ready && busy) inject(xz_key, sizeof xz_key); }
#else
#include "monitor-board.inc"
#endif
