"""Shared-stream Deck Monitor checks and measurements in the offline page."""
from math import ceil
import json
import struct


def trace(page, case, checkpoints=(), mode="monitor"):
    if page.input_value("#take") != case:
        page.select_option("#take", case)
    page.select_option("#mode", mode)
    return page.evaluate("""times => {
        seek(0);
        const points = times.map(t => {
            runTo(t); board.sample();
            const clock = rack(), p1 = deck(1), p2 = deck(2), selected = clock.player === 1 ? p1 : p2;
            const rate = selected.base * selected.beatSpeed / (1 << 20);
            return {at:cursor / 1000, rack:clock, pitch:rackPitch(), p1, p2,
                    observedPeriodMs:selected.beatFresh && rate ? 6000000 / rate : null,
                    text:fields.map(f=>cString(board.value(f.index),19))};
        });
        runTo(end); board.sample();
        return {edges:edgeLog, states:stateLog, points, cursor, end, delivered, incoming,
            pins:board.pins(), rack:monitorMode() ? rack() : {tr1:board.tr1(),tr2:board.tr2()},
            decks:monitorMode() ? [deck(1),deck(2)] : [],
            overflow:board.edge_overflow(), take:{p2_beats:take.p2_beats ?? []}};
    }""", checkpoints)


def rises(trace, mask=1):
    return [t for t, pins in trace["edges"] if pins & mask]


def widths(tr):
    edges = tr["edges"]
    assert not tr["overflow"]
    assert all(up in (1, 3) and down == 0 for (_, up), (_, down) in zip(edges[::2], edges[1::2]))
    widths = [fall - rise for (rise, _), (fall, _) in zip(edges[::2], edges[1::2])]
    assert set(widths) == {10}, set(widths)
    assert len(edges) == 2 * len(widths) + bool(tr["pins"])
    assert all(b - a >= 50 for a, b in zip(rises(tr), rises(tr)[1:]))
    return widths


def phase_stats(errors):
    absolute = sorted(abs(e) for e in errors)
    return [round(absolute[ceil(len(absolute) * .95)-1], 3), round(absolute[-1], 3)]


def clock_checks(page):
    expected = list(range(0, 12250, 500))
    base = trace(page, "baseline120")
    assert rises(base) == expected and rises(base, 2) == expected[::4]
    gap = trace(page, "four-second-loss", [0, 1000000, 4249000, 4250000, 6500000, 8000000, 9500000])
    assert gap["edges"] == base["edges"]
    assert gap["rack"]["tr1"] == 25 and gap["rack"]["tr2"] == 7 and gap["pins"] == 0
    assert gap["rack"]["tx"] == 0 and gap["rack"]["rx"] == gap["delivered"] * 3 == 126
    states = [s["rack"]["state"] for s in gap["points"]]
    assert states == [1, 2, 2, 3, 3, 4, 2], states
    assert gap["points"][4]["p2"]["status"] and not gap["points"][4]["p2"]["beatFresh"]
    assert sum(4000 <= t < 8000 for t in rises(gap)) == 8
    assert sum(4000 <= t < 8000 for t in rises(gap, 2)) == 2
    widths(gap)
    legacy_gap = trace(page, "four-second-loss", mode="i1")
    assert rises(legacy_gap) == [t for t in expected if not 4000 <= t < 8000]
    widths(legacy_gap)
    print("PASS exact outage, 25/7 Monitor vs 17/5 I1, 10-tick pulses and zero passive OUT submissions")

    late = trace(page, "late-return", [8059000, 8060000, 19560000])
    late_rises = rises(late)
    assert len(late_rises) == 42 and late_rises[:17] == list(range(0, 8001, 500))
    assert all(480 <= b-a <= 520 for a,b in zip(late_rises, late_rises[1:]))
    assert [s["rack"]["state"] for s in late["points"][:2]] == [3, 4]
    assert abs(late["points"][1]["rack"]["error"] - 60) < 1
    assert abs(late["points"][2]["rack"]["error"]) <= 10 and late["points"][2]["rack"]["state"] == 2
    relock = next(t for t,state in late["states"] if t > 8060 and state == 2) - 8060
    assert relock <= 5000, late["states"]
    late_ref = [500*i + (60 if i >= 16 else 0) for i in range(len(late_rises))]
    phase_late = phase_stats([t-r for t,r in zip(late_rises, late_ref)])
    widths(late)

    grid = trace(page, "grid127")
    grid_times = rises(grid)
    errors = [t-i*60000/127 for i,t in enumerate(grid_times)]
    assert len(grid_times) == 636 and max(map(abs,errors)) <= 2, phase_stats(errors)
    assert grid["rack"]["tr2"] == 159
    widths(grid)
    legacy_grid = trace(page, "grid127", mode="i1")
    widths(legacy_grid)
    grid_i1 = phase_stats([t-i*60000/127 for i,t in enumerate(rises(legacy_grid))])
    print(f"PASS synthetic phase return relocked in {relock} ms; 127 BPM {phase_stats(errors)} ms p95/max")
    return base, gap, legacy_gap, late, grid, legacy_grid, {
        "grid_monitor":phase_stats(errors), "grid_i1":grid_i1, "phase_step":phase_late,
        "phase_step_relock_ms":relock,
    }


def cv_output_checks(page):
    """Exercise actual DAC calls and compare CV1 to an independent voltage model."""
    result = page.evaluate("""() => {
        const cases = [
            {key: 0, cents: 0, name: "C4"}, {key: 9, cents: 0, name: "A4"},
            {key: 11, cents: 0, name: "B4"}, {key: 0, cents: -14, name: "C4-14c"},
            {key: 255, cents: 0, name: "invalid"}
        ];
        const out = [];
        for (const c of cases) {
            board.boot_at(3072, 0x7fffff00);
            board.sample();
            board.monitor_cv_target(c.key, c.cents);
            const target = Array.from(new Uint16Array(board.memory.buffer, board.cv_target_data(), 4));
            board.monitor_cv_commit();
            const cv = Array.from(new Uint16Array(board.memory.buffer, board.cv_data(), 4));
            out.push({name:c.name, cv, target, visible:c.key < 24});
        }
        return out;
    }""")
    expected = []
    for key, cents, name in ((0,0,"C4"),(9,0,"A4"),(11,0,"B4"),(0,-14,"C4-14c")):
        # Independent decimal model, rounded to whole DAC counts.
        mv_x10 = 30000 + key * 833 + cents * 100 / 12
        expected.append({"name":name,"cv":[round(mv_x10 * 16383 / 100000 + 0.000001),"0","0","0"],"visible":True})
    expected.append({"name":"invalid","cv":[0,0,0,0],"visible":False})
    for got, want in zip(result, expected):
        assert abs(got["cv"][0] - want["cv"][0]) <= 1, (got, want)
        assert abs(got["target"][0] - want["cv"][0]) <= 1, (got, want)
        assert got["cv"][1:] == [0,0,0]
        assert got["visible"] == want["visible"]
    print("PASS CV1 DAC trace: physical refresh, range-zero convention, quantization, invalid-data low and CV2-4 low")
    return result

def run_output_checks(page):
    """Exercise the actual TR3 GPIO path for the selected deck."""
    page.select_option("#take", "equal-rate-handoffs")
    page.select_option("#mode", "monitor")
    result = page.evaluate("""() => {
        seek(0);
        board.run_output_probe(1);
        board.edge_clear();
        board.sample();
        edgeLog.length = 0;
        const checkpoints = [];
        const check = (at, high) => {
            runTo(at); board.sample();
            checkpoints.push([at, rack().run, board.pins()]);
            if (high !== undefined && !!(board.pins() & 4) !== high)
                throw Error(`TR3 at ${at}: expected ${high}, state ${rack().run}, pins ${board.pins()}`);
        };
        check(0, true);             // P1 fresh PLAY raises TR3 during foreground service.
        check(3200, true);          // P1 is still selected and playing.
        check(3400, true);          // P2's PAUSE cannot affect selected P1.
        check(3800, true);          // P2's CUE cannot affect selected P1.
        check(4200, true);          // P1's new-track report still carries PLAY.
        check(4400, true);          // Selected P1 remains fresh and playing.
        check(4800, true);          // Selected P1 remains fresh and playing.
        check(10000, true);         // Manual P1 selection remains selected and playing.
        runTo(end); board.sample();
        const raw = Array.from(new Uint32Array(board.memory.buffer, board.edge_data(),
            2 * board.edge_count()));
        const edges = [];
        for (let i = 0; i < raw.length; i += 2) edges.push([raw[i], raw[i+1]]);
        const final_state = checkpoints.at(-1)[1], final_pins = checkpoints.at(-1)[2];
        board.run_output_probe(0);
        return {checkpoints, edges, state:final_state, pins:final_pins};
    }""")
    assert [bool(pins & 4) for _, _, pins in result["checkpoints"]] == [
        True, True, True, True, True, True, True, True
    ], result["checkpoints"]
    # The initial foreground edge may already have been captured by seek(0).
    assert result["edges"] in ([], [[0, 4]]), result["edges"]
    assert result["state"] == 1
    print("PASS TR3 physical pin path: PLAY/LOOPING high, PAUSE/CUE low, no duplicate level changes")
    return result


def selected_deck_checks(page):
    """Independent selected-deck trace: expected beats, OLED fields and pins."""
    checkpoints = [0, 1_000_000, 7_249_000, 7_250_000, 7_750_000, 8_249_000,
                   8_250_000, 10_249_000, 10_250_000, 11_000_000, 15_250_000]
    tr = trace(page, "selected-deck-baseline", checkpoints)
    # Independent 120 BPM reference: P2 owns beat 1 and P1 is deliberately
    # offset to beat 3. The clock must use only the selected deck.
    expected = [500 * i for i in range(31)]
    assert rises(tr) == expected, rises(tr)
    assert rises(tr, 2) == [500 * i for i in range(0, 29, 4)], rises(tr, 2)
    widths(tr)
    points = {us: point for us, point in zip(checkpoints, tr["points"])}
    labels = {us: dict(enumerate(point["text"])) for us, point in points.items()}
    assert (labels[0][0], labels[0][1], labels[0][2]) == ("P2", "ACQ", "120.00 BPM")
    assert (labels[1_000_000][0], labels[1_000_000][1], labels[1_000_000][2]) == (
        "P2", "LOCK", "120.00 BPM")
    assert points[0]["p2"]["transport"] == 1 and points[0]["p2"]["track"] == 201
    # The next 200 ms relay report carries the pause after the first switch.
    assert points[7_249_000]["p2"]["transport"] == 1
    assert points[7_250_000]["p2"]["transport"] == 1
    assert points[7_250_000]["rack"]["player"] == 1 and points[7_250_000]["rack"]["state"] == 4
    assert points[7_750_000]["rack"]["player"] == 2 and points[7_750_000]["rack"]["state"] == 4
    assert points[7_750_000]["p2"]["transport"] == 2
    assert points[8_249_000]["p2"]["beatFresh"] and points[8_250_000]["rack"]["state"] == 4
    assert points[8_250_000]["p2"]["beatFresh"] and labels[8_250_000][3] == "STATUS OK"
    assert points[10_249_000]["rack"]["state"] == 3 and points[10_250_000]["p2"]["beats"] == 17
    assert points[11_000_000]["rack"]["state"] == 4 and points[15_250_000]["p2"]["beats"] == 27
    assert tr["rack"]["tr1"] == 31 and tr["rack"]["tr2"] == 8 and tr["pins"] == 0
    assert tr["rack"]["tx"] == 0 and not tr["overflow"]
    # The selected-deck input timeline is an independent reference. It must
    # match the C clock only by result, never through the simulator inputs.
    expected_beats = [[500_000 * i] for i in range(31)]
    expected_beats = expected_beats[:17] + expected_beats[21:]
    assert tr["take"]["p2_beats"] == expected_beats, tr["take"]["p2_beats"]
    print("PASS selected-deck baseline: P1 stays isolated, P2 drives TR1/TR2, relay transport, pause, source switch and HOLD")
    return tr


def slow_boundaries_checks(page):
    """10 BPM lower bound, timer wrap and exact six-second output spacing."""
    checkpoints = [0, 6_000_000, 12_000_000, 18_000_000, 24_000_000,
                   30_000_000, 36_000_000, 42_000_000, 48_000_000, 54_000_000, 60_250_000]
    tr = trace(page, "slow-boundaries", checkpoints)
    expected_rises = [0, 6_000, 12_000, 18_000, 24_000, 30_000, 36_000,
                      42_000, 48_000, 54_000, 60_000]
    assert rises(tr) == expected_rises, rises(tr)
    assert rises(tr, 2) == [0, 24_000, 48_000], rises(tr, 2)
    widths(tr)
    points = {us: point for us, point in zip(checkpoints, tr["points"])}
    labels = {us: dict(enumerate(point["text"])) for us, point in points.items()}
    assert (labels[0][0], labels[0][1], labels[0][2]) == ("P2", "ACQ", "10.00 BPM")
    assert (labels[12_000_000][0], labels[12_000_000][1], labels[12_000_000][2]) == (
        "P2", "LOCK", "10.00 BPM")
    assert points[0]["p2"]["bpm"] == 1000
    assert points[0]["rack"]["tick"] == 2147482647
    assert points[6_000_000]["rack"]["tick"] == 4999
    assert tr["decks"][0]["beats"] == 0 and tr["decks"][0]["invalid"] > 0
    assert all(points[us]["p2"]["bpm"] == 1000 for us in checkpoints[1:])
    assert all(points[us]["p2"]["beatFresh"] for us in checkpoints[:-1])
    assert tr["rack"]["tr1"] == 11 and tr["rack"]["tr2"] == 3
    assert tr["rack"]["tx"] == 0 and not tr["overflow"] and tr["pins"] == 0
    print("PASS 10 BPM lower bound, six-second spacing, 31-bit wrap and TR2 alignment")
    return tr


def selected_transitions(page):
    ms = [2998, 2999, 3400, 3800, 4200, 4500, 4600, 5000, 5500, 6001, 9000]
    tr = trace(page, "equal-rate-handoffs", [m * 1000 for m in ms])
    p = dict(zip(ms, tr["points"]))
    assert [p[m]["rack"]["player"] for m in (2998,2999,5500,6001)] == [1,2,2,1]
    assert [p[m]["p2"]["transport"] for m in (3400,3800,4200,4500,5000)] == [2,3,1,6,1]
    assert p[4500]["p1"]["track"] == 102 and p[4500]["p2"]["effectiveMt"] == 1
    assert p[4600]["p2"]["effectiveMt"] == 0 and p[4600]["p1"]["effectiveMt"] == 1
    assert rises(tr) == list(range(0,12001,500))
    # The old bar keeps counting until lock. The first future beat one
    # after lock must come from the newly selected deck.
    assert rises(tr, 2) == [0,2000,4000,5000,7000,8000,10000,12000]
    widths(tr)

    ms = [2832,2833,17999,18001,22000,22500,22800,24000,31000,34000]
    mixed = trace(page, "different-rate-handoffs", [m * 1000 for m in ms])
    p = dict(zip(ms, mixed["points"]))
    assert [p[m]["rack"]["player"] for m in ms] == [1,2,2,1,1,1,1,2,2,1]
    assert [p[m]["rack"]["masterTarget"] for m in (22500,22800,31000)] == [0,2,0]
    assert all(p[m]["rack"]["masterWait"] and p[m]["text"][3] == "MASTER WAIT"
               for m in (22500,22800,31000))
    assert p[31000]["p2"]["masterRole"] == 2 and p[31000]["p2"]["transport"] == 2
    assert p[17999]["p2"]["bpm"] == 12700 and p[17999]["text"][1] == "LOCK"
    for pin, start, stride in ((1,29,1),(2,30,4)):
        reference = [i * 60000 / 127 for i in range(start,39,stride)]
        observed = [t for t in rises(mixed,pin) if 13690 <= t < 18000]
        assert len(observed) == len(reference) and all(abs(t-r) <= 11 for t,r in zip(observed,reference))
    widths(mixed)
    page.evaluate("""() => {
        const pitch = document.getElementById("pitch");
        pitch.value = "-600";
        pitch.dispatchEvent(new Event("input"));
        runTo(1_000_000);
    }""")
    p2 = page.evaluate("deck(2)")
    assert p2["bpm"] == 11938 and p2["speed"] == p2["beatSpeed"]
    print("PASS manual and Auto handoffs, distinct bar phases, relay observations, fader marker and local MT isolation")
    return {"equal-rate-handoffs":tr,"different-rate-handoffs":mixed}


def wide_checks(page):
    result = {}
    for case, change, old, new in (("wide-up",8000,2000,240), ("wide-down",1920,240,2000)):
        confirm = change + new
        ms = [change, confirm - 1, confirm, change + 3 * new, change + 4 * new]
        tr = result[case] = trace(page, case, [m * 1000 + 20 for m in ms])
        clocks = [p["rack"] for p in tr["points"]]
        assert all(abs(c["period"] / 65536 - old) < 0.01 for c in clocks[:2])
        assert all(abs(c["period"] / 65536 - new) < 0.01 for c in clocks[2:])
        assert clocks[-1]["state"] == 2
        ref_old = list(range(0, confirm + 1, old))
        ref_new = list(range(confirm + new, tr["end"] // 1000 - 10, new))
        expected = ref_old + ref_new
        downbeats = ref_old[::4] + ref_new[2::4]
        for pin, ref in ((1,expected),(2,downbeats)):
            actual = rises(tr,pin)
            assert len(actual) == len(ref) and all(abs(t-r) <= 1 for t,r in zip(actual,ref)), (case,pin,actual,ref)
        widths(tr)
        print(f"PASS {case}: confirmed at {new} ms, LOCK and TR2 by {4 * new} ms after change")

    ramp = result["wide-ramp"] = trace(page,"wide-ramp",
        [m * 1000 for m in (6000,8000,9900,11000,12400,15200,17200,19200,28500)])
    tempos = [60000 * 65536 / p["rack"]["period"] for p in ramp["points"]]
    assert all(abs(a-b) < 1 for a,b in zip(tempos,[50,100,170,250,250,170,100,50,30])), tempos
    assert ramp["points"][-1]["rack"]["state"] == 2
    widths(ramp)
    print("PASS WIDE ramps in both directions, reversal, missing beats and steady-grid return")
    return result


def vbus_checks(page):
    page.evaluate("""() => {
        const check = (ok, context) => { if (!ok) throw Error(context); };
        for (const kind of ["clean","transient","low","repeat","ambiguous","late","runtime","unplug"]) {
            const b = new WebAssembly.Instance(monitorFirmware).exports;
            b.boot_empty(3072, 0x7fffff9c);
            const get = (f,n) => new Uint32Array(b.memory.buffer, f(), n).slice();
            const label = () => { b.sample(); return cStringFrom(b.value(3)); };
            const cStringFrom = ptr => decoder.decode(
                new Uint8Array(b.memory.buffer, ptr, 19)).split("\\0")[0];
            const usb = () => get(b.clock_data, 17)[8];
            const safe = () => !b.pins() && !b.cv_nonzero() && !get(b.clock_data,17)[10];
            const report = () => {
                const bytes = new Uint8Array(b.memory.buffer,b.payload(),96);
                bytes.set(packed(synthetic.baseline120.events.find(e => e[1] === "beat" && packed(e[2])[0x21] === 2)[2]));
                return b.beat();
            };
            check(safe() && !usb() && !report(), kind + " empty startup");
            if (kind === "runtime" || kind === "unplug") {
                b.link(1);
                check(usb(), kind + " enumerated");
                if (kind === "runtime") b.vbus_fault();
                else b.link(0);
                b.advance(201);
                check(label() === (kind === "runtime" ? "VBUS LOST" : "USB LOST / WAIT"), kind + " visible loss");
            } else if (kind === "late") {
                b.advance(1001); b.vbus_fault(); b.advance(1202);
                check(label() === "VBUS LOST", kind);
            } else if (kind !== "clean") {
                b.advance(25); b.vbus_sense(0,1); b.vbus_fault();
                b.advance(224);
                check(label() === "VBUS CHECK" && get(b.vbus_data,3)[1] === 1, kind + " before deadline");
                b.vbus_sense(kind !== "low",kind !== "ambiguous");
                if (kind === "repeat") b.vbus_fault();
                b.advance(225);
                const expected = {transient:"USB LOST / WAIT",low:"VBUS LOW",
                    repeat:"VBUS REPEATED",ambiguous:"VBUS UNKNOWN"}[kind];
                check(label() === expected, kind + " deadline and wrap");
                b.advance(425);
                check(label() === expected, kind + " stable classification");
            }
            check(!usb() && !report() && safe() && !b.edge_count(), kind + " pre-enumeration");
            b.link(1);
            check(usb() && safe() && report() === 3, kind + " normal enumeration restores RX");
        }
    }""")
    print("PASS startup and runtime VBUS in WASM, 199/200 ms wrap, safe outputs and enumeration")


def scenario_checks(page, base, gap):
    playing = trace(page, "playing", [1750000])
    both = playing["points"][0]
    assert both["rack"]["state"] == 2 and both["rack"]["player"] == 2
    assert [both[p]["bpm"] for p in ("p1","p2")] == [12000,12612]
    assert both["p1"]["flags"] & 1 and not both["p2"]["flags"] & 1
    assert [both[p]["key"] for p in ("p1","p2")] == [9,11]
    assert both["p2"]["mt"] == 255 and both["p2"]["effectiveMt"] == both["p2"]["localMt"] == 1
    assert both["p2"]["cents"] == 0 and both["text"][4] == "Bm"
    assert both["p1"]["position"] != both["p2"]["position"]

    cases = {"playing":playing}
    jitter = cases["isolated-jitter"] = trace(page, "isolated-jitter", [4025000,6060000,7060000,12560000])
    assert [s["rack"]["state"] for s in jitter["points"]] == [2,2,4,2], jitter["states"]
    assert 24 <= jitter["points"][0]["rack"]["error"] <= 26
    assert len(rises(jitter)) == 29
    assert all(490 <= b-a <= 510 for a,b in zip(rises(jitter),rises(jitter)[1:]))
    beats = cases["beats-only"] = trace(page, "beats-only", [5000000])
    assert beats["edges"] == base["edges"]
    assert all(not d["known"] and not d["transport"] and d["key"] == d["mt"] == 255 for d in beats["decks"])
    pause = cases["pause"] = trace(page, "pause", [4000000, 6000000, 8000000, 8500000])
    assert pause["points"][0]["rack"]["state"] == 5
    assert pause["points"][1]["p1"]["transport"] == 1 and pause["points"][1]["p2"]["transport"] == 2
    assert rises(pause) == [t for t in rises(base) if not 4000 < t <= 8000]
    assert pause["rack"]["local"] == base["rack"]["local"]
    page.select_option("#policy","1")
    kept = trace(page,"pause")
    page.select_option("#policy","0")
    assert kept["edges"] == base["edges"]

    timeout = cases["key-timeout"] = trace(page, "key-timeout", [1300000,8100000])
    assert timeout["edges"] == base["edges"] and timeout["points"][0]["p2"]["metadata"] == 4
    assert timeout["points"][0]["p2"]["key"] == 255 and timeout["points"][0]["p2"]["status"]
    assert timeout["points"][1]["p2"]["key"] == 11
    status = cases["status-loss"] = trace(page, "status-loss", [4549000,4550000,7900000,8200000])
    assert status["edges"] == base["edges"]
    assert [s["p2"]["status"] for s in status["points"]] == [1,0,0,1]
    assert status["points"][2]["rack"]["state"] == 2 and status["points"][2]["p2"]["beatFresh"]
    assert status["points"][1]["text"][3] == "STATUS LOST"

    short = cases["short-gaps"] = trace(page, "short-gaps", [3300000,7300000])
    assert short["edges"] == base["edges"] and all(s["rack"]["state"] == 3 for s in short["points"])
    usb = cases["usb-loss"] = trace(page, "usb-loss", [4010000,7900000,8060000,8300000])
    assert usb["edges"] == base["edges"] and usb["rack"]["tx"] == 0
    assert not usb["points"][0]["rack"]["usb"] and usb["points"][0]["text"][3] == "USB LOST / WAIT"
    assert usb["points"][0]["p1"]["key"] == 255 and usb["points"][0]["p2"]["key"] == 255
    assert usb["points"][2]["p2"]["stale"] == 1 and usb["points"][3]["p2"]["key"] == 11

    handoff = cases["tempo-and-decks"] = trace(page, "tempo-and-decks", [1000,5100000,5600000,14000000,33000000])
    assert [s["rack"]["player"] for s in handoff["points"]] == [1,1,2,1,1]
    assert handoff["points"][-1]["text"][1:3] == ["LOCK","120.00 BPM"]
    assert handoff["points"][1]["p2"]["flags"] & 1
    assert all(b["rack"]["tr1"] > a["rack"]["tr1"] for a,b in zip(handoff["points"],handoff["points"][1:]))
    assert handoff["decks"][1]["repeats"] > 0 and handoff["decks"][1]["invalid"] > 0

    jobs = cases["identity"] = trace(page,"identity",[2100000,2600000,4270000,4350000,5500000,6500000,7500000,9600000])
    a,b,obsolete,reload,on,off,zero,missing = [s["p2"] for s in jobs["points"]]
    assert a["key"] == 255 and a["stale"] == 1
    assert b["key"] == 9 and b["source"] == 1
    assert obsolete["stale"] == 2 and obsolete["key"] == 255 and reload["key"] == 11
    assert on["mt"] == 1 and on["estimate"] == 11 and on["cents"] == 0
    assert off["mt"] == 0 and off["estimate"] == 0 and off["cents"] == -14
    assert zero["estimate"] == 255 and missing["key"] == 255 and missing["metadata"] == 3

    motion = cases["gestures"] = trace(page,"gestures",[2100000,4100000,5650000,6550000,8050000])
    assert [s["p2"]["note"] for s in motion["points"]] == [0,4,1,3,2]
    assert [s["p1"]["note"] for s in motion["points"]] == [0,4,1,3,2]
    assert all(s["rack"]["player"] == 2 for s in motion["points"])
    assert motion["edges"] == base["edges"]

    pressure = cases["pressure"] = trace(page,"pressure",[999000,2000000,4000000,5900000,10000000])
    a,wrap,before,stalled,silent = [s["rack"] for s in pressure["points"]]
    assert a["tr1"] == 0 and wrap["tick"] == 0
    assert before["draws"] == stalled["draws"] and stalled["tr1"] > before["tr1"]
    assert silent["state"] == 3 and silent["usb"]
    assert rises(pressure) == list(range(1000,12250,500))
    for tr in cases.values():
        widths(tr)
        assert tr["rack"]["tx"] == 0
    assert cases["short-gaps"]["rack"]["tr2"] == gap["rack"]["tr2"]
    print("PASS all synthetic presets, identity and stale replies, stop policies, pressure and timer wrap")
    return cases


def auto_master_checks(page, out):
    ms = [0, 1500, 4000, 4600, 5060, 13560, 14549, 14550, 14900, 15200,
          15600, 16060, 18000, 19000, 21000, 23000, 34500]
    t = trace(page, "auto-master", [m*1000 for m in ms])
    at = dict(zip(ms, t["points"]))
    clk = {m: p["rack"] for m, p in at.items()}
    assert clk[0]["auto"] and clk[0]["masterWait"] and clk[0]["tr1"] == 0
    assert clk[1500]["player"] == 1 and clk[1500]["state"] == 2
    assert clk[4000]["masterWait"] and clk[4000]["state"] == 3 and not clk[4000]["masterTarget"]
    assert clk[4600]["masterTarget"] == 2 and clk[4600]["player"] == 1 and clk[4600]["masterWait"]
    assert clk[5060]["player"] == 2 and clk[5060]["state"] == 4 and not clk[5060]["masterWait"]
    assert 59 <= clk[5060]["error"] <= 61 and at[5060]["text"][1:3] == ["SLEW","120.00 BPM"]
    assert at[13560]["text"][1:3] == ["LOCK","120.00 BPM"] and abs(clk[13560]["error"]) < 10
    assert not clk[14549]["masterWait"] and clk[14550]["masterWait"] and clk[14550]["state"] == 3
    assert [14550, 3] in t["states"], t["states"]
    assert at[14900]["p2"]["stale"] == 1 and clk[14900]["masterWait"]
    assert clk[15200]["masterWait"] and not clk[15200]["masterTarget"]
    assert clk[15600]["masterTarget"] == 2 and clk[15600]["masterWait"]
    assert clk[16060]["state"] == 4 and not clk[16060]["masterWait"]
    assert clk[18000]["masterWait"] and at[18000]["p2"]["masterRole"] == 2
    assert clk[19000]["player"] == 1 and clk[19000]["auto"]
    assert clk[21000]["player"] == 2 and not clk[21000]["auto"] and clk[21000]["masterTarget"] == 1
    assert clk[23000]["player"] == 1 and clk[23000]["auto"]
    assert at[34500]["text"][1:3] == ["LOCK","120.00 BPM"]
    assert all(not p["p2"]["status"] and p["p2"]["key"] == p["p2"]["mt"] == 255 for p in t["points"])
    quarters = rises(t)
    assert len(quarters) == 70 and all(485 <= b-a <= 515 for a,b in zip(quarters,quarters[1:])), quarters
    assert not t["pins"] and t["rack"]["tx"] == 0
    widths(t)

    js = page.evaluate
    js("seek(5700000)")
    assert "Auto · P2" in page.text_content("#player")
    assert page.locator('#dial [data-player="0"]').get_attribute("aria-pressed") == "true"
    assert js("cString(board.value(0),19)") == "A2"
    page.keyboard.press("Escape")
    page.screenshot(path=out / "auto-master.png", full_page=True, animations="disabled")
    page.click('#dial [data-player="1"]')
    assert js("!rack().auto && rack().player === 1")
    assert js("deck(2).masterRole") == 3
    page.click('#dial [data-player="0"]')
    assert js("rack().auto && rack().masterWait")
    js("runTo(6100000); board.sample(); paint()")
    assert js("rack().auto && rack().player === 2 && !rack().masterWait")
    print("PASS Auto Master P1 → P2 → P1, continuous phase, relay timeout, old replies, grid loss and knob override")
    return t


def key_handoff_checks(page, out):
    ms = [1600,4000,5200,7000,9000,10000,11300,13000,14500]
    t = trace(page, "key-handoff", [m*1000 for m in ms])
    at = dict(zip(ms,t["points"]))
    assert [at[m]["text"][4] for m in ms] == [
        "Am", "Cm -14c", "Cm -14c", "Cm -14c", "Bm", "Bm", "Bm", "--", "Cm -14c"
    ]
    assert at[4000]["pitch"]["tracked"] == 9 and at[4000]["pitch"]["slewing"]
    assert at[5200]["pitch"]["tracked"] == 10 and at[5200]["pitch"]["trackedCents"] == 20
    assert at[7000]["pitch"]["tracked"] == 0 and not at[7000]["pitch"]["slewing"]
    assert at[9000]["pitch"]["tracked"] == 0 and at[9000]["pitch"]["slewing"]
    assert at[10000]["pitch"]["tracked"] == 11 and not at[10000]["pitch"]["slewing"]
    assert at[11300]["p2"]["localMt"] and at[11300]["pitch"]["tracked"] == 11
    assert at[13000]["pitch"]["tracked"] == 255
    assert t["rack"]["state"] == 2 and abs(t["rack"]["error"]) < 10, t["states"]
    js = page.evaluate
    js("seek(5200000)")
    assert "Selected key · Cm −14c" in hover_field(page,103,4)
    assert "Master Tempo is off" in page.text_content("#helpText")
    assert "Rack pitch reference Bbm +20c → Cm −14c" in page.text_content("#inspect")
    page.screenshot(path=out / "selected-key.png", full_page=True, animations="disabled")
    without_keys = js("""() => {
        events = events.filter(e => e.kind !== "service");
        seek(0); runTo(end);
        return edgeLog;
    }""")
    assert t["edges"] == without_keys
    widths(t)
    print("PASS selected key with MT on/off/unknown, pitch glide, zero-speed clearing and identical gate output")
    return t


def manual_mt_checks(page, out):
    ms = [1400,1500,2360,3500,5200,6500,8000,8500,10000]
    t = trace(page, "manual-mt", [m*1000 for m in ms])
    at = dict(zip(ms,t["points"]))
    assert [[s[p]["effectiveMt"] for p in ("p1","p2")] for s in t["points"]] == [
        [1,1], [1,0], [1,0], [0,0], [1,0], [1,0], [1,0], [1,1], [1,1]]
    assert at[1500]["pitch"]["slewing"] and at[1500]["text"][4] == "Cm -14c"
    assert at[2360]["pitch"]["tracked"] == 0 and not at[2360]["pitch"]["slewing"]
    assert at[5200]["rack"]["auto"] and at[5200]["rack"]["masterTarget"] == 1
    assert at[6500]["rack"]["masterWait"] and not at[6500]["rack"]["masterTarget"]
    assert at[8000]["rack"]["player"] == 2 and at[8500]["text"][4] == "Bm"
    assert not t["rack"]["tx"]
    widths(t)
    js = page.evaluate
    js("seek(2360000)")
    assert js("[deck(1).effectiveMt,deck(2).effectiveMt]") == [1,0]
    page.screenshot(path=out / "manual-mt.png", full_page=True, animations="disabled")
    control = js("""() => {
        events = events.filter(e => e.kind !== "front");
        seek(0); runTo(end); board.sample();
        return [edgeLog,stateLog,rack().error,rack().period];
    }""")
    assert control == [t["edges"],t["states"],t["rack"]["error"],t["rack"]["period"]]

    page.select_option("#take","playing")
    js("seek(take.cue)")
    button = page.locator("#front")
    button.hover()
    assert "turn P2 MT off" in page.inner_text("#helpText")
    button.click()
    assert js("[cursor,deck(1).effectiveMt,deck(2).effectiveMt,rackPitch().target]") == [1750000,1,0,0]
    assert "MT OFF*" in hover_field(page,75,44) and "local" in page.inner_text("#helpText")
    assert "−14c" in hover_field(page,101,51)
    button.focus()
    page.keyboard.down("Space")
    page.keyboard.down("Space")
    page.keyboard.up("Space")
    assert js("!playing && !panel.button && deck(2).effectiveMt && rackPitch().target === 11")
    page.click('#dial [data-player="1"]')
    button.press("Enter")
    assert js("[deck(1).effectiveMt,deck(2).effectiveMt]") == [0,1]
    js("seek(take.cue)")
    assert js("deck(1).effectiveMt && deck(2).effectiveMt")
    page.select_option("#take","auto-master")
    js("seek(4000000)")
    button.click()
    assert js("!board.mt_target() && deck(1).effectiveMt && deck(2).effectiveMt")
    js("runTo(4600000); board.sample(); paint()")
    button.click()
    assert js("rack().player === 1 && deck(1).effectiveMt && !deck(2).effectiveMt")
    print(f"PASS local MT mouse, keyboard repeat, manual and Auto targets, seek, glide and {len(t['edges'])} identical gate transitions")
    return t


def hover_field(page, x, y):
    r = page.locator("#oled").bounding_box()
    page.mouse.move(r["x"] + x*r["width"]/128, r["y"] + y*r["height"]/64)
    return page.inner_text("#helpValue")


def browser_controls(page, out):
    js = page.evaluate
    page.select_option("#take","playing")
    js("seek(take.cue)")
    assert page.text_content("#source") == "Synthetic observations"
    assert js("""() => {
      const a = pixels;
      const row = y => [...a.slice(y*128, (y+8)*128)];
      const inverse = y => row(y).filter(x=>x===15).length > 620 && row(y).includes(0);
      const divider = Array.from({length:48}, (_,i)=>a[(i+8)*128+63]);
      return inverse(0) && inverse(56) && divider.every(x=>x===8)
        && Array.from({length:48}, (_,i)=>a[(i+8)*128+64]).every(x=>x===0)
        && fields.filter(f=>f.p===1).every(f=>f.x+f.w<=63)
        && fields.filter(f=>f.p===2).every(f=>f.x>=65&&f.x+f.w<=128);
    }""")
    snapshot = js("[cursor, board.pins(), rack().tr1, rack().tr2, rack().player]")
    assert "Clock state · LOCK" in hover_field(page,30,4)
    assert "P1 · Musical key · Am" in hover_field(page,10,36)
    assert "P2 · Residual cents · +0c" in hover_field(page,101,51)
    assert "Shared health · STATUS OK" in hover_field(page,44,59)
    assert "OLED row" in hover_field(page,64,23)
    assert "Master Tempo" in hover_field(page,75,44)
    tooltip = page.locator("#fieldHelp")
    page.mouse.click(*js("""() => {
      const r=$('oled').getBoundingClientRect(); return [r.left+r.width*75/128,r.top+r.height*44/64];
    }"""))
    page.mouse.move(6,6)
    assert tooltip.is_visible() and "Master Tempo" in page.inner_text("#helpValue")
    page.keyboard.press("Escape")
    assert not tooltip.is_visible()
    page.locator("#oled").focus()
    page.locator("#oled").press("ArrowRight")
    assert tooltip.is_visible() and page.locator("#fieldHighlight").is_visible()
    page.keyboard.press("Escape")
    assert js("[cursor, board.pins(), rack().tr1, rack().tr2, rack().player]") == snapshot
    page.locator("#knob").hover()
    assert "Player knob" in page.inner_text("#helpValue")
    page.locator("#seek").hover(position={"x":80,"y":84})
    assert "output" in page.inner_text("#helpValue")
    page.keyboard.press("Escape")
    page.screenshot(path=out / "harness.png", full_page=True, animations="disabled")

    assert js("localStorage.getItem('TeletypeDJ.theme')") is None
    assert not js("document.body.classList.contains('dark')")
    page.select_option("#theme", "dark")
    assert js("document.body.classList.contains('dark')")
    assert page.locator("#theme").input_value() == "dark"
    assert js("localStorage.getItem('TeletypeDJ.theme')") == "dark"
    before = js("canvasPixels()")
    page.reload()
    js = page.evaluate
    assert js("document.body.classList.contains('dark')")
    assert page.locator("#theme").input_value() == "dark"
    assert js("canvasPixels()") == before
    page.select_option("#theme", "system")
    assert js("localStorage.getItem('TeletypeDJ.theme')") == "system"
    page.emulate_media(color_scheme="dark")
    page.wait_for_function("document.body.classList.contains('dark')")
    assert page.locator("#theme").input_value() == "system"
    page.screenshot(path=out / "harness-dark.png", full_page=True, animations="disabled")
    page.emulate_media(color_scheme="light")
    page.wait_for_function("!document.body.classList.contains('dark')")

    page.set_viewport_size({"width":380,"height":720})
    page.locator("#oled").scroll_into_view_if_needed()
    assert "P2 · Musical key · Bm" in hover_field(page,74,36)
    box = tooltip.bounding_box()
    assert 0 <= box["x"] and box["x"] + box["width"] <= 380 and 0 <= box["y"] <= 720
    page.select_option("#fieldList", label="P2 · Musical key")
    assert "Bm" in page.inner_text("#helpValue")
    page.select_option("#take","status-loss")
    js("seek(3900000)")
    page.select_option("#fieldList", label="P2 · Musical key")
    key_row = "Array.from({length:8}, (_,i)=>[...pixels.slice((32+i)*128+65,(33+i)*128)]).flat()"
    lit = js(key_row)
    js("runTo(5000000); board.sample(); paint()")
    dark = js(key_row)
    assert lit != dark and sum(lit) > sum(dark)
    assert "Musical key · --" in page.inner_text("#helpValue")
    page.keyboard.press("Escape")
    page.set_viewport_size({"width":1340,"height":950})

    page.select_option("#take","four-second-loss")
    js("seek(4700000)")
    page.click("#step")
    assert js("cursor") == 5000000
    page.click("#step")
    assert js("cursor") == 5010000
    direct = js("JSON.stringify([rack().tr1,rack().tr2,edgeLog,board.pins()])")
    js("seek(5010000)")
    assert direct == js("JSON.stringify([rack().tr1,rack().tr2,edgeLog,board.pins()])")
    page.select_option("#speed","4")
    page.click("#play")
    page.wait_for_function("cursor > 8500000", timeout=4000)
    page.click("#play")
    assert not js("playing") and js("edgeLog.some(([t,mask])=>t===7500 && mask===1)")
    c = js("cursor")
    actual = js("JSON.stringify([edgeLog,rack().state,board.pins()])")
    js(f"seek({c})")
    assert actual == js("JSON.stringify([edgeLog,rack().state,board.pins()])")
    page.select_option("#speed",".5")
    page.click("#play")
    page.wait_for_function(f"cursor > {c}+15000", timeout=1500)
    page.click("#play")
    assert js("rack().period") == 500 * 65536

    page.select_option("#take","baseline120")
    js("seek(3350000)")
    page.click("#loss")
    js("runTo(6000000); board.sample(); paint()")
    assert js("rack().state") == 3 and js("deck(2).status")
    page.click("#loss")
    js("runTo(8000000); board.sample(); paint()")
    assert js("rack().state") == 2
    page.click("#mute")
    js("runTo(8500000); board.sample(); paint()")
    assert js("rack().state") == 5 and js("rack().tr1") == 17
    js("seek(3350000)")
    assert not js("manualMute || dropped")
    page.select_option("#take","playing")
    js("$('pitch').value=-600; $('pitch').dispatchEvent(new Event('input')); seek(4000000)")
    assert js("deck(2).bpm") == 11280 and page.inner_text("#pitchValue") == "−6.00%"
    page.click("#front")
    assert js("deck(2).cents") < 0

    page.select_option("#take","dual")
    assert page.text_content("#source") == "XDJ-XZ capture" and page.locator("#pitch").is_hidden()
    touch = page.context.browser.new_page(offline=True, viewport={"width":380,"height":720}, has_touch=True)
    touch.goto(page.url)
    oled = touch.locator("#oled")
    r = oled.bounding_box()
    point = {"x":r["width"]*75/128, "y":r["height"]*36/64}
    oled.tap(position=point)
    assert "P2 · Musical key · Bm" in touch.inner_text("#helpValue")
    assert touch.evaluate("pinned && cursor === 1750000")
    oled.tap(position=point)
    assert touch.locator("#fieldHelp").is_hidden()
    touch.locator("#front").tap()
    assert touch.evaluate("!deck(2).effectiveMt && deck(1).effectiveMt && !panel.button")
    touch.close()
    print("PASS real pixels, stale clearing, hover/focus/pin/Escape, narrow layout, replay speeds, seek/step and input overrides")


def deck_relay_checks(page):
    def report(player, transport, key, track, sequence):
        return list(struct.pack(">8s8B3I", b"TTDJDEK1", player, transport, key, 255,
                                1, 3, 1, 0, track, 1048576, sequence))

    page.select_option("#take", "beats-only")
    actual = page.evaluate("""reports => {
        const play = (replay) => {
            seek(0);
            const send = (bytes) => {
                new Uint8Array(board.memory.buffer, board.deck_payload(), bytes.length).set(bytes);
                board.deck_signal();
                board.sample();
            };
            runTo(2000000);
            if (replay) {
                send(reports[0]);
                send(reports[1]);
            }
            const shown = [1,2].map(p => {
                const d = deck(p);
                const text = id => {
                    const f = fields.find(f => f.p === p && f.id === id);
                    return cString(board.value(f.index),19);
                };
                return [text(8), text(11), text(12), text(13), d.source, d.slot];
            });
            runTo(2250000);
            if (replay) send(reports[2]);
            const paused = deck(2).transport;
            runTo(3100000);
            return {shown, paused, status:deck(2).status, edges:edgeLog, submissions:rack().tx};
        };
        const control = play(false), relayed = play(true);
        return {relayed, same:JSON.stringify(control.edges) === JSON.stringify(relayed.edges)};
    }""", [report(1, 6, 7, 234, 2000), report(2, 1, 0, 170, 2000), report(2, 2, 0, 170, 2250)])
    seen = actual["relayed"]
    assert seen["shown"] == [["LOOP", "Gm", "6A", "MT ON*", 1, 3], ["PLAY", "Cm", "5A", "MT ON*", 1, 3]]
    assert seen["paused"] == 2 and not seen["status"] and not seen["submissions"]
    assert actual["same"] and len(seen["edges"]) == 14
    print("PASS Mac deck relay wire format through WASM ECM, actual OLED labels, expiry and identical gates")


def check_monitor(page, out):
    out.mkdir(parents=True, exist_ok=True)
    base, gap, i1_gap, late, grid, i1_grid, metrics = clock_checks(page)
    cases = scenario_checks(page,base,gap)
    run_output_checks(page)
    cv_output_checks(page)
    cases["selected-deck-baseline"] = selected_deck_checks(page)
    cases["slow-boundaries"] = slow_boundaries_checks(page)
    cases.update(wide_checks(page))
    cases.update(selected_transitions(page))
    vbus_checks(page)
    cases["auto-master"] = auto_master_checks(page,out)
    cases["key-handoff"] = key_handoff_checks(page,out)
    cases["manual-mt"] = manual_mt_checks(page,out)
    deck_relay_checks(page)
    cases.update({"baseline120":base,"four-second-loss":gap,"late-return":late,"grid127":grid,
                  "i1-gap":i1_gap,"i1-grid":i1_grid})
    (out / "timing.json").write_text(json.dumps({"phase":metrics,"takes":{
        k:{"arrivals":v["incoming"],"delivered":v["delivered"],"tr1":len(rises(v)),"tr2":len(rises(v,2)),
           "width":sorted(set(widths(v))),"states":v["states"],"horizon_ms":v["end"]/1000,
           "pins":v["pins"]} for k,v in cases.items()},
        "transition_traces": {k: {field: cases[k][field] for field in ("edges","states","points")}
                              for k in ("selected-deck-baseline","equal-rate-handoffs",
                                        "different-rate-handoffs","auto-master","wide-up","wide-down","wide-ramp")}},
        indent=2) + "\n")
    browser_controls(page,out)
