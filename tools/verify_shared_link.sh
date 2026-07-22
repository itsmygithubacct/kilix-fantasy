#!/bin/sh
set -eu

binary=${1:?usage: verify_shared_link.sh BINARY}
nm_tool=${NM:-nm}

check_one() {
    symbol=$1
    count=$($nm_tool "$binary" | awk -v symbol="$symbol" \
        '$2 ~ /^[Tt]$/ && $3 == symbol { count++ } END { print count + 0 }')
    if [ "$count" -ne 1 ]; then
        echo "FAIL: expected one linked $symbol, found $count" >&2
        exit 1
    fi
}

check_one ki_td_view_fit
check_one ki_td_soft_renderer_init
check_one kilix_game_clock_init
check_one kittyts_start
check_one pcmmix_start
check_one kilixstate_store_init
check_one sr_text_shadow

echo "PASS: one top-down, loop, terminal/input, audio, state, and raster stack"
