// Isolated Stage 8B R1 bench. Preview and decoder never open en7.
#include <pcap/pcap.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/sockio.h>
#include <net/if.h>
#include <net/if_media.h>
#endif

static const unsigned char broadcast[] = {255,255,255,255,255,255};

static void fail(const char *message)
{
    fprintf(stderr, "STOP: %s\n", message);
    exit(1);
}

static double seconds(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) fail("monotonic clock failed");
    return t.tv_sec + t.tv_nsec / 1e9;
}

// Local dock carrier state only. The socket is never used to send packets.
static bool link_active(void)
{
#ifdef __APPLE__
    struct ifmediareq media = { .ifm_name = "en7" };
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0 || ioctl(fd, SIOCGIFMEDIA, &media) < 0 ||
        !(media.ifm_status & IFM_AVALID)) fail("cannot read en7 link state");
    close(fd);
    return (media.ifm_status & IFM_ACTIVE) != 0;
#else
    fail("disconnect test requires the Mac dock");
    return false;
#endif
}

static void describe(const char *label, const unsigned char *data, unsigned size)
{
    printf("%s (%u bytes)", label, size);
    for (unsigned i = 0; i < size; ++i) printf(" %02x", data[i]);
    putchar('\n');
    fflush(stdout);
}

static void validate(const unsigned char *frame, unsigned size, unsigned opcode,
                     const unsigned char *dst, const unsigned char *src,
                     const unsigned char *adapter)
{
    if (memcmp(frame, dst, 6) || memcmp(frame + 6, src, 6) ||
        memcmp(frame + 12, "\x88\xb5TTDJ8B", 8) ||
        frame[20] != opcode || frame[21] != 1 ||
        memcmp(frame + 22, adapter, 6) ||
        !(frame[28] | frame[29] | frame[30] | frame[31]))
        fail("frame manifest mismatch");
    for (unsigned i = 32; i < size; ++i)
        if (frame[i]) fail("frame padding mismatch");
}

static unsigned read16(const unsigned char *p)
{
    return p[0] * 256u + p[1];
}

static unsigned read32(const unsigned char *p)
{
    return (read16(p) << 16) | read16(p + 2);
}

static bool packet_size(unsigned n)
{
    return n == 8 || n == 16 || n == 32 || n == 64;
}

static void report(const unsigned char *frame, const unsigned char *request, bool recovery)
{
    static const char *const steps[] = {"-", "START", "DMA", "BANK", "READY", "ZLP", "DRAIN", "DONE"};
    unsigned end = frame[38] >> 4, rearm = frame[38] & 15;
    if (memcmp(frame, request, 20) || frame[20] != 5 ||
        memcmp(frame + 21, request + 21, 11) || frame[32] != 1 ||
        frame[33] > 1 || frame[34] != 2 || frame[35] != 3 ||
        frame[36] || frame[37] != 64 || end > 6 || rearm > 7 ||
        frame[39] < 1 || frame[39] > 6 ||
        frame[40] < 0x81 || frame[40] > 0x8f || !packet_size(frame[41]) ||
        !frame[42] || frame[42] > 15 || !packet_size(frame[43]))
        fail("unexpected R1 report or session");
    printf("TTDJ 8B R1 P%u FS %s  IN%u/%u OUT%u/%u\n", frame[39],
           frame[33] ? "RX1 OK" : "NO REPLY", frame[40] & 15, frame[41], frame[42], frame[43]);
    printf("Q%u C%u USB%u %s  B%u MS%u  rearm %ums %s\n", frame[34], frame[35],
           frame[36], steps[end], frame[37], read16(frame + 44), read16(frame + 46), steps[rearm]);
    printf("RX %u  TX 1  DROP %u  TR1 %u  TR2 %u\n", read32(frame + 48),
           read32(frame + 52), read32(frame + 56), read32(frame + 60));
    fflush(stdout);
    if (!frame[33] && !recovery) fail("Teletype did not accept the original reply");
}

static void send_once(pcap_t *wire, const char *label, const unsigned char *frame, unsigned size)
{
    if (pcap_inject(wire, frame, size) != (int)size) fail(pcap_geterr(wire));
    describe(label, frame, size);
}

int main(int argc, char **argv)
{
    bool decode = argc == 4 && !strcmp(argv[1], "--decode");
    bool recovery = argc == 3 && !strcmp(argv[1], "--poll-only");
    bool disconnect = argc == 3 && !strcmp(argv[1], "--disconnect");
    if (!decode && !recovery && !disconnect &&
        (argc != 3 || (strcmp(argv[1], "--run-report") && strcmp(argv[1], "--preview"))))
        fail("expected --preview, --decode, --run-report, --poll-only or --disconnect with frames");
    unsigned char offer[60], request[64], reply[65], poll[60];
    FILE *file = fopen(argv[2], "rb");
    if (!file || fread(offer, 1, 60, file) != 60 || fread(request, 1, 64, file) != 64 ||
        fread(reply, 1, 65, file) != 65 || fgetc(file) != EOF || fclose(file))
        fail("frame file must contain 189 bytes");
    const unsigned char *peer = offer + 6, *adapter = offer + 22;
    validate(offer, 60, 1, broadcast, peer, adapter);
    validate(request, 64, 2, peer, adapter, adapter);
    validate(reply, 65, 3, adapter, peer, adapter);
    if (memcmp(offer + 28, request + 28, 4) || memcmp(offer + 28, reply + 28, 4))
        fail("frame nonces differ");
    memcpy(poll, offer, sizeof poll);
    poll[20] = 4;
    if (decode) {
        unsigned char data[64];
        file = fopen(argv[3], "rb");
        if (!file || fread(data, 1, 64, file) != 64 || fgetc(file) != EOF || fclose(file))
            fail("report must contain 64 bytes");
        report(data, request, false);
        return 0;
    }
    if (!strcmp(argv[1], "--preview")) {
        describe("OFFER", offer, 60);
        describe("EXPECTED", request, 64);
        describe("REPLY", reply, 65);
        describe("REPORT POLL", poll, 60);
        return 0;
    }
    // Live only. Keep the two bench identities out of the public sources.
    char expected[37], configured[38];
    snprintf(expected, sizeof expected,
             "%02x:%02x:%02x:%02x:%02x:%02x %02x:%02x:%02x:%02x:%02x:%02x\n",
             peer[0], peer[1], peer[2], peer[3], peer[4], peer[5],
             adapter[0], adapter[1], adapter[2], adapter[3], adapter[4], adapter[5]);
    file = fopen("build/bench-macs.txt", "r");
    if (!file || !fgets(configured, sizeof configured, file) || fgetc(file) != EOF ||
        fclose(file) || strcmp(expected, configured))
        fail("live mode requires the isolated en7 dock and bench Realtek addresses");

    if (disconnect) {
        puts("One offer only. Keep the Ethernet cable attached. Have a hand ready at Teletype USB.");
        puts("Wait for the unplug cue after the countdown. Ctrl-C cancels before the offer.");
        for (unsigned remaining = 8; remaining; --remaining) {
            printf("Stand by... %u\n", remaining);
            fflush(stdout);
            usleep(500000);
            usleep(500000);
        }
        if (!link_active()) fail("en7 link down before test");
    }

    char error[PCAP_ERRBUF_SIZE] = {0};
    pcap_t *wire = pcap_create("en7", error);
    if (!wire) fail(error);
    if (pcap_set_snaplen(wire, 256) || pcap_set_timeout(wire, 20) ||
        pcap_set_immediate_mode(wire, 1) || pcap_activate(wire) < 0 ||
        pcap_setnonblock(wire, 1, error))
        fail(*error ? error : pcap_geterr(wire));
    if (pcap_datalink(wire) != DLT_EN10MB) fail("en7 is not an Ethernet capture interface");
    struct bpf_program filter;
    if (pcap_compile(wire, &filter, "ether proto 0x88b5", 1, PCAP_NETMASK_UNKNOWN) ||
        pcap_setfilter(wire, &filter)) fail(pcap_geterr(wire));
    pcap_freecode(&filter);

    enum { QUIET, REQUEST, RESTORE, REPORT, WATCH, UNPLUG } phase = QUIET;
    double offered = 0;
    double deadline = seconds() + 1.5;
    puts("Listening on en7 for the passive window.");
    fflush(stdout);
    for (;;) {
        struct pcap_pkthdr *header;
        const unsigned char *frame;
        int result = pcap_next_ex(wire, &header, &frame);
        if (result < 0) fail(pcap_geterr(wire));
        if (result == 1) {
            unsigned size = header->caplen;
            if (size != header->len) fail("truncated capture");
            if (!recovery && phase >= REQUEST && size == 60 && !memcmp(frame, offer, 60)) continue;
            if (!disconnect && !recovery && phase >= RESTORE && size == 65 && !memcmp(frame, reply, 65)) continue;
            if (!disconnect && phase >= REPORT && size == 60 && !memcmp(frame, poll, 60)) continue;
            describe("CAPTURED", frame, size);
            if (phase == REQUEST && size == 64 && !memcmp(frame, request, 64)) {
                if (disconnect) {
                    if (!link_active() || seconds() - offered > 1.0)
                        fail("no timely unplug window");
                    phase = UNPLUG;
                    printf("Request seen %.3f s after offer. No reply will be sent.\n", seconds() - offered);
                    puts("\a>>> UNPLUG USB NOW <<<");
                    fflush(stdout);
                    continue;
                }
                send_once(wire, "REPLY SENT", reply, 65);
                phase = RESTORE;
                // Allow the board's five-second NO REPLY path to restore too.
                deadline = seconds() + 5.25;
            } else if (phase == REPORT && size == 64) {
                report(frame, request, recovery);
                phase = WATCH;
                deadline = seconds() + 1.0;
            } else fail("unexpected or duplicate bench frame");
        }
        if (phase == UNPLUG) {
            bool up = link_active();
            double elapsed = seconds() - offered;
            if (elapsed >= 5.0) fail("no verified link loss within five seconds. Leave USB as is.");
            if (!up) {
                printf("en7 link down %.3f s after offer. Check OLED before reconnecting.\n", elapsed);
                pcap_close(wire);
                return 0;
            }
            usleep(20000);
            continue;
        }
        if (seconds() >= deadline) {
            if (phase == QUIET) {
                puts("Passive window passed.");
                if (recovery) {
                    // Resume after the original exchange. Never resend the offer or reply.
                    phase = RESTORE;
                    continue;
                }
                offered = seconds();
                send_once(wire, "OFFER SENT", offer, 60);
                phase = REQUEST;
                deadline = seconds() + 5.0;
            } else if (phase == REQUEST) fail("no matching request after one offer");
            else if (phase == RESTORE) {
                send_once(wire, "REPORT POLL SENT", poll, 60);
                phase = REPORT;
                deadline = seconds() + 2.0;
            } else if (phase == REPORT) fail("no report after one poll, check OLED");
            else break;
        }
        usleep(2000);
    }
    pcap_close(wire);
    if (recovery) puts("Recovered one matching R1 report. See original exchange status above.");
    else puts("PASS: one matching request and one R1 report confirming RX1 OK.");
    return 0;
}
