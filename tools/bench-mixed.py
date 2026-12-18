"""Run one approved R1 exchange during two bars from the existing P2 sender."""
from pathlib import Path
import re
import select
import socket
import subprocess
import sys
import time

from send import BEAT_DEST, IP_BOUND_IF, beat_packets


def run(directory, wire, log):
    packets = beat_packets()
    sent = 0
    start = deadline = None
    passed = counts_ok = False
    # Only the existing pcap helper needs sudo. Keep its terminal for authentication.
    command = ["bash", "tools/bench-report.sh", "--run-report", str(directory)]
    with subprocess.Popen(command, stdout=subprocess.PIPE, bufsize=0) as child:
        stream = child.stdout
        while True:
            wait = None if deadline is None else max(0, deadline - time.monotonic())
            readable, _, _ = select.select([stream], [], [], wait)
            if readable:
                line = stream.readline().decode().rstrip()
                if not line:
                    break
                now = time.monotonic()
                if line.startswith("Listening on en7"):
                    start = deadline = now
                elif line.startswith("OFFER SENT") and sent == 3:
                    # Offer follows the 1.5 s passive window. Send beat 4 on its
                    # notification and retain the original grid for bar two.
                    deadline = now
                elif line.startswith("STOP"):
                    deadline = None
                elif line.startswith("RX "):
                    counts_ok = bool(re.fullmatch(r"RX \d+  TX 1  DROP 0  TR1 8  TR2 2", line))
                elif line.startswith("PASS:"):
                    passed = True
                stamp = now - start if start is not None else 0
                print(f"{stamp:.6f} {line}", file=log, flush=True)
                print(line, flush=True)
            if deadline is None or time.monotonic() < deadline:
                continue
            when = time.monotonic() - start
            if abs(when - sent * 0.5) > 0.05:
                print("STOP: missed beat schedule, suppressing remaining beats", file=log, flush=True)
                deadline = None
                continue
            packet = packets[sent]
            if wire.sendto(packet, BEAT_DEST) != len(packet):
                raise SystemExit("STOP: short beat send")
            sent += 1
            print(f"{when:.6f} SENT beat {sent} P2 position {packet[92]}", file=log, flush=True)
            deadline = None if sent in (3, 8) else start + sent * 0.5
        if child.wait() or sent != 8 or not passed or not counts_ok:
            raise SystemExit("STOP: mixed run incomplete or unexpected counters. Retain both logs.")
    print("PASS: eight P2 beats sent, one R1 exchange, TR1 8, TR2 2, DROP 0")


if __name__ == "__main__":
    if (sys.platform != "darwin" or len(sys.argv) != 3 or sys.argv[1] != "--run"
            or not re.fullmatch(r"build/stage8b-report/bench\.[a-zA-Z0-9]+", sys.argv[2])):
        raise SystemExit("Usage on the isolated Mac: python3 tools/bench-mixed.py --run PREPARED_DIRECTORY")
    directory = Path(sys.argv[2])
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as wire:
        wire.setsockopt(socket.IPPROTO_IP, IP_BOUND_IF, socket.if_nametoindex("en7"))
        wire.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        path = directory / "mixed.log"
        try:
            log = path.open("x")
        except FileExistsError:
            raise SystemExit(f"STOP: {path} already exists. No packets sent by this launch. "
                             "Keep both logs and do not reuse this run directory.") from None
        with log:
            try:
                run(directory, wire, log)
            except (KeyboardInterrupt, OSError, SystemExit) as error:
                print(f"Runner stopped: {type(error).__name__} {error}", file=log, flush=True)
                raise
