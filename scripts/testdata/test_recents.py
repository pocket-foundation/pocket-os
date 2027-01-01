# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-recents.sh. Each has its own card and runs beside the others."""
import os, shutil, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
SOME = ["wait"] * 24
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # the new look: other places on the shelf of Games
REEL = ["home"] if DOTS else ["left", "a"]   # Home: what was played last
FIRST = ["down"] if DOTS else ["down", "right", "right"]


class Card:
    def __init__(self, name):
        self.name, self.dir, self.env, self.resume = name, "%s/%s" % (D, name), {}, 0
        for s, e in (("gba", "gba"), ("snes", "sfc")):
            os.makedirs("%s/roms/%s" % (self.dir, s))
            for i in range(6):
                open("%s/roms/%s/Made Up %02d.%s" % (self.dir, s, i, e), "wb").write(b"x" * 64)

    def run(self, keys, mode="console", shot="", text=0):
        """how many times a game was started, all runs of this card together"""
        pic = "%s/%s-%s%s.bmp" % (D, self.name, mode, shot)
        open(self.dir + "/prefs", "a").write("ui_text=%d\ngame_resume=%d\nrewind_strip=0\n" % (text, self.resume))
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
    assert c.run(REEL + SOME, mode, "-list") == 0
    assert c.run(REEL + SOME + ["right" if mode == "console" else "down", "a"] + SOME + ["fn-start"] + SOME + ["a"] + SOME + ["fn-start"] + SOME, mode, "-back") == 2
    c.run(REEL + SOME + ["l1", "r1", "left", "b"] + SOME, mode, "-home")
    c.run(REEL + SOME + ["b"] + SOME + ["right", "a"] + SOME, mode, "-games")
    c.run(REEL + SOME, mode, "-large", 2)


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
    c.run(REEL + SOME)
    shutil.rmtree(c.dir + "/slot")
    os.makedirs(c.dir + "/slot")
    assert c.run(REEL + SOME + ["right", "a"] + SOME + ["fn-start"] + SOME, shot="-after") == 1, "the list was gone after an update"
    assert sum(1 for _ in open(c.dir + "/recents.tsv")) == 2


SWITCH = ["fn-b", "wait", "wait"] + ["down"] * (5 if DOTS else 4) + ["a"] + SOME + ["right"] + SOME   # in-game menu, Switch game: it opens on the running game, the one before is next

SWITCH_BACK = SWITCH[:SWITCH.index("right")] + ["left"] + SOME   # every game keeps its place: the first one is on the left now


def did(c):
    return [l.split()[0] for l in open(c.dir + "/log")]


def switch():
    """in-game menu, Switch game: the spot is on the card, with its large picture, before the game goes; there and back continues it"""
    c = Card("switch")
    c.resume = 1
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    c.run(REEL + SOME + ["a"] + SOME + SWITCH, shot="-reel")
    os.remove(c.dir + "/log")
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    assert c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["a"] + SOME * 2 + SWITCH_BACK + ["a"] + SOME * 2, shot="-there") == 3
    assert did(c) == ["start", "save", "quit", "start", "save", "quit", "start", "load", "quit"], did(c)
    pic = open(c.dir + "/states/snes/Made Up 03.state.auto.thumb", "rb").read()
    big = pic[16 + 176 * 132 * 2:]
    assert big[:4] == b"PSTL" and len(zlib.decompress(big[16:])) == 784 * 588 * 2   # the whole screen, look and bezel too
    order = [l.split("\t")[4] for l in open(c.dir + "/recents")]
    assert "Made Up 03" in order[0] and len(order) == 2, order
    c.run(REEL + SOME, shot="-pictures")


def switch_unsaved():
    """a spot that can't be saved: it asks, B keeps the game, A again goes on; saving off asks too"""
    for name, resume, env in (("fails", 1, dict(FAKE_NOSTATE="1")), ("off", 0, {})):
        c = Card("switch_" + name)
        c.resume, c.env = resume, env
        c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
        assert c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["a", "wait", "b", "b", "b"] + SOME) == 1, name
        assert c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["a", "wait", "a"] + SOME * 2) == 2, name


def switch_full():
    """the card refuses the save: the game stays, nothing is closed"""
    c = Card("switch_full")
    c.resume = 1
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    os.makedirs(c.dir + "/states/snes/Made Up 03.state.auto/x")   # a folder in its place: writing fails
    assert c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["a"] + SOME * 2) == 1
    assert "quit" not in did(c)[:-1], did(c)


def switch_places():
    """the order stays while switching: the second game opens as the second; from Recents it is made anew"""
    c = Card("switch_places")
    c.resume = 1
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    go = ["home"] + SOME + ["a"] + SOME + ["home"] + SOME + ["right"] + SOME + ["a"] + SOME * 2
    c.run(go + ["home"] + SOME, shot="-second")
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    assert c.run(go + ["home"] + SOME + ["right"] + SOME + ["a"] + SOME * 2) == 2, "it is the last one: Right stays on it"
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    assert c.run(go + ["fn-start"] + SOME * 2 + ["a"] + SOME * 2 + ["home"] + SOME, shot="-anew") == 3


def leave():
    """leaving with its effect (tests run without): saved and closed once, and the page is there again"""
    for name, keys in (("reel", ["home"]), ("wall", ["a"] + SOME + FIRST + ["a"])):
        c = Card("leave_" + name)
        c.resume = 1
        c.env = dict(POCKETOS_LEAVE_AT="9000")
        c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
        assert c.run(keys + SOME + ["a"] + SOME * 2 + ["fn-start"] + SOME * 2 + ["b"] + SOME) == 1, name
        assert did(c) == ["start", "save", "quit"], did(c)


def switch_leave():
    """a game started in its system, switched, left: the library stands on the game that was left, in its own system"""
    c = Card("switch_leave")
    c.resume = 1
    c.env = dict(POCKETOS_LEAVE_AT="9000")
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    go = ["a"] + SOME + FIRST + ["a"] + SOME + ["a"] + SOME * 2 + ["home"] + SOME + ["right"] + SOME + ["a"] + SOME * 2 + ["fn-start"] + SOME * 2
    assert c.run(go, shot="-left") == 2
    assert c.run(go + ["a"] + SOME * 2) == 3
    last = max((l.split("\t") for l in open(c.dir + "/recents")), key=lambda l: int(l[1]))[4]
    assert last.endswith("snes/Made Up 03.sfc"), "A there started another game"


def png(path, rgb, side=64):
    row = b"\0" + bytes(rgb) * side
    part = lambda t, d: len(d).to_bytes(4, "big") + t + d + zlib.crc32(t + d).to_bytes(4, "big")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", side.to_bytes(4, "big") * 2 + b"\x08\x02\0\0\0") + part(b"IDAT", zlib.compress(row * side)) + part(b"IEND", b""))


def middle(shot):
    """blue and red in the middle of a picture"""
    b = open("%s/%s.bmp" % (D, shot), "rb").read()
    at, w, h, bits = int.from_bytes(b[10:14], "little"), int.from_bytes(b[18:22], "little"), int.from_bytes(b[22:26], "little", signed=True), b[28]
    y = 344 if h < 0 else h - 1 - 344
    i = at + y * ((w * bits // 8 + 3) & ~3) + 512 * bits // 8
    return b[i], b[i + 2]


def loads_black():
    """a game that is black while it loads (PSP, discs): its cover stays until there is something to see"""
    for black, shot in (("100000", "-loads"), ("2", "-plays")):
        c = Card("loads_black" + shot)
        c.env = dict(FAKE_BLACK=black)
        png(c.dir + "/roms/snes/images/Made Up 03.png", (200, 0, 0))
        c.past("snes/Made Up 03.sfc")
        assert c.run(REEL + SOME + ["a"] + SOME * 2, shot=shot) == 1, "no game started"
        blue, red = middle("loads_black%s-console%s" % (shot, shot))
        assert (red > 150) == (shot == "-loads"), "%s: the middle is %d red, %d blue" % (shot, red, blue)


def switch_cover():
    """a game is left behind its own cover, not behind the cover of the game played before it"""
    c = Card("switch_cover")
    c.resume = 1
    c.env = dict(POCKETOS_LEAVE_AT="1000")
    png(c.dir + "/roms/gba/images/Made Up 00.png", (200, 0, 0))
    png(c.dir + "/roms/snes/images/Made Up 03.png", (0, 0, 200))
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    c.run((["right", "a"] + SOME + ["down", "a"] if DOTS else ["a"] + SOME + ["a"]) + SOME + ["a"] + SOME * 2 + ["home"] + SOME + ["right"] + SOME + ["a"] + SOME * 2 + ["fn-start"] + SOME * 2, shot="-cover")
    blue, red = middle("switch_cover-console-cover")
    assert blue > 150 and red < 60, "the middle is %d red, %d blue" % (red, blue)


def switch_stay():
    """it opens on the running game: A goes back into it"""
    c = Card("switch_stay")
    c.resume = 1
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    assert c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["left"] + SOME + ["a"] + SOME * 2, shot="-back") == 1
    c.run(REEL + SOME + ["a"] + SOME + SWITCH[:SWITCH.index("right")], shot="-opens")


def side_button():
    """the side button: Recents, again Home; in a game Switch game, again back into the game, and A there switches"""
    c = Card("side_button")
    c.resume = 1
    c.past("snes/Made Up 03.sfc", "gba/Made Up 01.gba")
    assert c.run(["home"] + SOME, shot="-recents") == 0
    assert c.run(["home"] + SOME + ["home"] + SOME, shot="-home") == 0
    c.run(["home"] + SOME + ["a"] + SOME + ["home"] + SOME, shot="-game")
    assert c.run(["home"] + SOME + ["a"] + SOME + ["home"] + SOME + ["home"] + SOME, shot="-back") == 1
    assert c.run(["home"] + SOME + ["a"] + SOME + ["home"] + SOME + ["right"] + SOME + ["a"] + SOME * 2) == 2
    c.run(["home"] + SOME + ["a"] + SOME + ["fn-b", "wait", "wait", "home"] + SOME + ["b"] + SOME, shot="-menu")   # from the menu: B is the menu again


def switch_alone():
    """no other game was played: the row says so"""
    c = Card("switch_alone")
    c.past("snes/Made Up 03.sfc")
    assert c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["a"] + SOME) == 1


def switch_ports():
    """a PortMaster game is in Recents, but not in Switch game: nothing leads back from it"""
    port = "ports/Made Up Port.sh"
    for name, past, want in (("between", ("snes/Made Up 03.sfc", port, "gba/Made Up 01.gba"), 2), ("only", ("snes/Made Up 03.sfc", port), 1)):
        c = Card("switch_ports_" + name)
        c.resume = 1
        os.makedirs(c.dir + "/roms/ports")
        open(c.dir + "/roms/" + port, "w").write("#!/bin/sh\n")
        c.past(*past)
        c.run(REEL + SOME + ["right"] + SOME, shot="-recents")
        c.run(REEL + SOME + ["a"] + SOME + SWITCH, shot="-reel")
        n = c.run(REEL + SOME + ["a"] + SOME + SWITCH + ["a"] + SOME * 2)
        assert n == want, (name, n)
        assert "Made Up Port" in open(c.dir + "/recents").read(), "it left Recents too"


def empty(mode="console"):
    """nothing played yet: it says so, and A starts nothing"""
    c = Card("empty_" + mode)
    assert c.run(REEL + SOME + ["a", "y", "b", "a"] + SOME, mode) == 0


def empty_modern():
    empty("modern")


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(4) as pool:
    res = list(pool.map(one, [starts, starts_modern, update, switch, switch_unsaved, switch_full, switch_places, leave, switch_leave, loads_black, switch_cover, switch_stay, side_button, switch_alone, switch_ports, empty, empty_modern]))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
