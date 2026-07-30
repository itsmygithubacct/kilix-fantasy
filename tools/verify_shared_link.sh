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
check_one ki_td_view_visible_cells
check_one ki_td_soft_renderer_init
check_one kilix_world_grid_init
check_one kilix_world_cell_walkable
check_one kilix_world_td_cell_rect
check_one kilix_game_clock_init
check_one kittyts_start
check_one kittyin_action_map_gamepad
check_one kittyin_gamepads_poll
check_one pcmmix_start
check_one kilix_game_audio_init
check_one kilix_game_signals_install
check_one kilixstate_store_init
check_one kilixstate_migrate
check_one kilix_story_apply_actions
check_one sr_text_shadow
check_one kilix_asset_manifest_load_json
check_one kilix_ui_focus_init
check_one kilix_ui_focus_apply

echo "PASS: one assets, UI focus, story, world/top-down, semantic input/gamepad, runtime audio/signal, state codec, and raster stack"
