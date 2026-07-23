#!/bin/sh
set -eu

repository=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
game_kit="$repository/third_party/kilix-game-kit"
top_down="$repository/third_party/kilix-top-down-engine"
assets="$repository/third_party/kilix-assets"
ui="$repository/third_party/kilix-ui"
expected_game_kit=b35adba067a46f6c75cb84b8e84b08928aec17f7
expected_top_down=b4f4d06fe0454febd9c43dae362e574b816b32dc
expected_assets=860297bd198a19c43e035b2bceb6bf15a8680af5
expected_ui=0b6c56122f8158f7a513d2556a941e352b4881e0

git -C "$repository" submodule status --recursive |
awk 'substr($0,1,1) != " " { bad=1 } END { exit bad }'

test "$(git -C "$game_kit" rev-parse HEAD)" = "$expected_game_kit"
test "$(git -C "$top_down" rev-parse HEAD)" = "$expected_top_down"
test "$(git -C "$assets" rev-parse HEAD)" = "$expected_assets"
test "$(git -C "$ui" rev-parse HEAD)" = "$expected_ui"

(CDPATH= cd -- "$game_kit" && tools/check-submodules.sh)
(CDPATH= cd -- "$top_down" && tools/check-submodules.sh)

direct_count=$(git -C "$repository" config -f .gitmodules \
    --get-regexp '^submodule\..*\.path$' | wc -l | tr -d ' ')
test "$direct_count" = 4

if find "$repository" -path "$repository/.git" -prune -o -type f \
    \( -name '*.nes' -o -name '*.sfc' -o -name '*.smc' -o \
       -name '*.z64' -o -name '*.n64' \) -print | grep -q .; then
    printf '%s\n' 'commercial ROM-like file found in production tree' >&2
    exit 1
fi

printf '%s\n' 'PASS: recursive dependencies initialized, pinned, and clean'
