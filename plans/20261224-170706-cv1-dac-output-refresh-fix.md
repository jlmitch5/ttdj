# CV1 DAC output refresh fix plan · 2026-12-24

**Status:** completed for release. Physical DAC refresh confirmed, fixed production CV1 installed and read back; the owner is now playing the modular through CV1. Absolute voltage and tracking measurements remain open.

## Outcome

Restore the verified Step 6 CV1 firmware, fix the physical DAC output path so CV1 actually changes voltage, make the harness detect the missing hardware update, verify offline and on the bench, and then install only the corrected production image with explicit authorization. Preserve the 5 V test evidence and the current recovery path.

## Root cause

The original firmware updated DAC channel 0 in RAM with:

```c
dac_set_value_noslew(0, monitor_cv1_code(&snapshot.pitch));
```

The fixed firmware uses `monitor_cv1_update(&snapshot.pitch)`, which calls `dac_set_value_noslew()` and then `dac_update_now()`.

In the pinned libavr32, `dac_set_value_noslew()` only updates the `aout[]` state. It does not send anything over SPI. The stock Multipass `_set_cv()` calls `dac_set_value_noslew()` and then `dac_update_now()` with the comment `will send all 4!`.

Our harness shim currently defines:

```c
#define dac_set_value_noslew(n,v) (cv[n] = (v))
```

That model records the RAM value but has no physical SPI/output concept. It therefore passes while the hardware stays at its last physically transmitted DAC value.

## Bench evidence and current state

- A temporary image was built from a fresh pinned export with the normal CV1 call replaced by `dac_set_value_noslew(0, 8192)` (nominal 5 V). Its source and audit evidence are in `build/cv1-5v-test-20261224-170307/`.
- The 5 V test image SHA-256 is `a3980d5c93de537bc7295247df0b9621ef47bca01ca8c56ed6e636524b424743`. It was flashed and independently read back: readback HEX SHA-256 `f5c52d1a513758f2b1416366832d343c6fc01b8fba0ea1064901977adec04a67`; non-bootloader binary SHA-256 `f71b824f53cea6243361137fc1a219eed0eb26d6cc75589e2a4c05986d68a466`. Bootloader remained `0x03`.
- On the first 5 V test image the oscillator did not change. The later fixed 5 V image did change pitch, confirming the missing refresh as the root cause. The earlier CV1 LED criterion was invalid: the schematic shows LED indicators on trigger buffers, not a confirmed CV1 LED.
- The prior verified production image is `build/step6-cv1-final-20261224-141847/ttdj-deck-monitor-app.hex`, SHA-256 `f2a2561abd259a6093d10e76bd5d2a6724465a04266ffbf17e6b4cdbf96cb010`.
- The corrected cent-scaling source change is in `src/decks.c`, with test updates in `tests/monitor.c` and `tests/monitor_browser.py`.
- No voltage meter is available. The owner is using oscillator pitch and musical response as physical indicators.
- Step 6 was restored and started after the 5 V test. Restore readback matched all 524,288 bytes; restored non-bootloader SHA-256 `3dc3a28a99f913b893ddca19a45e4041a644a9cb24f56da8417740c5ac28a27d`, bootloader `0x03`.
- The fix now uses a shared `monitor_cv1_update()` in `src/monitor.c`: set the DAC target, then call `dac_update_now()` to transmit. Both firmware and harness call this function.
- The harness models separate target and physical arrays. An old-versus-fixed regression proved the fixed path passes while removing `dac_update_now()` fails. Full native and Chromium suites passed, and the AVR32 audit passed.
- Fixed production image `build/dac-refresh-fix-20261224-171138/ttdj-deck-monitor-app.hex`, SHA-256 `35b00c79ae3ae3f88761a18f192d9ead14aab98148b0f3fc120f0befbaf5ec5f`, is now installed. Full readback matched all 524,288 bytes: non-bootloader SHA-256 `eac8ffa6d5de5b529334a332326b724273889bbd435f626978af0e6af6dc78fc`, readback HEX SHA-256 `01ae8624c898c614adc0ba6ae728604b74838e13c70f99d310069422656437e8`, bootloader `0x03`.
- The fixed 5 V test image `build/cv1-5v-fixed-20261224-171255/ttdj-cv1-5v-fixed-app.hex`, SHA-256 `d849519749d74940123c004e1710215caad3cfed69391f577ef823fd15f27be0`, was flashed and read back. The owner confirmed the oscillator pitch changed, proving the physical DAC refresh path. The earlier CV1 LED criterion was invalid: the schematic shows LED indicators on trigger buffers, not a confirmed CV1 LED.
- Fixed production CV1 was then restored and started. The 5 V test confirmed the missing SPI refresh was the root cause. The owner reports the modular is now playable through CV1, with key-dependent pitch responding. Absolute voltage, calibration and tracking measurements remain open.

## Fix

Make the smallest production change:

```c
dac_set_value_noslew(0, monitor_cv1_code(&snapshot.pitch));
dac_update_now();
```

Call `dac_update_now()` after the CV1 update in the foreground service block in `src/diagnostic.c`. Keep CV2–CV4 at zero and startup outputs low. Do not add a timer, new SPI routine, or broad DAC refactor.

Then fix the harness so the same omission fails offline:

- Keep a separate record of the last physically transmitted DAC state, not just the `dac_set_value_noslew()` target.
- In `tools/harness/board.c`, model `dac_update_now()` by copying the current `cv[]` values into the physical state.
- Expose a `physical_cv_data()` or equivalent API and assert on it in `tests/monitor.c` and `tests/monitor_browser.py`.
- Preserve the existing CV1 calculation tests and add a regression showing that setting a DAC value without `dac_update_now()` does not change the physical state, while calling it does.
- Make the normal firmware path call `dac_update_now()` after every CV1 update, including the 100 ms foreground service and any relevant immediate update path.

## Success criteria

1. Step 6 production firmware is restored and starts before any new experimental flash.
2. The new native and browser tests fail against the old missing-refresh behavior and pass with the production fix.
3. The full native and browser suites pass from a fresh pinned export containing the DAC refresh fix.
4. A fresh AVR32 build passes the image audit, with source diff, revision, test logs, and hashes recorded.
5. With explicit authorization, the fixed production image is flashed with bootloader protection and independently read back byte for byte.
6. A temporary 5 V test built from the same fixed DAC output path changes oscillator pitch, proving the physical refresh fix independently of the key logic. Completed on hardware.
7. After restoring the fixed production image, the owner observes CV1 responding to key/MT state. The owner reports the modular is playable. Absolute voltage, calibration and tracking remain separate measurements.
8. No push, release, commit, or stock restore occurs without separate authorization.

## Execution slices

### 1. Restore Step 6 now

The owner was asked to put the Teletype back into DFU upload mode. Verify target identity and read the current image first. Then erase/flash/start `build/step6-cv1-final-20261224-141847/ttdj-deck-monitor-app.hex`, preserving the bootloader. Confirm readback against its recorded hashes. Do not leave the hardcoded 5 V image installed during development.

If DFU is not present, stop and wait rather than repeating probes.

### 2. Implement the production and harness fix offline

Edit `src/diagnostic.c` to add `dac_update_now()` after the CV1 DAC value update. Check for any other production `dac_set_value_noslew()` call sites that need the same physical refresh. Keep CV2–CV4 low.

Extend the harness model so physical output differs from the target until `dac_update_now()` is called:

- `cv[]` or the existing target array retains the `dac_set_value_noslew()` behavior.
- Add `physical_cv[]` updated only by the `dac_update_now()` shim.
- Add a `dac_update_now()` macro/function to the board shim.
- Add an API to read `physical_cv[]`.
- Update `cv_output_sync()` to call both functions in production order.
- Update `monitor_cv_set()` in the same way.
- Update native and browser assertions to inspect physical state, not just target state.
- Keep `cv_nonzero()` semantics explicit: either report target or physical state, and add separate checks if both matter.

Save the patch and inspect it before running the full suite.

### 3. Verify offline

Use a fresh pinned export, run the native suite and full Chromium harness, then build and audit the AVR32 image. Save the tree path and assert the export contains `dac_update_now()` after the CV1 update. Use the standard commands from `docs/getting-started.md#firmware-builds` with `--deck-monitor`, plus the harness build/test. Save all evidence together.

If the new test does not fail against the old behavior or the physical state still does not update, stop and correct the model rather than weakening the assertion.

### 4. Prove the physical DAC path with a fixed 5 V image

Build a temporary image from the fixed production path, replacing only the CV1 value with 8192 and keeping `dac_update_now()`. Reuse the established DFU gates and readback procedure. With explicit authorization, flash and start it, then check the CV1 LED or oscillator pitch.

- If the LED/pitch changes, the missing SPI refresh is confirmed as the root cause.
- If it does not, stop. Investigate DAC channel/jack mapping, SPI setup, the CV output connector, and power/hardware health. Do not add more key-logic changes.

### 5. Install the fixed production image and retest CV1

After the physical path is proven, restore the fixed production image with explicit authorization. Verify full readback. Then:

1. Select P2 with `1A Abm` at 0.00%, MT ON.
2. Confirm CV1 drives the oscillator to the expected reference based on the tuned oscillator.
3. Set +6%, MT OFF, and confirm the oscillator moves. The display should show `Am -46c`; the corrected voltage should be about 3.711 V versus 3.666 V at Abm unity.
4. Toggle MT ON at the same speed and confirm CV1 returns to the analyzed-key reference.
5. Record the actual observed behavior without claiming absolute voltage unless it was measured.

## Stop conditions

- Stop on any DFU identity, backup, readback, image-audit, or test failure.
- Stop before each hardware write without explicit authorization for that image.
- Stop if a future DAC-path change still produces no physical output; investigate hardware/mapping instead of repeating key-logic tests.
- Do not modify the cent scaling again unless new evidence shows a separate defect.
- Keep the VBUS warning and the missing voltage measurement as separate unresolved items.
- Do not push, publish, release, commit, or restore stock firmware without separate authorization.

## Done when

The missing DAC refresh is fixed and covered by a regression that would have caught it, a fixed 5 V image proves the physical output path, the fixed production image is installed and read back, and the owner observes CV1 responding to key/MT changes. The owner reports successful modular play through CV1. Remaining work is documented separately: faster off-grid phase acquisition, CV calibration, absolute voltage/tracking measurements, and the unresolved VBUS warning. Evidence is recorded in the bench log and test-data index.
