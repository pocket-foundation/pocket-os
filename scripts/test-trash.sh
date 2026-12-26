#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the trash shared by Files and Photos (core/trash.c, core/trash_age.c) with the real UI, headless, and made-up
# pictures: delete, put back, delete for good, empty, the last photo, and the 30-day rule with a missing or wrong clock.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 scripts/testdata/test_trash.py "$D"
