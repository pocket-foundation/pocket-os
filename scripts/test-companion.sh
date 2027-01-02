#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Tests the web companion's player and data for real: pocket-musicd and pocket-webd run against self-made
# sound files in a scratch folder, on private sockets and ports; nothing of yours and no handheld is touched.
# On a Mac the daemons run in the build container (pocketos-builder-ctr must be running); Linux needs cargo.
#   scripts/test-companion.sh [part ...]     parts: output lost sync list art games film page page2 page3 page4 upload several dark (default: all, side by side)
#   REUSE=1 skips the build
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
command -v node >/dev/null 2>&1 || { echo "test-companion: node (22 or newer) is needed"; exit 1; }
PATH="$PATH:/opt/podman/bin"
if [ "$(uname -s)" = Linux ] && [ -z "${POCKETOS_CTR:-}" ]; then
  RUNNER='[]'; REPO_IN="$ROOT"; run() { "$@"; }
else
  CTR="${POCKETOS_CTR:-pocketos-builder-ctr}"; REPO_IN=/workspace
  podman exec "$CTR" true 2>/dev/null || { echo "test-companion: the container $CTR is not running"; exit 1; }
  RUNNER="[\"$(command -v podman)\",\"exec\",\"-i\",\"$CTR\"]"; run() { podman exec -i "$CTR" "$@"; }
fi
WORK="${WORK:-/tmp/pocket-companion}"
if [ -z "${REUSE:-}" ]; then
  echo "building the daemons ..."
  (cd "$ROOT/daemons" && tar cf - --exclude target --exclude '*.o' --exclude pocket-musicd/pocket-musicd pocket-musicd pocket-webd) | run bash "$REPO_IN/scripts/companion/build.sh" "$WORK" "$REPO_IN"
fi
T="$REPO_IN/output/target"; LOADER=""
if run test -x "$REPO_IN/output/host/bin/aarch64-linux-gcc" && [ "$(run uname -m)" = aarch64 ]; then
  LOADER="$T/lib/ld-linux-aarch64.so.1 --library-path $T/usr/lib:$T/lib"
fi
. "$ROOT/scripts/webui/find-chrome.sh"
FFMPEG_IN="$LOADER ffmpeg"; [ -z "$LOADER" ] || FFMPEG_IN="$LOADER $T/usr/bin/ffmpeg"
# Films with two sound tracks and subtitles, made here once (the image's ffmpeg can't make H.264).
if ! run test -e "$WORK/films/ok4"; then
  if command -v ffmpeg >/dev/null 2>&1; then
    F="$(mktemp -d)"; bash "$ROOT/scripts/companion/films.sh" "$F"
    (cd "$F" && tar cf - .) | run sh -c "mkdir -p '$WORK/films' && tar xf - -C '$WORK/films' 2>/dev/null; touch '$WORK/films/ok4'"; rm -rf "$F"
  else echo "test-companion: no ffmpeg here, films are not tested"; fi
fi
FILMS=0; run test -e "$WORK/films/ok4" && FILMS=1
export RUNNER REPO_IN WORK LOADER CHROME FFMPEG_IN FILMS
[ $# -gt 0 ] || set -- output lost sync list art games film page page2 page3 page4 upload several dark
pids=""; port=18090
for p in "$@"; do
  [ -f "$ROOT/scripts/companion/$p.mjs" ] || { echo "test-companion: no part named $p"; exit 2; }
  port=$((port + 1)); PORT=$port node "$ROOT/scripts/companion/$p.mjs" & pids="$pids $!"
done
bad=0; for i in $pids; do wait "$i" || bad=1; done
[ "$bad" = 0 ] && echo "ALL PASSED" || echo "FAILED"
exit "$bad"
