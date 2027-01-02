#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of cheats over a new start, with a made-up game that writes down every cheat it is given: what the list shows as
# on is on in the game, and a cheat that stops the game at its start does so once. Drives the real UI, headless.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.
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
python3 scripts/testdata/test_cheats.py "$D"
