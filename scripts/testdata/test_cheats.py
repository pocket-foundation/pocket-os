# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-cheats.sh. Each has its own card and runs beside the others."""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

D = sys.argv[1]
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
SOME = ["wait"] * 14
START = ["right", "a", "down", "a", "a"] + SOME
PAGE = ["menu"] + SOME + ["down"] * 4 + ["a"] + SOME + ["down", "down", "a"] + SOME   # Game options, Cheats
BACK = ["b"] * 3 + SOME
LIVES, MOON = "11111111 22222222", "33333333 44444444"


class Card:
    def __init__(self, name):
        self.name, self.dir, self.n = name, "%s/%s" % (D, name), 0
        os.makedirs(self.dir + "/roms/gba")
        os.makedirs(self.dir + "/cheats/gba")
        open(self.dir + "/roms/gba/Counter.gba", "wb").write(b"x" * 64)
        open(self.dir + "/cheats/gba/Counter.cht", "w").write("cheats = 2\n" + "".join(
            'cheat%d_desc = "%s"\ncheat%d_code = "%s"\n' % (i, d, i, c) for i, (d, c) in enumerate((("Endless lives", LIVES), ("Moon jump", MOON)))))
        open("%s/%s.conf" % (D, name), "w").write("rewind_strip=0\n")
        self.own = self.dir + "/.pocketos/cheats/gba/Counter"

    def state(self, text):
        os.makedirs(os.path.dirname(self.own), exist_ok=True)
        open(self.own + ".state", "w").write(text)

    def saved(self):
        return open(self.own + ".state").read()

    def play(self, keys=(), ends=0, env=None):
        """the codes the game was given, in order"""
        self.n += 1
        log = "%s/%s-log%d" % (D, self.name, self.n)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE="console", POCKETOS_THEME="1", POCKETOS_UI_LOOK="dots",
                 POCKETOS_SNAPSHOT="%s/%s.bmp" % (D, self.name), POCKETOS_SNAPSHOT_STATES="1", POCKETOS_KEYS=",".join(START + list(keys)),
                 POCKETOS_PREFS="%s/%s.conf" % (D, self.name), POCKETOS_RECENTS="%s/%s.tsv" % (D, self.name), POCKET_FILES_ROOT=self.dir,
                 POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none",
                 POCKET_BOOKS_ROOT=D + "/none", POCKET_LIBRETRO_CORES=D + "/cores", FAKE_LOG=log, FAKE_KB="700")
        os.path.exists(self.dir + "/.pocketos/recents.tsv") and os.remove(self.dir + "/.pocketos/recents.tsv")
        os.path.exists("%s/%s.tsv" % (D, self.name)) and os.remove("%s/%s.tsv" % (D, self.name))   # Home stays as in the first run
        e.update(env or {})
        rc = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=ROOT + "/frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=90).returncode
        assert rc == ends, "the UI ended with %s" % rc
        lines = open(log).read().splitlines()
        assert lines and lines[0].startswith("start"), lines
        return [l[6:].rsplit(" ", 2)[0] for l in lines if l.startswith("cheat:")]


def again():
    """a cheat turned on in the game works after the next start and the one after, with nobody touching it"""
    c = Card("again")
    assert c.play(PAGE + ["a", "a"] + SOME + BACK) == [LIVES]   # the question before the first one
    assert "on=" + LIVES in c.saved(), c.saved()
    assert c.play() == [LIVES]
    assert c.play() == [LIVES], "only the first new start had it"
    assert not os.path.exists(c.own + ".try")


def older():
    """a card from 1.0.5: "start=0" stood there without anybody choosing it"""
    c = Card("older")
    c.state("source=user\nstart=0\nask=1\non=%s|Endless lives\non=%s|Moon jump\n" % (LIVES, MOON))
    assert c.play() == [LIVES, MOON]


def off():
    """"Start with these on" switched off: nothing is given, and the list does not say it is on"""
    c = Card("off")
    c.state("source=user\natstart=0\nask=0\non=%s|Endless lives\n" % LIVES)
    assert c.play() == []
    assert c.play(PAGE + ["a"] + SOME + BACK) == [LIVES], "the first A did not turn it on: it was shown as on"


def taken_back():
    """turned off in the game: stays off"""
    c = Card("back")
    c.state("source=user\natstart=1\nask=0\non=%s|Endless lives\n" % LIVES)
    assert c.play(PAGE + ["a"] + SOME + BACK) == [LIVES]
    assert c.play() == [] and "on=" not in c.saved(), c.saved()


def crash():
    """a cheat that ends the game at its start does it once: the next start is without, and so is the one after"""
    c = Card("crash")
    c.state("source=user\nask=0\non=%s|Endless lives\n" % LIVES)
    assert c.play(SOME * 4, ends=9, env={"FAKE_CRASH": "1"}) == [LIVES]
    assert os.path.exists(c.own + ".try")
    assert c.play(SOME * 4, env={"FAKE_CRASH": "1"}) == []
    assert not os.path.exists(c.own + ".try") and "on=" not in c.saved(), c.saved()
    assert c.play() == []


CASES = [again, older, off, taken_back, crash]
bad = 0
with ThreadPoolExecutor(3) as ex:
    for f, r in [(f, ex.submit(f)) for f in CASES]:
        try:
            r.result()
            print("ok   %s" % f.__doc__)
        except Exception as x:
            bad += 1
            print("FAIL %s\n     %s: %s" % (f.__doc__, type(x).__name__, x))
sys.exit(bad > 0)
