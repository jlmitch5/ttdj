# TeletypeDJ planning index

[Documentation index](../docs/README.md) · [Project instructions](../AGENTS.md) · [Current work plan](20261220-072939-teletype-dj-deck-monitor-clock-outputs-and-pitch.md)

Plans preserve dated proposals and stop points. They do not supersede current documentation: where behavior is described in `docs/`, the guide is authoritative. Links into `../build/` are local-only evidence and may not exist in a fresh checkout.

## Active

| Plan | Status | Outcome or successor |
| --- | --- | --- |
| [CV1 DAC output refresh fix](20261224-170706-cv1-dac-output-refresh-fix.md) | Active · 2026-12-24 | Restore Step 6, add the missing physical DAC refresh, make the harness detect it, and prove CV1 output before reinstalling production. |
| [Deck Monitor clock, outputs and pitch](20261220-072939-teletype-dj-deck-monitor-clock-outputs-and-pitch.md) | Active · updated 2026-12-22 | Completed checkpoints 1–4 for steady audio timing; continue with handoff/WIDE/slow cases, Run/TR4 and pitch. |
| [Deck Monitor release packaging](20261220-112011-deck-monitor-release-packaging.md) | Active · 2026-12-20 | Add audited `v0.1` HEX and ZIP assets through GitHub Releases and link them from the docs. |

## 2026-12-19

| Plan | Status | Outcome or successor |
| --- | --- | --- |
| [Live deck status and telemetry](2026-12-19T165355-teletype-xz-live-status-and-telemetry.md) | Archived | Investigation framing for Auto Master, keys and MT. Its unresolved measurements continue in the active plan. |
| [Deck Monitor firmware and harness](2026-12-19T121155-teletype-dj-deck-monitor-firmware-and-harness.md) | Completed | Produced the current shared Deck Monitor core, browser harness and regression scenarios. |
| [Two-deck diagnostic framework](2026-12-19T120013-teletype-xdj-xz-diagnostic-framework.md) | Completed as design input | Informed the Deck Monitor implementation; live status/telemetry plan carries later evidence questions. |

## 2026-12-18

| Plan | Status | Outcome or successor |
| --- | --- | --- |
| [Two-way Ethernet for standalone song keys](20261218-084902-teletype-bidirectional-ethernet.md) | Partially executed | Stages 8A and parts of 8B ran; standalone IP/metadata lookup remains on [the roadmap](../docs/roadmap.md). |
| [XDJ-XZ clock reliability](20261218-072007-teletype-xdj-xz-clock-reliability.md) | Superseded by Deck Monitor work | Its measurement goals continue in the active plan; Deck Monitor timing is still unmeasured. |

## 2026-12-17

| Plan | Status | Outcome or successor |
| --- | --- | --- |
| [First Ethernet broadcast](20261217-221122-teletype-dj-first-ethernet-broadcast.md) | Executed through Stage 4 | Produced the pinned build, stock backup and first authorized receive-only install. |
| [USB Ethernet bench experiment](20261217-131353-teletype-dj-usb-ethernet-bench.md) | Superseded same day | Replaced by the narrower first-broadcast plan. |
