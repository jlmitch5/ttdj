"""Rebuild and check both firmwares with offline Playwright Chromium."""
import argparse
import csv
from itertools import zip_longest
from pathlib import Path
import subprocess
import sys

from playwright.sync_api import sync_playwright
from monitor_browser import check_monitor

repo = Path(__file__).resolve().parents[1]
root = repo / "build/harness"
replay = repo / "tests/fixtures/replay.csv"
UNKNOWN = 255
# Input count, TR1 rises, TR2 rises. The loop recordings include close pairs.
expected = {
    "test": (8, 8, 2), "loop4_retry": (46, 42, 10), "loop8": (51, 48, 12),
    "sweep": (129, 129, 32), "transport": (25, 25, 6), "steady": (636, 636, 159),
    "dual": (163, 84, 21)
}


def references():
    # Independent of the firmware decoder and browser event labels. Times are
    # the board tick containing the arrival, in original microsecond order.
    takes = {"test": [(500 * i, 2, i % 4 + 1, 12000) for i in range(8)]}
    with replay.open(newline="") as f:
        for row in csv.DictReader(f):
            takes.setdefault(row["scenario"], []).append((
                int(row["elapsed_us"]) // 1000, int(row["player"]),
                int(row["position"]), int(row["bpm100"])))
    assert expected.keys() <= takes.keys(), f"Missing takes: {expected.keys() - takes.keys()}"
    return takes


def expected_edges(packets, player):
    # I1 follows arrivals, suppresses repeats for 50 ticks and holds gates
    # for 10 ticks. Attach position and tempo to each rise for diagnostics.
    edges = []
    next_allowed = 0
    for tick, deck, position, tempo in packets:
        if deck != player or tick < next_allowed:
            continue
        next_allowed = tick + 50
        edges.append([tick, 3 if position == 1 else 1, position, tempo])
        edges.append([tick + 10, 0])
    return edges


# Sample real pin levels after every timer tick and every packet, including
# multiple packets within one tick. Ignore the browser's stretched lamps.
TRACE = """([player, draw]) => {
    const sim = new WebAssembly.Instance(firmware).exports;
    sim.set_display(draw);
    sim.boot(center(player));
    const data = new Uint8Array(sim.memory.buffer, sim.payload(), 96);
    const screen = new Uint8Array(sim.memory.buffer, sim.screen(), 128 * 64);
    const edges = [];
    let now = 0, previous = 0;
    function observe() {
        const pins = sim.pins();
        sim.edge_clear(); // the independent oracle samples pins, not the browser's trace
        if (pins === previous) return;
        edges.push(pins ? [now, pins, sim.position(), sim.bpm100()] : [now, 0]);
        previous = pins;
    }
    function advance(us) {
        while (now < Math.floor(us / 1000)) {
            sim.advance(++now);
            observe();
        }
    }
    observe();
    for (const event of events) {
        advance(event.us);
        data.set(event.data);
        sim.beat();
        observe();
    }
    advance(end);
    return [edges, screen.some(Boolean)];
}"""


def check_trace(page, name, packets, player):
    reference = expected_edges(packets, player)
    for draw in (True, False):
        actual, lit = page.evaluate(TRACE, [player, draw])
        case = f"{name} P{player} OLED {'on' if draw else 'off'}"
        assert lit == draw, f"{case}: unexpected framebuffer activity"
        for i, (want, got) in enumerate(zip_longest(reference, actual), 1):
            assert want == got, f"{case} edge {i}: expected {want}, got {got}"
    print(f"PASS {name} P{player}: {len(reference)} pin changes with OLED on and off")


def screen(page):
    # Compare only within this run. No baseline image, row, text or palette.
    return page.evaluate("""() => {
        const canvas = document.getElementById("oled");
        const rgba = canvas.getContext("2d").getImageData(0, 0, 128, 64).data;
        if (canvas.width !== 128 || canvas.height !== 64 ||
            new Set(new Uint32Array(rgba.buffer)).size < 2)
            throw Error("OLED is blank, uniform or incorrectly sized");
        return canvas.toDataURL();
    }""")


def check_controls(page):
    js = page.evaluate
    assert page.locator(".jack").count() == 17
    assert page.locator(".jack em").count() == 8
    state = "[board.player(), board.tr1(), board.tr2(), board.pins(), board.bpm100(), board.original()]"
    snapshot = js(state)
    page.locator("#front").focus()
    page.keyboard.down("Space")
    assert js("panel.button")
    page.keyboard.up("Space")
    assert not js("panel.button")
    for n in range(1, 9):
        page.locator(f'[aria-label="Trigger input {n}"]').hover()
        page.mouse.down()
        assert js("panel.triggers") == [i == n for i in range(1, 9)]
        page.mouse.up()
        assert not js("panel.triggers.some(Boolean)")
    page.click(".odd .jack:last-child")
    page.locator("#cvInput").press("End")
    assert js("panel.cv") == 4095
    page.click(".cv .jack:last-child")
    assert "0 V" in page.inner_text("#signal")
    page.click(".tr .jack:first-of-type")
    assert ("high" if snapshot[3] & 1 else "low") in page.inner_text("#signal")
    assert js(state) == snapshot
    print("PASS panel inputs, output inspection and I1 isolation")


def check_state(page):
    js = page.evaluate
    page.select_option("#take", "test")
    js("seek(100000)")
    page.click("#key")
    # The P2 fixture is B minor, unknown Master Tempo, with a conditional
    # C minor estimate. No extra gate or count may accompany metadata.
    key = "[board.original(), board.master_tempo(), board.estimate(), board.cents()]"
    assert js(key) == [11, UNKNOWN, 0, -14]
    assert js("[board.tr1(), board.tr2(), board.pins()]") == [1, 1, 0]
    js("runTo(1599000); board.sample()")
    assert js(key) == [11, UNKNOWN, 0, -14]
    js("runTo(1600000); paint()")
    assert js("[board.original(),board.estimate()]") == [UNKNOWN, UNKNOWN]

    # Freeze the clock so a blinking heartbeat alone cannot pass this test.
    before = screen(page)
    page.click("#key")
    with_key = screen(page)
    js("turn(center(2) + 100)")
    assert js("[board.player(),board.tr1(),board.original()]") == [2, 4, 11]
    page.click('#dial button[data-player="1"]')
    state = "[board.tr1(),board.tr2(),board.pins(),board.position(),board.bpm100(),board.original()]"
    empty = [0, 0, 0, 0, 0, UNKNOWN]
    assert js("board.player()") == 1 and js(state) == empty
    assert len({before, with_key, screen(page)}) > 1, "OLED stayed frozen across input changes"
    js("runTo(end)")
    assert js(state) == empty, "P2 traffic affected P1"

    page.keyboard.press("2")
    page.click("#restart")
    assert js(state) == [1, 1, 3, 1, 12000, UNKNOWN]
    js("runTo(9000)")
    assert js("board.pins()") == 3
    js("runTo(10000)")
    assert js("board.pins()") == 0
    page.click("#key")
    js("seek(2000000)")
    direct = js(state)
    assert direct == [5, 2, 3, 1, 12000, UNKNOWN]
    page.click("#restart")
    for _ in range(4):
        page.click("#step")
    assert js(state) == direct, "Step and seek disagree at the same beat"
    print("PASS changing OLED, metadata, key expiry, same-deck turns, deck isolation and seek vs step")


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--tree", type=Path, help="use the pinned libavr32 inputs from this prepared tree")
parser.add_argument("--out", type=Path, default=repo / "build/deck-monitor", help="save browser evidence here")
args = parser.parse_args()
subprocess.run([sys.executable, "-B", repo / "tools/harness/build.py",
                *(["--tree", args.tree] if args.tree else [])], check=True)
takes = references()
with sync_playwright() as p:
    browser = p.chromium.launch()
    page = browser.new_page(offline=True, viewport={"width": 1340, "height": 840})
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    external = []
    page.on("request", lambda r: external.append(r.url) if r.url.startswith(("http:", "https:")) else None)
    page.goto((root / "TeletypeDJ.html").as_uri())
    js = page.evaluate
    assert js("WebAssembly.Module.imports(firmware)") == []
    assert js("WebAssembly.Module.imports(monitorFirmware)") == []
    check_monitor(page, args.out)
    page.select_option("#mode", "i1")
    page.select_option("#take", "dual")
    check_controls(page)
    check_state(page)
    if "dual" in takes:
        page.select_option("#take", "dual")
        page.click('#dial button[data-player="1"]')
        js("seek(end)")
        assert js("[board.tr1(),board.tr2()]") == [79, 19]
        page.select_option("#take", "loop4_retry")
        js("seek(events[11].us)")
        page.click("#step")
        assert js("[index,board.tr1(),board.tr2(),board.pins()]") == [13, 12, 3, 3]
        page.select_option("#take", "transport")
        js("seek(8000000)")
        assert js("[board.tr1(),board.pins(),board.bpm100()]") == [12, 0, 12000]
        print("PASS dual P1, duplicate guard and transport gap")

    for name, packets in takes.items():
        page.select_option("#take", name)
        for player in sorted({row[1] for row in packets}):
            check_trace(page, name, packets, player)
        js("seek(end)")
        got = js("[index, board.tr1(), board.tr2(), board.pins()]")
        assert got == [*expected[name], 0], (name, got)
    page.select_option("#take", "test")
    page.click("#play")
    page.wait_for_function("board.tr1() >= 2", timeout=3000)
    page.click("#play")
    assert js("!playing")
    assert not errors, errors
    assert not external, external
    print("PASS browser replay counts, play and pause")
    browser.close()
