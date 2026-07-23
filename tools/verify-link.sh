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
require_one_definition kittyts_start

printf '%s\n' 'PASS: one top-down renderer, rasterizer, game clock, and terminal session linked'
