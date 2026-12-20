# From XDJ-XZ beats to a dependable clock

The [live check](../docs/bench-log.md#2026-12-18--xdj-xz-live-deck-check-passed) answers the main protocol question. Keep the passive decoder and the installed Stage 6 image as a baseline. The next question is whether a modular hit lands where you hear the beat. No new flash is needed for the first test.

## 1. Measure what you hear

Use a rekordbox-analyzed 4/4 click track with the transients aligned to its beat grid. Patch TR1 to a short, sharp modular percussion sound. Record the XZ audio and the modular sound through appropriate line-level outputs into separate channels of the **same** recorder, with effects and time stretching in the recorder off. Keep the modular return out of the XZ reference channel.

- Start at 120 BPM. Take 32 complete bars during steady playback. Expect 128 clicks and 128 modular hits. If monitoring TR2 separately, expect 32 downbeats. Repeat at a different tempo such as 127 BPM. At 120, the 500 ms beat period is exactly five nominal screen refresh intervals, which can hide some timing variation.
- Pair each hit with its corresponding click, flagging missing or extra hits before calculating timing. For each pair, compute `1000 × (hit sample − click sample) / sample rate` in milliseconds. Positive means the modular part is late.
- Report the median offset, the 95th percentile of absolute deviations from that median, the worst deviation, and whether the offset changes across the take. Note the deck, tempo, patch, recorder sample rate and any latency compensation.
- A consistent offset may come from the grid, audio paths, envelope or network. This measures the whole musical path. Compare the trigger directly with the deck reference on a scope if you need to isolate the voice. A late hit cannot be moved earlier by adding delay to it. Consider predicting subsequent beats only if the measurements justify it.

## 2. Exercise the failure cases

| Test | What to observe |
| --- | --- |
| Play both decks at distinct tempos with sync off. Switch P1 → P2 → P1. | Only the selected deck drives the pattern. Count any doubled or skipped edges near the switch. Counters reset on player change. |
| Pause, resume, cue, loop, then change tempo. | Pulses end during silence. The next accepted beat drives TR1 and only a reported beat 1 drives TR2. Log unexpected hits in short loops. |
| Disconnect Ethernet mid-track, then reconnect. Separately test USB removal and reattachment. | Both outputs return low. No catch-up burst or stuck gate. Record whether reception resumes by itself and any recovery action. Ethernet loss can leave USB in RX. |
| Run a set-length session and repeat cold starts with outputs clear. | Record stalls, unexpected gaps, errors and startup VBUS indications. If the power fault recurs, check the power path before adding a load. |

The [receiver](../src/ecm.c) counts complete frames and malformed transfer sizes. It cannot infer every lost beat. The [50-tick guard](../src/pulse.c) applies across player changes, so a very fast handoff can suppress the new deck's first beat. The current clock deliberately stops when beats disappear. Keep free-run and manual resync as separate musical choices.

## 3. Give the clock and screen separate jobs

The [main loop](../src/diagnostic.c) redraws eight rows before polling USB again every 100 ms. The pinned [OLED writer](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/screen.c#L119-L168) calls [irqs_pause](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/interrupts.c#L6-L26) during each data transfer, which masks the pulse timer's interrupt level. This is a possible source of delayed starts and pulse-width variation. Compare the same recording with normal and reduced drawing before tuning. Draw only changed rows and service USB between rows if needed.

For the next code change, extract the deck and pulse decisions from USB into a small portable C module. Give it a monotonic time, player selection, decoded beats and USB state. Expose a read-only snapshot with selected player, last BPM, beat position, age of last beat, USB status and pulse counts. Count rejected close repeats separately. Show stale data as stale. Silence alone cannot distinguish pause from lost packets.

Extend the [existing Mac host tests](../tests/host.c) with timed event sequences for both decks, loss, duplicates, tempo changes and reconnects. Require identical trigger events with display updates enabled or disabled in simulation. Use the same C logic and a 128×64 pixel buffer for a desktop preview with a simulated knob and button. Replay the same scenarios without a deck or USB connection. Keep real hardware as the timing reference.

**Ready for UX work** when the timing spread is acceptable in the intended patch, additional or missing triggers are explained, recovery behavior is documented, and replay gives the screen a stable state to render. Defer key lookup, virtual-player participation and automatic master selection until a musical feature needs them.
