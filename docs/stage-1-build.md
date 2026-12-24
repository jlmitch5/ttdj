# Teletype Stage 1 build

**Build only.** This is the unmodified Multipass template. Keep it offline. Its startup can initialize presets in flash.

## Rebuild on Apple Silicon

For current firmware builds or a stalled VM, follow the [builder preflight and recovery procedure](getting-started.md#apple-silicon-builder-recovery). The steps below reproduce the historical Stage 1 baseline.

Run from the TeletypeDJ checkout. Use a running Podman machine with a host directory mounted at the same path inside the VM. Set `stage_root` to that directory and `machine` to its Podman connection. For a new machine, the following creates a dedicated mount. Use a fresh machine name if `ttdj-builder` already exists.

```sh
set -eu
stage_root=$(mktemp -d /private/tmp/ttdj-stage1.XXXXXXXX)
machine=ttdj-builder
podman machine init --now --cpus 3 --memory 4096 --disk-size 15 \
  --volume "$stage_root:$stage_root" "$machine"
```

If the public Podman base image cannot be pulled and an official compatible Podman machine image is already cached, pass its absolute path with `--image`. This Mac used a cached AppleHV ARM64 base image after the Quay pull failed. The VM base image is separate from the digest-pinned compiler image below. [Podman machine initialization](https://docs.podman.io/en/latest/markdown/podman-machine-init.1.html)

Prepare a fresh source tree for each build. The Multipass commit pins libavr32 as a submodule. No source patches are needed. The `src/` copy must be a sibling of `multipass/` because the board Makefile expects that layout.

```sh
tree=$(mktemp -d "$stage_root/run.XXXXXXXX")
git clone https://github.com/scanner-darkly/multipass.git "$tree/multipass"
git -C "$tree/multipass" checkout --detach 6616e9d1fe5c523958625b69e1f32a3f6c46466c
git -C "$tree/multipass" submodule update --init --recursive
test "$(git -C "$tree/multipass/monome_euro/libavr32" rev-parse HEAD)" = \
  591194c40232d16407e149a19cf38ef0db7ccb76
cp -R "$tree/multipass/src_template" "$tree/src"
```

Pull the Linux ARM64 builder once. The cross-compiler runs natively inside the Apple Silicon VM and emits AVR32 code. The preflight compiles a `uc3b0512` object before the firmware build. Both containers run with networking disabled and without USB passthrough. [monome-build](https://github.com/Dewb/monome-build)

```sh
image=docker.io/dewb/monome-build@sha256:1bbc89de652d246e349bf9700e1733ffa600a8f385807f59df9fb68d2b506e63
podman --connection "$machine" pull --platform linux/arm64 "$image"
podman --connection "$machine" image inspect \
  --format '{{.Os}}/{{.Architecture}} {{.Digest}}' "$image"

podman --connection "$machine" run --rm --pull=never --network=none \
  --platform linux/arm64 "$image" '
    set -eu
    uname -m
    readelf -h "$(command -v avr32-gcc)" | grep Machine
    avr32-gcc --version
    avr32-gcc -dumpmachine
    avr32-ld --version
    make --version | head -n 1
    printf "int probe;\n" | avr32-gcc -mpart=uc3b0512 -x c -c -o /tmp/probe.o -
    avr32-readelf -h /tmp/probe.o | grep -E "Class:|Data:|Machine:"
  '

podman --connection "$machine" run --rm --pull=never --network=none \
  --platform linux/arm64 --security-opt label=disable --volume "$tree:/target" "$image" '
    set -eu
    make -C multipass/monome_euro/teletype V=1
    cd multipass/monome_euro/teletype
    avr32-size -A multipass_tt.elf > multipass_tt.size.txt
    avr32-readelf -h -lW multipass_tt.elf > multipass_tt.elf.txt
    avr32-objdump -h multipass_tt.elf > multipass_tt.sections.txt
  ' > "$tree/build.log" 2>&1

board="$tree/multipass/monome_euro/teletype"
cat "$board/multipass_tt.size.txt"
shasum -a 256 "$board/multipass_tt.hex" "$board/multipass_tt.elf"
```

The HEX, ELF, linker map and section reports are in `$board`. `build.log` records the complete compiler and linker commands. The `label=disable` option allows access to the build tree on the VM's shared filesystem. The container mounts only that tree.

## Verified baseline

Two fresh source trees built byte-identical HEX and ELF files with Podman 5.8.2 on Apple Silicon. The ARM64 container ran `avr32-gcc` 4.4.7 (`AVR 32 bit GNU Toolchain--98c4b35`), GNU ld 2.23.1 and GNU Make 4.3. The preflight emitted a big-endian AVR32 ELF32 object. The firmware build completed with one upstream warning about a `char` array subscript in libavr32's FAT navigator.

The image audit checked all 2,554 Intel HEX record checksums and compared each data byte to the loadable ELF sections. The SHA-256 of `multipass_tt.hex` is `068469bab39415d69da8f17a9860149e292fb66e5c69ab8897cf106f1a4bb8c5`.

| Flash region | Address range, end excluded | Capacity | Build result |
| --- | --- | ---: | --- |
| Startup reservation | `0x80000000–0x80002000` | 8 KiB | Raw HEX emits all 8,192 bytes, including the reset trampoline and padding. The ELF entry is `0x80000008` and `program_start` is `0x80002008`. |
| Application | `0x80002000–0x80040000` | 248 KiB | 32,562 data bytes. The span including gaps is 32,840 bytes and ends at `0x8000A048`. The remaining tail is 221,112 bytes (215.9 KiB). |
| Persistent storage | `0x80040000–0x80080000` | 256 KiB | `.flash_nvram` starts at `0x80040000`. The two-byte linked section is `NOLOAD`, and the HEX contains no data records in this reservation. |

| RAM allocation | Address range, end excluded | Bytes |
| --- | --- | ---: |
| Below linker RAM origin | `0x00000000–0x00000004` | 4 |
| Static sections and alignment | `0x00000004–0x00002FC0` | 12,220 |
| Linker heap capacity | `0x00002FC0–0x00016000` | 77,888 |
| Reserved stack | `0x00016000–0x00018000` | 8,192 |
| Total | | 98,304 (96 KiB) |

The RAM figures come from the linker map. Peak stack use, heap demand and USB buffer needs still require measurement. The raw baseline emits records in the startup reservation. Stage 2 needs to preserve the application entry at `0x80002008` while emitting a diagnostic HEX with no data below `0x80002000` or in persistent flash.

The local run's `build/stage1/` directory is ignored by Git and contains the HEX, ELF, map, `avr32-size -A` output, section and symbol reports, build logs, image and toolchain versions, and `SHA256SUMS`. Run `python3 build/stage1/check-image.py "$board"` from the TeletypeDJ checkout to repeat the baseline image audit on a fresh build.
