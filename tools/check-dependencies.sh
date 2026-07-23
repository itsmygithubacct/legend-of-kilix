#!/bin/sh
set -eu

repository=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
game_kit="$repository/third_party/kilix-game-kit"
top_down="$repository/third_party/kilix-top-down-engine"
expected_game_kit=d99c3bee1845d4437875122ac43c34530e8b9853
expected_top_down=755d54e55ce0448bc9fb0f0de1f47744c0f322b3

git -C "$repository" submodule status --recursive |
awk 'substr($0,1,1) != " " { bad=1 } END { exit bad }'

test "$(git -C "$game_kit" rev-parse HEAD)" = "$expected_game_kit"
test "$(git -C "$top_down" rev-parse HEAD)" = "$expected_top_down"

(CDPATH= cd -- "$game_kit" && tools/check-submodules.sh)
(CDPATH= cd -- "$top_down" && tools/check-submodules.sh)

direct_count=$(git -C "$repository" config -f .gitmodules \
    --get-regexp '^submodule\..*\.path$' | wc -l | tr -d ' ')
test "$direct_count" = 2

if find "$repository" -path "$repository/.git" -prune -o -type f \
    \( -name '*.nes' -o -name '*.sfc' -o -name '*.smc' -o \
       -name '*.z64' -o -name '*.n64' \) -print | grep -q .; then
    printf '%s\n' 'commercial ROM-like file found in production tree' >&2
    exit 1
fi

printf '%s\n' 'PASS: recursive dependencies initialized, pinned, and clean'
