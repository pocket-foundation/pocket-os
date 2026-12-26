#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Checks the web companion's pages in a headless Chrome: no sideways scroll, readable file names, no
# script errors at 390, 820 and 1440 px. Uses a fake server with invented data (scripts/webui/), never a
# handheld or your files. Takes about a minute.
#   scripts/test-webui.sh [--shots=<folder>] [--assets=<folder>]     CHROME=<path> picks the browser
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ASSETS="$ROOT/daemons/pocket-webd/assets"; SHOTS=""
for a in "$@"; do
  case "$a" in
    --shots=*) SHOTS="${a#*=}" ;;
    --assets=*) ASSETS="${a#*=}" ;;
    *) sed -n '3,6p' "$0"; exit 2 ;;
  esac
done
skip() { echo "test-webui: SKIPPED, NOTHING WAS CHECKED: $1"; exit 0; }

command -v node >/dev/null 2>&1 || skip "node is not installed (22 or newer)"
node -e 'process.exit(typeof WebSocket === "function" ? 0 : 1)' || skip "node $(node -v) is too old (22 or newer)"
. "$ROOT/scripts/webui/find-chrome.sh"
[ -n "$CHROME" ] || skip "Chrome or Chromium is not installed (set CHROME=<path>)"
export CHROME ASSETS SHOTS
exec node "$ROOT/scripts/webui/check.mjs"
