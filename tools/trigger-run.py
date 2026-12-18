"""Capture the two Teletype jacks and time synthetic P2 sends on the isolated dock."""
from contextlib import ExitStack
from pathlib import Path
import argparse
import re
import select
import socket
import struct
import subprocess
import sys
import time

from send import beat_packet, BEAT_DEST, IP_BOUND_IF


def packets(bpm):
    for position in range(1, 5):
        data = bytearray(beat_packet(position))
        bar = 5 - position
        offsets = (1, 2, bar, 4, bar + 4, 8)
        struct.pack_into(">6I", data, 36, *(round(n * 60000 / bpm) for n in offsets))
        struct.pack_into(">H", data, 90, bpm * 100)
        yield bytes(data)


class Exchange:
    """Timestamp the one-shot helper's stdout on the beat sender's clock."""

    def __init__(self, child, log):
        self.child = child
        self.log = log
        self.passed = self.player = self.counters = False

    def wait(self, deadline, marker=None):
        while not self.passed:
            remaining = (deadline - time.monotonic_ns()) / 1e9
            if remaining <= 0 or not select.select([self.child.stdout], [], [], remaining)[0]:
                break
            line = self.child.stdout.readline().decode().rstrip()
            now = time.monotonic_ns()
            print(now, line, file=self.log, flush=True)
            print(line, flush=True)
            if not line or line.startswith("STOP"):
                raise SystemExit("STOP: exchange incomplete")
            if marker and line.startswith(marker):
                return now
            if line.startswith("TTDJ "):
                self.player = line.startswith("TTDJ 8B R1 P2 FS RX1 OK ")
            if line.startswith("RX "):
                self.counters = bool(re.fullmatch(r"RX \d+  TX 1  DROP 0  TR1 \d+  TR2 \d+", line))
            if line.startswith("PASS:"):
                if not (self.player and self.counters) or self.child.wait():
                    raise SystemExit("STOP: unexpected board report")
                self.passed = True
        if marker:
            raise SystemExit(f"STOP: expected {marker}")


def run(directory, bpm, count, prepared=None):
    from bench_config import require_dock
    require_dock()
    frames = list(packets(bpm))
    seconds = round(60 * count / bpm) + 2
    directory.mkdir(mode=0o700)
    recorder = ["build/jitter/capture", "--capture", str(seconds), str(directory / "tr.f32")]
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as wire, (directory / "send.csv").open("x") as log:
        wire.setsockopt(socket.IPPROTO_IP, IP_BOUND_IF, socket.if_nametoindex("en7"))
        wire.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        print("beat,position,bpm,target_ns,before_ns,after_ns", file=log, flush=True)
        with subprocess.Popen(recorder, stdout=subprocess.PIPE, text=True) as child, ExitStack() as stack:
            for line in child.stdout:
                print(line, end="", flush=True)
                if line.strip() == "CAPTURE READY":
                    break
            else:
                raise SystemExit("STOP: recorder did not start, no beats sent")
            exchange = None
            if prepared:
                time.sleep(.45)
                command = ["bash", "tools/bench-report.sh", "--run-report", str(prepared)]
                events = stack.enter_context((directory / "events.log").open("x"))
                helper = stack.enter_context(subprocess.Popen(command, stdout=subprocess.PIPE, bufsize=0))
                exchange = Exchange(helper, events)
                start = exchange.wait(time.monotonic_ns() + 700_000_000, "Listening on en7")
                # The offer follows the 1.5 s quiet window. Keep the grid
                # fixed and place beat four immediately after its notification.
                origin = start + 1_500_000_000 - round(3 * 60_000_000_000 / bpm)
            else:
                origin = time.monotonic_ns() + 750_000_000
            for i in range(count):
                data = frames[i % 4]
                target = origin + round(i * 60_000_000_000 / bpm)
                # Short final spin reduces macOS sleep overshoot. Keep actual
                # dispatch brackets for comparison with physical pulse timing.
                if exchange and i == 3:
                    exchange.wait(target + 50_000_000, "OFFER SENT")
                elif exchange and not exchange.passed:
                    exchange.wait(target - 10_000_000)
                time.sleep(max(0, (target - time.monotonic_ns() - 10_000_000) / 1e9))
                while time.monotonic_ns() < target:
                    pass
                if child.poll() is not None or time.monotonic_ns() - target > 50_000_000:
                    raise SystemExit("STOP: recorder exited or beat missed its slot")
                before = time.monotonic_ns()
                size = wire.sendto(data, BEAT_DEST)
                after = time.monotonic_ns()
                if size != len(data):
                    raise SystemExit("STOP: short beat send")
                print(i + 1, i % 4 + 1, bpm, target, before, after, sep=",", file=log, flush=True)
            print(f"Sent {count} P2 beats at {bpm} BPM", flush=True)
            print(child.stdout.read(), end="")
            if child.wait():
                raise SystemExit("STOP: recording incomplete")
            if exchange and not exchange.passed:
                raise SystemExit("STOP: no verified exchange")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--take", choices=["level", "120", "127"], required=True)
    parser.add_argument("--run", action="store_true", help="record UA inputs 1/2 and send on en7")
    parser.add_argument("--exchange", type=Path, help="one R1 exchange using a fresh bench-report preview")
    parser.add_argument("--series", help="save this comparison under a separate build/jitter subdirectory")
    args = parser.parse_args()
    bpm, count = (120, 8) if args.take == "level" else (int(args.take), 128)
    base = Path("build/jitter")
    if args.series is not None:
        if not re.fullmatch(r"[A-Za-z0-9_-]+", args.series):
            parser.error("expected a single series name")
        base /= args.series
    path = base / args.take
    if args.exchange:
        if count != 128 or not re.fullmatch(r"build/stage8b-report/bench\.[a-zA-Z0-9]+", str(args.exchange)):
            parser.error("exchange requires 120 or 127 and a prepared bench directory")
        if not (args.exchange / "preview.txt").is_file() or (args.exchange / "exchange.log").exists():
            parser.error("need a fresh preview directory")
        path = base / "mixed" / args.take
        print("One exchange using", args.exchange, flush=True)
    print(f"{count} P2 beats at {bpm} BPM, en7, UA 1/2, {path}", flush=True)
    if args.run:
        if sys.platform != "darwin":
            parser.error("requires the isolated Mac dock")
        path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        if args.exchange:
            subprocess.run(["sudo", "-v"], check=True)
        run(path, bpm, count, args.exchange)
