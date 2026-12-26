#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Headless PNG snapshot of the real pocketos-ui (no X server, no /dev/fb0).
#
#   scripts/snapshot-ui.sh <out.png> [keys] [theme-index]
#
#   keys:  comma-separated actions, one per frame:
#          up down left right a b x y l1 r1 l2 r2 select start menu search theme
#          play volup voldown screenshot power wait
#          home (short press) home-long (held) switch (flip the simulated side switch)
#          fn-b fn-a fn-y fn-x fn-up fn-down fn-left fn-right fn-start fn-r1 fn-l2 fn-r2 (in-game shortcuts) r3 f1 f2
#   theme: index into THEMES[] (frontend/src/core/theme.h)
#
# Env overrides: POCKETOS_SNAPSHOT_FRAMES (frames after the last key, default 8),
# POCKET_FILES_ROOT & friends (default: repo file_explorer/ like run-desktop.sh),
# POCKETOS_UI_BIN=<abs path> for a private build (POCKETOS_UI_OBJDIR=build/obj-<name> keeps its objects apart), POCKETOS_UI_MODE=console|modern picks the interface, SNAPSHOT_NO_BUILD=1 to skip `make -C frontend`, POCKETOS_FAKE_BATTERY=<pct> to
# show the top-band battery cluster on desktop (default 86; POCKETOS_FAKE_CHARGING=1 adds the charging bolt,
# POCKET_NET_FAKE=connected|idle|off|nohw drives the wi-fi glyph, POCKET_NET_FAKE_DBM=<dbm> its level;
# POCKETOS_FAKE_NOTES=<n> seeds n notifications, up to 10). Prefs and recent activity live in
# throwaway files (POCKETOS_PREFS, POCKETOS_RECENTS=<file> seeds history from a copy) so your saved theme/volume/history are
# never touched; media roots default inside the repo test tree (file_explorer/), and in
# snapshot mode (POCKETOS_SNAPSHOT, core/dev_mode.h) domains skip host fallback roots and saves.
# pocket-musicd is not required: the UI shows its "daemon unreachable" state.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
if [ $# -lt 1 ]; then
    sed -n '3,23p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi
OUT="$1"
KEYS="${2:-}"
THEME="${3:-}"

# POCKETOS_UI_BIN=<abs path> builds/runs a private binary, so parallel agents never
# clobber each other's frontend/pocketos-ui.
BIN="${POCKETOS_UI_BIN:-${ROOT}/frontend/pocketos-ui}"
if [ "${SNAPSHOT_NO_BUILD:-0}" != "1" ]; then
    make -s -j4 -C "${ROOT}/frontend" TARGET="${BIN}" ${POCKETOS_UI_OBJDIR:+OBJDIR="${POCKETOS_UI_OBJDIR}"} >/dev/null
fi

export POCKET_FILES_ROOT="${POCKET_FILES_ROOT:-${ROOT}/file_explorer/sd1}"
export POCKET_SD2_ROOT="${POCKET_SD2_ROOT:-${ROOT}/file_explorer/sd2}"
export POCKET_MUSIC_DIR="${POCKET_MUSIC_DIR:-${POCKET_FILES_ROOT}/musics}"
export POCKET_VIDEO_DIR="${POCKET_VIDEO_DIR:-${POCKET_FILES_ROOT}/videos}"
export POCKET_ROMS_DIR="${POCKET_ROMS_DIR:-${POCKET_FILES_ROOT}/roms}"
export POCKET_BOOKS_ROOT="${POCKET_BOOKS_ROOT:-${POCKET_FILES_ROOT}/books}"

TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT
BMP="${TMP}/snap.bmp"
RECENTS="${TMP}/recents.tsv"
if [ -n "${POCKETOS_RECENTS:-}" ] && [ -f "${POCKETOS_RECENTS}" ]; then cp "${POCKETOS_RECENTS}" "${RECENTS}"; fi

# timeout: coreutils (Linux, macOS 15+) or Homebrew's gtimeout; else no watchdog.
TIMEOUT=()
if command -v timeout >/dev/null 2>&1; then TIMEOUT=(timeout 60)
elif command -v gtimeout >/dev/null 2>&1; then TIMEOUT=(gtimeout 60); fi

# Run from the frontend dir so relative asset paths (assets/fonts) resolve.
cd "${ROOT}/frontend"
env SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    POCKETOS_FAKE_BATTERY="${POCKETOS_FAKE_BATTERY:-86}" POCKETOS_PREFS="${POCKETOS_PREFS:-${TMP}/settings.conf}" POCKETOS_RECENTS="${RECENTS}" POCKETOS_SNAPSHOT="${BMP}" POCKETOS_KEYS="${KEYS}" POCKETOS_THEME="${THEME}" \
    ${TIMEOUT[@]+"${TIMEOUT[@]}"} "${BIN}"

mkdir -p "$(dirname "${OUT}")"
python3 -c 'import sys; from PIL import Image; Image.open(sys.argv[1]).convert("RGB").save(sys.argv[2])' "${BMP}" "${OUT}"
echo "snapshot: ${OUT}"
