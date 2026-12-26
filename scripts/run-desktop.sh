#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Launch PocketOS on desktop with mounted Music & Video folders
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Repo-relative defaults mapping file_explorer/sd1 -> SD1 and file_explorer/sd2 -> SD2.
# Override any of these for your own media.
export POCKET_FILES_ROOT="${POCKET_FILES_ROOT:-${ROOT}/file_explorer/sd1}"
export POCKET_SD2_ROOT="${POCKET_SD2_ROOT:-${ROOT}/file_explorer/sd2}"
export POCKET_MUSIC_DIR="${POCKET_MUSIC_DIR:-${POCKET_FILES_ROOT}/musics}"
export POCKET_VIDEO_DIR="${POCKET_VIDEO_DIR:-${POCKET_FILES_ROOT}/videos}"
export POCKET_ROMS_DIR="${POCKET_ROMS_DIR:-${POCKET_FILES_ROOT}/roms}"
export POCKET_BOOKS_ROOT="${POCKET_BOOKS_ROOT:-${POCKET_FILES_ROOT}/books}"

echo "[PocketOS] SD1:   ${POCKET_FILES_ROOT}"
echo "[PocketOS] SD2:   ${POCKET_SD2_ROOT}"
echo "[PocketOS] Music: ${POCKET_MUSIC_DIR}"
echo "[PocketOS] Video: ${POCKET_VIDEO_DIR}"
echo "[PocketOS] ROMs:  ${POCKET_ROMS_DIR}"

pkill -x pocket-musicd 2>/dev/null || true
"${ROOT}/daemons/pocket-musicd/pocket-musicd" "${POCKET_MUSIC_DIR}" &
MUSICD_PID=$!

cleanup() {
    kill "${MUSICD_PID}" 2>/dev/null || true
    wait "${MUSICD_PID}" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

sleep 0.2
"${ROOT}/frontend/pocketos-ui"
