# ttdj · A DJ clock for monome Teletype

Turn a [monome Teletype](https://monome.org/docs/teletype/) into a Eurorack clock that follows a Pioneer DJ deck. Plug a compatible USB Ethernet adapter into Teletype, connect it to PRO DJ LINK, and turn the knob to pick a player. **TR1 pulses on every accepted beat. TR2 pulses on beat one.** The clock works without a laptop.

> **Built agentically with OpenAI Codex.** The project owner directed the work, operated the rack and decks, and reported physical observations. Codex researched the protocols, wrote code and documentation, ran tests, assisted with firmware builds and bench procedures, and analyzed recordings. The same agent reviewed the code for this publication. Independent review is welcome, especially before flashing hardware.

![Horizontal browser simulation of Teletype showing player two, its tempo and both trigger lamps lit](docs/images/teletype-harness.png)

**Experimental replacement firmware for Teletype.** This takes the place of the stock script editor and interpreter. The rack makes the sound. The long-term goal is to play two parts alongside a DJ set, with percussion and melody on separate mixer channels. Today the outputs provide timing. The two voices and pitch CV are still on the [roadmap](docs/roadmap.md).

## Try it without a rack

Start with the [offline setup](docs/getting-started.md). The browser harness runs the C beat decoder, trigger timer, player selector and OLED renderer in WebAssembly. It includes [1,050 beat packets](tests/fixtures/replay.csv) from six XDJ-XZ takes, plus two synthetic bars. No deck, audio interface or VCV Rack installation is required.

1. Press **Play** in **Two decks**, then switch between P1 and P2. Both decks are playing at the opening cue.
2. Choose **4-beat loop** and step through packets 12 and 13. The XZ sent beat one twice, about 3 ms apart. Only the first fires the gates.
3. Try **Pause & resume**. The screen holds the last tempo while the clock goes quiet.

The [harness guide](docs/harness.md) covers the controls and tests. The [decoder](src/frame.c), [pulse generator](src/pulse.c), [USB Ethernet implementation](src/ecm.c) and [host simulations](tests/host.c) are useful starting points for other embedded instruments.

## What works on hardware

| Function | Evidence and limits |
| --- | --- |
| Beat clock | [Both built-in decks of an XDJ-XZ](docs/bench-log.md#2026-12-18--xdj-xz-live-deck-check-passed) followed play, pause and tempo changes. The firmware listens for 96-byte PRO DJ LINK beat broadcasts on UDP 50001. It accepts player numbers 1–6. Only P1 and P2 were tested with decks. |
| Trigger outputs | TR1 marks each beat. TR2 joins it on beat 1. Each pulse lasts ten nominal millisecond ticks, with a shared 50-tick guard against duplicates. Missing packets leave gaps. TR3, TR4 and CV1–4 stay at zero. |
| Bidirectional Ethernet | The Teletype USB host receives **and transmits raw Ethernet frames** through CDC-ECM. A [physical round trip](docs/bench-log.md#stage-8b--mac-captured-the-first-teletype-ethernet-request) and a [follow-up diagnostic report](docs/stage-8b-bench.md) succeeded on an isolated cable to a Mac. Details below. |
| Track key | An [optional macOS helper](docs/stage-7-key.md) retrieved B minor for deck 2 from deck 1’s USB media. Teletype displayed `10A Bm`. With Master Tempo unknown, the pitch-adjusted value is conditional. Standalone metadata lookup remains open. |

### The adapter that worked

The tested unit identified as **USB 10/100/1000 LAN, Realtek RTL8153 family**, USB vendor and product IDs `0bda:8153`, device release `0x310d`. The retail brand and exact silicon suffix are unconfirmed. The important property is that this unit exposes **CDC-ECM at USB full speed (12 Mb/s)** on Teletype. Its gigabit rating describes the Ethernet side.

The working configuration was **2**, control interface **0**, data interface **1**, alternate **1**, with 64-byte bulk endpoints IN 1 and OUT 2. The firmware discovers descriptors. A matching product name alone doesn’t guarantee the same USB configuration. See the [adapter investigation](docs/usb-ethernet.md) before buying hardware.

```text
XDJ-XZ LINK (EXTENSION) ── Ethernet ── RTL8153 USB-A ── Teletype
                                                         ├── TR1 → beat
                                                         └── TR2 → downbeat
```

### What bidirectional means here

The default **Stage 8A** build starts with broadcast reception and leaves transmission disabled. The **Stage 8B I1** bench build starts passive and recognizes a specific addressed test offer. On the isolated link the Mac sent a 60-byte offer, Teletype sent a 64-byte request, and the Mac returned a 65-byte reply. A separate poll can retrieve a 64-byte report. The test uses experimental EtherType `0x88b5`. The [source patch](patches/teletype.patch) and [protocol notes](docs/stage-8b-bench.md) cover the USB transfer and scheduling work that made this possible.

The separate Mac helper handles player presence and track queries. Teletype does not yet join as a PRO DJ LINK player, run a general TCP/IP stack or query a deck’s database directly. Repeated transmit traffic and timeouts under load still need hardware testing. Keep the bench protocol on an isolated link.

### How close is the clock?

At 120 and 127 BPM the [I1 hardware recordings](docs/bench-log.md#stage-8b--i1-trigger-timing) captured every expected beat and downbeat in four 32-bar takes, two passive and two with one exchange each. In a [separate deck 2 comparison](docs/bench-log.md#stage-8b--deck-2-audio-alignment), the electrical TR1 edge led the XZ audio click by a median **15.66 ms at 120 BPM** and **13.75 ms at 127 BPM**. The lead varied, especially at 127 BPM. A sound module’s attack adds its own delay.

## Before connecting hardware

Start offline. The raw build includes startup records, and a flash operation can erase scenes, calibration and settings. Preserve the bootloader and make verified backups. The [bench log](docs/bench-log.md) records a specific device’s history. Recovery from those backups has not been tested. An intermittent `ERR VBUS 1` at startup remains unexplained. Stop on that indication with the adapter disconnected. No flashable binary is distributed here.

## Project guide

- [Getting started](docs/getting-started.md) covers the pinned source tree, local tests, browser build and separate Mac tools.
- [Code review](docs/review.md) records corrections, test coverage and open issues. [Clock reliability](docs/clock-reliability.md) explains what to measure next.
- [Bench log](docs/bench-log.md) and [test data](docs/test-data.md) separate physical measurements, simulations and private build artifacts.
- [Protocol notes](docs/pro-dj-link.md), [Multipass notes](docs/multipass.md) and [standalone lookup design](docs/bidirectional-ethernet.md) explain the implementation choices.
- [Original musical patch](docs/patch.md) and [roadmap](docs/roadmap.md) describe where this could go.

Reports from other adapters are particularly useful. Please include the product, VID:PID, device release, full-speed descriptors if known, firmware variant and observed behavior. Remove MAC addresses, serial numbers, network captures and private media details from reports.

## Thanks and licensing

Thank you to **monome** and the Teletype contributors, **scanner-darkly** for Multipass, **Dewb** for monome-build and monome-rack, **Deep Symmetry** for documenting PRO DJ LINK, and **key2** for libdjlink. Their work made the hardware port, simulator and key experiment practical. More projects and individual credits are in [Acknowledgments and upstream licenses](THIRD_PARTY.md).

Original TTDJ code and documentation use the [MIT License](LICENSE). Upstream patch material keeps its own terms, including GPLv2 and Atmel-specific conditions. Read the [distribution notes](THIRD_PARTY.md#distribution) before sharing a compiled build. This is an independent community experiment.
