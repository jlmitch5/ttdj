# Offline Deck Monitor and I1 harness

Build [TeletypeDJ.html](../build/harness/TeletypeDJ.html) and open it directly in a browser. The page embeds the import-free WebAssembly modules, the pinned Teletype OLED font, the six published XDJ-XZ takes and the synthetic scenario library. It requires no server, network requests or USB. See [Getting started](getting-started.md) for the pinned inputs and toolchain.

```sh
python3 -B tools/harness/build.py --tree "$tree"
python3 -B tests/harness.py
```

The builder caches the small set of pinned libavr32 inputs in `build/harness/inputs/`. After that, omit `--tree` to use the cached inputs. The browser test rebuilds the HTML and requires Playwright for Python with Chromium installed.

## First run

The page opens paused in **Both decks playing**. P1 is master at 120 BPM in Am and P2 drives the rack clock at 126.12 BPM in Bm. Tap **MT** beside the USB port. At +5.10%, P2 switches from Bm to Cm −14c. Press Play to watch the pitch reference glide. Tap MT again to return to Bm.

Each deck starts with a local Master Tempo setting of **ON**. A star on the OLED marks a local value. Match it to that deck’s XZ light. A press toggles the knob-selected deck in P1 or P2 mode. In Auto, a press targets the single freshly reported master, even while the rack waits for its beats. An incomplete, conflicting or expired master report leaves both settings unchanged. The button sends no commands to the XZ.

- **Play / Pause** or Space advances or freezes virtual time. Browser Pause sends no deck transport event. **Step** or → reaches the next beat, gate transition or scenario marker in Deck Monitor. I1 steps through its arrival stream.
- The knob and the **P1 / Auto Master / P2** shortcuts select the clock source. The center third follows the reported tempo master, and the outer thirds select a deck manually. I1 keeps shortcuts 1–6.
- **Firmware** switches at the same replay time. Deck Monitor maintains an oscillator and keeps both deck histories. I1 produces gates from accepted arrivals from its selected player, with a 50-tick guard. **Preview P2 key** reproduces I1’s separate Bm example and 1.5-second expiry.
- The two upper timeline lanes show the scheduled deck inputs. Short gray marks show processed beats suppressed by a dropped signal, disconnected USB or a stalled receiver. The two lower lanes plot actual TR1/TR2 pin transitions. Tall input marks indicate beat one. Vertical marks and the buttons below the lanes explain scripted transitions.
- Drag the playhead or focus it and use arrows in 100 ms increments. Seeking rebuilds from the start. Deck Monitor replays scripted presses and resets live MT presses, knob turns, manual mute, P2 signal loss and stop overrides. I1 keeps the current knob and resets earlier key previews and live signal loss.
- Replay speed changes how fast the browser advances virtual time. P2 pitch replaces the scripted P2 fader in a synthetic take, from −6.00% to +6.00% in 0.05% increments. The new grid is replayed to the same time. Original recordings stay fixed.
- **Drop P2 beats** and **Restore P2 beats** affect future arrivals. **Confirmed stop** chooses between muting new gates while keeping phase and continuing gates. **Mute gates** works independently. **Clear stop latch** overrides a latched stop locally. A subsequent explicit stop can reapply it.
- **Theme** follows the browser color scheme by default. Light and Dark are explicit choices saved in the browser; System returns control to the browser.

## OLED and inspection

The top inverse row shows the clock source, acquisition/LOCK/HOLD/SLEW/MUTE state, local oscillator BPM and selected deck key. A1 and A2 mean Auto Master is following P1 or P2. A? means Auto is waiting for its first source. After a handoff, SLEW can continue at the target BPM while the clock corrects the beat offset. During acquisition or SLEW, the clock corrects one quarter of the phase error each beat. In LOCK it corrects one eighth. Both limit fine period and phase adjustments to 2% of the local period per beat. LOCK requires three consistent beats within 10 ms and 0.25% of the target period. Three consecutive phase or cadence disagreements, a position jump, or a source change can end LOCK.

A target period at least 12.5% away from the local period takes the WIDE path. Two fresh selected-deck beats must agree within 1% on the period and advance one beat position at the new cadence. The old oscillator runs during confirmation and can enter HOLD. Once confirmed, the clock schedules the next future beat on the new grid and aligns TR2 to the confirmed positions. The existing 10 ms pulse and 50 ms guard still apply. Small corrections use the fine path.

The selected key shows the analyzed key with Master Tempo on, or the speed-adjusted nearest key and residual cents with it off. An unknown key or unusable varispeed reading clears that field. The inspector shows the internal pitch reference gliding toward the selected key at 100 cents per second along the shorter pitch-class interval. CV1 is a separate target-key DAC output: it uses the same selected key and residual cents, not the diagnostic glide position. The proposed reference is 0 V at C1, giving 3.000 V at C4 and 3.750 V at A4. Missing, stale or invalid data drives CV1 to 0 V; CV2–CV4 stay at zero. Native and browser checks cover the DAC update, physical refresh and quantization. A fixed 5 V test drove an oscillator on hardware; absolute voltage, tracking and settling remain open.

Rows 1–6 show the two players with a divider. The arrow shows the rack source and M shows the reported tempo master. Each deck shows transport, reported position and effective BPM, source key and Camelot code, Master Tempo, the estimated nearest key and residual cents. **HELD** means pitch lock is on and **EST** indicates a speed-based estimate. A transient REV?, JMP?, JOG? or LOOP? is a motion candidate. The inverse health row shows **MASTER WAIT** while Auto waits for a usable reference. The inspector shows overlapping conditions, source ages and rejected observations.

Hover over any field, including empty cells or either inverse row. Click or tap to pin and Escape to dismiss. On a keyboard, focus the OLED and use arrows to browse fields. Enter or Space pins the current field there. The **OLED field** list offers the same explanations for touch or keyboard use. Values update during replay without a live announcement on every tick. Hover or focus the jacks, knob, counter, timeline and controls for contextual help. Lamps linger for visibility. The timeline and tests use actual pin levels.

## Scenarios and provenance

| Take | What to inspect |
| --- | --- |
| Both decks playing | P1 master, P2 selected, independent bar positions and keys |
| Selected-deck baseline | P2 owns beat 1 while P1 stays offset on beat 3; compares an independent beat timeline, wire relay transport, a pause, source switches, HOLD, OLED fields and every TR1/TR2 edge |
| Slow playback lower bound | 10 BPM beats are six seconds apart; verifies acquisition, timer wrap, exact TR1 spacing and TR2 alignment while rejecting 9.99 BPM |
| Equal tempo, different bar phases | Knob switches around beat one, steady TR1, correct TR2 after lock, wire transport and local MT |
| 120 and 127 BPM handoffs | Offset bar grids, knob and Auto switches, overlapping master reports and a paused master |
| WIDE 30 to 250 BPM, WIDE 250 to 30 BPM | A 125 BPM grid at 0.24× and 2×, confirmation latency and the first scheduled beat and downbeat on the new grid |
| WIDE ramps and reversals | Ascending and descending rates, a brief reversal, missing beats and return to LOCK |
| Front button and Master Tempo | P2 and P1 toggles, Auto handoff, an ignored tap during conflicting reports and return to Bm |
| Auto Master handoff | P1 → P2 → P1, overlapping claims, stale relay data, a missing beat grid and manual override |
| Beat broadcasts only | Clock lock with unknown transport, master and key, plus local MT settings |
| P2 paused and resumed | Both stop policies, preserved local phase and P1 activity |
| P2 key timeout | A key request expires while beats and fresh status continue |
| Status lost, beats present | Dependent fields expire at 750 ms and clock lock persists |
| P2 beats lost, status fresh | Eight local beats during a four-second loss |
| One missing beat and one bar | HOLD through shorter gaps at the same period |
| USB disconnected and restored | Invalidation, rearm and rejection of an obsolete reply |
| P2 returns 60 ms late | Gradual signed phase correction without a double hit |
| One late beat and a lasting phase shift | A single late beat retains LOCK. Sustained offset triggers SLEW and relock |
| Tempo, master and source changes | A 120–127–120 ramp, source switches, close and malformed arrivals |
| Selected key and pitch glide | Am with MT on, Cm −14c with MT off, an independent rack pitch glide and return to tempo lock |
| Track identity and key replies | A → B → A on P1 media, stale replies, pitch lock and missing keys |
| Loops, reverse, jog and cue candidates | Natural cue crossing and transient motion evidence |
| Foreground pressure and timer wrap | Startup silence, redraw pressure, stalled foreground and continued timer edges |
| Steady 120 BPM reference | A fault-free timing control |
| Five-minute synthetic 127 BPM grid | An exact fractional phase reference |

The six original recordings stay in [replay.csv](../tests/fixtures/replay.csv). They are **Two decks**, **4-beat loop**, **8-beat loop**, **Pause & resume**, **Tempo sweep** and **5 min at 127 BPM**. They preserve the original payloads and capture ordering. The separate **Two bars at 120 BPM** pattern is synthetic beat input only. Capture silence has no confirmed transport meaning.

To add a synthetic case, extend [monitor.json](../tests/fixtures/monitor.json) and supply a name, watch cue, observation horizon and scripted inputs. [The Python expander](../tools/harness/scenarios.py) generates integer-microsecond beat arrivals, a nominal 200 ms status cadence, bounded service opportunities and markers. At a shared timestamp, the board timer runs before scripted controls and link changes, then status, replies and beats. Outages are half-open. The output clock and all acceptance decisions run inside C. [Browser assertions](../tests/monitor_browser.py) consume the stream embedded by that same expander. Expected results live in the tests.

## What the checks establish

The native and WASM paths exercise the same C decoder, state, clock and renderer. The adapter presents each 138-byte beat frame in 64 + 64 + 10 USB chunks. Tests read actual pin transitions, including falls within long packet gaps. The legacy regression also checks every I1 pin change against an independent recording oracle, with OLED drawing on and off.

The browser test writes `build/deck-monitor/timing.json`. The transition traces include sampled source and candidate, observed period, local period, deck observation counters, OLED fields, state changes and every pin transition. Motion candidates and fader markers are scripted observations. Confirming physical jog, loop or cue presses requires bench timestamps. The board samples controls and redraws about every 100 ms. Scripted harness controls can request an immediate sample.

The native and browser VBUS checks drive the ECM callback and simulate the live ID and VBUS inputs. They cover empty startup, recovery at 200 ms, persistent low sense, repeated and late faults, device mode, runtime loss and normal re-enumeration. The board shim keeps separate DAC target and physically transmitted arrays. `monitor_cv1_update()` is the required production path: it sets the CV1 target and calls `dac_update_now()` to transmit all four DAC channels. Tests compare the physical output with an independent voltage calculation, keep CV2–CV4 at zero, and fail if the physical refresh is omitted. A target DAC value alone is not evidence of voltage. A fixed 5 V image confirmed the physical output path on hardware before the production CV1 image was restored; key-dependent voltage and oscillator tracking remain separate measurements. Electrical USB behavior still requires an empty-port cold-start check.

The Auto Master take sends the same private master status broadcasts accepted by the AVR32 image through the ECM receive simulation. The monitor relay regression also feeds display reports through the simulated ECM endpoint and compares the resulting gate trace with beats alone. Hardware Auto Master and the display reports use the [Mac status relay](pro-dj-link.md#auto-master) alongside classic beats. The stock XZ relay supplies transport and analyzed key. A synthetic MT observation can supply the initial state. Once pressed, the local setting takes priority for that deck. The simulator operates at millisecond resolution. The relay regression compares software pin transitions.

## GitHub Pages

[Open the live harness](https://jlmitch5.github.io/ttdj/). The footer offers an offline HTML download and a ZIP of the sources and licenses. Extract the ZIP and run `python3 -B tools/harness/build.py` with clang and wasm-ld installed to rebuild without a board checkout.

The [Pages workflow](../.github/workflows/pages.yml) runs on pushes to main or manual dispatch. It fetches the pinned libavr32 font files, builds both browser modules and runs the offline Chromium tests. It publishes the tested HTML as `index.html` and selected guides under `docs/`. The WebAssembly build uses a simulated USB interface. Native and AVR32 builds retain the board SDK.

To build and serve the Pages-shaped local site, run `make docs-preview` from the repository root. It uses the built harness at `build/harness/TeletypeDJ.html`, renders the selected docs pages, checks their generated links, and serves the site at `http://127.0.0.1:8000/`. Open `/docs/` for the documentation index. If the harness file is missing, follow [Getting started](getting-started.md#2-build-the-browser-harness) first. Stop the server with Ctrl-C. Run `make docs` to build and check without serving. See the [Makefile](../Makefile) for the targets.
