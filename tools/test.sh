#!/bin/bash
set -euo pipefail
tree=${1:?supply a freshly prepared build tree}
if ! diff -qr -x '*.o' -x '*.d' src "$tree/src" ||
   ! cmp -s patches/teletype.patch "$tree/teletype.patch"; then
    echo "Stale or incomplete export. Run tools/prepare.sh again before testing." >&2
    exit 1
fi
usb="$tree/multipass/monome_euro/libavr32/asf/common/services/usb"
flags=(-std=c99 -Wall -Wextra -Werror -Itests -Isrc)
if [[ ${2:-} == --deck-monitor ]]; then
    font="$tree/multipass/monome_euro/libavr32/src"
    shim="$tree/monitor-headers"
    mkdir -p "$shim"
    for header in intc sysclk conf_board module init_common adc timers; do
        touch "$shim/$header.h"
    done
    printf 'void dac_set_value_noslew(unsigned char, unsigned short);\nvoid dac_update_now(void);\n' > "$shim/dac.h"
    printf 'void screen_draw_region(unsigned char, unsigned char, unsigned char, unsigned char, unsigned char *);\n' > "$shim/screen.h"
    printf '#define print_dbg(...) ((void)0)\n' > "$shim/print_funcs.h"
    cc -std=c99 -I"$shim" -DU32=uint32_t -include stdint.h -c "$font/font.c" -o "$tree/monitor-font.o"
    cc "${flags[@]}" -DTTDJ_DECK_MONITOR -DTTDJ_MONITOR_SIM -I"$shim" -I"$font" \
        -I"$usb" -I"$usb/uhc" tests/monitor.c tools/harness/board.c \
        src/clock.c src/decks.c src/monitor.c src/frame.c src/key.c "$tree/monitor-font.o" \
        -o "$tree/test-monitor"
    python3 -B -c 'from tools.send import beat_packets; import sys; sys.stdout.buffer.write(b"".join(beat_packets()))' > "$tree/monitor-beats.bin"
    "$tree/test-monitor" < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --auto-master < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --key-reference < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --cv1-reference < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --lock-recovery < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --deck-relay < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --manual-mt < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --selected-deck < "$tree/monitor-beats.bin"
    "$tree/test-monitor" --slow-playback < "$tree/monitor-beats.bin"
    for scenario in bar-handoff wide-up wide-down wide-rejections vbus-clean vbus-transient \
                    vbus-low vbus-repeat vbus-ambiguous vbus-runtime vbus-unplug vbus-late; do
        "$tree/test-monitor" "--$scenario" < "$tree/monitor-beats.bin"
    done
    exit 0
fi
cc "${flags[@]}" tests/key.c src/key.c -lm -o "$tree/test-key"
"$tree/test-key"
# display.c supplies the board API. Empty headers keep the hardware SDK out.
mkdir -p "$tree/host-headers"
for header in intc sysclk conf_board module init_common adc dac screen font timers; do
    touch "$tree/host-headers/$header.h"
done
cc "${flags[@]}" -I"$tree/host-headers" tests/display.c src/frame.c src/key.c -o "$tree/test-display"
"$tree/test-display"
cc "${flags[@]}" -I"$usb" -I"$usb/uhc" \
   tests/host.c src/ecm.c src/frame.c src/pulse.c src/key.c \
   "$usb/uhc/uhc.c" -o "$tree/test-host"
python3 -B -c 'from tools.send import beat_packets; import sys; sys.stdout.buffer.write(b"".join(beat_packets()))' | "$tree/test-host"
report=no
case ${2:-} in
    "") ;;
    --bench) flags+=(-DTTDJ_STAGE8B) ;;
    --bench-gap) flags+=(-DTTDJ_STAGE8B -DTTDJ_DEFER_IN) ;;
    --bench-report|--bench-hold|--bench-slice)
        report=yes
        flags+=(-DTTDJ_STAGE8B -DTTDJ_DEFER_IN -DTTDJ_REPORT)
        if [[ $2 == --bench-hold ]]; then flags+=(-DTTDJ_OLED_HOLD); fi
        if [[ $2 == --bench-slice ]]; then flags+=(-DTTDJ_OLED_SLICE); fi ;;
    *) echo "Usage: $0 TREE [--bench|--bench-gap|--bench-report|--bench-hold|--bench-slice]" >&2; exit 1 ;;
esac
if [[ -n ${2:-} ]]; then
    cc "${flags[@]}" -I"$tree/host-headers" tests/display.c src/frame.c src/key.c \
       -o "$tree/test-bench-display"
    "$tree/test-bench-display"
    cc "${flags[@]}" -I"$usb" -I"$usb/uhc" \
       tests/host.c src/ecm.c src/frame.c src/pulse.c src/key.c \
       "$usb/uhc/uhc.c" -o "$tree/test-bench"
    python3 tools/bench-frames.py 02:aa:bb:cc:dd:ee 02:ab:cd:01:23:ef 0x01020304 \
        --binary > "$tree/bench-frames.bin"
    args=("$tree/bench-frames.bin")
    if [[ $report == yes ]]; then args+=("$tree/report.bin"); fi
    python3 -B -c 'from tools.send import beat_packets; import sys; sys.stdout.buffer.write(b"".join(beat_packets()))' |
        "$tree/test-bench" "${args[@]}"
    if [[ $report == yes ]]; then
        cc -std=c99 -Wall -Wextra -Werror tools/bench-exchange.c -lpcap -o "$tree/exchange"
        python3 -B tests/bench-report.py "$tree"
    fi
fi
# Run the pinned OUT transfer/IRQ routines with register shims. Fail if
# the export no longer has these definitions rather than testing a copy.
python3 - "$usb/../../../avr32/drivers/usbb/usbb_host.c" "$tree/usbb-out-routines.inc" <<'PY_EXTRACT'
from pathlib import Path
import sys

source = Path(sys.argv[1]).read_text()
job_start = source.index("//! Structure definition to store registered jobs on a pipe")
job_end = source.index("static uhd_pipe_job_t uhd_pipe_job[AVR32_USBB_EPT_NUM - 1];", job_start)
job_end = source.index("\n", job_end)
start = source.index("static void uhd_pipe_trans_complet(uint8_t pipe)\n{")
end = source.index("\n//@}", start)
Path(sys.argv[2]).write_text(source[job_start:job_end] + "\n" + source[start:end] + "\n")
PY_EXTRACT
cc "${flags[@]}" -I"$usb" -I"$usb/uhc" -I"$tree" tests/usbb-out.c -o "$tree/test-usbb-out"
"$tree/test-usbb-out"
python3 -B -m unittest discover -s tests -p test_sender.py -v
