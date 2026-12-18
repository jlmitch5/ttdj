# Stage 6 · Clock one deck

**[Two-bar bench test passed](bench-log.md#stage-6-passed-with-synthetic-beats).** The OLED and both trigger lights followed the expected pattern with the Mac sending synthetic beats. Electrical measurements are still open.

Turn the knob until the top line shows the desired player, P1–P6. For the Mac test, choose **P2** (ID 17–33). Changing players clears the displayed tempo and trigger counts. Adjusting the ID within the same player preserves them. The ID and SEQ still serve the earlier short-message test.

| Jack | Action |
| --- | --- |
| TR1 | Pulse on each accepted beat from the selected player |
| TR2 | Pulse alongside TR1 when the player reports beat 1 |
| TR3, TR4, CV1–4 | Remain at their zero initialization |

The [board mapping](https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/monome_euro/teletype/module.h) uses B08 and B09 in normal, unflipped orientation. The [receiver](../src/ecm.c) checks player and USB session after validating a complete beat. A [pulse](../src/pulse.c) rises immediately in the foreground. The [board timer](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/init_teletype.c#L58-L72) calls the pulse callback every nominal millisecond. It clears both jacks on the tenth tick, even if the next beat never arrives. Expect about 9–10 ms high depending on tick phase, plus any interrupt delay. The first 50 ticks after each rise suppress close repeats.

This clock follows packet arrival. Missing beats leave gaps. Late packets, OLED drawing and USB servicing can shift edges. The last tempo stays visible during silence. There is no free-running clock, master election, or inferred bar position.

## Bench reading

Start with outputs clear. Check `TTDJ 6 P2`, `-- OK HOST` and `ERR - 0` after a normal boot with the USB port empty. Stop on a VBUS fault. Attach the Realtek directly to the isolated Mac dock link and check `FS OK RX`. Use the [same two-bar sender](stage-5-beats.md#isolated-bench-check) after verifying the dedicated wired interface.

On a fresh P2 selection, expect `PLAYER 2 BEAT 4`, `BPM 120.00`, `TR1 8 TR2 2` and `DROP 0`. The counters track software commands. Watch the two trigger LEDs separately. With a two-channel scope, check for eight TR1 rises about 500 ms apart, TR2 rises on the first and fifth, and both channels low after the final pulse. Record physical measurements separately from the OLED. For the first live-deck check, disconnect the synthetic sender and match P1–P6 to the playing deck.

## XDJ-XZ standalone check

The [XDJ-XZ manual, p. 24](https://www.pioneer-dj.de/wp-content/uploads/2024/02/Pioneer-XDJ-XZ-User-Manual.pdf#page=24) identifies the rear **LINK (EXTENSION)** jack for PRO DJ LINK expansion. The owner [confirmed Stage 6 reception from both decks](bench-log.md#2026-12-18--xdj-xz-live-deck-check-passed). The procedure below describes a repeatable check. A later [I1 test measured TR1 against deck 2 audio](bench-log.md#stage-8b--deck-2-audio-alignment).

1. Leave the Realtek on Teletype and move the Ethernet cable's dock end to LINK (EXTENSION). Keep trigger outputs unpatched. No Mac sender is needed.
2. Keep P2 selected. Note the TR counts before playback because the previous synthetic run may still be displayed. To reset them, select P1 until it appears, then return to P2.
3. In standalone mode, play a rekordbox-analyzed USB track on the right deck (DECK 2) alone. Compare the displayed BPMs and watch for rising TR1 and TR2 counts. Pause and check that the lights stop. The last BPM stays visible.
4. If no new pulses appear, record whether FRAMES rises, plus the USB status, ERR and DROP. Rising FRAMES alone may reflect other broadcasts. Try P1 with only the left deck playing as a separate check.

## Reproduce offline

Use the [pinned build environment](stage-2-build.md) from the repository root. Only the application HEX is an installation candidate. The raw HEX includes startup data.

```sh
set -eu
mount=${stage_root:?set stage_root to the shared VM directory}
tree=$(bash tools/prepare.sh "build/upstream/multipass" "$mount")
bash tools/test.sh "$tree"
bash tools/build.sh "$tree"
python3 tools/check-stage2.py "$tree/multipass/monome_euro/teletype" --stage 6 --create
```

The [bench log](bench-log.md#2026-12-17--stage-6-installed-and-verified) records the image hash and verification results.
