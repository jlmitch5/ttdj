#ifdef TTDJ_DECK_MONITOR
#include "monitor.h"
#include "font.h"
#include "screen.h"
#ifdef TTDJ_MONITOR_SIM
void dac_set_value_noslew(uint8_t n, uint16_t v);
void dac_update_now(void);
#else
#include "dac.h"
#endif
#include <string.h>

void monitor_cv1_update(const mon_pitch *pitch)
{
    dac_set_value_noslew(0, monitor_cv1_code(pitch));
    dac_update_now(); // transmit all four DAC channels over SPI
}

#define FIELD(id, p, x, row, w) {MON_FIELD_##id, p, x, (row) * 8, w}
#define DECK(p, x) \
    FIELD(SELECTED, p, x, 1, 8), FIELD(PLAYER, p, x+8, 1, 14), \
    FIELD(MASTER, p, x+23, 1, 9), FIELD(NOTE, p, x+33, 1, 29), \
    FIELD(TRANSPORT, p, x+2, 2, 37), FIELD(POSITION, p, x+41, 2, 21), \
    FIELD(BPM, p, x+2, 3, 60), \
    FIELD(KEY, p, x+2, 4, 24), FIELD(CAMELOT, p, x+28, 4, 34), \
    FIELD(MT, p, x+2, 5, 30), FIELD(IF, p, x+33, 5, 29), \
    FIELD(EST, p, x+2, 6, 24), FIELD(CENTS, p, x+28, 6, 34)
static const mon_field layout[] = {
    FIELD(SOURCE, 0, 2, 0, 12), FIELD(CLOCK, 0, 18, 0, 21), FIELD(RATE, 0, 43, 0, 42),
    FIELD(HEALTH, 0, 0, 7, 128), FIELD(SOUNDING_KEY, 0, 91, 0, 36),
    DECK(1, 0), DECK(2, 65)
};
enum { N_FIELDS = sizeof layout / sizeof *layout, TEXT_SIZE = 19 };
static char wanted[N_FIELDS][TEXT_SIZE];
static uint8_t pixels[128 * 8], dirty = 0xff;
static unsigned line, scan = 8;
typedef struct { char *s; unsigned len; } writer;

static void label(writer *w, const char *s)
{
    while (*s && w->len < TEXT_SIZE - 1) w->s[w->len++] = *s++;
}

static void digit(writer *w, unsigned n)
{
    if (w->len < TEXT_SIZE - 1) w->s[w->len++] = '0' + n;
}

static void number(writer *w, unsigned n)
{
    if (n >= 10) number(w, n / 10);
    digit(w, n % 10);
}

static void bpm(writer *w, uint32_t value)
{
    if (!value) { label(w, "--"); return; }
    number(w, value / 100);
    label(w, ".");
    digit(w, value / 10 % 10);
    digit(w, value % 10);
}

static void cents_label(writer *w, int cents)
{
    label(w, cents < 0 ? "-" : "+");
    number(w, cents < 0 ? -cents : cents);
    label(w, "c");
}

static void health(writer *w, const mon_snapshot *s)
{
    switch (s->vbus.warning) {
    case VBUS_PENDING: label(w, "VBUS CHECK"); return;
    case VBUS_LOW: label(w, "VBUS LOW"); return;
    case VBUS_REPEATED: label(w, "VBUS REPEATED"); return;
    case VBUS_LOST: label(w, "VBUS LOST"); return;
    case VBUS_UNKNOWN: label(w, "VBUS UNKNOWN"); return;
    }
    if (!s->usb) { label(w, "USB LOST / WAIT"); return; }
    for (unsigned i = 0; i < 2; ++i) {
        if (s->deck[i].statuses && !s->deck[i].status_valid) {
            label(w, "STATUS LOST");
            return;
        }
    }
    if (s->master_wait) { label(w, "MASTER WAIT"); return; }
    unsigned first = s->clock.player - 1;
    for (unsigned j = 0; j < 2; ++j) {
        unsigned i = first ^ j;
        const mon_deck *d = &s->deck[i];
        if (d->beats && !mon_beat_fresh(d, s->now)) {
            label(w, "P"); digit(w, i + 1); label(w, " BEATS LOST");
            return;
        }
    }
    for (unsigned j = 0; j < 2; ++j) {
        unsigned i = first ^ j;
        const mon_deck *d = &s->deck[i];
        if (d->metadata >= MON_KEY_FAILED) {
            label(w, "P"); digit(w, i + 1);
            label(w, d->metadata == MON_KEY_TIMEOUT ? " KEY TIMEOUT" : " KEY FAILED");
            return;
        }
    }
    if (s->deck[0].status_valid && s->deck[1].status_valid) label(w, "STATUS OK");
    else label(w, s->deck[0].beats || s->deck[1].beats ? "PASSIVE / BEATS" : "WAITING FOR BEATS");
}

static void format(writer *w, const mon_snapshot *s, mon_field f)
{
    const mon_deck *d = &s->deck[f.player == 2];
    bool fresh = mon_beat_fresh(d, s->now);
    bool speed = d->speed_known ? d->speed != 0 : fresh && d->speed != 0;
    bool estimate = d->key.nearest != KEY_UNKNOWN && (speed || mon_mt(d));
    static const char *const states[] = {"WAIT", "ACQ", "LOCK", "HOLD", "SLEW", "MUTE"};
    static const char *const transports[] = {"--", "PLAY", "PAUSE", "CUE", "END", "EMPTY", "LOOP"};
    static const char *const notes[] = {"", "REV?", "JMP?", "JOG?", "LOOP?"};
    switch (f.id) {
    case MON_FIELD_SOURCE:
        label(w, s->auto_master ? "A" : "P");
        if (s->master_wait && !s->clock.period) label(w, "?");
        else digit(w, s->clock.player);
        break;
    case MON_FIELD_CLOCK: label(w, states[s->clock.state]); break;
    case MON_FIELD_RATE:
        bpm(w, s->clock.period ? ((6000000ULL << 16) + s->clock.period / 2) / s->clock.period : 0);
        label(w, " BPM");
        break;
    case MON_FIELD_SOUNDING_KEY:
        label(w, key_name(s->pitch.target));
        if (s->pitch.target != KEY_UNKNOWN && s->pitch.mt == 0) {
            label(w, " ");
            cents_label(w, s->pitch.target_cents);
        }
        break;
    case MON_FIELD_HEALTH: health(w, s); break;
    case MON_FIELD_SELECTED:
        if (f.player == s->clock.player && (!s->master_wait || s->clock.period)) label(w, ">");
        break;
    case MON_FIELD_PLAYER: label(w, "P"); digit(w, f.player); break;
    case MON_FIELD_MASTER: label(w, !(d->known & MON_MASTER) ? "?" : (d->flags & MON_MASTER) ? "M" : ""); break;
    case MON_FIELD_NOTE: label(w, notes[d->note]); break;
    case MON_FIELD_TRANSPORT: label(w, transports[d->transport]); break;
    case MON_FIELD_POSITION:
        if (fresh) { label(w, "B"); digit(w, d->position); } else label(w, "B?");
        break;
    case MON_FIELD_BPM: bpm(w, fresh ? d->bpm100 : 0); break;
    case MON_FIELD_KEY: label(w, key_name(d->key.original)); break;
    case MON_FIELD_CAMELOT: label(w, key_code(d->key.original)); break;
    case MON_FIELD_MT:
        label(w, mon_mt(d) ? "MT ON" : "MT OFF");
        if (mon_mt_local(d)) label(w, "*");
        break;
    case MON_FIELD_IF: label(w, mon_mt(d) ? "HELD" : "EST"); break;
    case MON_FIELD_EST: label(w, key_name(estimate ? d->key.nearest : KEY_UNKNOWN)); break;
    case MON_FIELD_CENTS:
        if (!estimate) { label(w, "--"); break; }
        cents_label(w, d->key.cents);
        break;
    }
}

void monitor_render(const mon_snapshot *s)
{
    for (unsigned i = 0; i < N_FIELDS; ++i) {
        char value[TEXT_SIZE];
        writer w = {.s=value};
        format(&w, s, layout[i]);
        value[w.len] = 0;
        if (strcmp(wanted[i], value)) {
            memcpy(wanted[i], value, w.len + 1);
            dirty |= 1u << (layout[i].y / 8);
        }
    }
}

static void raster(const mon_field *f, const char *s, uint8_t fg, uint8_t bg)
{
    unsigned x = f->x, end = x + f->w;
    if (f->id == MON_FIELD_HEALTH) x += (f->w - font_string_pixels(s)) / 2;
    // The pinned font's region clip draws before checking the next offset.
    // Measure each proportional glyph before touching a field boundary.
    for (; *s; ++s) {
        const glyph_t *g = &font_data[(unsigned char)*s - FONT_ASCII_OFFSET];
        unsigned width = FONT_CHARW - g->first - g->last;
        if (x + width > end) break;
        x += font_glyph(*s, pixels + x, 128, fg, bg) + 1;
    }
}

bool monitor_oled_step(void)
{
    if (scan < 8) {
        screen_draw_region(0, line * 8 + scan, 128, 1, pixels + scan * 128);
        ++scan;
        return true;
    }
    if (!dirty) return false;
    line = 0;
    while (!(dirty & (1u << line))) ++line;
    dirty &= ~(1u << line);
    uint8_t bg = line == 0 || line == 7 ? 15 : 0;
    memset(pixels, bg, sizeof pixels);
    if (!bg)
        for (unsigned y = 0; y < 8; ++y) pixels[y * 128 + 63] = 8;
    for (unsigned i = 0; i < N_FIELDS; ++i)
        if (layout[i].y == line * 8) raster(&layout[i], wanted[i], 15 - bg, bg);
    scan = 0;
    return true;
}

#ifdef TTDJ_MONITOR_SIM
const mon_field *monitor_field(unsigned i) { return i < N_FIELDS ? &layout[i] : 0; }
const char *monitor_value(unsigned i) { return i < N_FIELDS ? wanted[i] : ""; }
#endif
#endif
