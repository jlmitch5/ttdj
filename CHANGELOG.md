# Changelog

## v0.4 — 2026-12-25

- Added CV1 output for the selected musical-key reference using the Doepfer A-110 range-zero convention: C1 is 0 V, so C4 is 3.000 V and A4 is 3.750 V. With Master Tempo on, CV1 holds the analyzed key; with MT off, the existing varispeed key/cents estimate represents the sounding pitch. CV2–CV4 remain low, and missing, stale, or invalid key data drives CV1 to 0 V without wrapping out-of-range codes.
- Corrected CV1 cent scaling to 0.8333 mV per cent; the initial implementation used one-tenth of the intended offset for MT-off pitch changes.
- Added the required physical DAC refresh for CV1. The harness now separates DAC targets from transmitted outputs. A fixed 5 V test produced oscillator pitch change on hardware, and the fixed production image was installed and verified by readback.
- Added native and browser regression coverage for the actual DAC update path, startup/invalid-data behavior, MT-on/off unity, and +6% speed handling, while checking that CV output changes do not affect TR1–TR3 timing.
- Updated the documentation index, root README and harness guide to describe the proposed 1 V/octave reference and the verified physical DAC path.
- Added roadmap items for faster off-grid phase acquisition and a CV calibration mode.
- Verified the fixed production image by full readback; the owner reports CV1 is now playable with the modular.

## v0.3 — 2026-12-23

### Firmware and clock

- Added TR3 Run: high for a fresh selected-deck `PLAY` or `LOOPING` transport and low for explicit non-playing transport, status expiry, USB loss or an unresolved Auto handoff.
- Preserved TR1 quarter-note and TR2 beat-one pulses; TR4 and CV1–4 remain low.
- Added native and browser tests that exercise the actual TR3 GPIO path and its captured level changes.

### Bench evidence

- Installed the audited TR3 application image with bootloader protection. dfu-programmer erased, programmed 0x8200 bytes and validated the application successfully.
- Verified on hardware with one `key-bridge --monitor en7` relay: Auto Master, transport, track/key fields and TR1/TR2 pulses worked together. TR3’s Play/Pause behavior was owner-confirmed.

### Build and packaging

- Documented AVR32 builder preflight and recovery from stale mounts, stalled boots and registry authentication failures.
- Added `TTDJ_PODMAN_MACHINE` to select a dedicated builder connection for the pinned AVR32 toolchain.
- Included the browser harness tests in the offline source ZIP.

### Known limitations

- The hardware TR3 check was a functional observation, not an independently timed electrical recording.
- Full-set handoffs, WIDE ramps, slow playback, TR2-versus-audio and a triggered modular voice remain unmeasured.
- Auto Master, explicit transport and analyzed-key display require the Mac monitor relay; standalone lookup is not implemented.
- USB voltage was not measured.

## v0.2 — 2026-12-22

### Firmware and clock

- Confirmed the two-observation fast WIDE transition and the shared 10 BPM playback floor.
- Aligned the TR2 bar at lock using confirmed beat-one positions.
- Added startup and runtime VBUS event classification with a delayed live-sense check.
- Preserved startup gate and CV output safety.

### Bench evidence

- Installed the audited Deck Monitor application image and matched all 516,096 non-bootloader readback bytes; the bootloader remained version 0.03.
- Restored the `key-bridge --monitor` relay path for Auto Master, transport, track identity and analyzed key display.
- Measured TR1 against XDJ-XZ audio at 120 and 127 BPM: all 128 beats paired in each take, with threshold-edge p95 deviations of 0.71 ms and 3.38 ms respectively.
- Captured an accelerated ≈250 BPM take with 291 TR1 rises, a 240.000 ms median interval and no interval outside a ±5 ms window.

### Documentation and packaging

- Added the Apollo Core Audio zero-device diagnosis and safe capture-resume procedure.
- Added dated checkpoint 4 evidence, test-data pointers and current-image status.
- Clarified that release verification documents build lineage while hardware behavior is tracked separately.

### Known limitations

- USB voltage was not measured because no meter was available.
- Hardware handoff, WIDE ramps, slow playback, TR2-versus-audio and a triggered modular voice remain unmeasured.
- Automatic key lookup still requires the Mac monitor relay; standalone lookup is not implemented.

## v0.1 — 2026-12-20

- Initial audited Deck Monitor release packaging with application-only HEX and ZIP assets.
- Published the offline browser harness and selected documentation beside GitHub Pages.
- Added two-deck clock following, Auto Master relay, local Master Tempo and manual pitch lock.
