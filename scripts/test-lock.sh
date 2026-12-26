#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The lock screen's A button: with nothing loaded it never starts anything, whatever is on the card; with a song loaded it
# plays / pauses. The real UI, headless, with a stand-in for pocket-musicd and a made-up video file.
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
export POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-}"
if [ -z "$POCKETOS_UI_BIN" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
python3 - "$D" <<'P'
import os, socket, subprocess, sys, threading
d = sys.argv[1]; os.makedirs(d + "/video"); open(d + "/video/Made up.mp4", "wb").write(b"\0" * 4096)
W = ["wait"] * 12
def run(name, title, keys):
    got, sock = [], "%s/%s" % (d, name)
    s = socket.socket(socket.AF_UNIX); s.bind(sock); s.listen(16)
    def serve():
        while True:
            c, _ = s.accept(); w = c.makefile().readline().strip(); got.append(w)
            try: c.sendall(("playing=0|index=0|count=%d|title=%s|artist=|album=|pos=0|dur=60\n" % (3 if title else 0, title)).encode() if w.startswith("STATUS") else b"OK\n")
            except OSError: pass
            c.close()
    threading.Thread(target=serve, daemon=True).start()
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_SNAPSHOT=d + "/o.bmp", POCKETOS_UI_MODE="console", POCKETOS_KEYS=",".join(W + keys + W),
             POCKETOS_PREFS="%s.conf" % sock, POCKETOS_RECENTS="%s.tsv" % sock, POCKET_FILES_ROOT=d, POCKET_SD2_ROOT=d + "/none", POCKET_VIDEO_DIR=d + "/video",
             POCKET_MUSIC_DIR=d + "/none", POCKET_ROMS_DIR=d + "/none", POCKET_BOOKS_ROOT=d + "/none", POCKET_MUSIC_SOCK=sock)
    p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd="frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, timeout=60)
    assert p.returncode == 0 and "locked" in p.stderr, p.stderr[-400:]
    assert any(g.startswith("STATUS") for g in got), got
    return [g for g in got if g.split()[0] in ("TOGGLE", "PLAY", "NEXT", "PREV", "SELECT", "LIBSELECT", "JUMP", "PLAYFILE", "QUEUE")]
none = run("none", "", ["power"] + W + ["a", "wait", "x", "wait", "l1", "wait", "r1"])
assert none == [], "nothing was on, and the lock screen sent %s" % none
print("nothing loaded: A, X, L1 and R1 do nothing")
song = run("song", "Made up song", ["power"] + W + ["a"])
assert song == ["TOGGLE"], song
print("a song loaded: A plays / pauses")
print("ALL PASSED")
P
