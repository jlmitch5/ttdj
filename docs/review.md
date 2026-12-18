# Public source review · 2026-12-18

OpenAI Codex performed this review of its own implementation. It covered the I1 receive and transmit paths, clock and metadata rules, offline harness, packaging, bench scripts and upstream dependencies. It included a clean source setup and offline tests. It did not repeat the physical bench trials or audit a new flash image.

## Findings that matter to musicians

| Priority | Finding and consequence | How to use the current build |
| --- | --- | --- |
| High | The [bench state machine](../src/ecm.c) accepts a matching Ethernet offer while passive. The addressing and nonce correlate one exchange. They do not authorize a person or isolate a network. | Keep 8B on a physically isolated bench. Use the default 8A build for receive-only development. The [exchange results](stage-8b-bench.md) establish bounded two-way traffic only. |
| High | The [key relay](../tools/key-bridge.c) and [receiver](../src/frame.c) have no update sequence or media generation. A delayed valid packet can briefly restore an old key after unload or a media change. | Keep key suggestions visual. Require ordering, source identity and load-change tests before using them to change pitch automatically. See the [earlier review](one-way-review.md). |
| High | An intermittent startup VBUS indication and the untested restore path make an installation consequential. A firmware update can erase settings. | Keep the adapter disconnected on a VBUS fault. Review the [device history](bench-log.md) and verify recovery on the intended hardware before any write. |
| Medium | The [clock](../src/pulse.c) follows packet arrival. The sweep contains two gaps and the XZ’s reported 127 BPM intervals vary. A single fixed delay cannot remove that variation. | Test the intended sound module’s attack. Compare a future local clock against the same [captures](test-data.md#clock-replay) and measure it against audio. |
| Medium | The [simulator](../tools/harness/board.c) uses real decoding, pulses and display rendering, but models the main-loop cadence and completes queued scanlines without elapsed time. The button and external inputs have no I1 handlers. | Use replay to check logical behavior. Measure USB scheduling, ISR load, OLED cost and physical output timing on the module. |

## Corrections made for publication

- Removed the original dock and adapter identities from the public tools and notes. The live bench uses an ignored local allowlist, retains the `en7` restriction and checks the active dock before the wrapper proceeds. The helper compares the prepared addresses to local configuration. These checks cannot establish physical isolation.
- Replaced two historical, machine-specific helper binary names with the current [single executable](../tools/bench-exchange.c) that handles all modes. Preview and decode still work offline.
- Made the harness usable from a new checkout. A missing upstream export now gives a setup instruction. Six replay takes are [versioned](../tests/fixtures/replay.csv) and the regression suite requires them. The browser builder accepts only the six named capture types.
- Removed personal directories and device addresses from the public notes. Kept the original trial results and identified artifacts available only on the original machine. The public fixture contains relative arrival times, packet ordering, player, beat position, tempo and 96-byte beat payloads. It excludes network headers, audio and absolute timestamps.
- Kept the upstream trees, generated WebAssembly file, executables, firmware images, raw captures and backups out of the source release. See [license boundaries](../THIRD_PARTY.md#distribution).

## Verification

A clean directory contained the proposed code, the public fixture and fresh Git checkouts at the revisions in [Getting started](getting-started.md). No private recordings or earlier compiled objects were needed. The eight firmware source and header files matched the saved I1 source hashes.

| Check | Result |
| --- | --- |
| `bash tools/test.sh "$tree" --bench-slice` | Passed the passive and I1 host checks, simulated USB transfers and faults, report decoder, timer and OLED cases, and three mocked sender tests. |
| First harness build and `python3 -B tests/harness.py` | Passed in offline Chromium. Both decks in the overlap were tested separately. Each display mode matched all 2,086 expected gate-mask changes plus 16 changes from two synthetic bars. |
| Optional Mac builds | The key probe and bridge compiled against pinned libdjlink. The Core Audio recorder compiled with warnings treated as errors. None of these binaries was run live. |
| Bench setup | An offline preview used synthetic addresses. Mocked checks covered absent, malformed, repeated, zero and multicast addresses, inactive and mismatched interfaces, and an active matching dock. |
| Syntax | Python sources parsed and Bash scripts passed `bash -n`. |

The next independent review should focus on USB ownership during replug, repeated OUT timeouts under sustained RX, and metadata ordering before any automated pitch changes. The historical [Stage 7 review](one-way-review.md) predates the immediate key invalidation fix in [8A](stage-8a-ethernet.md).
