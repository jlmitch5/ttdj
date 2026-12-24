#!/bin/bash
set -euo pipefail
tree=${1:?supply a freshly prepared build tree}
case ${2:-} in
    "") cflags="" ;;
    --bench) cflags="-DTTDJ_STAGE8B" ;;
    --bench-gap) cflags="-DTTDJ_STAGE8B -DTTDJ_DEFER_IN" ;;
    --bench-report) cflags="-DTTDJ_STAGE8B -DTTDJ_DEFER_IN -DTTDJ_REPORT" ;;
    --bench-hold) cflags="-DTTDJ_STAGE8B -DTTDJ_DEFER_IN -DTTDJ_REPORT -DTTDJ_OLED_HOLD" ;;
    --bench-slice) cflags="-DTTDJ_STAGE8B -DTTDJ_DEFER_IN -DTTDJ_REPORT -DTTDJ_OLED_SLICE" ;;
    --deck-monitor) cflags="-DTTDJ_DECK_MONITOR" ;;
    *) echo "Usage: $0 TREE [--bench|--bench-gap|--bench-report|--bench-hold|--bench-slice|--deck-monitor]" >&2; exit 1 ;;
esac
image=docker.io/dewb/monome-build@sha256:1bbc89de652d246e349bf9700e1733ffa600a8f385807f59df9fb68d2b506e63
machine=${TTDJ_PODMAN_MACHINE:-ttdj-builder}
state=$(podman machine inspect "$machine" --format '{{.State}}')
if [[ $state == stopped ]]; then
    podman machine start "$machine"
    trap 'podman machine stop "$machine"' EXIT
fi
podman --connection "$machine" image inspect --format '{{.Os}}/{{.Architecture}} {{.Digest}}' "$image" > "$tree/image.txt"
podman --connection "$machine" run --rm --pull=never --network=none \
    --platform linux/arm64 --security-opt label=disable --volume "$tree:/target" "$image" '
    set -eu
    avr32-gcc --version
    make -B -C multipass/monome_euro/teletype V=1 "CFLAGS=$1"
    cd multipass/monome_euro/teletype
    avr32-size -A multipass_tt.elf > multipass_tt.size.txt
    avr32-readelf -h -lW multipass_tt.elf > multipass_tt.elf.txt
    avr32-objdump -h multipass_tt.elf > multipass_tt.sections.txt
    avr32-nm -n multipass_tt.elf > multipass_tt.sym
    avr32-objdump -d -z --start-address=0x80002000 --stop-address=0x800020c0 multipass_tt.elf > boot.txt
    avr32-objdump -d --start-address=0x80000000 --stop-address=0x80000010 multipass_tt.elf >> boot.txt
' sh "$cflags" > "$tree/build.log" 2>&1 || {
    grep -E 'error:|warning:|undefined reference|Error ' "$tree/build.log" | head -20
    tail -4 "$tree/build.log" | cut -c1-220
    exit 1
}
