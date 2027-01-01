# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-wallpaper.sh. Each has its own settings folder and runs beside the others."""
import os, shutil, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
SOME = ["wait"] * 16
OPEN = {"console": (["left", "left", "a"] if os.environ.get("POCKETOS_UI_LOOK") == "classic" else ["start"]) + SOME + ["a"] + SOME + ["a"] + SOME, "modern": ["left", "left", "a"] + SOME + ["a"] + SOME + ["a"] + SOME}   # Home, Settings, Look, Wallpaper


def bmp(path):
    w, h = 1024, 768
    row = b"".join(bytes((90, 60 + x // 8, 40)) for x in range(w))
    open(path, "wb").write(b"BM" + struct.pack("<IIIIiiHHIIiiII", 54 + len(row) * h, 0, 54, 40, w, h, 1, 24, 0, len(row) * h, 2835, 2835, 0, 0) + row * h)


def run(name, keys, wall, recent, mode="console", photo=True):
    """-> (is the photo still there, lock_wall, the list of last used)"""
    d = "%s/%s-%s" % (D, name, mode)
    os.makedirs(d + "/card", exist_ok=True)
    if photo:
        bmp(d + "/lock-wallpaper.bmp")
    open(d + "/settings.conf", "w").write("lock_wall=%d\n" % wall + "".join("wall_used%d=%s\n" % (i + 1, v) for i, v in enumerate(recent.split(","))))
    shot = d + ".bmp"
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE=mode, POCKETOS_THEME="1", POCKETOS_SNAPSHOT=shot, POCKETOS_SNAPSHOT_KEEP_PREFS="1",
             POCKETOS_KEYS=",".join(OPEN[mode] + keys), POCKETOS_PREFS=d + "/settings.conf", POCKETOS_RECENTS=d + "/recents", POCKET_FILES_ROOT=d + "/card", POCKET_SD2_ROOT=D + "/none",
             POCKET_ROMS_DIR=D + "/none", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none", POCKET_BOOKS_ROOT=D + "/none")
    p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
    assert p.returncode == 0, "the UI ended with %s" % p.returncode
    if os.environ.get("KEEP"):
        shutil.copy(shot, os.environ["KEEP"])
    c = dict(l.rstrip("\n").split("=", 1) for l in open(d + "/settings.conf") if "=" in l)
    return os.path.exists(d + "/lock-wallpaper.bmp"), int(c.get("lock_wall", 0)), [int(c.get("wall_used%d" % i, 0)) for i in range(1, 6) if c.get("wall_used%d" % i, "0") != "0"]


REMOVE = ["y", "down", "down", "down", "a"] + SOME


def photo(mode="console"):
    """my photo, in use: one press only asks, B keeps it, the second press removes it and hills is back"""
    assert run("ask", REMOVE, 100, "2,3,0,0,0", mode)[0]
    assert run("keep", REMOVE + ["b", "b"] + SOME, 100, "2,3,0,0,0", mode)[0]
    there, wall, last = run("gone", REMOVE + ["a"] + SOME, 100, "2,3,0,0,0", mode)
    assert not there and wall == 0 and last == [2, 3], (there, wall, last)


def photo_modern():
    """the same in the other look"""
    photo("modern")


def stock():
    """a stock picture used before leaves the list with one press; the photo and the one in use stay"""
    there, wall, last = run("stock", ["l1"] * 14 + ["left"] * 6 + ["right"] + REMOVE, 3, "3,2,5,0,0")
    assert there and wall == 3 and last == [3, 5], (there, wall, last)


def in_use():
    """the picture in use, plain and add a photo have no remove: the row before it is the last one"""
    for i, go in enumerate((["left"] * 6, ["right"] * 3, ["right"] * 6)):
        there, wall, last = run("in_use%d" % i, ["l1"] * 14 + go + ["y"] + ["down"] * 5 + SOME, 3, "3,2,0,0,0")
        assert there and wall == 3 and last == [3, 2], (i, there, wall, last)


def one(t):
    try:
        t()
        return "ok    %-13s %s" % (t.__name__, t.__doc__), 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(4) as pool:
    res = list(pool.map(one, [photo, photo_modern, stock, in_use]))
print("\n".join(r for r, _ in res))
print("FAILED" if any(b for _, b in res) else "ALL PASSED")
sys.exit(any(b for _, b in res))
