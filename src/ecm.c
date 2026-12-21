#include "conf_usb_host.h"
#include "diagnostic.h"
#include <string.h>
#ifdef TTDJ_DECK_MONITOR
#include "monitor.h"
#ifndef TTDJ_MONITOR_SIM
#include "usbb_otg.h"
#endif
enum { VBUS_STARTUP_MS = 1000, VBUS_CHECK_MS = 200 };
static volatile uint32_t completed_at;
static volatile mon_vbus vbus;
static volatile bool startup_window, attached_seen, faulted_session;
static uint32_t usb_start_at;
#endif

// One directly attached device. ASF runs enumeration and completion in IRQ
// context. Only the foreground consumes packet[] and owns the frame buffer.
static volatile usb_display display = { .step="WAIT", .error="-", .speed="--" };
static uint8_t address;
static volatile bool active, busy, ready;
static volatile unsigned generation;
#ifdef TTDJ_DECK_MONITOR
// Called with interrupts locked at oscillator publication.
bool ecm_monitor_current(unsigned session) { return ready && session == generation; }
#endif
static volatile unsigned received;
static uint8_t packet[64] __attribute__((aligned(4)));
static uint32_t next_token, rx_token;

// ASF owns each buffer until its tagged completion, including on abort.
static uint8_t tx_frame[1514] __attribute__((aligned(4)));
static uint8_t tx_endpoint, tx_mps;
static unsigned tx_size;
static uint32_t tx_token;
static volatile bool tx_enabled;
static volatile ecm_tx_result tx_result;

#ifdef TTDJ_STAGE8B
static uint8_t mac_index;
static volatile enum {
    BENCH_START, BENCH_LANG, BENCH_MAC, BENCH_PASSIVE, BENCH_ARM,
    BENCH_OPEN, BENCH_SEND, BENCH_REPLY, BENCH_RESTORE, BENCH_DONE, BENCH_REPORT
} bench_state;
static const char *volatile bench_result;
static const char *restore_result;
static uint8_t descriptor[64], local_mac[6], peer_mac[6], nonce[4];
static uint32_t sent_at;
static volatile bench_tx_report bench_tx;
static bool reply_seen;
static bool bench_receive(const uint8_t *frame, unsigned size);
#ifdef TTDJ_REPORT
static bool report_poll(const uint8_t *frame, const counters *counts);
#endif

#ifdef TTDJ_DEFER_IN
// Each permitted OUT gets a short scheduling window including any filter setup.
// Leave the normal RX job alone until its final packet has completed.
static bool defer_in;
static uint32_t offer_at;

static bool window_open(void)
{
    return defer_in && ((clock_ms() - offer_at) & 0x7fffffffu) < 20;
}
#endif

// Called from the pinned USBB driver before it releases the tagged job.
static bool bench_owns_out(uint32_t token)
{
    return token == tx_token && tx_result == ECM_TX_PENDING &&
           (bench_state == BENCH_SEND || bench_state == BENCH_REPLY);
}

void ecm_out_progress(uint32_t token, const char *step)
{
    if (bench_owns_out(token)) bench_tx.progress = step;
}

void ecm_out_timeout(uint32_t token, bench_out_snapshot snapshot)
{
    if (bench_owns_out(token)) bench_tx.timeout = snapshot;
}
#endif

static void fail(const char *error, uint8_t code)
{
    active = ready = false;
    display.error = error;
    display.code = code;
}

#ifdef TTDJ_DECK_MONITOR
void ecm_power_start(void)
{
    usb_start_at = clock_ms();
    startup_window = true;
}

void ecm_vbus_snapshot(mon_vbus *out)
{
    irqflags_t flags = cpu_irq_save();
    *out = vbus;
    cpu_irq_restore(flags);
}

// The foreground holds the IRQ lock across the deadline, live sense and
// warning update. A newer callback cannot be cleared by this check.
static void check_vbus(void)
{
    if (!startup_window && vbus.warning != VBUS_PENDING) return;
    uint32_t now = clock_ms();
    if (mon_age(now, usb_start_at) >= VBUS_STARTUP_MS) startup_window = false;
    if (vbus.warning != VBUS_PENDING || mon_age(now, vbus.at) < VBUS_CHECK_MS) return;
    if (!Is_otg_id_host()) {
        vbus.warning = VBUS_UNKNOWN;
        faulted_session = true;
        fail("USB ID", 1);
    } else if (!Is_otg_vbus_high()) {
        vbus.warning = VBUS_LOW;
        faulted_session = true;
        fail("VBUS", 1);
    } else {
        vbus.warning = VBUS_OK;
    }
}
#endif

void ecm_snapshot(usb_display *out)
{
    irqflags_t flags = cpu_irq_save();
    *out = display;
#ifdef TTDJ_STAGE8B
    out->bench = bench_result;
    out->tx = bench_tx;
    memcpy(out->mac, local_mac, sizeof local_mac);
    out->mac_valid = (local_mac[0] | local_mac[1] | local_mac[2] |
                      local_mac[3] | local_mac[4] | local_mac[5]) != 0;
    if (ready) {
        out->out_endpoint = tx_endpoint;
        out->out_packet = tx_mps;
    }
#endif
    cpu_irq_restore(flags);
}

void ecm_connection(bool present)
{
    ++generation;
    active = ready = tx_enabled = false;
#ifdef TTDJ_DECK_MONITOR
    if (present) {
        attached_seen = true;
        faulted_session = false;
    } else if (vbus.warning == VBUS_PENDING) {
        vbus.warning = VBUS_LOST;
    }
#endif
#ifdef TTDJ_STAGE8B
    bench_state = BENCH_START;
    bench_result = NULL;
    bench_tx = (bench_tx_report){0};
#ifdef TTDJ_DEFER_IN
    defer_in = false;
#endif
    memset(local_mac, 0, sizeof local_mac);
#endif
    if (present) {
        received = sizeof packet + 1;
        display = (usb_display){ .step="PLUG", .error="-", .speed="--" };
    } else {
        fail("UNPLUG", UHD_TRANS_DISCONNECT);
    }
}

void ecm_speed(uhd_speed_t speed)
{
    display.speed = speed == UHD_SPEED_FULL ? "FS" :
                    speed == UHD_SPEED_LOW ? "LS" : "HS";
    display.step = "RESET";
}

void ecm_scan(uint8_t index)
{
    display.step = "DEVICE";
    display.index = index;
    display.config = display.endpoint = display.packet = 0;
    display.control = display.data = display.alt = 0;
}

void ecm_enum(uhc_enum_status_t status)
{
    if (status != UHC_ENUM_SUCCESS)
        fail(status == UHC_ENUM_UNSUPPORTED ? "NO ECM" : "ENUM", status);
}

void ecm_mode(bool host)
{
    if (host) {
        display.step = "HOST";
        display.error = "-";
        display.code = 0;
    } else {
#ifdef TTDJ_DECK_MONITOR
        if (vbus.warning == VBUS_PENDING) vbus.warning = VBUS_UNKNOWN;
#endif
        fail("USB ID", 1);
    }
}

void ecm_clock_error(void) { fail("CLOCK", 1); }
void ecm_power_error(void)
{
#ifdef TTDJ_DECK_MONITOR
    vbus.at = clock_ms();
    if (vbus.count < UINT32_MAX) ++vbus.count;
    if (vbus.count == 1 && startup_window && !attached_seen &&
        mon_age(vbus.at, usb_start_at) < VBUS_STARTUP_MS) {
        vbus.warning = VBUS_PENDING;
        return;
    }
    vbus.warning = vbus.count > 1 ? VBUS_REPEATED : VBUS_LOST;
    faulted_session = true;
#endif
    fail("VBUS", 1);
}

void ecm_stop(uhc_device_t *dev)
{
    (void)dev;
    active = ready = tx_enabled = false;
    ++generation;
}

// Find a CDC Ethernet control interface with an Ethernet functional
// descriptor and Union slave. Do not assume descriptor or interface order.
static bool discover(uint8_t *cfg, unsigned len, usb_ep_desc_t **in, usb_ep_desc_t **out,
                     const uint8_t **ether)
{
    if (len < 9 || cfg[0] != 9 || !cfg[5]) return false;
    uint8_t *end = cfg + len;
    for (uint8_t *p = cfg + 9; p < end; p += p[0]) {
        if (end - p < 2 || p[0] < 2 || p[0] > end - p ||
            (p[1] == 4 && p[0] < 9) || (p[1] == 5 && p[0] < 7)) return false;
    }
    for (uint8_t *c = cfg + 9; c < end; c += c[0]) {
        if (c[1] != 4 || c[3] || c[5] != 2 || c[6] != 6 || c[7]) continue;
        int slave = -1;
        const uint8_t *ethernet = NULL;
        for (uint8_t *f = c + c[0]; f < end && f[1] != 4; f += f[0]) {
            if (f[1] != 0x24 || f[0] < 3) continue;
            if (f[2] == 6 && f[0] >= 5 && f[3] == c[2]) slave = f[4];
            if (f[2] == 0x0f && f[0] >= 13) ethernet = f;
        }
        if (!ethernet || slave < 0 || slave == c[2]) continue;
        for (uint8_t *d = cfg + 9; d < end; d += d[0]) {
            if (d[1] != 4 || d[2] != slave || d[4] != 2 ||
                d[5] != 0x0a || d[6] || d[7]) continue;
            *in = *out = NULL;
            unsigned endpoints = 0;
            for (uint8_t *e = d + d[0]; e < end && e[1] != 4; e += e[0]) {
                if (e[1] != 5) continue;
                ++endpoints;
                if (!(e[2] & 15) || (e[2] & 0x70) || e[3] != 2 || e[5] ||
                    (e[4] != 8 && e[4] != 16 && e[4] != 32 && e[4] != 64))
                    continue;
                if (e[2] & 0x80) *in = (usb_ep_desc_t *)e;
                else *out = (usb_ep_desc_t *)e;
            }
            if (endpoints != 2 || !*in || !*out) continue;
            display.control = c[2];
            display.data = d[2];
            display.alt = d[3];
            *ether = ethernet;
            return true;
        }
    }
    return false;
}

uhc_enum_status_t ecm_install(uhc_device_t *dev)
{
    usb_ep_desc_t *in, *out;
    const uint8_t *ether;
    display.step = "DESC";
    display.config = dev->conf_desc->bConfigurationValue;
    if (dev->speed != UHD_SPEED_FULL ||
        !discover((uint8_t *)dev->conf_desc, le16_to_cpu(dev->conf_desc->wTotalLength),
                  &in, &out, &ether)) return UHC_ENUM_UNSUPPORTED;
#ifdef TTDJ_STAGE8B
    mac_index = ether[3];
#endif
    address = dev->address;
    display.endpoint = in->bEndpointAddress;
    display.packet = le16_to_cpu(in->wMaxPacketSize);
    tx_endpoint = out->bEndpointAddress;
    tx_mps = le16_to_cpu(out->wMaxPacketSize);
    if (!uhd_ep_alloc(address, in) || !uhd_ep_alloc(address, out))
        return UHC_ENUM_HARDWARE_LIMIT;
    display.step = "PIPES";
    return UHC_ENUM_SUCCESS;
}

static void filter_done(usb_add_t add, uhd_trans_status_t status, uint16_t bytes)
{
    if (!active) return;
    if (add != address) {
        fail("ADDR", add);
        return;
    }
    if (status != UHD_TRANS_NOERROR || bytes) {
        fail("FILTER", status);
        return;
    }
    display.step = "FILTER";
    ready = true;
}

static void alt_done(usb_add_t add, uhd_trans_status_t status, uint16_t bytes)
{
    if (!active) return;
    if (add != address) {
        fail("ADDR", add);
        return;
    }
    if (status != UHD_TRANS_NOERROR || bytes) {
        fail("ALT", status);
        return;
    }
    display.step = "ALT";
    // CDC SET_ETHERNET_PACKET_FILTER, BROADCAST only. ASF encodes LE.
    usb_setup_req_t req = {0x21, 0x43, 0x0008, display.control, 0};
    if (!uhd_setup_request(address, &req, NULL, 0, NULL, filter_done))
        fail("QUEUE", 2);
}

void ecm_enable(uhc_device_t *dev)
{
    // UHC calls enable only after SET_CONFIGURATION completed.
#ifdef TTDJ_DECK_MONITOR
    if (faulted_session) return;
#endif
    active = true;
    display.step = "CONFIG";
    usb_setup_req_t req = {0x01, USB_REQ_SET_INTERFACE, display.alt, display.data, 0};
    if (!uhd_setup_request(dev->address, &req, NULL, 0, NULL, alt_done))
        fail("QUEUE", 1);
}

static void tx_complete(usb_add_t add, usb_ep_t ep, uhd_trans_status_t status,
                        iram_size_t bytes, uint32_t token)
{
    if (tx_result != ECM_TX_PENDING || token != tx_token) return;
    if (status == UHD_TRANS_DISCONNECT || status == UHD_TRANS_ABORTED)
        tx_result = ECM_TX_ABORTED;
    else if (status == UHD_TRANS_STALL)
        tx_result = ECM_TX_STALL;
    else if (status == UHD_TRANS_TIMEOUT)
        tx_result = ECM_TX_TIMEOUT;
    else if (status != UHD_TRANS_NOERROR || add != address || ep != tx_endpoint)
        tx_result = ECM_TX_ERROR;
    else
        tx_result = bytes == tx_size ? ECM_TX_SENT : ECM_TX_SHORT;
#ifdef TTDJ_STAGE8B
    if (bench_state == BENCH_SEND || bench_state == BENCH_REPLY) {
        bench_tx.completion = tx_result;
        bench_tx.usb_status = status;
        // ASF can report scheduled bytes on an error.
        bench_tx.bytes = bytes;
        bench_tx.elapsed_ms = (clock_ms() - sent_at) & 0x7fffffffu;
        bench_tx.completed = true;
    }
#endif
    // On bus errors the peer may have consumed a prefix or changed its toggle.
    // Leave RX alone and quarantine OUT until USB re-enumerates.
}

bool ecm_tx_enable(void)
{
    irqflags_t flags = cpu_irq_save();
    if (ready && !tx_enabled && tx_result != ECM_TX_PENDING) {
        tx_enabled = true;
        tx_result = ECM_TX_IDLE;
    }
    bool enabled = ready && tx_enabled &&
        (tx_result == ECM_TX_IDLE || tx_result == ECM_TX_SENT || tx_result == ECM_TX_PENDING);
    cpu_irq_restore(flags);
    return enabled;
}

ecm_tx_result ecm_tx_submit(const uint8_t *frame, unsigned size)
{
    if (!frame || size < 60 || size > sizeof tx_frame) return ECM_TX_INVALID;
    irqflags_t flags = cpu_irq_save();
    unsigned session = generation;
    ecm_tx_result state = ready && tx_enabled ? tx_result : ECM_TX_DISABLED;
    cpu_irq_restore(flags);
    if (state == ECM_TX_PENDING) return ECM_TX_BUSY;
    if (state != ECM_TX_IDLE && state != ECM_TX_SENT) return state;

    // No IRQ latency proportional to frame length. Only this caller can
    // submit, and there is no outstanding DMA while this buffer is copied.
    memcpy(tx_frame, frame, size);
    flags = cpu_irq_save();
    if (!ready || !tx_enabled || session != generation) {
        cpu_irq_restore(flags);
        return ECM_TX_DISABLED;
    }
    tx_size = size;
    tx_token = ++next_token;
    tx_result = ECM_TX_PENDING;
    // ASF closes a short payload via DMA, or adds a ZLP on an exact multiple.
    bool queued = uhd_ep_run_tagged(address, tx_endpoint, size % tx_mps == 0,
                                    tx_frame, size, 500, tx_complete, tx_token);
    if (!queued) tx_result = state;
    cpu_irq_restore(flags);
    return queued ? ECM_TX_PENDING : ECM_TX_REJECTED;
}

ecm_tx_result ecm_tx_status(void)
{
    irqflags_t flags = cpu_irq_save();
    ecm_tx_result result = ready && tx_enabled ? tx_result : ECM_TX_DISABLED;
    cpu_irq_restore(flags);
    return result;
}

static void complete(usb_add_t add, usb_ep_t ep, uhd_trans_status_t status,
                     iram_size_t bytes, uint32_t token)
{
    if (!busy || token != rx_token) return;
    busy = false;
    if (!active) return;
    // The pinned DMA abort path reports scheduled bytes, not valid bytes.
    if (status != UHD_TRANS_NOERROR || add != address || ep != display.endpoint ||
        bytes > display.packet) {
        fail("RX", status);
        return;
    }
#ifdef TTDJ_DECK_MONITOR
    completed_at = clock_ms();
#endif
    received = bytes;
}

void ecm_poll(counters *counts)
{
    static uint8_t frame[1536];
    static unsigned session, used;
    static bool dropping;
    uint8_t chunk[sizeof packet];
    unsigned n = 0, mps;
    irqflags_t flags = cpu_irq_save();
#ifdef TTDJ_DECK_MONITOR
    check_vbus();
    uint32_t at = completed_at;
    bool link_ready = ready;
#endif
    if (session != generation) {
        session = generation;
        counts->key_valid = 0;
        used = 0;
        dropping = false;
    }
    if (!ready) counts->key_valid = 0;
    if (!ready || busy) {
        cpu_irq_restore(flags);
#ifdef TTDJ_DECK_MONITOR
        monitor_link(session, link_ready);
#endif
        return;
    }
    mps = display.packet;
#ifdef TTDJ_DEFER_IN
    if (defer_in) {
        bool pending = (bench_state == BENCH_REPLY || bench_state == BENCH_REPORT)
                       && tx_result == ECM_TX_PENDING;
        bool opening = bench_state == BENCH_ARM || bench_state == BENCH_OPEN ||
                       bench_state == BENCH_SEND;
        if ((opening || pending) && window_open()) {
            cpu_irq_restore(flags);
            return;
        }
        defer_in = false;
        if (bench_state != BENCH_REPORT && bench_tx.submit == ECM_TX_PENDING) {
            bench_tx.solo_ms = (clock_ms() - sent_at) & 0x7fffffffu;
            bench_tx.rearm_step = pending ? bench_tx.progress : "DONE";
            if (!bench_tx.rearm_step) bench_tx.rearm_step = "START";
        }
    }
#endif
    if (received <= mps) {
        n = received;
        memcpy(chunk, packet, n);
    }
    // One full-speed packet per request. An idle LAN may NAK forever.
    // Only a partial frame needs a deadline. Abort requires replug to
    // resynchronize the data toggle and avoid accepting a frame suffix.
    received = sizeof packet + 1;
#ifdef TTDJ_DEFER_IN
    // Inspect only a possible complete command before rearming. The final
    // packet can be the entire frame or the suffix of a split transfer.
    bool listening = bench_state == BENCH_PASSIVE;
#ifdef TTDJ_REPORT
    listening |= bench_state == BENCH_DONE && bench_tx.completion == ECM_TX_SENT;
#endif
    if (listening && !dropping && n < mps && used + n == 60) {
        memcpy(frame + used, chunk, n);
#ifdef TTDJ_REPORT
        if (bench_state == BENCH_DONE && report_poll(frame, counts)) {
            ++counts->frames;
            used = 0;
            cpu_irq_restore(flags);
            return;
        }
#endif
        if (bench_receive(frame, 60)) {
            ++counts->frames;
            used = n = 0;
            if (bench_state == BENCH_ARM) {
                defer_in = true;
                offer_at = clock_ms();
                cpu_irq_restore(flags);
                return;
            }
        }
    }
#endif
    busy = true;
    rx_token = ++next_token;
    if (!uhd_ep_run_tagged(address, display.endpoint, true, packet, mps,
                           n == mps ? 500 : 0, complete, rx_token)) {
        busy = false;
        fail("QUEUE", 3);
        counts->key_valid = 0;
        used = 0;
        dropping = false;
        cpu_irq_restore(flags);
#ifdef TTDJ_DECK_MONITOR
        monitor_link(session, false);
#endif
        return;
    }
    display.step = "RX";
    cpu_irq_restore(flags);
#ifdef TTDJ_DECK_MONITOR
    monitor_link(session, link_ready);
#endif

    if (!n && !used && !dropping) return;
    if (used + n > sizeof frame) dropping = true;
    if (!dropping) {
        memcpy(frame + used, chunk, n);
        used += n;
    }
    if (n == mps) return;
    if (dropping || used < 14) {
        ++counts->dropped;
    } else {
        ++counts->frames;
#ifdef TTDJ_STAGE8B
        flags = cpu_irq_save();
        bool bench = ready && session == generation && bench_receive(frame, used);
        cpu_irq_restore(flags);
        if (bench) {
            used = 0;
            return;
        }
#endif
#ifdef TTDJ_DECK_MONITOR
        dj_beat beat = {0};
        uint16_t base;
        uint32_t speed;
        bool decoded = decode_monitor_beat(frame, used, &beat, &base, &speed);
        mon_master master;
        bool relayed = !decoded && decode_master_frame(frame, used, &master);
        mon_deck_report deck;
        bool status = !decoded && !relayed && decode_deck_frame(frame, used, &deck);
        flags = cpu_irq_save();
        bool current = ready && session == generation;
        unsigned current_session = generation;
        cpu_irq_restore(flags);
        if (!current) monitor_link(current_session, false);
        else if (decoded) monitor_observe(&beat, base, speed, at);
        else if (relayed) monitor_relay_master(&master, at);
        else if (status) monitor_relay_deck(&deck, at);
        else monitor_invalid(beat.player);
#else
        uint8_t seq = match_frame(frame, used, counts->id);
        if (seq) {
            ++counts->matches;
            counts->last = seq;
        } else {
            counters candidate = *counts;
            dj_beat beat;
            bool key = receive_key(&candidate, frame, used, clock_ms());
            bool selected = !key && decode_beat(frame, used, &beat) &&
                            beat.player == selected_player(counts);
            // Parsing and key conversion run outside the interrupt lock.
            flags = cpu_irq_save();
            if (!ready || session != generation) {
                counts->key_valid = 0;
            } else if (key) {
                counts->key = candidate.key;
                counts->key_time = candidate.key_time;
                counts->key_valid = candidate.key_valid;
            } else if (selected && pulse_start(beat.position)) {
                counts->beat = beat;
                ++counts->beats;
                if (beat.position == 1) ++counts->downbeats;
            }
            cpu_irq_restore(flags);
        }
#endif
    }
    used = 0;
    dropping = false;
}

#ifdef TTDJ_STAGE8B
// Bench image only. The single control pipe drains synchronously on disconnect.
enum { BENCH_OFFER = 1, BENCH_REQUEST, BENCH_RESPONSE, BENCH_POLL, BENCH_DATA };
static const uint8_t broadcast_mac[6] = {255,255,255,255,255,255};
static const uint8_t zero_mac[6];
static const uint8_t bench_tag[] = {0x88,0xb5,'T','T','D','J','8','B'};

static bool control_ok(usb_add_t add, uhd_trans_status_t status)
{
    return ready && add == address && status == UHD_TRANS_NOERROR;
}

static bool unicast(const uint8_t *mac)
{
    return !(mac[0] & 1) && memcmp(mac, zero_mac, sizeof zero_mac);
}

static int hex_digit(uint8_t c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool read_mac(uint16_t bytes)
{
    if (bytes != 26 || descriptor[0] != 26 || descriptor[1] != USB_DT_STRING)
        return false;
    uint8_t mac[6];
    for (unsigned i = 0; i < sizeof mac; ++i) {
        const uint8_t *p = descriptor + 2 + 4*i;
        int hi = hex_digit(p[0]), lo = hex_digit(p[2]);
        if (p[1] || p[3] || hi < 0 || lo < 0) return false;
        mac[i] = (hi << 4) | lo;
    }
    if (!unicast(mac)) return false;
    memcpy(local_mac, mac, sizeof mac);
    return true;
}

static void mac_error(void)
{
    bench_state = BENCH_DONE;
    bench_result = "MAC ERR";
}

static void mac_done(usb_add_t add, uhd_trans_status_t status, uint16_t bytes)
{
    if (bench_state != BENCH_MAC || !ready || status == UHD_TRANS_DISCONNECT) return;
    if (control_ok(add, status) && read_mac(bytes)) {
        bench_state = BENCH_PASSIVE;
        bench_result = "PASSIVE";
    } else mac_error();
}

static bool string_request(uint8_t index, uint16_t lang, uhd_callback_setup_end_t done)
{
    usb_setup_req_t req = {0x80, USB_REQ_GET_DESCRIPTOR, (USB_DT_STRING << 8) | index,
                          lang, sizeof descriptor};
    return uhd_setup_request(address, &req, descriptor, sizeof descriptor, NULL, done);
}

static void lang_done(usb_add_t add, uhd_trans_status_t status, uint16_t bytes)
{
    if (bench_state != BENCH_LANG || !ready || status == UHD_TRANS_DISCONNECT) return;
    if (!control_ok(add, status) || bytes < 4 || bytes > sizeof descriptor ||
        (bytes & 1) || descriptor[0] != bytes || descriptor[1] != USB_DT_STRING) {
        mac_error();
        return;
    }
    uint16_t lang = descriptor[2] | (descriptor[3] << 8);
    if (!lang) {
        mac_error();
        return;
    }
    bench_state = BENCH_MAC;
    if (!string_request(mac_index, lang, mac_done)) mac_error();
}

static bool bench_filter(uint16_t bits, uhd_callback_setup_end_t done)
{
    usb_setup_req_t req = {0x21, 0x43, bits, display.control, 0};
    return uhd_setup_request(address, &req, NULL, 0, NULL, done);
}

static void restore_done(usb_add_t add, uhd_trans_status_t status, uint16_t bytes)
{
    if (bench_state != BENCH_RESTORE || !ready || status == UHD_TRANS_DISCONNECT) return;
    bench_state = BENCH_DONE;
    if (control_ok(add, status) && !bytes) bench_result = restore_result;
    else fail("FILTER", status);
}

static void restore_filter(const char *result)
{
    bench_state = BENCH_RESTORE;
    bench_result = "RESTORE";
    restore_result = result;
    tx_enabled = false;
    if (!bench_filter(0x08, restore_done)) {
        bench_state = BENCH_DONE;
        fail("FILTER Q", 8);
    }
}

static void directed_done(usb_add_t add, uhd_trans_status_t status, uint16_t bytes)
{
    if (bench_state != BENCH_OPEN || !ready || status == UHD_TRANS_DISCONNECT) return;
    if (control_ok(add, status) && !bytes) bench_state = BENCH_SEND;
    else restore_filter("FILTER ERR");
}

static void bench_header(uint8_t *frame, uint8_t opcode)
{
    memcpy(frame, peer_mac, sizeof peer_mac);
    memcpy(frame + 6, local_mac, sizeof local_mac);
    memcpy(frame + 12, bench_tag, sizeof bench_tag);
    frame[20] = opcode;
    frame[21] = 1;
    memcpy(frame + 22, local_mac, sizeof local_mac);
    memcpy(frame + 28, nonce, sizeof nonce);
}

#ifdef TTDJ_REPORT
static uint8_t progress_code(const char *name)
{
    static const char *const steps[] = {"START","DMA","BANK","READY","ZLP","DRAIN","DONE"};
    if (name)
        for (unsigned i = 0; i < sizeof steps / sizeof *steps; ++i)
            if (!strcmp(name, steps[i])) return i + 1;
    return 0;
}

static void put_ms(uint8_t *p, uint32_t ms)
{
    if (ms > 65535) ms = 65535;
    p[0] = ms >> 8;
    p[1] = ms;
}

static void put_count(uint8_t *p, uint32_t n)
{
    p[0] = n >> 24;
    p[1] = n >> 16;
    p[2] = n >> 8;
    p[3] = n;
}

// Called only after successful OUT and filter restoration, before the next
// IN job. Snapshot the original transaction before counting the poll itself.
static bool report_poll(const uint8_t *frame, const counters *counts)
{
    if (frame[20] != BENCH_POLL || frame[21] != 1 ||
        memcmp(frame, broadcast_mac, 6) || memcmp(frame + 6, peer_mac, 6) ||
        memcmp(frame + 12, bench_tag, sizeof bench_tag) ||
        memcmp(frame + 22, local_mac, 6) || memcmp(frame + 28, nonce, 4)) return false;
    for (unsigned i = 32; i < 60; ++i)
        if (frame[i]) return false;

    bench_state = BENCH_REPORT; // One attempt, even on queue refusal or timeout.
    offer_at = clock_ms();
    defer_in = true;
    uint8_t data[64];
    bench_header(data, BENCH_DATA);
    data[32] = 1; // R1
    data[33] = !strcmp(bench_result, "RX1 OK");
    data[34] = bench_tx.submit;
    data[35] = bench_tx.completion;
    data[36] = bench_tx.usb_status;
    data[37] = bench_tx.bytes;
    data[38] = progress_code(bench_tx.progress) << 4 | progress_code(bench_tx.rearm_step);
    data[39] = selected_player(counts);
    data[40] = display.endpoint;
    data[41] = display.packet;
    data[42] = tx_endpoint;
    data[43] = tx_mps;
    put_ms(data + 44, bench_tx.elapsed_ms);
    put_ms(data + 46, bench_tx.solo_ms);
    put_count(data + 48, counts->frames);
    put_count(data + 52, counts->dropped);
    put_count(data + 56, counts->beats);
    put_count(data + 60, counts->downbeats);
    if (ecm_tx_enable()) ecm_tx_submit(data, sizeof data);
    return true;
}
#endif

static bool bench_receive(const uint8_t *frame, unsigned size)
{
    if (memcmp(frame + 12, bench_tag, 2)) return false;
    if ((size != 60 && size != 65) ||
        memcmp(frame + 12, bench_tag, sizeof bench_tag) || frame[21] != 1 ||
        memcmp(frame + 22, local_mac, sizeof local_mac))
        return true;
    for (unsigned i = 32; i < size; ++i)
        if (frame[i]) return true;
    if (bench_state == BENCH_PASSIVE && size == 60 && frame[20] == BENCH_OFFER &&
        !memcmp(frame, broadcast_mac, sizeof broadcast_mac) &&
        unicast(frame + 6) && memcmp(frame + 6, local_mac, sizeof local_mac) &&
        (frame[28] | frame[29] | frame[30] | frame[31])) {
        memcpy(peer_mac, frame + 6, sizeof peer_mac);
        memcpy(nonce, frame + 28, sizeof nonce);
        bench_state = BENCH_ARM;
    } else if (bench_state == BENCH_REPLY && size == 65 && frame[20] == BENCH_RESPONSE &&
               !memcmp(frame, local_mac, sizeof local_mac) &&
               !memcmp(frame + 6, peer_mac, sizeof peer_mac) &&
               !memcmp(frame + 28, nonce, sizeof nonce)) {
        reply_seen = true;
    }
    return true;
}

void ecm_bench_poll(void)
{
    irqflags_t flags = cpu_irq_save();
    if (ready) switch (bench_state) {
    case BENCH_START:
        bench_state = BENCH_LANG;
        bench_result = "READ MAC";
        if (!mac_index || !string_request(0, 0, lang_done)) mac_error();
        break;
    case BENCH_ARM:
        bench_state = BENCH_OPEN;
        bench_result = "ARM";
        if (!bench_filter(0x0c, directed_done)) {
            bench_state = BENCH_DONE;
            bench_result = "FILTER Q";
        }
        break;
    case BENCH_SEND: {
#ifdef TTDJ_DEFER_IN
        if (!window_open()) {
            restore_filter("GAP EXPIRED");
            break;
        }
#endif
        uint8_t request[64] = {0};
        bench_header(request, BENCH_REQUEST);
        reply_seen = false;
        sent_at = clock_ms();
        bench_tx.attempted = true;
        bench_tx.submit = ecm_tx_enable() ? ecm_tx_submit(request, sizeof request) : ECM_TX_DISABLED;
        if (bench_tx.submit == ECM_TX_PENDING) {
            bench_state = BENCH_REPLY;
            bench_result = "WAIT REPLY";
        } else {
            bench_tx.elapsed_ms = (clock_ms() - sent_at) & 0x7fffffffu;
            restore_filter("TX ERR");
        }
        break;
    }
    case BENCH_REPLY: {
        ecm_tx_result tx = ecm_tx_status();
        if (tx != ECM_TX_SENT && tx != ECM_TX_PENDING) restore_filter("TX ERR");
        else if (((clock_ms() - sent_at) & 0x7fffffffu) >= 5000)
            restore_filter("NO REPLY");
        else if (tx == ECM_TX_SENT && reply_seen) restore_filter("RX1 OK");
        break;
    }
#ifdef TTDJ_REPORT
    case BENCH_REPORT:
        if (tx_result != ECM_TX_PENDING) tx_enabled = false;
        break;
#endif
    default:
        break;
    }
    cpu_irq_restore(flags);
}
#endif
