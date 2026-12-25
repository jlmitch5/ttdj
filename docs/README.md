# TeletypeDJ documentation index

[Repository front door](../README.md) · [Project instructions](../AGENTS.md) · [Planning history](../plans/README.md)

This index is the front door for durable documentation. Routine operation appears first. Evidence and design background follow. Historical records preserve dated proposals and installed-image statements; they are not the current firmware unless explicitly labeled current.

**Firmware:** [Download the latest Deck Monitor ZIP](https://github.com/jlmitch5/ttdj/releases/latest/download/ttdj-deck-monitor.zip) · [HEX only](https://github.com/jlmitch5/ttdj/releases/latest/download/ttdj-deck-monitor.hex) · [Releases](https://github.com/jlmitch5/ttdj/releases). The initial release is **v0.1**; these links point to the latest published release. Flashing erases application data, scenes and calibration; make a verified backup first.

## Routine context

| Guide | Status | Read this when… |
| --- | --- | --- |
| [Getting started](getting-started.md) | Current setup and build workflow | you need pinned sources, the browser harness, firmware-build prerequisites or Mac helper setup. |
| [Offline Deck Monitor and I1 harness](harness.md) | Current simulator | you need harness controls, scenario meanings, OLED help or provenance for a replay. |
| [PRO DJ LINK](pro-dj-link.md) | Current protocol and Mac relay | you are decoding beats, running `key-bridge --monitor`, or interpreting Auto Master and display reports. |
| [Roadmap](roadmap.md) | Current open work | you need to know what is measured, deferred or still to build. |

## Measurements and evidence

| Guide | Status | Read this when… |
| --- | --- | --- |
| [Test data](test-data.md) | Evidence index | you need the source and location of a capture, replay or measurement before using it. |
| [Bench log](bench-log.md) | Dated evidence log | you need a physical observation, installed-image history or a deep link to a specific bench run. |
| [Clock reliability](clock-reliability.md) | Current measurement method | you are designing or reviewing an audible or electrical timing test. |

The last verified hardware image is the **CV1 DAC-refresh production build**, recorded on **2026-12-24** in [the bench log](bench-log.md#2026-12-24--cv1-dac-refresh-confirmed-on-hardware). A fixed 5 V test changed oscillator pitch, confirming the physical DAC path. The fixed production image was then installed and fully read back. Checkpoint 4 remains the last audio-aligned TR1 timing evidence, from **2026-12-22**. A USB voltage meter was not available.

The current source has **TR3 Run** from the selected deck's transport and **CV1** from its analyzed key and pitch estimate. CV1 uses the proposed Doepfer A-110 range-zero convention: 0 V at C1, C4 at 3.000 V and A4 at 3.750 V. CV2–CV4 remain at zero. Native, browser and AVR32 evidence cover the physical DAC refresh requirement. The owner has confirmed that CV1 drives an oscillator; absolute voltage, tracking and settling measurements remain open.

## Design background

| Guide | Status | Read this when… |
| --- | --- | --- |
| [Two playable parts](patch.md) | Musical and patch design | you need the intended rack arrangement, disconnect behavior or performance context. |
| [Multipass for Teletype and White Whale](multipass.md) | Porting and board design | you need to understand why Multipass and libavr32 were selected. |
| [USB Ethernet](usb-ethernet.md) | Adapter investigation | you are choosing hardware or comparing a Realtek adapter’s descriptors and limits. |
| [Two-way Ethernet for standalone song keys](bidirectional-ethernet.md) | Standalone lookup design | you need the staged plan for IP, status and metadata readback on Teletype. |

## Historical decisions and reproduction

| Record | Status | Read this when… |
| --- | --- | --- |
| [First Ethernet broadcast plan](first-broadcast-plan.md) | Historical plan · 2026-12-17 · build-only | you need the original offline-to-bench sequence and safety boundaries. |
| [Stage 7 receive path review](one-way-review.md) | Historical review · pre-publication | you need known receive-path risks and the corrections made before publication. |
| [Public source review](review.md) | Historical review · 2026-12-18 | you need the publication-time code and test assessment. |
| [Stage 1 build](stage-1-build.md) | Historical reproduction · 2026-12-17 · baseline image | you need the pinned VM/toolchain or byte-reproducible baseline procedure. |
| [Stage 2 build](stage-2-build.md) | Historical variant · installed 2026-12-17 · Stage 2 | you need the first receive-only diagnostic and its image-audit rules. |
| [Stage 5 beats](stage-5-beats.md) | Historical variant · installed 2026-12-17 · Stage 5 | you need the two-bar OLED and synthetic beat decoder checkpoint. |
| [Stage 6 clock](stage-6-clock.md) | Historical variant · installed 2026-12-17 · Stage 6 | you need the first single-deck clock and live-deck check. |
| [Stage 7 key](stage-7-key.md) | Historical variant · installed 2026-12-18 · Stage 7 | you need the original Mac metadata lookup and key display. |
| [Stage 8A Ethernet](stage-8a-ethernet.md) | Historical build-only · 2026-12-17–18 · Stage 8A | you need independent USB OUT scheduling and its offline audit. |
| [Stage 8B bench](stage-8b-bench.md) | Historical variant · I1 line through 2026-12-19 · not Deck Monitor | you need the isolated raw-frame exchange, R1/H1/I1 history or earlier trigger measurements. |
