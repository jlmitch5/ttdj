"""Check the Mac decoder against the simulated board. Never open an interface."""
from pathlib import Path
import subprocess
import sys

tree = Path(sys.argv[1])
helper = tree / "exchange"
frames = tree / "bench-frames.bin"
report = tree / "report.bin"
preview = subprocess.check_output([helper, "--preview", frames], text=True)
poll = bytearray(frames.read_bytes()[:60])
poll[20] = 4
assert preview.splitlines()[-1] == "REPORT POLL (60 bytes) " + poll.hex(" ")

def decode(path):
    return subprocess.run([helper, "--decode", frames, path], capture_output=True, text=True)

result = decode(report)
assert result.returncode == 0, result.stderr
assert result.stdout.splitlines() == [
    "TTDJ 8B R1 P2 FS RX1 OK  IN5/64 OUT6/64",
    "Q2 C3 USB0 DRAIN  B64 MS3  rearm 3ms DONE",
    "RX 16909060  TX 1  DROP 5  TR1 256  TR2 64",
]
data = report.read_bytes()
bad = tree / "invalid-report.bin"
for payload in (data[:-1], data + b"\0"):
    bad.write_bytes(payload)
    assert decode(bad).returncode == 1
for offset in (0, 6, 12, 19, 20, 21, 22, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43):
    payload = bytearray(data)
    payload[offset] ^= 0xff
    bad.write_bytes(payload)
    assert decode(bad).returncode == 1, offset
bad.write_bytes(data[:33] + b"\0" + data[34:])
result = decode(bad)
assert result.returncode == 1 and "NO REPLY" in result.stdout
print("PASS Mac preview and R1 decoder, simulated wire bytes, stale sessions, lengths, fields and NO REPLY")
