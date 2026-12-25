# TeletypeDJ test data

All paths below are relative to the repository root. The [public replay CSV](../tests/fixtures/replay.csv) contains all 1,050 beat payloads and relative timestamps. The files under `build/` are local bench records and generated offline evidence.

| Question | Open this first | What was connected |
| --- | --- | --- |
| [How should the clock handle real DJ moves?](#clock-replay) | `build/scenarios/scenarios.html` and `replay.csv` | XDJ-XZ → Mac |
| [Why does 127 BPM wobble?](#beat-arrivals) | `build/arrivals/comparison.html` | XDJ-XZ → Mac, with earlier trigger results plotted separately |
| [Did the OLED or Ethernet affect the pulses?](#trigger-timing) | `build/jitter/slice/comparison.html` and `comparison.csv` | Synthetic Mac beats → Teletype → Apollo 1/2 |
| [Where does TR1 land against the music?](#audio-alignment) | `build/alignment/alignment.html` | XDJ-XZ → Teletype, TR1 and XZ master → Apollo 1/3 |
| [Which two-way exchanges worked?](#two-way-ethernet) | `build/stage8b-gap/bench/live-exchange.log` and `build/stage8b-report/` | Isolated Mac dock ↔ Realtek on Teletype |
| [What do we know about keys?](#track-keys) | `build/key/bench/relay.log` and [recorded key fixture](../tests/xz-key.h) | XDJ-XZ, Mac helper and Teletype |
| [Which firmware and tests produced these results?](#firmware-and-regressions) | [Bench log](bench-log.md) and [host tests](../tests/host.c) | Build, simulation and device readback evidence |
| [How did Deck Monitor handle WIDE moves and startup VBUS?](bench-log.md#2026-12-21--offline-deck-monitor-clock-and-vbus) | `build/offline-steps-1-3.4zTQ4O6N/` | Native C, offline Chromium and AVR32 image audit |
| [How does the installed clock align with XZ audio?](bench-log.md#2026-12-22--deck-monitor-checkpoint-4-installed-and-aligned) | `build/deck-monitor-audio.94zF7J/` | XDJ-XZ → Teletype, TR1 and XZ master → Apollo 1/3 |
| [What did the TR3 Run installation verify?](bench-log.md#2026-12-23--tr3-run-installed-and-functionally-verified) | Bench log | DFU validation and owner-observed relay/transport/TR1–TR3 behavior |
| [How was the CV1 physical DAC path verified?](bench-log.md#2026-12-24--cv1-dac-refresh-confirmed-on-hardware) | `build/cv1-5v-fixed-20261224-171255/`, `build/dac-refresh-fix-20261224-171138/` | Fixed 5 V image produced oscillator pitch change; fixed production image read back successfully; key-dependent voltage and tracking remain open |
| [What did the rack show after a power cycle?](bench-log.md#2026-12-21--rack-startup-observation) | Bench log | Owner-reported Deck Monitor OLED |

**Keep the local evidence.** [Git ignores `build/`](../.gitignore). A fresh clone includes the replay fixture. It omits audio, raw network logs, generated reports, local analysis scripts and firmware snapshots. The clock ZIP covers the six replay takes only. Preserve the other directories separately if moving machines. Stock recovery files live outside the checkout. The [roadmap](roadmap.md#whats-left-on-the-bench) lists remaining hardware and app work.

## Clock replay

The [listener](../tools/beat-arrivals.py) recorded 96-byte UDP beat payloads from the XZ on the Mac dock (`en7`), excluding copies received on other interfaces. The XZ played standalone USB tracks with sync off. Teletype and the Apollo were outside this measurement.

| CSV in `build/scenarios/` | Packets | What to preserve in a replay |
| --- | ---: | --- |
| `sweep.csv` | 129 | 120 → 127.20 → 120 BPM. Two roughly 945 ms gaps each skip one beat position. The cause is unknown. |
| `transport.csv` | 25 | A 3.078 s gap after packet 12. Pause, resume and hot cue were reported. The cue press has no separate timestamp. |
| `loop4_retry.csv` | 46 | Four identical beat-1 pairs about 3 ms apart. The operator rejected the first take, `loop4.csv`, which stays outside the replay and ZIP. |
| `loop8.csv` | 51 | Three similar pairs. Reads 34 and 35 arrived in reverse timestamp order. Keep both. |
| `dual.csv` | 163 | P1 at 120 BPM and P2 at 127 BPM. The streams overlap for 33.6 s. The closest cross-deck pair is 106 µs apart. |
| `steady.csv` | 636 | Five minutes at 127 BPM. All 635 position transitions are in order. Intervals span 468.446–481.163 ms. |

**Use `tests/fixtures/replay.csv` for the offline clock comparison.** Each scenario starts at elapsed time zero. Reset clock and player state between takes. Advance simulated time using `elapsed_us`. Preserve gaps and repeated payloads. For `dual`, leave both players on the same timeline and let the clock select the player. The packets contain no record of the Teletype knob, so supply switch times separately.

- `event` gives time order within a take. `read_order` points back to the original CSV row number in the `beat` column. `position` runs from 1 to 4, `bpm100` is effective BPM in hundredths and `payload_hex` holds the original UDP payload.
- The raw CSVs retain the kernel receive timestamp (`kernel_us`) and the monotonic application read time (`read_ns`). Compare elapsed times within each clock. The steady take spans 300.030 s and 299.999 s respectively. Announced delays total 300.001 s. These differences do not establish deck drift.
- `replay.py` wrapped the saved payloads in synthetic headers. The host build of [the firmware decoder](../src/frame.c) matched player, position and BPM on **1,050 of 1,050** events. See `decoder-check.txt`. The [harness tests](harness.md#what-the-checks-establish) have since checked 2,086 simulated gate changes with OLED refresh enabled and disabled.

The ZIP contains the six CSVs with logs and summaries, the combined replay, chart, analysis scripts, decoder sources and checksums. Its `README.md` explains how to regenerate the replay in a fresh directory. To verify the bundle offline from the repository root, run

```sh
(cd build/scenarios && shasum -a 256 -c TeletypeDJ-clock-captures.zip.sha256)
unzip -tq build/scenarios/TeletypeDJ-clock-captures.zip
```

## Beat arrivals

Use `build/arrivals/120.csv` and `127-c.csv`. Each contains 128 consecutive P2 beats beginning on a downbeat. The earlier `127.csv` and `127-b.csv` are incomplete. The archived listener for this series is `build/scenarios/beat-arrivals-before.py`. The current listener also supports scenarios.

In [these two runs](bench-log.md#stage-8b--deck-2-beat-packets-timed-directly), all 254 intervals were within 1.5 ms of the preceding packet’s announced delay. At 127 BPM the deck advertised 470 or 480 ms even though the pitch multiplier stayed at unity. The reported base BPM varied between 126.94 and 127.03, explaining the changing OLED number. The longer steady take had 27 delays outside that 470/480 pair. Avoid assuming a fixed 10 ms step.

## Trigger timing

All ten [32-bar takes](bench-log.md#stage-8b--i1-trigger-timing) captured **128 TR1 beats and 32 TR2 downbeats each**. The table gives the 95th percentile of absolute TR1 interval error in milliseconds against spacing between the Mac’s send-call starts. Smaller values mean the output spacing tracked the sender more closely. This measures interval variation. Absolute signal latency requires a shared timing reference.

| Image and condition | Directory under `build/jitter/` | 120 BPM | 127 BPM |
| --- | --- | ---: | ---: |
| R1, full redraws, passive | `120/`, `127/` | 0.789 | 5.190 |
| H1, display held, passive | `hold/` | 0.217 | 0.291 |
| H1, redraws resume on offer | `mixed/` | 0.793 | 3.847 |
| I1, incremental live OLED, passive | `slice/` | 0.201 | 0.222 |
| I1, live OLED and one exchange | `slice/mixed/` | 1.976 | 0.438 |

Each tempo folder contains `tr.f32` (interleaved 44.1 kHz float32 TR1/TR2 via Quadratt), `edges.csv` (rise and fall samples) and `send.csv` (target, before and after send in ns). Exchange folders also have `events.log`. Separate `level/` recordings checked input levels. See [the analyzer](../tools/trigger-analyze.py) and `build/jitter/slice/reference-check.txt`.

H1 changed display behavior during an exchange. I1 kept the screen live throughout. At 120 BPM the I1 exchange result changes from 1.976 to 0.857 ms when measured against send-call returns. The Mac’s timing matters. One exchange per take leaves sustained traffic and timeouts open.

## Audio alignment

`build/alignment/clicks/` holds the 120 and 127 BPM WAVs. Each has 160 bars with an accented beat 1 and the first click at 1.000 s. For each tempo, `build/alignment/` contains a 70-second `*-take.f32` recording, per-beat `*-take.csv`, summary and `*-verify.txt`. The historical [I1 analysis](bench-log.md#stage-8b--deck-2-audio-alignment) uses 32 complete bars per tempo.

The verified checkpoint 4 Deck Monitor takes are in `build/deck-monitor-audio.94zF7J/`. Each full recording contains 3,087,000 continuous stereo frames at 44.1 kHz. The 120 and 127 BPM takes each paired 128 TR1 and XZ clicks with no missing or extra hits. The fast take recorded 291 TR1 rises at a 240 ms median interval. See [the checkpoint 4 entry](bench-log.md#2026-12-22--deck-monitor-checkpoint-4-installed-and-aligned) for both detector methods and their limits.

The Apollo recorded TR1 and XZ master left together at 44.1 kHz. Negative offsets mean TR1 led the click. Median offsets were **−15.66 ms at 120** and **−13.75 ms at 127**, with 95th percentile deviations from those medians of 0.72 and 6.29 ms. All 256 triggers were early. The report’s delay slider previews a constant offset. A real percussion voice adds attack time. Measure that voice before choosing compensation. The separate packet takes cannot be matched to individual audio clicks.

## Two-way Ethernet

The [Stage 8B tests](stage-8b-bench.md) used a private Ethernet frame format. The original concurrent USB attempt timed out with an OUT bank busy. GAP briefly deferred the next IN read. Its log and `live-frames.bin` show a 60-byte offer, 64-byte request and 65-byte reply. Ethernet capture cannot show the USB zero-length packet directly.

| Directory under `build/stage8b-report/` | Evidence |
| --- | --- |
| `bench.bdvIIPo6/` | First successful diagnostic poll and binary report. |
| `bench.pXlkMuKE/` | Interrupted mixed run. The separate recovery poll returned `NO REPLY`. Exclude from successful timing runs. |
| `bench.QXQlatnA/` | Successful two-bar exchange. Board counters advanced by 8 beats and 2 downbeats. |
| `bench.sPZz0RnR/` | USB removed during reply wait after transmission. Passive mode returned on reconnect. |
| `bench.7giMH8Zh/`, `bench.mOMfnD7u/` | H1 exchange logs at 120 and 127 BPM respectively. |
| `bench.RQEhTVPC/`, `bench.kXfYdS6x/` | I1 exchange logs at 120 and 127 BPM respectively. |

Use `exchange.log` for observed traffic and `frames.bin` for expected bytes. The R1 report describes the original request. The DROP counter covers malformed transfer sizes. Zero drops alone cannot establish that every beat arrived.

## Track keys

The [Stage 7 Mac helper](stage-7-key.md) retrieved **10A / B minor** for deck 2 playing track 147 from deck 1’s USB media. The owner saw the key on Teletype. `build/key/` includes status, preview, relay and replay evidence. `mt-on-again.txt` and `mt-off-fixed.txt` contain identical paused status messages despite the switch change. Keep Master Tempo unknown and the speed-based estimate conditional.

The [review](one-way-review.md) reproduced two stale-key cases. Stage 8A fixed publication after failed USB rearm. A delayed relay message can still restore an unloaded track. Keep that relay out of automatic pitch control.

## Firmware and regressions

| Local evidence | What it establishes |
| --- | --- |
| `build/stage1/` through `build/stage6/`, including dated bench folders | [Pinned build](stage-1-build.md), USB setup, first broadcasts, [beat decoding](stage-5-beats.md) and [selected-deck clock](stage-6-clock.md). Stage 1 is build-only. |
| `build/key/stage7-source/`, `build/key/ttdj-stage7-app.hex` | Preserved Stage 7 source and comparison image. `regression-host.txt` and `review-probe.txt` in `build/key/` document the original suite and faults. |
| `build/stage8a/` | [Offline USB tests and image audit](stage-8a-ethernet.md). Two passive and three TX-active synthetic runs each matched 128 TR1 and 32 TR2 rises at the expected ticks. |
| `build/stage8b*/`, especially `build/stage8b-slice/` | Bench variants, host logs, ELF checks and readbacks. [I1](bench-log.md#stage-8b--i1-installed) used 30,918 application bytes and 10,828 static RAM bytes including alignment. Its readback matched all 516,096 readable bytes. |

The [host suite](../tools/test.sh) includes USB fault injection, synthetic clock and key checks, OLED tests and a [USB register simulation](../tests/usbb-out.c). Those tests use simulated time. Use the Apollo recordings for physical timing. The [stock backup record](bench-log.md#2026-12-17--stage-3-backup-verified-restore-untested) identifies the separate application, scene and calibration backups. Restoration remains untested.
