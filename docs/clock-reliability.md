# From XDJ-XZ beats to a dependable clock

The [live check](bench-log.md#2026-12-18--xdj-xz-live-deck-check-passed) answers the main protocol question. The [R1 physical trigger test](bench-log.md#stage-8b--physical-trigger-jitter-at-120-and-127-bpm) recorded every expected pulse at both tempos. The 95th percentile of absolute beat interval error rose from 0.79 ms at 120 BPM to 5.19 ms at 127 BPM. The sender contributed to the largest excursion. The next musical question is whether a modular hit lands where you hear the beat.

In the [H1 comparison](bench-log.md#stage-8b--oled-hold-comparison), holding the display steady during passive reception reduced the 127 BPM error against Mac send spacing from 5.19 to 0.29 ms at the 95th percentile. [I1](bench-log.md#stage-8b--i1-trigger-timing) kept the display live and measured 0.22 ms on the same passive test. During one exchange per take, the 127 BPM error fell from 3.85 to 0.44 ms, while the 120 BPM error rose from 0.79 to 1.98 ms. Sender variation complicates the 120 BPM comparison. Collect an independent reference for packet timing and include the first interval in future takes.

## 1. Measure what you hear

The [deck 2 test](bench-log.md#stage-8b--deck-2-audio-alignment) measured the electrical trigger against the XZ master output. TR1 preceded every measured click. At 127 BPM the 95th percentile deviation from the median offset was 6.29 ms. A single delay shifts the median but leaves that variation intact. Measure the intended percussion voice before choosing an audible alignment adjustment.

The [direct XZ packet test](bench-log.md#stage-8b--deck-2-beat-packets-timed-directly) found the same 470/480 ms pattern with Teletype disconnected. At 127 BPM, the XZ itself reported those delays in advance. The next clock experiment can replay the saved timestamps offline to compare the current arrival-driven trigger with a locally timed beat that corrects its phase gradually. Evaluate pause, loss and tempo changes before considering a firmware change.

Use a rekordbox-analyzed 4/4 click track with the transients aligned to its beat grid. Patch TR1 to a short, sharp modular percussion sound. Record the XZ audio and the modular sound through appropriate line-level outputs into separate channels of the **same** recorder, with effects and time stretching in the recorder off. Keep the modular return out of the XZ reference channel.

- Start at 120 BPM. Take 32 complete bars during steady playback. Expect 128 clicks and 128 modular hits. If monitoring TR2 separately, expect 32 downbeats. Repeat at a different tempo such as 127 BPM. At 120, the 500 ms beat period is exactly five nominal screen refresh intervals, which can hide some timing variation.
- Pair each hit with its corresponding click, flagging missing or extra hits before calculating timing. For each pair, compute `1000 × (hit sample − click sample) / sample rate` in milliseconds. Positive means the modular part is late.
- Report the median offset, the 95th percentile of absolute deviations from that median, the worst deviation, and whether the offset changes across the take. Note the deck, tempo, patch, recorder sample rate and any latency compensation.
- A consistent offset may come from the grid, audio paths, envelope or network. This measures the whole musical path. Compare the trigger directly with the deck reference on a scope if you need to isolate the voice. A late hit cannot be moved earlier by adding delay to it. Consider predicting subsequent beats only if the measurements justify it.

## 2. Exercise the failure cases

The [clock replay captures](bench-log.md#stage-8b--clock-replay-captures) cover a tempo sweep, transport changes, two loop lengths, overlapping decks and five minutes at 127 BPM. Use the original close pairs and gaps to test the clock offline. Actual TR outputs during these actions still require separate hardware observation.

| Test | What to observe |
| --- | --- |
| Play both decks at distinct tempos with sync off. Switch P1 → P2 → P1. | Only the selected deck drives the pattern. Count any doubled or skipped edges near the switch. Counters reset on player change. |
| Pause, resume, cue, loop, then change tempo. | Pulses end during silence. The next accepted beat drives TR1 and only a reported beat 1 drives TR2. Log unexpected hits in short loops. |
| Disconnect Ethernet mid-track, then reconnect. Separately test USB removal and reattachment. | Both outputs return low. No catch-up burst or stuck gate. Record whether reception resumes by itself and any recovery action. Ethernet loss can leave USB in RX. |
| Run a set-length session and repeat cold starts with outputs clear. | Record stalls, unexpected gaps, errors and startup VBUS indications. If the power fault recurs, check the power path before adding a load. |

The [receiver](../src/ecm.c) counts complete frames and malformed transfer sizes. It cannot infer every lost beat. The [50-tick guard](../src/pulse.c) applies across player changes, so a very fast handoff can suppress the new deck's first beat. The current clock deliberately stops when beats disappear. Keep free-run and manual resync as separate musical choices.

## 3. Give the clock and screen separate jobs

R1's [main loop](../src/diagnostic.c) redraws eight rows before polling USB again every 100 ms. The pinned [OLED writer](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/screen.c#L119-L168) calls [irqs_pause](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/interrupts.c#L6-L26) during each data transfer, which masks the pulse timer's interrupt level. I1 limits the pixel data in each such transfer to a single 128-pixel scanline and only schedules work for changed text.

For a future screen emulator, extract the deck and pulse decisions from USB into a small portable C module. Give it a monotonic time, player selection, decoded beats and USB state. Expose a read-only snapshot with selected player, last BPM, beat position, age of last beat, USB status and pulse counts. Count rejected close repeats separately. Show stale data as stale. Silence alone cannot distinguish pause from lost packets.

The [offline regression suite](one-way-review.md#reproduce-offline) exercises both decks, loss, duplicates, tempo changes and reconnects. It checks display text separately. For an emulator, require identical trigger events with display updates enabled or disabled in simulation. Use the same C logic and a 128×64 pixel buffer for a desktop preview with a simulated knob and button. Replay the same scenarios without a deck or USB connection. Keep real hardware as the timing reference.

**Ready for UX work** when the timing spread is acceptable in the intended patch, additional or missing triggers are explained, recovery behavior is documented, and replay gives the screen a stable state to render. The [two-way Ethernet plan](bidirectional-ethernet.md) keeps key lookup separate from clock selection.
