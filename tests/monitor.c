#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "monitor.h"

void boot_at(uint16_t adc, uint32_t offset);
uint8_t *payload(void);
unsigned beat(void);
unsigned pins(void);
uint32_t advance(uint32_t target);
const uint32_t *clock_data(void);
const uint32_t *deck_data(unsigned p);
const uint32_t *pitch_data(void);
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
    assert(pitch_data()[0] == 0 && (int32_t)pitch_data()[1] == -14 && pitch_data()[4]);
    advance(500);
    deliver(2,1);
    ++s.sequence;
    ++s.identity.track;
    encode_deck(deck_payload_data(), &s);
    assert(deck_signal());
    advance(864);
    assert(!deck_data(2)[35] && !pitch_data()[4] && pitch_data()[2] == 0);
    advance(1000);
    deliver(2,2);
    advance(1260);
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
    advance(2010);
    assert(!front() && deck_data(1)[35] && deck_data(2)[35]);
    assert(read_edge_count() == 10 && !pins() && !clock_data()[10]);
    const uint32_t (*edges)[2] = edge_data();
    for (unsigned i = 0; i < 5; ++i) {
        assert(edges[2*i][0] == i*500 && edges[2*i][1] == (i%4 ? 1u : 3u));
        assert(edges[2*i+1][0] == i*500+10 && !edges[2*i+1][1]);
    }
    puts("PASS local MT debounce, deck selection, Auto handoffs, pitch glide, track change, expiry, reconnect and continuous gates");
}

static void key_reference(void)
{
    boot_at(3072, 0x7fffff00);
    status(2,11,1,2,1,MON_PLAY,7,0,1,0x10d0e5,0,-1,0,0);
    uint32_t r[8];
    memcpy(r,request_data(),sizeof r);
    answer(r,11);
    assert(pitch_data()[0] == 11 && pitch_data()[2] == 11 && !pitch_data()[4]);
    status(2,11,1,2,1,MON_PLAY,7,0,0,0x10d0e5,0,-1,0,0);
    assert(pitch_data()[0] == 0 && (int32_t)pitch_data()[1] == -14 &&
           pitch_data()[2] == 11 && pitch_data()[4]);
    advance(450);
    assert(pitch_data()[2] == 11 && pitch_data()[3] == 45 && pitch_data()[4]);
    status(2,11,1,2,1,MON_PLAY,7,0,0,0x10d0e5,450,-1,0,0);
    advance(860);
    assert(pitch_data()[2] == 0 && (int32_t)pitch_data()[3] == -14 && !pitch_data()[4]);
    status(2,11,1,2,1,MON_PLAY,7,0,0,0,860,-1,0,0);
    assert(pitch_data()[0] == KEY_UNKNOWN && pitch_data()[2] == KEY_UNKNOWN);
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
