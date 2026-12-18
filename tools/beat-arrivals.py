"""Receive a 32-bar P2 take or a clock scenario on the isolated Mac dock."""
import argparse
import csv
from pathlib import Path
import socket
import struct
import sys
import time

# Darwin SDK sys/socket.h and netinet/in.h. CPython omits these on this Mac.
SO_TIMESTAMP, SCM_TIMESTAMP = 0x0400, 2
IP_BOUND_IF, IP_RECVIF = 25, 20


def beat(payload, players=(2,)):
    p = payload
    if (len(p) != 96 or p[:11] != b"Qspt1WmJOL\x28" or p[31:33] != b"\x01\x00"
            or p[33] not in players or p[95] != p[33] or p[34:36] != b"\x00\x3c"
            or not 1 <= p[92] <= 4):
        return None
    speed, base = struct.unpack_from(">I2xH", p, 84)
    if not (0 < speed <= 0x200000 and 0 < base < 0xffff):
        return None
    bpm100 = (base * speed + 0x80000) >> 20
    return p[92], base, speed, bpm100


def timestamp(ancillary, index):
    stamp = interface = None
    for level, kind, data in ancillary:
        if (level, kind) == (socket.SOL_SOCKET, SCM_TIMESTAMP):
            sec, usec = struct.unpack_from("=qi", data)
            if not 0 <= usec < 1000000:
                raise ValueError("invalid timeval")
            stamp = sec * 1000000 + usec
        if (level, kind) == (socket.IPPROTO_IP, IP_RECVIF):
            interface, = struct.unpack_from("=H", data, 2)
    if interface is not None and index != interface:
        return None  # Darwin can deliver broadcasts on a second interface.
    if stamp is None or interface is None:
        raise ValueError(f"timestamp present={stamp is not None}, interface={interface}, expected={index}")
    return stamp


def capture(sock, index, bpm, log, scenario=None, done=None):
    players = (1, 2) if scenario == "dual" else (2,)
    rows = csv.writer(log)
    header = ("beat","position","base100","speed_q20","oled100","kernel_us","read_ns","payload_hex")
    rows.writerow(header + (("player",) if scenario else ()))
    log.flush()
    deadline = time.monotonic() + (180 if scenario else 74)
    count = 0
    ignored = 0
    sources = {}
    first_us = last_us = None
    while scenario or count < 128:
        remaining = deadline - time.monotonic()
        if remaining <= 0 or (done and done.exists()):
            break
        sock.settimeout(min(remaining, 0.5 if scenario else 5))
        try:
            p, ancillary, flags, peer = sock.recvmsg(128, 512)
        except socket.timeout:
            if scenario:
                continue  # Preserve real pauses and the subsequent restart.
            break
        read_ns = time.monotonic_ns()
        fields = beat(p, players)
        if not fields:
            continue
        if flags & (socket.MSG_TRUNC | socket.MSG_CTRUNC):
            raise ValueError("truncated beat or timestamp")
        stamp = timestamp(ancillary, index)
        if stamp is None:
            ignored += 1
            continue
        player = p[33]
        if scenario and p[11:31].rstrip(b"\0") != b"XDJ-XZ":
            continue
        if not count and not scenario:
            if fields[0] != 1:
                continue
            if abs(fields[3] - bpm * 100) > 100:
                raise ValueError("unexpected tempo")
            print("First downbeat from", repr(p[11:31].rstrip(b"\0")), flush=True)
        if sources.setdefault(player, peer[0]) != peer[0]:
            raise ValueError(f"P{player} source changed")
        if not count and scenario:
            first_us = stamp
            deadline = time.monotonic() + (310 if scenario == "steady" else 180)
            print(f"First P{player} beat, {fields[3]/100:.2f} BPM", flush=True)
        count += 1
        last_us = stamp
        rows.writerow((count, *fields, stamp, read_ns, p.hex()) + ((player,) if scenario else ()))
        log.flush()
        if scenario == "steady" and stamp - first_us >= 300_000_000:
            break
        if not scenario and fields[0] != (count-1) % 4 + 1:
            raise ValueError("beat position discontinuity")
    if scenario:
        if not count:
            raise SystemExit("STOP: no matching beats")
        print(f"Saved {count} {scenario} beats on en7, ignored {ignored} off-interface copies")
        if scenario == "steady" and last_us - first_us < 300_000_000:
            raise SystemExit("STOP: less than five minutes")
        return
    if count != 128:
        raise SystemExit(f"STOP: received {count}/128 P2 beats")
    print(f"Saved 128 P2 beats on en7, ignored {ignored} P2 datagrams on other interfaces")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--take", type=int, choices=(120,127))
    group.add_argument("--scenario", choices=("sweep","transport","loop4","loop8","dual","steady"),
                       help="preserve pauses and jumps, finish with an adjacent .done file or timeout")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if sys.platform != "darwin" or bool(args.take or args.scenario) != bool(args.output):
        parser.error("use --take BPM or --scenario NAME with --output FILE on macOS, or no options for a bind check")
    from bench_config import require_dock
    require_dock()
    index = socket.if_nametoindex("en7")
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        sock.setsockopt(socket.IPPROTO_IP, IP_BOUND_IF, index)
        sock.setsockopt(socket.IPPROTO_IP, IP_RECVIF, 1)
        sock.setsockopt(socket.SOL_SOCKET, SO_TIMESTAMP, 1)
        sock.bind(("",50001))
        print("Bound UDP 50001 on en7 with receive timestamps", flush=True)
        if args.output:
            done = args.output.with_suffix(".done") if args.scenario else None
            if done and done.exists():
                parser.error("choose a fresh output path")
            with args.output.open("x", newline="") as log:
                capture(sock, index, args.take, log, args.scenario, done)
