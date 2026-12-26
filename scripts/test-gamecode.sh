#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the code shown beside the system's name in the in-game menu (games_code.c), with made-up games: the right code
# for each system, nothing for a game without one or a damaged file.
set -euo pipefail
cd "$(dirname "$0")/.."
R=$PWD; D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
python3 scripts/testdata/make_codes.py "$D"
cc -std=c11 -Wall -Wextra -Werror -Ifrontend/src -o "$D/t" scripts/testdata/gamecode-test.c frontend/src/domains/games/games_code.c frontend/src/domains/games/cheat_psp_id.c -lz -ldl
cd "$D" && "$D/t"
cd "$R"
