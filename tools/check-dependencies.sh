#!/bin/sh
set -eu

repository=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
game_sdk="$repository/third_party/kilix-game-sdk"
content="$repository/third_party/kilix-content"
expected_game_sdk=ee27611658c2ee4644af8b9a66c56ea9a7776e3f
expected_content=014456a4c5a36dcd1384334b3b4605bf73e8b9b9

git -C "$repository" submodule status --recursive |
awk 'substr($0,1,1) != " " { bad=1 } END { exit bad }'

test "$(git -C "$game_sdk" rev-parse HEAD)" = "$expected_game_sdk"
test "$(git -C "$content" rev-parse HEAD)" = "$expected_content"

(CDPATH= cd -- "$game_sdk" && tools/check-submodules.sh)

for component in kilix-assets kilix-game-kit kilix-game-tools \
    kilix-top-down-engine kilix-ui kilix-world; do
    link="$repository/third_party/$component"
    test -L "$link"
    test "$(readlink "$link")" = "kilix-game-sdk/$component"
done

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
