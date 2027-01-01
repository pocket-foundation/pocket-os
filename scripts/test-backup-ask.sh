#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# A running backup is never stopped without a question: power off, restart and a PortMaster game ask first, "keep" goes
# on with the backup, "stop" ends it. The real UI, headless, with a made-up backup helper that takes long.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures there.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
UI="${POCKETOS_UI_BIN:-}"
if [ -z "$UI" ]; then
    UI="$D/ui"; make -s -j4 -C frontend TARGET="$UI" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
mkdir -p "$D/lib" "$D/roms/ports"; echo '#!/bin/sh' > "$D/roms/ports/Made up.sh"
cat > "$D/lib/pocket-backup" <<'H'
#!/bin/sh
trap 'echo stopped >> "$BK_LOG"; exit 1' TERM
echo started >> "$BK_LOG"; i=0
while [ $i -lt 300 ]; do echo "progress $i 300"; i=$((i + 1)); sleep 0.1; done
H
chmod 755 "$D/lib/pocket-backup"
OPEN="right,right,right,right,right,right,a,wait,down,down,right,right,a,wait,down,down,down,wait,a,wait,wait"   # Settings > System > Backup and restore
RUN="$OPEN,a,wait,wait,wait"
bad=0
run() {   # <name> <keys>
    mkdir -p "$D/$1"
    (cd frontend; BK_LOG="$D/$1/helper" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy POCKETOS_SYS_LIVE=1 POCKET_LIBEXEC="$D/lib" POCKETOS_SNAPSHOT="$D/$1/o.bmp" POCKETOS_UI_MODE=console \
     POCKET_RUN_DIR="$D/$1" POCKETOS_KEYS="$2,wait,wait,wait" POCKETOS_PREFS="$D/$1/p.conf" POCKETOS_RECENTS="$D/$1/r.tsv" POCKET_FILES_ROOT="$D" POCKET_SD2_ROOT="$D/none" \
     POCKET_ROMS_DIR="$D/roms" POCKET_MUSIC_DIR="$D/none" POCKET_VIDEO_DIR="$D/none" POCKET_BOOKS_ROOT="$D/none" POCKET_MUSIC_SOCK="$D/none.sock" "$UI" > "$D/$1/log" 2>&1) || true
    [ -z "${KEEP:-}" ] || cp "$D/$1/o.bmp" "$KEEP/$1.bmp"
}
is() {   # <what> <name> <wanted line in the log, or "-" for none of them>
    local got; got="$(sed -n -e 's/^\[PocketOS\] \(backup stopped: .*\)$/\1/p' -e 's/^\[PocketOS\] \(power dialog: .*\)$/\1/p' "$D/$2/log" | tr '\n' ' ')"
    got="${got:--}"
    # Stopped at once, the helper may not have come to write its line: the UI saying it stopped one is proof enough.
    if [ "$4" = 1 ] && [ ! -s "$D/$2/helper" ] && [ "${got#backup stopped}" = "$got" ]; then echo "WRONG $1: the backup never started"; bad=1
    elif [ "${got% }" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: '$got', wanted '$3'"; bad=1; fi
}
if [ "${POCKETOS_UI_LOOK:-}" != classic ]; then
    OPEN="start,wait,down,down,right,right,a,wait,down,down,down,wait,a,wait,wait"; RUN="$OPEN,a,wait,wait,wait"
fi
P="power-long,wait,right,right"
G="b,wait,b,wait,b,wait,left,left,left,left,left,left,wait,a,wait,wait,right,wait,right,wait,right,wait,right,wait,right,wait,right,wait,a,wait,wait"   # Home > Games > the ports, the backup goes on
[ "${POCKETOS_UI_LOOK:-}" = classic ] || G="b,wait,b,wait,b,wait,a,wait,wait,down,wait,a,wait,wait"
run page  "$RUN" &
run ask   "$RUN,$P,right,a" &
run keep  "$RUN,$P,right,a,wait,a" &
run back  "$RUN,$P,right,a,wait,b" &
run off   "$RUN,$P,right,a,wait,right,a" &
run again "$RUN,$P,a,wait,right,a" &
run list  "$RUN,$G" &
run port  "$RUN,$G,a,wait,right,a" &
run pask  "$RUN,$G,a" &
run none  "wait,$P,a" &
wait
is "power off asks"                     ask   - 1
is "keep: nothing is stopped"           keep  - 1
is "B keeps it too"                     back  - 1
is "stop and power off"                 off   "backup stopped: Stop and power off" 1
is "stop and restart"                   again "backup stopped: Stop and restart" 1
is "a port: stop and start"               port  "backup stopped: Stop and start" 1
is "no backup: no question"             none  "power dialog: restart" 0
[ "$bad" = 0 ] && echo "ALL PASSED"
exit "$bad"
