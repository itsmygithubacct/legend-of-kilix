#!/bin/sh
set -eu

repository=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
game_kit="$repository/third_party/kilix-game-kit"
top_down="$repository/third_party/kilix-top-down-engine"
world="$repository/third_party/kilix-world"
assets="$repository/third_party/kilix-assets"
ui="$repository/third_party/kilix-ui"
content="$repository/third_party/kilix-content"
game_tools="$repository/third_party/kilix-game-tools"
expected_game_kit=1bcd352a73c075ce4b4e667a6cdfd3cbae568608
expected_top_down=37b3ade5ac6d2fe6f7f8a25c7d43160169c5c206
expected_world=551297aa413d4eed453602cee821aca413162b61
expected_assets=db347356644ac4e403d2df6993a2a2998e7cb51f
expected_ui=b7289c238aad08f39d4b531ac59388ee8491e677
expected_content=014456a4c5a36dcd1384334b3b4605bf73e8b9b9
expected_game_tools=b2457b97e43ea92617ca08c08a85c41d42f1b9b8

git -C "$repository" submodule status --recursive |
awk 'substr($0,1,1) != " " { bad=1 } END { exit bad }'

test "$(git -C "$game_kit" rev-parse HEAD)" = "$expected_game_kit"
test "$(git -C "$top_down" rev-parse HEAD)" = "$expected_top_down"
test "$(git -C "$world" rev-parse HEAD)" = "$expected_world"
test "$(git -C "$assets" rev-parse HEAD)" = "$expected_assets"
test "$(git -C "$ui" rev-parse HEAD)" = "$expected_ui"
test "$(git -C "$content" rev-parse HEAD)" = "$expected_content"
test "$(git -C "$game_tools" rev-parse HEAD)" = "$expected_game_tools"

(CDPATH= cd -- "$game_kit" && tools/check-submodules.sh)
(CDPATH= cd -- "$top_down" && tools/check-submodules.sh)

direct_count=$(git -C "$repository" config -f .gitmodules \
    --get-regexp '^submodule\..*\.path$' | wc -l | tr -d ' ')
test "$direct_count" = 7

if find "$repository" -path "$repository/.git" -prune -o -type f \
    \( -name '*.nes' -o -name '*.sfc' -o -name '*.smc' -o \
       -name '*.z64' -o -name '*.n64' \) -print | grep -q .; then
    printf '%s\n' 'commercial ROM-like file found in production tree' >&2
    exit 1
fi

printf '%s\n' 'PASS: recursive dependencies initialized, pinned, and clean'
