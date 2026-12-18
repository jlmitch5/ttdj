# Stage 2 receive-only diagnostic

The offline checkpoint passed. [Stage 4](bench-log.md#stage-4-passed-on-run-48) subsequently verified boot and broadcast reception with `build/stage2/ttdj-stage2-app.hex`. Both stages' `multipass_tt.hex` files contain startup data. Keep those raw images offline.

## Rebuild and audit

For the historical build, run the recipe from the verified source snapshot in `build/stage5/stage2-source/` on this Mac. For the current visitor workflow, see [Getting started](getting-started.md). Use the shared directory from Stage 1. The commands export Git objects into a new sibling directory there. If the original clone has gone away, use a clone with the two revisions from [Stage 1](stage-1-build.md) and set `repo` accordingly. The VM needs the shared path and cached image. No USB passthrough or container networking is used.

```sh
set -eu
mount=${stage_root:?set stage_root to the shared VM directory}
repo="build/upstream/multipass"
tree=$(bash tools/prepare.sh "$repo" "$mount")
bash tools/test.sh "$tree"
bash tools/build.sh "$tree"
board="$tree/multipass/monome_euro/teletype"
python3 tools/check-stage2.py "$board" --create
shasum -a 256 "$board/ttdj-stage2-app.hex"
```

The build script starts `ttdj-builder` if stopped and stops it on exit if it started it. It uses the same digest-pinned ARM64 compiler as Stage 1. The checkout supplies the Teletype sources in `src/` and the isolated Multipass and libavr32 changes in [teletype.patch](../patches/teletype.patch). Each build uses the Teletype Makefile, board module, GPIO, timer, ADC, DAC, display, clock, USB host and linker script. The diagnostic entry point replaces the Multipass preset and event application. The Teletype source list omits the competing USB class drivers and storage stack.

The saved evidence in `build/stage2/` includes the raw HEX, application HEX, ELF, map, size, sections, symbols, boot disassembly, build and host logs, and checksums. Recheck the saved candidate from the repository root without generating a new file.

```sh
python3 tools/check-stage2.py build/stage2
(cd build/stage2 && shasum -a 256 -c SHA256SUMS)
(cd build/stage5/stage2-source && shasum -a 256 -c ../../stage2/SOURCE-SHA256SUMS)
```

The checker verifies the raw HEX against the loadable ELF sections, including initial RAM contents at their flash load addresses. It verifies the entry instructions, CRT call to main, map, and linked symbols. With `--create` it emits only application bytes at their original addresses, preserving gaps, and sets the Intel HEX start address to the application branch. It then checks every emitted record and byte independently against the application subset. The raw ELF entry remains the original trampoline. A successful static audit cannot establish where the installed bootloader transfers control or what an erase would destroy.

## What the OLED means

- The knob selects 00–99 with a small deadband. A change clears MATCH and SEQ. SEQ 0 means no match yet. A blinking marker indicates that the foreground loop is running.
- FS, LS or HS shows the host's speed report. OK shows the last completed step. WAIT or HOST precedes attachment. PLUG, RESET, DEVICE, DESC, PIPES, CONFIG, ALT, FILTER and RX mark progress. RX means reads are queued. Only MATCH and a corresponding SEQ demonstrate reception of the test message.
- IDX is the zero-based configuration descriptor index. CFG is its advertised value. C, D and A identify control, data and alternate. IN gives endpoint number and packet size. Values are diagnostic candidates until the corresponding step succeeds.
- FRAMES counts complete transfers of 14–1,536 bytes. DROP counts undersized or oversized frames. A short packet or ZLP ends a frame. The foreground consumes one packet at a time and requeues before parsing. Idle reads can wait indefinitely. A partial frame gets a 500 ms deadline per subsequent packet. Counters survive adapter reconnects. Use a fresh ID for every trial.
- ERR shows a failure stage and code. NO ECM 1 means no supported full-speed pair. ENUM 2/3/4/6 means excess advertised power, enumeration failure, hardware limit or allocation failure. ALT, FILTER and RX use ASF transfer statuses including 4 for stall and 7 for timeout. QUEUE 1/2/3 identifies submission failure for alternate, filter or read. USB ID means host mode was not selected. VBUS and CLOCK indicate bus faults. Record the screen before disconnecting. A failed transfer stops reception until adapter reconnection. A USB clock fault requires a restart. Check power before retrying a bus fault.

The driver scans standard configuration descriptors up to 1,024 bytes for an ECM control interface, CDC Union, Ethernet functional descriptor and the associated data alternate with both full-speed bulk endpoints. It accepts a compatible ECM function without requiring a specific VID/PID. Only bulk IN is submitted. It uses the [CDC broadcast filter](https://github.com/torvalds/linux/blob/master/include/uapi/linux/usb/cdc.h) and does not implement vendor-specific setup, link notifications, address assignment or a network stack. The matcher checks untagged Ethernet broadcast destination, IPv4 and UDP lengths, fragmentation, protocol, port and exact payload. It does not validate IP or UDP checksums.

## Sender

`python3 tools/send.py 07` previews the three messages offline without opening a socket. The mocked test covers interface binding, destination, payloads and pacing. For a later authorized Stage 4 trial only, add `--interface enN --send` with the verified separate wired interface on the isolated LAN. The sender uses Darwin [IP_BOUND_IF](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/netinet/in.h) and SO_BROADCAST for 255.255.255.255 port 49152. It does not determine whether a named interface is wired or isolated. Verify egress on the bench.
