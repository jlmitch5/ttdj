# TeletypeDJ roadmap

The [bench log](bench-log.md) records the hardware trials. The [test data guide](test-data.md) explains the six XZ captures.

## What’s left on the bench

No more captures are needed to start the offline clock comparison. These checks still matter before playing a set.

- [ ] **Check USB power at startup.** Measure USB voltage with the port empty across cold starts. If `ERR VBUS 1` returns, check the power path before connecting the adapter. The cause is still unknown.
- [x] **Keep the screen live.** [I1’s passive Apollo takes](bench-log.md#stage-8b--i1-trigger-timing) kept every beat interval within 0.70 ms of the Mac’s send spacing at both tempos. The OLED updated automatically.
- [x] **Record one two-way exchange per tempo.** [Both 32-bar takes](bench-log.md#stage-8b--trigger-timing-during-one-exchange) captured every beat and downbeat. The OLED resumed updating during each exchange.
- [ ] **Check sustained two-way timing once repeated sends are available.** Use an independent packet timing reference, especially at 120 BPM. Include the first interval. Compare passive operation with repeated requests, replies and timeouts while the OLED stays live. Count missing and extra pulses.
- [x] **Measure TR1 against XZ audio.** [All 256 measured triggers](bench-log.md#stage-8b--deck-2-audio-alignment) preceded their clicks. The timing varied more at 127 BPM.
- [ ] **Check the audible result.** [Record the deck click and a triggered modular hit together](clock-reliability.md#1-measure-what-you-hear) to include the voice’s attack time.
- [ ] **Play a full set through Teletype.** Record both trigger outputs with both decks playing, switch P1 → P2 → P1, pause, cue, loop and sweep tempo. Check for missing and double hits. The [six XZ captures](test-data.md#clock-replay) measured incoming packets only.
- [ ] **Test recovery.** Pull Ethernet and USB separately during playback. Also interrupt a USB send. The earlier unplug happened while waiting for a reply. Check for low gates, a clean restart without a burst, and a successful next exchange.

**As the app comes together**

- [ ] **Tune and play both parts.** Verify CV1 pitch across octaves and pitch settling before the gate. Cue, fade and mute percussion on CH 3 and melody on CH 4 independently. Change decks and bring in the new melody on beat 1 without interrupting percussion.
- [ ] **Verify automatic keys with the Mac unplugged.** Check two known keys, both decks and P2 loading from P1’s media. Unload, swap media and reconnect. Check that stale keys clear. Compare 32 bars at both tempos during lookups and timeouts against passive timing.

## What’s left to build

The [original patch](patch.md) has two independent voices. A manually selected key makes the first version playable without a laptop. Automatic key lookup can follow separately.

| Part | Remaining work |
| --- | --- |
| [Clock](clock-reliability.md) | The [current clock replay](harness.md#check-for-regressions) passes on the six captures. Compare a fractional local clock that corrects gradually. Check double hits, gaps, tempo changes and handoffs. Decide how Follow, Hold, downbeat resync and an immediate stop should behave. Today silence stops new pulses. |
| Percussion on CH 3 | Turn the selected beat into a playable rhythm with density and mute controls. Keep a straight quarter-note option. |
| Melody on CH 4 | Add manual root, scale, register and density. Drive calibrated 1 V/oct pitch on CV1 and a separate gate. Decide where to put the downbeat if TR2 becomes the melody gate. Today TR2 marks beat 1 and CV stays at zero. |
| Performance controls | Map the knob, button and OLED to deck, timing, key and part controls. Keep clock selection separate from key preview. Let the performer confirm a key change for the next bar. Show lost signal and unknown keys clearly. |
| [Standalone lookup](bidirectional-ethernet.md) | Make repeated USB sends reliable alongside reception. Add IPv4 and bounded UDP/TCP handling (Stage 9), safe player presence and deck status (10), then read the analyzed key from the media source (11). Reject stale replies and keep the clock and manual key usable on failure. |

The [expanded patch](patch.md#patch-the-rack) adds White Whale, Marbles and ii-controlled modules if useful. The first two voices can use Teletype’s own outputs.
