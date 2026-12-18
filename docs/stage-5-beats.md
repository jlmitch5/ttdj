# Stage 5 · Two bars on the OLED

**[Passed on Teletype](bench-log.md#stage-5-passed-on-teletype).** The owner confirmed player 2, beat 4, 120.00 BPM, eight counted beats, zero drops and no displayed error after the two-bar test.

The Mac simulates player 2 at 120.00 BPM. Teletype listens. All gate and CV outputs retain the Stage 2 zero initialization. There is no player announcement, clock output, key lookup or deck selection in this diagnostic.

## What the test exercises

The [sender](../tools/send.py) constructs eight 96-byte [classic beats](https://djl-analysis.deepsymmetry.org/djl-analysis/beats.html) for UDP 50001. Each payload has the [DJ Link signature](https://github.com/Deep-Symmetry/beat-link/blob/master/src/main/java/org/deepsymmetry/beatlink/Util.java), type `0x28`, a bench name, player 2, nominal beat delays, unity speed and positions 1–4 twice. The first and last sends are scheduled 3.5 seconds apart.

The [host test](../tests/host.c) wraps the sender bytes in Ethernet, IPv4 and UDP headers. It delivers each 138-byte frame through the simulated USB controller in three chunks and checks that the [decoder](../src/frame.c) updates the result only on completion. It also checks bad lengths, fragmentation, mixer ID, invalid tempo, wrong type, truncation and a pitch change. The [Stage 2 framing limits](stage-2-build.md#what-the-oled-means) still apply, including no IP or UDP checksum validation.

## Offline commands

From the repository root, preview and audit the saved build without opening a network socket or writing to Teletype.

```sh
python3 tools/send.py --beats
python3 tools/check-stage2.py build/stage5 --stage 5
(cd build/stage5 && shasum -a 256 -c SHA256SUMS)
(cd build/stage6/stage5-source && shasum -a 256 -c ../../stage5/SOURCE-SHA256SUMS)
```

To reproduce Stage 5, start in the local snapshot `build/stage6/stage5-source/`. The repository root now builds [Stage 6](stage-6-clock.md). Use the [existing VM and pinned clones](stage-2-build.md) and a fresh export. The temporary directory prefix comes from the original Stage 2 helper.

```sh
set -eu
mount=${stage_root:?set stage_root to the shared VM directory}
tree=$(bash tools/prepare.sh "build/upstream/multipass" "$mount")
bash tools/test.sh "$tree"
bash tools/build.sh "$tree"
python3 tools/check-stage2.py "$tree/multipass/monome_euro/teletype" --stage 5 --create
```

Only `ttdj-stage5-app.hex` is an installation candidate. The raw `multipass_tt.hex` includes startup data. The [bench log](bench-log.md#2026-12-17--stage-5-passed-offline) records the candidate hash. A DFU erase also clears settings even though the application HEX contains no settings data. Check the backup and target before an authorized flash.

## Isolated bench check

After installation and readback, use [monome's restart procedure](https://monome.org/docs/modular/update/#teletype). Leave outputs disconnected. Check for `TTDJ 5`, a blinking marker, `-- OK HOST` and `ERR - 0` with an empty port. Stop if the VBUS error returns. Attach the Realtek directly to Teletype and use only the direct Ethernet cable to the Mac dock. Check for `FS OK RX` and record DROP. Keep the DJ network disconnected.

Verify the actual wired interface again. The earlier run used `en7`. Only on the isolated link, substitute the verified interface for `enN` in `python3 tools/send.py --beats --interface enN --send`. Run once. The knob and SEQ apply only to the older short messages.

Watch BEAT cycle 1–4 twice. On a fresh boot, look for this final result alongside `FS OK RX` and `ERR - 0`.

```text
PLAYER 2 BEAT 4
BPM 120.00
BEATS 8
DROP 0
```

The first accepted beat replaces the USB detail and MATCH rows. The last valid beat stays visible after silence or disconnect. BEATS is cumulative since boot across players 1–6, so use the increase for any repeat. Record the observed sequence separately from the final count. The display cannot establish ordering, packet timing accuracy or sync with a live deck.
