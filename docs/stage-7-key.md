# Stage 7 · Key display with a Mac helper

**The XDJ-XZ returned B minor for the same deck where the owner saw Bm.** The Mac used software player 3 on a dedicated Ethernet link. Deck 2 reported track 147 on device 1, slot 3 (USB), analyzed type 1. The [probe](../tools/key-probe.c) queried device 1 for that track and received `Bm`. Deck 1 was empty. A deck can load media from another player, so the lookup uses the source device and slot from status.

## Signal path

Stage 6 listens to [beat broadcasts](https://djl-analysis.deepsymmetry.org/djl-analysis/beats.html). Those packets carry speed but no song key or track ID. The [Mac helper](../tools/key-bridge.c) joins as a software player to receive [player status](https://djl-analysis.deepsymmetry.org/djl-analysis/vcdj.html) and requests [track metadata](https://djl-analysis.deepsymmetry.org/djl-analysis/track_metadata.html) over TCP. It does not control playback or mount the DJ media.

The [verified bench setup](bench-log.md#stage-7-live-key-display-passed) uses the XZ as the switch. Connect the Mac dock to LINK (EXTENSION) and the Realtek on Teletype to the spare LINK CH4 port. The Mac and Teletype need to be on the same broadcast network. Keep player numbers 3 and 4 free for this bench test. A direct Mac-to-XZ cable is sufficient for the probe alone.

The helper sends a private 20-byte UDP broadcast on port 49153. Bytes 0–7 are `TTDJKEY1`. Bytes 8–11 are player, original key, Master Tempo and a reserved zero. Bytes 12–15 are the track ID and 16–19 are the Q20 playback speed, both big-endian. Keys 0–11 are minor starting at C, 12–23 major starting at C. Unknown is 255. A changed or empty track clears its previous result. The display expires after about 1.5 seconds without updates and clears when switching players or disconnecting USB. The normal XZ beat broadcasts continue to drive TR1 and TR2 independently.

## Reading the screen

The [key conversion](../src/key.c) accepts Camelot codes and standard names and uses ASCII accidentals on the OLED. `KEY 10A Bm` is the analyzed track key. The [XZ manual, p. 42](https://www.pioneer-dj.de/wp-content/uploads/2024/02/Pioneer-XDJ-XZ-User-Manual.pdf#page=42) describes the effect of Master Tempo. With it on, the fader preserves pitch. With it off, the estimate uses `1200 × log2(speed / 1048576)` cents. The nearest semitone and signed tuning difference are both significant. For Bm at +5.10%, expect `5A Cm -14c`.

The XZ on firmware 1.26 sent 292-byte status packets. The [documented extended fields](https://djl-analysis.deepsymmetry.org/djl-analysis/vcdj.html) for Master Tempo at 0x158 and key at 0x15C lie beyond that length. A question mark means the state is unknown. `IF OFF` is a conditional estimate. The estimate assumes ordinary varispeed and the analyzed key is only as reliable as the track metadata.

The [matched switch test](bench-log.md#master-tempo-comparison) found identical paused status payloads with Master Tempo on and off. This build always reports unknown on the XZ. It shows both alternatives during a fader move, with the original key on the first line and the estimate on the second. It does not detect the illuminated switch or independently measure the music's pitch.

## Reproduce

Build the Mac helper with the pinned [libdjlink revision](https://github.com/key2/libdjlink/tree/58e42ea9614d3f7ec5de7352e11d25d795bd2236). This command builds the helper offline. The historical Stage 7 firmware audit requires private build artifacts.

```sh
bash tools/build-key-probe.sh /path/to/libdjlink
```

For an authorized test with the isolated network connected, substitute the verified wired interface for `enN`. Run one program at a time. `build/key/key-probe --join enN` checks track status and metadata. `build/key/key-bridge --query enN` prints one key packet locally. `build/key/key-bridge --relay enN` runs the proof for approximately one minute. All join the DJ network. Only the last command broadcasts the key. Teletype does not transmit.

The host replay of an actual XZ metadata result and +5.10% speed produced the following two lines. The Mac used `--query` and the firmware's C receiver ran on the host. The subsequent physical test confirmed the original key and the presence of the estimate. The exact cents below are from the host replay.

```text
KEY 10A Bm MT?
IF OFF 5A Cm -14c
```

To rebuild the board image use the [Stage 6 build recipe](stage-6-clock.md#reproduce-offline) with the current sources and `--stage 7` instead of `--stage 6`. The Stage 6 source snapshot is preserved locally under `build/key/stage6-source/`.

## Remaining standalone work

Direct key retrieval still requires two-way communication on Teletype. The Realtek driver allocates the OUT endpoint but only queues IN transfers. The missing pieces are directed reception, address handling, software-player presence, status reception and a bounded metadata client. A standalone implementation should identify the media source, clear old metadata on track changes, and continue processing beats while waiting for the database. Keep the verified Mac response as the comparison point.
