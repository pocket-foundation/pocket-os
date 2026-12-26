# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-recents.sh. Each has its own card and runs beside the others."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
SOME = ["wait"] * 24


class Card:
    def __init__(self, name):
        self.name, self.dir, self.env = name, "%s/%s" % (D, name), {}
        for s, e in (("gba", "gba"), ("snes", "sfc")):
            os.makedirs("%s/roms/%s" % (self.dir, s))
            for i in range(6):
                open("%s/roms/%s/Made Up %02d.%s" % (self.dir, s, i, e), "wb").write(b"x" * 64)

    def run(self, keys, mode="console", shot="", text=0):
        """how many times a game was started, all runs of this card together"""
        pic = "%s/%s-%s%s.bmp" % (D, self.name, mode, shot)
        open(self.dir + "/prefs", "a").write("ui_text=%d\ngame_resume=0\n" % text)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE=mode, POCKETOS_THEME="1", POCKETOS_SNAPSHOT=pic, POCKETOS_SNAPSHOT_STATES="1",
                 POCKETOS_KEYS=",".join(keys), POCKETOS_PREFS=self.dir + "/prefs", POCKETOS_RECENTS=self.dir + "/recents", POCKET_FILES_ROOT=self.dir, POCKET_SD2_ROOT=D + "/none",
                 POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none", POCKET_BOOKS_ROOT=D + "/none", POCKET_LIBRETRO_CORES=D + "/cores",
                 FAKE_LOG=self.dir + "/log", FAKE_KB="20")
        e = {k: v for k, v in dict(e, **self.env).items() if v is not None}
        p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace", timeout=90)
        assert p.returncode == 0, "the UI ended with %s" % p.returncode
        if os.environ.get("KEEP"):
            shutil.copy(pic, os.environ["KEEP"])
        return p.stderr.count("[games] pacing")

    def past(self, *games):
        """these were played, the first one last"""
        with open(self.dir + "/recents", "w") as f:
            for i, g in enumerate(games):
                f.write(LINE % dict(ts=1798200000 - i * 5000, path="%s/roms/%s" % (self.dir, g), title=os.path.basename(g)[:-4]))


LINE = "1\t%(ts)d\t%(title)s\t-\t%(path)s\t-1\n"   # 1 = a game


def starts(mode="console"):
    """Home, left, A: the games played last; A there starts one, quitting comes back to the list, A starts again; B, then A on Games opens the shelf"""
    c = Card("starts_" + mode)
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    assert c.run(["left", "a"] + SOME, mode, "-list") == 0
    assert c.run(["left", "a"] + SOME + ["down", "a"] + SOME + ["fn-start"] + SOME + ["a"] + SOME + ["fn-start"] + SOME, mode, "-back") == 2
    c.run(["left", "a"] + SOME + ["l1", "r1", "left", "b"] + SOME, mode, "-home")
    c.run(["left", "a"] + SOME + ["b"] + SOME + ["right", "a"] + SOME, mode, "-games")
    c.run(["left", "a"] + SOME, mode, "-large", 2)


def starts_modern():
    """the same in the other look"""
    starts("modern")


def update():
    """an update starts the other system slot: the list is on the card beside the settings; one from an older version is taken over"""
    c = Card("update")
    sys_dir = c.dir + "/slot/.config/pocketos"
    os.makedirs(sys_dir)
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    os.rename(c.dir + "/recents", sys_dir + "/recents.tsv")
    c.env = dict(POCKETOS_RECENTS=None, HOME=c.dir + "/slot")
    c.run(["left", "a"] + SOME)
    shutil.rmtree(c.dir + "/slot")
    os.makedirs(c.dir + "/slot")
    assert c.run(["left", "a"] + SOME + ["down", "a"] + SOME + ["fn-start"] + SOME, shot="-after") == 1, "the list was gone after an update"
    assert sum(1 for _ in open(c.dir + "/recents.tsv")) == 2


def empty(mode="console"):
    """nothing played yet: it says so, and A starts nothing"""
    c = Card("empty_" + mode)
    assert c.run(["left", "a"] + SOME + ["a", "y", "b", "a"] + SOME, mode) == 0


def empty_modern():
    empty("modern")


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(4) as pool:
    res = list(pool.map(one, [starts, starts_modern, update, empty, empty_modern]))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
