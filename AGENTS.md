# TeletypeDJ project instructions

[Repository front door](README.md) · [Documentation index](docs/README.md) · [Planning index](plans/README.md)

## Source map

- `src/frame.c` — Ethernet/IPv4/UDP validation and classic beat parsing.
- `src/ecm.c` — USB CDC-ECM setup, receive sessions, broadcast filtering and power-fault state.
- `src/decks.c` — per-deck observations, freshness, transport, Auto Master selection and key state.
- `src/clock.c` — selected-deck oscillator, phase lock/hold/slew and TR1/TR2 scheduling.
- `src/monitor.c` — Deck Monitor OLED model and rendering.
- `src/diagnostic.c` — firmware main loop, foreground service and pin/output behavior.
- `src/key.c` — local Master Tempo and pitch/key calculations.
- `src/pulse.c` — legacy I1 pulse path kept as an offline comparison.
- `tests/` — native C tests, browser tests and reusable fixtures. `tests/fixtures/monitor.json` plus `tools/harness/scenarios.py` define synthetic scenarios.
- `tools/` — source export, native tests, AVR32 build/audit, browser build, Mac relay and bench helpers.
- `docs/` — durable operating, evidence and historical guides. Start with [the documentation index](docs/README.md).
- `plans/` — dated planning history and the current plan. Do not treat older plans as current behavior.
- `build/` — ignored local exports, images, captures and per-run evidence. Do not commit or package it wholesale.

## Commands

Use a fresh pinned export; do not edit or reuse a stale export.

```sh
tree=$(bash tools/prepare.sh build/upstream/multipass "$PWD/build")
bash tools/test.sh "$tree" --deck-monitor
python3 -B tools/harness/build.py --tree "$tree"
python3 -B tests/harness.py --tree "$tree"
```

## Build the local documentation site

From the repository root, run `make docs-preview`. The target installs Markdown 3.9 in `.venv`, copies the built harness into `build/site/`, renders and checks the selected documentation pages, then starts the local server. If `build/harness/TeletypeDJ.html` is missing, build the harness using [Getting started](docs/getting-started.md#2-build-the-browser-harness) first. Open `http://127.0.0.1:8000/` for the harness or `http://127.0.0.1:8000/docs/` for the documentation index; stop the server with Ctrl-C. If port 8000 is occupied, use `make docs-preview DOCS_PORT=8001`. Run `make docs` to build and check without starting the server. See [README.md](README.md#build-the-documentation-site-locally).

For an AVR32 application image, use the fresh-export, test, build and audit sequence in [Getting started](docs/getting-started.md#firmware-builds). Pass the same variant flags to test, build and image-check commands. Record the revision, flags, uncommitted diff, hashes and test summaries together.

Preflight the named Podman machine, guest mount and pinned compiler before an AVR32 build. Keep VM start, preflight, build and stop in one host command session so the VM survives through the build. Follow the [builder recovery procedure](docs/getting-started.md#apple-silicon-builder-recovery) for host permission errors and stalled boots. Bound each VM attempt, check the first boot error before retrying, and use a persistent same-path share. Treat Ignition emergency mode as a failed boot and preserve the existing VM and its evidence.

## Firmware and bench rules

- Get explicit authorization for hardware writes, flashing and live network operations. Guide one physical action at a time and wait for the observation.
- Verify the installed image before assigning a measurement to it. Confirm the screen, build identifier and image evidence. Historical I1/Stage 8B timing is not Deck Monitor timing.
- Verify stock backups and the recovery path before an authorized flash. Preserve the bootloader. Never flash raw `multipass_tt.hex`; it contains startup-region records. Use only the audited application image for the intended revision.
- Keep Deck Monitor receive-only and startup outputs low. Do not enable runtime flash writes, raw-frame senders or extra network traffic as part of a routine test.
- Every CV1 update must use the shared `monitor_cv1_update()` path, which sets the DAC target and calls `dac_update_now()` to transmit all four DAC channels over SPI. Keep CV2–CV4 low and startup outputs low. A `dac_set_value_noslew()` call alone is not physical output. After any DAC-path change, prove the physical path with a temporary hardcoded 5 V image before declaring CV1 operational.
- Use the tested full-speed CDC-ECM RTL8153 adapter. For direct beats, connect XDJ-XZ LINK (EXTENSION) to the adapter and Teletype. For the Mac relay, put the Mac on LINK (EXTENSION) and Teletype on spare CH4 LINK, verify the isolated wired interface, leave player numbers 3 and 4 free, quit rekordbox, and run one `key-bridge --monitor` instance.
- Harness tests must distinguish DAC targets from physically transmitted values. A CV test must fail if the physical refresh is omitted; do not treat a target DAC value as proof of voltage.
- Append dated observations to [the bench log](docs/bench-log.md), then add a short pointer to [the evidence index](docs/test-data.md). Do not commit private captures, MAC addresses, generated frames or raw bench logs.

## Documentation and plans

- Keep current setup and operation in [Getting started](docs/getting-started.md), harness controls in [the harness guide](docs/harness.md), relay fields and wiring in [PRO DJ LINK](docs/pro-dj-link.md), open work in [the roadmap](docs/roadmap.md), and measurement evidence in [the test-data index](docs/test-data.md) and [bench log](docs/bench-log.md).
- Reuse those homes. A new durable guide needs a distinct purpose and an entry in [the documentation index](docs/README.md) in the same change.
- Save all TeletypeDJ plans directly in `plans/<YYYYMMDD-HHMMSS>-<descriptive-name>.md`. Update [the planning index](plans/README.md) when creating or superseding a plan. Keep one canonical repository copy; update the existing plan for revisions to the same work.
- Pushes to `main` can publish Pages. Do not push, deploy or publish without explicit authorization.
- Update [the changelog](CHANGELOG.md) whenever behavior, documentation, tooling or verified evidence changes. Add a `## vX.Y — YYYY-MM-DD` section for a release revision; keep the newest section first and record hardware evidence separately from build-lineage claims. The firmware release workflow must use that section as its GitHub Release body.
