#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of quick saves and reset with a made-up game that counts its frames (scripts/testdata/counter-core.c), so every
# save can be read back: nothing is ever written over, the newest is found without the clock, reset keeps the spot, a full
# card and a power cut cost nothing, and "play from here" keeps the automatic save. Drives the real UI, headless.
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
python3 scripts/testdata/test_saves.py "$D"
