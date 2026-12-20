# TeletypeDJ USB Ethernet bench experiment

[Research notebook](../README.md) · [Hardware and firmware constraints](../docs/usb-ethernet.md)

## First bench experiment

**Question** — Can one selected player drive one pulse per beat without disrupting local timing?

1. **Build offline.** Follow the [upstream build notes](https://github.com/monome/teletype#building). Cross-compile just the [beat decoder](../docs/pro-dj-link.md#an-offline-decoder-check) and exercise a known fixture. Compare `avr32-size -A` and linker maps before and after. Budget USB buffers, heap use and peak stack separately.
2. **Bring up one adapter.** The [host driver list](https://github.com/monome/libavr32/blob/b37dc3f6c67a796072ae9196551938c9d2863875/conf/conf_usb_host.h#L14-L19) covers FTDI, HID, storage, MIDI and monome CDC. The [existing CDC code](https://github.com/monome/libavr32/blob/b37dc3f6c67a796072ae9196551938c9d2863875/src/usb/cdc/uhi_cdc.c#L68-L93) matches a generic data interface. Avoid having it claim the Ethernet interface. For ECM, select the data interface and enable [broadcast reception](https://github.com/torvalds/linux/blob/master/drivers/net/usb/cdc_ether.c). For ASIX, follow the exact chip's driver. Verify power draw against the module and case. The software's 500 mA limit is no measurement of available power. [USB hubs are unsupported](https://monome.org/docs/teletype/).
3. **Receive only.** Use a wired switch and one playing deck. Count completed Ethernet frames, valid beat messages and selected-deck beats separately on the display. A link light only verifies the cable side. Start with untagged IPv4 and UDP broadcasts. A receive-only filter can avoid a full TCP/IP stack.
4. **Listen and measure.** Use a correctly gridded 120 BPM track. Expect 500 ms between pulses. Record a deck click and rack output together for 32 bars in 4/4. Check for 128 pulses, measure offset and timing variation, then move the tempo fader, start a second deck and unplug the network. Check [hold and resync](../docs/patch.md#playing-through-a-disconnect) separately.

| Bench log | Observed |
| --- | --- |
| Adapter model, revision, VID/PID, USB mode, current | Unknown |
| Teletype revision, deck and mixer models, player firmware, media source | Unknown |
| Build size, RAM margin, received frames and beats | Untested |
| Pulse count, offset, jitter, drift, reconnect behavior | Untested |
