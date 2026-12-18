#!/bin/bash
# Keep live logs under the invoking user's account.
set -euo pipefail
root=build/stage8b-report
helper="$root/exchange"
if [[ $# == 1 && $1 == --preview ]]; then
    read -r dock adapter < build/bench-macs.txt
    run=$(mktemp -d "$root/bench.XXXXXXXX")
    nonce=$(python3 -c 'import secrets; print(1 + secrets.randbelow(0xffffffff))')
    python3 tools/bench-frames.py "$dock" "$adapter" "$nonce" --binary > "$run/frames.bin"
    "$helper" --preview "$run/frames.bin" | tee "$run/preview.txt"
    echo "Prepared $run"
elif [[ $# == 2 && ( $1 == --run-report || $1 == --poll-only || $1 == --disconnect ) && $2 == "$root"/bench.* ]]; then
    run=$2
    log="$run/exchange.log"
    if [[ $1 == --poll-only ]]; then
        offer=$(sed -n 's/^OFFER /OFFER SENT /p' "$run/preview.txt")
        if [[ -z $offer ]] || ! grep -Fxq "$offer" "$log" || grep -q 'REPORT POLL SENT' "$log"; then
            echo "STOP: need a matching prior offer with no recorded poll" >&2
            exit 1
        fi
        log="$run/recovery.log"
    fi
    "$helper" --preview "$run/frames.bin" | cmp - "$run/preview.txt"
    python3 -B tools/bench_config.py
    # Allow only one attempt per mode. Keep the original logs intact.
    set -C
    : > "$log"
    sudo "$helper" "$1" "$run/frames.bin" 2>&1 | tee -a "$log"
else
    echo "Usage: bash $0 --preview | --run-report PREPARED_DIRECTORY | --poll-only PREPARED_DIRECTORY | --disconnect PREPARED_DIRECTORY" >&2
    exit 1
fi
