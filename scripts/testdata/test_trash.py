# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-trash.sh. Each has its own card and runs beside the others."""
import os, shutil, struct, subprocess, sys, time, zlib
from concurrent.futures import ThreadPoolExecutor

D, HERE = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
SOME = ["wait"] * 25
DAY = 86400
NOW = int(time.time())
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # Console UI; its tiles are in other places
HOME = (["right"] * 3, ["right", "down", "down", "left", "left"])
OPEN = HOME[DOTS] + ["a"] + SOME   # Home: photos
Y_DELETE = ["y"] + ["down"] * (4 if DOTS else 2) + ["a"] + SOME   # Console UI: one list, Classic UI: rows of two
Y_TRASH = ["y"] + (["down"] * 5 if DOTS else ["down", "down", "right"]) + ["a"] + SOME
T_GONE, T_ALL, T_EMPTY = (["down"], ["down"] * 2, ["down"] * 3) if DOTS else (["right"], ["down"], ["down", "right"])   # in the trash: delete for good, put all back, empty


def png(path, rgb):
    raw = b"".join(b"\0" + bytes(rgb) * 64 for _ in range(48))
    def chunk(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 64, 48, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


class Card:
    def __init__(self, name, photos=("a", "b", "c", "d")):
        self.name, self.dir = name, "%s/%s" % (D, name)
        self.ph, self.tr = self.dir + "/photos", self.dir + "/.pocketos/trash"
        os.makedirs(self.ph)
        for i, p in enumerate(photos):
            png("%s/%s.png" % (self.ph, p), (40 + 50 * i, 200 - 40 * i, 90 + 30 * i))

    def run(self, keys, mode="console", tag="", **env):
        shot = "%s/%s%s-%s.bmp" % (D, self.name, tag, mode)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE=mode, POCKETOS_THEME="1", POCKETOS_SNAPSHOT=shot, POCKETOS_SNAPSHOT_STATES="1",
                 POCKETOS_KEYS=",".join(keys), POCKETOS_PREFS=self.dir + "/prefs", POCKETOS_RECENTS=self.dir + "/recents", POCKET_FILES_ROOT=self.dir,
                 POCKET_PHOTOS_ROOT=self.ph, POCKET_SD2_ROOT=self.dir + "/sd2", POCKET_ROMS_DIR=D + "/none", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none", POCKET_BOOKS_ROOT=D + "/none")
        e.update(env)
        p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60)
        assert p.returncode == 0, "the UI ended with %s" % p.returncode
        if os.environ.get("KEEP"):
            shutil.copy(shot, os.environ["KEEP"])

    def photos(self):
        return "".join(sorted(f[:-4] for f in os.listdir(self.ph) if f.endswith(".png")))

    def index(self):
        p = self.tr + "/index.tsv"
        return [l.rstrip("\n").split("\t") for l in open(p)] if os.path.exists(p) else []

    def boxes(self):
        return sorted(f for f in os.listdir(self.tr) if f not in ("index.tsv", "due")) if os.path.isdir(self.tr) else []

    def held(self, name, when, folder=False, orig=None):
        i = "%d-%d" % (max(when, 0), len(self.boxes()) + 100)
        os.makedirs("%s/%s" % (self.tr, i))
        p = "%s/%s/%s" % (self.tr, i, name)
        if folder:
            os.makedirs(p + "/deep/er")
            open(p + "/deep/er/x.txt", "w").write("x")
            os.symlink(self.ph, p + "/link")
        else:
            png(p, (200, 30, 30))
        open(self.tr + "/index.tsv", "a").write("%s\t%d\t%s\t%s\n" % (i, when, orig or self.ph, name))
        return i

    def due(self, t=None):
        p = self.tr + "/due"
        if t is not None:
            open(p, "w").write("%d\n" % t)
        return int(open(p).read()) if os.path.exists(p) else 0


def wall():
    """delete from the wall: one photo, still whole in the trash; X in the trash puts it back"""
    c = Card("wall")
    want = open(c.ph + "/b.png", "rb").read()
    c.run(OPEN + ["right"] + Y_DELETE)
    assert c.photos() == "acd" and len(c.index()) == 1, (c.photos(), c.index())
    i = c.index()[0]
    assert i[2:] == [c.ph, "b.png"] and open("%s/%s/b.png" % (c.tr, i[0]), "rb").read() == want
    c.run(OPEN + Y_TRASH + ["x"] + SOME, tag="-back")
    assert c.photos() == "abcd" and c.index() == [] and c.boxes() == [], (c.photos(), c.boxes())
    assert open(c.ph + "/b.png", "rb").read() == want


def viewer(mode="console"):
    """delete while looking: the next one shows, at the end the one before; the last one closes the viewer"""
    c = Card("viewer_" + mode)
    dots = DOTS and mode == "console"
    gone = ["y"] + ["down"] * (4 if dots else 2) + ["a"] + SOME
    OPEN = HOME[dots] + ["a"] + SOME
    c.run(OPEN + ["right", "right", "a"] + SOME + gone + gone + gone, mode)
    assert c.photos() == "a" and [x[3] for x in c.index()] == ["c.png", "d.png", "b.png"], (c.photos(), c.index())
    c.run(OPEN + ["a"] + SOME + gone + ["y"] + SOME, mode, tag="-last")   # the wall is empty now, Y opens the trash
    assert c.photos() == "" and len(c.index()) == 4, c.index()


def viewer_modern():
    """the same in the other look"""
    viewer("modern")


def good():
    """delete for good and empty: only after the question, cancel is first; other files in the trash stay"""
    c = Card("good")
    c.held("note.txt", NOW - DAY)
    for n in "pqr":
        c.held(n + ".png", NOW - 2 * DAY)
    ask = OPEN + Y_TRASH + ["y"] + T_GONE + ["a"]
    c.run(ask + ["a"] + SOME, tag="-cancel")
    assert len(c.index()) == 4, c.index()
    c.run(ask + ["right"] + SOME, tag="-ask")
    c.run(ask + ["right", "a"] + SOME + SOME, tag="-one")
    assert len(c.index()) == 3 and len(c.boxes()) == 3, (c.index(), c.boxes())
    c.run(OPEN + Y_TRASH + ["y"] + T_EMPTY + ["a", "right", "a"] + SOME + SOME, tag="-all")
    assert [x[3] for x in c.index()] == ["note.txt"] and len(c.boxes()) == 1 and c.photos() == "abcd", (c.index(), c.boxes())


def taken():
    """put all back: a name in use since then is kept, the old one gets a number; a folder that is gone is made again"""
    c = Card("taken")
    c.held("a.png", NOW - DAY)
    c.held("z.png", NOW - DAY, orig=c.ph + "/trip")
    before = open(c.ph + "/a.png", "rb").read()
    c.run(OPEN + Y_TRASH + ["y"] + T_ALL + ["a"] + SOME)
    assert open(c.ph + "/a.png", "rb").read() == before and os.path.exists(c.ph + "/a (2).png") and os.path.exists(c.ph + "/trip/z.png"), os.listdir(c.ph)
    assert c.index() == [] and c.boxes() == []


def days():
    """32 days: the first look only notes it, the second a day later removes it; 29 days stay; no link is followed"""
    c = Card("days")
    c.held("old.png", NOW - 32 * DAY)
    c.held("folder", NOW - 40 * DAY, folder=True)
    c.held("young.png", NOW - 29 * DAY)
    c.run(OPEN)
    assert len(c.index()) == 3 and abs(c.due() - NOW) < 120, (c.index(), c.due())
    c.run(OPEN, tag="-same-day")
    assert len(c.index()) == 3
    c.held("late.png", NOW - 30 * DAY - 3600)   # too old now, but it was not at the first look
    c.due(NOW - DAY - 60)
    c.run(OPEN + SOME + SOME, tag="-next-day")
    assert sorted(x[3] for x in c.index()) == ["late.png", "young.png"] and len(c.boxes()) == 2 and c.photos() == "abcd", (c.index(), c.boxes(), c.photos())


def clock():
    """no clock: nothing goes; deleted without a date: 30 days from when it is known; a clock far ahead for a day costs nothing"""
    c = Card("clock")
    c.held("dateless.png", 500)
    c.held("old.png", NOW - 50 * DAY)
    c.due(NOW - 5 * DAY)
    c.run(OPEN + SOME, POCKETOS_FAKE_CLOCK="0")
    assert len(c.index()) == 2 and c.index()[0][1] == "500", c.index()
    c2 = Card("ahead")
    c2.held("mine.png", NOW - DAY)
    c2.run(OPEN + SOME, POCKETOS_FAKE_CLOCK=str(NOW + 400 * DAY))
    assert len(c2.index()) == 1 and c2.due() > NOW + 300 * DAY, (c2.index(), c2.due())
    c2.run(OPEN + SOME, tag="-right-again")
    assert len(c2.index()) == 1 and c2.due() == 0, (c2.index(), c2.due())
    c.due(NOW)
    c.run(OPEN + SOME, tag="-set")
    d = dict((x[3], int(x[1])) for x in c.index())
    assert len(d) == 2 and abs(d["dateless.png"] - NOW) < 120, d


def cut():
    """what a power cut left half removed goes the next time; a damaged list never points outside"""
    c = Card("cut")
    os.makedirs(c.tr + "/123-1.gone/x")
    open(c.tr + "/123-1.gone/x/y", "w").write("1")
    open(c.tr + "/index.tsv", "w").write("../..\t%d\t%s\tphotos\nbroken line\n" % (NOW - 90 * DAY, c.ph))
    c.due(NOW - 3 * DAY)
    c.run(OPEN + SOME + SOME)
    assert "123-1.gone" not in c.boxes() and c.photos() == "abcd", c.boxes()


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(4) as pool:
    res = list(pool.map(one, [wall, viewer, viewer_modern, good, taken, days, clock, cut]))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
