# TeletypeDJ roadmap

The [bench log](bench-log.md) records the hardware trials. The [test data guide](test-data.md) explains the six XZ captures.

## What’s left on the bench

The offline Deck Monitor and I1 comparison is running in the [browser harness](harness.md). These checks still matter before playing a set.

- [ ] **Check USB power at startup.** The checkpoint 4 installation retained repeated VBUS warnings across an adapter attach and no meter was available. Measure USB voltage with the port empty across cold starts. Keep the adapter disconnected on unresolved warnings or suspect power.
- [x] **Keep the screen live.** [I1’s passive Apollo takes](bench-log.md#stage-8b--i1-trigger-timing) kept every beat interval within 0.70 ms of the Mac’s send spacing at both tempos. The OLED updated automatically.
- [x] **Record one two-way exchange per tempo.** [Both 32-bar takes](bench-log.md#stage-8b--trigger-timing-during-one-exchange) captured every beat and downbeat. The OLED resumed updating during each exchange.
- [ ] **Check sustained two-way timing once repeated sends are available.** Use an independent packet timing reference, especially at 120 BPM. Include the first interval. Compare passive operation with repeated requests, replies and timeouts while the OLED stays live. Count missing and extra pulses.
- [ ] **Speed up off-grid phase acquisition.** When the deck is already at the right tempo but its beat phase is offset, the clock should reach the new grid quickly without a catch-up burst. Investigate a bounded, safe phase re-anchor or faster initial acquisition, while preserving the existing gradual correction near lock, the 10 ms pulse, the 50 ms guard and no-duplicate-hit behavior.
- [x] **Measure TR1 against XZ audio.** The installed [Deck Monitor checkpoint 4 takes](bench-log.md#2026-12-22--deck-monitor-checkpoint-4-installed-and-aligned) paired all 128 beats at both 120 and 127 BPM and sustained 291 rises near 250 BPM. The historical I1 result remains a comparison only.
- [ ] **Check the audible result.** [Record the deck click and a triggered modular hit together](clock-reliability.md#1-measure-what-you-hear) to include the voice’s attack time.
- [ ] **Play a full set through Teletype.** Record both trigger outputs with both decks playing, switch P1 → P2 → P1, pause, cue, loop and sweep tempo. Check for missing and double hits. The [six XZ captures](test-data.md#clock-replay) measured incoming packets only.
- [ ] **Test recovery.** Pull Ethernet and USB separately during playback. Also interrupt a USB send. The earlier unplug happened while waiting for a reply. Check for low gates, a clean restart without a burst, and a successful next exchange.

**As the app comes together**

- [ ] **Tune and play both parts.** Measure CV1 across octaves and semitones and verify oscillator tracking and settling with the proposed range-zero offset. Then cue, fade and mute percussion on CH 3 and melody on CH 4 independently. Change decks and bring in the new melody on beat 1 without interrupting percussion.
- [ ] **Add CV calibration.** Provide a calibration mode that stores a per-source CV offset or scale so an oscillator can be tuned from Teletype instead of its pitch knob. Use a known reference note or voltage, verify across several octaves and semitones, keep the correction bounded, and show when a calibrated value is active.
- [ ] **Verify automatic keys with the Mac unplugged.** Check two known keys, both decks and P2 loading from P1’s media. Unload, swap media and reconnect. Check that stale keys clear. Compare 32 bars at both tempos during lookups and timeouts against passive timing.

## What’s left to build

The [original patch](patch.md) has two independent voices. A manually selected key makes the first version playable without a laptop. Automatic key lookup can follow separately.

| Part | Remaining work |
| --- | --- |
| [Clock](clock-reliability.md) | Deck Monitor holds phase through dropouts and slews during handoffs. Measure its physical outputs during a full two-deck set and decide how to handle explicit stops. |
| Percussion on CH 3 | Turn the selected beat into a playable rhythm with density and mute controls. Keep a straight quarter-note option. |
| Melody on CH 4 | Add manual root, scale, register and density and a separate gate. Decide where to put the downbeat if TR2 becomes the melody gate. CV1 now follows the selected key and MT-off sounding pitch and has been exercised on hardware; absolute voltage calibration, oscillator tracking and settling remain open. |
| Performance controls | The knob selects a deck and the button toggles local MT. Add part controls. Keep clock selection separate from key preview. Let the performer confirm a key change for the next bar. Show lost signal and unknown keys clearly. |
| [Standalone lookup](bidirectional-ethernet.md) | Make repeated USB sends reliable alongside reception. Add IPv4 and bounded UDP/TCP handling (Stage 9), safe player presence and deck status (10), then read the analyzed key from the media source (11). Reject stale replies and keep the clock and manual key usable on failure. |

The [expanded patch](patch.md#patch-the-rack) adds White Whale, Marbles and ii-controlled modules if useful. The first two voices can use Teletype’s own outputs.
