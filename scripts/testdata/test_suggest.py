# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-suggest.sh. Each has its own card and runs beside the others. The list of shown games that
the UI keeps (suggested.txt) is in the order they were shown: that is how a whole hand is read here."""
import os, re, shutil, subprocess, sys, time, zlib
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
W, SOME = ["wait"] * 6, ["wait"] * 12
NOW, DAY = int(time.time()), 86400
CONS = re.findall(r'^    \{"([^"]+)", "', open(HERE + "/../../frontend/src/domains/games/games_systems.c").read(), re.M)
EXT = {"gba": "gba", "snes": "sfc", "megadrive": "md", "nes": "nes"}
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # Console UI
GAMES = ["right", "a"] if DOTS else ["a"]   # Home starts on the game played last
OPEN = GAMES + W + ["right", "a"] + W      # Home, Games, past Favorites: What to play
PAPER = (226, 215, 191)
LABEL = {"left": (224, 176, 0), "fav": (169, 47, 43), "kind": (45, 88, 166), "change": (44, 112, 56), "other": (90, 83, 71)}


def key(sys_, file):
    h = 2166136261 ^ (CONS.index(sys_) + 77)
    for c in file.encode():
        h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return h | 1


def png(path, c, w=240, h=240):
    part = lambda t, d: len(d).to_bytes(4, "big") + t + d + zlib.crc32(t + d).to_bytes(4, "big")
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", w.to_bytes(4, "big") + h.to_bytes(4, "big") + b"\x08\x02\0\0\0") + part(b"IDAT", zlib.compress((b"\0" + bytes(c) * w) * h)) + part(b"IEND", b""))


class Card:
    def __init__(self, name, **games):
        """games: system = ["Name|genre|year", ...]; a name with a * has no picture"""
        self.name, self.dir, self.keys, self.resume = name, "%s/%s" % (D, name), {}, 1
        os.makedirs(self.dir + "/.pocketos")
        i = 0
        for s, rows in games.items():
            os.makedirs("%s/roms/%s/images" % (self.dir, s))
            xml = ""
            for r in rows:
                n, g, y = r.split("|")
                f = n.strip("*") + "." + EXT[s]
                open("%s/roms/%s/%s" % (self.dir, s, f), "wb").write(b"x" * 64)
                if "*" not in n:
                    png("%s/roms/%s/images/%s.png" % (self.dir, s, n), (40 + i * 53 % 150, 60 + i * 31 % 150, 90 + i * 17 % 140))
                self.keys["%08x" % key(s, f)] = s + "/" + n.strip("*")
                xml += "<game><path>./%s</path><name>%s</name><genre>%s</genre><releasedate>%s0101T000000</releasedate></game>" % (f, n.strip("*"), g, y)
                i += 1
            open("%s/roms/%s/gamelist.xml" % (self.dir, s), "w").write("<gameList>%s</gameList>" % xml)

    def played(self, *rows):
        """(system/name, minutes, days ago)"""
        with open(self.dir + "/.pocketos/playtime.tsv", "w") as f:
            for g, m, ago in rows:
                s, n = g.split("/")
                f.write("%s\t%s.%s\t%d\t3\t%d\t%d\n" % (s, n, EXT[s], m * 60, NOW - (ago + 3) * DAY, NOW - ago * DAY))

    def mark(self, what, *games):
        open("%s/.pocketos/%s.tsv" % (self.dir, what), "w").write("".join("%s\t%s.%s\t1\n" % (g.split("/")[0], g.split("/")[1], EXT[g.split("/")[0]]) for g in games))

    def spot(self, g, ago):
        s, n = g.split("/")
        os.makedirs("%s/states/%s" % (self.dir, s), exist_ok=True)
        p = "%s/states/%s/%s.state.auto" % (self.dir, s, n)
        open(p, "wb").write(b"\7" * 20480)
        os.utime(p, (NOW - ago * DAY,) * 2)

    def run(self, keys, shot="", seed=3, at=None, text=0):
        self.pic = "%s/%s%s.bmp" % (D, self.name, shot)
        open(self.dir + "/prefs", "w").write("ui_text=%d\ngame_resume=%d\n" % (text, self.resume))
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE="console", POCKETOS_SNAPSHOT=self.pic, POCKETOS_KEYS=",".join(keys + ["wait"] * 3), POCKETOS_PREFS=self.dir + "/prefs",
                 POCKETOS_RECENTS=self.dir + "/recents", POCKET_FILES_ROOT=self.dir, POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none",
                 POCKET_BOOKS_ROOT=D + "/none", POCKET_MUSIC_SOCK=D + "/none.sock", POCKETOS_SNAPSHOT_STATES="1", POCKETOS_FAKE_BATTERY="86", POCKET_LIBRETRO_CORES=D + "/cores", FAKE_LOG=self.dir + "/log", FAKE_KB="20", POCKETOS_DECK_SEED=str(seed))
        if at is not None:
            e["POCKETOS_DECK_AT"] = str(at)
        p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace", timeout=90)
        assert p.returncode == 0, "the UI ended with %s: %s" % (p.returncode, p.stderr[-300:])
        if os.environ.get("KEEP"):
            shutil.copy(self.pic, os.environ["KEEP"])
        b = open(self.pic, "rb").read()
        off, w, h, bits = (int.from_bytes(b[i:i + n], "little", signed=True) for i, n in ((10, 4), (18, 4), (22, 4), (28, 2)))
        def px(x, y):
            i = off + (y if h < 0 else h - 1 - y) * ((w * bits // 8 + 3) & ~3) + x * bits // 8
            return b[i + 2], b[i + 1], b[i]
        self.px = px

    def label(self):
        c = self.px(302, 536)
        return next((k for k, v in LABEL.items() if all(abs(a - b) < 6 for a, b in zip(c, v))), c)

    def shown(self):
        p = self.dir + "/.pocketos/suggested.txt"
        return [self.keys[l.strip()] for l in open(p)] if os.path.exists(p) else []

    def hand(self, seed=3, n=None):
        """every card once, in order"""
        p = self.dir + "/.pocketos/suggested.txt"
        if os.path.exists(p):
            os.remove(p)
        self.run(OPEN + ["right"] * (len(self.keys) if n is None else n) + ["b"], seed=seed)
        return self.shown()

    def log(self):
        p = self.dir + "/log"
        return [l.split()[0] for l in open(p)] if os.path.exists(p) else []


MANY = dict(gba=["G%02d|%s|2001" % (i, ("puzzle", "strategy", "platform")[i % 3]) for i in range(12)], snes=["S%02d|%s|1994" % (i, ("racing", "sports")[i % 2]) for i in range(9)], megadrive=["M%02d|action|1992" % i for i in range(9)])


def order():
    """every game comes once, never two of a system in a row while there is a choice, another seed is another order"""
    c = Card("order", **MANY)
    a, b = c.hand(3), c.hand(4)
    assert sorted(a) == sorted(c.keys.values()) == sorted(b), (len(a), len(b), len(c.keys))
    assert a != b
    for h in (a, b):
        same = [i for i in range(1, 24) if h[i].split("/")[0] == h[i - 1].split("/")[0]]
        assert not same, (same, h)
    assert c.log() == [], c.log()   # looking starts nothing


def never():
    """finished games, those of the last two weeks and the second copy of a game are left out; without them there is a card that says so"""
    c = Card("never", gba=["G%02d|puzzle|2001" % i for i in range(12)] + ["Twin|puzzle|2001"], snes=["Twin|puzzle|1994", "S1|racing|1994"])
    c.mark("finished", "gba/G03")
    c.played(("gba/G05", 30, 2), ("gba/G06", 30, 40), ("snes/Twin", 20, 60))
    h = c.hand()
    assert "gba/G03" not in h and "gba/G05" not in h and "gba/Twin" not in h, h
    assert "gba/G06" in h and "snes/Twin" in h and len(h) == 12, h   # of a game on two systems the one that was played
    few = Card("few", gba=["A|puzzle|2001", "B|puzzle|2001"])
    few.played(("gba/A", 30, 2))
    assert sorted(few.hand()) == ["gba/A", "gba/B"]   # a small library is not cut down
    few.mark("finished", "gba/A", "gba/B")
    few.run(OPEN + ["right", "x", "select", "a"] + SOME, "-none")
    assert (DOTS or few.px(330, 200)[0] < 170 and few.px(512, 420) != few.px(330, 200)) and few.log() == []


def reasons():
    """a game left off says so in yellow with its picture, a favorite in red, much played kinds in blue, others in green"""
    c = Card("reasons", gba=["Left|platform|2001"] + ["P%d|puzzle|2001" % i for i in range(3)], snes=["Fav|platform|1994", "Race|racing|1994", "Old|platform|1993"], megadrive=["Big|puzzle|1991"])
    c.played(("megadrive/Big", 600, 100), ("gba/Left", 180, 200), ("snes/Old", 30, 300))
    c.spot("gba/Left", 200)
    c.mark("favorites", "snes/Fav")
    want = {"gba/Left": "left", "snes/Fav": "fav", "snes/Race": "change", "gba/P0": "kind", "snes/Old": "other", "megadrive/Big": "other"}
    h = c.hand()
    os.remove(c.dir + "/.pocketos/suggested.txt")
    for g, l in want.items():
        os.path.exists(c.dir + "/.pocketos/suggested.txt") and os.remove(c.dir + "/.pocketos/suggested.txt")
        c.run(OPEN + ["right"] * h.index(g) + W, "-" + l)
        assert DOTS or c.label() == l, (g, l, c.label())   # Console UI says it in words only


def buttons():
    """Right and X go on, Left goes back, the ends are walls, L1 / R1 change the system, B goes to the shelf"""
    c = Card("buttons", **MANY)
    h = c.hand()
    p = c.dir + "/.pocketos/suggested.txt"
    def see(*k):
        os.path.exists(p) and os.remove(p)
        c.run(OPEN + list(k) + ["b"])
        return c.shown()
    assert see("right", "x", "left", "left", "left", "right") == h[:3]
    assert see("up", "down", "up") == h[:1]
    s = see("r1", "right", "right", "right")
    assert s[0] == h[0] and all(g.startswith("gba/") for g in s[1:]) and len(s) in (4, 5), s
    s = see("l1", "right")
    assert all(g.startswith("megadrive/") for g in s[1:]), s
    s = see("r1", "right", "l1", "right")   # each system keeps its own hand
    assert h[1] in s, s
    assert c.log() == []


def shuffle():
    """Select shuffles: others come, none of those just seen among the first five, and A during the trick only shows the card"""
    c = Card("shuffle", **MANY)
    h = c.hand()
    p = c.dir + "/.pocketos/suggested.txt"
    os.remove(p)
    c.run(OPEN + ["right"] * 3 + ["select"] + ["right"] * 4 + ["b"], seed=3)
    s = c.shown()   # shuffled: the list starts again
    assert len(s) == 5 and not set(s) & set(h[:4]), (h[:4], s)
    for at in (80, 290, 420, 600):
        c.run(OPEN + ["select"] + W, "-%d" % at, at=at)
        assert c.label() not in LABEL, at          # backs, no card
    c.run(OPEN + ["select", "wait", "a"] + SOME, "-early", at=300)
    assert c.log() == [], c.log()
    few = Card("three", gba=["A|puzzle|2001", "B|racing|2001"])
    few.run(OPEN + ["select", "right"] + W)       # nothing to shuffle
    assert few.log() == []


def play():
    """A starts the game on the top card, a saved one goes on there; after it the same card is there and says so"""
    c = Card("play", gba=["Left|platform|2001", "Two|puzzle|2002", "Three|racing|2003", "Four|sports|2004"])
    c.spot("gba/Left", 200)
    h = c.hand()
    at = h.index("gba/Left")
    os.remove(c.dir + "/.pocketos/suggested.txt")
    c.run(OPEN + ["right"] * at + ["a"] + SOME * 3, "-in")
    assert c.log()[:2] == ["start", "load"], c.log()
    other = 0 if at else 1
    os.remove(c.dir + "/log")
    c.run(OPEN + ["right"] * other + ["a"] + SOME * 3 + ["fn-start"] + SOME * 3, "-back")
    assert c.log()[0] == "start" and c.log()[-1] == "quit", c.log()
    assert DOTS or c.label() == "left", c.label()


def kept():
    """what was shown comes last the next time, also after a restart; when all were shown it starts again"""
    c = Card("kept", **MANY)
    a = c.hand(3, 9)
    c.run(OPEN + ["right"] * 19 + ["b"], seed=5)
    b = c.shown()
    assert b[:10] == a and len(b) == 30 and len(set(b)) == 30, len(b)
    c.run(OPEN + ["right"] * 2 + ["b"], seed=6)
    assert len(c.shown()) == 3, len(c.shown())
    open(c.dir + "/.pocketos/suggested.txt", "wb").write(b"\xff\0nonsense\n\n" + b"9" * 900 + b"\n0\n")   # not ours: no matter
    c.run(OPEN + ["right"] * 2)


def odd():
    """long names, no pictures, no genres, one game, no game, no emulator: a page every time"""
    c = Card("odd", gba=["*The Very Long Tale of a Lighthouse Keeper and the Seventeen Forgotten Clocks of the Northern Harbor||0", "*Superlongwordwithoutanyspaceinittoseewhathappenswhenitdoesnotfit|puzzle|2001", "*B||0", "*C|nonsense words|1999"])
    for i in range(5):
        c.run(OPEN + ["right"] * i + W, "-%d" % i, text=2)
        assert DOTS or c.px(512, 640)[0] > 120 or i == 4
    one = Card("one", gba=["Solo|puzzle|2001"])
    one.run(OPEN + ["right", "left", "select", "r1", "l1"] + W, "-one")
    assert DOTS or one.label() in LABEL, one.label()
    Card("empty").run(GAMES + W + ["right", "a"] + W, "-shelf")
    bare = Card("bare", gba=["Solo|puzzle|2001"])
    bare.run(GAMES + W + ["right", "right", "right", "right", "right", "y"] + W, "-menu")


CASES = [order, never, reasons, buttons, shuffle, play, kept, odd]


def one(t):
    try:
        t()
        return "ok    " + (t.__doc__ or t.__name__).splitlines()[0]
    except Exception as e:
        return "FAIL  %s: %s: %s" % (t.__name__, type(e).__name__, e)


with ThreadPoolExecutor(4) as ex:
    out = list(ex.map(one, CASES))
print("\n".join(out))
sys.exit(any(l.startswith("FAIL") for l in out))
