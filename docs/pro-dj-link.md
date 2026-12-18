# From a deck to a clock and a key

[TeletypeDJ](../README.md) · [USB hardware](usb-ethernet.md) · [Patch](patch.md)

**The rack can follow one selected deck without announcing itself as a player.** The USB host still polls the adapter to receive data. At the DJ network level a passive listener can stay silent. Once the rack has tempo and phase, it can run locally for as long as the resulting drift sounds acceptable.

## What arrives on the wire

| Wanted in the rack | Source | First implementation |
| --- | --- | --- |
| Beat, effective BPM and beat within bar | [Beat broadcasts](https://djl-analysis.deepsymmetry.org/djl-analysis/beats.html) on UDP 50001, type `0x28` | Select a deck by player number. Ignore mixer beats and other decks. Use beat 1 only when the grid is trustworthy. |
| Automatic choice of tempo master, playback state and loaded track ID | [Detailed player status](https://djl-analysis.deepsymmetry.org/djl-analysis/vcdj.html), typically sent directly on UDP 50002 to a participating device | Defer. A virtual player normally has to keep announcing itself on UDP 50000. The tempo master and the track you want to harmonize with can differ. |
| Analyzed key such as F♯ minor | [Track metadata](https://djl-analysis.deepsymmetry.org/djl-analysis/track_metadata.html) or a [rekordbox export](https://djl-analysis.deepsymmetry.org/rekordbox-export-analysis/exports.html) | Start with manual root and mode. Later, use source player, media slot and track ID to look up a key. Invalidate cached entries when media changes. Verify support on the actual player and media type. |

Deep Symmetry's [packet reference](https://djl-analysis.deepsymmetry.org/djl-analysis/packets.html) documents observed behavior. [Stage 7](stage-7-key.md) verified metadata lookup from a Mac using an XDJ-XZ on firmware 1.26 with a rekordbox USB export.

### Decode a beat

After validating Ethernet, IPv4 and UDP lengths, verify the protocol signature, port **and** message type. Other traffic shares the beat port. For the classic 96-byte beat payload, these offsets are hexadecimal from the start of the UDP payload. Multi-byte fields are big-endian.

| Offset | Value |
| --- | --- |
| `0x0A` | Message type, expect `0x28` |
| `0x21` | Sending device number |
| `0x54–57` | Speed multiplier in fixed point, unity = `0x100000` |
| `0x5A–5B` | Base BPM × 100, reject unknown `0xFFFF` |
| `0x5C` | Beat within the bar, normally 1–4 on a gridded deck |

```text
effective BPM = (base BPM × 100 field / 100) × (speed field / 1048576)
quarter period in ms = 60000 / effective BPM
sixteenth period in ms = quarter period / 4
```

For example, 120 BPM at +5% runs at 126 BPM, about 476.19 ms per quarter. Ignore zero or invalid tempo. Schedule subdivisions from a local timer, retaining fractional time. The packet's future beat delays are reported at nominal speed, so applying those delays uncorrected will drift when pitched.

### Why pitch alone cannot tell us the key

The same +5% can leave harmony unchanged with Master Tempo on, or raise the sound by about 84 cents with normal varispeed. Key Shift can change harmony independently. See [AlphaTheta's playback controls](https://downloads.support.alphatheta.com/manuals/dj-players/CDJ-3000X/html/en/000_CDJ-3000X_IM_01_EN_DRI1956-A_en/Playback/Playback.htm) for one player example.

Use an analyzed key as a suggestion. Keep **root**, **major/minor**, **manual transposition** and **deck selection** independently controllable. Show unknown keys explicitly and wait for confirmation before changing harmony. Apply a confirmed change at the next bar. If a lookup for the previous track finishes late, discard it.

## Which code could run on Teletype?

| Project | Useful part | Fit |
| --- | --- | --- |
| [key2/libdjlink](https://github.com/key2/libdjlink/tree/58e42ea9614d3f7ec5de7352e11d25d795bd2236) | [C11 beat decoder](https://github.com/key2/libdjlink/blob/58e42ea9614d3f7ec5de7352e11d25d795bd2236/src/wire.c#L592-L615) and packet classification | Best first port candidate. Its [socket layer](https://github.com/key2/libdjlink/blob/58e42ea9614d3f7ec5de7352e11d25d795bd2236/src/osal.c) and [threaded context](https://github.com/key2/libdjlink/blob/58e42ea9614d3f7ec5de7352e11d25d795bd2236/src/djl_internal.h) assume host services. Feed the decoder bytes directly. Measure the cost of its floating-point math on AVR32. |
| [teknopaul/libcdj](https://github.com/teknopaul/libcdj/blob/5d385f62c56299baf04c97693d0904eadccefe58/src/c/cdj.c#L276-L300) | Independent C beat parsing and tempo calculation | Useful cross-check. The source also uses socket headers and allocated packet objects. |
| [Deep Symmetry Beat Link](https://deepsymmetry.org/beatlink/apidocs/) | Java library with player tracking and [TrackMetadata.getKey()](https://deepsymmetry.org/beatlink/apidocs/org.deepsymmetry.beatlink/org/deepsymmetry/beatlink/data/TrackMetadata.html) | Good laptop reference for comparing the deck display and key metadata. Keep the JVM off the microcontroller. |

### An offline decoder check

**31 checks passed, 0 failed** on Apple silicon with Apple Clang 21. The following isolates four [upstream tests](https://github.com/key2/libdjlink/blob/58e42ea9614d3f7ec5de7352e11d25d795bd2236/tests/test_wire.c#L347-L380) and links only `src/wire.c` from the library. The synthetic beat represents player 2, beat 2, 128 BPM. The tests also check classification, speed math and rejection of a truncated beat.

Run from a checkout of `key2/libdjlink` at **`58e42ea9614d3f7ec5de7352e11d25d795bd2236`**. The line ranges depend on this revision.

```sh
out=$(mktemp -d)
(
  sed -n '1,126p;225,246p;347,380p' tests/test_wire.c
  cat <<'EOF'
int main(void) {
    test_magic();
    test_classify();
    test_pitch_math();
    test_synthetic_beat();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
EOF
) | cc -std=c11 -Os -Iinclude -Itests src/wire.c -x c - -o "$out/beat-check" &&
  "$out/beat-check"
```

This establishes that the parser can run separately from desktop networking. [Run 48](bench-log.md#stage-4-passed-on-run-48) separately confirmed short UDP broadcasts on Teletype. The [Stage 5 diagnostic](stage-5-beats.md) implements a small fixed-point decoder. It passed the host simulation and [decoded eight synthetic beats on Teletype](bench-log.md#stage-5-passed-on-teletype). [Stage 6 followed both XDJ-XZ decks](bench-log.md#2026-12-18--xdj-xz-live-deck-check-passed). [Stage 7](stage-7-key.md) verified key retrieval on the Mac. Standalone retrieval and audio alignment remain open.
