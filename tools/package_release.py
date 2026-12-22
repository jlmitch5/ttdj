#!/usr/bin/env python3
"""Package the audited Deck Monitor application for a GitHub release."""
from __future__ import annotations

import argparse
import hashlib
import re
import zipfile
from pathlib import Path

HEX_NAME = "ttdj-deck-monitor.hex"
ZIP_NAME = "ttdj-deck-monitor.zip"
SOURCE_HEX_NAME = "ttdj-deck-monitor-app.hex"
ZIP_TIMESTAMP = (1980, 1, 1, 0, 0, 0)


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def write_text(path: Path, text: str) -> None:
    path.write_text(text, encoding="utf-8", newline="\n")


def add_zip_file(archive: zipfile.ZipFile, path: Path, name: str, mode: int) -> None:
    info = zipfile.ZipInfo(name, ZIP_TIMESTAMP)
    info.compress_type = zipfile.ZIP_DEFLATED
    info.create_system = 3
    info.external_attr = (mode & 0xFFFF) << 16
    archive.writestr(info, path.read_bytes())


def flash_script() -> str:
    return f"""#!/bin/sh
set -eu

hex={HEX_NAME}
target=at32uc3b0512

if [ ! -f "$hex" ]; then
    echo "Missing $hex. Run this script from the extracted ZIP directory." >&2
    exit 1
fi
if ! command -v dfu-programmer >/dev/null 2>&1; then
    echo "dfu-programmer is required to flash Teletype." >&2
    exit 1
fi

cat <<'WARNING'
This erases and replaces the Teletype application and settings.
Scenes and calibration are erased unless you restore a separate backup.
Back up the full application and settings first and verify recovery.
Keep only one AT32UC3B DFU target connected, with output patches removed.

Type FLASH to continue, or press Enter to cancel.
WARNING
printf 'FLASH? '
read -r answer
if [ "$answer" != FLASH ]; then
    echo "Cancelled."
    exit 1
fi

dfu-programmer "$target" erase
dfu-programmer "$target" flash "$hex" --suppress-bootloader-mem
dfu-programmer "$target" start
"""


def readme(version: str, hex_digest: str) -> str:
    return f"""TeletypeDJ Deck Monitor firmware {version}

This package contains an application-only Intel HEX image for a monome Teletype
with an AT32UC3B0512. It does not contain the raw Multipass startup image.

Files:
- {HEX_NAME}: audited application-only firmware
- flash.sh: dfu-programmer erase, flash and start commands
- SHA256SUMS: checksums for the files in this ZIP

Before flashing:
1. Back up the complete non-bootloader image, scenes and calibration.
2. Verify the backup and recovery procedure. Recovery has not been tested by
   this project.
3. Put only Teletype in DFU mode and disconnect output patches.
4. Install dfu-programmer (tested with version 1.1.0).

Run ./flash.sh from this directory and type FLASH when prompted.

The erase removes the existing application and settings. The supplied image
does not write to the startup or persistent reservations. It leaves the
bootloader area untouched, but no flash operation is risk-free.

{HEX_NAME} SHA-256: {hex_digest}

This is experimental replacement firmware. Source, license and safety details:
https://github.com/jlmitch5/ttdj/tree/main/THIRD_PARTY.md
"""


def changelog_section(version: str) -> str:
    """Return the matching top-level changelog section, without its heading."""
    marker = f"## {version} "
    lines = (Path(__file__).resolve().parent.parent / "CHANGELOG.md").read_text(
        encoding="utf-8"
    ).splitlines()
    start = next((i for i, line in enumerate(lines) if line.startswith(marker)), None)
    if start is None:
        raise SystemExit(f"missing CHANGELOG.md section {version!r}")
    if start == 0:
        raise SystemExit(f"CHANGELOG.md section {version!r} must follow the title")
    end = next(
        (i for i in range(start + 1, len(lines)) if lines[i].startswith("## ")),
        len(lines),
    )
    return "\n".join(lines[start + 1 : end]).strip()


def release_notes(version: str, revision: str, hex_digest: str) -> str:
    return f"""# TeletypeDJ Deck Monitor {version}

{changelog_section(version)}

Built from [`{revision}`](https://github.com/jlmitch5/ttdj/tree/{revision}) with
[Multipass `6616e9d`](https://github.com/scanner-darkly/multipass/tree/6616e9d1fe5c523958625b69e1f32a3f6c46466c),
[libavr32 `591194c`](https://github.com/monome/libavr32/tree/591194c40232d16407e149a19cf38ef0db7ccb76)
and the pinned `dewb/monome-build` AVR32 image.

## Assets

- `{HEX_NAME}`: application-only Intel HEX image.
- `{ZIP_NAME}`: the HEX plus `flash.sh`, a README and checksums.

SHA-256 for `{HEX_NAME}`: `{hex_digest}`

## Before flashing

This is experimental replacement firmware for monome Teletype. Flashing erases
the existing application and settings, including scenes and calibration. Make a
verified full backup first; this project has not tested stock recovery. Keep
only one AT32UC3B DFU target connected and remove output patches. Use only the
application-only HEX. Never flash the raw `multipass_tt.hex` build artifact.

## Verification

GitHub Actions runs the Deck Monitor native tests, builds with
`-DTTDJ_DECK_MONITOR`, and audits the ELF, boot entry, linked symbols, RAM
layout, Intel HEX records and reserved flash regions before packaging.

Hardware evidence is documented separately. This release records the audited
build lineage, not a claim that every uploaded artifact was bench tested. See
the project documentation for measured image behavior, including TR1-to-audio
alignment, and known unmeasured conditions such as USB voltage.

## Licensing

The combined firmware includes GPLv2, Atmel-licensed and MIT material. Review
the repository's THIRD_PARTY.md distribution notes before redistributing it.
"""


def package(hex_path: Path, output: Path, version: str, revision: str) -> None:
    if hex_path.name != SOURCE_HEX_NAME:
        raise SystemExit(f"expected {SOURCE_HEX_NAME}, got {hex_path.name}")
    if not hex_path.is_file():
        raise SystemExit(f"missing firmware image: {hex_path}")

    output.mkdir(parents=True, exist_ok=True)
    packaged_hex = output / HEX_NAME
    packaged_hex.write_bytes(hex_path.read_bytes())
    hex_digest = sha256(packaged_hex)

    flash = output / "flash.sh"
    readme_path = output / "README.txt"
    checksums = output / "SHA256SUMS"
    notes = output / "release-notes.md"
    write_text(flash, flash_script())
    flash.chmod(0o755)
    write_text(readme_path, readme(version, hex_digest))
    write_text(
        checksums,
        "".join(f"{sha256(path)}  {path.name}\n" for path in (packaged_hex, flash, readme_path)),
    )
    write_text(notes, release_notes(version, revision, hex_digest))

    zip_path = output / ZIP_NAME
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        add_zip_file(archive, packaged_hex, HEX_NAME, 0o644)
        add_zip_file(archive, flash, "flash.sh", 0o755)
        add_zip_file(archive, readme_path, "README.txt", 0o644)
        add_zip_file(archive, checksums, "SHA256SUMS", 0o644)

    print(f"packaged {packaged_hex}")
    print(f"packaged {zip_path}")
    print(f"sha256 {hex_digest} {HEX_NAME}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hex", type=Path, required=True, help="audited ttdj-deck-monitor-app.hex")
    parser.add_argument("--output", type=Path, required=True, help="package output directory")
    parser.add_argument("--version", required=True, help="release tag, for example v0.1")
    parser.add_argument("--revision", required=True, help="source revision used for the build")
    args = parser.parse_args()
    if not re.fullmatch(r"v[0-9]+(\.[0-9]+)*[a-z0-9._-]*", args.version):
        parser.error("--version must be a tag such as v0.1")
    package(args.hex.resolve(), args.output.resolve(), args.version, args.revision)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
