#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "monitor.h"

void boot_at(uint16_t adc, uint32_t offset);
void boot_empty(uint16_t adc, uint32_t offset);
void vbus_sense(unsigned high, unsigned host);
void vbus_fault(void);
const uint32_t *vbus_data(void);
unsigned cv_nonzero(void);
uint8_t *payload(void);
unsigned beat(void);
unsigned pins(void);
uint32_t advance(uint32_t target);
const uint32_t *clock_data(void);
const uint32_t *deck_data(unsigned p);
const uint32_t *pitch_data(void);
const uint16_t *cv_data(void);
const uint16_t *cv_target_data(void);
void monitor_cv_target(unsigned key, int cents);
void monitor_cv_commit(void);
const uint32_t *request_data(void);
const void *edge_data(void);
unsigned read_edge_count(void);
void edge_clear(void);
unsigned edge_overflow(void);
void set_link(unsigned up);
void rx_fault(void);
void status(unsigned p, unsigned load, unsigned source, unsigned slot,
    unsigned type, unsigned transport, unsigned known, unsigned flags, unsigned mt,
    int speed, unsigned position, int cue, unsigned motion, unsigned age);
void reply(unsigned player, unsigned session, unsigned generation, unsigned token,
    unsigned source, unsigned slot, unsigned type, unsigned track, unsigned key);
void mute(unsigned on);
void sample(void);
void turn(uint16_t adc);
unsigned front(void);
unsigned mt_target(void);
unsigned master_signal(unsigned p, unsigned role, unsigned handoff, uint32_t sequence);
uint8_t *deck_payload_data(void);
unsigned deck_signal(void);

static uint8_t packet[4][96];
static void deliver(unsigned p, unsigned n)
{
    memcpy(payload(), packet[n % 4], 96);
    payload()[0x21] = payload()[0x5f] = p;
    beat();
}

static void deliver_slow(unsigned p, unsigned bpm100, unsigned position, uint32_t speed)
{
    memcpy(payload(), packet[0], 96);
    uint8_t *q = payload();
    q[0x21] = q[0x5f] = p;
    q[0x5a] = bpm100 >> 8;
    q[0x5b] = bpm100;
    q[0x54] = speed >> 24;
    q[0x55] = speed >> 16;
    q[0x56] = speed >> 8;
    q[0x57] = speed;
    q[0x5c] = position;
    beat();
}

static void send_status(unsigned track, unsigned transport, unsigned age)
{
    status(2, track, 1, 2, 1, transport, 7, MON_SYNC, KEY_UNKNOWN, 0x10d0e5, 0, -1, 0, age);
}

static void answer(const uint32_t r[8], unsigned key)
{
    reply(r[0],r[1],r[2],r[3],r[4],r[5],r[6],r[7],key);
}

static void master_pair(unsigned p1, unsigned p2, unsigned handoff, uint32_t seq)
{
    assert(master_signal(1,p1,handoff,seq));
    assert(master_signal(2,p2,0,seq));
}

static void auto_master(void)
{
    boot_at(2048, 0x7fffff00);
    assert(clock_data()[14] && clock_data()[15] && !pins());
    assert(master_signal(1,MON_MASTER_READY,0,10));
    assert(master_signal(3,MON_MASTER_READY,0,11)); // invalid player, through ECM
    deliver(1,0); deliver(2,0);
    advance(500);
    deliver(1,1); deliver(2,1);
    assert(!clock_data()[7] && !clock_data()[16]); // other deck's role is unknown
    assert(master_signal(2,MON_MASTER_OTHER,0,10));
    assert(clock_data()[16] == 1 && !pins()); // the report never retroactively starts a gate
    for (unsigned t = 1000; t <= 2000; t += 500) {
        advance(t);
        master_pair(MON_MASTER_READY,MON_MASTER_OTHER,0,9+t/500);
        deliver(1,t/500); deliver(2,t/500);
    }
    assert(clock_data()[0] == 1 && clock_data()[1] == MON_LOCK && clock_data()[5] == 3);
    advance(2250);
    master_pair(MON_MASTER_READY,MON_MASTER_READY,1,14);
    assert(clock_data()[1] == MON_HOLD && !clock_data()[16]);
    advance(2500);
    deliver(1,5); deliver(2,5);
    advance(2600);
    master_pair(MON_MASTER_OTHER,MON_MASTER_READY,0,15);
    assert(clock_data()[0] == 1 && clock_data()[15] && clock_data()[16] == 2);
    advance(3000);
    deliver(1,6); deliver(2,6);
    assert(clock_data()[0] == 2 && clock_data()[1] == MON_SLEW && clock_data()[5] == 5);
    advance(3350);
    assert(clock_data()[1] == MON_HOLD && clock_data()[15]);
    master_pair(MON_MASTER_READY,MON_MASTER_OTHER,0,14); // reordered
    master_pair(MON_MASTER_OTHER,MON_MASTER_READY,0,15); // duplicate after TTL
    assert(deck_data(2)[3] == 2 && !clock_data()[16]);
    advance(3500);
    turn(1024);
    sample();
    assert(!clock_data()[14] && clock_data()[0] == 1);
    deliver(1,7); deliver(2,7);
    advance(4000);
    deliver(1,8); deliver(2,8);
    advance(4010);
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 14 && !pins());
    for (unsigned i = 0; i < 7; ++i) {
        assert(edges[2*i][0] == 1000 + i*500 && (edges[2*i][1] & 1));
        assert(edges[2*i+1][0] == 1010 + i*500 && !edges[2*i+1][1]);
    }
    rx_fault();
    turn(2048);
    sample();
    assert(clock_data()[14] && clock_data()[15] && !clock_data()[8] && !clock_data()[16]);
    assert(!master_signal(1,MON_MASTER_READY,0,16));
    set_link(1);
    master_pair(MON_MASTER_NO_GRID,MON_MASTER_OTHER,0,17);
    advance(4510);
    assert(clock_data()[5] == 8 && clock_data()[15] && !pins() && clock_data()[10] == 0);
    puts("PASS Auto Master wire status, known peer, overlapping claims, watchdog, stale sequence, manual override and no added edges");
}

static void manual_mt(void)
{
    // Boot held, contact bounce on both edges, wrap during a press, then hold.
    assert(!monitor_front_edge(true, 0x7fffff80));
    assert(!monitor_front_edge(false, 0x7fffffa0));
    assert(!monitor_front_edge(false, 0x7fffffc0));
    assert(!monitor_front_edge(true, 0x7fffffe0));
    assert(!monitor_front_edge(false, 0x7fffffe5));
    assert(!monitor_front_edge(true, 0x7ffffff8));
    assert(!monitor_front_edge(true, 11));
    assert(monitor_front_edge(true, 12));
    assert(!monitor_front_edge(true, 1100));
    assert(!monitor_front_edge(false, 1101));
    assert(!monitor_front_edge(true, 1104));
    assert(!monitor_front_edge(true, 1130));
    assert(!monitor_front_edge(false, 1140));
    assert(!monitor_front_edge(false, 1160));
    assert(!monitor_front_edge(true, 1200));
    assert(monitor_front_edge(true, 1220));

    boot_at(3072, 0x7fffff00);
    mon_deck_report s = {.identity={170,1,3,1}, .speed=0x10d0e5, .sequence=1,
        .player=2, .transport=MON_LOOPING, .key=11, .mt=KEY_UNKNOWN};
    encode_deck(deck_payload_data(), &s);
    assert(deck_signal());
    deliver(2,0);
    sample();
    assert(deck_data(1)[35] && deck_data(2)[35] && pitch_data()[0] == 11);
    advance(4);
    assert(front() == 2 && pins() == 3 && deck_data(1)[35] && !deck_data(2)[35]);
    assert(deck_data(2)[17] == KEY_UNKNOWN && deck_data(2)[36]);
    assert(pitch_data()[0] == 0 && (int32_t)pitch_data()[1] == -14 && pitch_data()[6]);
    advance(500);
    deliver(2,1);
    ++s.sequence;
    ++s.identity.track;
    encode_deck(deck_payload_data(), &s);
    assert(deck_signal());
    advance(864); sample();
    assert(!deck_data(2)[35] && pitch_data()[6] && pitch_data()[2] == 0);
    assert(cv_data()[0] == 4895);
    advance(1000);
    deliver(2,2);
    advance(1260); sample();
    assert(!deck_data(2)[5] && !deck_data(2)[35] && pitch_data()[0] == KEY_UNKNOWN);
    set_link(0); set_link(1);
    assert(!deck_data(2)[35] && !deck_data(2)[5]);
    turn(1024);
    assert(front() == 1 && !deck_data(1)[35] && !deck_data(2)[35]);
    turn(2048);
    assert(!front()); // No reports after reconnect.
    master_pair(MON_MASTER_OTHER,MON_MASTER_READY,0,1);
    assert(clock_data()[0] == 1 && clock_data()[15] && mt_target() == 2);
    assert(front() == 2 && deck_data(2)[35] && !deck_data(1)[35]);
    master_pair(MON_MASTER_READY,MON_MASTER_READY,0,2);
    assert(!front());
    master_pair(MON_MASTER_READY,MON_MASTER_OTHER,1,3);
    assert(!front());
    master_pair(MON_MASTER_NO_GRID,MON_MASTER_OTHER,0,4);
    assert(!clock_data()[16] && front() == 1 && deck_data(1)[35]);
    advance(2010); sample();
    assert(!front() && deck_data(1)[35] && deck_data(2)[35]);
    assert(read_edge_count() == 10 && !pins() && !clock_data()[10]);
    const uint32_t (*edges)[2] = edge_data();
    for (unsigned i = 0; i < 5; ++i) {
        assert(edges[2*i][0] == i*500 && edges[2*i][1] == (i%4 ? 1u : 3u));
        assert(edges[2*i+1][0] == i*500+10 && !edges[2*i+1][1]);
    }
    puts("PASS local MT debounce, deck selection, Auto handoffs, pitch glide, track change, expiry, reconnect and continuous gates");
}

static void cv1_reference(void)
{
    boot_at(3072, 0x7fffff00);
    assert(!cv_nonzero());
    status(2, 11, 1, 2, 1, MON_PLAY, 7, 0, 1, 0x100000, 0, -1, 0, 0);
    uint32_t r[8];
    memcpy(r, request_data(), sizeof r);
    answer(r, 9); // A minor, emitted at the A4 CV reference.
    sample();
    assert(pitch_data()[6] && cv_data()[0] == 6143);
    assert(!cv_data()[1] && !cv_data()[2] && !cv_data()[3]);
    status(2, 11, 1, 2, 1, MON_PLAY, 7, 0, 0, 0x100000, 0, -1, 0, 0);
    sample();
    // MT off at unity keeps the analyzed pitch-class voltage.
    assert(pitch_data()[6] && cv_data()[0] == 6143);
    status(2, 11, 1, 2, 1, MON_PLAY, 7, 0, 0, 0x10820d, 0, -1, 0, 0);
    sample();
    assert(pitch_data()[0] == 10 && (int32_t)pitch_data()[1] == -46);
    assert(pitch_data()[6] && cv_data()[0] == 6216);
    status(2, 11, 1, 2, 1, MON_PLAY, 7, 0, 1, 0x10820d, 0, -1, 0, 0);
    sample();
    assert(pitch_data()[0] == 9 && pitch_data()[6] && cv_data()[0] == 6143);
    status(2, 11, 1, 2, 1, MON_PLAY, 7, 0, 0, 0, 0, -1, 0, 0);
    sample();
    assert(!pitch_data()[6] && !cv_nonzero());
    // DAC targets are not physical output until the SPI refresh is sent.
    monitor_cv_target(9, 0);
    assert(cv_target_data()[0] == 6143 && !cv_nonzero());
    monitor_cv_commit();
    assert(cv_data()[0] == 6143);
    puts("PASS CV1 A4 reference: startup and invalid data low, MT-off unity and +6% held, CV2-4 low, physical DAC refresh required");
}

static void key_reference(void)
{
    boot_at(3072, 0x7fffff00);
    status(2,11,1,2,1,MON_PLAY,7,0,1,0x10d0e5,0,-1,0,0);
    uint32_t r[8];
    memcpy(r,request_data(),sizeof r);
    answer(r,11);
    sample();
    assert(pitch_data()[0] == 11 && pitch_data()[2] == 11 &&
           pitch_data()[4] == 0 && pitch_data()[6]);
    status(2,11,1,2,1,MON_PLAY,7,0,0,0x10d0e5,0,-1,0,0);
    sample();
    assert(pitch_data()[0] == 0 && (int32_t)pitch_data()[1] == -14 &&
           pitch_data()[2] == 11 && pitch_data()[4] && pitch_data()[6]);
    advance(450); sample();
    assert(pitch_data()[2] == 11 && pitch_data()[3] == 45 &&
           pitch_data()[4] && pitch_data()[6]);
    status(2,11,1,2,1,MON_PLAY,7,0,0,0x10d0e5,450,-1,0,0);
    advance(860); sample();
    assert(pitch_data()[2] == 0 && (int32_t)pitch_data()[3] == -14 &&
           !pitch_data()[4] && pitch_data()[6]);
    status(2,11,1,2,1,MON_PLAY,7,0,0,0,860,-1,0,0);
    sample();
    assert(pitch_data()[0] == KEY_UNKNOWN && pitch_data()[2] == KEY_UNKNOWN && !pitch_data()[6]);
    assert(!read_edge_count() && !pins());
    puts("PASS selected key evidence, 100 cents/sec pitch glide across timer wrap and no gates");
}
static void lock_recovery(void)
{
    boot_at(3072, 0);
    unsigned relock = 0;
    for (unsigned i = 0; i < 29; ++i) {
        unsigned at = i * 500 + (i == 8 ? 25 : i >= 12 ? 60 : 0);
        advance(at);
        deliver(2, i);
        const uint32_t *c = clock_data();
        if (i == 8) assert(c[1] == MON_LOCK && (int32_t)c[3] >= 24 * MON_FP);
        if (i == 12 || i == 13) assert(c[1] == MON_LOCK);
        if (i == 14) assert(c[1] == MON_SLEW);
        if (i > 14 && c[1] == MON_LOCK && !relock) relock = at;
    }
    assert(relock && relock - 6060 <= 5500);
    advance(14250);
    assert(!pins() && read_edge_count() == 58 && !edge_overflow());
    const uint32_t (*edges)[2] = edge_data();
    for (unsigned i = 0; i < 29; ++i) {
        assert((edges[2*i][1] & 1) && !edges[2*i+1][1]);
        assert(edges[2*i+1][0] - edges[2*i][0] == MON_HIGH_MS);
        if (i) {
            unsigned spacing = edges[2*i][0] - edges[2*i-2][0];
            assert(spacing >= 490 && spacing <= 510);
        }
    }
    printf("PASS single late beat keeps LOCK, sustained phase shift relocks in %u ms, no added edges\n",
           relock - 6060);
}

static void slow_playback_boundaries(void)
{
    // Below the intended 10 BPM floor, the beat is rejected and cannot start the clock.
    boot_at(3072, MON_TIME_MASK - 1000);
    deliver_slow(2, 999, 1, 0x100000);
    const uint32_t *low = deck_data(2);
    assert(low[0] == 0 && low[2] == 1 && !clock_data()[2] && !pins());
    // Exactly 10 BPM must acquire, survive the 31-bit timer wrap and lock.
    deliver_slow(2, 1000, 1, 0x100000);
    const uint32_t *c = clock_data();
    assert(c[2] && c[1] == MON_ACQ && c[5] == 1);
    advance(6000);
    deliver_slow(2, 1000, 2, 0x100000);
    advance(12000);
    deliver_slow(2, 1000, 3, 0x100000);
    advance(12010);
    c = clock_data();
    assert(c[1] == MON_LOCK && c[5] == 3 && c[6] == 1);
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 6 && !edge_overflow() && !pins());
    for (unsigned i = 0; i < 3; ++i) {
        assert(edges[2*i][0] == i * 6000);
        assert(edges[2*i][1] == (i == 0 ? 3u : 1u));
        assert(edges[2*i+1][0] == i * 6000 + 10 && !edges[2*i+1][1]);
    }

    // The old 30 BPM boundary must remain accepted.
    advance(12060);
    deliver_slow(2, 3000, 1, 0x100000);
    assert(deck_data(2)[0] == 4 && deck_data(2)[8] == 3000);

    // Corrupt speed and position reports are rejected at the decoder.
    edge_clear();
    unsigned invalid = deck_data(2)[2];
    deliver_slow(2, 1000, 1, 0);
    deliver_slow(2, 1000, 0, 0x100000);
    assert(deck_data(2)[2] == invalid + 2 && !read_edge_count() && !pins());
    puts("PASS slow playback lower bound, 31-bit wrap at 10 BPM and corrupt beat rejection");
}


static void selected_deck_baseline(void)
{
    // Selected-deck baseline at 120 BPM. P2 starts on beat one while P1 is
    // offset to beat three. The clock must follow only the selected deck.
    boot_at(3072, 0x7fffff00);
    mon_deck_report p1 = {.identity={101,1,2,1}, .speed=0x100000, .sequence=1,
        .player=1, .transport=MON_PLAY, .key=KEY_UNKNOWN, .mt=KEY_UNKNOWN};
    mon_deck_report p2 = {.identity={201,2,2,1}, .speed=0x100000, .sequence=1,
        .player=2, .transport=MON_PLAY, .key=KEY_UNKNOWN, .mt=KEY_UNKNOWN};
    encode_deck(deck_payload_data(), &p1);
    assert(deck_signal());
    encode_deck(deck_payload_data(), &p2);
    assert(deck_signal());
    for (unsigned i = 0; i < 15; ++i) {
        assert(advance(i * 500) == i * 500);
        deliver(1, i + 2);
        deliver(2, i);
    }
    assert(advance(7250) == 7250);
    p2.transport = MON_PAUSE;
    ++p2.sequence;
    encode_deck(deck_payload_data(), &p2);
    turn(1024);
    sample();
    assert(deck_signal());
    assert(clock_data()[0] == 1 && clock_data()[1] == MON_SLEW);
    assert(advance(7500) == 7500);
    deliver(1, 17);
    deliver(2, 15);
    assert(advance(7750) == 7750);
    turn(3072);
    sample();
    assert(clock_data()[0] == 2 && clock_data()[1] == MON_SLEW);
    assert(deck_data(2)[10] == MON_PAUSE);
    // P2 beats disappear; P1 continues but cannot take over.
    assert(advance(8000) == 8000);
    deliver(1, 18);
    deliver(2, 16);
    advance(8250);
    assert(deck_data(2)[30] && clock_data()[1] == MON_SLEW);
    for (unsigned t = 8500; t <= 10250; t += 500) {
        advance(t);
        deliver(1, t / 500 + 2);
    }
    advance(10250);
    assert(clock_data()[1] == MON_HOLD && !deck_data(2)[30]);
    for (unsigned t = 10500; t <= 15000; t += 500) {
        assert(advance(t) == t);
        deliver(1, t / 500 + 2);
        deliver(2, t / 500);
        if (t == 10500) assert(clock_data()[1] == MON_SLEW && deck_data(2)[30]);
    }
    advance(15250);
    sample();
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 62 && !edge_overflow() && !pins());
    for (unsigned i = 0; i < 31; ++i) {
        assert(edges[2*i][0] == i * 500);
        assert(edges[2*i][1] == (i % 4 ? 1u : 3u));
        assert(edges[2*i+1][0] == i * 500 + 10 && !edges[2*i+1][1]);
    }
    sample();
    const uint32_t *c = clock_data();
    assert(c[0] == 2 && c[5] == 31 && c[6] == 8);
    assert(!strcmp(monitor_value(0), "P2"));
    assert(!strcmp(monitor_value(1), "LOCK"));
    assert(!strcmp(monitor_value(2), "120.00 BPM"));
    puts("PASS selected-deck baseline: wire relay pause, source switches, continuous gates and HOLD");
}


static void relay_deck(void)
{
    boot_at(3072, 0x7fffff00);
    mon_deck_report p1 = {.identity={234,1,3,1}, .speed=0x100000, .sequence=100,
        .player=1, .transport=MON_LOOPING, .key=7, .mt=KEY_UNKNOWN};
    mon_deck_report p2 = {.identity={170,1,3,1}, .speed=987758, .sequence=UINT32_MAX,
        .player=2, .transport=MON_PLAY, .key=0, .mt=KEY_UNKNOWN};
    assert(!deck_data(1)[5] && !deck_data(2)[5]);
    encode_deck(deck_payload_data(), &p1);
    assert(deck_signal());
    encode_deck(deck_payload_data(), &p2);
    assert(deck_signal());
    assert(deck_data(1)[10] == MON_LOOPING && deck_data(1)[14] == 7);
    assert(deck_data(2)[10] == MON_PLAY && deck_data(2)[14] == 0 &&
           deck_data(2)[17] == KEY_UNKNOWN && deck_data(2)[22] == 3);
    deliver(2,0);
    advance(250);
    p2.sequence = 0; // The Mac's sequence also wraps.
    p2.transport = MON_PAUSE;
    encode_deck(deck_payload_data(), &p2);
    assert(deck_signal());
    assert(deck_data(2)[10] == MON_PAUSE && !deck_data(2)[24]);
    p1.sequence++;
    p1.identity.track = 235;
    p1.key = KEY_UNKNOWN;
    encode_deck(deck_payload_data(), &p1);
    assert(deck_signal());
    assert(deck_data(1)[13] == 235 && deck_data(1)[14] == KEY_UNKNOWN);
    p1.key = 7;
    p1.identity.track = 234;
    p1.sequence--; // Reordered report from before the load.
    encode_deck(deck_payload_data(), &p1);
    assert(deck_signal());
    assert(deck_data(1)[13] == 235 && deck_data(1)[3] == 1);
    ++p1.sequence;
    ++p1.sequence;
    encode_deck(deck_payload_data(), &p1);
    deck_payload_data()[15] = 1; // Unsupported protocol field.
    assert(deck_signal() && deck_data(1)[13] == 235);
    advance(500);
    deliver(2,1);
    advance(1000);
    assert(!deck_data(1)[5] && !deck_data(2)[5] && deck_data(2)[14] == KEY_UNKNOWN);
    deliver(2,2);
    advance(1010);
    assert(clock_data()[1] == MON_LOCK && !pins() && clock_data()[10] == 0);
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 6 && !edge_overflow());
    for (unsigned i = 0; i < 3; ++i) {
        assert(edges[2*i][0] == i * 500 && edges[2*i][1] == (i ? 1u : 3u));
        assert(edges[2*i+1][0] == i * 500 + 10 && !edges[2*i+1][1]);
    }
    rx_fault();
    assert(!deck_signal());
    set_link(1);
    p1.sequence = 0;
    encode_deck(deck_payload_data(), &p1);
    assert(deck_signal() && deck_data(1)[13] == 234 && clock_data()[1] == MON_HOLD);
    puts("PASS live relay ECM transport, key provenance, sequence wrap, stale/invalid frames, expiry and continuous gates");
}

static void wide_step(bool up)
{
    const unsigned slow = 3000, fast = 25000;
    unsigned old_ms = up ? 2000 : 240, new_ms = up ? 240 : 2000;
    unsigned change = 8 * old_ms, confirm = change + new_ms;
    boot_at(3072, MON_TIME_MASK - change - 100);
    for (unsigned i = 0; i < 8; ++i) {
        advance(i * old_ms);
        deliver_slow(2, up ? slow : fast, i % 4 + 1, 0x100000);
    }
    assert(clock_data()[1] == MON_LOCK);
    uint32_t before = clock_data()[2];
    advance(change);
    deliver_slow(2, up ? fast : slow, 1, 0x100000);
    assert(clock_data()[2] == before);
    advance(confirm);
    deliver_slow(2, up ? fast : slow, 2, 0x100000);
    assert(clock_data()[2] / MON_FP == new_ms);
    for (unsigned i = 2; i <= 9; ++i) {
        advance(change + i * new_ms);
        deliver_slow(2, up ? fast : slow, i % 4 + 1, 0x100000);
        if (i == 4) assert(clock_data()[1] == MON_LOCK);
    }
    advance(change + 9 * new_ms + 10);
    const uint32_t (*edges)[2] = edge_data();
    unsigned old_edges = confirm / old_ms + 1;
    assert(read_edge_count() == 2 * (old_edges + 8) && !pins() && !edge_overflow());
    for (unsigned i = 0; i < old_edges + 8; ++i) {
        unsigned at = i < old_edges ? i * old_ms : change + (i - old_edges + 2) * new_ms;
        unsigned pos = i < old_edges ? i : i - old_edges + 2;
        assert(edges[2*i][0] == at && edges[2*i][1] == (pos % 4 ? 1u : 3u));
        assert(edges[2*i+1][0] == at + 10 && !edges[2*i+1][1]);
    }
    printf("PASS WIDE %s: rate at %u ms, LOCK and correct TR2 at %u ms from change\n",
           up ? "30 to 250" : "250 to 30", new_ms, 4 * new_ms);
}

static void wide_rejections(void)
{
    boot_at(3072, 0);
    const unsigned rate = 12000, nominal = 0x100000, fast = 0x200000, slow = 0x40000;
    deliver_slow(2, rate, 1, nominal);
    advance(500); deliver_slow(2, rate, 2, nominal);
    advance(1000); deliver_slow(2, rate, 3, fast); // Unconfirmed.
    assert(clock_data()[2] == 500 * MON_FP);
    advance(1250); deliver_slow(2, rate, 4, slow); // Immediate reversal.
    assert(clock_data()[2] == 500 * MON_FP);
    advance(1500); deliver_slow(2, rate, 1, fast);
    advance(2000); deliver_slow(2, rate, 3, fast); // Beat two missing.
    assert(clock_data()[2] == 500 * MON_FP);
    advance(2350);
    dj_beat delayed = {.player=2, .position=4, .bpm100=24000};
    monitor_observe(&delayed, rate, fast, 2250);
    assert(clock_data()[2] == 500 * MON_FP); // Correct grid, stale delivery.
    advance(2500); deliver_slow(2, rate, 1, fast);
    assert(clock_data()[2] == 500 * MON_FP); // Stale beat cannot confirm as first sample.
    turn(1024); sample();
    deliver_slow(1, rate, 1, nominal);
    turn(3072); sample();
    advance(2750); deliver_slow(2, rate, 2, fast);
    assert(clock_data()[2] == 500 * MON_FP); // A prior selection cannot seed this one.
    for (unsigned t = 3000; t <= 6000; t += 500) {
        advance(t); deliver_slow(2, rate, (t / 500) % 4 + 1, nominal);
    }
    advance(6010);
    assert(clock_data()[1] == MON_LOCK && !pins());
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 26);
    for (unsigned i = 0; i < 13; ++i) {
        assert(edges[2*i][0] == i * 500 && edges[2*i][1] == (i % 4 ? 1u : 3u));
        assert(edges[2*i+1][0] == i * 500 + 10 && !edges[2*i+1][1]);
    }
    puts("PASS WIDE rejects single, reversed, missing, stale and previous-source confirmations");
}

static void bar_handoff(void)
{
    boot_at(1024, 0);
    for (unsigned i = 0; i <= 16; ++i) {
        unsigned at = i * 500;
        if (i == 6 || i == 13) {
            advance(i == 6 ? 2999 : 6001);
            turn(i == 6 ? 3072 : 1024);
            sample();
        }
        advance(at);
        deliver(1,i);
        deliver(2,i+2);
    }
    advance(8010);
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 34 && !pins());
    for (unsigned i = 0; i <= 16; ++i) {
        bool down = i == 0 || i == 4 || i == 8 || i == 10 || i == 14 || i == 16;
        assert(edges[2*i][0] == i * 500 && edges[2*i][1] == (down ? 3u : 1u));
        assert(edges[2*i+1][0] == i * 500 + 10 && !edges[2*i+1][1]);
    }
    puts("PASS equal-rate knob handoff preserves TR1 and aligns TR2 to each selected bar after lock");
}

static void startup_vbus(const char *scenario)
{
    boot_empty(3072, MON_TIME_MASK - 99);
    assert(!clock_data()[8] && !pins() && !cv_nonzero());
    assert(!strcmp(monitor_value(3), "USB LOST / WAIT"));
    deliver(2,0);
    assert(!deck_data(2)[0]);
    if (!strcmp(scenario, "--vbus-clean")) {
        advance(201);
        assert(!vbus_data()[0] && !vbus_data()[1]);
        set_link(1);
        deliver(2,0);
        assert(clock_data()[8] && pins() == 3 && !cv_nonzero());
        return;
    }
    if (!strcmp(scenario, "--vbus-runtime")) {
        set_link(1);
        deliver(2,0);
        assert(pins() == 3);
        advance(4); vbus_fault();
        sample();
        assert(!clock_data()[8] && !strcmp(monitor_value(3), "VBUS LOST"));
        advance(11);
        deliver(2,1);
        const uint32_t (*edges)[2] = edge_data();
        assert(read_edge_count() == 2 && edges[1][0] == 10 && !pins() && !cv_nonzero());
        assert(deck_data(2)[0] == 1 && clock_data()[1] == MON_HOLD);
        set_link(0);
        assert(!strcmp(monitor_value(3), "VBUS LOST"));
        set_link(1);
        assert(clock_data()[8] && !strcmp(monitor_value(3), "VBUS LOST"));
        return;
    }
    if (!strcmp(scenario, "--vbus-unplug")) {
        set_link(1);
        advance(125);
        set_link(0);
        sample();
        assert(!clock_data()[8] && !vbus_data()[1] && !pins() && !cv_nonzero());
        assert(!strcmp(monitor_value(3), "USB LOST / WAIT"));
        return;
    }
    if (!strcmp(scenario, "--vbus-late")) {
        advance(1001); vbus_fault();
        sample();
        assert(!strcmp(monitor_value(3), "VBUS LOST"));
        advance(1220); sample();
        assert(!strcmp(monitor_value(3), "VBUS LOST") && !clock_data()[8]);
        return;
    }
    vbus_sense(0, 1);
    advance(50); vbus_fault(); sample();
    assert(!strcmp(monitor_value(3), "VBUS CHECK"));
    assert(vbus_data()[1] == 1 && vbus_data()[2] == MON_TIME_MASK - 49);
    advance(249); sample();
    assert(!strcmp(monitor_value(3), "VBUS CHECK") && !clock_data()[8] && !pins());
    const char *label = "USB LOST / WAIT";
    if (!strcmp(scenario, "--vbus-low")) label = "VBUS LOW";
    else if (!strcmp(scenario, "--vbus-ambiguous")) {
        vbus_sense(1, 0); label = "VBUS UNKNOWN";
    } else {
        vbus_sense(1, 1);
        if (!strcmp(scenario, "--vbus-repeat")) {
            vbus_fault();
            assert(vbus_data()[1] == 2 && vbus_data()[2] == 149);
            label = "VBUS REPEATED";
        }
    }
    advance(250); sample();
    assert(!strcmp(monitor_value(3), label));
    advance(460); sample();
    deliver(2,0);
    assert(!strcmp(monitor_value(3), label) && !clock_data()[8] && !deck_data(2)[0]);
    assert(!read_edge_count() && !pins() && !cv_nonzero());
    set_link(1);
    assert(clock_data()[8] && !pins());
}

int main(int argc, char **argv)
{
    assert(fread(packet, 96, 4, stdin) == 4);
    if (argc == 2 && !strcmp(argv[1],"--auto-master")) {
        auto_master();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--key-reference")) {
        key_reference();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--cv1-reference")) {
        cv1_reference();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--lock-recovery")) {
        lock_recovery();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--deck-relay")) {
        relay_deck();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--manual-mt")) {
        manual_mt();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--selected-deck")) {
        selected_deck_baseline();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--slow-playback")) {
        slow_playback_boundaries();
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1],"--wide-up")) { wide_step(true); return 0; }
    if (argc == 2 && !strcmp(argv[1],"--wide-down")) { wide_step(false); return 0; }
    if (argc == 2 && !strcmp(argv[1],"--wide-rejections")) { wide_rejections(); return 0; }
    if (argc == 2 && !strcmp(argv[1],"--bar-handoff")) { bar_handoff(); return 0; }
    if (argc == 2 && !strncmp(argv[1],"--vbus-",7)) {
        startup_vbus(argv[1]);
        printf("PASS %s\n", argv[1]);
        return 0;
    }
    boot_at(3072, 0x7fffff00);
    assert(clock_data()[0] == 2 && !pins());
    deliver(1, 0);
    assert(deck_data(1)[0] == 1 && !pins());
    deliver(2, 0);
    assert(pins() == 3);
    deliver(2, 0);
    assert(deck_data(2)[1] == 1);
    payload()[0x5c] = 0;
    beat();
    assert(deck_data(2)[2] == 1);
    for (unsigned t = 500; t <= 12000; t += 500) {
        assert(advance(t) == t);
        if (t < 4000 || t >= 8000) deliver(2, t / 500);
        if (t == 1000) assert(clock_data()[1] == MON_LOCK);
        if (t == 4500) assert(clock_data()[1] == MON_HOLD);
    }
    advance(12250);
    const uint32_t (*edges)[2] = edge_data();
    assert(read_edge_count() == 50 && !edge_overflow() && !pins());
    for (unsigned i = 0; i < 25; ++i) {
        assert(edges[2*i][0] == i * 500 && edges[2*i][1] == (i % 4 == 0 ? 3u : 1u));
        assert(edges[2*i+1][0] == i * 500 + 10 && edges[2*i+1][1] == 0);
    }
    const uint32_t *c = clock_data();
    assert(c[5] == 25 && c[6] == 7 && c[10] == 0 && c[11] == 60);
    printf("Native outage trace: %u TR1, %u TR2, %u pin transitions, %u USB chunks, low pins.\n",
           c[5], c[6], read_edge_count(), c[11]);
    edge_clear();

    uint32_t old[8], live[8];
    send_status(11, MON_PLAY, 0);
    memcpy(old, request_data(), sizeof old);
    assert(old[0] == 2 && old[7] == 11);
    send_status(0, MON_UNLOAD, 0);
    answer(old, 9);
    assert(deck_data(2)[14] == KEY_UNKNOWN);
    send_status(12, MON_PLAY, 0);
    send_status(11, MON_PLAY, 0);
    memcpy(live, request_data(), sizeof live);
    assert(live[2] != old[2] && live[3] != old[3]);
    answer(old, 9);
    answer(live, 11);
    assert(deck_data(2)[3] == 2 && deck_data(2)[14] == 11 && deck_data(2)[15] == 11);
    assert(deck_data(2)[17] == KEY_UNKNOWN && deck_data(2)[35] && deck_data(2)[36]);
    send_status(11, MON_PAUSE, MON_STATUS_MS);
    assert(deck_data(2)[10] == MON_PLAY && deck_data(2)[3] == 3);
    send_status(11, MON_PAUSE, 0);
    assert(clock_data()[1] == MON_MUTE);
    advance(13250);
    assert(deck_data(2)[24] && !deck_data(2)[5] && clock_data()[5] == 25);
    send_status(11, MON_PLAY, 0);
    mute(1);
    advance(13600);
    assert(clock_data()[5] == 25);
    mute(0);
    rx_fault();
    assert(!clock_data()[8] && !deck_data(2)[5]);
    beat();
    advance(14010);
    assert(clock_data()[5] == 26 && !pins());
    set_link(1);
    answer(live, 11);
    assert(deck_data(2)[3] == 4 && clock_data()[10] == 0);
    puts("PASS independent decks, malformed/duplicate beats, 31-bit wrap, identity, expiry, mute and RX recovery");
}
