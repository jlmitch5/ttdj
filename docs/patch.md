# Two playable parts

[TeletypeDJ](../README.md) · [USB hardware](usb-ethernet.md) · [Protocol notes](pro-dj-link.md)

The test for this patch is musical. Bring percussion up on channel 3, cue the melody on channel 4, change the selected deck, then bring the melody in on a downbeat without moving the percussion.

## Try it before building firmware

Start in a spare scene on **stock Teletype**. This is a source-checked sketch, untested on hardware. It simulates a steady 120 BPM track in A natural minor. Enter each block into the named script. Run initialization once the patch is ready.

**Init** sets root note `A` to 45, scale `B` to 1, and the metronome interval to 500 ms.

```text
A 45
B 1
TR.TIME 1 10
TR.TIME 2 10
M 500
M.ACT 1
```

**Metro** plays percussion every quarter and calls script 2 every other quarter.

```text
TR.P 1
EVERY 2: SCRIPT 2
```

**Script 2** chooses a scale degree, sets pitch and pulses the melodic envelope.

```text
CV.SET 1 N.S A B RRAND 1 7
TR.P 2
```

Try `B 0` for A major, or `A 48` with `B 0` for C major. Tune the oscillator against the deck first. For a deterministic check, replace `RRAND 1 7` with `1` and listen to the root. Use `M.ACT 0` to stop. A dedicated build would implement the same behavior directly.

See the upstream [metronome](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/metronome.toml), [control flow](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/controlflow.toml), [pitch](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/pitch.toml) and [output](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/hardware.toml) operators.

## Patch the rack

| Signal | Destination | Performance control |
| --- | --- | --- |
| TR 1 | Drum trigger or envelope → percussion VCA → line output → mixer **CH 3** | Keep a steady anchor. Add syncopation on TXo. |
| CV 1 and TR 2 | Oscillator 1 V/oct and envelope → melodic VCA → separate line output → mixer **CH 4** | Adjust root, scale, register and note density. |
| TR 3 | [White Whale](https://monome.org/docs/whitewhale/) clock input | Add clock pulses in the expanded patch. Use [ii commands](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/whitewhale.toml) for preset or position. `WW.SYNC` hard-syncs its internal clock only. |
| TR 4 | [Marbles](https://pichenettes.github.io/mutable-instruments-documentation/modules/marbles/manual/) external clock | Adjust jitter and repetition while retaining the same underlying pulse. |

For mono, route each voice through a suitable line-level output into its own mixer line channel. For stereo, keep both L/R pairs separate all the way to the mixer. Confirm the mixer's mono routing and available inputs. CV and triggers stay in the rack.

**Let Marbles choose the notes and Teletype choose the scale.** Try a 0–2 V X output into Teletype IN with Marbles' STEPS near noon. Replace script 2's first line with `CV.SET 1 QT.S IN N A B`. This samples Marbles when the note fires and quantizes it to the current root and scale. `QT.S` takes the root as a voltage, hence `N A`. This avoids reprogramming a Marbles scale mid-set.

### Controls over ii (I²C)

Use Teletype as the bus leader for this version. These are proposed assignments. A dedicated firmware would have to retain or reimplement the corresponding ii messages.

- [TXi](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/telex_i.md) gives four knobs for drum density, melodic density, root and scale. Use a trigger input to arm resync.
- [TXo](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/telex_o.md) adds hat and fill triggers, accent CV and a second pitch line.
- [crow](https://monome.org/docs/crow/reference/) can run a local Lua script with ASL envelopes or sequences. Pass it occasional changes over ii and let it generate the shapes locally.
- [Just Friends](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/justfriends.toml) can play the pitched voice using `JF.NOTE` in the appropriate mode, or supply triggered modulation.

## Playing through a disconnect

| Proposed control | Behavior |
| --- | --- |
| **Follow** | Track one deck. Use local scheduling for ticks between beats. Correct small timing errors gradually. |
| **Hold** | Grab tempo, phase and key once. Keep playing locally and ignore later changes. At 128 BPM, rounding every quarter to 469 ms would add 32 ms over 32 bars. Keep fractional time. |
| **Resync** | Arm a return on the next trusted beat 1. Replace the corresponding local pulse so it fires only once. With a bad beat grid, allow a manual downbeat. |
| **Lost signal** | After two missed beats, show HOLD and keep the last tempo. Require deliberate resync on return. A passive listener may also see silence when playback stops, so provide a local stop that clears gates. |

Let the clock follow deck 1 while previewing the key from deck 2. Latch the new key on a bar boundary when the DJ confirms the transition. This keeps a cued track from unexpectedly retuning the live melody.

## Alternatives for comparison

**No laptop, stock Teletype.** A small Ethernet bridge could send clock and key over USB MIDI. The bridge must act as a USB **device** because Teletype is the host. [Teletype's MIDI ops](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/docs/ops/midi_in.toml) support clock, start, stop and CCs. Use clock for timing and separate CCs for root and mode. Test the exact USB device. Clock alone carries no key.

**Laptop and crow.** [Beat Link Trigger with Carabiner](https://blt-guide.deepsymmetry.org/beat-link-trigger/8.0.0/Link.html) can synchronize Ableton Link to a deck. [monome's Max for Live devices](https://monome.org/docs/crow/) can route clock, MIDI and CV through crow. Carry key separately via manual controls or a metadata mapping. This gives recallable sets and a soft-synth option. Given the reported crow lockups, test sustained playback and USB reconnects before relying on it live.
