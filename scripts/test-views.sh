#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of how a system is shown in Games: pictures (the default), a list, big picture. What each choice in Y does, that
# it is kept, every way to move in big picture, whole covers of every shape, games without one. The real UI, headless;
# made-up games, no network.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 scripts/testdata/test_views.py "$D"
