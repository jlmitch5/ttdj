# Getting started

Open the [hosted harness](https://jlmitch5.github.io/ttdj/) and choose **Download offline HTML** for a copy that works without a network. To build your own, follow the steps below. The commands below are for a shell on macOS, the platform used for development. All paths are relative to the checkout. The two Git downloads need internet access. After that, building and replaying beats work offline with the tools installed.

## 1. Prepare the board sources

Install Git, Bash, tar, patch, Python 3.10 or newer, and a C compiler. The browser build also needs clang with the wasm32 target and `wasm-ld`. The builder can use the linker bundled with Rust. The native bench tests need libpcap headers and library.

```sh
git clone https://github.com/jlmitch5/ttdj.git
cd ttdj
mkdir -p build/upstream
git clone --no-checkout https://github.com/scanner-darkly/multipass.git build/upstream/multipass
git -C build/upstream/multipass checkout --detach 6616e9d1fe5c523958625b69e1f32a3f6c46466c
git -C build/upstream/multipass submodule update --init monome_euro/libavr32
tree=$(bash tools/prepare.sh build/upstream/multipass "$PWD/build")
```

[prepare.sh](../tools/prepare.sh) exports the pinned Multipass and libavr32 objects into a fresh directory, applies [the patch](../patches/teletype.patch) there and copies `src/`. It leaves the upstream checkout intact. Keep this shell open to reuse `$tree`. Run the last line again after editing the firmware or patch.

## 2. Build the browser harness

```sh
python3 -B tools/harness/build.py --tree "$tree"
open build/harness/TeletypeDJ.html
```

You can also open the HTML file directly. It embeds the board code, bitmap font and beat fixtures. No server, sockets or USB access are required. See [the harness guide](harness.md) for the player knob, test inputs, OLED and replay controls.

## 3. Check changes

```sh
bash tools/test.sh "$tree" --deck-monitor
bash tools/test.sh "$tree" --bench-slice
python3 -m venv .venv
.venv/bin/python -m pip install playwright
.venv/bin/python -m playwright install chromium
.venv/bin/python -B tests/harness.py
```

The native commands cover the Deck Monitor oscillator and simulated passive ECM, then the legacy passive and I1 behaviors. They need no firmware toolchain. The browser tests rebuild the current sources and replay the published and synthetic fixtures. Chromium setup requires an additional download. The tests never start an exchange with hardware.

For a quick look at synthetic inputs without any dependencies beyond Python, try `python3 -B tools/send.py --beats`. With no `--send` flag it prints a preview and opens no socket.

## Download the firmware

The initial release is **v0.1**; use [the latest ZIP](https://github.com/jlmitch5/ttdj/releases/latest/download/ttdj-deck-monitor.zip) for the packaged HEX and `flash.sh`, or download [the HEX directly](https://github.com/jlmitch5/ttdj/releases/latest/download/ttdj-deck-monitor.hex). See [the releases page](https://github.com/jlmitch5/ttdj/releases) for release notes and checksums.

Flashing erases the existing application and settings, including scenes and calibration. Make and verify a full backup first. The ZIP’s script prompts before running `dfu-programmer` with the application-only image. Recovery from a stock backup has not been tested.

## Firmware builds

For AVR32 cross-compilation, follow the [Stage 1 VM and compiler setup](stage-1-build.md) and use its VM-shared `stage_root` directory as the export destination. The helper expects the dedicated Podman connection `ttdj-builder` and the cached builder image pinned by digest. Use a separate fresh export for each firmware variant. This example builds and audits Deck Monitor.

```sh
set -eu
tree=$(bash tools/prepare.sh build/upstream/multipass "${stage_root:?set the VM share first}")
bash tools/test.sh "$tree" --deck-monitor
bash tools/build.sh "$tree" --deck-monitor
python3 -B tools/check-stage2.py "$tree/multipass/monome_euro/teletype" --deck-monitor --create
```

For I1, pass `--bench-slice` to the test and build helpers and `--stage 8 --bench --create` to the checker. For default Stage 8A, run the test and build helpers without a variant flag and pass `--stage 8 --create` to the checker. Source and flags must match the intended variant. Earlier stage notes are historical records and may require local snapshots absent from the public repository. Do not flash a raw `multipass_tt.hex`. It contains startup-region data. This is a build and audit procedure only.

### Deck Monitor USB warnings

A first empty-port VBUS event within one second of USB startup displays **VBUS CHECK**. The foreground reads live VBUS and host mode once, about 200 ms later. Healthy host sense clears the pending warning. USB packets still require successful enumeration and an armed receive endpoint.

**VBUS LOW**, **VBUS UNKNOWN**, **VBUS REPEATED** and **VBUS LOST** stay visible for the boot session. An ordinary disconnect shows **USB LOST / WAIT**. The USB interrupt reports an event. The empty-port voltage check and cold-start trials remain on the [bench roadmap](roadmap.md#whats-left-on-the-bench).

## Optional Mac key helper

```sh
git clone --no-checkout https://github.com/key2/libdjlink.git build/upstream/libdjlink
git -C build/upstream/libdjlink checkout --detach 58e42ea9614d3f7ec5de7352e11d25d795bd2236
bash tools/build-key-probe.sh build/upstream/libdjlink
```

The build creates a locally modified socket layer under `build/key/` and compiles two programs. Both communicate with the DJ network when run, including the query mode. Read the [Stage 7 notes](stage-7-key.md) first. The helper was tried on an isolated XDJ-XZ setup with spare player numbers. Manual beat following works independently. For Auto Master, transport and key display, run one instance of `build/key/key-bridge --monitor enN` on the verified isolated wired interface. Replace `enN` with the interface connected to LINK (EXTENSION) and put Teletype on the spare CH4 LINK port. Leave player numbers 3 and 4 free. Quit rekordbox before starting the relay. See [the relay guide](pro-dj-link.md#auto-master).

## Isolated bench tools

The one-shot exchange, beat arrival recorder and audio timing scripts were written for a specific Mac dock on `en7`. The audio recorder also assumes the original UA interface and channel routing. Review those assumptions before use. A matching interface name alone cannot establish physical isolation. The two-way raw-frame bench requires a direct Mac-to-adapter cable with the DJ gear disconnected.

The local allowlist lives in ignored `build/bench-macs.txt`. Its only line contains the verified dock MAC followed by the Teletype adapter’s descriptor MAC, separated by one space, lowercase, with a final newline. Example formatting with fictitious addresses follows.

```text
02:aa:bb:cc:dd:ee 02:ab:cd:01:23:ef
```

Do not commit this file, your generated frames or logs. The [Stage 8B bench notes](stage-8b-bench.md) cover the original diagnostic protocol. The harness, host tests and frame decoder do not need this file. No bench tool needs to run for normal development.

### Apollo capture when Core Audio shows zero devices

**Verify from the logged-in Mac before restarting anything.** On this bench, the same recorder returned `UA Thunderbolt unavailable failed (-1)` in a sandboxed shell and immediately found `Universal Audio Thunderbolt` at 44,100 Hz outside it. The sandboxed `system_profiler SPAudioDataType` also returned an empty `Devices:` list. The recorder error means that process could not find the exact device name. It does not give a device count. A running UA Mixer Engine establishes only that the process is running.

1. Open **Audio MIDI Setup → Window → Show Audio Devices** in the logged-in desktop session. Run `system_profiler SPAudioDataType` in a normal local Terminal and compare its output with the agent shell. Keep the full device list local. [Apple’s Audio Devices window guide](https://support.apple.com/guide/audio-midi-setup/audio-devices-window-ams1010/mac)
2. **Apollo and other devices are visible on the desktop.** Run the recorder probe and capture from that same logged-in session. If GLM’s shell is sandboxed, use a permitted host execution tool or have the operator run the commands in local Terminal. If the desktop lists Apollo under a different name or rate, record what it shows. The current recorder requires the exact name `Universal Audio Thunderbolt` and 44,100 Hz. If the probe passes but capture cannot open the input or records silence, check **System Settings → Privacy & Security → Microphone** for the app launching the recorder, then check input routing and levels. [Apple’s audio input permissions guide](https://support.apple.com/en-us/102071)
3. **Only Apollo is missing on the desktop.** Check whether Apollo is listed in **System Information → Thunderbolt/USB4**. If absent there, have the operator check power, the correct Thunderbolt cable/adapter and a direct Mac connection. If present there but absent from Audio Devices, check the installed UAD version against the Mac’s macOS version and verify the required UA approvals and background items. [UA connection troubleshooting](https://help.uaudio.com/hc/en-us/articles/115004340706-Troubleshooting-No-Devices-Found-and-Other-Connection-Issues) · [UA macOS driver setup](https://help.uaudio.com/hc/en-us/articles/360057137692-Installing-the-macOS-Driver-for-Apollo-Satellite-UAD-DSP-Devices)
4. **The desktop also shows zero devices, including built-ins.** Save the time, macOS and UAD versions, device-list result and exact probe error before recovery. Have the operator save their work and restart the Mac once with **Reopen windows when logging back in** unchecked. At login, keep DAWs and other audio clients closed for the first check and leave the UA background services enabled. Verify that the built-ins and Apollo are back before attempting a level take. If the list empties again, stop the timing run and record what preceded the disappearance. Keep `coreaudiod` restarts, driver reinstalls and hardware resets out of the capture retry loop. [Apple’s restart instructions](https://support.apple.com/guide/mac-help/mchlp2522/mac)

#### Resume the timing take

Verify the installed firmware and bench setup before assigning timing results to Deck Monitor. For TR1 versus XDJ-XZ audio, use the [attenuated LINE 1 and XZ LINE 3 setup](bench-log.md#stage-8b--deck-2-audio-alignment) with monitoring muted. If Auto Master or relay metadata is part of the test, restart the [monitor relay](pro-dj-link.md#auto-master) only after verifying the isolated wired interface and authorization. For an audio-only retry with a healthy relay, leave it running.

From the repo root in local Terminal, build and probe the recorder, then run a short level take during playback. A passing probe checks device discovery, rate and the reported channel labels. The level take checks that the stream actually opens and carries both signals.

```sh
capture_dir=$(mktemp -d build/deck-monitor-audio.XXXXXX) &&
clang -Wall -Wextra -Werror tools/trigger-capture.c \
  -framework AudioUnit -framework CoreAudio -framework CoreFoundation \
  -o "$capture_dir/capture" &&
"$capture_dir/capture" --probe-1-3 &&
"$capture_dir/capture" --capture-1-3 8 "$capture_dir/level.f32"
```

Check the level take for clean, unclipped TR1 pulses and XZ clicks on their respective channels. Then run the full take in the same Terminal with steady playback. This example is for 120 BPM. Use a fresh filename for every take.

```sh
"$capture_dir/capture" --capture-1-3 70 "$capture_dir/120-take.f32" &&
test "$(stat -f %z "$capture_dir/120-take.f32")" -eq 24696000
```

Expect `Saved 3087000 continuous stereo frames` and 24,696,000 bytes. `CAPTURE READY` means frames have started arriving. A start error, render failure, discontinuity or incomplete recording invalidates the take. For TR1 versus TR2 on LINE 1/2, use `--probe` and `--capture`. Score the accepted take against the expected beat grid before reporting timing.
