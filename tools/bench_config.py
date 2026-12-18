"""Check the local en7 bench allowlist without publishing hardware addresses."""
from pathlib import Path
import re
import subprocess


def require_dock():
    config = Path("build/bench-macs.txt")
    mac = r"(?:[0-9a-f]{2}:){5}[0-9a-f]{2}"
    if not config.is_file():
        raise SystemExit("STOP: missing build/bench-macs.txt (see docs/getting-started.md)")
    match = re.fullmatch(f"({mac}) ({mac})\n", config.read_text())
    if not match or match[1] == match[2]:
        raise SystemExit("STOP: expected distinct dock and adapter MACs")
    for value in match.groups():
        address = bytes.fromhex(value.replace(":", ""))
        if address[0] & 1 or not any(address):
            raise SystemExit("STOP: expected nonzero unicast addresses")
    link = subprocess.check_output(["/sbin/ifconfig", "en7"], text=True)
    if f"ether {match[1]}" not in link or "status: active" not in link:
        raise SystemExit("STOP: expected the active isolated dock on en7")


if __name__ == "__main__":
    require_dock()
