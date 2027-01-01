# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-views.sh. Each has its own card and runs beside the others."""
import os, shutil, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
W = ["wait"] * 6
EDGE = (250, 20, 20)   # the outermost pixels of every picture: a cut picture has lost them
WORDS = ["Acorn", "Bramble", "Copper", "Dusk", "Ember", "Fern", "Garnet", "Harbor", "Inkwell", "Juniper", "Kettle", "Lantern", "Marble", "Nimbus", "Opal", "Pebble", "Quartz", "Rusty", "Saffron", "Tidal", "Umber", "Velvet", "Willow", "Yonder", "Zephyr"]
NAMES = sorted("%s %s" % (a, b) for a in WORDS for b in ("Keeper", "Rangers"))   # 50 games, two for a letter
GAMES = {"gba": (600, 600), "snes": (800, 560), "megadrive": (400, 570)}


def rgb(i):
    return 40 + i * 53 % 150, 60 + i * 31 % 150, 90 + i * 17 % 140


def png(path, c, w, h, edge=12):
    line = lambda y: b"\0" + b"".join(bytes(EDGE if y < edge or y >= h - edge or x < edge or x >= w - edge else c) for x in range(w))
    full, mid = line(0), line(h // 2)
    part = lambda t, d: len(d).to_bytes(4, "big") + t + d + zlib.crc32(t + d).to_bytes(4, "big")
    data = b"".join(full if y < edge or y >= h - edge else mid for y in range(h))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", w.to_bytes(4, "big") + h.to_bytes(4, "big") + b"\x08\x02\0\0\0") + part(b"IDAT", zlib.compress(data)) + part(b"IEND", b""))


class Card:
    def __init__(self, name, systems=("gba",), names=NAMES, bare=()):
        self.name, self.dir = name, "%s/%s" % (D, name)
        os.makedirs(self.dir + "/.pocketos")
        self.view = self.dir + "/game-view.tsv"
        for s in systems:
            os.makedirs("%s/roms/%s/images" % (self.dir, s))
            xml = ""
            for i, n in enumerate(names):
                open("%s/roms/%s/%s.%s" % (self.dir, s, n, {"gba": "gba", "snes": "sfc"}.get(s, "md")), "wb").write(b"x" * 64)
                if i not in bare:
                    png("%s/roms/%s/images/%s.png" % (self.dir, s, n), rgb(i), *GAMES[s])
                xml += "<game><path>./%s.%s</path><name>%s</name><genre>Puzzle</genre><releasedate>19980101T000000</releasedate></game>" % (n, {"gba": "gba", "snes": "sfc"}.get(s, "md"), n)
            open("%s/roms/%s/gamelist.xml" % (self.dir, s), "w").write("<gameList>%s</gameList>" % xml)

    def see(self, *systems, how="big"):
        open(self.view, "w").write("".join("%s\t%s\n" % (s, how) for s in systems))

    def run(self, keys, shot="", text=0):
        self.pic = "%s/%s%s.bmp" % (D, self.name, shot)
        open(self.dir + "/prefs", "w").write("ui_text=%d\n" % text)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE="console", POCKETOS_SNAPSHOT=self.pic, POCKETOS_KEYS=",".join(keys + W), POCKETOS_PREFS=self.dir + "/prefs",
                 POCKETOS_RECENTS=self.dir + "/recents", POCKET_FILES_ROOT=self.dir, POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none",
                 POCKET_BOOKS_ROOT=D + "/none", POCKET_MUSIC_SOCK=D + "/none.sock", POCKETOS_SNAPSHOT_STATES="1", POCKETOS_FAKE_BATTERY="86")
        p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace", timeout=90)
        assert p.returncode == 0, "the UI ended with %s: %s" % (p.returncode, p.stderr[-300:])
        if os.environ.get("KEEP"):
            shutil.copy(self.pic, os.environ["KEEP"])
        b = open(self.pic, "rb").read()
        at, w, h, bits = (int.from_bytes(b[i:i + n], "little", signed=True) for i, n in ((10, 4), (18, 4), (22, 4), (28, 2)))
        def px(x, y):
            i = at + (y if h < 0 else h - 1 - y) * ((w * bits // 8 + 3) & ~3) + x * bits // 8
            return b[i + 2], b[i + 1], b[i]
        self.px = px

    def middle(self):
        """the game whose cover stands in the middle, -1 for none"""
        c = self.px(512, 400)
        return next((i for i in range(len(NAMES)) if all(abs(a - b) < 4 for a, b in zip(c, rgb(i)))), -1)


DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # the new look: other places on the shelf of Games
GBA = ["a"] + W + (["down"] if DOTS else ["right"] * 6) + ["a"] + W   # Home, Games, past Favorites, What to play, Play Time, Emulation settings, Covers and Refresh


def default():
    """pictures are what a new system shows; big picture is only there when it was picked"""
    c = Card("default")
    c.run(GBA, "-pictures")
    first = c.middle()
    c.see("gba")
    c.run(GBA, "-big")
    assert c.middle() == 0 and first != 0, (first, c.middle())
    c.see("gba", how="something new")
    c.run(GBA)
    assert c.middle() == first, "an unknown word is not pictures"


def choice():
    """Y > This system offers the two ways it is not shown in; each does what it says"""
    c = Card("choice")
    c.run(GBA + ["y"], "-menu")
    c.run(GBA + ["y", "right", "down", "a"] + W, "-to-big")
    assert c.middle() == 0, "the second row of This system is not big picture"
    c.run(GBA + ["y", "right", "down", "a"] + W + ["y"], "-menu-big")
    c.run(GBA + ["y", "right", "down", "a"] + W + ["y", "right", "down", "a"] + W, "-back")
    assert c.middle() != 0, "not back to pictures"
    c.see("gba")
    c.run(GBA + ["y", "right", "down", "down", "a"] + W, "-list")
    assert c.middle() == -1
    c.run(["a"] + W + (["down"] if DOTS else ["right"] * 6) + ["y"], "-menu-shelf")


def moves():
    """Left and Right one game, Up and Down ten, L2 and R2 a letter; never past the ends"""
    c = Card("moves")
    c.see("gba")
    for keys, want in ((["right"], 1), (["right"] * 3 + ["left"], 2), (["left"], 0), (["down"], 10), (["down", "down", "up"], 10), (["up"], 0), (["down"] * 7, 49), (["down"] * 7 + ["right"], 49), (["r2"], 2), (["r2"] * 3 + ["right"], 7), (["l2"], 48)):
        c.run(GBA + keys + (["wait"] * 90 if DOTS and keys[0] in ("l2", "r2") else []), "-" + "".join(k[0] for k in keys))   # the letter stays up for a moment
        assert c.middle() == want, "%s went to %d, not %d" % (keys, c.middle(), want)


def shapes():
    """whole covers, square, wide and tall; the ones beside it are darker; no cover: its name"""
    for i, (s, (w, h)) in enumerate(GAMES.items()):
        c = Card("shape_" + s, systems=(s,), bare=(4,))
        c.see(s)
        c.run(GBA + ["right"] * 2)
        assert c.middle() == 2
        if DOTS:   # from the middle outwards: its red edge on all four sides
            edge = lambda p: p[0] > 200 and p[1] < 80
            assert all(any(edge(c.px(x, y)) for x, y in way) for way in ([(x, 290) for x in range(150, 512)], [(x, 290) for x in range(512, 874)], [(512, y) for y in range(70, 290)], [(512, y) for y in range(290, 540)])), "%s: cut" % s
            c.run(GBA + ["right"] * 4, "-bare")
            assert c.middle() == -1
            continue
        dw, dh = (384 * w // h, 384) if 384 * w // h <= 600 else (600, 600 * h // w)
        for x, y in ((512 - dw // 2 + 3, 400), (512 + dw // 2 - 4, 400), (512, 542 - dh + 3), (512, 542 - 4)):
            p = c.px(x, y)
            assert p[0] > 200 and p[1] < 80, "%s: cut at %d, %d: %s" % (s, x, y, p)
        beside = c.px(512 + dw // 2 + 28 + 40, 400)
        assert sum(beside) < sum(rgb(3)) * 0.6, "%s: as bright as the middle: %s" % (s, beside)
        c.run(GBA + ["right"] * 4, "-bare")
        assert c.middle() == -1


def few():
    """1 and 5 games, the longest name, large text, favorites, X, and another system with R1"""
    for n in (1, 5):
        c = Card("few_%d" % n, names=NAMES[:n])
        c.see("gba")
        c.run(GBA + ["down"])
        assert c.middle() == n - 1
    c = Card("long", names=["Harbor Signal - Night Crew 4 - Lost at the North Pier 2"], bare=(0,))
    c.see("gba")
    c.run(GBA, text=2)
    c = Card("fav", systems=("gba", "snes"))
    c.see("gba", "snes", "favorites")
    c.run(GBA + ["right", "x"], "-x")
    assert "Acorn Rangers" in open(c.dir + "/.pocketos/favorites.tsv").read()
    c.run(["a"] + W + ["a"] + W, "-favorites")
    assert c.middle() == 1
    c.run(GBA + ["r1"] + W, "-r1")
    assert c.middle() == 0


CASES = [default, choice, moves, shapes, few]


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
