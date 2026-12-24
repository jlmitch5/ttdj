# TeletypeDJ work plan · Sunday, December 20, 2026

> **Checkpoint 6 offline CV implementation completed · 2026-12-24.** CV1 now follows the selected key and the existing MT-off sounding-pitch estimate using the proposed Doepfer A-110 range-zero convention (0 V at C1; C4 = 3.000 V, A4 = 3.750 V). Native and browser tests exercise startup/invalid-data low, MT on/off at unity, +6% speed, actual DAC update calls, quantization, CV2–CV4 low, and unchanged trigger timing. Bench voltage, oscillator tracking, XZ audio and real analyzed-root tests remain open.

> **Checkpoint 4 steady-audio measurements completed · 2026-12-22.** Installed the audited checkpoint 1–3 image, verified the full readback and bootloader version, restored the `--monitor` relay path, and measured TR1 against XZ audio at 120, 127 and accelerated ≈250 BPM. See [the checkpoint 4 bench entry](../docs/bench-log.md#2026-12-22--deck-monitor-checkpoint-4-installed-and-aligned). VBUS voltage was not measured. Handoff, WIDE/slow hardware cases, TR2-versus-audio and a triggered voice remain open.

> **Offline checkpoints 1–3 completed · 2026-12-21.** Checked the selected-deck matrix, 10 BPM floor, WIDE moves and startup/runtime VBUS. The [offline bench entry](../docs/bench-log.md#2026-12-21--offline-deck-monitor-clock-and-vbus) records timings and points to the exact tested diff, AVR32 audit and browser traces. Fader and gesture evidence is scripted. The owner authorized the startup and no-load voltage checks and [reported the OLED after a power cycle](../docs/bench-log.md#2026-12-21--rack-startup-observation). Voltage measurement and checkpoint 4 are pending.

> **Checkpoint 0 completed · 2026-12-20.** Added the root project instructions, documentation index and planning index; migrated all eight TeletypeDJ plans with reviewed repo-relative/local-only link edits; and added the tested Pages documentation subset beside the harness. Verification covered all 21 guides and eight plans, generated links and anchors, the full offline Chromium harness suite, and desktop/mobile `/ttdj/` preview navigation and downloads. No firmware, hardware or publication action was taken. Next unresolved question: checkpoint 1’s measured selected-deck baseline.

**Goal for today** — Make it possible to hear and measure whether the rack follows the deck shown on Teletype. Start by making the repo easy to resume. Then prove what the current clock does, fix the two tempo limits and check the result against XDJ-XZ audio. Give pitch a separate measurement pass. TR4 can wait if time runs short.

**Starting point** — `main` at `d2e27c4b88`. The owner reports stable extended use, slow WIDE changes, loss of lock below 30 BPM, occasional VBUS errors and suspect trigger tracking. The last logged image has local Master Tempo (MT). Confirm the installed build before assigning measurements to it. The earlier Apollo results were for I1. Deck Monitor still needs electrical timing measurements.

This is a plan only. Each numbered section is a stopping point for later work. Record the result and the next unresolved question before moving on. If bench access is blocked, keep the offline evidence and mark hardware results pending.

## 0. Give the repo a front door

Create a short root `AGENTS.md` and a single `docs/README.md` index. Link both ways from the root README, the index and the working agreement. Leave the existing 21 Markdown files and their anchors in place. Give each file a one-line description, status and “read this when…” cue. Only the first group should be routine context.

| Reader needs | Where to go in `docs/` |
| --- | --- |
| Current setup and operation | `getting-started.md`, `harness.md`, current relay sections of `pro-dj-link.md`, `roadmap.md` |
| Measurements or a bench question | `test-data.md` as the evidence index, deep links into `bench-log.md` by firmware and test, `clock-reliability.md` for measurement methods |
| Design background | `patch.md`, `multipass.md`, `usb-ethernet.md`, `bidirectional-ethernet.md` |
| Historical decisions and reproduction | `first-broadcast-plan.md`, `one-way-review.md`, `review.md`, the seven `stage-*.md` files. Retain the Stage 1 toolchain link. Label the older installed-image statements with their date and variant. |

Put the source map, commands below and bench rules in AGENTS. Point to the relevant heading instead of asking future sessions to read the whole log. Keep the current wiring and operator checklist in Getting started, controls and examples in Harness, field meanings in PRO DJ LINK, and open work in Roadmap. Append dated observations to the bench log and add a short pointer to the evidence index. Reuse those homes. A new durable guide needs a distinct purpose and an index entry in the same change. Local captures, models of a particular rig, build logs and per-run reports stay under ignored `build/`. Promote reusable checks to `tools/` or `tests/` with sanitized fixtures.

**Done when** a fresh reader can find the current firmware, rebuild it, reproduce a test, find the right wiring and distinguish I1 from Deck Monitor. Check index coverage and relative links. Classify local-only links explicitly. No bulk move, deletion or history rewrite.

### Bring the eight saved TeletypeDJ plans into the repo

Use a top-level `plans/` directory to keep planning history separate from operating guides. Link `plans/README.md` from the docs index and AGENTS. Show the active plan first and group older plans by date with their outcome or successor when known. Keep the archive out of the Pages build and routine session context.

The December 20 inventory of `~/.Codex/plans/` found these eight project plans, including this one. Leave unrelated projects alone.

- `20261217-131353-teletype-dj-usb-ethernet-bench.md`
- `20261217-221122-teletype-dj-first-ethernet-broadcast.md`
- `20261218-072007-teletype-xdj-xz-clock-reliability.md`
- `20261218-084902-teletype-bidirectional-ethernet.md`
- `2026-12-19T120013-teletype-xdj-xz-diagnostic-framework.md`
- `2026-12-19T121155-teletype-dj-deck-monitor-firmware-and-harness.md`
- `2026-12-19T165355-teletype-xz-live-status-and-telemetry.md`
- `20261220-072939-teletype-dj-deck-monitor-clock-outputs-and-pitch.md`

1. Recheck the inventory at migration time. Compare the first broadcast, clock reliability and bidirectional Ethernet plans with their related docs. Preserve the dated proposals and point readers to the current guides. No saved plan exactly matched an existing guide at inventory time.
2. Stage the moves with original filenames and no overwrites. Review machine-specific paths, private bench details and absolute links before tracking. Convert links to repo-relative paths where possible. Keep sensitive content out of Git. Verify each destination against its source, accounting for any reviewed edits, before removing its external copy. Leave any unresolved source intact and report it.
3. Put this project override in root `AGENTS.md` and link it from the README’s project guide.

> Save all TeletypeDJ plans, including plans produced by skills, directly in the repository under `plans/<YYYYMMDD-HHMMSS>-<descriptive-name>.md`. Update `plans/README.md` when creating or superseding a plan. This project rule overrides the personal default of saving plans under `~/.Codex/plans/`. Keep one canonical copy in the repo. Update the existing plan for revisions to the same work.

**Migration check** — Account for all eight files, verify index links and check that no unrelated plan moved. The old folder should contain no verified, successfully migrated TeletypeDJ copies.

### Verification for every firmware tweak

Start with a failing case or a measured baseline. Keep the regression in native C and the offline browser where the behavior is observable. After the final edit, export fresh sources, test, rebuild and audit Deck Monitor, and replay the same revision in the rebuilt browser harness. Use the Python environment with Playwright and Chromium installed.

```sh
set -eu
tree=$(bash tools/prepare.sh "${mp_repo:?pinned Multipass clone}" "${stage_root:?verified ttdj-builder share}")
bash tools/test.sh "$tree" --deck-monitor
bash tools/build.sh "$tree" --deck-monitor
board="$tree/multipass/monome_euro/teletype"
python3 -B tools/check-stage2.py "$board" --deck-monitor --create
python3 -B tests/harness.py --tree "$tree"
shasum -a 256 "$board/ttdj-deck-monitor-app.hex" build/harness/TeletypeDJ.html
```

On this Mac, the parent of the export recorded in `build/manual-mt/tree.txt` contained `first/multipass` with both pinned Git revisions at planning time. Recheck the VM mount and pins before using it. Temporary paths can disappear. The fallback is in `docs/getting-started.md`. Never reuse the edited or stale export itself. Run the native `--bench-slice` check too when shared code affects I1.

Keep revision, any uncommitted diff, flags, hashes and test summaries together. The harness recompiles the shared C to WebAssembly and simulates the board. The AVR32 application gets a separate image audit. Only the bench can establish electrical results. Update the image checker and offline source ZIP list if new linked code requires it. Keep startup outputs low, runtime flash writes disabled and the Deck Monitor receive path passive.

### Finish checkpoint 0 with selected docs beside the emulator

After the index settles, extend `.github/workflows/pages.yml` to keep the tested emulator at `/ttdj/` and render an explicit subset under `/ttdj/docs/` from the same Markdown. Start with the index’s public subset, Getting started, Harness, current relay instructions and Roadmap. Add reciprocal navigation. Resolve repo-only references to GitHub, handle local-only links as text, and preserve the standalone HTML and source/license ZIP. Keep these docs outside the offline payload.

Preview under the project subpath. Check links, anchors, mobile layout, downloads and offline Chromium replay. Inspect the staged file list for stray captures, firmware, build output or private details. Stop at a local preview until publication is authorized. A push to main can deploy automatically.

## 1. Record the baseline before changing the clock

Follow a packet through `src/frame.c` → `src/ecm.c` → `src/decks.c` → `src/clock.c`. Compare the snapshot rendered by `src/monitor.c` with GPIO writes in `src/diagnostic.c`. The top BPM is the local oscillator. The deck column is the observed target. A new source label can precede phase lock. During Auto ambiguity, distinguish the previously followed deck, the master candidate and MASTER WAIT.

Extend `tests/fixtures/monitor.json` and `tools/harness/scenarios.py`. Assert results in `tests/monitor.c` and `tests/monitor_browser.py`. Use the existing `master_signal` and `deck_signal` ECM paths in `tools/harness/monitor-board.inc`. Hardware relay transport currently updates the display while the clock continues. The synthetic status path can latch a stop and even treats LOOP differently. Also compare the board’s roughly 100 ms foreground sampling with the harness’s more frequent service. Match board behavior for the comparison.

Build an independent expected timeline from the scripted deck grids, bar positions, controls and fresh relay reports. Log accepted beats, rejected inputs, active source, state, target and local periods, OLED values, actual pin rises and falls. Use the reference grid to check both the OLED and the pins. Retain time-stamped live control actions for deterministic replay. The current pitch slider only reaches ±6%, so use scripted WIDE cases first.

| Take | What must be distinguishable |
| --- | --- |
| P1 at 120 and P2 at 127, offset beat ones | P1 → P2 → P1 by knob and Auto, including switches just before and after a downbeat. Add equal BPM with different bar phases to expose wrong TR2 selection. |
| Play, pause, cue/play, hot cue, loop in/out, jog, fader moves, load and MT taps | Selected versus other deck. A mixer fade alone need not change master. Log the actual master flags. MT alone must leave timing unchanged. |
| Overlapping masters, paused master, stale reports, missing beats and USB loss | No phantom switch, duplicate hit or burst. Report what continues during HOLD and how the grid returns. |

**Decision** — Separate a wrong source, a slow rate change, a phase offset, a wrong bar and a transport-policy difference. Save a minimal reproduction for each real discrepancy. Use the six recorded beat takes in `tests/fixtures/replay.csv` as controls. They contain no reliable button timestamps.

## 2. Fix WIDE and slow playback

**Large moves.** The current code limits both period and phase corrections to 2% of the current period per accepted beat. A clean 30 → 250 jump needs roughly 105 period updates by that rule alone. That is about 25 seconds at 250 BPM. The reverse can take over three minutes. Log rejected observations and time in HOLD to explain any longer upward delay.

Keep the existing fine correction near lock. For a large change, confirm the new rate with two consistent fresh observations from the selected deck. Try a bounded fast change proportional to the remaining period error, tapering near target. If the remaining old countdown would miss the new grid, schedule the next safe future edge against the confirmed beat. Keep the 10 ms pulse and 50 ms guard on TR1/TR2. Never replay missed beats. Re-anchor TR2 to a confirmed beat one. Measure rate convergence, phase lock and correct bar separately.

Test both directions on a 125 BPM grid at 0.24× and 2×, ramps, reversals, a single bad report, source changes and missing beats. **Proposed target** on clean steps is rate within 1% by two target beats after confirmation, LOCK within two bars and correct TR2 on the following beat one. Report elapsed seconds from the actual change as well. Preserve steady 120/127 behavior, the five-minute 127 BPM reference and loss recovery.

**Slow playback.** Both `monitor_observe` and `clock_observe` reject effective BPM below 30. Start with one shared, tested lower bound of 10 BPM. Check 10, 15, 20, 25, 29.99, 30 and just above, plus below-range, zero, stopped and corrupt inputs. Audit fixed-point period, signed delayed-phase math, time wrap, beat freshness, HOLD and Auto readiness. A 10 BPM beat is six seconds apart. A fresh relay report and a fresh beat have different lifetimes.

Compare passive beat-only with the monitor relay. Measure actual XZ beat and status intervals, rate fields and gaps. The Mac forwards incoming status. Its poll timeout does not set the deck’s cadence. If fresh speed and a verified same-track base are available, evaluate prediction between beats. Only a beat establishes phase. Invalidate prediction on stale data, load, stop or source change. Do not add network requests without evidence that useful fresher data exists. Report the lowest demonstrated tempo and any limitation near zero.

## 3. Recheck startup VBUS before bench work

First identify the actual screen and image. The older diagnostic prints `ERR VBUS 1`. Current Deck Monitor normally renders `USB LOST / WAIT`. The USBB driver acknowledges the error interrupt before calling `ecm_power_error()`, which clears receive readiness. The fixed code 1 is an event indicator. Reading the acknowledged interrupt again cannot establish recovery.

For an empty-port startup event, retain a timestamp and fault count, show a pending indication and schedule one nonblocking foreground check around 200 ms later. Verify that the pinned driver’s live VBUS sense (`Is_otg_vbus_high()`), host mode and fault history can establish recovery on this board. Clear only the matching transient display warning when healthy. Require normal enumeration for receive readiness. Keep persistent, repeated, ambiguous and runtime faults visible. Never force power, restart USB blindly or hide a newer error.

Inject clean, transient, persistent, repeated, late and unplug cases in the native and browser shims. Check just before and after the deadline, including timer wrap, with gates and CV still safe. On authorized cold starts log empty-port indications and an independent no-load USB voltage check. Stop with the adapter disconnected on unresolved faults or suspect power. A cleared message alone does not validate power.

## 4. Prove the existing jacks against real audio

**Bench rules for AGENTS** — Get explicit authorization for hardware writes and live network operations. Guide one physical action at a time and wait for the observation. Verify the installed image, backups and recovery path before any flash. Use only the audited application image for that revision. Never flash raw `multipass_tt.hex`. Keep the bootloader intact. The recorded stock backup has no demonstrated restore.

- Use the tested full-speed CDC-ECM RTL8153 adapter. For direct beats use XZ LINK EXTENSION → adapter → Teletype. For Auto, transport and keys use Mac on EXTENSION and Teletype on spare CH4 LINK. Quit rekordbox, leave player numbers 3/4 free, verify the isolated wired interface each time and run one `key-bridge --monitor` instance. The historical interface was `en7`. Keep the I1 raw-frame bench and synthetic senders off this network.
- Start with the existing `build/alignment/` accented 120 and 127 BPM tracks, verified grids and sync off. Reuse Quadratt attenuation, Apollo LINE inputs, monitoring muted, 44.1 kHz and a short level check. `tools/trigger-capture.c` records 1/2 or 1/3. Use 1/3 for a gate versus XZ audio, 1/2 for TR1 versus TR2. For a nonrepeatable handoff capture both gates and distinct deck references on one sample clock by extending the input map first. Otherwise use separate labeled takes and limit conclusions accordingly.
- Record 32 complete bars per steady tempo. Then perform the section 1 script and WIDE/slow cases. Use distinguishable click sounds or separate channels, preserve a reference through fades and mark button, knob, fader and master changes on a common timeline. Save relay/beat timestamps and synchronized video of the OLED and deck lights where useful. Align clocks with a shared cue and check drift at the end. Flag unobservable intervals.

**Score** each take against the audio grid. Expect 128 TR1 and 32 TR2 rises in each steady 32-bar 4/4 take, TR2 coincident with beat one and no missed or extra pulses. Report pulse widths, signed median edge-minus-click offset, p95 deviation, worst excursion, drift, handoff latency and first correct bar. Separate transition windows from locked passages. The prior I1 lead of about 14–16 ms is a comparison only. Check a triggered voice separately to include attack time. Replay any failing input sequence offline before changing compensation.

## 5. Add Run, then decide whether ×24 earns TR4

Use [Pamela’s Disco §4.3.2](https://assets.busycircuits.com/docs/alm049-manual.pdf#page=6) as the musical reference. Apply it to the same committed P1, P2 or Auto source as the clock.

| Output | Proposed behavior and test |
| --- | --- |
| TR1 / TR2 | Keep quarter note and downbeat. Preserve today’s free-running behavior through gaps and pauses in the first pass. Score confirmed-stop muting as a separate musical choice before changing it. |
| TR3 Run | High for fresh PLAY, cue-play or LOOPING. Low on pause, cue standby, end or unload. Use explicit transport values. Start low, stay low without transport, drop on expiry or USB loss and show unknown distinctly. During an unresolved handoff use only the still-selected deck while its transport is fresh. No pulse when switching between two playing decks. |
| TR4 ×24, optional | Derive 24 evenly spaced rises per quarter from the same fractional phase. Test ongoing clock with Run low for receiver pre-sync. A 250 BPM clock needs a 10 ms cycle and 300 BPM needs 8.33 ms. Use separate pulse timing with clear high and low intervals. The TR1 guard cannot serve TR4. |

Expose all pin transitions in the harness, including foreground Run changes. Drain the 128-entry edge buffer without loss. Measure counts, pulse widths, spacing, phase and restart under sweeps, handoff, redraw and USB pressure. Verify Run level with DC-capable equipment. Check ×24 against TR1 and an actual 24 PPQN receiver if available. Require 3,072 rises in 32 complete playing bars, no merged pulses, stalls, drift or TR1/TR2 regression. If unreliable or unverified, leave TR4 low in the normal build and document the observed limit. Do not hold up pitch.

## 6. Measure CV1 and audible pitch

**Reference.** [1 V/oct](https://intellijel.com/support/eurorack-101/) defines a slope of 83.333 mV per semitone. The oscillator sets the reference pitch. Use its documented offset if available. Otherwise propose [Doepfer’s A-110 range-zero convention](https://doepfer.de/a110_tec.htm) with 0 V at C1 (32.703 Hz). That puts C4 at 3.000 V and A4 at 3.750 V. Tune the oscillator to 440 Hz with the A4 voltage applied. Record the actual reference, range and oscillator settings.

1. **Offline first.** CV outputs currently initialize to zero. The key display in `src/key.c` and the 100 cents/s pitch-class glide in `src/decks.c` lose absolute octave information. Give CV1 an explicit register and continuous speed ratio. With MT off, add `log2(speedQ20 / 1048576)` volts to the base note. MT on holds the base. Preserve octaves across B/C, half and double speed. Use a dedicated A4 test reference so a sine need not be analyzed as a key. Keep CV2–4 at zero. Define startup, missing key, stale speed, source change, unload and range behavior. Start at zero, hold and flag invalid data without retuning to a guessed root, and never wrap an out-of-range code.
2. **Prove the output path.** Add a harness DAC trace and compare against independent voltage and frequency calculations, including quantization in the pinned DAC driver. Exercise the actual update call. Check SPI/OLED traffic and trigger timing together. On the bench measure CV1 with a meter across octaves and semitone steps, then record oscillator output ascending and descending without retuning. Separate voltage error, oscillator tracking and settling time. At the proposed offset, 2.75, 3.75 and 4.75 V should give 220, 440 and 880 Hz.
3. **Play against the deck.** Generate a clean, sustained 440 Hz WAV with a sync cue and verified grid. Record XZ audio and the oscillator on separate channels of one clock. Match the local MT star to the XZ light manually per deck. Disable other pitch shifts. Take unity, ±6%, slow ramps, abrupt changes, return to zero and supported WIDE points. With MT off compare both signals to `440 × speed` and to each other. Repeat with MT on as a fixed-pitch control. At +6% expect 466.4 Hz with MT off and 440 Hz with MT on.
4. **Follow actual analyzed roots.** Export known-key musical clips with clear tonics, including major/minor, an accidental and B → C. Verify exported and relayed keys separately. Use a declared octave for each root. Try P1, P2, Auto and a late reply after a track change. Distinguish incorrect analysis from CV error.

Report signed cents `1200 × log2(oscillator Hz / XZ Hz)`, median, p95 absolute error, worst error and response delay. Keep moving and settled windows separate. A provisional listening target is within ±5 cents when settled. Establish the static error floor before attributing moving error to firmware. Retain raw audio privately and put only the measurement summary and reproducible method in the repo.

## 7. End-of-day handoff, commits and push readiness

Close out everything worked on today, including partially completed checkpoints. Leave the branch ready for review and an authorized push.

1. **Reconcile the day’s work.** Review the branch, upstream, commits since the starting revision, staged and unstaged changes and untracked files. Account for the repo organization, migrated plans, Pages, firmware, harness, fixtures, tools and bench results that actually changed. Preserve unrelated work separately. Keep private captures, backups, generated binaries and machine-specific settings out of commits.
2. **Bring the repo up to date.** Reconcile the README, docs and plan indexes, current behavior, bench evidence and roadmap with the final code. Mark deferred items and distinguish the last tested hardware image from the latest build. Refresh the Pages preview if later changes affected it. Use the existing plan and evidence log for the handoff.
3. **Verify the final changes.** Match test results and image hashes to the final sources. Run the checkpoint 0 checks for any changes made since the last verified build. Check links and the Pages file list where affected. Record failed, skipped and hardware-only checks explicitly.
4. **Make local commits.** Stage only reviewed changes in coherent groups. Keep behavior changes with their regression tests and relevant documentation. Inspect each staged diff and run `git diff --cached --check` before committing. Use descriptive commit subjects. Preserve existing commits and flag incomplete work separately.
5. **Check push readiness.** Inspect the cumulative diff and commit list against the intended upstream, confirm the remote and target branch, and check for divergence. Identify any uncertainty about remote freshness. Verify a clean working tree or account for every remaining change. Report commit hashes, validation, excluded files, blockers and a ready or blocked verdict. A push to main can deploy Pages automatically. Stop before pushing or publishing unless explicitly authorized.

Record what passed in simulation, in the image audit and on hardware separately. Include the best reproduction, measured limits, unresolved blocker and next smallest test. If time is short, prioritize a reproducible selected-deck trace, corrected tempo behavior and one trustworthy gate-versus-audio take over extra outputs.
