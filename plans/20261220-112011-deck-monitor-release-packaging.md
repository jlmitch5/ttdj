# Deck Monitor release packaging plan · 2026-12-20

**Goal** — Publish an audited, application-only Deck Monitor firmware through GitHub Releases and make the latest download reachable from the docs site. Version the first release as `v0.1`.

**Scope** — Add a tag-triggered workflow that fetches the pinned Multipass and libavr32 sources, runs Deck Monitor tests, builds with the pinned AVR32 image, audits the application-only HEX, packages a standalone HEX and a ZIP containing `flash.sh`, and creates the release. Link the stable asset URLs from the current documentation.

**Safety and limits** — The workflow does not flash hardware. The release script must warn that erase removes application, settings, scenes and calibration, and that backup/recovery is the user’s responsibility. No physical timing or VBUS claim is added. The release remains subject to the combined-license review in `THIRD_PARTY.md`.

**Done when** — `v0.1` can be pushed to trigger a reproducible release; the docs expose the latest ZIP and HEX links; packaging is verified locally; and workflow syntax and documentation checks pass. Publishing still requires explicit authorization.

## Checkpoint · 2026-12-20

Implemented the tag-triggered release workflow, stable asset names, docs links, safety warnings and package script. A fresh pinned export passed the Deck Monitor native suite, the pinned AVR32 build, and the application image audit. The audited HEX has SHA-256 `b5767d01d1d1b9538b9bc4440cb048bb2a8246d410df2e8804bc27ca8188a4ee`; the final local test ZIP has SHA-256 `f128932c407e1656a6406536e06fca07b5ff5f6ada1ab98361694a42ab46028c`. Packaging, checksums, a mocked non-hardware `flash.sh` run, workflow YAML parsing, documentation checks and the generated Pages link checks passed.

Remaining: review and commit the changes, then explicitly authorize pushing the `v0.1` tag. The live GitHub Actions release and the resulting `releases/latest/download` URLs remain unverified until that publication runs.
