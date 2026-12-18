#!/usr/bin/env python3
"""Generate the three Stage 8B Ethernet frames offline. No interface or sockets."""
import argparse
import re

BROADCAST = bytes.fromhex("ffffffffffff")


def mac(text):
    if not re.fullmatch(r"[a-fA-F0-9]{12}|(?:[a-fA-F0-9]{2}:){5}[a-fA-F0-9]{2}", text):
        raise argparse.ArgumentTypeError("expected six hexadecimal MAC octets")
    value = bytes.fromhex(text.replace(":", ""))
    if not any(value) or value[0] & 1:
        raise argparse.ArgumentTypeError("expected a nonzero unicast MAC address")
    return value


def frames(peer, adapter, nonce):
    def frame(dst, src, opcode, size):
        headers = dst + src + b"\x88\xb5TTDJ8B" + bytes([opcode, 1])
        return (headers + adapter + nonce.to_bytes(4, "big")).ljust(size, b"\0")

    return (
        ("offer", frame(BROADCAST, peer, 1, 60)),
        ("request", frame(peer, adapter, 2, 64)),
        ("reply", frame(adapter, peer, 3, 65)),
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("peer", type=mac, help="Mac wired-interface address")
    parser.add_argument("adapter", type=mac, help="Realtek ECM descriptor address")
    parser.add_argument("nonce", type=lambda value: int(value, 0), help="fresh nonzero 32-bit value")
    parser.add_argument("--binary", action="store_true", help="emit contiguous frames without FCS")
    args = parser.parse_args()
    if args.peer == args.adapter or not 1 <= args.nonce <= 0xffffffff:
        parser.error("use distinct MAC addresses and a nonzero 32-bit nonce")
    result = frames(args.peer, args.adapter, args.nonce)
    if args.binary:
        import sys
        sys.stdout.buffer.write(b"".join(frame for _, frame in result))
    else:
        for name, frame in result:
            print(f"{name} ({len(frame)} bytes) {frame.hex(' ')}")


if __name__ == "__main__":
    main()
