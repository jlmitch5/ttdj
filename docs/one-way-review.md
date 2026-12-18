# Stage 7 receive path review

Historical findings for Stage 7. The [current review](review.md) covers I1. Stage 8A addressed the failed-rearm case below.

**2026-12-18 · Keep Stage 7 as the comparison build.** The offline suite passed with the original firmware sources. Two key freshness failures reproduced under fault injection. Neither case generated a trigger. Resolve the USB case before adding asynchronous replies and protect every standalone lookup against stale results.

## Findings in priority order

### 1. A delayed relay packet can restore an unloaded track

[receive_key](../src/frame.c#L53-L65) checks that a track ID is nonzero but has no way to determine which update is newest. In a host simulation, a P2 unload cleared the key, then a copy of the previous P2 update 10 ticks later restored Bm. It received a new expiry time. A listener could see the wrong key for about 1.5 seconds after the last stale packet. This has not been reported on the physical deck.

For standalone lookup, associate every request with the USB session, the selected deck, a load generation and the source device, slot, type and track ID. Discard late results even after A → B → A. An ID alone cannot distinguish a media swap or reload. Keep the original relay as a separate mode. Fixing reordering in the relay itself would require ordering information from the sender, such as a new version with a session and sequence number. Do not use the current relay to retune pitch CV automatically.

### 2. A failed receive submission can publish a key for one iteration

In [ecm_poll](../src/ecm.c#L224-L265), failure to queue the next read sets `ready` false but parsing of the completed frame continues. The beat path checks both readiness and USB generation immediately before firing. The key path mutates live state without that check. Forcing the read submission to fail on a valid key produced `QUEUE 3` with `key_valid=1`. It was zero on the next poll. A redraw between those polls could briefly show stale information.

The regression test verifies suppression of the beat and cleanup by the next poll. When changing this code, parse into a temporary value and publish only while the same session is ready. Keep the expensive calculation outside the interrupt lock. Strengthen the test to require invalidation **before the failing poll returns** and simulate disconnect during processing. Do not generalize the current [fatal receive error handler](../src/ecm.c#L14-L19) to optional transmit errors.

### 3. Blocking lookup would interrupt the clock

The [Mac helper](../tools/key-bridge.c#L103-L130) calls [lookup](../tools/key-bridge.c#L47-L58) synchronously inside the status loop. That is tolerable for this proof because Teletype gets beats independently. On the board, the [foreground loop](../src/diagnostic.c#L128-L141) services one USB chunk per poll and starts triggers there. A blocking lookup would delay new pulses. The timer only ends a pulse already in progress. Keep the helper as a reference and schedule bounded metadata work between receive polls.

The existing OLED redraw can also delay servicing. The [timing notes](clock-reliability.md#3-give-the-clock-and-screen-separate-jobs) describe the interrupt masking. No physical lag or jitter value can be inferred from a clean replay or `DROP 0`. DROP counts malformed transfer sizes, so it cannot tell us about packets that never reached the adapter.

### 4. A stale export could give a false pass · addressed in the test tools

Previously the runner compiled the last exported sources, even when the working copy had changed. [prepare.sh](../tools/prepare.sh) now retains the patch used for that export. [test.sh](../tools/test.sh) checks both the source tree and patch against the workspace before compiling the current C files with the exported USB host controller. Separate test exports with one changed source file and one changed patch were both rejected. Use a fresh export, including after upgrading from the earlier runner.

## Reproduce offline

From the repository root, use a local [Multipass clone with the pinned libavr32 submodule](stage-1-build.md), a C99 compiler, Python 3, Git, Bash, tar and patch. The example uses the [public setup](getting-started.md). No VM, DJ gear, Ethernet connection or firmware upload is involved.

```sh
set -eu
repo=build/upstream/multipass
tree=$(bash tools/prepare.sh "$repo" "${TMPDIR:-/tmp}")
bash tools/test.sh "$tree"
```

| Check | What passed |
| --- | --- |
| [USB and clock](../tests/host.c) | The patched ASF host controller runs with a simulated USB driver. The mock requires broadcast filtering and rejects any bulk OUT. Existing configuration, transfer errors, framing, synthetic two-bar and duplicate tests pass. |
| Clock under traffic | Two 32-bar P2 runs with a pause and 120 → 127 BPM. Both gave 128 TR1 and 32 TR2 rises at the expected ticks, all ten ticks high. The second interleaved key updates during pulses, P1 beats and directed P2 lookalikes. Zero malformed frames in either run. |
| Switches and loss | A P2 → P1 switch clears selection state. The shared guard suppresses tick 49 and accepts tick 50. USB reconnect discards an unfinished frame and clears the key. A failed receive submission cannot fire the completed beat. |
| [Display](../tests/display.c) | Real foreground loop with simulated peripherals. The [captured helper payload](../tests/xz-key.h) produces `KEY 10A Bm MT?` and `IF OFF 5A Cm -14c`. The key is present at age 1,499 ms and cleared at a refresh at 1,500 ms across the 31-bit timer wrap. P1 cannot extend P2 freshness. Switching clears both lines. |
| [Key math](../tests/key.c) and [sender](../tests/test_sender.py) | All 24 names and codes, speed conversion and three offline sender tests passed. Sender sockets are mocked. |

The simulated time advances only when the test advances it. The display test captures text before rasterization. These checks cannot establish USB DMA behavior, CPU cost, electrical pulse width, audible alignment or full-duplex reliability. See the [bench procedure](clock-reliability.md) and [two-way plan](bidirectional-ethernet.md).

## Local evidence

The original source files, patch, tools and tests were still untracked in Git at review time. Before editing, all 22 entries in `build/key/SOURCE-SHA256SUMS` and four build artifacts matched. A verified copy lives in `build/key/stage7-source/`. It preserves the pre-review runner. The whole build directory is ignored by Git, so it will not travel with a clone. The new tests and project sources also need to be included in any future Git checkpoint. Keep generated images and device backups separate.

The test transcript is `build/key/regression-host.txt`. A separate diagnostic harness in `build/key/review-probe.c` recorded both failures in `build/key/review-probe.txt`. These observations are not desired behavior to assert permanently. To check the original comparison files locally, run the following from the repository root.

```sh
(cd build/key/stage7-source && shasum -a 256 -c ../SOURCE-SHA256SUMS)
(cd build/key && shasum -a 256 -c SHA256SUMS)
```
