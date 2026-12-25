# TeletypeDJ bench log

These are chronological lab notes. The owner operated the hardware and supplied observations. Codex assisted with implementation, commands, analysis and documentation. Local build paths, hashes and references to approvals describe those sessions. Private backup paths and hardware addresses have been omitted. Use [Getting started](getting-started.md) for the current offline workflow.

Use the [test data guide](test-data.md) to find the recordings, replay files and comparison charts by question. This log keeps each observation in test order, including failed and superseded runs.

## 2026-12-17 · Stage 1 passed

- Built the unmodified Multipass Teletype template for `uc3b0512` from pinned sources. Two independent clean builds produced byte-identical HEX and ELF files. The [build recipe](stage-1-build.md) and local `build/stage1/` directory contain the commands and evidence.
- Validated 2,554 HEX records and matched their data to the loadable ELF sections. The 248 KiB application window has 221,112 bytes of tail space. The map accounts for 12,220 bytes of static RAM and alignment, 77,888 bytes of heap capacity, 8,192 bytes of reserved stack and four bytes below the linker RAM origin.
- The raw template HEX is **build only**. It emits the reset trampoline and padding in the 8 KiB startup reservation and leaves the 256 KiB persistent region without image data. The template can initialize presets at runtime. Teletype stayed offline throughout Stage 1.
- The old Podman machine had no disk image. An isolated VM was created from the cached Podman base image after the Quay pull failed. The first isolated VM lost its connection between shell sessions and failed its next boot. `ttdj-builder` completed both builds in one session and was stopped normally. The VM definitions and disks were retained.
- Ready for the offline [Stage 2 diagnostic build](first-broadcast-plan.md#2-build-one-receive-only-diagnostic-image). Check that its application-only HEX still contains `program_start` and emits no records into the startup or persistent regions. The RTL8153's full-speed enumeration, current draw and ECM reception on Teletype remain unverified.

## 2026-12-17 · Stage 2 passed offline

- Built the receive-only Teletype diagnostic from Multipass `6616e9d` and libavr32 `591194c` for `uc3b0512`. Reused `ttdj-builder`, Linux ARM64 image `sha256:1bbc89de652d246e349bf9700e1733ffa600a8f385807f59df9fb68d2b506e63` and avr32-gcc 4.4.7. The final build completed without warnings and the VM stopped. See the [rebuild commands and OLED key](stage-2-build.md).
- Inspected the pinned UHC configuration requests, monome CDC class match, USBB setup, DMA completion, abort and disconnect paths. Both configuration reads now use descriptor index. SET_CONFIGURATION uses the advertised value. The only registered UHI selects the paired ECM alternate, requests the broadcast filter and queues asynchronous bulk IN. The correction pass bounded interrupt waits and removed the OLED startup debug print to an uninitialized serial port.
- Host fixtures ran the patched UHC and diagnostic driver against a simulated UHD. Passed index 1 with value 7 and alternate 3, invalid Union, malformed descriptor, filter stall, split valid frame, short packet, ZLP, padding, truncation, wrong port and ID, lengths, fragments, knob reset, overflow, partial timeout and reconnect. Two Python sender tests passed including a mocked three-message run with two one-second waits. No packets were transmitted.
- **Application candidate** `build/stage2/ttdj-stage2-app.hex` has SHA-256 `69e1d6230fdd6f3f4be089f0e3e02664574691d3667ea7d1ed92d7ce5d927942`. All 1,387 records passed checksum and range checks. Its 22,114 data bytes match the ELF application subset, spanning `0x80002000–0x80007673` inclusive with 231,820 bytes of tail space. No startup or persistent data. The raw 1,901-record HEX includes 8,192 startup bytes and stays offline.
- Disassembly verifies the application branch at `0x80002000` to `program_start` at `0x80002008`, then `_stext` at `0x80002028` and the CRT call to `main` at `0x8000271C`. Vectors are at `0x80006A00`. RAM accounts for four reserved bytes, 8,764 static bytes including alignment, 81,344 heap capacity and 8,192 reserved stack. Runtime peaks remain unmeasured.
- Gate initialization drives B08–B11 low and DAC reset writes four zero codes. No preset, saved-state or flash programming routines linked. The remaining `flashc_set_bus_freq` sets wait states. Stage 1 HEX, ELF and map checksums still match and its checker matches the original. No module access, erase, flashing, White Whale changes or publication.
- **Ready for Stage 3 backup and recovery only.** The installed target, readback coverage, calibration and scene backups, restore procedure and bootloader handoff remain unverified. An application-only image does not protect against an erase. Later hardware checks include actual gate and CV levels, OLED and knob operation, adapter current and power margin, RTL8153 `0bda:8153` revision `0x310d` enumeration at 12 Mb/s, available ECM descriptors, filter response, DMA and reconnect behavior, wired sender egress and a matching run ID and sequence on screen. No reception claim yet.

## 2026-12-17 · Stage 3 backup verified, restore untested

- One ATMEL AT32UC3B DFU device appeared on the Mac (`03eb:2ff6`). The [monome Teletype target](https://monome.org/docs/modular/update/#teletype) `at32uc3b0512` responded to dfu-programmer 1.1.0 with family 0x20, product 0x02 and bootloader version 0x03. The family USB name alone does not identify flash size. The complete read matched the stock 512 KiB Teletype layout and release.
- Two independent `dfu-programmer at32uc3b0512 read --force` runs returned 0 and logged Success. On read, this option includes blank pages. Both files in the private backup directory (`read-1.hex`, `read-2.hex`) have SHA-256 `cd18ba4b08e0438e2e5e3a30123abfbc373dfe27d72ce603088b9243c6f94104`. Each passed 32,777 record length and checksum checks with full contiguous coverage and identical address contents. The actual read covers 516,096 bytes at `0x80002000–0x8007FFFF`. The tool emits FF placeholders for the first 8 KiB. These are application and settings backups, excluding bootloader contents, user page and fuses.
- The embedded version reads `v5.0.0 00F5FD2`. All application and persistent bytes match the local [v5.0.0 release](https://github.com/monome/teletype/releases/tag/v5.0.0) HEX with gaps filled as erased. Verified the 200 KiB reservation at `0x8004E000`, [scene layout](https://github.com/monome/teletype/blob/v5.0.0/module/flash.h) with short enums, initialization marker 0x22 at `0x8007E602` and [calibration fields](https://github.com/monome/teletype/blob/v5.0.0/src/scale.h) at `0x8007E604–0x8007E72B`. The 296 bytes match [v5 defaults](https://github.com/monome/teletype/blob/v5.0.0/src/scale.c) including all four CV scales. This is a stored-value check, not an electrical measurement.
- Separate files alongside both reads include `nvram-v5.bin`, `scenes-v5.bin`, 32 verified 6,192-byte binary slots in `scenes/`, `calibration.bin`, `calibration.json` and `SHA256SUMS`. These extracts are reference data. Use the full backup HEX for recovery.
- **Recovery is untested.** Only with separate restore authorization, put Teletype alone into DFU, disconnect output patches, verify target and run `shasum -a 256 -c SHA256SUMS` from the backup directory. Follow [monome's recovery order](https://monome.org/docs/modular/update/#teletype) for `at32uc3b0512` with erase, flash of `read-1.hex` using `--suppress-bootloader-mem` and validation, then start before disconnecting the A-to-A cable and power-cycling. Stop on any error or scene-overwrite prompt. Never confirm an overwrite.
- Stage 4 proposal only, pending explicit approval. Erase the Teletype application and settings, preserve the bootloader and flash only `build/stage2/ttdj-stage2-app.hex` (SHA-256 rechecked `69e1d6230fdd6f3f4be089f0e3e02664574691d3667ea7d1ed92d7ce5d927942`). No flash, erase, restart, live sender or White Whale action during backup. Teletype remains in DFU pending a decision.

## 2026-12-17 · Stage 4 diagnostic installed and validated

- The owner authorized a single Teletype erase and flash of `build/stage2/ttdj-stage2-app.hex` only. Before erasing, the one attached ATMEL AT32UC3B DFU device responded as in Stage 3 (family 0x20, product 0x02, bootloader 0x03). A fresh `at32uc3b0512` read matched the SHA-256 of both Stage 3 backups. Verified the backup manifest, HEX checksums, scene and calibration coverage, and availability of the [recovery procedure](https://monome.org/docs/modular/update/#teletype). Restore remains untested.
- Verified SHA-256 `69e1d6230fdd6f3f4be089f0e3e02664574691d3667ea7d1ed92d7ce5d927942` and the Stage 2 ELF, map and boot checks. The 22,114 data bytes are contained in `0x80002000–0x80007673`. Rechecked the digest immediately before erasing.
- dfu-programmer 1.1.0 erased and blank-checked offsets `0x2000–0x7FFFF`, then programmed 0x5800 bytes including page padding with `--suppress-bootloader-mem`. Built-in validation succeeded. Independent readback matched all 516,096 non-bootloader bytes including erased gaps and persistent storage. Binary SHA-256 of that range is `f968a8f4b2ea48be285f6f6e4dcf8c6bb87c833e25df4a009aa7cb3f8da255c5`. The bootloader still responded as version 0x03. Local evidence is in `build/stage4-20261217-2301/`.
- Owner confirmed all eight outputs clear. `dfu-programmer at32uc3b0512 start` exited 0 and the device left DFU. At the first start, before the cold restart, the owner reported `TTDJ 48 SEQ 0 X`, `-- OK WAIT`, `ERR USB ID 1`. The A-to-A cable was removed and the rack turned off with the USB port empty. On normal power-up the owner reported **`TTDJ 48 SEQ 0 X`, `-- OK HOST`, `ERR VBUS 1`** and confirmed the marker was blinking. The foreground loop was running. Frame, match and drop counts were not reported.
- **Stage 4 blocked before adapter attachment.** The diagnostic booted and selected host mode. The pinned [USBB driver](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/asf/avr32/drivers/usbb/usbb_host.c#L1046-L1051) acknowledges the controller's VBERRI flag. The [host callback](../src/conf_usb_host.h) invokes [ecm_power_error](../src/ecm.c#L73), which retains the literal code 1. The build has no VBUS recovery display callback. This records an event, not a live voltage or overcurrent measurement. Startup transients and a persistent power fault are both possible. The Realtek was absent and its compatibility remains unknown.
- [Monome's 2018 schematic](https://github.com/monome/teletype-hardware/blob/master/teletype-180824.sch) shows a TPS2021 USB switch. [TI](https://www.ti.com/product/TPS2021/part-details/TPS2021D) lists 0.6 A loading for this part. The specific board revision, rack power margin, actual port voltage and adapter draw remain unverified. The Mac's 184 mA allocation does not establish consumption. No isolated Ethernet link was verified and no broadcasts were sent. No reflash, restore or firmware edits.
- Recommended next check only, with the adapter and Mac disconnected from Teletype. Check the rack supply margin and measure the USB port with a USB-A power meter with no downstream load after a cold boot. Compare the steady reading with the OLED error. A steady reading near 5 V would leave a startup transient possible. If absent or unstable, stop and investigate the power path before adding a load.

### Stage 4 follow-up

After several more power cycles, the owner confirmed `TTDJ 48 SEQ 0 *`, `-- OK HOST` and `ERR - 0` with the marker blinking and the USB port empty. The earlier `VBUS 1` indication varies across boots. The [display code](../src/diagnostic.c#L41-L49) shows the stored error label and code, which [host mode selection](../src/ecm.c#L60-L73) clears. This boot reached host mode with no displayed error. Port voltage remains unmeasured and Ethernet reception remains untested.

The owner then reported `ERR NO ECM 1` with the usual USB keyboard. This is the expected result for a keyboard. The host read a configuration descriptor and [the Ethernet driver declined it](../src/ecm.c#L126-L134). USB communication worked on this boot. The keyboard speed was not reported. Power margin for the Realtek and its full-speed operation remain unverified.

### Stage 4 · Full-speed USB Ethernet setup passed

The owner's photo `IMG_4118.HEIC` from the adapter test shows the following display.

```text
TTDJ 48  SEQ 0 .
FS OK RX
ERR - 0
IDX 1 CFG 2
C0 D1 A1 IN1/64
FRAMES 0
MATCH 0
DROP 0
```

Teletype selected configuration 2 at descriptor index 1, control interface 0 and data interface 1 alternate 1. Bulk IN endpoint 1 has a 64-byte maximum packet size. The [broadcast filter request completed](../src/ecm.c#L143-L180) and the host [queued a full-speed read](../src/ecm.c#L222-L235). No error was displayed. This confirms enumeration on this boot. It does not resolve the earlier intermittent VBUS indication or establish sustained power margin.

### Stage 4 passed on run 48

The owner reported link lights, continued `FS OK RX` and a positive frame count after connecting the Realtek directly to the CalDigit dock by Ethernet. The Mac showed one active wired port, Thunderbolt Ethernet `en7`, at 1000BASE-T full duplex with link-local IPv4. Wi-Fi `en0` remained the default route.

After previewing the payloads and rechecking the interface, the [test sender](stage-2-build.md#sender) ran once, bound to `en7` on UDP port 49152. All three sends succeeded. The interface output counter rose from 82 to 85.

| Mac local time | Payload |
| --- | --- |
| 23:17:26 | `TTDJ-48-1` |
| 23:17:27 | `TTDJ-48-2` |
| 23:17:28 | `TTDJ-48-3` |

The owner confirmed the post-test OLED values `TTDJ 48 SEQ 3`, `FS OK RX`, `ERR - 0`, `MATCH 3` and `DROP 0`. The final FRAMES total was not recorded. The [matcher](../src/frame.c) checks the broadcast destination, IPv4/UDP framing, destination port, run ID and sequence range. Three matching messages with final sequence 3 confirm reception through the adapter on Teletype.

The diagnostic counts matches and retains only the last sequence. DROP counts discarded transfers, not end-to-end packet loss. This short test leaves cold-start reliability and longer frames open. The test payload was 9 bytes. A 96-byte DJ Link beat plus Ethernet, IPv4 and UDP headers spans multiple 64-byte USB packets. The next useful test is a synthetic beat on the same cable before trying a live deck.

## 2026-12-17 · Stage 5 passed offline

- The [synthetic beat diagnostic](stage-5-beats.md) decoded all eight sender payloads through the simulated USB host in 64 + 64 + 10 byte chunks. Each position matched, with player 2 and 120.00 BPM. The +5% fixture decoded as 126.00 BPM. Malformed frames and mixer beats were rejected. Three sender tests passed with sockets mocked.
- Built for `uc3b0512` using the pinned ARM64 image. The 1,429 application HEX records passed checksums and matched the ELF application bytes. The 22,782 data bytes fit within `0x80002000–0x80007AA3`. Startup and persistent regions contain zero application HEX data. RAM accounts for 8,772 static/alignment bytes, 81,336 bytes of heap capacity, an 8,192-byte stack and four reserved bytes.
- Candidate `build/stage5/ttdj-stage5-app.hex` has SHA-256 `7e7a0bfe38c67daee5a5b7f65c9ebcfebf58d9ef98adcfc5f1008dfe86c759b1`. The VM stopped. No hardware write or broadcast during offline verification. The OLED and physical multi-packet receive path still need the isolated bench test. Intermittent VBUS and recovery remain open.

## 2026-12-17 · Stage 5 installed and read back

The owner authorized one erase of the application and settings and installation of the Stage 5 diagnostic. One ATMEL DFU target was present (`03eb:2ff6`, family `0x20`, product `0x02`, bootloader `0x03`). Its full DFU read matched the saved Stage 4 readback byte for byte. The approved application hash above matched immediately before erase.

dfu-programmer 1.1.0 erased and blank-checked offsets `0x2000–0x7FFFF`. Flashing with `--suppress-bootloader-mem` programmed 0x5C00 bytes including page padding. Built-in validation passed. A separate read contained 32,777 valid HEX records. All 516,096 non-bootloader bytes matched the application plus erased gaps, including the blank persistent region. Binary SHA-256 over that range was `bf2542457a54cd8dad5d9266e5b56bd1c2e074fb27d51abeded2b99203f10c15`. The bootloader still reported version `0x03`. DFU supplies placeholders for the first 8 KiB, so those bytes cannot be compared.

The start command exited 0. The Mac saw no DFU device two seconds later. Local logs and both reads are in `build/stage5-bench-20261217-2324/`. No broadcasts during installation.

### Stage 5 host boot confirmed

After the normal power cycle with the port empty, the owner confirmed `TTDJ 5`, `-- OK HOST` and `ERR - 0` on the OLED. The earlier intermittent VBUS indication did not appear on this boot.

### Stage 5 passed on Teletype

With the Realtek on Teletype and the direct Ethernet cable to the CalDigit dock, the owner confirmed link lights, `FS OK RX`, `ERR - 0` and `DROP 0` before transmission. The Mac showed Thunderbolt Ethernet `en7` active at 1000BASE-T full duplex with link-local IPv4. Wi-Fi `en0` remained the default route.

After checking the sender hash, `python3 -B tools/send.py --beats --interface en7 --send` ran once from 23:27:20 to 23:27:24 local time. All eight UDP sends to port 50001 succeeded, with player 2, 120.00 BPM and positions 1–4 twice. The wired transmit counters rose from 217 to 225 packets and from 90,136 to 91,240 bytes, consistent with eight 138-byte frames. Output errors stayed at zero. Evidence is in `build/stage5-bench-20261217-2324/` under `wired.log`, `beats.log` and `en7-*.log`.

The owner confirmed the [post-test OLED readings](stage-5-beats.md#isolated-bench-check) as `PLAYER 2 BEAT 4`, `BPM 120.00`, `BEATS 8`, `DROP 0` and `ERR - 0`. This confirms on-device reception and decoding of synthetic DJ Link beats spanning multiple 64-byte USB packets. The final screen records the count and last beat. It does not establish the order of every intermediate beat, timing accuracy or live deck compatibility. No triggers were generated. The intermittent cold-start VBUS indication remains open.

## 2026-12-17 · Stage 6 installed and verified

The [selected-player clock](stage-6-clock.md) passed the simulated ECM and trigger tests. Two bars at 120.00 BPM produced eight TR1 rises and two TR2 rises. The host drove the timer callback directly and checked both pulse ends after ten ticks, an ignored duplicate, an unselected deck, a deck change, silence and disconnect while high. Three sender tests passed with mocked sockets. These tests use simulated outputs.

The pinned ARM64 AVR32 build produced `build/stage6/ttdj-stage6-app.hex`, SHA-256 `49e1159cb0a9d5ce258bcd88c5578bb89b52e72f30220b688c877b6a27e65db9`. All 1,470 records passed checksums. The 23,434 application bytes matched the ELF within `0x80002000–0x80007CBB`. No image data occupied the startup or persistent regions. RAM has 8,804 static/alignment bytes, 81,304 bytes of heap capacity, 8,192 stack bytes and four reserved bytes. The build VM stopped.

The owner authorized one install and confirmed DFU with outputs clear. All 38 stock backup checksums passed. The single target's read matched Stage 5 byte for byte. After checking the image hash again, dfu-programmer 1.1.0 erased offsets `0x2000–0x7FFFF`, programmed 0x5E00 bytes including padding with bootloader protection, and validated. A separate read matched all 516,096 non-bootloader bytes, including erased gaps and settings. Binary SHA-256 over this range was `637a6b9cb573849e6b137acbb072981b76d2eb43e0cd9ea98e533c8b564844ab`. The bootloader still reported version 0x03. Its reserved bytes cannot be read back. Start exited 0 and the target left DFU. Evidence is in `build/stage6/bench/`.

### Stage 6 passed with synthetic beats

The owner confirmed `TTDJ 6 P2`, `-- OK HOST` and `ERR - 0` on the normal restart. With the Realtek connected to the dock by direct Ethernet and the outputs unpatched, the initial display showed P2, `FS OK RX`, `ERR - 0` and `DROP 0`.

The first Mac check stopped before transmission while the link was waiting for IPv4. Once `en7` had a link-local address and Wi-Fi remained the default route, the sender ran once. Its log records eight successful player 2 sends from 23:32:19 to 23:32:23, positions 1–4 twice at 120.00 BPM. The wired interface transmitted 24 packets total with zero output errors. That includes additional traffic, so the sender log is the source for the eight test packets.

The owner confirmed `PLAYER 2 BEAT 4`, `BPM 120.00`, `TR1 8 TR2 2`, `DROP 0` and `ERR - 0`. The TR1 light pulsed every beat and TR2 on the first and fifth. Both went off afterward. This checks the pattern on the module. No scope or downstream module was attached, so jack voltage, pulse width, jitter and latency remain unmeasured.

## 2026-12-18 · XDJ-XZ live deck check passed

The owner reported that Stage 6 followed both internal decks on the XDJ-XZ, responded to play and pause, and tracked BPM changes. The reported display showed 1,386 frames, TR1 71, TR2 18, zero drops and no error. The exact deck selection at the time of the reading, test duration, XZ firmware and media source were not recorded.

These are observations from the module. FRAMES includes other Ethernet traffic. TR counters reset on a player change. DROP counts undersized and oversized transfers, so zero does not rule out missed beats. The test did not measure alignment with audio. See the [clock reliability checks](clock-reliability.md).

## 2026-12-18 · Stage 7 key lookup and offline firmware

The Mac [key probe](stage-7-key.md) used a direct CalDigit Ethernet link to the XDJ-XZ on firmware 1.26. Software player 3 received 292-byte status messages from both decks. Deck 1 was empty. Deck 2 reported rekordbox track 147 on source player 1, USB slot 3. A read-only metadata query to that source returned `Bm`, matching the owner's deck display. The owner confirmed the media was a rekordbox USB export.

The [display firmware](../src/diagnostic.c) builds for AVR32. The application HEX in `build/key/ttdj-stage7-app.hex` has SHA-256 `a9e5f20468c36aadce8f02ad9676eaab90e3532f8fdf62bf2bd8d1a014aeb349`. All 1,555 records passed checksum validation, with 24,778 data bytes matching the ELF and zero startup or persistent data. Host tests passed both key formats, tuning math, source isolation, unload and the existing trigger checks. The simulated metadata input used Bm on P2. The receiver and Mac program share the same message encoder in that test. The [live relay test](#stage-7-live-key-display-passed) followed installation.

The first bridge preview produced zero updates. With a longer discovery window, status logging and a revised track check, the next preview returned `10A Bm` for track 147. Replaying that payload through the firmware's C receiver on the Mac gave `KEY 10A Bm MT?` and `IF OFF 5A Cm -14c`. No pitch measurement, flash or key broadcast took place. Evidence is local in `build/key/`.

### Master Tempo comparison

The owner identified four switch positions. The Mac collected ten 292-byte P2 status payloads per position from the XZ. The first ON sample at +5.10% was paused. The first OFF sample at +5.15% advanced through beats 255–258. The apparent change in bit 1 of byte 0x113 did not survive the controlled comparison.

With the same track paused on beat 362 at +5.15%, the owner set ON and then OFF. All twenty payloads were identical, including 0x07 at 0x113. Files `mt-on-again.txt` and `mt-off-fixed.txt` have the same SHA-256 `8def149efb3beb2297eb857d02d2ea496b175aaf467d06d2f8c9e84fe8ce6c73`. The switch state could not be distinguished in this paused status stream. This leaves other messages and behavior during playback open.

### Stage 7 installed and verified

The owner authorized one Stage 7 erase, flash and start and confirmed DFU with outputs disconnected. All 38 stock backup checksums passed. The sole target's application and settings read matched the saved Stage 6 readback. The application hash above was checked again immediately before erase.

dfu-programmer 1.1.0 erased and blank-checked offsets `0x2000–0x7FFFF`. It programmed 0x6200 bytes including page padding with `--suppress-bootloader-mem` and validated successfully. The independent read contained 32,777 valid HEX records. All 516,096 non-bootloader bytes matched, including erased gaps and the empty persistent region. SHA-256 over those bytes was `5e3bfc506f684c4371165dbc6a06f2569ee668069358a4c20c6e9e25c147c702`. The bootloader responded as version 0x03 before and after the write. Its bytes cannot be compared through DFU. The start command returned 0 and the device left DFU. Evidence is in `build/key/bench/`.

### Stage 7 live key display passed

With deck 2 looping and the Mac and Teletype connected through the XDJ-XZ's LINK ports, the Mac ran one minute of `build/key/key-bridge --relay en7`. The agreed wiring used EXTENSION for the Mac and CH4 for the Realtek. The helper joined as player 3, saw deck 1 empty and retrieved `10A Bm` for deck 2, source 1, USB slot 3, track 147. It logged 314 successful key sends and exited normally. See `build/key/bench/relay.log`.

The owner confirmed `KEY 10A Bm MT?` and an `IF OFF` estimate on the physical Teletype during the run. This verifies the Mac-assisted key display through the XZ. The send count does not measure deliveries. The exact estimate, post-relay expiry, response to loading another track and automatic Master Tempo detection were not verified in this run. Standalone key lookup remains open.

### 2026-12-18 · Stage 7 offline regression baseline

The [host suite and code review](one-way-review.md) used the unmodified firmware sources. Two simulated 32-bar runs each produced 128 TR1 and 32 TR2 pulses, with and without mixed traffic. The display test verified the recorded Bm estimate, expiry and timer wrap. Separate fault injection reproduced a delayed key after unload and a one-poll key after a failed receive submission. Both remain open. No physical timing measurement, flash or DJ network traffic occurred in this review. The [two-way Ethernet plan](bidirectional-ethernet.md) starts with offline USB tests.

## 2026-12-18 · Stage 8B bench image installed

The owner approved the Stage 8B install and reported Teletype in firmware update mode. The sole DFU device reported family 0x20, product 0x02 and bootloader 0x03. All 38 stock recovery checksums passed. The full pre-erase dump matched the Stage 7 readback byte for byte. Its HEX SHA-256 is `d301d8126546f2a7bda48d804535161cda4b7bfd4d4ccd39f25ebaa2f1e8cb74`.

The [approved bench image](stage-8b-bench.md) matched its build hash immediately before erase. dfu-programmer blank-checked the application and settings, programmed 0x7000 bytes with bootloader protection, and validated. The independent full readback matched all 516,096 non-bootloader bytes, including the erased persistent region. Its non-bootloader binary SHA-256 is `7290d1f7d6cd90f3f5db5b7dacd7bd4273dd8dd74bbad5d8f338b7f2ea5a3f24`. The bootloader still reported 0x03. Start succeeded and the DFU device disappeared from macOS. Logs and before/after dumps are in `build/stage8b/bench/`.

Cold boot and the isolated exchange are pending. No Ethernet frames were sent during installation.

### Stage 8B · Passive boot passed, OUT exchange blocked

The owner reported a cold boot in host mode with `TTDJ 8B P2 ID 23`, `-- OK HOST` and `ERR - 0`. With the Realtek attached, the OLED showed `FS OK RX PASSIVE`, `ERR - 0` and the expected adapter MAC. The owner confirmed the direct link lights. On the Mac, Thunderbolt Ethernet `en7` was active at 1 Gb/s with a link-local address. Wi-Fi remained the default route.

The local capture passed its passive window. The owner ran one offer on `en7` with nonce `dfd080e0`. The Mac captured no Stage 8B request and sent no reply. Teletype showed `RX TX ERR`. In this image that result establishes that the offer was accepted, the directed filter request succeeded, and the return to the broadcast filter completed. The result groups submission refusal and all terminal USB OUT failures. It does not identify the controller's transfer status, byte count, or whether any payload or ZLP appeared on USB. See `build/stage8b/bench/live-exchange.log`.

The run stopped at the first discrepancy. No retry, second exchange, or firmware change followed. Capture the exact OUT submission result or completion status, byte count and elapsed time before attempting another wire exchange.

### Stage 8B · OUT diagnostic installed

The owner approved the [diagnostic image](stage-8b-bench.md#transmit-diagnostic-image). The full pre-erase backup matched the first Stage 8B readback byte for byte. The candidate checksum matched and dfu-programmer erased, programmed 0x7200 bytes with bootloader protection, and validated successfully. Independent readback matched all 516,096 non-bootloader bytes and the erased persistent region. Non-bootloader binary SHA-256 is `abbdd72081f834e39fce69dc12583323b220363416dca26de73bd2c5758e2f25`. Bootloader version remained 0x03. Start succeeded and Teletype left DFU. Evidence is under `build/stage8b-diag/bench/`. No bench traffic was sent during the install.

### Stage 8B · Diagnostic confirmed the bulk OUT deadline

The diagnostic image cold-booted cleanly and showed `FS OK RX PASSIVE`, `ERR - 0` and the same Realtek MAC. The single diagnostic offer on `en7` carried nonce `6c40492b`. Teletype showed `Q2 C5 USB7` and `B64 MS501`. The Mac capture passed its passive window and then stopped without receiving a request or injecting a reply. See `build/stage8b-diag/bench/live-exchange.log`.

ASF accepted the 64-byte OUT job and aborted it at the 500 ms SOF deadline, observed as 501 ms on the board clock. The pinned driver adds the scheduled length when it starts DMA, so the 64-byte callback count does not establish payload delivery or ZLP activity. The next discriminating evidence is a USB trace, or one diagnostic reporting the last OUT progress event before abort: DMA completion, data-bank drain, ZLP queue, or ZLP-bank drain. The run stopped at the timeout.

### Stage 8B · OUT progress trace installed

All 38 stock recovery checksums passed. One AT32UC3B DFU device was visible, and its full pre-erase read matched the installed Stage 8B diagnostic readback byte for byte. The [trace image](stage-8b-bench.md#out-progress-trace) matched SHA-256 `02c31f458023494e7af9f15bf4fb12d83435f220cd02928dd604d3459b2537b9` at installation. dfu-programmer erased and blank-checked the application and settings, programmed 0x7400 bytes including padding with bootloader protection, and validated the write.

The independent readback matched all 516,096 non-bootloader bytes, including the blank persistent region. Binary SHA-256 excluding the bootloader was `ee74c495e9fdc0d73cafbb43bdbc4c1b42739c2db6ecbbfe8b8728cf71710197`. The bootloader reported 0x03 before and after programming. Start succeeded and macOS showed zero DFU devices two seconds later. Evidence is in `build/stage8b-trace/bench/`. Cold boot and the trace exchange await bench observation.

### Stage 8B · One OUT bank still busy at timeout

The owner confirmed passive reception and link lights, then reported `ERR - 0 K1F0N0W1R1` (final R reading uncertain), `Q2 C5 USB7 BANK`, and `B64 MS501 D0 L0`. The patched driver processed the DMA completion, enabled the bank interrupt and still saw one busy bank at abort. DMA was disabled with zero bytes remaining. The OUT pipe was unfrozen. The driver had yet to arm the terminating ZLP. The NAK bit was clear at sampling time. USB handshakes remain unobserved.

The latest Mac log was timestamped 09:43:47 in `build/stage8b-diag/bench/live-exchange.log`. It records a quiet window, one offer and no matching request. The offer matched the earlier nonce `6c40492b`. The trace directory has a preview with nonce `fb00db3c` and no separate exchange log. The board accepts any matching offer with a nonzero nonce and does not display it, so the association is inferred.

The pinned ASF `uhd.h` warns that an indefinitely pending bulk transfer can starve a later one. ECM rearms idle IN before processing the offer. A bench-only comparison that defers that rearm for a bounded interval after a verified offer could test arbitration. It must restore reception on every exit. Clock behavior with concurrent traffic remains a separate acceptance check.

### Stage 8B · Deferred IN comparison installed

The owner approved the [GAP experiment](stage-8b-bench.md#deferred-in-comparison). All 38 stock recovery checksums passed. The sole DFU target's full pre-erase backup matched the installed trace readback. The GAP image matched SHA-256 `9390c52d26ba0295d772dcef2bb05eea21132f9874fae4d8e081f3cbcbc768ca` immediately before erase. dfu-programmer blank-checked the application and settings, programmed 0x7600 bytes with bootloader protection, and validated successfully.

The independent full readback matched all 516,096 non-bootloader bytes, including the GAP identifier and erased persistent region. Binary SHA-256 excluding the bootloader was `c67a1be4392689bb7f62768ac29d9af1fcc8191aa40aa27781583ad3da0db41a`. The bootloader reported 0x03 before and after the write. Start succeeded and macOS showed zero DFU devices two seconds later. Evidence is in `build/stage8b-gap/bench/`. Cold boot and the isolated exchange are pending.

### Stage 8B · Mac captured the first Teletype Ethernet request

The owner confirmed the GAP cold boot, passive RX and link lights. Thunderbolt Ethernet `en7` was active at 1 Gb/s. The passive capture window passed. After one 60-byte broadcast offer, the Mac captured exactly one 64-byte request from the adapter to the dock and injected one 65-byte directed reply. All three logged frames matched `build/stage8b-gap/bench/live-frames.bin` byte for byte, including nonce `80a55687`. The capture log is `build/stage8b-gap/bench/live-exchange.log`.

The owner reported the following OLED readings from the same run.

```text
FS OK RX RX1 OK
ERR - 0
Q2 C3 USB0 DRAIN
B64 MS0
OUT2/64 0ms DONE
```

**First isolated round trip passed.** The 64-byte OUT completed successfully before the firmware decided to rearm IN. Both events fell in the same observed millisecond tick as submission. These counters do not measure round-trip latency. `RX1 OK` confirms that Teletype accepted the matching directed reply and successfully restored the broadcast filter.

The contrast with the earlier `BANK` timeout supports the USB scheduling hypothesis. This run deferred the next read. Sustained concurrent traffic, trigger timing under mixed traffic and recovery from a physical disconnect during the exchange remain unverified.

### Stage 8B · R1 Ethernet diagnostics installed

The owner approved one [R1 installation](stage-8b-bench.md#r1-ethernet-diagnostics). All 38 stock recovery checksums and 24 R1 artifact checksums passed. The sole DFU target reported family `0x20`, product `0x02` and bootloader `0x03`. The fresh pre-erase backup matched the previous GAP readback byte for byte. The R1 application HEX matched SHA-256 `55aa3a624e4a0c8e2a25e88c5672690c71d7eddfc2ad7e738334acb407d85442` before erase and again before programming.

dfu-programmer erased and blank-checked the application and settings, wrote `0x7A00` bytes including page padding with bootloader protection and validated the image. Independent readback matched all 516,096 non-bootloader bytes including the R1 identifier and blank persistent region. The binary SHA-256 over this range was `c76d07d3f58a0aabecfd05d5915a0221f7e2a133de3488d8af5dc793e59dc2c8`. The bootloader still reported `0x03`. Start returned 0 and macOS showed zero DFU targets two seconds later. Evidence is in `build/stage8b-report/bench/`. No Ethernet exchange was run. Cold boot and the first R1 report remain unverified.

### Stage 8B · R1 cold boot

The owner confirmed the R1 host screen after cold boot with the USB port empty and reported that `ERR VBUS 1` remains intermittent across boots. Startup timing is a possible explanation. The firmware records a USB controller event with a fixed code of 1. No voltage or timing measurement establishes the cause. The first R1 Ethernet report remains pending.

### Stage 8B · First R1 Ethernet report passed

The owner ran the R1 helper on the isolated Mac dock. The passive window passed. The saved log contains one 60-byte offer, one captured 64-byte request, one 65-byte reply, one 60-byte poll and one captured 64-byte report. The first three frames matched the prepared manifest byte for byte. The poll and report headers matched the original offer and request with opcodes 4 and 5. All five carried nonce `59ce6753`.

Independent decoding of the report payload agreed with the Mac helper.

```text
TTDJ 8B R1 P2 FS RX1 OK  IN1/64 OUT2/64
Q2 C3 USB0 DRAIN  B64 MS0  rearm 0ms DONE
RX 31  TX 1  DROP 0  TR1 0  TR2 0
```

The Mac received two separate transmissions from Teletype on one USB connection. The snapshot covers the original request and excludes the diagnostic poll and report. The board recorded 31 complete frames, zero assembly drops and no trigger starts for P2. This run did not inject beats or measure physical pulse timing. Both zero intervals refer to board ticks. The owner confirmed `RX1 OK`, `ERR - 0` and `DRAIN` on the OLED after the report, consistent with the Mac capture.

Evidence is under `build/stage8b-report/bench.bdvIIPo6/` in `frames.bin`, `exchange.log` and the extracted `report.bin`. Log SHA-256 is `0386a90cd7631fbb10f6c8da096ac25f07ab06fd66101b418bc798f7d62b019d`.

### Stage 8B · First mixed beat run incomplete

After a USB replug the owner confirmed P2, passive RX and a clear error line. For nonce `3e9f9ca6`, `build/stage8b-report/bench.pXlkMuKE/mixed.log` records one P2 beat send. The companion `exchange.log` records the passive window and a single offer. Neither log has a terminal result. No bench process remained when checked. The owner reported `FS OK RX NO REPL`, consistent with the five-second reply deadline. The Mac log has no recorded request capture, reply or report poll. The reason the logs ended is unknown.

The reported `FileExistsError` occurred at exclusive log creation, before that invocation could transmit. The original evidence was retained. The runner now explains this guard and records handled interruptions. The two-bar trigger counts remain unverified. No automatic retry or firmware change was made.

### Stage 8B · R1 report recovered after the interrupted run

With the adapter still connected, the owner ran one authorized `--poll-only` read. The Mac sent one 60-byte poll and captured one matching 64-byte report for nonce `3e9f9ca6`. The poll matched the original offer except for opcode 4. The reply header matched the expected request header except for opcode 5. Independent decoding agreed with the helper.

```text
TTDJ 8B R1 P2 FS NO REPLY  IN1/64 OUT2/64
Q2 C3 USB0 DRAIN  B64 MS0  rearm 0ms DONE
RX 74  TX 1  DROP 0  TR1 0  TR2 0
```

The original USB OUT completed successfully. Delivery of that request to the Mac remains unconfirmed. Teletype reached the five-second deadline without accepting a matching reply and restored broadcast reception. The later report reached the Mac. The counters are cumulative through the poll, excluding the poll itself. They show zero frame assembly drops and zero P2 trigger starts. The only logged beat send preceded the offer. Its delivery is unknown, so this run cannot establish whether deferring IN affects beats.

The original logs and manifest were unchanged. The same directory holds `recovery.log` (SHA-256 `04784d3ed8938b4e19d9a798c63d3257cb69e1e75880d4dea65db2ac72a93f58`) and `recovered-report.bin`. No beats, offer or directed Mac reply were resent. This session's diagnostic read is consumed.

### Stage 8B · Two bars with R1 Ethernet traffic passed

The owner authorized one retry and confirmed P2, passive RX and zero errors after a USB replug. The same R1 firmware and mixed runner ran from Mac Terminal with fresh nonce `d2b3fd07`. The prior recovery report showed zero P2 trigger starts and zero assembly drops. The Mac sent positions 1–4 twice at a nominal 120 BPM. The fourth beat was dispatched between the Mac runner's offer notification and its receipt of the request log line. This ordering describes host events only.

```text
TTDJ 8B R1 P2 FS RX1 OK  IN1/64 OUT2/64
Q2 C3 USB0 DRAIN  B64 MS0  rearm 0ms DONE
RX 103  TX 1  DROP 0  TR1 8  TR2 2
```

The Mac captured one request and one report. Independent checks matched the offer, request and reply to the saved manifest, verified the poll and report headers and nonce, and decoded the counters from the 64-byte report. The board accepted the reply and recorded the expected TR1 +8 and TR2 +2 with zero assembly drops. The RX count is cumulative. The original request completed with USB status 0.

Evidence is in `build/stage8b-report/bench.QXQlatnA/` including `mixed.log`, `exchange.log`, `terminal.log`, `frames.bin` and the extracted `report.bin`. This run leaves physical pulse timing, sustained concurrent USB scheduling and a disconnect during an exchange unverified. The cause of the earlier interruption remains unknown.

### Stage 8B · USB reconnect while waiting for a reply passed

The first helper exited before arming. On the following attempt the owner unplugged during the countdown and the dock link check stopped the run. Neither log contains a sent offer. After replug and confirmation of passive RX, the owner authorized the [timed disconnect check](stage-8b-bench.md#disconnect-while-a-reply-is-pending) with fresh nonce `d2e5e4dd`.

The passive window passed. The Mac sent one 60-byte offer and captured the exact 64-byte request 0.003 seconds later. The helper withheld the directed reply and sent no beats or diagnostic poll. The dock reported link loss 1.461 seconds after the offer, within the five-second reply deadline. Both frames matched the saved manifest byte for byte.

The owner reported `ERR UNPLUG 1` and then a return to `PASSIVE` after USB reconnection. macOS showed the same dock MAC on `en7` and an active 1000baseT full-duplex link. This verifies return to passive mode after disconnect during the reply wait. The board had already transmitted its request. No post-reconnect exchange was sent. Physical interruption during USB OUT, sustained concurrent transfers and physical trigger timing remain unmeasured.

Evidence is under `build/stage8b-report/bench.sPZz0RnR/`. The matching `exchange.log` and `terminal.log` have SHA-256 `15fa54b05f97f7f727b36949b63bfd03336cbac98b68ecac9d70c7e6166927fd`.

### Stage 8B · Physical trigger jitter at 120 and 127 BPM

The owner authorized an eight-beat level check and two 32-bar takes on the isolated Mac dock. R1 remained installed. The Mac sent synthetic P2 UDP beats over `en7` with no bench offer, so these are passive receive measurements. The owner patched TR1 and TR2 through Quadratt A and B in UNI at about a tenth of their travel to the rear Apollo 8 line inputs 1 and 2. Monitoring was muted. The [recorder](../tools/trigger-capture.c) selected only the first two hardware inputs on Universal Audio Thunderbolt at the existing 44,100 Hz. All three captures had continuous sample positions. The level take produced eight TR1 and two TR2 pulses with peaks of −19.5 and −31.4 dBFS.

Both longer takes produced all 128 TR1 and 32 TR2 pulses. The recorded downbeat edges on TR1 and TR2 coincided to within one sample (0.023 ms). Across both channels and tempos the measured pulse widths were 9.00–10.00 ms. The 1 ms timer releases each gate on its tenth tick after the start, which can occur between ticks.

Each row below summarizes **127 TR1 intervals**. Errors are absolute differences between successive recorded rising-edge intervals and the specified reference interval, in milliseconds. The Mac reference uses successive timestamps immediately before the UDP send calls. Its spacing includes host scheduling variation.

| BPM | Reference | Median | 95th percentile | Maximum | Intervals over 1 ms |
| ---: | --- | ---: | ---: | ---: | ---: |
| 120 | Nominal 500 ms | 0.045 | 0.794 | 6.576 | 1 |
| 120 | Mac dispatch | 0.044 | 0.789 | 6.587 | 1 |
| 127 | Nominal 472.441 ms | 0.053 | 5.189 | 26.765 | 18 |
| 127 | Mac dispatch | 0.051 | 5.190 | 6.404 | 18 |

At 120 BPM the interval ending on beat 18 was 506.576 ms. At 127 BPM the interval ending on beat 32 was 499.206 ms and the next was 445.828 ms. The corresponding Mac dispatch intervals were 493.477 and 451.406 ms. The sender accounts for about 21 ms of that excursion. Nine pairs of long and short intervals exceeded 1 ms at 127 BPM. The largest difference from Mac spacing occurred on beat 76. Subtracting Mac intervals still includes the OS network path, adapter, USB scheduling, firmware and clock differences. Neither absolute latency nor alignment to XZ audio was measured.

The [analyzer](../tools/trigger-analyze.py) used the first sample crossing 45% of each channel's positive peak. At 35% and 55% the counts stayed the same and the rising edges moved by at most one sample. A separate check on five-sample differences found the same rising and falling edge counts within two samples of the threshold detector. A single-sample difference also detected ringing around the opposite edges and was unsuitable for counting pulses.

Local evidence is under `build/jitter/`. Each of `level`, `120` and `127` contains the stereo interleaved float32 recording `tr.f32`, [sender](../tools/trigger-run.py) timestamps `send.csv` and detected `edges.csv`. The interactive `report.html` compares captured and dispatched intervals. Reproduce the statistics offline with `python3 tools/trigger-analyze.py build/jitter/120 build/jitter/127` using NumPy. No firmware or routing change was made by the measurement tools.

### Stage 8B · H1 OLED hold installed

H1 is the R1 comparison image built with `--bench-hold` on the test and build commands. After the first passive RX screen, [refresh](../src/diagnostic.c) returns before formatting or drawing any rows while the selected player and healthy passive state remain unchanged. The static screen says `OLED HOLD`. A player change, error or departure from passive mode allows a redraw. The ADC, key expiry, USB snapshot, Ethernet polling, pulse timer and beat parser keep running. This comparison removes the periodic rendering and screen transfer together.

R1 and H1 passed the host suite. The H1 display test observed no further row writes for 700 simulated passive refreshes and checked player selection and VBUS error display. The pinned build passed the Stage 8 bench checker and independent ELF audit. H1 uses 30,974 application bytes (+172 over R1) and 10,652 static RAM/alignment bytes (unchanged). Application data starts at `0x80002000` and ends at `0x80009963`, with no startup or persistent records. Image SHA-256 is `50912f30c236607f2515b21ccf1aa7e1875d278dc7285327dd1e85b1eea472ca`.

The owner authorized one install and comparison. The 38 stock recovery checksums and original jitter manifest passed. The sole DFU target's fresh backup matched the R1 readback byte for byte. The protected H1 flash validated after a blank check and 0x7A00 bytes of programming with padding. The independent readback matched all 516,096 non-bootloader bytes including blank settings. Their SHA-256 is `344e1c888f8e54e01d684ca56885e5ecaee8b92a5be23119f35d8869cce2e02e`. Bootloader version remained 0x03. Start succeeded and Teletype left DFU. Evidence is in `build/stage8b-hold/` and its `bench/` directory.

### Stage 8B · OLED hold comparison

The owner confirmed H1 HOST with zero errors after a cold boot, then P2, full-speed passive RX and the static `OLED HOLD` screen with the Realtek attached. The comparison used the same isolated Mac sender, Quadratt settings, muted Apollo inputs 1 and 2 and 44.1 kHz capture as [R1](#stage-8b--physical-trigger-jitter-at-120-and-127-bpm). The eight-beat level check yielded eight TR1 and two TR2 pulses with peaks of −19.40 and −31.03 dBFS.

Both H1 takes captured all 128 beats and 32 downbeats. TR2 rose on the same sample as TR1 on 63 of 64 downbeats and one sample later on the other (0.023 ms). Widths across both channels ranged from 8.98 to 10.00 ms. Varying the threshold from 35% to 55% moved rising edges by at most one sample. The five-sample difference check agreed on edge counts within two samples of the threshold crossings.

Each row includes all 127 TR1 intervals. Values are absolute interval errors in milliseconds. Mac dispatch uses the measured spacing of calls on the sender.

| BPM | Reference | R1 p95 | H1 p95 | H1 median | H1 maximum | Over 1 ms, R1 → H1 |
| ---: | --- | ---: | ---: | ---: | ---: | ---: |
| 120 | Nominal | 0.794 | 0.227 | 0.068 | 4.354 | 1 → 1 |
| 120 | Mac dispatch | 0.789 | 0.217 | 0.066 | 4.352 | 1 → 1 |
| 127 | Nominal | 5.189 | 0.461 | 0.037 | 0.899 | 18 → 0 |
| 127 | Mac dispatch | 5.190 | 0.291 | 0.037 | 0.899 | 18 → 0 |

At 127 BPM the nine long–short pairs disappeared and p95 against Mac spacing fell 94%. At 120 BPM the median error against nominal rose slightly from 0.045 to 0.068 ms. The first interval was 495.646 ms against 499.998 ms on the Mac. That outlier remains unexplained and is included above.

These results implicate periodic screen work in the recurring jitter. H1 suppresses formatting and display transfer together. One passive take per tempo and build cannot separate their costs or establish timing during active TX, absolute latency or alignment to XZ audio. H1 remains installed.

Local H1 recordings, timestamps and edges are under `build/jitter/hold/{level,120,127}/`. The same directory contains `summary.txt`, `cross-check.txt`, `comparison.csv`, the interactive `comparison.html` and `SHA256SUMS`. From the repository root, `python3 build/jitter/hold/compare.py` regenerates the comparison offline from the four takes and the original report template.

### Stage 8B · Trigger timing during one exchange

H1 remained installed. The owner confirmed P2, passive RX and clear errors on the isolated Mac link, with the same muted Quadratt and Apollo 1–2 setup. An eight-beat level check captured 8 TR1 and 2 TR2 pulses. Each authorized 32-bar take used a fresh [R1 preview](stage-8b-bench.md#isolated-r1-check) and the [trigger sender](../tools/trigger-run.py) with `--take 120` or `--take 127`, `--exchange PREPARED_DIRECTORY` and `--run`. USB was reconnected between takes. Each exchange used one offer, one board request, one Mac reply, one poll and one board report. Both returned `RX1 OK`, `Q2 C3 USB0`, 64 bytes and zero reported assembly drops.

Each continuous 44.1 kHz recording had exactly 128 TR1 and 32 TR2 pulses. TR2 rose on the same sample as TR1 on all 64 downbeats. Widths ranged from 8.98 to 9.98 ms. The threshold sweep moved rises by at most one sample. A five-sample difference check confirmed all rise and fall counts within two samples.

The table compares absolute interval error against the corresponding Mac dispatch spacing, using all 127 beat intervals and 31 bar intervals per take. Times are milliseconds.

| BPM | Output | Passive H1 p95 | Exchange p95 | Exchange maximum | Over 1 ms during take |
| ---: | --- | ---: | ---: | ---: | ---: |
| 120 | TR1 | 0.217 | 0.793 | 6.676 | 1 |
| 120 | TR2 | 0.219 | 3.186 | 6.608 | 3 |
| 127 | TR1 | 0.291 | 3.847 | 6.392 | 21 |
| 127 | TR2 | 0.357 | 3.916 | 6.359 | 5 |

The sender dispatched beat 4 between the helper’s offer and request notifications in both takes. The interval ending there differed from Mac spacing by −0.006 ms at 120 BPM and +0.278 ms at 127 BPM. The first interval spanning the report ended on beat 15 at 120 BPM (−0.137 ms) and beat 16 at 127 BPM (−0.016 ms). These notifications timestamp when the sender read helper output. They cannot prove overlap on the USB bus. The cumulative TR1/TR2 snapshots advanced from 286/72 to 415/104, consistent with 114 beats remaining in the first take and 15 before the second poll.

The largest TR1 errors ended on beats 89 and 106, well after the respective exchanges. At 127 BPM the Mac sender also varied, with 14 intervals more than 1 ms off target. Against nominal tempo the TR1 p95 was 0.794 ms at 120 BPM and 3.985 ms at 127 BPM.

The owner saw the OLED updating. [H1](../src/diagnostic.c) holds the screen only while `PASSIVE`. The offer exits that state and 100 ms redraws resume for the rest of the take. This comparison confounds display work and Ethernet activity. A follow-up needs the same display behavior throughout both conditions and repeated exchanges including timeouts.

Local recordings, send logs, helper notifications, analyses and interactive `comparison.html` are in `build/jitter/mixed/`. The matching `build/stage8b-report/` directories are `bench.7giMH8Zh` (120) and `bench.mOMfnD7u` (127). Keep the original take directories intact. The sender creates each take directory exclusively.

### Stage 8B · I1 incremental OLED build

Stock Teletype's [screen handler](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/module/main.c#L516-L536) checks a bit per text line. I1 compares all eight line strings on the existing 100 ms schedule. The main loop services USB and the bench state machine before doing at most one display task. It either renders one changed line into the existing pixel buffer or sends one 128 × 1 scanline through the pinned [screen driver](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/screen.c#L329-L375). Each data transfer covers one eighth of the previous pixel count. A change during transfer queues the line again. All other variants keep their existing behavior.

Use `--bench-slice` on the test and build commands with a fresh [pinned export](stage-8a-ethernet.md#reproduce-and-audit). The pre-edit H1 baseline and I1 host suites each passed 38 checks and three Python tests. The I1 display test also passed with address and undefined behavior sanitizers. It checked 72 poll cycles for the initial screen, zero extra transfers for unchanged text, updates during a transfer, key expiry, error recovery and live beat display. The existing mixed clock replays and USB fault tests passed.

The Stage 8 bench checker and independent ELF audit agreed on 30,918 application bytes (−56 vs H1), 10,828 static RAM and alignment bytes (+176), 79,280 heap capacity and 8,192 reserved stack. The image starts at `0x80002000`, ends at `0x80009963` and contains no data in the startup or settings reservations. SHA-256 of `build/stage8b-slice/ttdj-stage8b-app.hex` is `d35a4392058d711debe12a40d1a5ca5474275338e2aace4dadc68a89c87b3fa4`.

### Stage 8B · I1 installed

The owner approved one install and four comparison takes after a level check. All 38 stock recovery checksums passed. The archived H1 image and readback matched their manifest. The four H1 source paths changed for I1 were `src/diagnostic.c`, `tests/display.c`, `tools/build.sh` and `tools/test.sh`. The sole DFU target reported family 0x20, product 0x02 and bootloader version 0x03. The new backup matched the saved H1 readback byte for byte, including blank settings.

The protected erase, blank check and flash succeeded with 0x7A00 bytes programmed including padding. Independent readback matched all 516,096 non-bootloader bytes, including blank persistent storage. SHA-256 for those bytes is `902138ca751801a8d949446aab1966c3a803dba5d0e1930b92d70194fa4588f9`. Bootloader version stayed at 0x03. Start returned 0 and the device left DFU. Evidence is under `build/stage8b-slice/bench/`.

### Stage 8B · I1 trigger timing

The owner confirmed a readable blinking I1 display with zero errors on cold boot and then in P2 passive RX. The counts updated cleanly during the exchange. No manual refresh was needed. The isolated Mac link, Quadratt levels, muted Apollo inputs 1 and 2, 44.1 kHz sample rate and P2 sender matched the earlier tests. The level check captured eight beats and two downbeats at −19.41 and −31.05 dBFS.

All four 32-bar takes recorded 128 TR1 and 32 TR2 pulses each. Across 128 downbeats, 125 rose on the same sample as TR1 and three rose one sample later (0.023 ms). Pulse widths spanned 8.98–10.00 ms. Moving the detector threshold between 35% and 55% moved rises by at most one sample. Five-sample differences independently confirmed every rise and fall within two samples.

Each row includes all 127 TR1 intervals and 31 TR2 intervals. The 95th percentiles below are absolute errors in milliseconds. Start and return refer to the Mac timestamps bracketing each `sendto` call. The previous column uses R1 for the passive live screen and H1 for the exchange, when H1 resumed full redraws.

| Mode | BPM | Previous TR1 vs start | I1 TR1 vs start | I1 TR1 vs return | I1 TR1 vs nominal | I1 TR2 vs start |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Passive | 120 | 0.789 | 0.201 | 0.191 | 0.204 | 0.212 |
| Passive | 127 | 5.190 | 0.222 | 0.185 | 0.670 | 0.212 |
| One exchange | 120 | 0.793 | 1.976 | 0.857 | 4.014 | 1.760 |
| One exchange | 127 | 3.847 | 0.438 | 0.243 | 3.255 | 0.442 |

In passive RX, every TR1 interval was within 0.70 ms of Mac send-start spacing. The earlier H1 held-screen p95 values were 0.217 and 0.291 ms. The largest deviation from nominal at 127 BPM was +8.761 ms on beat 106, when Mac dispatch spacing was +8.590 ms long.

The board accepted both replies and reported `Q2 C3 USB0`, 64 bytes and zero drops. The cumulative TR1/TR2 snapshots were 278/70 and 407/102. Beat four followed the offer notification and preceded the request notification both times. Its interval differed from send-start spacing by +1.070 ms at 120 BPM and +0.126 ms at 127 BPM. The intervals spanning the diagnostic reports differed by +0.069 and +0.372 ms. Helper notification times do not establish precise USB overlap.

The 120 BPM exchange take had 16 TR1 intervals more than 1 ms from send-start spacing. Mac send calls lasted over 1 ms on 28 beats, reaching 4.464 ms. The worst interval error (−4.033 ms at beat 112) immediately followed the longest call. The 127 BPM exchange take had three such intervals, including a first interval 2.981 ms short before the offer. An independent timestamp on the wire would help separate sender, adapter and firmware timing. There was one exchange per take, with no induced timeouts or sustained TX load.

The [sender](../tools/trigger-run.py) accepts `--series slice` to keep these recordings separate. Local evidence is in `build/jitter/slice/`, with passive takes in `120/` and `127/`, exchange takes under `mixed/`, and an interactive `comparison.html` plus `comparison.csv`. The matching exchange directories are `build/stage8b-report/bench.RQEhTVPC` and `build/stage8b-report/bench.kXfYdS6x`. From the repository root, `python3 -B build/jitter/slice/compare.py` regenerates the report offline using the earlier recordings and H1 chart template. I1 remains installed.

### Stage 8B · Deck 2 audio alignment

The owner selected the electrical TR1 measurement. I1 stayed installed and received beats directly from the XZ LINK (EXTENSION) port. The owner checked both grids in rekordbox, exported the WAVs and played them on standalone deck 2 at native tempo. Each file contains 160 bars of identical left and right clicks, with a louder beat one, starting at 1.000 s. The first click of each beat is within half a sample of its target in the file.

TR1 ran through Quadratt A to Apollo LINE 1. XZ MASTER L/R went to LINE 3/4. The [recorder](../tools/trigger-capture.c) used `--capture-1-3` to acquire only inputs 1 and 3 on the same 44.1 kHz clock. The original `--capture` still selects 1 and 2. Monitoring was muted. No playback, timing compensation, Mac beat sender or bench exchange was used by the measurement software.

After an eight-second level check, each tempo had a continuous 70-second capture. The analysis used the first 32 complete bars starting with a reference accent at least 0.6 seconds into the recording. Each click had exactly one TR1 rise between the neighboring beat midpoints. Offset in milliseconds is (TR1 sample − XZ sample) / 44.1. Negative offsets are early. Deviations are absolute distances from each take’s median offset.

| BPM | Pairs | Median offset | Earliest to latest | p95 deviation | Worst deviation | First to last 8-bar median |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 120 | 128 | −15.66 ms | −16.42 to −5.99 ms | 0.72 ms | 9.67 ms | −15.67 → −15.61 ms |
| 127 | 128 | −13.75 ms | −21.50 to −6.62 ms | 6.29 ms | 7.74 ms | −12.17 → −16.33 ms |

At 120 BPM, only beats 3 and 123 departed from the median by more than 1 ms. They were about 60 s apart. At 127 BPM, the XZ click intervals were 472.40–472.45 ms. TR1 intervals fell into two groups, 96 at 468.57–470.48 ms and 31 at 478.55–480.54 ms. The lead repeatedly grew and shrank. A constant delay cannot remove the variation. The recordings provide no Ethernet arrival timestamps and cannot locate the cause within the XZ, adapter or firmware. The audible onset of a modular voice remains unmeasured.

TR1 used a 45% positive peak crossing. XZ clicks used a 16% absolute peak crossing. Scaling both thresholds by 0.8 and 1.2 changed offsets by at most two samples. Using the TR1 slope and a local 20% click onset also agreed within two samples. The loudest point of the click occurred about 0.9 ms after onset. The reported offsets use onset throughout.

Local evidence under `build/alignment/` includes the WAVs, input recordings, per-beat CSVs, analyzer, independent checks and interactive `alignment.html`. Its delay slider is an offline preview only. No trigger settings changed.

### Stage 8B · Deck 2 beat packets timed directly

The owner connected XZ LINK (EXTENSION) directly to the Mac dock, left Teletype off the link and quit rekordbox to release UDP 50001. Deck 2 played the same USB click tracks at native speed with sync off. The [listener](../tools/beat-arrivals.py) opened a receive-only UDP socket. It made no player announcement, query or synthetic beat transmission. There was no Apollo capture in these runs.

The Mac delivered P2 broadcasts on both en7 and en15 despite the socket binding. The first two attempts stopped with zero and one saved beat respectively. The final listener checks the receive interface of every datagram and ignores copies outside en7. It recorded 128 consecutive P2 beats per tempo starting on beat 1, with one source per take. It ignored 129 other-interface P2 datagrams during the 127 BPM run and 130 at 120 BPM, including any before the first downbeat. Use the kernel receive time, not the later Python read time, for the spacing comparison.

Each row compares the packet's [next-beat delay](https://djl-analysis.deepsymmetry.org/djl-analysis/beats.html) at payload offset `0x24` with the interval from that packet to its successor. Each take supplies 127 such intervals. The final packet has no measured successor.

| BPM | Announced delay × count | Mac interval range | Largest difference from announcement |
| ---: | --- | ---: | ---: |
| 127 | 470 ms × 97, 480 ms × 30 | 468.558–480.586 ms | 1.442 ms |
| 120 | 500 ms × 125, 510 ms × 1, 490 ms × 1 | 490.346–509.401 ms | 1.085 ms |

All 254 measured intervals matched the preceding packet's prediction within 1.5 ms. At 120 BPM, packets 102 and 103 announced 510 and 490 ms and the Mac observed 509.401 and 490.346 ms. Both packets reported 120.00 BPM. At 127 BPM, the medians for the short and long groups were 470.174 and 480.289 ms. In the [separate TR1 recording](#stage-8b--deck-2-audio-alignment) they were 470.159 and 480.340 ms, while XZ master audio intervals measured 472.404–472.449 ms. The 10 ms pattern was already present in what the XZ announced. These separate takes cannot quantify additional USB latency or relate packet arrival to individual audio clicks.

The speed field was exactly `0x100000` on all 256 beats. For the 127 BPM track, the base field was 126.98 on 52 beats, 127.03 on 72 and 126.94 on four. At 120 BPM it was 120.00 on 120 beats and 119.96 and 120.04 on four each. Each of the three base values at 127 BPM occurred with both 470 and 480 ms predictions. The observed OLED variation follows the base BPM data. There is no need to infer pitch-fader movement from it.

Local evidence is under `build/arrivals/`. The complete takes are `127-c.csv` and `120.csv`, with the initial partial attempts preserved separately. Each CSV includes the 96-byte beat payload, kernel timestamp, monotonic read timestamp and decoded fields. Run `check.py` and `predictions.py` in that directory with a complete CSV path to analyze it offline. The interactive `comparison.html` juxtaposes the Mac interval series and the earlier Apollo takes. To collect a future authorized take, run `python3 -B tools/beat-arrivals.py` to check the binding, then add `--take 127 --output NEW_FILE.csv` during steady playback. The listener also accepts 120 BPM and refuses to overwrite an existing take.

### Stage 8B · Clock replay captures

The XZ played standalone rekordbox USB click tracks with sync off. The [passive listener](../tools/beat-arrivals.py) saved only deck beat messages arriving at the Mac dock on en7. It excluded other-interface copies before counting events. The listener sent no packets. Teletype was outside the Ethernet path. No audio was recorded. Player actions were reported by the owner. Timestamps refer to datagrams received at the Mac.

| Capture | Observations |
| --- | --- |
| Tempo sweep | 129 P2 packets in 63.297 s. The 120 BPM file reached 127.20 at +6% and returned to 120. Two intervals of 944.651 and 944.735 ms skipped one position each near the top. The recording alone cannot locate the loss. |
| Pause, resume and hot cue | 25 P2 packets with a 3.078 s gap after event 12. The owner confirmed recalling a hot cue. The position sequence stayed in order, so there is no reliable event label for the exact cue press. |
| 4-beat loop | 46 packets. Four identical beat-one pairs separated by 2.797–3.207 ms recurred at roughly two-second intervals. Use `loop4_retry.csv`. The operator flagged the first attempt as a misstep and it is excluded from the replay. |
| 8-beat loop | 51 packets. Three identical beat-one pairs separated by 2.842–3.049 ms recurred at roughly four-second intervals. Reads 34 and 35 came out of kernel timestamp order. The replay sorts by timestamp and preserves their original indices. |
| Two decks | 79 P1 packets near 120 BPM and 84 P2 packets near 127 BPM. The streams overlapped for 33.601 s. Both position sequences remained in order. Fifteen P1 arrivals were within 50 ms of P2, including a pair 106 μs apart. |
| Five minutes at 127 BPM | 636 packets and 635 successive intervals, with no skipped or repeated positions. Intervals spanned 468.446–481.163 ms. Speed remained at unity. |

**Clock cross-check.** The steady take spans 300.030007 s by kernel timestamps and 299.999274 s by monotonic application reads. The 635 advertised delays sum to 300.001 s. The difference between Mac time references grew mainly after minute three. It would be misleading to assign 30 ms of drift to the deck. The advertised delays were usually 470 or 480 ms, with 27 exceptions including 469, 471, 475 and 479 ms. Avoid hard-coding 10 ms quantization.

The replay under `build/scenarios/replay.csv` contains 1,050 events in six takes. Each starts at its own time zero. All original UDP payloads passed [the firmware decoder](../src/frame.c) on the host with synthetic Ethernet, IP and UDP headers, matching the captured deck, position and effective BPM. No events were synthesized to fill gaps and no close pairs were removed. The original per-take CSVs preserve both clocks. `scenarios.html` plots timing and reported tempo. `TeletypeDJ-clock-captures.zip` packages the evidence for offline use.

The [capture tool](../tools/beat-arrivals.py) retains the strict `--take` mode. Its separate `--scenario` mode accepts `sweep`, `transport`, `loop4`, `loop8`, `dual` and `steady` with a fresh `--output NAME.csv`. Scenario mode tolerates silence and position changes. Only the dual mode takes P1 as well as P2. A sibling `NAME.done` ends a take. The steady mode ends at the first packet at least 300 kernel seconds from the first received beat. The historical listener from the earlier 32-bar tests is archived under `build/scenarios/beat-arrivals-before.py`.

## Deck Monitor and local Master Tempo

On 2026-12-19 the owner reported that the XDJ-XZ setup followed both decks, survived signal interruption and remained running over extended use. The Mac relay supplied the beat master, transport and analyzed USB track keys. The XZ sent 292-byte status packets in both the wired and rekordbox Link Export tests. Controlled pitch-lock changes left the settings block unchanged. Three separate USB preset replies were identical with the P1 light on, off and on again.

With both decks paused, a remote preset command addressed to P1 switched both Master Tempo lights off, and a second switched both back on. The XZ rejected the command during playback, including when just P2 was looping. Deck Monitor keeps independent local MT settings instead. It sends no deck commands.

The manual MT image passed DFU validation and an independent comparison of all 516,096 readable bytes. The bootloader version stayed at 0x03. The owner reported the new build worked well. Application span was 31,916 bytes with 11,316 bytes of static RAM and alignment. In a separate offline replay of 48.847 seconds of recorded XZ traffic, 28 simulated MT presses left all 192 gate transitions unchanged. Electrical timing for this build remains unmeasured.

## 2026-12-21 · Offline Deck Monitor clock and VBUS

Native C and offline Chromium passed the selected-deck matrix, equal-rate bar handoffs, 10 BPM wrap and exact gate spacing, five-minute 127 BPM control, and simulated loss and recovery. The equal-rate test caught an extra bar of delay after LOCK when the clock waited for a beat-one report. The clock now aligns the bar from the confirmed beat positions at LOCK.

| Synthetic WIDE step | Target period reached from change | LOCK and first correct future TR2 from change |
| --- | ---: | ---: |
| 30 → 250 BPM | 240 ms | 960 ms |
| 250 → 30 BPM | 2,000 ms | 8,000 ms |

The prior grid ran until the second consistent observation. The first following edge landed on the new grid within the harness’s 1 ms resolution. TR1/TR2 stayed 10 ms high with a minimum 50 ms guard. The VBUS shims exercised the 199/200 ms boundary through timer wrap, warning persistence and ordinary USB enumeration. The CV checks cover the zero-initialized DAC model.

The AVR32 application audit passed. The tested diff, checksums, application image, standalone HTML and detailed traces are in `build/offline-steps-1-3.4zTQ4O6N/`. The rack image and physical VBUS voltage remain to be verified before the authorized bench work.

## 2026-12-21 · Rack startup observation

The owner power-cycled the rack with Teletype’s USB port empty and reported `USB LOST / WAIT` on the Deck Monitor OLED. They saw no VBUS-specific message. The last verified installation was the manual MT build. The OLED text leaves the exact installed revision unverified. The no-load voltage check is pending a USB voltage meter.


## 2026-12-22 · Deck Monitor checkpoint 4 installed and aligned

The owner authorized installation of the audited checkpoint 1–3 application image. The sole DFU target reported family `0x20`, product `0x02` and bootloader `0x03`. Its fresh pre-erase read matched the last verified manual-MT readback. The candidate matched SHA-256 `e511afd22c5b90cc6292ecb0001c09bf8373768afeb371061126d83a3330c5cf` immediately before erase. dfu-programmer erased the application and settings, programmed 0x8000 bytes with bootloader protection, and validated the image. The independent readback matched all 516,096 non-bootloader bytes, including erased gaps, with SHA-256 `e656b3b070e91bbd3462bf69256d8322bf2a72d80dda7c94718171f0955039b0`; bootloader version remained `0x03`. Local evidence is under `build/step4-precheck/` and `build/step4-install/`. No USB voltage measurement was performed.

With the full-speed CDC-ECM adapter attached, the owner first observed `VBUS LOST` and then `VBUS REPEATED`. Reenumeration restored reception. The display and clock stayed usable; the warning is retained for that boot session. Starting the older `--master` relay reproduced loss of key and track fields while tempo still worked. Restarting one `key-bridge --monitor en7` instance restored Auto Master, transport, track identity and analyzed key display. The relay was on the verified isolated wired interface.

The owner reported two 32-bar audio takes plus a fast-playback take. Each Apollo capture recorded 3,087,000 continuous stereo frames at 44,100 Hz and exactly 24,696,000 bytes. TR1 used Quadratt A into Apollo LINE 1 and XZ MASTER L into LINE 3, with monitoring muted. Local recordings, CSVs, summaries and independent checks are under `build/deck-monitor-audio.94zF7J/`.

| Take | Result |
| --- | --- |
| 120 BPM | 128/128 paired TR1/click detections, no missing or extra hits. Threshold-edge median offset **−21.94 ms**, p95 deviation **0.71 ms**, worst **1.55 ms**, fitted drift **−0.29 ms**. Independent slope/first-burst median **−16.53 ms**, p95 **0.73 ms**. |
| 127 BPM | 128/128 paired detections, no missing or extra hits. Threshold-edge median offset **−19.91 ms**, p95 deviation **3.38 ms**, worst **4.49 ms**, fitted drift **−6.29 ms**. Independent slope/first-burst median **−14.65 ms**, p95 **6.29 ms**. |
| Accelerated playback near 250 BPM | 291 TR1 transient rises over 69.72 s. Median interval **240.000 ms**, range **238.889–242.222 ms**, implied **250.000 BPM**, with no interval outside a ±5 ms window. The noisier XZ reference channel prevented a paired edge-offset score. |

These takes satisfy checkpoint 4’s steady 120 and 127 BPM gate-versus-audio requirement. They do not score handoffs, WIDE ramps, slow playback, TR2 against audio, a triggered voice attack, or sustained 250 BPM traffic. A separate audio-triggered voice remains unmeasured. The empty-port voltage check was skipped because no meter was available.

## 2026-12-23 · TR3 Run installed and functionally verified

The owner authorized installation of the audited TR3 Run application image. The sole DFU target reported family `0x20`, product `0x02` and bootloader `0x03`. The candidate SHA-256 was rechecked as `2a7ffe9905072f5a1cd0f2d8e06e6bb1f4d34fd457e5929098e935221c919177`. dfu-programmer erased and blank-checked the application/settings range, programmed 0x8200 bytes with bootloader protection, and validated the image successfully. The documented `start` command exited 0. Local evidence is under `build/tr3-run-install/`.

The first background relay attempt exited immediately; running one foreground `key-bridge --monitor en7` instance restored relay delivery. The owner reported that Auto Master, transport, track/key fields, play/pause/loop display and TR1/TR2 pulses worked, and that TR3 responded to play/pause. This was a functional OLED/output observation during live playback, not an independently timed electrical recording. No USB voltage measurement was made.

## 2026-12-24 · CV1 DAC refresh confirmed on hardware

The first CV1 hardware tests exposed a physical output defect. `dac_set_value_noslew()` changes only the libavr32 RAM target; the stock code calls `dac_update_now()` afterward to transmit all four DAC channels over SPI. Our harness modeled only the RAM target, so the offline tests passed while the oscillator did not move.

A temporary hardcoded CV1 5 V image without the refresh was installed and read back correctly, but produced no physical output. After adding the required refresh, a fixed 5 V image at `build/cv1-5v-fixed-20261224-171255/ttdj-cv1-5v-fixed-app.hex` (SHA-256 `d849519749d74940123c004e1710215caad3cfed69391f577ef823fd15f27be0`) was installed and verified by full readback. The owner confirmed the oscillator pitch changed. This establishes the missing physical refresh as the root cause. The earlier CV1 LED criterion was invalid: the schematic shows LED indicators on the trigger buffers, not a confirmed CV1 LED.

The fix makes `monitor_cv1_update()` the shared production path: set the DAC target, then call `dac_update_now()`. Firmware and harness both call that function. The harness now separates target and physically transmitted arrays. An old-versus-fixed regression failed when the refresh was removed and passed with it; the full native suite and Chromium harness also passed.

The fixed production image `build/dac-refresh-fix-20261224-171138/ttdj-deck-monitor-app.hex` (SHA-256 `35b00c79ae3ae3f88761a18f192d9ead14aab98148b0f3fc120f0befbaf5ec5f`) was then installed with explicit authorization. DFU reported product `0x02`, family `0x20`, bootloader `0x03`; the pre-flash readback matched the fixed 5 V test image. Flashing with bootloader protection passed built-in validation. Independent readback matched all 524,288 application/startup-placeholder/gap bytes: readback HEX SHA-256 `01ae8624c898c614adc0ba6ae728604b74838e13c70f99d310069422656437e8`, non-bootloader binary SHA-256 `eac8ffa6d5de5b529334a332326b724273889bbd435f626978af0e6af6dc78fc`. Start completed and DFU disappeared.

After restoring the fixed production image, the owner reported that CV1 played the modular successfully and that key-dependent pitch responded. The remaining measurement work is absolute voltage, calibration and oscillator tracking; no meter was available. The earlier `VBUS REPEATED` warning remains separate and unresolved.
