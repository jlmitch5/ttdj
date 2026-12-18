# Stage 8A · Independent USB Ethernet transfers

**Offline checks passed. Build only.** The firmware boots with the existing broadcast receive filter and Mac key relay. The linker retains the transmit API for inspection. The board foreground has no caller that enables it or submits a frame.

## Transfer ownership and recovery

- [ECM](../src/ecm.c) retains the OUT endpoint and its maximum packet size from the configuration descriptor. `ecm_tx_enable()` opts in after the interface and filter are ready. A single foreground caller can copy and submit one 60–1,514 byte frame without FCS. The private, aligned buffer stays owned by ASF until completion. Submission returns immediately, including when busy. The 500 ms deadline is counted by ASF's USB start-of-frame (SOF) handler.
- The pinned USBB driver assigns a job, interrupts and timeout to each pipe. The [local patch](../patches/teletype.patch) attaches a submission token to each job. Both directions discard callbacks for other tokens. On disconnect, the UHC frees the pipes and stops DMA before uninstalling ECM and reporting the disconnect. Reconnect starts passive and requires a new opt-in.
- A rejected submission leaves the previous TX state available for retry. A stall, timeout, abort, unexpected length or other completion fault quarantines OUT for that USB session. A partial transfer may have advanced the peer's data toggle or delivered a prefix. Re-enumeration and another opt-in recover TX. The OUT error path neither changes the RX state nor generates a beat.
- A nonmultiple of the OUT packet size ends with a short data packet. An exact multiple drains its data banks, queues one ZLP, and completes after that bank drains. The original bank-empty ISR finished the job before the ZLP path could run. The patch advances the transfer from bank-empty through the existing OUT-ready path and checks hardware errors before bank events. A partial OUT DMA is aborted before it can request the ZLP.
- A failed RX rearm clears the key in that poll and discards the completed frame. Key decoding uses temporary state. Publication checks RX readiness and the USB generation under the IRQ lock. The separate Stage 7 relay ordering issue remains open. See the [receive-path review](one-way-review.md#1-a-delayed-relay-packet-can-restore-an-unloaded-track).

## Offline results

The original suite passed from a fresh pinned export before edits, and the saved Stage 7 source and build manifests matched. The [ECM simulator](../tests/host.c) retained the original passive fixture and added a separate 32-byte IN endpoint and 64-byte OUT endpoint. Passive tests submitted zero bulk OUT requests. The active tests checked 60, 63, 64, 65, 128 and 1,514 bytes, invalid sizes, copy ownership, busy and queue refusal, short completion, cancellation, disconnect, replug, and old callbacks on the same USB address and endpoints.

The [USBB register simulation](../tests/usbb-out.c) compiles the transfer and IRQ routines from the pinned, patched export. It checked DMA short-packet configuration, one ZLP after 64 and 128 bytes, successful completion after the final bank drain, stall priority, timeout during ZLP and partial-DMA abort.

Two passive and three TX-active 32-bar runs each produced 128 TR1 and 32 TR2 pulses, with every rise at the expected tick and every pulse ten ticks high. TX success and stall were injected during IN frame assembly. The timeout case held OUT pending through the first beat and key update. Each mixed run checked deck, BPM, key and frame counts while replaying a pause and 120 → 127 BPM. The separate key math, OLED expiry and timer-wrap tests and all three mocked sender tests passed.

## Reproduce and audit

Use the [pinned Podman setup](stage-1-build.md#rebuild-on-apple-silicon), a local Multipass clone with the pinned submodule, and its existing VM share. The build script uses the cached ARM64 compiler image and disables container networking. The VM has no USB passthrough.

```sh
set -eu
mount=${stage_root:?set stage_root to the shared VM directory}
tree=$(bash tools/prepare.sh "build/upstream/multipass" "$mount")
bash tools/test.sh "$tree"
bash tools/build.sh "$tree"
python3 tools/check-stage2.py "$tree/multipass/monome_euro/teletype" --stage 8 --create
```

The [image checker](../tools/check-stage2.py) verifies record checksums, ELF load bytes, application entry and CRT jump, clock/key/TX symbols, alignment and RAM layout. A separate audit read ELF section and program headers directly and matched them to both Stage 8A and Stage 7 HEX images. The application starts at `0x80002000`, branches to `program_start` at `0x80002008` and has zero data records in the startup and persistent regions. See `build/stage8a/` for image, build log, host and audit transcripts and the independent audit script.

| Resource | Stage 7 | Stage 8A | Change |
| --- | ---: | ---: | ---: |
| Application HEX data bytes | 24,778 | 25,710 | +932 |
| Application span, including gaps | 25,076 | 26,100 | +1,024 |
| Free flash tail before persistent storage | 228,876 | 227,852 | −1,024 |
| Static RAM and alignment | 8,820 | 10,420 | +1,600 |
| Linker heap capacity | 81,288 | 79,688 | −1,600 |
| Reserved stack | 8,192 | 8,192 | 0 |

The build-only image is `build/stage8a/ttdj-stage8-app.hex`. SHA-256 is `4ad8260a20740a30ea296b2fd84188c869c7ec20e4d99eb7fdafc2639242faac`.

## Stage 8B bench procedure

The [separate Stage 8B image and frame preview](stage-8b-bench.md) passed offline checks. Installation and live exchange remain pending separate authorization.
