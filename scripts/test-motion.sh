#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the small moves of the new Console UI (frontend/src/core/moves.h; docs/ux/console-ui.md, "Moves"). Each one runs,
# ends, and draws nothing afterwards; after a quick second press, in the middle of it, the page is the same as with
# animations off; a direction held down jumps; "reduced" only fades pages and messages; what is drawn in part is what a
# whole frame shows. The real UI, headless, with made-up games, on a clock that goes on a fixed step a frame
# (POCKETOS_MOTION_STEP), so a picture from the middle of a move is the same every time.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures that differ.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 scripts/testdata/test_motion.py "$D"
