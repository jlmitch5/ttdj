# Can Teletype host the adapter?

[TeletypeDJ](../README.md) · [Protocol notes](pro-dj-link.md) · [Patch](patch.md)

**Physically, USB-A is the right starting point. No ordinary Ethernet adapter I found works out of the box with stock Teletype.** The adapter converts the wire signal to USB transfers. Teletype still has to initialize that particular device, receive Ethernet frames and recognize the DJ's beat messages.

## The adapter on the dock

Use this one first. On 2026-12-17 the Mac reported one matching USB Ethernet adapter with the CalDigit dock connected. These are observations from macOS System Information and the I/O Registry. They identify the controller family and active USB interface. The retail brand and precise silicon variant are unconfirmed.

| Property | Observed on this Mac |
| --- | --- |
| USB product and controller | USB 10/100/1000 LAN, Realtek RTL8153 family |
| Vendor ID, product ID, device release | `0bda:8153`, `bcdDevice 0x310d` |
| Negotiated USB speed and power allocation | 5 Gb/s, 0.92 W (184 mA). Actual draw was not measured. |
| Active configuration | 2 of 2, AppleUserECM driver |
| Control interface | Interface 0, alternate 0, class/subclass/protocol `02/06/00` (CDC-ECM), one endpoint |
| Data interface | Interface 1, alternate 1, class `0a`, two endpoints |

This gives us a specific driver to try. [Realtek's embedded host documentation](https://aiot.realmcu.com/en/latest/rtos/usb/host/cdc_net/index.html) lists the RTL8153 with CDC-ECM. Realtek also [lists USB 1.1 support for the RTL8153B-VB](https://www.realtek.com/Product/Index?id=4078), a related variant. Neither the family name nor this Mac connection establishes how this particular adapter behaves at **12 Mb/s**.

On Teletype, the [Stage 4 diagnostic](bench-log.md#stage-4-passed-on-run-48) reached `FS OK RX` with the same ECM configuration and data alternate setting at 12 Mb/s. It received three matching broadcasts from the Mac over a direct Ethernet cable.

## Alternatives if the Realtek fails

| Candidate | Evidence | Decision |
| --- | --- | --- |
| [Target dealworthy](https://www.target.com/p/-/A-91257263) | USB-C to RJ45, up to 1 Gbps, UPC 198420077358. No chipset listed. | Skip. A plug converter cannot add driver support. |
| [StarTech USB2100](https://www.startech.com/en-us/products/usb2100), revision 2 | [StarTech's manual, p. 7](https://sgcdn.startech.com/005329/media/sets/USB2100_Manuals/USB2100_Rev2.pdf#page=7) identifies USB-A and ASIX AX88772C. [ASIX](https://www.asix.com.tw/en/product/USBEthernet/High-Speed_USB_Ethernet/AX88772C) specifies USB full-speed support and publishes [driver source](https://github.com/ASIXElectronics/ax88772c-772b-772a-linux-driver). | **Bench candidate only.** Confirm the revision before ordering. This route needs ASIX-specific initialization and frame handling. The Linux driver is a reference. |
| A dongle confirmed to expose CDC-ECM at full speed | The [AX88772E](https://www.asix.com.tw/en/product/USBEthernet/High-Speed_USB_Ethernet/AX88772E) advertises both ECM and NCM. A finished product's USB descriptors determine which interface is actually available. | Prefer ECM if verified on a unit we can get. It offers a standard way to receive Ethernet frames. No particular retail model verified here. |

On a Mac, plug in the adapter and open [System Information](https://support.apple.com/guide/system-information/welcome/mac) → Hardware → USB. Compare with it unplugged. Record the product name, vendor ID, product ID, version and current required. Omit serial numbers and network addresses. A Mac showing 480 Mb/s or 5 Gb/s proves only the speed it negotiated. Check for **12 Mb/s full-speed** operation separately.

## What fits

The [Teletype build](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/module/config.mk#L43-L60) targets the AT32UC3B0512. Its [family datasheet](https://ww1.microchip.com/downloads/en/DeviceDoc/32059s.pdf) and [monome's memory table](https://github.com/monome/libavr32/blob/b37dc3f6c67a796072ae9196551938c9d2863875/README.md#L174-L178) give 96 KiB SRAM, 512 KiB flash and a full-speed USB host. Those are chip totals. The [linker](https://github.com/monome/libavr32/blob/b37dc3f6c67a796072ae9196551938c9d2863875/src/link_uc3b0512.lds#L80-L88) defaults to an 8 KiB stack.

I checked the Intel HEX records in [monome's v5.0.0 release](https://github.com/monome/teletype/releases/tag/v5.0.0). The [release build](https://github.com/monome/teletype/blob/v5.0.0/module/config.mk#L261-L262) overrides the [linker default](https://github.com/monome/libavr32/blob/eb834b98742219d2b5a08e523fc0e5d9000e97ec/src/link_uc3b0512.lds#L277-L282) to reserve 200 KiB at the top of flash.

| Flash region | Address range, end excluded | Size |
| --- | --- | ---: |
| Below the first application record, keep reserved | `0x80000000–0x80002000` | 8 KiB |
| Contiguous application records | `0x80002000–0x8004D400` | 301 KiB |
| Gap before persistent storage | `0x8004D400–0x8004E000` | **3 KiB** |
| Persistent storage allocation | `0x8004E000–0x80080000` | 200 KiB |

To reproduce, extract `teletype/teletype.hex` from the release ZIP, verify each record checksum and combine type 04 upper addresses with type 00 data offsets. The first contiguous span is 308,224 bytes. The next starts at the storage boundary. This measures that release image only. Free runtime RAM and the size of a new build still need measurement.

## A dedicated firmware

Start with a separate application using monome's board support. Keeping the stock Teletype storage allocation leaves a **304 KiB application window** if we replace the old application. [Multipass defaults to a different layout](multipass.md#flash-layout-matters), with 248 KiB for the Teletype application.

- Reuse the [board startup sequence](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/module/main.c#L1194-L1215), timers, USB host, display, controls and [trigger and calibrated CV routines](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/module/main.c#L1042-L1119) as references. Some depend on scene state and need adapting. Keep ii for expanders.
- Leave out the keyboard editor, script interpreter, scene UI, grid and unused USB drivers. Put deck, BPM, lock state, root and mode on the display. A dedicated build trades away stock scripting, so the [musical rules](patch.md) would live in C.
- Preserve the bootloader and recovery path. [Calibration and device settings share flash with scenes](https://github.com/monome/teletype/blob/e390bacdf024f2234e2ade6a4821773b9a80a322/module/flash.c#L60-L91). Before any hardware write, back up scenes, account for calibration separately and check what the flashing tool erases. Reserving addresses in a linker script alone does not preserve their contents.

## First bench experiment

**Question** — Can one selected player drive one pulse per beat without disrupting local timing?

1. **Build offline.** Follow the [upstream build notes](https://github.com/monome/teletype#building). Cross-compile just the [beat decoder](pro-dj-link.md#an-offline-decoder-check) and exercise a known fixture. Compare `avr32-size -A` and linker maps before and after. Budget USB buffers, heap use and peak stack separately.
2. **Bring up one adapter.** The [host driver list](https://github.com/monome/libavr32/blob/b37dc3f6c67a796072ae9196551938c9d2863875/conf/conf_usb_host.h#L14-L19) covers FTDI, HID, storage, MIDI and monome CDC. The [existing CDC code](https://github.com/monome/libavr32/blob/b37dc3f6c67a796072ae9196551938c9d2863875/src/usb/cdc/uhi_cdc.c#L68-L93) matches a generic data interface. Avoid having it claim the Ethernet interface. For ECM, select the data interface and enable [broadcast reception](https://github.com/torvalds/linux/blob/master/drivers/net/usb/cdc_ether.c). For ASIX, follow the exact chip's driver. Verify power draw against the module and case. The software's 500 mA limit is no measurement of available power. [USB hubs are unsupported](https://monome.org/docs/teletype/).
3. **Receive only.** Use a wired switch and one playing deck. Count completed Ethernet frames, valid beat messages and selected-deck beats separately on the display. A link light only verifies the cable side. Start with untagged IPv4 and UDP broadcasts. A receive-only filter can avoid a full TCP/IP stack.
4. **Listen and measure.** Use a correctly gridded 120 BPM track. Expect 500 ms between pulses. Record a deck click and rack output together for 32 bars in 4/4. Check for 128 pulses, measure offset and timing variation, then move the tempo fader, start a second deck and unplug the network. Check [hold and resync](patch.md#playing-through-a-disconnect) separately.

| Bench log | Observed |
| --- | --- |
| Adapter, revision, VID/PID, USB mode, allocation | Realtek RTL8153, `0x310d`, `0bda:8153`, ECM at 5 Gb/s on Mac, 184 mA allocated |
| Full-speed USB setup | Passed. Configuration 2, control 0, data 1 alternate 1, endpoint IN 1, 64-byte packets |
| Broadcast reception | Passed on run 48. Three sent, MATCH 3, SEQ 3, DROP 0 |
| Deck and mixer | Pioneer XDJ-XZ, firmware 1.26 and rekordbox USB export in the Stage 7 test. Teletype revision unrecorded |
| Template build size and linker RAM allocation | [Measured in Stage 1](stage-1-build.md#verified-baseline) |
| DJ Link beat reception | [Both XDJ-XZ decks](bench-log.md#2026-12-18--xdj-xz-live-deck-check-passed), play/pause and tempo changes reported |
| Trigger counts | Synthetic TR1 8, TR2 2. Live snapshot TR1 71, TR2 18 |
| Peak runtime RAM, offset, jitter, drift, live reconnect behavior | Unmeasured |
