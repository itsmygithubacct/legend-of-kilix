#!/bin/sh
set -eu

nm_command=${NM:-nm}
binary=${1:-legend-of-kilix}

require_one_definition()
{
    symbol=$1
    count=$($nm_command -g --defined-only "$binary" |
        awk -v wanted="$symbol" '$NF == wanted { count += 1 } END { print count + 0 }')
    if test "$count" -ne 1; then
        printf 'expected one definition of %s, found %s\n' "$symbol" "$count" >&2
        exit 1
    fi
}

require_one_definition ki_td_soft_renderer_init
require_one_definition sr_canvas_init
require_one_definition kilix_game_clock_init
require_one_definition kilix_game_audio_init
require_one_definition kilix_game_signals_install
require_one_definition kittyts_start
require_one_definition kilix_asset_manifest_load_json
require_one_definition kilix_ui_draw_panel

printf '%s\n' 'PASS: one assets, UI, renderer, rasterizer, game runtime, audio runtime, and terminal session linked'
