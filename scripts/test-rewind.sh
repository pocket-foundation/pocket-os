#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of rewind (games_rewind.c) with the made-up game that counts its frames (scripts/testdata/counter-core.c): on
# without a setting, only for its five systems, A goes back to the chosen moment, B changes nothing, a state that changes
# its size or can't be made costs nothing. Drives the real UI, headless.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
mkdir "$D/cores"
cc -O2 -shared -fPIC -o "$D/cores/mgba_libretro.so" scripts/testdata/counter-core.c
grep -o '"[a-z0-9_]*_libretro.so"' frontend/src/domains/games/games_systems.c | tr -d '"' | sort -u | while read -r c; do
    [ -e "$D/cores/$c" ] || cp "$D/cores/mgba_libretro.so" "$D/cores/$c"
done
python3 scripts/testdata/test_rewind.py "$D"
