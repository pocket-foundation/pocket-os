#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of Ports in Games with made-up ports: PortMaster first, the order, whole pictures, favorites, what A starts,
# coming back to the same place, and the page about getting PortMaster with each way it can fail. The real UI, headless;
# no network, nothing is downloaded and no port runs (the hand-off files are read instead).
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 scripts/testdata/test_ports.py "$D"
