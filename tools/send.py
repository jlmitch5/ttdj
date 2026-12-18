"""Preview a TeletypeDJ run or two bars of synthetic beats. Send only on an isolated cable."""
import argparse
import re
import socket
import struct
import sys
import time

DEST = ("255.255.255.255", 49152)
BEAT_DEST = ("255.255.255.255", 50001)
IP_BOUND_IF = getattr(socket, "IP_BOUND_IF", 25)  # Darwin netinet/in.h


def beat_packet(position):
    """Classic 96-byte beat from synthetic player 2 at 120 BPM, unity pitch."""
    if position not in (1, 2, 3, 4):
        raise ValueError("expected beat 1 to 4")
    packet = bytearray(96)
    struct.pack_into(">10sB20sBBBH", packet, 0, b"Qspt1WmJOL", 0x28,
                     b"TTDJ bench", 1, 0, 2, 60)
    next_bar = (5 - position) * 500
    struct.pack_into(">6I", packet, 0x24, 500, 1000, next_bar, 2000, next_bar + 2000, 4000)
    packet[0x3c:0x54] = b"\xff" * 24
    struct.pack_into(">I2xHB2xB", packet, 0x54, 0x100000, 12000, position, 2)
    return bytes(packet)


def beat_packets():
    return [beat_packet(n) for n in (1, 2, 3, 4) * 2]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("run_id", nargs="?", help="two digits shown on the OLED")
    mode.add_argument("--beats", action="store_true", help="eight beats from player 2")
    parser.add_argument("--interface", help="isolated wired Mac interface, e.g. en7")
    parser.add_argument("--send", action="store_true", help="transmit on the selected interface")
    args = parser.parse_args(argv)
    if args.beats:
        packets, destination, interval = beat_packets(), BEAT_DEST, 0.5
        labels = [f"player 2 beat {p[0x5c]} 120.00 BPM" for p in packets]
    else:
        if not re.fullmatch("[0-9]{2}", args.run_id):
            parser.error("run ID must be exactly two ASCII digits")
        packets = [f"TTDJ-{args.run_id}-{n}".encode("ascii") for n in (1, 2, 3)]
        destination, interval = DEST, 1
        labels = [p.decode() for p in packets]
    if not args.send:
        for i, label in enumerate(labels):
            print(f"preview +{i * interval}s {destination} {label}")
        return
    if sys.platform != "darwin" or not args.interface:
        parser.error("--send requires macOS and --interface")
    index = socket.if_nametoindex(args.interface)
    if not index:
        parser.error("interface unavailable")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.setsockopt(socket.IPPROTO_IP, IP_BOUND_IF, index)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        start = time.monotonic()
        for i, packet in enumerate(packets):
            if i:
                time.sleep(max(0, start + i * interval - time.monotonic()))
            if sock.sendto(packet, destination) != len(packet):
                raise OSError("short UDP send")
            print(f"{time.strftime('%H:%M:%S')} {args.interface} {destination} {labels[i]}",
                  flush=True)


if __name__ == "__main__":
    main()
