#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the game's button input (retroarch_input.c) with a made-up keyboard: a button that closed a menu, loaded a
# state or started the game reaches the game only after it was let go; other buttons and directions work at once. Turbo: how it starts, repeats and ends.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cc -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags sdl2) -Ifrontend/src -DSDL_GetKeyboardState=fake_keys -DSDL_NumJoysticks=fake_none \
    -o "$D/t" scripts/testdata/input-test.c frontend/src/domains/games/retroarch_input.c frontend/src/domains/games/retroarch_turbo.c frontend/src/domains/games/retroarch_duo.c $(pkg-config --libs sdl2) -lm
"$D/t"
# The lists in retroarch_input.c go by folder name: the game has to be started with that one, and each must be a system.
G=frontend/src/domains/games
grep -q 'ra_in_begin(system)' $G/retroarch.c || { echo "FAIL  retroarch.c gives the input code something else than the folder name"; exit 1; }
for s in $(sed -n '/ DIGITAL\[\] = {/,/};/p; / SHOULDERS\[\]/p; / TWO\[\]/p' $G/retroarch_input.c | grep -o '"[^"]*"' | tr -d '"' | sort -u); do
    grep -q "{\"$s\"," $G/games_systems.c || { echo "FAIL  $s is no system of games_systems.c"; exit 1; }
done
echo "ok    the lists of systems match"
