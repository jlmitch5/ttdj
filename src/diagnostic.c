#include "compiler.h"
#include "intc.h"
#include "sysclk.h"
#include "conf_board.h"
#include "module.h"
#include "init_common.h"
#include "adc.h"
#include "dac.h"
#include "screen.h"
#include "font.h"
#include "diagnostic.h"
#include "timers.h"
#if defined(TTDJ_OLED_HOLD) || defined(TTDJ_OLED_SLICE)
#include <string.h>
#endif

static counters counts;
static softTimer_t pulse_timer;
#ifndef TTDJ_DECK_MONITOR
static uint8_t pixels[128 * 8];
static region row = { .w=128, .h=8, .len=sizeof pixels, .data=pixels };
#endif
#ifdef TTDJ_DECK_MONITOR
#include "monitor.h"
#else
static char text[22];
static unsigned pos;
#endif

uint32_t clock_ms(void) { return (uint32_t)get_ticks(); }

void set_triggers(int quarter, int downbeat)
{
    if (quarter) gpio_set_pin_high(_hardware_gate_output_pins[0]);
    else gpio_set_pin_low(_hardware_gate_output_pins[0]);
    if (downbeat) gpio_set_pin_high(_hardware_gate_output_pins[1]);
    else gpio_set_pin_low(_hardware_gate_output_pins[1]);
}

void set_run_output(mon_run_state run)
{
    if (run == MON_RUN_HIGH)
        gpio_set_pin_high(_hardware_gate_output_pins[2]);
    else
        gpio_set_pin_low(_hardware_gate_output_pins[2]);
}

#ifndef TTDJ_DECK_MONITOR
// Avoid libc formatting / heap use alongside interrupt-driven USB malloc.
static void label(const char *s)
{
    while (*s && pos < sizeof text - 1) text[pos++] = *s++;
}

static void number(uint32_t value)
{
    if (value >= 10) number(value / 10);
    if (pos < sizeof text - 1) text[pos++] = '0' + value % 10;
}

#ifdef TTDJ_OLED_SLICE
// Coalesce text changes without allocating a second pixel buffer. Each
// foreground pass either rasterizes one line or sends one scanline.
static char wanted[8][sizeof text];
static uint8_t dirty = 0xff;
static unsigned scan = 8;

static void oled_step(void)
{
    if (scan < 8) {
        screen_draw_region(0, row.y + scan, 128, 1, pixels + scan * 128);
        ++scan;
        return;
    }
    if (!dirty) return;
    unsigned line = 0;
    while (!(dirty & (1u << line))) ++line;
    // Clear before rendering so a newer snapshot can queue this line again
    // while its pixels are still being sent.
    dirty &= ~(1u << line);
    row.y = line * 8;
    region_fill(&row, 0);
    font_string_region_clip(&row, wanted[line], 0, 0, 15, 0);
    scan = 0;
}
#endif

static void draw(unsigned line)
{
    text[pos] = 0;
#ifdef TTDJ_OLED_SLICE
    if (strcmp(wanted[line], text)) {
        memcpy(wanted[line], text, pos + 1);
        dirty |= 1u << line;
    }
#else
    row.y = line * 8;
    region_fill(&row, 0);
    font_string_region_clip(&row, text, 0, 0, 15, 0);
    region_draw(&row);
#endif
    pos = 0;
}

static void show_key(uint8_t key)
{
    label(key_code(key)); label(" "); label(key_name(key));
}

static void refresh(unsigned tick)
{
    usb_display d;
    ecm_snapshot(&d);
#ifdef TTDJ_OLED_HOLD
    // Bench comparison only. Keep enumeration and faults visible. While
    // passive, draw once per player and skip all subsequent OLED work.
    static uint8_t held_player;
    bool hold = !d.code && !strcmp(d.error, "-") && d.bench &&
                !strcmp(d.bench, "PASSIVE") && !strcmp(d.step, "RX");
    uint8_t player = selected_player(&counts);
    if (hold && held_player == player) return;
    held_player = hold ? player : 0;
    label("TTDJ 8B H1 P");
#elif defined(TTDJ_OLED_SLICE)
    label("TTDJ 8B I1 P");
#elif defined(TTDJ_REPORT)
    label("TTDJ 8B R1 P");
#elif defined(TTDJ_DEFER_IN)
    label("TTDJ 8B GAP P");
#elif defined(TTDJ_STAGE8B)
    label("TTDJ 8B P");
#else
    label("TTDJ 8 P");
#endif
    number(selected_player(&counts));
#ifdef TTDJ_DEFER_IN
    label(" ID");
#else
    label(" ID ");
#endif
    if (counts.id < 10) label("0");
    number(counts.id);
    label(tick & 1 ? " *" : " ."); draw(0);
    label(d.speed); label(" OK "); label(d.step);
#ifdef TTDJ_STAGE8B
    if (d.bench && !d.code) { label(" "); label(d.bench); }
#endif
    draw(1);
    label("ERR "); label(d.error); label(" "); number(d.code);
#ifdef TTDJ_STAGE8B
    if (!d.code && d.tx.completion == ECM_TX_TIMEOUT) {
        label(" K"); number(d.tx.timeout.banks);
        label("F"); number(d.tx.timeout.frozen);
        label("N"); number(d.tx.timeout.nak);
        label("W"); number(d.tx.timeout.writable);
        label("R"); number(d.tx.timeout.out_ready);
    }
#endif
    draw(2);
#ifdef TTDJ_OLED_HOLD
    if (hold) {
        label("OLED HOLD"); draw(3);
        for (unsigned i = 4; i < 8; ++i) draw(i);
        return;
    }
#endif
#ifdef TTDJ_STAGE8B
    if (d.tx.attempted && (d.tx.submit != ECM_TX_PENDING || d.tx.completed)) {
        label("Q"); number(d.tx.submit);
        if (d.tx.completed) {
            label(" C"); number(d.tx.completion);
            label(" USB"); number(d.tx.usb_status);
            if (d.tx.progress) { label(" "); label(d.tx.progress); }
        } else label(" NO CALLBACK");
        draw(3);
        if (d.tx.completed) { label("B"); number(d.tx.bytes); label(" "); }
        label("MS"); number(d.tx.elapsed_ms);
        if (d.tx.completion == ECM_TX_TIMEOUT) {
            label(" D"); number(d.tx.timeout.dma_enabled);
            label(" L"); number(d.tx.timeout.remaining);
        }
        draw(4);
    } else
#endif
    if (counts.beats) {
        label("PLAYER "); number(counts.beat.player);
        label(" BEAT "); number(counts.beat.position); draw(3);
        uint32_t bpm = counts.beat.bpm100;
        label("BPM "); number(bpm / 100); label(".");
        if (bpm % 100 < 10) label("0");
        number(bpm % 100); draw(4);
    } else {
        label("IDX "); number(d.index); label(" CFG "); number(d.config); draw(3);
        label("C"); number(d.control); label(" D"); number(d.data);
        label(" A"); number(d.alt); label(" IN"); number(d.endpoint & 15);
        label("/"); number(d.packet); draw(4);
    }
    if (counts.key_valid) {
        label("KEY "); show_key(counts.key.original);
        label(counts.key.mt == 1 ? " MT ON" : counts.key.mt == 0 ? " MT OFF" : " MT?");
    }
#ifdef TTDJ_STAGE8B
    else if (!counts.beats && d.mac_valid) {
        static const char hex[] = "0123456789ABCDEF";
        label("MAC ");
        for (unsigned i = 0; i < sizeof d.mac; ++i) {
            text[pos++] = hex[d.mac[i] >> 4];
            text[pos++] = hex[d.mac[i] & 15];
        }
    }
#endif
    else label("KEY --");
    draw(5);
    if (counts.beats) {
        label("TR1 "); number(counts.beats);
        label(" TR2 "); number(counts.downbeats);
    }
#ifdef TTDJ_STAGE8B
    else if (d.out_packet) {
        label("OUT"); number(d.out_endpoint); label("/"); number(d.out_packet);
#ifdef TTDJ_DEFER_IN
        if (d.tx.rearm_step) {
            label(" "); number(d.tx.solo_ms); label("ms "); label(d.tx.rearm_step);
        }
#endif
    }
#endif
    else {
        label("MATCH "); number(counts.matches);
        label(" SEQ "); number(counts.last);
    }
    draw(6);
    if (counts.key_valid && counts.key.mt != 1 && counts.key.nearest != KEY_UNKNOWN) {
        label(counts.key.mt == 0 ? "EST " : "IF OFF ");
        show_key(counts.key.nearest);
        int cents = counts.key.cents;
        label(cents < 0 ? " -" : " +");
        number(cents < 0 ? -cents : cents); label("c");
    } else {
        label("DROP "); number(counts.dropped);
    }
    draw(7);
}

#endif

static void init_outputs(void)
{
    for (unsigned i = 0; i < _HARDWARE_GATE_OUTPUT_COUNT; ++i)
        gpio_set_pin_low(_hardware_gate_output_pins[i]);
    init_spi();
    init_dacs(); // reset_dacs writes zero to all four daisy-chained channels
}

int main(void)
{
    sysclk_init();
    init_gpio();
    init_outputs();
    init_adc();
    irq_initialize_vectors();
    // The front switch is polled in the foreground. No GPIO interrupts.
    INTC_register_interrupt(&irq_tc, APP_TC_IRQ, APP_TC_IRQ_PRIORITY);
#ifdef TTDJ_DECK_MONITOR
    timer_add(&pulse_timer, 1, monitor_tick, NULL);
#else
    timer_add(&pulse_timer, 1, pulse_tick, NULL);
#endif
    init_tc();
    cpu_irq_enable();
    init_oled();
    uint16_t values[4];
    adc_convert(&values);
#ifdef TTDJ_DECK_MONITOR
    monitor_select(values[_hardware_knob_ids[0]]);
    uint32_t previous = (clock_ms() - 100) & MON_TIME_MASK;
    ecm_power_start();
#else
    select_run(&counts, values[_hardware_knob_ids[0]]);
    refresh(0);
    uint32_t previous = 0;
#endif
    init_usb_host();

    for (;;) {
        uint32_t now = get_ticks();
#ifdef TTDJ_DECK_MONITOR
        ecm_poll(&counts);
        now = clock_ms();
        bool press = monitor_front_edge(!gpio_get_pin_value(NMI), now);
        if (press || mon_age(now, previous) >= 100) {
            previous = now;
            adc_convert(&values);
            monitor_select(values[_hardware_knob_ids[0]]);
            if (press) monitor_toggle_mt(now);
            monitor_service(now);
            mon_snapshot snapshot;
            monitor_snapshot(&snapshot, now);
            monitor_render(&snapshot);
            set_run_output(monitor_run_state());
            dac_set_value_noslew(0, monitor_cv1_code(&snapshot.pitch));
        }
        monitor_oled_step();
#else
        if (now - previous >= 100) {
            previous = now;
            // The pinned board timer wraps at 2^31 milliseconds.
            if (((now - counts.key_time) & 0x7fffffffU) >= 1500)
                counts.key_valid = 0;
            adc_convert(&values);
            select_run(&counts, values[_hardware_knob_ids[0]]);
            refresh(now / 500);
        }
        ecm_poll(&counts);
#ifdef TTDJ_STAGE8B
        ecm_bench_poll();
#endif
#ifdef TTDJ_OLED_SLICE
        oled_step();
#endif
#endif
    }
}
