"""Audit the raw build and the separate application-only Teletype diagnostic."""
import argparse
import hashlib
from pathlib import Path
import re

FLASH, APP, LIMIT = 0x80000000, 0x80002000, 0x80040000


def check(ok, message):
    if not ok:
        raise SystemExit(message)


def read_hex(path, start, entry):
    image = {}
    base = 0
    eof = seen_entry = False
    lines = path.read_text("ascii").splitlines()
    for i, line in enumerate(lines, 1):
        error = f"{path.name} invalid record {i}"
        check(not eof and re.fullmatch(r":[0-9a-fA-F]+", line) and
              len(line) >= 11 and len(line) % 2, error)
        record = bytes.fromhex(line[1:])
        n, kind = record[0], record[3]
        offset = int.from_bytes(record[1:3], "big")
        data = record[4:-1]
        check(len(data) == n and sum(record) % 256 == 0, error + " length/checksum")
        if kind == 0:
            addr = base + offset
            check(n and offset + n <= 65536 and start <= addr and addr + n <= LIMIT,
                  error + f" out of range at {addr:#x}")
            for a, b in enumerate(data, addr):
                check(a not in image, error + " duplicate address")
                image[a] = b
        elif kind == 4:
            check(not offset and n == 2, error)
            base = int.from_bytes(data, "big") << 16
        elif kind == 5:
            check(not offset and n == 4 and not seen_entry and
                  int.from_bytes(data, "big") == entry, error + " entry")
            seen_entry = True
        elif kind == 1:
            check(not offset and not n, error)
            eof = True
        else:
            raise SystemExit(error + " unsupported type")
    check(eof and seen_entry and image and min(image) == start, "missing EOF, entry or start")
    print(f"{path.name} verified {len(lines)} records and checksums, {len(image)} bytes")
    return image


def record(kind, offset, data):
    r = bytes([len(data)]) + offset.to_bytes(2, "big") + bytes([kind]) + data
    return ":" + r.hex().upper() + f"{-sum(r) % 256:02X}\n"


def encode(image):
    # Preserve load addresses and gaps. Do not rebase any ELF code or RAM initializers.
    result = []
    upper = None
    for a in sorted(image):
        if a >> 16 != upper:
            upper = a >> 16
            result.append(record(4, 0, upper.to_bytes(2, "big")))
        if a % 16 and a - 1 in image:
            continue
        chunk = bytearray()
        for b in range(a, (a | 15) + 1):
            if b not in image:
                break
            chunk.append(image[b])
        result.append(record(0, a & 65535, chunk))
    result += [record(5, 0, APP.to_bytes(4, "big")), record(1, 0, b"")]
    return "".join(result).encode("ascii")


def audit(board, create, stage=2, bench=False, monitor=False):
    def report(ext):
        return (board / ("multipass_tt." + ext)).read_text()

    elf = (board / "multipass_tt.elf").read_bytes()
    check(elf[:6] == b"\x7fELF\x01\x02" and elf[16:20] == bytes.fromhex("000200b9")
          and int.from_bytes(elf[24:28], "big") == FLASH + 8, "unexpected AVR32 ELF or entry")
    symbols = {name: int(addr, 16) for addr, name in
               re.findall(r"^([0-9a-f]+) \w (\S+)$", report("sym"), re.M)}
    for name, addr in [("_trampoline", FLASH+8), ("ttdj_entry", APP),
                       ("program_start", APP+8), ("_stext", APP+40), ("_estack", 0x18000)]:
        check(symbols.get(name) == addr, f"wrong {name}")
    bulk_run = "uhd_ep_run_tagged" if stage >= 8 or monitor else "uhd_ep_run"
    receiver = "decode_monitor_beat" if monitor else "match_frame"
    for name in ("main", "ecm_install", "ecm_enable", "ecm_poll", bulk_run,
                 receiver, "_evba", "INTC_init_interrupts", "init_dacs"):
        check(APP <= symbols.get(name, 0) < LIMIT, f"missing {name}")
    for name in symbols:
        check(not re.search("preset|uhi_cdc|store_.*flash|load_.*flash", name)
              and (not name.startswith("flashc_") or name == "flashc_set_bus_freq"),
              f"unexpected runtime symbol {name}")

    # Use the load address, not the run address, for initialized RAM.
    expected = {}
    lines = report("sections.txt").splitlines()
    for line, flags in zip(lines, lines[1:]):
        m = re.fullmatch(r"\s*\d+\s+(\S+)\s+([0-9a-f]+)\s+[0-9a-f]+\s+"
                         r"([0-9a-f]+)\s+([0-9a-f]+)\s+2\*\*\d+\s*", line)
        if not m or "LOAD" not in flags:
            continue
        size, addr, off = [int(x, 16) for x in m.groups()[1:]]
        check("CONTENTS" in flags and "ALLOC" in flags and off + size <= len(elf),
              "invalid loadable section " + m[1])
        for a, byte in enumerate(elf[off:off+size], addr):
            check(a not in expected, "overlapping ELF sections")
            expected[a] = byte
    raw = read_hex(board / "multipass_tt.hex", FLASH, FLASH+8)
    check(raw == expected, "raw image differs from ELF loadable sections")
    app = {a: b for a, b in expected.items() if a >= APP}
    check(len(raw) - len(app) == APP - FLASH, "unexpected raw startup coverage")

    def word(addr, size):
        return bytes(app[addr+i] for i in range(size))

    # Pinned AVR32 rjmp +8, sub pc,pc,-32 and long rcall from CRT to main.
    check(word(APP, 2) == bytes.fromhex("c048") and
          word(APP+8, 4) == bytes.fromhex("fecfffe0"), "bad application jump")
    boot = (board / "boot.txt").read_text()
    call = re.search(r"^([0-9a-f]+):.*\brcall\s+([0-9a-f]+) <main>", boot, re.M)
    check(call and int(call[2], 16) == symbols["main"] and
          "80002008 <program_start>" in boot and "80002028 <_stext>" in boot,
          "unexpected CRT disassembly")
    pc = int(call[1], 16)
    check(APP+40 <= pc < APP+0x88 and word(pc, 2) == b"\xe0\xa0" and
          pc + 2 * int.from_bytes(word(pc+2, 2), "big") == symbols["main"],
          "CRT call target mismatch")
    check(symbols["main"] in app and symbols["_evba"] in app, "missing code or vectors")
    print(f"Boot 0x80002000 -> program_start 0x80002008 -> _stext 0x80002028 "
          f"-> main {symbols['main']:#x}, vectors {symbols['_evba']:#x}")

    layout = {name: (int(start,16), int(size,16)) for name, start, size in
              re.findall(r"^(\S+)\s+(0x[0-9a-f]+)\s+(0x[0-9a-f]+)\b", report("map"), re.M)}
    check(layout["FLASH"] == (FLASH, 0x80000) and layout[".flash_nvram"] == (LIMIT, 0),
          "unexpected flash layout")
    heap, capacity = layout[".heap"]
    check(layout["INTRAM"] == (4, 0x17ffc) and layout[".stack"] == (0x16000, 8192)
          and sum(layout[".bss"]) == heap and heap + capacity == 0x16000, "RAM layout")
    print(f"RAM 4 reserved + {heap-4} static/alignment + {capacity} heap + 8192 stack")
    if monitor:
        for name in ("monitor_tick", "clock_observe", "monitor_observe", "monitor_link",
                     "monitor_front_edge", "monitor_toggle_mt",
                     "monitor_relay_master", "decode_master_frame", "monitor_relay_deck", "decode_deck_frame",
                     "monitor_render", "monitor_oled_step", "font_glyph", "screen_draw_region",
                     "timer_add", "set_triggers", "gpio_set_pin_high", "gpio_set_pin_low",
                     "ecm_power_start", "ecm_power_error", "ecm_vbus_snapshot",
                     "ecm_tx_enable", "ecm_tx_submit", "ecm_tx_status"):
            check(symbols.get(name) in app, f"missing monitor code {name}")
        for name in ("pulse_start", "receive_key", "ecm_bench_poll", "bench_receive",
                     "monitor_status", "monitor_reply", "monitor_request", "boot_at", "boot_empty", "rx_fault"):
            check(name not in symbols, f"unexpected legacy or simulation entry point {name}")
        check(4 <= symbols.get("tx_frame", -1) <= heap - 1514
              and symbols["tx_frame"] % 4 == 0, "invalid TX DMA buffer placement")
        print("Linked passive Deck Monitor, ECM, oscillator, triggers and OLED. No bench or simulation entry points.")
    elif stage >= 5:
        identifier = "8B" if bench else str(stage)
        check(symbols.get("decode_beat") in app and f"TTDJ {identifier} ".encode() in elf,
              f"missing Stage {stage} decoder or display identifier")
        if stage >= 7:
            for name in ("key_update", "key_varispeed", "key_code", "key_name"):
                check(symbols.get(name) in app, f"missing key code {name}")
        if stage >= 6:
            for name in ("timer_add", "pulse_tick", "pulse_start", "set_triggers",
                         "gpio_set_pin_high", "gpio_set_pin_low"):
                check(symbols.get(name) in app, f"missing trigger code {name}")
        if stage >= 8:
            for name in ("ecm_tx_enable", "ecm_tx_submit", "ecm_tx_status"):
                check(symbols.get(name) in app, f"missing transmit code {name}")
            check(4 <= symbols.get("tx_frame", -1) <= heap - 1514
                  and symbols["tx_frame"] % 4 == 0, "invalid TX DMA buffer placement")
            check((symbols.get("ecm_bench_poll") in app) == bench,
                  "incorrect bench variant")
    else:
        check("decode_beat" not in symbols, "specify the beat firmware stage with --stage")
    suffix = "b" if bench else ""
    path = board / ("ttdj-deck-monitor-app.hex" if monitor else f"ttdj-stage{stage}{suffix}-app.hex")
    if create:
        with path.open("xb") as output:
            output.write(encode(app))
    check(read_hex(path, APP, APP) == app, "diagnostic differs from ELF application")
    end = max(app) + 1
    print(f"ELF match, application {APP:#x}..{end-1:#x}, span {end-APP}, tail {LIMIT-end}")
    print("Zero data bytes in startup and persistent reservations")
    print(hashlib.sha256(path.read_bytes()).hexdigest(), path.name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", type=Path)
    parser.add_argument("--stage", type=int, choices=(2, 5, 6, 7, 8), default=2)
    parser.add_argument("--bench", action="store_true", help="audit the Stage 8B bench variant")
    parser.add_argument("--deck-monitor", action="store_true", help="audit the passive Deck Monitor")
    parser.add_argument("--create", action="store_true", help="write a new app HEX before checking it")
    args = parser.parse_args()
    if args.bench and args.stage != 8:
        parser.error("--bench requires --stage 8")
    if args.deck_monitor and (args.bench or args.stage != 2):
        parser.error("--deck-monitor selects its own firmware variant")
    audit(args.board, args.create, args.stage, args.bench, args.deck_monitor)
