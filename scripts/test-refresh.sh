#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Test of the Games shelf: handhelds before consoles, each by company; "Refresh" finds games that came and went while it is
# open, in both looks, B stops it, and A right after that starts it again; and which region a Saturn disc is for (its cheats fit one only). The real UI, made-up
# games. POCKETOS_UI_BIN: a build of your own. KEEP_SHOTS=<folder> keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap '[ -z "${KEEP_SHOTS:-}" ] || cp "$D"/*.png "$KEEP_SHOTS"/; rm -rf "$D"' EXIT
mkdir "$D/discs"
cc -std=c11 -Wall -Wextra -Werror -D_GNU_SOURCE -Ifrontend/src -o "$D/region" scripts/testdata/saturn-region.c frontend/src/domains/games/cheat_sat_id.c
"$D/region" "$D/discs"
export SNAPSHOT_NO_BUILD=1 POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-$D/ui}"
[ -x "$POCKETOS_UI_BIN" ] || make -s -j4 -C frontend TARGET="$POCKETOS_UI_BIN" OBJDIR="$D/obj"

W=$(printf ',wait%.0s' $(seq 1 80))
# run <name> <look> <keys>: the card changes once Games has read it, before Refresh starts
run() {
    local r="$D/$1" k
    for k in snes/one.sfc snes/two.sfc psx/three.cue gba/four.gba atarilynx/five.lnx dreamcast/six.chd; do mkdir -p "$r/roms/${k%/*}"; echo x > "$r/roms/$k"; done
    ( for _ in $(seq 1 300); do [ -f "$r/.pocketos/games.tsv" ] && break; sleep 0.02; done
      cp "$r/.pocketos/games.tsv" "$D/$1.before" 2>/dev/null || true
      echo x > "$r/roms/snes/new.sfc"; echo x > "$r/roms/gba/new.gba"; rm "$r/roms/snes/one.sfc" ) &
    POCKETOS_SNAPSHOT_STATES=1 POCKETOS_UI_LOOK=$2 POCKET_FILES_ROOT="$r" POCKET_ROMS_DIR="$r/roms" POCKET_SD2_ROOT="$r/none" scripts/snapshot-ui.sh "$D/$1.png" "$3" > "$D/$1.log" 2>&1 || { cat "$D/$1.log"; exit 1; }
    cp "$r/.pocketos/games.tsv" "$D/$1.after"
}
T="right,right,right,right,right"
run classic classic "a,wait,$T,wait,wait,wait,wait,wait,wait,wait,wait,a$W" &
run dots dots "right,a,wait,$T,wait,wait,wait,wait,wait,wait,wait,wait,a$W" &
run stop dots "right,a,wait,$T,wait,wait,wait,wait,wait,wait,wait,wait,a,wait,b$W" &
run again dots "right,a,wait,$T,wait,wait,wait,wait,wait,wait,wait,wait,a,b,a$W" &
wait
python3 - "$D" <<'P'
import sys
D = sys.argv[1] + "/"
bad = 0
def ok(good, what):
    global bad
    print("ok  " if good else "FAIL", what); bad |= not good
def lines(n): return [l.rstrip("\n").split("\t") for l in open(D + n, encoding="utf-8")]
games = lambda n: {l[1] + "/" + l[2] for l in lines(n) if l[0] == "g"}
order = [l[1] for l in lines("dots.before") if l[0] == "s"]
ok(order == ["atarilynx", "gba", "snes", "dreamcast", "psx"], "handhelds, then consoles, each by company: " + " ".join(order))
for n in ("classic", "dots", "again"):
    a, b = games(n + ".before"), games(n + ".after")
    ok(b - a == {"snes/new.sfc", "gba/new.gba"} and a - b == {"snes/one.sfc"}, n + ": Refresh finds two new games and the one that is gone")
ok(games("stop.before") == games("stop.after"), "B stops it: the library stays as it was")
sys.exit(bad)
P
