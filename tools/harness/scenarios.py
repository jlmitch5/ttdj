"""Expand synthetic observations. No clock outcomes belong in this generator."""
from fractions import Fraction
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from send import beat_packet

FIXTURE = ROOT / "tests/fixtures/monitor.json"
Q20 = 1 << 20


def speed_q20(pitch):
    return ((10000 + pitch) * Q20 + 5000) // 10000


def payload(player, pos, base, speed):
    data = bytearray(beat_packet(pos or 1))
    struct.pack_into(">I2xHB2xB", data, 0x54, speed, base, pos, player)
    data[0x21] = player
    return data.hex()


def expand(case):
    duration = case["duration_us"]
    start = case.get("first_us", 0)
    base = case.get("base_bpm100", 12000)
    first = case.get("first_positions", [1, 1])
    commands = sorted(case.get("events", []), key=lambda c: c[0])
    markers = []
    events, extra, repeats, deck_reports = [], [], [], []

    def emit(us, kind, data):
        order = {"select": 0, "front": 0, "link": 0, "pressure": 0, "status": 1, "master": 1, "service": 2,
                 "save_request": 2, "reply": 2, "beat": 3}
        events.append((us, order[kind], kind, data))

    for us, kind, *args in commands:
        has_label = kind in {"marker", "beats_off", "beats_on", "status_off", "status_on", "link",
                             "select", "pitch", "pressure", "save_request", "reply", "malformed",
                             "repeat", "status_set", "burst", "relay_set", "relay_off", "relay_on",
                             "old_master", "front", "deck_report"} and args and isinstance(args[-1], str)
        # Save and reply also use a string request ID in their arguments.
        if kind == "save_request" and len(args) == 1:
            has_label = False
        if has_label:
            markers.append([us, args.pop()])
        if kind in {"link", "pressure", "select", "front", "save_request", "reply"}:
            emit(us, kind, args)
        if kind == "deck_report":
            deck_reports.append((us, args[0], args[1]))
        if kind == "old_master":
            emit(us, "master", args)
        if kind == "repeat":
            repeats.append([us, args[0], args[1] * 1000])
        if kind == "malformed":
            data = payload(args[0], 0, base, Q20)
            emit(us, "beat", data)
            if args[0] == 2:
                extra.append([us, data])

    windows = {p: [] for p in (1, 2)}
    for p in (1, 2):
        gone = None
        for us, kind, *args in commands:
            if kind == "beats_off" and args[0] in (0, p) and gone is None:
                gone = us
            if kind == "beats_on" and args[0] in (0, p) and gone is not None:
                windows[p].append([gone, us])
                gone = None
        if gone is not None:
            windows[p].append([gone, duration + 1])

    for p in (1, 2):
        deck_base = case.get("deck_bpms", [base, base])[p - 1]
        pitch = case.get("pitch", 0) if p == 2 else 0
        changes = [(us, kind, args[1]) for us, kind, *args in commands
                   if kind in {"pitch", "phase"} and args[0] == p]
        tick, index, n = Fraction(start), 0, 0
        copies = [(us, delay) for us, player, delay in repeats if player == p]
        while tick <= duration:
            while index < len(changes) and changes[index][0] <= round(tick):
                _, kind, value = changes[index]
                if kind == "pitch":
                    pitch = value
                else:
                    tick += value
                index += 1
            us = round(tick)
            if us <= duration and not any(a <= us < b for a, b in windows[p]):
                data = payload(p, (first[p - 1] - 1 + n) % 4 + 1, deck_base, speed_q20(pitch))
                emit(us, "beat", data)
                while copies and copies[0][0] <= us:
                    _, after = copies.pop(0)
                    if us + after <= duration:
                        emit(us + after, "beat", data)
            n += 1
            tick += Fraction(6000000000 * Q20, deck_base * speed_q20(pitch))

    if case.get("status", True):
        decks = {p: {"track": {1: 101, 2: 201}[p], "source": p, "slot": 2, "type": 1,
                     "transport": 1, "known": 7, "flags": 5 if p == 1 else 6,
                     "mt": 255, "cue": -1, "offset": 0, "motion": 0, "speed": None,
                     "pitch": case.get("pitch", 0) if p == 2 else 0}
                 for p in (1, 2)}
        observation_times = set(range(0, duration + 1, 200000))
        observation_times.update(us for us, kind, *_ in commands
                                 if kind in {"status_set", "burst", "status_on", "link"})
        allow = {1, 2} - set(case.get("key_block", []))
        status_off = set()
        link = True
        i = 0
        for us in sorted(observation_times):
            burst = 0
            while i < len(commands) and commands[i][0] <= us:
                _, kind, *args = commands[i]
                i += 1
                if kind == "status_set":
                    decks[args[0]].update(args[1])
                elif kind == "burst":
                    burst = args[1]
                elif kind in {"pitch", "status_on", "status_off"}:
                    p = args[0]
                    if kind == "pitch":
                        decks[p]["pitch"] = args[1]
                    elif kind == "status_off":
                        status_off.update([p] if p else [1, 2])
                    else:
                        status_off.difference_update([p] if p else [1, 2])
                elif kind == "link":
                    link = bool(args[0])
                elif kind == "keys_on":
                    allow.add(args[0])
                elif kind == "keys_off":
                    allow.discard(args[0])
            if not link:
                continue
            for p, d in decks.items():
                if p in status_off:
                    continue
                speed = d["speed"]
                if speed is None:
                    speed = speed_q20(d["pitch"])
                row = [p, d["track"], d["source"], d["slot"], d["type"], d["transport"],
                       d["known"], d["flags"], d["mt"], speed,
                       max(0, us // 1000 + d["offset"]), d["cue"], d["motion"], 0]
                for _ in range(1 + burst):
                    emit(us, "status", row)
            if us + 80000 <= duration and allow:
                emit(us + 80000, "service", sorted(allow))

    if "master_roles" in case:
        roles = [[r, 0] for r in case["master_roles"]]
        enabled = {1, 2}
        timeline = [(us, kind, args) for us, kind, *args in commands
                    if kind in {"relay_set", "relay_off", "relay_on"}]
        times = set(range(0, duration + 1, 200000))
        times.update(us for us, _, _ in timeline)
        i = 0
        for us in sorted(times):
            while i < len(timeline) and timeline[i][0] <= us:
                _, kind, (p, *args) = timeline[i]
                i += 1
                scope = [p] if p else [1, 2]
                if kind == "relay_set":
                    roles[p - 1] = args[:2]
                elif kind == "relay_off":
                    enabled.difference_update(scope)
                else:
                    enabled.update(scope)
            for p in sorted(enabled):
                emit(us, "master", [p, *roles[p - 1], us // 1000])

    # Deck relay reports are generated on the same 200 ms observation cadence
    # as status. Each report stays active until the next state change for that
    # deck, while its timestamp remains fresh for the monitor's 750 ms rule.
    if deck_reports:
        rows = {p: {"track": {1: 101, 2: 201}[p], "source": p, "slot": 2, "type": 1,
                    "transport": 1, "key": 255, "mt": 255, "speed": None,
                    "pitch": case.get("pitch", 0) if p == 2 else 0}
                for p in (1, 2)}
        timeline = deck_reports
        active = {p: dict(rows[p]) for p in (1, 2)}
        next_i = 0
        for us in range(0, duration + 1, 200000):
            while next_i < len(timeline) and timeline[next_i][0] <= us:
                _, p, fields = timeline[next_i]
                active[p].update(fields)
                next_i += 1
            for p in (1, 2):
                row = active[p]
                speed = speed_q20(row["pitch"]) if row["speed"] is None else row["speed"]
                events.append((us, 2, "deck", [p, row["transport"], row["key"], row["mt"],
                    row["source"], row["slot"], row["type"], row["track"], speed, us // 1000]))

    events.sort(key=lambda e: (e[0], e[1]))
    return {
        "name": case["name"], "duration": duration, "player": case["initial_player"],
        "source": "Synthetic observations", "cue": case.get("cue_us", 0),
        "watch": case["watch"], "offset": case.get("offset_ms", 0), "start": start,
        "pitch": case.get("pitch", 0), "base": case.get("deck_bpms", [base, base])[1], "markers": markers,
        "p2_first": first[1],
        "p2_windows": windows[2],
        "p2_phase": [[us, args[1]] for us, kind, *args in commands if kind == "phase" and args[0] == 2],
        "p2_extra": extra,
        "p2_repeats": [[us, after] for us, p, after in repeats if p == 2],
        "p2_beats": [[us] for us, _, kind, data in events if kind == "beat" and bytes.fromhex(data)[0x21] == 2],
        "events": [[us, kind, data] for us, _, kind, data in events],
    }


def scenarios():
    spec = json.loads(FIXTURE.read_text())
    return {case["id"]: expand(spec["defaults"] | case) for case in spec["cases"]}
