// Exercise the real patched ASF UHC and diagnostic UHI. Only UHD is simulated.
#include "conf_usb_host.h"
#include "diagnostic.h"
#include "xz-key.h"
#include "../tools/key-relay.h"
#include <stdio.h>
#include <string.h>

static usb_setup_req_t setup;
static uint8_t *payload, *dma;
static uhd_callback_setup_end_t control;
static uhd_tagged_callback_t bulk;
static uint32_t rx_token;
static unsigned timeout_ms, pipes;
static counters counts = { .id=7 };
static int tr1, tr2;
static unsigned quarters, bars;
static uint32_t now, rise;
static unsigned reject_in;
static bool active_fixture, reject_out, unplug_on_clock;
static bool full_packet_in;
static unsigned out_submissions;
static struct transfer {
    uhd_tagged_callback_t done;
    uint8_t *data;
    unsigned left_ms, length;
    uint32_t token;
} out;

static uint8_t in_ep(void) { return active_fixture ? 0x85 : 0x83; }
static uint8_t out_ep(void) { return active_fixture ? 6 : 2; }
static unsigned in_mps(void) { return active_fixture && !full_packet_in ? 32 : 64; }

uint32_t clock_ms(void)
{
    if (unplug_on_clock) {
        unplug_on_clock = false;
        uhc_notify_connection(false);
    }
    return now;
}

static void finish_out(uhd_trans_status_t status, unsigned bytes)
{
    assert(out.done);
    struct transfer job = out;
    out = (struct transfer){0};
    job.done(1, out_ep(), status, bytes, job.token);
}

void set_triggers(int quarter, int downbeat)
{
    assert(!downbeat || quarter);
    assert(tr1 != quarter); // exactly one rise and one fall per pulse
    if (quarter) rise = now;
    else assert(now - rise == 10);
    tr1 = quarter;
    tr2 = downbeat;
    quarters += quarter;
    bars += downbeat;
}

static void ticks(unsigned n)
{
    while (n--) {
        ++now;
        if (out.done && !--out.left_ms) finish_out(UHD_TRANS_TIMEOUT, out.length);
        pulse_tick(NULL);
    }
}

void uhd_enable(void) {}
void uhd_disable(bool stop) { (void)stop; }
uhd_speed_t uhd_get_speed(void) { return UHD_SPEED_FULL; }
void uhd_send_reset(uhd_callback_reset_t cb) { cb(); }
void uhd_suspend(void) {}
void uhd_resume(void) {}
bool uhd_is_suspend(void) { return false; }
bool uhd_ep0_alloc(usb_add_t a, uint8_t s) { return a <= 1 && s == 64; }
bool uhd_ep_alloc(usb_add_t a, usb_ep_desc_t *ep)
{
    assert(a == 1 && ep->bEndpointAddress == (pipes ? out_ep() : in_ep()));
    assert(ep->wMaxPacketSize == (pipes ? 64 : in_mps()));
    ++pipes;
    return true;
}
void uhd_ep_free(usb_add_t a, usb_ep_t ep)
{
    if (a == 1 && ep == 255) {
        pipes = 0;
        if (bulk) bulk(a, in_ep(), UHD_TRANS_DISCONNECT, in_mps(), rx_token);
        bulk = NULL;
        if (out.done) finish_out(UHD_TRANS_DISCONNECT, out.length);
    }
}
bool uhd_setup_request(usb_add_t a, usb_setup_req_t *req, uint8_t *p,
                       uint16_t size, uhd_callback_setup_run_t run,
                       uhd_callback_setup_end_t done)
{
    assert(!control && !run && size >= req->wLength && a <= 1);
    setup = *req;
    payload = p;
    control = done;
    return true;
}
bool uhd_ep_run_tagged(usb_add_t a, usb_ep_t ep, bool short_packet, uint8_t *p,
                      iram_size_t n, uint16_t timeout, uhd_tagged_callback_t done,
                      uint32_t token)
{
    assert(a == 1 && (uintptr_t)p % 4 == 0);
    if (ep != in_ep()) {
        assert(active_fixture && ep == out_ep() && !out.done && p != dma);
        assert(n >= 60 && n <= 1514 && short_packet == (n % 64 == 0));
        assert(timeout == 500);
        if (reject_out) return false;
        ++out_submissions;
        out = (struct transfer){done, p, timeout, n, token};
        return true;
    }
    assert(!bulk && short_packet && n == in_mps() && p != out.data);
    if (reject_in && !--reject_in) return false;
    dma = p;
    timeout_ms = timeout;
    bulk = done;
    rx_token = token;
    return true;
}

static void reply_data(unsigned request, unsigned value, unsigned index,
                       const void *data, unsigned n, unsigned requested,
                       uhd_trans_status_t status)
{
    for (int i = 0; !control && i < 200; ++i) uhc_notify_sof(false);
    assert(control && setup.bRequest == request && setup.wValue == value &&
           setup.wIndex == index && setup.wLength == requested && n <= requested);
    assert(setup.bmRequestType == (request == 6 ? 128 : request == 11 ? 1 :
                                  request == 0x43 ? 0x21 : 0));
    if (n) memcpy(payload, data, n);
    uhd_callback_setup_end_t cb = control;
    control = NULL;
    cb(1, status, n);
}

static void reply(unsigned request, unsigned value, unsigned index,
                  const void *data, unsigned n, uhd_trans_status_t status)
{
    reply_data(request, value, index, data, n, n, status);
}

static uint8_t cfg[] = {
    9,2,0,0,2,7,0,128,92,
    9,4,4,0,1,2,6,0,0,
    5,0x24,6,4,6,
    13,0x24,15,1,0,0,0,0,0xea,5,0,0,0,
    7,5,0x81,3,16,0,10,
    9,4,6,0,0,10,0,0,0,
    9,4,6,3,2,10,0,0,0,
    7,5,2,2,64,0,0,
    7,5,0x83,2,64,0,0
};

static void enumerate(void)
{
    uint8_t dev[] = {18,1,0,2,0,0,0,64,0xda,11,0x53,0x81,13,49,0,0,0,2};
    uint8_t vendor[] = {9,2,18,0,1,9,0,128,92,9,4,0,0,0,255,0,0,0};
    cfg[2] = sizeof cfg;
    cfg[sizeof cfg - 12] = out_ep();
    cfg[sizeof cfg - 5] = in_ep();
    cfg[sizeof cfg - 3] = in_mps();
    uhc_notify_connection(true);
    reply(6,256,0,dev,8,0);
    reply(5,1,0,NULL,0,0);
    reply(6,256,0,dev,18,0);
    reply(6,512,0,vendor,9,0);
    reply(6,512,0,vendor,sizeof vendor,0);
    reply(6,513,0,cfg,9,0);
    reply(6,513,0,cfg,sizeof cfg,0);
}

static void connect_ecm(uhd_trans_status_t status)
{
    enumerate();
    assert(pipes == 2);
    reply(9,7,0,NULL,0,0);
    reply(11,3,6,NULL,0,0);
    reply(0x43,8,4,NULL,0,status);
    ecm_poll(&counts);
}

static void packet(const uint8_t *data, unsigned n, uhd_trans_status_t status)
{
    assert(bulk && n <= in_mps());
    if (data) memcpy(dma, data, n);
    uhd_tagged_callback_t done = bulk;
    bulk = NULL;
    done(1, in_ep(), status, n, rx_token);
    assert(!bulk);
    ecm_poll(&counts);
}

static void receive_frame(const uint8_t *frame, unsigned size)
{
    unsigned mps = in_mps();
    while (size >= mps) {
        packet(frame, mps, 0);
        size -= mps;
        frame += mps;
    }
    packet(frame, size, 0);
}

static void test_beats(void)
{
    // Receive the same eight UDP payloads as tools/send.py --beats via stdin.
    uint8_t frame[138] = {0};
    uint8_t *p = frame + 42;
    memset(frame, 255, 6);
    frame[12] = 8;
    frame[14] = 0x45;
    frame[17] = 124;
    frame[23] = 17;
    frame[36] = 0xc3;
    frame[37] = 0x51;
    frame[39] = 104;
    assert(selected_player(&counts) == 1);
    for (unsigned i = 0; i < 8; ++i) {
        assert(fread(p, 1, 96, stdin) == 96);
        if (!i) {
            // The same valid beat is ignored until we select player 2.
            packet(frame, 64, 0);
            packet(frame + 64, 64, 0);
            packet(frame + 128, 10, 0);
            assert(!counts.beats && !quarters && !bars);
            select_run(&counts, 1024);
            assert(selected_player(&counts) == 2);
        }
        unsigned before = counts.frames;
        packet(frame, 64, 0);
        packet(frame + 64, 64, 0);
        assert(counts.beats == i && counts.frames == before && timeout_ms && !tr1);
        packet(frame + 128, 10, 0);
        assert(counts.beats == i + 1 && counts.frames == before + 1);
        assert(counts.beat.player == 2 && counts.beat.position == i % 4 + 1);
        assert(counts.beat.bpm100 == 12000 && !timeout_ms && !counts.matches);
        assert(tr1 && tr2 == (i % 4 == 0));
        ticks(9);
        assert(tr1 && tr2 == (i % 4 == 0));
        if (!i) {
            // A duplicate cannot extend either high pulse or alter the counters.
            packet(frame, 64, 0);
            packet(frame + 64, 64, 0);
            packet(frame + 128, 10, 0);
            assert(counts.beats == 1 && counts.downbeats == 1);
        }
        ticks(1);
        assert(!tr1 && !tr2);
        ticks(39);
        assert(!pulse_start(1));
        ticks(451);
        assert(!tr1 && !tr2 && quarters == i + 1 && bars == i / 4 + 1);
        select_run(&counts, 1100);
        assert(counts.beats == i + 1);
    }
    assert(quarters == 8 && bars == 2 && counts.downbeats == 2);
    puts("PASS selective clock, TR1 x8, TR2 x2, 10 ticks high, duplicate guard and silence");
    assert(getchar() == EOF);
    // A separate key message updates the display while preserving the clock.
    uint8_t key[62] = {0};
    memcpy(key,frame,42);
    key[17] = 48;
    key[36] = 0xc0;
    key[37] = 1;
    key[39] = 28;
    encode_key(key + 42, 2, key_parse("Bm"), KEY_UNKNOWN, 147, 0x10cccd);
    for (unsigned i=0; i<sizeof key; ++i) assert(!receive_key(&counts,key,i,42));
    packet(key,sizeof key,0);
    assert(counts.key_valid && counts.key_time == now && counts.key.cents == -16);
    assert(!strcmp(key_code(counts.key.original),"10A") && !strcmp(key_name(counts.key.nearest),"Cm"));
    key[50] = 1;
    key[51] = KEY_UNKNOWN;
    packet(key,sizeof key,0);
    assert(counts.key_valid);
    key[50] = 2;
    packet(key,sizeof key,0);
    assert(!counts.key_valid && counts.beats == 8 && !tr1 && !tr2);
    puts("PASS P2 Bm metadata, separate MT-off estimate, P1 isolation, unload and no pulses");
    puts("PASS sender -> ECM 64+64+10 -> 8 beats, player 2, 120.00 BPM, 1-4 twice");

    dj_beat out = counts.beat;
    for (unsigned n = 0; n < sizeof frame; ++n) assert(!decode_beat(frame,n,&out));
    const unsigned bad[] = {0,12,14,17,20,23,37,39,42,52,42+31,42+32,42+35,42+95};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        frame[bad[i]] ^= 1;
        assert(!decode_beat(frame,sizeof frame,&out));
        frame[bad[i]] ^= 1;
    }
    p[33] = p[95] = 0x21;  // mixer
    assert(!decode_beat(frame,sizeof frame,&out));
    p[33] = p[95] = 1;
    p[92] = 5;
    assert(!decode_beat(frame,sizeof frame,&out));
    p[92] = 1;
    p[85] = 0;
    assert(!decode_beat(frame,sizeof frame,&out));
    p[85] = 0x21;
    assert(!decode_beat(frame,sizeof frame,&out));
    p[85] = 0x10;
    p[90] = p[91] = 0xff;
    assert(!decode_beat(frame,sizeof frame,&out));
    p[90] = p[91] = 0;
    assert(!decode_beat(frame,sizeof frame,&out));
    assert(out.player == 2 && out.position == 4 && out.bpm100 == 12000);
    p[90] = 0x2e;
    p[91] = 0xe0;
    p[86] = 0xcc;
    p[87] = 0xcd;  // 0x10cccd, +5%
    assert(decode_beat(frame,sizeof frame,&out));
    assert(out.bpm100 == 12600 && out.player == 1 && out.position == 1);
    puts("PASS beat truncation, framing, type, player, position, invalid tempo and +5% pitch");

    select_run(&counts, 4095);
    assert(selected_player(&counts) == 6 && !counts.beats && !counts.downbeats);
    select_run(&counts, 0);
    packet(frame, 64, 0);
    packet(frame + 64, 64, 0);
    packet(frame + 128, 10, 0);
    assert(tr1 && tr2 && counts.beats == 1 && counts.beat.bpm100 == 12600);
    uhc_notify_connection(false);
    ticks(10);
    assert(!tr1 && !tr2);
    ticks(1000);
    assert(quarters == 9 && bars == 3);
    puts("PASS deck change, disconnect while high and no free-running clock");
}

// Minimal classic beat, independent of the Python sender. Exercise the
// actual USB reassembly and dispatcher, including the final short packet.
static void beat_with_tx(unsigned player, unsigned position, unsigned bpm100,
                         bool broadcast, bool finish, uhd_trans_status_t status)
{
    uint8_t frame[138] = {
        [12]=8, [14]=0x45, [17]=124, [23]=17, [36]=0xc3,0x51, [39]=104
    };
    if (broadcast) memset(frame, 255, 6);
    else frame[0] = 2; // directed traffic must never clock the rack
    uint8_t *p = frame + 42;
    memcpy(p, "Qspt1WmJOL", 10);
    p[10] = 0x28;
    p[31] = 1;
    p[33] = p[95] = player;
    p[35] = 60;
    p[85] = 0x10;
    p[90] = bpm100 >> 8;
    p[91] = bpm100;
    p[92] = position;
    packet(frame, in_mps(), 0);
    if (finish) {
        assert(out.done && bulk && timeout_ms);
        finish_out(status, out.length);
        assert(bulk && timeout_ms);
    }
    receive_frame(frame + in_mps(), sizeof frame - in_mps());
}

static void beat(unsigned player, unsigned position, unsigned bpm100, bool broadcast)
{
    beat_with_tx(player, position, bpm100, broadcast, false, UHD_TRANS_NOERROR);
}

static void replay(bool mixed, uhd_trans_status_t outcome)
{
    counts = (counters){.id=25};
    quarters = bars = 0;
    connect_ecm(0);
    uint8_t outbound[128] = {0};
    unsigned submissions = out_submissions;
    if (active_fixture) assert(ecm_tx_enable());
    // Repeat the same 32 bars with and without unrelated traffic. Include
    // a pause, then resume at 127 BPM. Check every edge against its tick.
    for (unsigned i = 0; i < 128; ++i) {
        if (i == 64) ticks(2000);
        unsigned position = i % 4 + 1, bpm = i < 64 ? 12000 : 12700;
        uint32_t start = now;
        bool send = active_fixture && (!i || outcome == UHD_TRANS_NOERROR);
        if (send) assert(ecm_tx_submit(outbound, sizeof outbound) == ECM_TX_PENDING);
        beat_with_tx(2, position, bpm, true, send && outcome != UHD_TRANS_TIMEOUT, outcome);
        assert(tr1 && tr2 == (position == 1) && rise == start);
        ticks(5);
        if (mixed) {
            receive_frame(xz_key, sizeof xz_key);
            assert(counts.key_valid && counts.key_time == now && counts.key.cents == -14);
        }
        ticks(5);
        assert(!tr1 && !tr2);
        ticks(90);
        if (mixed) {
            beat(1, 1, 9000, true);
            beat(2, 1, 9000, false);
        }
        ticks((6000000 / bpm) - 100);
        assert(!tr1 && !tr2 && quarters == i + 1 && bars == i / 4 + 1);
        assert(counts.beats == quarters && counts.downbeats == bars);
        assert(counts.beat.player == 2 && counts.beat.position == position);
        assert(counts.beat.bpm100 == bpm && !counts.dropped && !counts.matches);
    }
    assert(counts.frames == (mixed ? 512 : 128));
    if (active_fixture) {
        assert(out_submissions - submissions == (outcome == UHD_TRANS_NOERROR ? 128 : 1));
        assert(ecm_tx_status() == (outcome == UHD_TRANS_NOERROR ? ECM_TX_SENT :
               outcome == UHD_TRANS_TIMEOUT ? ECM_TX_TIMEOUT : ECM_TX_STALL));
    } else assert(out_submissions == submissions);
    uhc_notify_connection(false);
    ecm_poll(&counts);
    assert(!counts.key_valid);
}

static void test_handoff(void)
{
    counts = (counters){.id=25};
    quarters = bars = 0;
    connect_ecm(0);
    beat(2, 1, 12000, true);
    packet(xz_key, sizeof xz_key, 0);
    select_run(&counts, 1100); // still P2
    assert(counts.key_valid && counts.beats == 1);
    select_run(&counts, 0);
    assert(!counts.key_valid && !counts.beats && !counts.downbeats && !counts.beat.bpm100);
    ticks(49);
    beat(1, 1, 12800, true);
    assert(!tr1 && !tr2 && !counts.beats && quarters == 1);
    ticks(1);
    beat(1, 3, 12800, true);
    assert(tr1 && !tr2 && counts.beats == 1 && quarters == 2 && bars == 1);
    ticks(50);
    select_run(&counts, 1024);
    packet(xz_key, sizeof xz_key, 0);
    assert(counts.key_valid);
    ticks(1);
    packet(xz_key, 32, 0); // truncated frame cannot refresh the key
    assert(counts.key_valid && counts.key_time == now - 1);
    uint8_t partial[64] = {0};
    packet(partial, sizeof partial, 0);
    uhc_notify_connection(false);
    connect_ecm(0);
    assert(!counts.key_valid && !tr1 && !tr2);
    beat(2, 4, 13200, true);
    assert(tr1 && !tr2 && counts.beats == 1 && counts.beat.bpm100 == 13200);
    ticks(50);
    uhc_notify_connection(false);
    puts("PASS P2/P1 handoff at ticks 49/50, key reset, partial USB frame discarded on reconnect");
}

static void test_queue_failure(void)
{
    usb_display d;
    counts = (counters){.id=25};
    quarters = bars = 0;
    connect_ecm(0);
    reject_in = 3; // fail rearming RX on the final chunk of a valid beat
    beat(2, 1, 12000, true);
    ecm_snapshot(&d);
    assert(!bulk && !strcmp(d.error, "QUEUE") && d.code == 3);
    assert(!counts.beats && !quarters && !bars && !tr1 && !tr2);
    uhc_notify_connection(false);
    connect_ecm(0);
    packet(xz_key, sizeof xz_key, 0);
    assert(counts.key_valid);
    reject_in = 1;
    packet(xz_key, sizeof xz_key, 0);
    assert(!bulk && !counts.key_valid && !quarters && !bars);
    uhc_notify_connection(false);
    connect_ecm(0);
    unplug_on_clock = true; // disconnect after RX rearm, while decoding a completed key
    packet(xz_key, sizeof xz_key, 0);
    assert(!bulk && !counts.key_valid && !quarters && !bars);
    puts("PASS failed RX rearm and disconnect during key dispatch invalidate before poll returns");
}

static void test_tx(void)
{
    uint8_t frame[1515];
    memset(frame, 0xa5, sizeof frame);
    connect_ecm(0);
    assert(ecm_tx_submit(frame, 60) == ECM_TX_DISABLED && !out.done);
    assert(ecm_tx_enable());
    assert(ecm_tx_submit(NULL, 60) == ECM_TX_INVALID);
    assert(ecm_tx_submit(frame, 59) == ECM_TX_INVALID);
    assert(ecm_tx_submit(frame, sizeof frame) == ECM_TX_INVALID);
    reject_out = true;
    assert(ecm_tx_submit(frame, 60) == ECM_TX_REJECTED);
    assert(ecm_tx_status() == ECM_TX_IDLE && bulk);
    reject_out = false;
    const unsigned lengths[] = {60, 63, 64, 65, 128, 1514};
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; ++i) {
        unsigned n = lengths[i];
        assert(ecm_tx_submit(frame, n) == ECM_TX_PENDING && out.length == n && bulk);
        frame[0] = 0;
        assert(ecm_tx_submit(frame, n) == ECM_TX_BUSY);
        for (unsigned j = 0; j < n; ++j) assert(out.data[j] == 0xa5);
        frame[0] = 0xa5;
        finish_out(UHD_TRANS_NOERROR, n);
        assert(ecm_tx_status() == ECM_TX_SENT);
    }
    assert(ecm_tx_submit(frame, 64) == ECM_TX_PENDING);
    struct transfer old_out = out;
    uhd_tagged_callback_t old_in = bulk;
    uint32_t old_token = rx_token;
    uhc_notify_connection(false);
    assert(!out.done && !bulk && ecm_tx_status() == ECM_TX_DISABLED);
    connect_ecm(0);
    assert(ecm_tx_submit(frame, 64) == ECM_TX_DISABLED && ecm_tx_enable());
    assert(ecm_tx_submit(frame, 64) == ECM_TX_PENDING);
    old_out.done(1, out_ep(), UHD_TRANS_DISCONNECT, 64, old_out.token);
    old_in(1, in_ep(), UHD_TRANS_TIMEOUT, in_mps(), old_token);
    ecm_poll(&counts);
    assert(ecm_tx_status() == ECM_TX_PENDING && out.done && bulk);
    finish_out(UHD_TRANS_NOERROR, 32);
    assert(ecm_tx_status() == ECM_TX_SHORT && !ecm_tx_enable());
    assert(ecm_tx_submit(frame, 64) == ECM_TX_SHORT && bulk);
    uhc_notify_connection(false);
    connect_ecm(0);
    assert(ecm_tx_enable() && ecm_tx_submit(frame, 128) == ECM_TX_PENDING);
    old_out = out;
    finish_out(UHD_TRANS_NOERROR, 128);
    assert(ecm_tx_submit(frame, 128) == ECM_TX_PENDING);
    old_out.done(1, out_ep(), UHD_TRANS_STALL, 128, old_out.token);
    assert(ecm_tx_status() == ECM_TX_PENDING);
    finish_out(UHD_TRANS_ABORTED, 128);
    assert(ecm_tx_status() == ECM_TX_ABORTED && bulk);
    uhc_notify_connection(false);
    connect_ecm(0);
    assert(ecm_tx_enable() && ecm_tx_submit(frame, 64) == ECM_TX_PENDING);
    ticks(499);
    assert(ecm_tx_status() == ECM_TX_PENDING && bulk);
    ticks(1);
    assert(ecm_tx_status() == ECM_TX_TIMEOUT && !out.done && bulk);
    uhc_notify_connection(false);
    puts("PASS independent DMA, OUT boundaries, busy, refusal, short, cancel, SOF deadline and stale callbacks");
}

#ifdef TTDJ_STAGE8B
static void bench_step(const char *state)
{
    usb_display d;
    ecm_snapshot(&d);
    assert(d.bench && !strcmp(d.bench, state));
}

static void bench_connect(const uint8_t *mac, bool invalid)
{
    connect_ecm(0);
    assert(!control && !out.done);
    ecm_bench_poll();
    const uint8_t lang[] = {4,3,0x11,0x04};
    reply_data(6, 0x0300, 0, lang, sizeof lang, 64, 0);
    uint8_t string[26] = {26,3};
    const char *hex = "02aBcD0123eF";
    for (unsigned i = 0; i < 12; ++i) string[2 + 2*i] = hex[i];
    if (invalid) string[3] = 1;
    reply_data(6, 0x0301, 0x0411, string, sizeof string, 64, 0);
    bench_step(invalid ? "MAC ERR" : "PASSIVE");
    usb_display d;
    ecm_snapshot(&d);
    assert(d.mac_valid == !invalid && !d.code && bulk && !out.done && !d.tx.attempted);
    assert(!d.tx.progress && !d.tx.timeout.banks);
    if (!invalid) assert(!memcmp(d.mac, mac, 6) && d.out_endpoint == out_ep());
}

static void mount_bench_offer(const uint8_t *offer)
{
    unsigned before = counts.frames;
    receive_frame(offer, 60);
    ecm_bench_poll();
    bench_step("ARM");
    ecm_poll(&counts);
    assert(!out.done && counts.frames == before + 1);
#ifdef TTDJ_DEFER_IN
    assert(!bulk);
#else
    assert(bulk);
#endif
}

static void expect_tx(ecm_tx_result submit, ecm_tx_result completion,
                      uhd_trans_status_t status, unsigned bytes, uint32_t ms)
{
    usb_display d;
    ecm_snapshot(&d);
    assert(d.tx.attempted && d.tx.submit == submit && d.tx.elapsed_ms == ms);
    assert(d.tx.completed == (submit == ECM_TX_PENDING));
    assert(d.tx.completion == completion && d.tx.usb_status == status && d.tx.bytes == bytes);
}

static void test_bench_tx_errors(const uint8_t *mac, const uint8_t *offer)
{
    bench_connect(mac, false);
    mount_bench_offer(offer);
    reply(0x43, 0x0c, 4, NULL, 0, 0);
    reject_out = true;
    ecm_bench_poll();
    reject_out = false;
    ecm_poll(&counts);
    assert(bulk && !timeout_ms);
    reply(0x43, 0x08, 4, NULL, 0, 0);
    bench_step("TX ERR");
    expect_tx(ECM_TX_REJECTED, ECM_TX_DISABLED, UHD_TRANS_NOERROR, 0, 0);
    assert(bulk && !out.done);
    uhc_notify_connection(false);

    const struct {
        uhd_trans_status_t status;
        ecm_tx_result result;
        unsigned bytes, ms;
    } failures[] = {
        {UHD_TRANS_STALL, ECM_TX_STALL, 64, 3},
        {UHD_TRANS_NOERROR, ECM_TX_SHORT, 32, 17},
        {UHD_TRANS_CRC, ECM_TX_ERROR, 64, 9},
        {UHD_TRANS_TIMEOUT, ECM_TX_TIMEOUT, 64, 500},
    };
    for (unsigned i = 0; i < sizeof failures / sizeof *failures; ++i) {
        bench_connect(mac, false);
        mount_bench_offer(offer);
        reply(0x43, 0x0c, 4, NULL, 0, 0);
        ecm_bench_poll();
        uint32_t token = out.token;
        ecm_out_progress(token, "BANK");
        ecm_out_progress(token - 1, "ZLP");
        if (failures[i].status == UHD_TRANS_TIMEOUT)
            ecm_out_timeout(token, (bench_out_snapshot){.banks=1, .nak=true});
        ticks(failures[i].ms);
        if (failures[i].status != UHD_TRANS_TIMEOUT)
            finish_out(failures[i].status, failures[i].bytes);
        ecm_poll(&counts);
        assert(bulk && !timeout_ms);
        ecm_bench_poll();
        reply(0x43, 0x08, 4, NULL, 0, 0);
        bench_step("TX ERR");
        expect_tx(ECM_TX_PENDING, failures[i].result, failures[i].status,
                  failures[i].bytes, failures[i].ms);
        ecm_out_progress(token, "DRAIN");
        ecm_out_timeout(token, (bench_out_snapshot){0});
        usb_display d;
        ecm_snapshot(&d);
        assert(!strcmp(d.tx.progress, "BANK"));
        assert(d.tx.timeout.banks == (failures[i].status == UHD_TRANS_TIMEOUT));
#ifdef TTDJ_REPORT
        uint8_t poll[60];
        memcpy(poll, offer, sizeof poll);
        poll[20] = 4;
        receive_frame(poll, sizeof poll); // Never re-enable a quarantined pipe.
        ecm_bench_poll();
#endif
        assert(bulk && !out.done);
        uhc_notify_connection(false);
    }
    puts("PASS bench TX diagnostic distinguishes refusal, stall, short, CRC and timeout");
}

#ifdef TTDJ_DEFER_IN
static void test_bench_gap(const uint8_t *mac, const uint8_t *offer)
{
    // Use the Realtek's observed 64-byte IN size for a one-packet offer.
    // The other fixture exercises the same path split across 32 + 28 bytes.
    active_fixture = false;
    bench_connect(mac, false);
    mount_bench_offer(offer);
    ticks(20);
    ecm_poll(&counts);
    assert(bulk && !timeout_ms && !out.done);
    reply(0x43, 0x0c, 4, NULL, 0, 0);
    ecm_bench_poll();
    reply(0x43, 0x08, 4, NULL, 0, 0);
    bench_step("GAP EXPIRED");
    assert(bulk && !out.done);
    uhc_notify_connection(false);
    active_fixture = true;

    bench_connect(mac, false);
    now = 0x7ffffff8u;
    mount_bench_offer(offer);
    ticks(3);
    reply(0x43, 0x0c, 4, NULL, 0, 0);
    ecm_poll(&counts);
    ecm_bench_poll();
    assert(out.done && !bulk);
    ecm_out_progress(out.token, "BANK");
    ticks(16);
    now &= 0x7fffffffu;
    ecm_poll(&counts);
    assert(out.done && !bulk);
    ticks(1);
    ecm_poll(&counts);
    assert(out.done && bulk && !timeout_ms);
    receive_frame(xz_key, sizeof xz_key);
    assert(counts.key_valid && bulk);
    ticks(483);
    ecm_bench_poll();
    reply(0x43, 0x08, 4, NULL, 0, 0);
    bench_step("TX ERR");
    usb_display d;
    ecm_snapshot(&d);
    assert(d.tx.solo_ms == 17 && !strcmp(d.tx.rearm_step, "BANK"));
    assert(bulk && !out.done && d.tx.elapsed_ms == 500);
    uhc_notify_connection(false);
    puts("PASS deferred IN, late filter skips OUT, 20 ms rearm across wrap and key reception during TX timeout");
}
#endif

#ifdef TTDJ_REPORT
static void test_reports(const uint8_t *offer, const uint8_t *request,
                         const uint8_t *response, const char *path)
{
    uint8_t poll[60];
    memcpy(poll, offer, sizeof poll);
    poll[20] = 4;
    enum { SUCCESS, REFUSED, STALLED, LATE, UNPLUG, NO_REPLY };
    for (unsigned test = SUCCESS; test <= NO_REPLY; ++test) {
        full_packet_in = test == SUCCESS;
        bench_connect(request + 6, false);
        receive_frame(poll, 60);
        ecm_bench_poll();
        bench_step("PASSIVE");
        mount_bench_offer(offer);
        reply(0x43, 0x0c, 4, NULL, 0, 0);
        ecm_bench_poll();
        ecm_out_progress(out.token, "DRAIN");
        ticks(3);
        finish_out(0, 64);
        ecm_poll(&counts);
        receive_frame(poll, 60); // Too early, even though OUT completed.
        if (test == NO_REPLY) ticks(5000);
        else receive_frame(response, 65);
        ecm_bench_poll();
        receive_frame(poll, 60);
        assert(bulk && !out.done);
        reply(0x43, 0x08, 4, NULL, 0, 0);
        const char *result = test == NO_REPLY ? "NO REPLY" : "RX1 OK";
        bench_step(result);
        const unsigned bad[] = {0,6,12,15,20,21,22,31,59};
        for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
            poll[bad[i]] ^= 1;
            receive_frame(poll, 60);
            poll[bad[i]] ^= 1;
            assert(bulk && !out.done && !control);
        }
        receive_frame(poll, 59);
        assert(bulk && !out.done);
        counts = (counters){.id=25, .frames=0x01020304, .dropped=5, .beats=256, .downbeats=64};
        unsigned before = out_submissions;
        reject_out = test == REFUSED;
        receive_frame(poll, 60);
        reject_out = false;
        ecm_bench_poll();
        assert(counts.frames == 0x01020305 && !control);
        if (test != REFUSED) {
            assert(!bulk && out.done && out.length == 64);
            uint8_t expected[64];
            memcpy(expected, request, 32);
            expected[20] = 5;
            const uint8_t body[32] = {
                1,test != NO_REPLY,2,3,0,64,0x67,2, in_ep(),in_mps(),out_ep(),64,
                0,3,0,3, 1,2,3,4, 0,0,0,5, 0,0,1,0, 0,0,0,64
            };
            memcpy(expected + 32, body, 32);
            assert(!memcmp(out.data, expected, 64));
            ecm_out_progress(out.token, "BANK");
            if (test == SUCCESS) {
                FILE *file = fopen(path, "wb");
                assert(file && fwrite(out.data, 1, 64, file) == 64 && !fclose(file));
            }
            if (test == UNPLUG) {
                uhc_notify_connection(false);
                assert(!bulk && !out.done);
                continue;
            }
            if (test == LATE) {
                ticks(19);
                ecm_poll(&counts);
                assert(!bulk);
                ticks(1);
                ecm_poll(&counts);
                assert(bulk && out.done && !timeout_ms);
                receive_frame(xz_key, sizeof xz_key);
                assert(counts.key_valid);
                unsigned edges = quarters;
                beat(2, 1, 12000, true);
                assert(tr1 && tr2 && quarters == edges + 1);
                ticks(480);
                assert(!out.done && !tr1 && !tr2 && quarters == edges + 1);
            } else finish_out(test == STALLED ? UHD_TRANS_STALL : UHD_TRANS_NOERROR, 64);
        }
        ecm_poll(&counts);
        ecm_bench_poll();
        assert(bulk && !timeout_ms && ecm_tx_status() == ECM_TX_DISABLED);
        receive_frame(poll, 60);
        ecm_bench_poll();
        assert(bulk && !out.done && !control && out_submissions == before + (test != REFUSED));
        bench_step(result);
        expect_tx(ECM_TX_PENDING, ECM_TX_SENT, UHD_TRANS_NOERROR, 64, 3);
        usb_display d;
        ecm_snapshot(&d);
        assert(d.tx.solo_ms == 3 && !strcmp(d.tx.progress, "DRAIN") && !strcmp(d.tx.rearm_step, "DONE"));
        uhc_notify_connection(false);
    }
    puts("PASS R1 exact report, peer/nonce/phase guards, one attempt, 20 ms rearm, clock/key during timeout, preserved OLED and reconnect");
}
#endif

static void test_bench(const char *fixture_path, const char *report_path)
{
    uint8_t offer[60], request[64], response[65];
    FILE *fixture = fopen(fixture_path, "rb");
    assert(fixture && fread(offer, 1, sizeof offer, fixture) == sizeof offer);
    assert(fread(request, 1, sizeof request, fixture) == sizeof request);
    assert(fread(response, 1, sizeof response, fixture) == sizeof response);
    assert(fgetc(fixture) == EOF && !fclose(fixture));
    counts = (counters){.id=25};
    quarters = bars = 0;

    bench_connect(request + 6, true);
    receive_frame(offer, sizeof offer);
    ecm_bench_poll();
    assert(!control && !out.done && bulk);
    uhc_notify_connection(false);

    bench_connect(request + 6, false);
    offer[22] ^= 1;
    receive_frame(offer, sizeof offer);
    ecm_bench_poll();
    assert(!control && !out.done && bulk);
    offer[22] ^= 1;
    mount_bench_offer(offer);
    reply(0x43, 0x0c, 4, NULL, 0, 0);
    ecm_bench_poll();
    assert(out.done && out.length == 64 && !memcmp(out.data, request, 64));
#ifdef TTDJ_DEFER_IN
    assert(!bulk);
    ticks(10);
    finish_out(0, 64);
    ecm_poll(&counts);
    assert(bulk && !timeout_ms);
    usb_display d;
    ecm_snapshot(&d);
    assert(d.tx.solo_ms == 10 && !strcmp(d.tx.rearm_step, "DONE"));
#endif
    beat(2, 1, 12000, true);
    assert(tr1 && tr2 && quarters == 1 && bars == 1);
    ticks(10);
    assert(!tr1 && !tr2);
    receive_frame(xz_key, sizeof xz_key);
    assert(counts.key_valid && counts.key.cents == -14);
    response[31] ^= 1;
    receive_frame(response, sizeof response);
    response[31] ^= 1;
#ifndef TTDJ_DEFER_IN
    finish_out(0, 64);
#endif
    ecm_bench_poll();
    bench_step("WAIT REPLY");
    assert(!control);
    receive_frame(response, sizeof response);
    receive_frame(response, sizeof response);
    ecm_bench_poll();
    bench_step("RESTORE");
    reply(0x43, 0x08, 4, NULL, 0, 0);
    bench_step("RX1 OK");
    expect_tx(ECM_TX_PENDING, ECM_TX_SENT, UHD_TRANS_NOERROR, 64, 10);
    receive_frame(offer, sizeof offer);
    ecm_bench_poll();
    assert(!control && !out.done && bulk && quarters == 1 && counts.key_valid);
    uhc_notify_connection(false);

    bench_connect(request + 6, false);
    mount_bench_offer(offer);
    reply(0x43, 0x0c, 4, NULL, 0, UHD_TRANS_STALL);
    ecm_poll(&counts);
    reply(0x43, 0x08, 4, NULL, 0, 0);
    bench_step("FILTER ERR");
    assert(!control && !out.done && bulk);
    uhc_notify_connection(false);

    bench_connect(request + 6, false);
    mount_bench_offer(offer);
    reply(0x43, 0x0c, 4, NULL, 0, 0);
    ecm_bench_poll();
    finish_out(0, 64);
    ecm_poll(&counts);
    ticks(4999);
    ecm_bench_poll();
    bench_step("WAIT REPLY");
    ticks(1);
    ecm_bench_poll();
    reply(0x43, 0x08, 4, NULL, 0, 0);
    bench_step("NO REPLY");
    assert(!out.done && bulk);
    uhc_notify_connection(false);

    bench_connect(request + 6, false);
    mount_bench_offer(offer);
    reply(0x43, 0x0c, 4, NULL, 0, 0);
    ecm_bench_poll();
    assert(out.done);
#ifdef TTDJ_DEFER_IN
    assert(!bulk);
#else
    assert(bulk);
#endif
    uhc_notify_connection(false);
    assert(!out.done && !bulk);
    bench_connect(request + 6, false);
    assert(!out.done && !control);
    uhc_notify_connection(false);
    puts("PASS Stage 8B descriptor MAC, passive boot, exact one-shot bytes, nonce/duplicates, clock/key, filter recovery, deadline and replug");
    test_bench_tx_errors(request + 6, offer);
#ifdef TTDJ_DEFER_IN
    test_bench_gap(request + 6, offer);
#endif
#ifdef TTDJ_REPORT
    assert(report_path);
    test_reports(offer, request, response, report_path);
#else
    (void)report_path;
#endif
}
#endif

int main(int argc, char **argv)
{
#ifndef TTDJ_STAGE8B
    (void)argc;
    (void)argv;
#endif
    usb_display d;
    uhc_start();
    cfg[22] = 5; // Union names a different interface
    enumerate();
    ecm_snapshot(&d);
    assert(!pipes && !control && d.code == UHC_ENUM_UNSUPPORTED);
    uhc_notify_connection(false);
    cfg[22] = 6;
    cfg[18] = 0; // malformed TLV
    enumerate();
    assert(!pipes && !control);
    uhc_notify_connection(false);
    cfg[18] = 5;
    connect_ecm(UHD_TRANS_STALL);
    ecm_snapshot(&d);
    assert(!bulk && !strcmp(d.step,"ALT") && d.code == UHD_TRANS_STALL);
    uhc_notify_connection(false);
    connect_ecm(0);
    ecm_snapshot(&d);
    assert(d.index == 1 && d.config == 7 && d.alt == 3 && !timeout_ms);
    puts("PASS configuration scan, Union, malformed descriptors, pipes, ALT and filter");

    // IPv4 options put the test ID across a packet boundary.
    uint8_t frame[80] = {0};
    memset(frame, 255, 6);
    frame[12] = 8;
    frame[14] = 0x4a;
    frame[17] = 57;
    frame[23] = 17;
    frame[56] = 192;
    frame[59] = 17;
    memcpy(frame + 62, "TTDJ-07-3", 9);
    packet(frame,64,0);
    assert(!counts.frames && timeout_ms);
    packet(frame+64,7,0);
    assert(counts.frames == 1 && counts.matches == 1 && counts.last == 3);
    for (unsigned n = 0; n < 71; ++n) assert(!match_frame(frame,n,7));
    assert(!match_frame(frame,71,8));
    const unsigned bad[] = {0,12,14,17,20,23,57,59,62,68,69};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        frame[bad[i]] ^= 1;
        assert(!match_frame(frame,71,7));
        frame[bad[i]] ^= 1;
    }
    // Ordinary IPv4 header and Ethernet padding, exact MPS then ZLP.
    memmove(frame+34,frame+54,17);
    frame[14] = 0x45;
    frame[17] = 37;
    packet(frame,64,0);
    packet(NULL,0,0);
    packet(frame,60,0);
    assert(counts.matches == 3 && counts.frames == 3 && !timeout_ms);
    select_run(&counts, 340);
    assert(counts.id == 8 && !counts.matches && !counts.last && counts.frames == 3);
    puts("PASS split frame, truncation, port, ID, lengths, fragments, padding, ZLP and knob");

    for (int i = 0; i < 25; ++i) packet(frame,64,0);
    packet(NULL,0,0);
    assert(counts.dropped == 1 && counts.frames == 3);
    packet(frame,64,0);
    packet(NULL,64,UHD_TRANS_TIMEOUT);
    ecm_snapshot(&d);
    assert(!bulk && d.code == UHD_TRANS_TIMEOUT);
    uhc_notify_connection(false);
    connect_ecm(0);
    packet(frame,64,0);
    uhc_notify_connection(false);
    connect_ecm(0);
    packet(frame,60,0);
    assert(counts.frames == 4 && !counts.matches);
    test_beats();
    assert(counts.dropped == 1);
    puts("PASS overflow, partial timeout, disconnect and reconnect");
    replay(false, UHD_TRANS_NOERROR);
    replay(true, UHD_TRANS_NOERROR);
    puts("PASS 32 bars twice, 128 TR1 / 32 TR2 each, pause, 120 -> 127 BPM, mixed traffic");
    test_handoff();
    test_queue_failure();
    assert(!out_submissions);
    active_fixture = true;
    test_tx();
    replay(true, UHD_TRANS_NOERROR);
    replay(true, UHD_TRANS_STALL);
    replay(true, UHD_TRANS_TIMEOUT);
    puts("PASS three TX-active 32-bar replays match the passive clock and key assertions");
#ifdef TTDJ_STAGE8B
    assert(argc == 2 || argc == 3);
    test_bench(argv[1], argv[2]);
#endif
}
