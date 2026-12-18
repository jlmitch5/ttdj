# Multipass for Teletype and White Whale

[TeletypeDJ](../README.md) · [Adapter measurements](usb-ethernet.md#the-adapter-on-the-dock) · [Patch](patch.md)

**Use [Multipass][mp] for a dedicated Teletype application. Keep White Whale running its original sequencer for the first experiment.** This puts the network, display and tempo controls on the larger processor. White Whale can still run its grid patterns and generate a separate percussion part even if we never build custom firmware for it.

The diagram is a proposed future patch. **On [Stage 6](stage-6-clock.md) use TR1 for the White Whale clock.** TR2 marks downbeats, TR3 stays low and pitch CV is inactive.

```text
Deck → Ethernet switch → Realtek adapter → Teletype
                                           ├─ TR 3 → White Whale CLOCK IN → drum triggers → CH 3 voice
                                           └─ CV 1 + TR 2 → pitched voice and envelope → CH 4 voice
```

At 120 BPM start with a pulse every 500 ms. A 16-step White Whale loop then spans four bars of 4/4. Switch to a pulse every 125 ms for a one-bar loop. The [White Whale manual][wwclock] describes how an external clock drives each step. A clock cable carries timing alone. Check the step offset on restart and use the grid to cue the first step.

## What the two targets share

| Multipass board definitions | [Teletype][tt] | [White Whale][ww] |
| --- | --- | --- |
| AVR32 part and build target | UC3B0512, `multipass_tt.hex` | UC3B0256, `multipass_ww.hex` |
| RAM / flash | 96 / 512 KiB | 32 / 256 KiB |
| Local controls | 1 knob, 1 CV input, 8 trigger inputs, OLED | 2 knobs, dedicated clock in and out, no OLED |
| Outputs | 4 CV, 4 gates | 2 CV, 4 gates, plus clock |
| Default stack / persistent flash | 8 / 256 KiB | 4 / 128 KiB |
| Application space after 8 KiB startup reservation | 248 KiB | 120 KiB |

Multipass is a framework for building replacement firmware. It supplies startup, an event loop and [timers, CV, gates, grid, ii and display functions][api]. Each module gets a separate binary. A custom White Whale image would replace the existing sequencer. It would make sense if we want a new grid instrument or a different response to clock and key changes.

For a shared codebase, put subdivision, hold, resync, scale and pattern logic in `src/engine.c`. Use `src/control.c` for the physical inputs and outputs, following the [template][template]. On Teletype, convert selected-deck beats into clock events. A custom White Whale build could feed the same engine from [external clock events][clock] instead. Keep Ethernet and the OLED out of that smaller build.

The framework has helpers for [TXo, TXi and Just Friends][ii]. The stock Teletype scripting language and its `WW.*` operators do not come along automatically. A clock cable avoids depending on new ii code for White Whale.

## Where USB Ethernet fits

Multipass pins its own [libavr32 revision][library]. Its [USB driver list][uhi] lacks an Ethernet driver, and the stock [host configuration selector][conf] defaults to configuration 1. The adapter on the Mac uses **configuration 2**, with the data interface on **alternate setting 1**.

1. Read the full-speed descriptors. Check that the adapter exposes an Ethernet control interface (`02/06`) paired with a CDC data interface (`0a`). If it cannot enumerate at 12 Mb/s, stop there.
2. Select the matching configuration. The [host invokes each registered driver][dispatch], and the [existing monome CDC driver][cdc] tests for class `0a` alone. Exclude ECM from that match so only the new driver claims its endpoints.
3. Activate the data alternate setting, enable broadcast reception and queue bulk reads. Count frames first, then [validated beat messages](pro-dj-link.md#decode-a-beat). Timestamp arrival and pass compact beat events to the controller. Use local timers for output edges.

The [diagnostic driver](../src/ecm.c) implements USB Ethernet below the Multipass app API. [Run 48](bench-log.md#stage-4-passed-on-run-48) confirmed reception of three test broadcasts. DJ Link beat decoding and musical scheduling remain open.

## Flash layout matters

The [Teletype][ttld] and [White Whale][wwld] linker scripts reserve half of flash for persistent data by default. Both use the [8 KiB startup offset][boot]. The [Stage 1 Teletype build](stage-1-build.md#verified-baseline) measures the flash and RAM footprint after linking.

In particular, Multipass places Teletype's persistent region at `0x80040000`. [Stock Teletype v5](usb-ethernet.md#what-fits) has program data there and starts its persistent region at `0x8004E000`. The [template initializes presets][template] on [first boot][first], and the supplied [flash script][flash] begins with an erase. Before a hardware trial, back up scenes and calibration separately, confirm recovery, and keep the first test application from writing presets. Disabling preset writes alone does not protect against a flash erase.

## Verification on 2026-12-17

In a temporary directory I inspected Multipass `6616e9d` with its pinned libavr32 `591194c` and copied the unmodified template into the parent project's `src/` directory. Both Make dry runs succeeded. Each selected the shared controller and engine, the correct MCU, the matching linker script and the expected HEX output name.

```sh
# From a project with src/ and multipass/ side by side
make -n -C multipass/monome_euro/teletype
make -n -C multipass/monome_euro/whitewhale
```

These initial checks resolved build commands only. A subsequent [Stage 1 build](stage-1-build.md) compiled and verified the Teletype target in Podman. Use separate clean build trees for the two boards because they share object paths and use different CPU flags. The [pinned build workflow][workflow] shows the Linux toolchain and includes both boards.

[mp]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/README.md
[tt]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/monome_euro/teletype/module.h#L13-L58
[ww]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/monome_euro/whitewhale/module.h#L13-L58
[wwclock]: https://monome.org/docs/whitewhale/
[api]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/interface.h
[ii]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/interface.h#L562-L712
[template]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/src_template/control.c#L43-L78
[clock]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/monome_euro/main.c#L1182-L1206
[first]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/monome_euro/main.c#L1651-L1655
[flash]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/monome_euro/teletype/flash.sh
[workflow]: https://github.com/scanner-darkly/multipass/blob/6616e9d1fe5c523958625b69e1f32a3f6c46466c/github_actions/build_firmware.yml#L25-L50
[library]: https://github.com/monome/libavr32/tree/591194c40232d16407e149a19cf38ef0db7ccb76
[uhi]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/conf/conf_usb_host.h#L14-L19
[conf]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/asf/common/services/usb/uhc/uhc.c#L66-L68
[dispatch]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/asf/common/services/usb/uhc/uhc.c#L697-L714
[cdc]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/usb/cdc/uhi_cdc.c#L76-L93
[ttld]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/link_uc3b0512.lds#L60-L88
[wwld]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/src/link_uc3b0256.lds#L60-L88
[boot]: https://github.com/monome/libavr32/blob/591194c40232d16407e149a19cf38ef0db7ccb76/asf/avr32/utils/startup/trampoline_uc3.h#L52-L53
