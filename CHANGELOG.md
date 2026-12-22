# Changelog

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
