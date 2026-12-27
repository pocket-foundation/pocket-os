#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The side switch and the sound over a restart of the UI (it starts anew after every port): volume keys never undo the
# switch, an unmute by hand (Control Center) stays, a flip
# or a new start of the handheld ends it. The real UI, headless, with its own run folder.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
bad=0
run() {   # <run folder> <switch 0|1> <keys>: prints "muted" or "on", and "by hand"
    mkdir -p "$D/$1"
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy POCKETOS_SNAPSHOT="$D/o.bmp" POCKETOS_UI_MODE=console POCKETOS_SIDE="$2" POCKET_RUN_DIR="$D/$1" \
    POCKETOS_KEYS="wait,wait,$3,wait,wait" POCKETOS_PREFS="$D/$1.conf" POCKETOS_RECENTS="$D/$1.tsv" POCKET_FILES_ROOT="$D" POCKET_SD2_ROOT="$D/none" \
    POCKET_ROMS_DIR="$D/none" POCKET_MUSIC_DIR="$D/none" POCKET_VIDEO_DIR="$D/none" POCKET_BOOKS_ROOT="$D/none" POCKET_MUSIC_SOCK="$D/none.sock" \
        "$POCKETOS_UI_BIN" 2>&1 >/dev/null | sed -n 's/.*sound at start: //p'
}
is() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: '$2', wanted '$3'"; bad=1; fi; }
is "switch off: sound"                          "$(run a 0 wait)"  "on"
is "switch on: muted"                           "$(run b 1 wait)"  "muted"
is "still muted after a restart"                "$(run b 1 volup,volup,voldown)" "muted"
is "volume keys did not unmute it"              "$(run b 1 menu,right,left,b)" "muted"
is "nor did the Control Center's volume"        "$(run b 1 menu,a,b)" "muted"
is "A in the Control Center unmuted: stays on"  "$(run b 1 wait)"  "on (set by hand)"
is "and after one more restart"                 "$(run b 1 switch,wait,switch)"  "on (set by hand)"
is "the switch was moved: nothing kept"         "$(run b 1 wait)"  "muted"
is "unmuted again"                              "$(run b 1 menu,a,b)" "muted"
is "the switch moved while the UI was away"     "$(run b 0 wait)"  "on"
is "a new start of the handheld: muted"         "$(run c 1 wait)"  "muted"
[ "$bad" = 0 ] && echo "ALL PASSED"
exit "$bad"
