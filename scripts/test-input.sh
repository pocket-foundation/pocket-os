#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the game's button input (retroarch_input.c) with a made-up keyboard: a button that closed a menu, loaded a
# state or started the game reaches the game only after it was let go; other buttons and directions work at once.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cc -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags sdl2) -Ifrontend/src -DSDL_GetKeyboardState=fake_keys -DSDL_NumJoysticks=fake_none \
    -o "$D/t" scripts/testdata/input-test.c frontend/src/domains/games/retroarch_input.c $(pkg-config --libs sdl2)
"$D/t"
