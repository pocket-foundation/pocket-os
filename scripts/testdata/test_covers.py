# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-covers.sh. Each has its own card and runs beside the others."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

D, HERE = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
SOME = ["wait"] * 40
LONG = ["wait"] * 110
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # the new look: other places on the shelf of Games
FIRST = ["down"] if DOTS else ["down", "right", "right"]
WALL = ["a"] + FIRST + ["a"] + SOME               # Home, Games on the first system, its wall
SNES = ["a"] + FIRST + ["right", "a"] + SOME + ["y", "right", "a"]   # the second system, Y, Covers under this system
SHELF = {"console": ["a"] + (["right"] * 3 if DOTS else ["down"]) + ["a"], "modern": ["a", "left", "up", "a"]}


class Card:
    def __init__(self, name):
        self.name, self.dir = name, "%s/%s" % (D, name)
        for s, e in (("gba", "gba"), ("snes", "sfc")):
            os.makedirs("%s/roms/%s" % (self.dir, s))
            for i in range(12):
                open("%s/roms/%s/Made Up %02d.%s" % (self.dir, s, i, e), "wb").write(b"x" * 64)

    def run(self, keys, mode="console", **env):
        shot = "%s/%s-%s.bmp" % (D, self.name, mode)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE=mode, POCKETOS_THEME="1", POCKETOS_SNAPSHOT=shot,
                 POCKETOS_KEYS=",".join(keys), POCKETOS_PREFS=self.dir + "/prefs", POCKETOS_RECENTS=self.dir + "/recents", POCKET_FILES_ROOT=self.dir,
                 POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none",
                 POCKET_BOOKS_ROOT=D + "/none", POCKET_SCRAPER=HERE + "/fake-scraper.py", FAKE_DIR=self.dir)
        e.pop("POCKET_SCRAPER_FAKE", None)
        e.update(env)
        assert len(keys) <= 512, "too many keys for one run"
        p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=90)
        assert p.returncode == 0, "the UI ended with %s" % p.returncode
        if os.environ.get("KEEP"):
            shutil.copy(shot, os.environ["KEEP"])
        log = self.dir + "/log"
        return open(log).read().splitlines() if os.path.exists(log) else []

    def results(self, system, *rows):
        d = "%s/ES-DE/downloaded_media/%s/.pocket-scraper" % (self.dir, system)
        os.makedirs(d, exist_ok=True)
        with open(d + "/results.tsv", "w") as f:
            for rel, state, flags, art in rows:
                f.write("\t".join((rel, state, "60", flags, "src", art, "-", "0", "1")) + "\n")


def runs(log):
    return [l for l in log if l.startswith("run")]


def one_press():
    """Y, Covers under this system: the app opens on that system and starts nothing; A gets that system only, B leaves it running, it ends by itself"""
    c = Card("one_press")
    assert not runs(c.run(SNES + SOME))
    log = c.run(SNES + SOME + ["a"] + SOME + ["b"] + LONG)
    assert len(runs(log)) == 1 and "--system snes" in runs(log)[0] and "--system gba" not in runs(log)[0], log
    assert "exit run 0" in log and not [l for l in log if l.startswith("signal")], log


def shown():
    """the page with the progress is what one sees after that press"""
    log = Card("shown").run(WALL + ["y", "right", "a"] + SOME + ["a"] + SOME, FAKE_MS="150")
    assert len(runs(log)) == 1, log


def everything():
    """the first row gets all systems; pause, go on, and it ends"""
    c = Card("everything")
    log = c.run(SHELF["console"] + SOME + ["a"] + SOME + ["a"] + SOME + ["a"] + LONG + LONG)
    r = runs(log)
    assert len(r) == 2 and "--system" not in r[0] and "--resume" in r[1], log
    assert log.count("signal 2") == 1 and log[-1] == "exit run 0", log


def stop():
    """X once and B keep it going; X twice stops it and forgets the job"""
    c = Card("stop")
    log = c.run(SHELF["console"] + SOME + ["a"] + SOME + ["x", "b"] + SOME + ["x"] + SOME + ["x"] + SOME, FAKE_MS="150")
    assert len(runs(log)) == 1 and log.count("signal 2") == 1, log
    assert [l for l in log if l.startswith("job --clear")], log


def fix(mode="console"):
    """only games that wait are listed, suggestions first, the newest line counts; yes and leave alone reach the right game"""
    c = Card("fix_" + mode)
    c.results("gba", ("Made Up 01.gba", "miss", "-", "-"), ("Made Up 02.gba", "check", "pending", "Two Things (USA)"), ("Made Up 02.gba", "found", "-", "Two Things (USA)"),
              ("Made Up 03.gba", "miss", "skip", "-"), ("Gone.gba", "check", "pending", "Gone (USA)"))
    c.results("snes", ("Made Up 04.sfc", "check", "pending", "Four Winds (Europe)"), ("Made Up 05.sfc", "error", "-", "-"))
    p = c.dir + "/ES-DE/downloaded_media/snes/.pocket-scraper/pending/covers"
    os.makedirs(p)
    shutil.copy(HERE + "/../../frontend/assets/system-icons/covers.png", p + "/Made Up 04.png")
    log = c.run(SHELF[mode] + SOME + ["r1"] + SOME + ["a"] + SOME, mode, FAKE_FIX="1")
    assert log == [], log   # looking changes nothing
    log = c.run(SHELF[mode] + SOME + ["r1"] + SOME + ["a", "a"] + SOME + SOME + ["a", "down", "a"] + SOME, mode, FAKE_FIX="1")
    sets = [l for l in log if l.startswith("set")]
    assert len(sets) == 2, log
    assert sets[0].startswith("set --system snes --file Made Up 04.sfc --accept"), sets
    assert sets[1].startswith("set --system gba --file Made Up 01.gba --skip on"), sets


def fix_modern():
    """the same in the other look"""
    fix("modern")


def delete():
    """delete a system's covers: two presses, only that system"""
    c = Card("delete")
    keys = SHELF["console"] + SOME + ["down", "y", "down", "down", "down", "down", "a"] + SOME
    assert not [l for l in c.run(keys, FAKE_FIX="1") if l.startswith("delete-art")]
    log = [l for l in c.run(keys + ["a"] + SOME, FAKE_FIX="1") if l.startswith("delete-art")]
    assert len(log) == 1 and log[0].startswith("delete-art --system gba"), log


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(4) as pool:
    res = list(pool.map(one, [one_press, shown, everything, stop, fix, fix_modern, delete]))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
