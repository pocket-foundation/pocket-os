#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The look in the first start and its wallpaper: Console UI brings the dotted planets (orbits), Classic UI keeps hills, a wallpaper that
# was chosen stays; changing the look later in Settings never touches the wallpaper. And every stock picture has its files and
# is in exactly one collection. The real UI, headless.   POCKETOS_UI_BIN: a build of your own.   KEEP=<folder> keeps the pictures.
set -euo pipefail
unset POCKETOS_UI_LOOK   # the saved one counts here
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export UI="${POCKETOS_UI_BIN:-$D/ui}"
[ -x "$UI" ] || make -s -j4 -C frontend TARGET="$UI" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
W=wait,wait,wait,wait,wait,wait,wait,wait
run() {   # <name> <setup: 1|0> <settings> <keys>
    local d="$D/$1"; mkdir -p "$d/card"; printf '%b' "$3" > "$d/settings.conf"
    (cd frontend; POCKETOS_SETUP=$2 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy POCKETOS_SNAPSHOT="$d/o.bmp" POCKETOS_SNAPSHOT_KEEP_PREFS=1 POCKETOS_KEYS="$4,$W" POCKETOS_PREFS="$d/settings.conf" \
     POCKETOS_RECENTS="$d/r" POCKET_FILES_ROOT="$d/card" POCKET_SD2_ROOT="$D/no" POCKET_ROMS_DIR="$D/no" POCKET_MUSIC_DIR="$D/no" POCKET_VIDEO_DIR="$D/no" POCKET_BOOKS_ROOT="$D/no" "$UI" > "$d/log" 2>&1) || true
    [ -z "${KEEP:-}" ] || cp "$d/o.bmp" "$KEEP/$1.bmp"
}
bad=0
is() {   # <name> <look> <wallpaper> <what>
    local got; got="$(sed -n 's/^ui_look=//p' "$D/$1/settings.conf") $(sed -n 's/^lock_wall=//p' "$D/$1/settings.conf")"
    if [ "$got" = "$2 $3" ]; then echo "ok    $4"; else echo "WRONG $4: look and wallpaper '$got', wanted '$2 $3'"; bad=1; fi
}
OURS=$(sed -n 's/^#define WALL_CONSOLE *\([0-9]*\).*/\1/p' frontend/src/core/wallpaper.h)
run console 1 "" "$W,a,wait,a" &
run classic 1 "" "$W,a,wait,right,wait,a" &
run mind    1 "" "$W,a,wait,right,wait,left,wait,a" &
run back    1 "" "$W,a,wait,right,wait,a,wait,b,wait,left,wait,a" &
run skip    1 "" "$W,y,$W,a" &
run own     1 "lock_wall=3\n" "$W,a,wait,right,wait,left,wait,a" &
for l in "update " "dots ui_look=1\n" "old ui_look=0\n"; do run "${l%% *}" 0 "ui_mode=0\nlock_wall=8\n${l#* }" "$W" & done   # 1.0.4 knew no ui_look
run to_c    0 "ui_look=1\nlock_wall=$OURS\n" "down,down,down,right,right,right,right,a,$W,a,$W,down,down,a,wait,up,a" &
run to_d    0 "ui_look=0\nlock_wall=0\n" "left,left,a,$W,a,$W,down,down,a,wait,down,a" &
run to_d2   0 "ui_look=0\nlock_wall=8\n" "left,left,a,$W,a,$W,down,down,a,wait,down,a" &
wait
is console 1 "$OURS" "first start, Console UI: the dotted wallpaper"
is classic 0 0 "first start, Classic UI: hills"
is mind    1 "$OURS" "first start, looked at Classic UI, took Console UI"
is back    1 "$OURS" "first start, went back and changed to Console UI"
is skip    1 "$OURS" "first start skipped: Console UI with its wallpaper"
is own     1 3 "first start with a wallpaper chosen before (a restored card): it stays"
if cmp -s "$D/update/o.bmp" "$D/dots/o.bmp" && ! cmp -s "$D/update/o.bmp" "$D/old/o.bmp" && grep -q '^lock_wall=8$' "$D/update/settings.conf"; then echo "ok    update from 1.0.4: Console UI, the wallpaper stays"; else echo "WRONG update from 1.0.4: not the new Console UI"; bad=1; fi
is to_c    0 "$OURS" "Settings, to Classic UI: the wallpaper stays"
is to_d    1 0 "Settings, to Console UI: hills stays"
is to_d2   1 8 "Settings, to Console UI: the chosen wallpaper stays"
python3 - <<'P' || bad=1
import re, os
s = open("frontend/src/core/wall_list.c", encoding="utf-8").read()
names = re.findall(r'"([a-z]+)"|(NULL)', re.sub(r"/\*.*?\*/", "", s[s.index("NAMES[WALL_ID_MAX]"):s.index("static const char *const TABS")], flags=re.S))
ids = {i + 1: a for i, (a, _) in enumerate(names) if a}
sets = [int(x) for x in re.findall(r"\d+", s[s.index("SETS[WALL_TAB_N]"):].split("{0},", 1)[1].split("};", 1)[0])]
gone = [n + e for n in ids.values() for e in (".png", ".thumb.png") if not os.path.exists("frontend/assets/wallpapers/" + n + e)]
n = int(re.search(r"WALL_STOCK_N +(\d+)", open("frontend/src/core/wallpaper.h").read()).group(1))
ok = sorted(sets) == sorted(ids) and not gone and len(ids) == n and 100 not in ids and 101 not in ids
print("ok   " if ok else "WRONG", "%d stock pictures, each in one collection, files there" % len(ids), gone or "")
raise SystemExit(not ok)
P
[ "$bad" = 0 ] && echo "ALL PASSED"
exit "$bad"
