# TeletypeDJ offline harness

Follow the [first build instructions](getting-started.md), then open `build/harness/TeletypeDJ.html` in a browser. The generated file contains the simulator, font and recordings. It runs from disk without a server, network connection, VCV Rack or hardware.

## Try it

- Press **Play** at the opening cue. Both XDJ-XZ decks are playing. Click **P1** or **P2**, press a number key or drag the knob vertically. A change of player clears the counts and key. P3–P6 have no recorded beats.
- Choose **4-beat loop** and step through packets 12 and 13. Both report beat 1. The second arrives 3.021 ms later, inside the guard. The gates are still high from packet 12 and the counters stay at 12 and 3.
- In **Pause & resume**, watch the gap after packet 12. The last BPM stays visible while the outputs go quiet.
- **Preview P2 key** injects the separate [Stage 7 fixture](../tests/xz-key.h). It expires after 1.5 seconds of simulated time. The beat recordings carry no key data.

**Step** processes the next packet from either deck. The tall strokes mark beat 1. Seeking or restarting replays from zero with the current knob position, clearing earlier turns and key injections. Each take includes 600 ms at the end for the outputs to settle.

## Front panel

The horizontal faceplate follows the [monome-rack Teletype layout](https://github.com/Dewb/monome-rack/blob/main/src/teletype/TeletypeWidget.cpp). On narrow screens the jacks move above the OLED. The bar below the panel holds player shortcuts, a signal readout and the two I1 trigger counts.

- Hold a numbered input or the black button next to USB with the pointer, Space or Enter. The readout shows press and release. Click **in** to set the simulated CV input from 0 to 4095 ADC counts.
- Click a TR or CV jack to inspect its state. Click again to return to the player readout. TR1 and TR2 show the simulated gate levels even when the lamps linger. I1 leaves TR3, TR4 and all four CV outputs at zero.
- The front button, eight trigger inputs and CV input live in the browser's `panel` object in [harness.js](../tools/harness/harness.js). I1 has no handlers for them. The USB-A socket represents the passive adapter.

## What runs

Like [monome-rack](https://github.com/Dewb/monome-rack#how-does-this-work), the harness compiles firmware C against simulated board I/O. Here the host is a browser running WebAssembly. The [board adapter](../tools/harness/board.c) starts with a simulated configured, passive full-speed adapter. It wraps each original UDP payload in synthetic headers and delivers 64 + 64 + 10 bytes through the receive callback and [ECM poll](../src/ecm.c). The current [decoder and selector](../src/frame.c), [pulse timer](../src/pulse.c), [key conversion](../src/key.c), [I1 display code](../src/diagnostic.c) and pinned libavr32 bitmap font drive the result.

Packet order follows the [saved kernel timestamps](test-data.md#clock-replay). A virtual 1 ms clock ticks before packets at that millisecond. The harness samples the knob and refreshes the OLED every 100 ms, completing queued scanlines immediately. Paused inspection forces a refresh. During playback each lamp stays visible for at least 95 ms on screen. The actual modeled pulse lasts ten ticks. The harness cannot measure USB, interrupt or SPI latency, electrical timing or audio alignment. It does not implement a synth or send frames.

## Edit and rebuild

For a screen experiment, change the labels and layout in `refresh()` in `src/diagnostic.c`. Run the build from the repository root and reload the local page. Changes in `tools/harness/` affect only the simulator. This build produces no flash image.

```sh
python3 -B tools/harness/build.py
```

Rebuilding needs Python 3, clang with a wasm32 target and `wasm-ld` on PATH or in the installed Rust toolchain. The first build caches the required headers, font sources and libavr32 license under `build/harness/inputs/`. To populate or refresh those inputs from another pinned, patched export, pass `--tree PATH_TO_PREPARED_TREE`. The renderer uses Henrik Theiling’s bitmap font adapted by monome in [libavr32](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/font.c).

The generated HTML and cached inputs live under the ignored `build/` directory. Without `tests/fixtures/replay.csv`, the builder includes just the two-bar synthetic P2 pattern.

## Check for regressions

With the build tools, Playwright for Python and Chromium installed, run this from the repository root. It rebuilds the page before opening it in an offline browser.

```sh
python3 -B tests/harness.py
```

The [harness tests](../tests/harness.py) compare gate levels after every simulated millisecond and packet. Each deck gets a run with display updates enabled and another with them disabled. Both must match the same expected transitions derived from the saved arrival times, deck numbers, beat positions and tempos. The two-bar synthetic pattern always runs. The regression suite requires the [six XZ takes](../tests/fixtures/replay.csv) from this checkout.

An edge failure names the take, player, OLED mode and first mismatched change. A rise records `[tick_ms, pin_mask, beat_position, bpm_hundredths]`. Mask 1 means TR1 alone and 3 means TR1 and TR2 together. A fall records `[tick_ms, 0]`. For I1 the high time is ten ticks and the guard is 50 ticks. These expectations describe the arrival-driven clock. A future clock with different timing will need its own expected transitions.

The browser checks the 128 × 64 canvas for nonuniform output and a response to changing inputs with the clock frozen. It reads musical state directly from the simulated board. There is no saved screenshot, text or row layout to update after a redesign. The separate [native diagnostic tests](../tests/display.c) retain their original wording checks for the bench images.
