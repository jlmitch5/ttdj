# ttdj · A DJ clock for monome Teletype

**[Play the two-deck simulator](https://jlmitch5.github.io/ttdj/)** · [Download Deck Monitor firmware](https://github.com/jlmitch5/ttdj/releases/latest/download/ttdj-deck-monitor.zip) · [Documentation index](docs/README.md) · [Harness guide](docs/harness.md) · [Build from source](docs/getting-started.md)

Turn a [monome Teletype](https://monome.org/docs/teletype/) into a Eurorack clock that follows either deck of a Pioneer XDJ-XZ. Deck Monitor keeps the rack running across missed beats and corrects phase gradually when the signal returns. **TR1 pulses every quarter note. TR2 marks beat one.**

Use the knob to select **P1**, **Auto Master** or **P2**. Manual beat following works without a computer. Auto Master, transport and analyzed keys use the [Mac relay](docs/pro-dj-link.md#auto-master). Tap the front button to match the selected deck’s Master Tempo light.

> **Built agentically with OpenAI Codex.** The project owner directed the work, operated the rack and decks, and reported physical observations. Codex researched the protocols, wrote code and documentation, ran tests, assisted with firmware builds and bench procedures, and analyzed recordings. The same agent reviewed the code for this publication. Independent review is welcome, especially before flashing hardware.

![Deck Monitor showing P1 and P2 side by side with P2 selected and Master Tempo off](docs/images/teletype-harness.png)

**Experimental replacement firmware for Teletype.** This takes the place of the stock script editor and interpreter. The rack makes the sound. The long-term goal is to play two parts alongside a DJ set, with percussion and melody on separate mixer channels. Today the outputs provide timing and a first selected-key CV1 reference. The two complete voices, calibrated pitch and hardware validation are still on the [roadmap](docs/roadmap.md).

## Try it without a rack

Open the [GitHub Pages harness](https://jlmitch5.github.io/ttdj/) in a browser. Choose **Download offline HTML** in the footer for a self-contained copy. The page runs the C clock, decoder and OLED renderer in WebAssembly with simulated hardware. It includes [1,050 recorded beat packets](tests/fixtures/replay.csv) and synthetic test scenarios.

1. In **Both decks playing**, tap **MT** beside the USB port. At +5.10%, P2 changes from Bm to Cm −14c. Press **Play** to see the pitch reference glide.
2. Choose **Auto Master handoff**. Watch the rack follow P1 → P2 → P1 through conflicting master reports and signal loss.
3. Try **P2 beats lost** in Deck Monitor, then switch to **I1** at the same time. Compare the trigger lanes during the four-second gap.

The [harness guide](docs/harness.md) explains the controls, hover help and regression scenarios. Start with the [clock](src/clock.c), [deck state](src/decks.c), [OLED](src/monitor.c) and [browser tests](tests/monitor_browser.py) to explore the implementation.

## Build the documentation site locally

From the repository root, run `make docs-preview`. It builds and checks the Pages-shaped site, then starts a local server. This requires the harness file `build/harness/TeletypeDJ.html`; if it is missing, build it using [Getting started](docs/getting-started.md#2-build-the-browser-harness). Open [the local harness](http://127.0.0.1:8000/) or [the local documentation index](http://127.0.0.1:8000/docs/), and stop the server with Ctrl-C. If port 8000 is occupied, use `make docs-preview DOCS_PORT=8001`. Run `make docs` to build and check without starting the server. Both targets are defined in the [Makefile](Makefile).

## What works on hardware

| Function | Evidence and limits |
| --- | --- |
| Two-deck clock | The owner tested both XDJ-XZ decks, signal interruption and sustained playback. Deck Monitor listens for classic beat broadcasts on UDP 50001 and maintains its own oscillator. |
| Trigger and CV outputs | TR1 and TR2 use ten nominal millisecond ticks per pulse. The clock continues through missing packets and pauses on the stock XZ relay. TR3 Run follows the selected deck's fresh transport. TR4 and CV2–CV4 stay at zero. CV1 follows the selected key and MT-off speed estimate; a fixed 5 V test and the production DAC path have moved an oscillator on hardware. Absolute voltage calibration and tracking measurements remain open. |
| Deck display | The Mac relay supplies beat master, transport and analyzed keys for tracks on the XZ’s USB media. The two OLED columns track separate decks. |
| Master Tempo | [The owner tested the front button](docs/bench-log.md#deck-monitor-and-local-master-tempo). A star marks a local setting. Both start on. Match them to the XZ lights manually. In Auto a press targets the current master and is ignored when ownership is unclear. |
| Bidirectional Ethernet | A separate [I1 bench build](docs/stage-8b-bench.md) exchanged raw Ethernet frames on an isolated cable. Deck Monitor is receive-only. |

### The adapter that worked

The tested unit identified as **USB 10/100/1000 LAN, Realtek RTL8153 family**, USB vendor and product IDs `0bda:8153`, device release `0x310d`. The retail brand and exact silicon suffix are unconfirmed. The important property is that this unit exposes **CDC-ECM at USB full speed (12 Mb/s)** on Teletype. Its gigabit rating describes the Ethernet side.

The working configuration was **2**, control interface **0**, data interface **1**, alternate **1**, with 64-byte bulk endpoints IN 1 and OUT 2. The firmware discovers descriptors. A matching product name alone doesn’t guarantee the same USB configuration. See the [adapter investigation](docs/usb-ethernet.md) before buying hardware.

```text
XDJ-XZ LINK (EXTENSION) ── Ethernet ── RTL8153 USB-A ── Teletype
                                                         ├── TR1 → beat
                                                         └── TR2 → downbeat
```

For the relay setup, connect the Mac to the XZ’s LINK (EXTENSION) port and Teletype’s adapter to the spare LINK CH4 port. See [Mac setup](docs/getting-started.md#optional-mac-key-helper).

### What bidirectional means here

The default **Stage 8A** build starts with broadcast reception and leaves transmission disabled. The **Stage 8B I1** bench build starts passive and recognizes a specific addressed test offer. On the isolated link the Mac sent a 60-byte offer, Teletype sent a 64-byte request, and the Mac returned a 65-byte reply. A separate poll can retrieve a 64-byte report. The test uses experimental EtherType `0x88b5`. The [source patch](patches/teletype.patch) and [protocol notes](docs/stage-8b-bench.md) cover the USB transfer and scheduling work that made this possible.

The separate Mac helper handles player presence and track queries. Teletype does not yet join as a PRO DJ LINK player, run a general TCP/IP stack or query a deck’s database directly. Repeated transmit traffic and timeouts under load still need hardware testing. Keep the bench protocol on an isolated link.

### How close is the clock?

In the 120 BPM simulator test with four seconds of missing beats, Deck Monitor produced 25 beats and 7 downbeats. I1 produced 17 and 5. Over five minutes at 127 BPM the simulated Deck Monitor clock stayed within 1 ms of the ideal grid. Physical timing still needs measurement on this build.

At 120 and 127 BPM the [I1 hardware recordings](docs/bench-log.md#stage-8b--i1-trigger-timing) captured every expected beat and downbeat in four 32-bar takes, two passive and two with one exchange each. In a [separate deck 2 comparison](docs/bench-log.md#stage-8b--deck-2-audio-alignment), the electrical TR1 edge led the XZ audio click by a median **15.66 ms at 120 BPM** and **13.75 ms at 127 BPM**. The lead varied, especially at 127 BPM. A sound module’s attack adds its own delay.

## Before connecting hardware

Start offline. The raw build includes startup records, and a flash operation can erase scenes, calibration and settings. Preserve the bootloader and make verified backups. The [bench log](docs/bench-log.md) records a specific device’s history. Recovery from those backups has not been tested. An intermittent `ERR VBUS 1` at startup remains unexplained. Stop on that indication with the adapter disconnected. GitHub Releases distributes the audited application-only image; read the release warnings before flashing.

## Project guide

Start with the [documentation index](docs/README.md). [Project instructions](AGENTS.md) describe the source map, verification commands, bench rules and planning policy.

- [Getting started](docs/getting-started.md) covers the pinned source tree, local tests, browser build and separate Mac tools.
- [Code review](docs/review.md) records corrections, test coverage and open issues. [Clock reliability](docs/clock-reliability.md) explains what to measure next.
- [Bench log](docs/bench-log.md) and [test data](docs/test-data.md) separate physical measurements, simulations and private build artifacts.
- [Protocol notes](docs/pro-dj-link.md), [Multipass notes](docs/multipass.md) and [standalone lookup design](docs/bidirectional-ethernet.md) explain the implementation choices.
- [Original musical patch](docs/patch.md) and [roadmap](docs/roadmap.md) describe where this could go.
- [Planning history](plans/README.md) preserves dated proposals and records the active work plan.

Reports from other adapters are particularly useful. Please include the product, VID:PID, device release, full-speed descriptors if known, firmware variant and observed behavior. Remove MAC addresses, serial numbers, network captures and private media details from reports.

## Thanks and licensing

Thank you to **monome** and the Teletype contributors, **scanner-darkly** for Multipass, **Dewb** for monome-build and monome-rack, **Deep Symmetry** for documenting PRO DJ LINK, and **key2** for libdjlink. Their work made the hardware port, simulator and key experiment practical. More projects and individual credits are in [Acknowledgments and upstream licenses](THIRD_PARTY.md).

Original TTDJ code and documentation use the [MIT License](LICENSE). Upstream patch material keeps its own terms, including GPLv2 and Atmel-specific conditions. Read the [distribution notes](THIRD_PARTY.md#distribution) before sharing a compiled build. This is an independent community experiment.
