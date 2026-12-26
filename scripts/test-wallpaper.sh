#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of removing from "Yours" in the wallpaper settings: my photo asks first and hills comes back, a stock picture only
# leaves the list, what is in use cannot go. Drives the real UI, headless, with a made-up picture.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 scripts/testdata/test_wallpaper.py "$D"
