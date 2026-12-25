"""Build a single file that runs Deck Monitor and I1 offline in a browser."""
import argparse
import base64
import csv
from io import BytesIO
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED
from scenarios import scenarios

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
OUT = ROOT / "build/harness"
FONT = ("font.c", "font.h", "region.h", "types.h")


def inputs(tree):
    # Keep the small subset of the pinned, patched build tree needed by clang
    # after macOS clears /private/tmp. Never modify the reference build.
    dest = OUT / "inputs"
    if tree is None and (dest / "font.c").exists():
        return dest
    if tree is None:
        saved = ROOT / "build/stage8b-slice/tree.txt"
        if not saved.is_file():
            sys.exit("First build needs --tree from tools/prepare.sh. See docs/getting-started.md")
        tree = Path(saved.read_text().strip())
    lib = tree / "multipass/monome_euro/libavr32"
    files = [Path("src") / name for name in FONT]
    files.append(Path("LICENSE"))
    if not all((lib / f).is_file() for f in files):
        sys.exit("Pass --tree pointing to a patched export from tools/prepare.sh")
    dest.mkdir(exist_ok=True)
    for f in files:
        shutil.copyfile(lib / f, dest / f.name)
    return dest


def source_bundle(deps):
    # Explicit inputs only. Never package the rest of the local build tree.
    paths = ["LICENSE", "THIRD_PARTY.md", "tools/send.py", "tests/compiler.h",
             "tests/xz-key.h", "tests/fixtures/replay.csv", "tests/fixtures/monitor.json"]
    paths += ["src/" + name for name in (
        "clock.c", "conf_usb_host.h", "deck-relay.h", "decks.c", "diagnostic.c",
        "diagnostic.h", "ecm.c", "frame.c", "key.c", "key.h", "master-relay.h",
        "monitor.c", "monitor.h", "pulse.c")]
    paths += ["tests/monitor_browser.py", "tests/harness.py"]
    paths += ["tools/harness/" + name for name in (
        "board.c", "build.py", "harness.js", "index.html", "inspector.js",
        "monitor-board.inc", "scenarios.py", "string.h", "style.css", "wasm/uhc.h")]
    data = BytesIO()
    with ZipFile(data, "w", ZIP_DEFLATED) as archive:
        for path in paths:
            archive.write(ROOT / path, path)
        for name in (*FONT, "LICENSE"):
            archive.write(deps / name, "build/harness/inputs/" + name)
        archive.writestr("README.txt", (
            "TeletypeDJ browser harness. The combined WebAssembly uses GPLv2.\n"
            "See build/harness/inputs/LICENSE for the license and THIRD_PARTY.md for credits.\n"
            "Original TTDJ sources are MIT. The libavr32 font is by Henrik Theiling and monome.\n"
            "With Python 3.10+, clang targeting wasm32 and wasm-ld on PATH, run\n"
            "python3 -B tools/harness/build.py\n"
            "Open build/harness/TeletypeDJ.html in a browser.\n"))
    return base64.b64encode(data.getvalue()).decode()


def linker():
    exe = shutil.which("wasm-ld")
    if exe:
        return exe
    if shutil.which("rustc"):
        path = subprocess.check_output(["rustc", "--print", "target-libdir"], text=True)
        exe = Path(path.strip()).parent / "bin/gcc-ld/wasm-ld"
        if exe.is_file():
            return str(exe)
    sys.exit("Need wasm-ld on PATH or a Rust toolchain that includes wasm-ld")


def compile_board(deps, tmp, monitor=False):
    # The host board supplies these peripherals, as in tools/test.sh.
    for name in "assert stdlib intc sysclk conf_board module init_common adc screen timers".split():
        (tmp / (name + ".h")).touch()
    (tmp / "dac.h").write_text(
        "void dac_set_value_noslew(unsigned char, unsigned short);\n"
        "void dac_update_now(void);\n")
    (tmp / "screen.h").write_text(
        "void screen_draw_region(unsigned char, unsigned char, unsigned char, unsigned char, unsigned char *);\n")
    (tmp / "print_funcs.h").write_text("#define print_dbg(...) ((void)0)\n")
    variant = ["-DTTDJ_DECK_MONITOR", "-DTTDJ_MONITOR_SIM"] if monitor else [
        "-DTTDJ_STAGE8B", "-DTTDJ_DEFER_IN", "-DTTDJ_REPORT", "-DTTDJ_OLED_SLICE"]
    flags = ["clang", "--target=wasm32", "-std=c99", "-O2", "-ffreestanding",
             "-ffunction-sections", "-fdata-sections", "-DU32=uint32_t", *variant,
             "-I", tmp, "-I", HERE / "wasm", "-I", HERE, "-I", ROOT / "tests", "-I", ROOT / "src", "-I", deps]
    src = ROOT / "src"
    objects = []
    sources = ["clock.c", "decks.c", "monitor.c"] if monitor else ["pulse.c"]
    for path in [HERE / "board.c", src / "frame.c", src / "key.c", deps / "font.c",
                 *(src / name for name in sources)]:
        obj = tmp / (path.stem + ".o")
        warn = [] if path.parent == deps else ["-Wall", "-Wextra", "-Werror"]
        subprocess.run([*flags, *warn, "-c", path, "-o", obj], check=True)
        objects.append(obj)
    wasm = tmp / "board.wasm"
    subprocess.run([linker(), "--no-entry", "--export-memory", "--strip-all",
                    *objects, "-o", wasm], check=True)
    return base64.b64encode(wasm.read_bytes()).decode()


def recordings(path):
    sys.path.insert(0, str(ROOT / "tools"))
    from send import beat_packets
    takes = {"test": [[i * 500000, p.hex()] for i, p in enumerate(beat_packets())]}
    if path.exists():
        with path.open(newline="") as stream:
            for row in csv.DictReader(stream):
                t, payload = int(row["elapsed_us"]), bytes.fromhex(row["payload_hex"])
                if row["scenario"] not in {"dual", "loop4_retry", "loop8", "sweep", "transport", "steady"}:
                    raise ValueError("Unknown XZ replay scenario")
                events = takes.setdefault(row["scenario"], [])
                if len(payload) != 96 or t < 0 or (events and events[-1][0] > t):
                    raise ValueError("Expected ordered 96-byte beats in replay.csv")
                events.append([t, payload.hex()])
    return takes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tree", type=Path, help="copy headers and font from this prepared tree")
    args = parser.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    deps = inputs(args.tree)
    with tempfile.TemporaryDirectory(dir=OUT) as folder:
        binary = compile_board(deps, Path(folder))
        monitor = compile_board(deps, Path(folder), monitor=True)
    takes = recordings(ROOT / "tests/fixtures/replay.csv")
    html = (HERE / "index.html").read_text()
    html = html.replace("/*STYLE*/", (HERE / "style.css").read_text())
    html = html.replace("/*SCRIPT*/", (HERE / "harness.js").read_text())
    html = html.replace("/*INSPECTOR*/", (HERE / "inspector.js").read_text())
    html = html.replace("__BOARD__", binary).replace("__MONITOR__", monitor)
    html = html.replace("__SOURCE_ZIP__", source_bundle(deps))
    html = html.replace("__TAKES__", json.dumps(takes)).replace("__SCENARIOS__", json.dumps(scenarios()))
    page = OUT / "TeletypeDJ.html"
    page.write_text(html)
    print(page)
    print(", ".join(f"{k} {len(v)}" for k, v in takes.items()))


if __name__ == "__main__":
    main()
