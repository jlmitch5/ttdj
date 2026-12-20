# TeletypeDJ · First Ethernet broadcast

Execution plan · 2026-12-17 · No hardware changes authorized by this document

**Goal.** Show that the Realtek adapter plugged directly into Teletype can receive a specific Ethernet broadcast from the Mac. The proof is a matching test identifier and sequence number on Teletype's OLED. A link light or a rising count of unrelated frames is insufficient.

**Stop after that proof or at the first unresolved blocker.** No CDJs, key lookup, ii expansion, musical output or White Whale firmware changes are needed. Keep White Whale on its stock sequencer. A later experiment can send it a clock from TR 3.

## Starting evidence

Work in the TeletypeDJ repository root. Read the working copies of `docs/multipass.md` and `docs/usb-ethernet.md`, including uncommitted changes. This plan takes precedence over the earlier, broader bench sketch for this milestone.

- The Mac saw Realtek `0bda:8153`, release `0x310d`, operating at 5 Gb/s with CDC-ECM on configuration 2, control interface 0 and data interface 1 alternate 1. The reported 184 mA was an allocation. Actual current draw and 12 Mb/s operation remain unknown.
- [Multipass at 6616e9d](https://github.com/scanner-darkly/multipass/tree/6616e9d1fe5c523958625b69e1f32a3f6c46466c) pins [libavr32 at 591194c](https://github.com/monome/libavr32/tree/591194c40232d16407e149a19cf38ef0db7ccb76). Both board targets passed Make dry runs. No AVR32 image has been built.
- The Mac has `dfu-programmer 1.1.0` and Podman. The VM was stopped and `avr32-gcc` was absent from PATH at the last check.

## How to execute

Use one numbered stage per turn. At each checkpoint, record the result, evidence and next step in `docs/bench-log.md`. Preserve existing edits and keep backups and build products out of Git. Use one targeted verification pass and at most one correction and recheck. Stop with the first causal error if still blocked. Do not push or publish.

### 1. Prove the Teletype build offline

1. Use a clean, isolated source tree with the pinned revisions. Put a copy of `multipass/src_template` in a sibling `src/` directory. Keep framework changes reproducible through pinned sources and small tracked patches.
2. Check the available toolchain. Prefer the existing Podman setup and the [monome build image](https://github.com/Dewb/monome-build). Check CPU architecture and compiler execution on Apple silicon before building. If needed, use the [pinned workflow's Linux toolchain and headers](https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/github_actions/build_firmware.yml#L35-L50) in a compatible environment. Keep USB devices outside the build container.
3. Build only `multipass/monome_euro/teletype` for `uc3b0512`. Capture the compiler version, image digest or toolchain revision, commands, linker map, `avr32-size -A` and ELF/HEX paths. Document a repeatable local build.

**Pass** when a real compile and link produce a valid Teletype HEX and the map accounts for the 8 KiB startup reservation, 248 KiB application window, 256 KiB persistent region and 96 KiB RAM. Label the unmodified template **build only**. Its startup can initialize presets. Stop here without connecting Teletype.

### 2. Build one receive-only diagnostic image

- Disable preset initialization, saved-state loading and runtime flash writes. Hold all gates low and CV outputs at zero. Keep the display responsive even when USB fails.
- Extend the USB host below Multipass. Record the last successful step and failure code on screen. Inspect full-speed descriptors, find the paired Ethernet control and data interfaces, select the advertised configuration and activate its bulk endpoints. Distinguish the zero-based descriptor index from `bConfigurationValue`. The [host defaults to configuration 1](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/asf/common/services/usb/uhc/uhc.c#L550-L574). Prevent the existing monome CDC driver from also claiming the data interface.
- Enable broadcast reception. Assemble whole frames from USB transfers using bounded buffers and handle short packets, disconnects and timeouts. Display USB speed, configuration, alternate setting, frame count, matching count and last matching sequence. Keep packet parsing out of USB callbacks.
- Prepare a Mac test sender for an isolated wired LAN. Send three small UDP broadcasts one second apart to port `49152` with payloads `TTDJ-<run-id>-1` through `-3`. Select a two-digit ID with Teletype's knob, show it on the OLED, and pass that ID to the sender. Reset the matching count when the ID changes. Match the Ethernet broadcast destination, IPv4/UDP lengths, port and payload. No player emulation or address assignment on Teletype is needed.

**Pass** when host fixtures accept a split valid frame and reject truncated, wrong-port and wrong-identifier frames, and the diagnostic cross-build fits. Inspect HEX checksums and address ranges, record the image hash and check that the startup and persistent regions receive no image data. Do not flash.

### 3. Back up the module and establish recovery

Only now ask the owner to save current work, disconnect output patches, and put **Teletype alone** in update mode using the normal USB A-to-A cable and [monome's bootloader instructions](https://monome.org/docs/modular/update/). Confirm the target is `at32uc3b0512`. The adapter stays disconnected from Teletype during DFU.

Use the documented read-only firmware backup procedure. Keep two independent reads outside the repo. Check exit status, Intel HEX record checksums, nonempty program data, matching address contents and coverage of the installed firmware's scene and calibration data. Verify the installed layout before relying on any v5 offsets. Save a separate scene export and calibration record where available. If readback is protected or incomplete, stop. Never erase to enable a backup.

**Pass** when the backup location, checksum, target, recovery procedure and proposed diagnostic image are recorded. Explain that restore remains untested. Obtain explicit approval for that exact erase and flash before proceeding. The supplied flash script starts with an erase.

### 4. Prove reception on the bench

After approval, verify the target and image hash again, preserve the bootloader, flash and validate using monome's procedure. Check the adapter's power requirements against the module and case. Follow the documented restart procedure, remove the A-to-A cable and power-cycle into USB host mode. Plug the adapter directly into Teletype. Put the Mac's **separate wired Ethernet connection** and the adapter on the same isolated switch or LAN. Confirm the Mac sender uses that interface.

Run the three-message test once. Record the OLED state, run ID, last sequence and match count alongside the sender log. **One matching broadcast proves reception.** Record any missing messages. Stop before adding DJ Link parsing or clocks.

| Last observation | Next decision |
| --- | --- |
| No enumeration | Check host restart, power and attachment. Keep adapter compatibility open until another full-speed device or host isolates the cause. |
| USB enumerates without an ECM interface | Save descriptor details. Reassess the configuration or adapter before writing a vendor driver. |
| ECM ready, zero frames | Verify a broadcast actually left the Mac on the wired interface, then inspect the receive filter and bulk transfer status. |
| Frames received, zero matches | Compare the test identifier, frame boundaries, lengths and UDP port with the fixture. |
| Matching identifier and sequence | End this milestone. Offer a separate selected-deck beat-to-trigger experiment. |

If the diagnostic fails to boot, stop and report the last verified state. Use the saved recovery procedure only with authorization to restore. Never confirm a scene-overwrite prompt on the owner's behalf.
