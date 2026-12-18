# Stage 8B · Isolated Ethernet exchange

**[First isolated round trip passed](bench-log.md#stage-8b--mac-captured-the-first-teletype-ethernet-request)** with the GAP build. The concurrent control timed out. Stage 7 remains the live baseline.

The separate [R1 build](#r1-ethernet-diagnostics) adds one optional diagnostic read. [Installation and readback passed](bench-log.md#stage-8b--r1-ethernet-diagnostics-installed). The Mac [captured the first R1 report](bench-log.md#stage-8b--first-r1-ethernet-report-passed) on the same USB connection as the original request.

The [two-bar mixed test passed](bench-log.md#stage-8b--two-bars-with-r1-ethernet-traffic-passed). Teletype recorded 8 TR1 starts and 2 TR2 starts with zero assembly drops while exchanging frames. It [returned to passive mode after USB disconnect during the reply wait](bench-log.md#stage-8b--usb-reconnect-while-waiting-for-a-reply-passed). [Apollo recordings during a single exchange](bench-log.md#stage-8b--trigger-timing-during-one-exchange) captured every expected pulse at both tempos. Sustained traffic and timeout timing remain open.

These notes describe the original trials. Before using any Mac bench tools, read the [local setup and isolation requirements](getting-started.md#isolated-bench-tools).

## How the bench image arms

The default build is Stage 8A. Build with `--bench` to produce the separate Stage 8B variant. It boots with the broadcast filter and reads the adapter MAC while passive. It requests the USB language descriptor and uses its first advertised language to read the Ethernet descriptor's `iMACAddress` string. It accepts exactly 12 hexadecimal characters encoded as UTF-16LE and requires a nonzero unicast MAC. A failed read leaves broadcast RX available with `MAC ERR`. The CDC filter mask is `0x08` for broadcast and `0x0c` for broadcast plus directed. [Linux CDC filter definitions](https://github.com/torvalds/linux/blob/master/include/uapi/linux/usb/cdc.h#L1546-L1555) · [Linux ECM MAC lookup](https://raw.githubusercontent.com/torvalds/linux/master/drivers/net/usb/cdc_ether.c)

One valid broadcast offer addressed to the adapter MAC in the payload arms the exchange. Teletype adds the directed filter and submits one 64-byte request to the offering interface. It accepts the first matching reply from that interface for the same nonce within five seconds. It restores broadcast filtering before showing `RX1 OK`. A rejected directed filter, OUT error or missing reply also leads back to broadcast filtering. If restoring the filter fails, the OLED reports a USB filter fault. Replugging returns the image to passive and permits another offer.

The existing beat and key handling continues through the broadcast parser. The bench receiver consumes only EtherType `0x88b5`. The OLED identifies the variant as `TTDJ 8B`, shows the adapter MAC and both endpoints at idle, and displays bench state alongside RX status.

## Exact frames and preview

All lengths include the 14-byte Ethernet header and exclude the Ethernet FCS. Each frame carries EtherType `0x88b5`, ASCII `TTDJ8B`, an opcode, sequence `01`, the Realtek's six MAC bytes, a fresh nonzero 32-bit big-endian nonce, and zero padding to the specified length.

| Frame | Opcode | Length | Destination | Source |
| --- | ---: | ---: | --- | --- |
| Offer | 1 | 60 | Broadcast | Mac wired interface |
| Request | 2 | 64 | Mac wired interface | Realtek descriptor MAC |
| Reply | 3 | 65 | Realtek descriptor MAC | Mac wired interface |

Run the [offline preview](../tools/bench-frames.py) with the observed addresses and a fresh nonce. This example uses fixture addresses. The tool prints every byte and has no network operations. `--binary` emits the three frames concatenated in the table order.

```sh
python3 tools/bench-frames.py 02:aa:bb:cc:dd:ee 02:ab:cd:01:23:ef 0x01020304
```

## Offline evidence

The host tests ran the passive and active Stage 8A regressions with both firmware variants. The Stage 8B test fed the preview's bytes through the simulated USB pipe. It checked descriptor language selection, bad MAC handling, the passive window, wrong-target and wrong-nonce rejection, exact request bytes, duplicate handling, beat and key handling during the exchange, filter recovery, the five-second reply deadline and passive reconnect. Each 32-bar clock replay produced 128 TR1 and 32 TR2 pulses, each ten simulated ticks high.

The ARM64 pinned AVR32 build yielded 28,130 application data bytes (+2,420 over Stage 8A), 10,564 static RAM/alignment bytes (+144), 79,544 bytes of linker heap capacity, and an 8,192-byte stack reservation. The image checker and an independent ELF program-header audit verified all application bytes, the entry at `0x80002000`, and zero data records in the startup and persistent regions.

- Image `build/stage8b/ttdj-stage8b-app.hex`
- SHA-256 `6c15c13a9bfa46bda1cbaf2587b41e486db3a5bc89ba0c70cdaeedeee82ce924`
- Host, image and audit transcripts and sample frame bytes under `build/stage8b/`

To rebuild, use the [Stage 8A recipe](stage-8a-ethernet.md#reproduce-and-audit) with `--bench` on the test, build and image-check commands. Keep `--stage 8 --create` on the image-check command.

## Authorized bench run

1. Verify the exact image hash and recovery files before any authorized install. Leave the trigger outputs unpatched and keep the XDJ-XZ disconnected. Cold boot with the USB port empty. Stop on a VBUS error. Attach the Realtek and use a single direct Ethernet cable to the Mac dock. Record the full-speed status, IN and OUT endpoint numbers and packet sizes, and the MAC on the OLED.
2. Verify the wired interface, its MAC and the Realtek MAC. Arm an Ethernet capture on that interface for EtherType `0x88b5`. Observe a passive window with zero bench frames from Teletype. Preview the frames using the verified addresses and a fresh nonce. Prepare the reply before sending the offer because the firmware waits five seconds.
3. After traffic is authorized, inject the offer once on the wired interface. Verify exactly one request with the expected bytes and Realtek source MAC. Inject the prepared reply once after seeing the request. Confirm `RX1 OK` on the OLED and that the transmit count in the capture stays at one. A USB trace is required to verify the ZLP on the USB bus when the adapter reports a 64-byte OUT packet size.
4. For the clock comparison, replug and wait for `PASSIVE`. Select P2, record counters, and repeat the known [two-bar broadcast check](stage-5-beats.md#isolated-bench-check) while the exchange is active. Send the prepared reply within five seconds of the request. Require TR1 +8, TR2 +2, one request and one reply in the bench capture, and no new RX/TX errors. On a separately armed run, disconnect USB with the reply pending and confirm passive boot after reconnect. Stop on the first discrepancy and retain the capture and OLED readings.

The offline checks leave real adapter TX and directed filtering, simultaneous USB IN/OUT scheduling, wire-level ZLP, VBUS behavior and physical pulse timing open.

## Transmit diagnostic image

The [first live attempt](bench-log.md#stage-8b--passive-boot-passed-out-exchange-blocked) accepted the offer and returned `TX ERR`. The diagnostic image captures just the next one-shot submission and its matching callback. It keeps the 64-byte request, filter sequence and existing transfer deadline.

After an attempt, photograph the OLED before unplugging. The diagnostic fields replace the two rows below `ERR`. `Q11 NO CALLBACK` indicates a rejected submission and `Q0 NO CALLBACK` indicates TX was unavailable. `Q2` means ASF accepted the submission. A completed job shows `C` for the ECM result, `USB` for the raw ASF status, `B` for the callback byte count, and `MS` for board time since submission. For example, `Q2 C5 USB7` with `B64 MS500` identifies the timeout path. The driver can report scheduled bytes on an error. Use the Mac capture to establish Ethernet delivery.

| ECM completion `C` | Meaning |
| ---: | --- |
| 3 | Sent |
| 4 | Stall |
| 5 | Timeout |
| 6 | Aborted or disconnected |
| 7 | Short completion |
| 8 | Other transfer or endpoint error |

| Raw `USB` | Meaning |
| ---: | --- |
| 0 | Success |
| 1 | Disconnected |
| 2 | CRC error |
| 3 | Data-toggle mismatch |
| 4 | Stall |
| 5 | No response or handshake |
| 6 | PID failure |
| 7 | Timeout |
| 8 | Aborted |

The simulator checked the OLED layout and distinct reports for submission refusal, stall, short completion, CRC error and timeout. Reconnect clears the last report and starts passive. Use a newly generated nonce and one offer for the next separately authorized bench run.

The separately audited diagnostic image is `build/stage8b-diag/ttdj-stage8b-app.hex`, SHA-256 `ab7e62a7197fa9214a6ef7308056f72cd17110d598d5ffcc740ac923833d100e`. It adds 500 application data bytes and leaves the linker RAM allocations at 10,564 static/alignment bytes, 79,544 heap bytes and 8,192 reserved stack bytes. The host, build and independent ELF audit transcripts are in the same directory.

## OUT progress trace

The [second bench attempt](bench-log.md#stage-8b--diagnostic-confirmed-the-bulk-out-deadline) returned `Q2 C5 USB7` and `B64 MS501`. This confirms the transfer deadline. The next image keeps the single 64-byte request and the same 500 ms deadline. It records the last step the driver reached, then samples the pipe at timeout before ASF resets it.

After a separately authorized installation, verify the passive boot, MAC and direct link as above. Use a fresh offer once, save the Mac log, and photograph the OLED including the `ERR`, `Q` and `B` rows before disconnecting. The final word on the `Q` row identifies the last software event for this tagged OUT job.

| Word | Last event observed |
| --- | --- |
| `DMA` | Driver started DMA. The handler has yet to signal full DMA completion. |
| `BANK` | DMA completed and the driver enabled the data-bank drain interrupt. |
| `READY` | Driver armed OUT-ready to submit the terminating zero-length packet (ZLP). |
| `ZLP` | Driver released the ZLP bank and enabled the final bank interrupt. |
| `DRAIN` | Driver reached the successful completion path after bank drain. |

For example, a simulated timeout showed the following.

```text
ERR - 0 K1F0N1W0R0
Q2 C5 USB7 BANK
B64 MS500 D0 L0
```

`K` counts busy banks. `F`, `N`, `W` and `R` are the frozen, NAK received, write-enabled and OUT-ready flags. `D` is DMA channel enabled and `L` is the DMA remaining count. These are register samples during abort. A set NAK flag alone cannot establish how long a device was refusing data. A USB analyzer is still needed to confirm the actual packets and handshakes.

The register simulation forced timeouts at each of the four waits and verified the pre-reset readings. The bench tests checked stale and late event rejection, reconnect cleanup, OLED text, and the existing clock and key behavior. The independent ELF audit matched all 29,426 application bytes (+796 over the installed diagnostic). Static RAM and alignment use 10,628 bytes (+64), leaving 79,480 bytes of linker heap capacity and 8,192 bytes of reserved stack.

Build-only trace image `build/stage8b-trace/ttdj-stage8b-app.hex` has SHA-256 `02c31f458023494e7af9f15bf4fb12d83435f220cd02928dd604d3459b2537b9`. The current `--bench` recipe builds this trace variant. Earlier images and bench logs are archived separately.

## Deferred IN comparison

The [live trace](bench-log.md#stage-8b--one-out-bank-still-busy-at-timeout) reached `BANK` with one busy bank at 501 ms. The pinned ASF header warns that an idle bulk transfer can monopolize bus time. The separate `TTDJ 8B GAP` build tests whether the data bank drains when the next bulk IN job is temporarily absent. [Pinned ASF timeout note](https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/asf/common/services/usb/uhc/uhd.h#L323-L330)

Only a validated 60-byte offer starts a 20 ms window. At that point the last IN transfer has already completed. The firmware defers the next read through directed filter setup and the one-shot 64-byte transmission. It rearms IN on the first foreground poll after OUT finishes, setup or submission fails, or the window expires. A late filter response produces `GAP EXPIRED` and skips transmission. The original 500 ms OUT deadline and five-second reply limit still apply. Foreground latency can extend the interval between polls. A beat arriving in the window could be delayed or missed. Use the isolated cable and leave the XDJ-XZ disconnected.

For this comparison record the `OUT` line as well as `ERR`, `Q` and `B`. The number of milliseconds on the OUT line runs from submission to the foreground decision to rearm IN. `DONE` means the callback had already fired. Read the completion code to distinguish success and failure. Any other word shows the last recorded OUT step at rearm, with `START` for a pending job with no progress marker. Compare with the final step on the Q line.

- A successful completion with `DONE`, a captured request and `RX1 OK` supports the scheduling hypothesis. Sustained concurrent RX and TX still need verification.
- `BANK` at rearm and at timeout means the busy bank persisted through the measured interval without an IN job. Record the duration and register flags before choosing another experiment.
- `GAP EXPIRED` means filter setup used the available window. This run cannot test OUT arbitration.

Use a fresh pinned export. Pass `--bench-gap` to both `tools/test.sh` and `tools/build.sh`, then use `tools/check-stage2.py` with `--stage 8 --bench --create`. The regular `--bench` build is the concurrent control. The GAP and control host tests passed, including timer wrap during deferral, an expired window, completion, refusal, transfer faults, reconnect and the clock and key replays. The register simulation and independent AVR32 image audit passed.

The archived GAP image is `build/stage8b-gap/ttdj-stage8b-app.hex`, SHA-256 `9390c52d26ba0295d772dcef2bb05eea21132f9874fae4d8e081f3cbcbc768ca`. It uses 29,918 application data bytes (+492) and 10,652 static RAM and alignment bytes (+24) compared with the earlier trace image. The preview and capture log under `build/stage8b-gap/bench/` record the successful exchange with nonce `80a55687`.

## R1 Ethernet diagnostics

The `--bench-report` build keeps the GAP exchange intact. Once the original USB OUT succeeds and the broadcast filter is restored, the Mac can request one report. No poll means no additional transmission. An original OUT failure, lost link or failed filter restoration still requires the OLED. Reconnect clears the session.

The [Mac helper](../tools/bench-exchange.c) waits 5.25 seconds after injecting the reply so a missed reply can also be reported. It sends one 60-byte broadcast with the original offer bytes and opcode 4. The board requires the same source MAC, adapter MAC, nonce, sequence and zero padding. It responds directly to that Mac with the original request header and opcode 5. These checks correlate a run on an isolated cable. They provide no authentication.

The 64-byte report uses the same OUT path and a separate 20 ms window for deferring IN. A queue refusal or timeout consumes the one attempt. The board preserves the original OLED result. A successful report proves that the Mac received a second frame. Its contents describe the first transfer, before the poll is counted.

| Report bytes | Meaning |
| --- | --- |
| 32–37 | R1 version 1, reply accepted (1 or 0), submit Q, completion C, USB status and callback bytes |
| 38 | Last driver step in the high nibble and IN rearm step in the low nibble. Codes 0–7 mean unknown, START, DMA, BANK, READY, ZLP, DRAIN and DONE |
| 39–43 | Selected player, IN endpoint address, IN packet size, OUT endpoint address and OUT packet size |
| 44–47 | Two big-endian 16-bit millisecond intervals from submission to callback and to the rearm decision, each capped at 65535 |
| 48–63 | Four big-endian 32-bit counters for complete RX frames, rejected frame assemblies, TR1 and TR2 |

`TX 1` follows from the single successful request required to reach this state. RX and DROP are cumulative firmware counters. DROP cannot detect beats lost upstream. The trigger counts follow the selected player and reset on a player change. The report shows board ticks and logical pulse starts. Use the [Apollo recordings](bench-log.md#stage-8b--trigger-timing-during-one-exchange) for physical timing.

### Recover an interrupted exchange

If the original offer was logged and the report poll was never sent, keep the adapter connected. Once the original helper has stopped and the board shows its final result, a separately authorized `bash tools/bench-report.sh --poll-only PREPARED_DIRECTORY` uses the existing nonce and sends only opcode 4. All modes use the same current `build/stage8b-report/exchange` binary. The wrapper preserves the original logs and creates `recovery.log` once. A recovered `NO REPLY` describes the original exchange. See the [first physical recovery](bench-log.md#stage-8b--r1-report-recovered-after-the-interrupted-run).

### Disconnect while a reply is pending

Use the same isolated setup and a fresh preview directory for each authorized attempt. Build the current Mac helper with `cc -std=c99 -Wall -Wextra -Werror tools/bench-exchange.c -lpcap -o build/stage8b-report/exchange`. Start from passive RX, a clear error line and an active dock link. Run `bash tools/bench-report.sh --disconnect PREPARED_DIRECTORY` only when ready to unplug the Realtek at Teletype.

Keep USB attached throughout the eight-second countdown and passive window. The Mac sends one offer and withholds the reply. Only after the exact request arrives does Terminal show the unplug cue. Remove USB promptly at that cue and leave the Ethernet cable attached. Check that the dock reports link loss within five seconds of the offer and that Teletype displays `ERR UNPLUG 1`. If the cue never appears, leave USB connected and inspect the log.

Reconnect USB once without cycling power. Require an active dock link and a blinking Teletype display with `FS OK RX PASSIVE` and `ERR - 0`. Stop on a VBUS fault. The recorded times refer to the Mac's offer, capture and dock link observation. The request has already reached the Mac by the unplug cue, so this checks recovery while waiting for a directed reply. It does not establish cancellation during an active USB OUT transfer.

### Reproduce offline

Use a fresh [pinned export](stage-8a-ethernet.md#reproduce-and-audit) and pass `--bench-report` to both `bash tools/test.sh "$tree"` and `bash tools/build.sh "$tree"`. The Mac test uses the system libpcap headers and library. Run `python3 tools/check-stage2.py "$tree/multipass/monome_euro/teletype" --stage 8 --bench --create`. Check for the `TTDJ 8B R1 P` identifier before copying the application HEX. Keep the GAP image and its evidence separately.

The simulator exercised single-packet and split polls, early, malformed and duplicate polls, TX quarantine, a missed original reply, refused, stalled and timed-out report transfers, unplug and reconnect. A key and a beat arrived while a report was pending after IN rearmed. The pulse finished after ten simulated ticks. The 32-bar clock replays retained 128 TR1 and 32 TR2 pulses each. The [decoder test](../tests/bench-report.py) read the simulator's actual 64 bytes. A separate in-memory Mac run checked success and stops for missing, duplicate and stale reports.

The application-only image is `build/stage8b-report/ttdj-stage8b-app.hex` with SHA-256 `55aa3a624e4a0c8e2a25e88c5672690c71d7eddfc2ad7e738334acb407d85442`. The image checker and independent ELF program-header audit matched all 30,802 application bytes (+884 over GAP), entry `0x80002000`, last byte `0x8000995b`, and no startup or persistent-region data. Static RAM and alignment remain 10,652 bytes, heap capacity 79,456 and reserved stack 8,192. These are linker allocations.

### Isolated R1 check

1. After separately authorized installation and readback of R1, cold boot with USB empty, triggers unpatched and XDJ-XZ disconnected. Stop on a power error. Attach the Realtek directly to the Mac dock by Ethernet. Verify `TTDJ 8B R1`, `FS OK RX PASSIVE`, zero errors, and an active `en7` dock. Confirm both MACs against the local `build/bench-macs.txt` file.
2. The archived helper is under `build/stage8b-report/`. To rebuild it, run `mkdir -p build/stage8b-report` and `cc -std=c99 -Wall -Wextra -Werror tools/bench-exchange.c -lpcap -o build/stage8b-report/exchange`. Run `bash tools/bench-report.sh --preview` offline. Inspect all four frames and save the printed directory name.
3. Only after traffic approval, use `bash tools/bench-report.sh --run-report PREPARED_DIRECTORY` with that directory. The wrapper checks the preview and dock, then logs the raw frames and decoded result to `exchange.log`. Expect a quiet 1.5 seconds, one offer, one captured request, one reply, one poll, one captured report and one quiet second. Require `RX1 OK`, `Q2 C3 USB0`, 64 bytes and no unexpected frames. Cross-check the original OLED result on this first run.
4. Stop on any discrepancy. Keep the log and OLED reading before unplugging. No automatic retry occurs. Use the [separate disconnect procedure](#disconnect-while-a-reply-is-pending) for the reply-wait recovery check.
