# TeletypeDJ · Build the two-deck diagnostic and its offline test harness

**Implementation handoff for GPT-6.2 Sol / Extra High · 19 December 2026**

Working directory is the TeletypeDJ repository root. Planning baseline `main` at `356658f`, clean. Check current instructions and status first. Preserve unrelated edits. One implementation task with one targeted review and one correction plus reverification pass. Do the work in this session without delegation or another planning round.

## Deliverable and boundaries

Produce a real, build-only **Deck Monitor** firmware variant and a self-contained, browser-playable **build/harness/TeletypeDJ.html** that uses its C clock, deck model, beat decoder, key math, gate logic and OLED renderer. Default the browser to a useful playing-decks snapshot, paused for inspection. Keep the current **I1** behavior selectable as the reference. Deliver native tests, the reproducible scenario library, offline Chromium tests, a short comparison report and the AVR32 build audit. Keep the default hardware build passive and unchanged.

The owner prioritizes continuous musical time, gradual correction and a legible side-by-side screen. The session should answer whether the design behaves correctly in simulation and fits a linked AVR32 image. Electrical timing and the fields a real XZ emits remain separate bench questions.

- **Board scope:** passive, broadcast beats from P1 and P2, local clock, knob selection, physical TR1/TR2 code and OLED. With beats alone, display unknown transport, master and keys. No fabricated state or synthetic event feeders in the AVR32 image. Keep other gates and all CV at zero. No preset writes.
- **Harness scope:** emulate the ideal status and metadata service using explicitly labeled synthetic observations, including failures. Feed those observations through the same C state transitions. Exercise real beat payloads through the existing USB receive simulation. Leave active player presence, directed networking, TCP, deck control and live metadata retrieval for a different session.
- No USB hardware operations, bench senders, live network traffic to DJ gear, flash, erase, restore, publication, commit or push. Use the existing VM, toolchain and offline browser workflow. Starting the existing build VM via the build helper for an offline compilation is in scope. Never treat a build as permission to install it. Preserve old images, private captures and backups.
- For design context see [research and evidence](2026-12-19T120013-teletype-xdj-xz-diagnostic-framework.md) and approved visual reference (local-only sketch, not tracked). The latter is a sketch. Use the actual pinned font, existing Teletype faceplate, amber palette and browser controls. All requirements below stand alone.

## 1 · Build a small shared C core

Read `src/{diagnostic.c,diagnostic.h,ecm.c,frame.c,pulse.c,key.c}`, `tools/harness/{board.c,build.py,harness.js,index.html,style.css}`, `tests/{harness.py,display.c,host.c}` and `docs/{harness.md,getting-started.md}`. Follow current C99 and freestanding conventions.

1. Introduce one opt-in flag such as `TTDJ_DECK_MONITOR`. Keep this variant distinct from `TTDJ_STAGE8B`. Preserve default and I1 builds and legacy ABI. Use small modules such as `src/decks.c`, `src/clock.c`, `src/monitor.c` plus headers as helpful. The AVR32 makefile includes every `src/*.c`, while host and WASM scripts list sources explicitly. Guard variant-only code. Do not link the full Multipass event loop.
2. **Transport → observations.** In `ecm_poll` keep rearm, USB generation/readiness checks, length validation and short interrupt locks. Decode a completed frame once. Publish validated beats for **both** decks before knob filtering. Keep the baseline selected-player `pulse_start` path exclusive to legacy builds. Use the existing decoder and retain raw base BPM and Q20 speed for the new path. Timestamp as close to completed receipt as practicable. Never retain a borrowed USB buffer. A receive fault invalidates observations and pending requests, independent of the running clock.
3. **Observations → state.** Maintain fixed-size per-deck records. Track beat/time/position, effective tempo and speed, trusted status/time, transport, master/sync/on-air, identity, key provenance, MT on/off/unknown and transient event/confidence. Keep “known false” distinct from unknown. Timestamp beats and status independently. Coalesce display work. Count invalid and duplicate observations per player. Model key requests as one bounded pending job plus completion, failure or timeout. Match network session, deck, load generation, source player, slot, type, track ID and request token. Discard stale replies even after A → B → A. Invalidate on unload, media/session change and expired status. Reuse `key_update` for valid effective speed. Avoid repeated lookup on fader moves. No synchronous waits.
4. **State → instrument.** Give the clock and renderer read-only snapshots. The oscillator alone produces edges after acquisition. Use bounded integer/fixed-point math, fixed storage, no new heap allocations in the hot path. Timer context handles due edges and pulse-off. Prepare corrections outside the interrupt, then hand off a consistent small update under a bounded lock. Protect multiword and multi-field reads on AVR32. Keep rendering, USB parsing, logging, key calculations and user help outside the timer.

### Clock behavior to implement and test

These are initial **simulation defaults** for an experiment. Keep tuning constants together and report any justified deviation.

- Start silent. Seed from the first credible selected beat and its effective BPM. Emit at most one initial gate, then schedule all following edges locally. Require three consistent beats for LOCK. Reject duplicates within 50 ms per deck. Preserve close *cross-deck* arrivals. Maintain fractional phase across 1 ms ticks, including 31-bit timer rollover. Keep the 10-tick high time and shared output guard. TR2 coincides with TR1 on the local first beat of each four-beat bar.
- Start with a phase correction of 1/8 of signed nearest-beat error, limited to ±2% of the period per beat. Move period toward the trusted new tempo gradually, also rate limited. Use multiple missing periods to classify a gap. Never infer a tempo halving from a missing beat. Never move the next deadline into the past. Avoid repeated phase corrections from one observation. Document lock tolerance and limits.
- After lock, missing beats for 1.5 expected periods → HOLD at the last trusted tempo and local bar phase. Continue **indefinitely** through loss of packets, status, Ethernet or USB, subject to explicit mute. Loss of status alone leaves a healthy beat lock intact. Start with 200 ms simulated status cadence and 750 ms status expiry. Never infer pause from silence. Reconnection invalidates old observations, never oscillator phase.
- On a credible return use SLEW until phase error settles. A late beat, handoff, loop boundary or hot cue never triggers a second edge. Keep bar realignment separate and wait for a trustworthy beat one. The physical knob chooses P1 or P2 with hysteresis in this variant. Changing source retains both histories, cumulative output counts and local phase. Tempo-master changes never silently switch the clock. I1 retains P1–P6.
- Provide a harness-only choice for confirmed stops. Default to **mute gates, keep phase** and allow **keep gates running**. Pause, cue standby, end and unload must be fresh explicit events. A transport mute stays latched through stale data until explicit play or local override. Complete an existing pulse normally. A distinct manual gate mute works in every state. Browser Pause freezes virtual time and never simulates a deck stop. Never create backlog hits on unmute.

## 2 · Compile and expose the same behavior in the harness

- Extend `tools/harness/build.py` to embed both the existing I1 WASM and a passive monitor WASM with its shared C files in the single HTML. Reuse cached libavr32 inputs, clang, wasm-ld and the import-free board shims. No runtime downloads. Isolate bench-only variables in `board.c`. A separate thin adapter is acceptable. Do not replicate decision logic or text rendering in JavaScript.
- Expose typed exports for boot, time advance, inputs, both deck snapshots, simulated status and request results, link transitions, clock/error/age counters, display pixels and actual gate edges. Maintain the real 64 + 64 + 10 beat receive path. Simulate actual session loss and rearm in the board adapter. Never inject into an unready endpoint.
- **Critical integration detail:** today `runTo()` asks `beat()` if a gate fired. During HOLD a timer can create an entire pulse between packets or browser repaints. Capture every pin-mask transition with its virtual timestamp, including timer-only edges. Drain bounded batches when advancing large intervals, handle overflow explicitly and include the final falling edge where applicable. Read actual pin levels and edge counts in tests. Stretched lamps are visual only.
- Give the harness a scenario selector with provenance, Monitor/I1 switch, P1/P2 controls, Play/Pause, Restart, Step, scrub, replay speed and a P2 pitch control from −6% to +6% with 0.05% increments on synthetic takes. Include a clear way to play out a loss and restore signal on demand, switch pause policy and mute. Recorded data stays immutable. Distinguish playback speed from deck pitch.
- Show both incoming beat lanes, outgoing TR1/TR2 and marked scenario transitions on the same time axis. An adjacent inspector should explain the current observation and show source age, clock state, phase error, rejected duplicates, and stale or failed requests. Switching mode should compare like timestamps and sources where possible. Clearly identify synthetic-only inputs that I1 ignores. Keep all original recorded replays and the I1 key preview.

## 3 · Match the approved 128×64 display and explain it on hover

Use eight 8-pixel rows. Inverse means bright full-width background and dark text. Reserve x=0–62 for P1 and x=65–127 for P2. Draw the divider only through rows 1–6. Fit by the real proportional glyph widths. Example synthetic frame at +5.10% on P2:

```text
 P2 LOCK   126.12 BPM   ← inverse, rack clock
 P1 M      | >P2
 PLAY   B3 | PLAY  B2
 120.00    | 126.12
 Am 8A     | Bm 10A
 MT? IF OFF| MT? IF OFF
 Am +0c    | Cm -14c
       STATUS OK        ← inverse, shared health
```

The sketch shows logical grouping. Draw by pixel coordinates with separate per-field clipping. Keep I1’s dirty-row and one-scanline scheduling. A change to inverse style or a disappearing value must invalidate old pixels. Preserve two distinguishable marks for the selected clock source and tempo master. Show unknowns explicitly, including missing or stale speed/key. Use a short-lived annotation for a possible reverse or jump without erasing a persistent fault. Give USB loss precedence over status loss, then beat loss and optional metadata notices. Expose secondary faults in the inspector.

**Each displayed item needs an explanation.** Give every logical field a stable ID, player or global scope, bounds and formatted value. Derive hit boxes from the C layout via WASM exports or a build-generated shared definition. Keep long explanatory strings in the browser. Map pointer coordinates using the actual canvas bounding rectangle and native 128×64 coordinates at any zoom or pixel density. Cover empty/unknown cells and row whitespace with a useful fallback. Anchor the tooltip beside the screen, keep it in the viewport and show a small highlight on the hovered field without painting over OLED data.

- Cover clock source, LOCK/HOLD/SLEW/MUTE/acquiring, internal BPM, player ID, selection arrow, master, transport, beat within bar, effective BPM, musical key, Camelot code, MT?, IF OFF, estimated key, residual cents, transients and bottom status. Distinguish master deck from pitch lock, rack BPM from reported BPM and nearest-key offset from total pitch change. For example, “P2 · Cm −14c. If Master Tempo is off, +5.10% raises Bm by 86 cents. That's 14 cents below Cm. The switch state is unknown.” Show the actual current value, how it was obtained, age or unknown reason and consequence for sound.
- Supply matching help for the knob, jacks, lamps, USB, front button, counters, transport, speed controls, scenario markers and timeline. Retain I1 inspection and give its diagnostic rows contextual line help. Avoid duplicate native title popups.
- Keyboard focus must reveal the same help. Tap/click pins or unpins a field, Escape dismisses it. Use accessible labels and descriptions, sensible focus order, and a touch-friendly field list if necessary. Keep the current field’s value live during replay. Help must never trigger notes, turn a knob, pause, seek, steal shortcuts from inputs or mutate firmware state. Do not announce every tick to screen readers.

## 4 · Use the same scenarios for play and tests

Keep the six original takes in `tests/fixtures/replay.csv` untouched. Add a small declarative suite such as `tests/fixtures/monitor.json` with a deterministic Python expander used by the builder and tests. Reuse the existing packet generator where helpful. The UI and tests consume **the same ordered event stream**. Expected outcomes stay separate from event generation and the firmware. Do not feed LOCK, HOLD, derived BPM, gate masks or expected text into the simulator as answers.

Suggested fixture contract, with times relative to each take:

```json
{
  "id": "four-second-loss",
  "source": "synthetic",
  "duration_us": 12250000,
  "initial_player": 2,
  "tracks": [{"player": 2, "base_bpm100": 12000, "speed_q20": 1048576, "first_beat": 1}],
  "events": [
    {"us": 4000000, "kind": "beats_off", "player": 2},
    {"us": 8000000, "kind": "beats_on", "player": 2}
  ]
}
```

- Use integer microseconds, absolute fractional beat accumulation and stable order for ties. Timer tick first, then scripted link/control changes, status and metadata, then beat deliveries at that timestamp. For recordings, preserve original microsecond order within the tick. Use half-open intervals for outages. Suppressed packets do not move the underlying simulated deck. Provide an explicit observation horizon independent of the final incoming packet so HOLD remains visible. Stop the browser at the horizon without inventing a transport event.
- Step should reach the next meaningful event or output edge even in a long input gap. Seeking/restarting must reproduce the same result as uninterrupted playback. Record interactive changes as timestamped input overrides for replay, or explicitly reset overrides on seek and indicate this in the UI. Keep fast-forward independent of animation frames. Build deterministic synthetic beat and status emitters, state-change markers, metadata replies with identity, loss windows and reference click times. Do not depend on private `build/key` files or stitch asynchronous XZ captures together as a real set.
- Make each of the **eight approved examples** selectable and playable with a lead-in, event, and recovery where applicable. Use a common two-deck generator and named presets or time markers for the additional cases. Include a brief “watch for” cue. The ordinary demo starts with P1 master at 120 BPM in Am, P2 selected at 126.12 BPM in Bm, MT unknown. Use 120 BPM on both decks for exact-count tests.

| Scenario | Evidence to inspect and assert |
| --- | --- |
| Both decks playing | Independent positions, keys and BPM. P2 clock and P1 master remain distinct. |
| Beat broadcasts only | Clock runs. Missing master, transport, key and MT remain unknown. |
| P2 paused then resumed | Test both policies. P1 continues. The internal phase survives and no catch-up occurs. |
| P2 key timeout | Status and beats continue, key unknown, bounded retry or explicit failure. Same edges as a successful lookup. |
| Status lost, beats present | Expire dependent fields on time. Preserve beat BPM, lock and output. |
| P2 beats lost, status fresh | Enter HOLD, preserve fresh status. Compare one missing beat, a bar and a long outage. |
| USB disconnected then restored | Both decks lose current data. Clock continues, old replies ignored. Reconnect without reboot or burst. |
| P2 returns out of phase | Return 60 ms late at 120 BPM. SLEW gradually, then LOCK without a double hit. |
| Tempo and deck changes | Ramp 120 → 127 → 120, change the master independently, then select P1 → P2 → P1. Include simultaneous arrivals, short repeats and a half/double-time ambiguity. |
| Identity and metadata | Load A → B → A using P1 media for P2, deliver obsolete success after unload and after reload. Test MT unknown, simulated on/off, zero speed, missing key and signed cents. |
| Performance gestures | Loop wrap, backward motion, slip or jog hold, known cue position crossed naturally versus jumped to. Label candidates as uncertain. Never claim a physical hot-cue press from position alone. |
| Pressure and recovery | Stalled metadata, busy redraws, status burst, delayed foreground service with timer still ticking, cable silence with USB present, startup silence and timer wrap. Exercise tick wrap by seeding time near the boundary. |

Retain **Two decks, 4-beat loop, 8-beat loop, Pause & resume, Tempo sweep, 5 min at 127 BPM, and Two bars at 120 BPM** in the chooser. A recorded silence is ambiguous. Never silently insert confirmed pause, MT or gesture evidence into those takes.

## 5 · Verification and build order

1. **Native first.** Add a targeted native C test entry in `tools/test.sh` (proposed `--deck-monitor`) covering clock, independent deck state, identity expiry and output invariants with a simulated timer. Keep passive and I1 tests intact. Compare native and WASM decisions on a small shared subset. Include malformed, stale and same-tick cases. Run the new targeted test before the browser suite.
2. **Browser.** Extend `tests/harness.py` to select I1 explicitly for its current assertions, then run the monitor suite. Preserve the independent legacy edge oracle, all original counts, both dual selections and OLED on/off traces. Use the existing offline Playwright workflow. Exercise every preset, including play across an outage, step/seek equivalence, replay speeds, and repeatability. Check announced source labels, no page errors, zero WASM imports and no server. Verify actual framebuffer pixels for inverse rows, divider, clipped fields and stale clearing. Test multiple hover targets on both decks, both bars, panel and timeline at desktop and narrow widths. Check keyboard/tap, dismissal, live updates and no state change from inspection. Save one representative screenshot of the real harness for visual review.
3. **Concrete clock checks.** For the 120 BPM fixture above use a 12.25 s horizon, first beat at 0, beats missing on [4, 8) seconds. Expect exactly 25 TR1 and 7 TR2 rises through 12 s, every width 10 ticks, eight TR1 and two TR2 during the outage, no extra edge at 8 s and low pins at the horizon. No pulses before acquisition. A 127 BPM exact synthetic grid must remain within two nominal ticks of the ideal phase after acquisition across five minutes. A +60 ms phase step at unchanged 120 BPM should settle within 10 ms in 24 returned beats with no duplicate or skipped local beat. These are proposed simulator targets. Do not loosen them to conceal failures. For most faults compare to a fault-free control with identical musical input. For real captures report differences rather than equating recorded arrival gaps with ground truth.
4. **AVR32 build only.** Add a `--deck-monitor` variant to `tools/build.sh` and an explicit matching mode to `tools/check-stage2.py`. Keep legacy checks unchanged. The checker assumes stage IDs, legacy symbols and bench-specific conditions. Verify actual linked monitor code, passive ECM, timer, decoder, OLED and gate symbols for the new variant, no bench responder or simulation entry points, and no runtime flash writers. Preserve boot/entry, ELF correspondence, map, stack, reserved regions and application-only HEX checks. The linker deliberately retains TX symbols, so verify **zero submissions** in passive tests. Keep a distinct output name, e.g. `ttdj-deck-monitor-app.hex`. Compare image span and RAM with I1 (31,076 bytes span, 10,828 static/alignment, 79,280 heap capacity and 8,192 reserved stack). Link results do not measure peak stack or timing.

### Local build recipe

The following is the **intended new CLI** once implemented. At planning time the Rust WASM linker, Python Playwright and Chromium existed. The existing `ttdj-builder` was stopped and its image was not revalidated. Set up the pinned source checkout and VM share per [getting started](../docs/getting-started.md). Use a fresh export after source or patch changes. Never modify the prior I1 export.

```sh
set -eu
cd PATH_TO_TTDJ_CHECKOUT
tree=$(bash tools/prepare.sh build/upstream/multipass "${stage_root:?set the VM share first}")
bash tools/test.sh "$tree" --deck-monitor
bash tools/test.sh "$tree" --bench-slice
python3 -B tests/harness.py
bash tools/build.sh "$tree" --deck-monitor
board="$tree/multipass/monome_euro/teletype"
python3 -B tools/check-stage2.py "$board" --deck-monitor --create
git diff --check
```

Have the new host test mode run only the monitor-focused checks. The existing `--bench-slice` already covers passive and I1. The browser test already rebuilds the HTML. If the cached inputs are absent, pass the fresh tree through to the builder from the tests or prime with `python3 -B tools/harness/build.py --tree "$tree"` first. Prefer one build. If the VM share is unavailable, prepare into `"$PWD/build"` for native and browser work and report the specific cross-build blocker separately. Restore the VM's initial state. Keep generated output, audit and screenshots in a new ignored `build/` subdirectory without overwriting earlier bench results. Never distribute the raw HEX.

## Finish and stop

- Update `docs/harness.md` and the relevant build instructions with the exact commands, shortcuts, hover guide, fields and scenarios, how to add a case, provenance, and simulation limits. Write an offline result summary with input counts, emitted edges, holds, pulse widths, p95 and worst phase error against known references, time to relock, I1 comparison and build size. Distinguish simulated time, software assertions and actual hardware evidence.
- Return clickable absolute links to the playable HTML, result summary, screenshot and build audit. Give a short “try these” walkthrough, list changed source areas, tests and limitations. Keep private captures and generated binaries out of Git. If a check fails, diagnose the first cause, allow one correction and targeted recheck. Report exact remaining failures at the checkpoint.
- Stop after the offline deliverables. No hardware, network implementation, additional sequencing or musical voices in this session.
