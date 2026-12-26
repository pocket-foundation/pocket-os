#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the Covers app with a made-up helper in place of pocket-scraper (scripts/testdata/fake-scraper.py): one press
# in Games starts the job and shows it, B leaves it running, pause / go on / stop reach the helper, and "To fix" lists only
# what waits for the user and changes the right game. Drives the real UI, headless; no network.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 scripts/testdata/test_covers.py "$D"
