# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-ports.sh. Each has its own card and runs beside the others."""
import json, os, shutil, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
W = ["wait"] * 6
NAMES = ["Gridlight", "Lantern Keep", "Moss and Mortar", "Orbit Garden", "Paper Fleet", "Puddle Jumper"]
EDGE = (250, 20, 20)   # the outermost pixels of every picture: a cut picture has lost them


def png(path, rgb, w=640, h=480, edge=12):
    line = lambda y: b"\0" + b"".join(bytes(EDGE if y < edge or y >= h - edge or x < edge or x >= w - edge else rgb) for x in range(w))
    full, mid = line(0), line(h // 2)
    part = lambda t, d: len(d).to_bytes(4, "big") + t + d + zlib.crc32(t + d).to_bytes(4, "big")
    data = b"".join(full if y < edge or y >= h - edge else mid for y in range(h))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", w.to_bytes(4, "big") + h.to_bytes(4, "big") + b"\x08\x02\0\0\0") + part(b"IDAT", zlib.compress(data)) + part(b"IEND", b""))


class Card:
    def __init__(self, name, ports=NAMES, pm=1, gba=1, pics=1, size=(640, 480)):
        self.name, self.dir, self.shots, self.env = name, "%s/%s" % (D, name), 0, {}
        self.ports, self.run_dir = self.dir + "/roms/ports", self.dir + "/run"
        for p in (self.ports, self.run_dir, self.dir + "/roms/gba"):
            os.makedirs(p)
        if gba:
            open(self.dir + "/roms/gba/Made Up.gba", "wb").write(b"x" * 64)
        if pm:
            self.portmaster()
        for i, n in enumerate(ports):
            folder = "%s/port%02d" % (self.ports, i)
            os.makedirs(folder)
            open("%s/%s.sh" % (self.ports, n), "w").write("#!/bin/sh\n")
            json.dump({"items": [n + ".sh"], "attr": {"runtime": "frt_3.5.2", "image": {"screenshot": "shot.png", "cover": None}}}, open(folder + "/port.json", "w"))
            if pics:
                png(folder + "/shot.png", (30, 60 + i * 25 % 150, 160), *size)

    def shapes(self):
        """ports with covers of every shape, all with a screenshot"""
        for i, (w, h) in enumerate(((640, 480), (300, 300), (200, 300), (600, 280), (240, 500), (1000, 1000), (460, 215))):
            folder = "%s/shape%d/" % (self.ports, i)
            os.makedirs(folder)
            open("%s/A%d.sh" % (self.ports, i), "w").write("#!/bin/sh\n")
            json.dump({"items": ["A%d.sh" % i], "attr": {"image": {"cover": "cover.png", "screenshot": "screenshot.png"}}}, open(folder + "port.json", "w"))
            png(folder + "cover.png", YELLOW, w, h)
            png(folder + "screenshot.png", BLUE)

    def portmaster(self):
        os.makedirs(self.ports + "/PortMaster", exist_ok=True)
        open(self.ports + "/PortMaster/PortMaster.sh", "w").write("#!/bin/sh\n")

    def status(self, state, phase, msg="", pct=0, b=0):
        open(self.dir + "/pm", "w").write("pid=1\nstate=%s\nphase=%s\npct=%d\nbytes=%d\ntotal=24642993\nmsg=%s\n" % (state, phase, pct, b, msg))
        self.env["POCKETOS_SNAPSHOT_PM_STATUS"] = self.dir + "/pm"

    def run(self, keys, shot="", back=0, text=0):
        """the pages that were shown; a port that was started is in self.started"""
        self.pic = "%s/%s%s.bmp" % (D, self.name, shot)
        open(self.dir + "/prefs", "a").write("ui_text=%d\nrewind_strip=0\n" % text)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE="console", POCKETOS_SNAPSHOT=self.pic, POCKETOS_KEYS=",".join(keys + W), POCKETOS_PREFS=self.dir + "/prefs",
                 POCKETOS_RECENTS=self.dir + "/recents", POCKET_FILES_ROOT=self.dir, POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none",
                 POCKET_BOOKS_ROOT=D + "/none", POCKET_MUSIC_SOCK=D + "/none.sock", POCKETOS_SNAPSHOT_RUN=self.run_dir, POCKET_PORTS_FORCE="1", POCKETOS_SNAPSHOT_STATES="1", POCKET_RESUME="1" if back else "0", POCKETOS_FAKE_BATTERY="86")
        e = {k: v for k, v in dict(e, **self.env).items() if v is not None}
        p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace", timeout=90)
        launch = self.run_dir + "/launch"
        self.started = None
        if os.path.exists(launch):
            self.started = os.path.basename(dict(l.rstrip("\n").split("=", 1) for l in open(launch))["script"])[:-3]
            os.remove(launch)
        else:
            assert p.returncode == 0, "the UI ended with %s: %s" % (p.returncode, p.stderr[-300:])
        if os.environ.get("KEEP") and os.path.exists(self.pic):
            shutil.copy(self.pic, os.environ["KEEP"])
        return [l.split("page: ")[1] for l in p.stderr.splitlines() if l.startswith("[ports] page: ")]

    def px(self, x, y):
        b = open(self.pic, "rb").read()
        at, w, h, bits = (int.from_bytes(b[i:i + n], "little", signed=True) for i, n in ((10, 4), (18, 4), (22, 4), (28, 2)))
        i = at + (y if h < 0 else h - 1 - y) * ((w * bits // 8 + 3) & ~3) + x * bits // 8
        return b[i + 2], b[i + 1], b[i]

    def marks(self):
        p = self.dir + "/.pocketos/favorites.tsv"
        return open(p).read() if os.path.exists(p) else ""


DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # the new look: other places on the shelf of Games
GAMES, REEL = (["right", "a"], ["home"]) if DOTS else (["a"], ["left", "a"])   # Home starts on the game played last
SHELF = GAMES + W + (["down", "right"] if DOTS else ["right"] * 7)   # Home, Games, past Favorites, What to play, Play Time, Emulation settings, Covers, Refresh and one system: Ports
WALL = SHELF + ["a"] + W
GO = ["a"] + ["wait"] * 160         # the cover steps forward, then the program ends for the port


def red(c):
    return c[0] > 180 and c[1] < 110 and c[2] < 110


def order():
    """PortMaster is the first tile, then the ports by name; every one starts its own script; X on the shelf's tile is PortMaster too"""
    c = Card("order", ports=NAMES[::-1])
    for i, want in enumerate(["PortMaster"] + NAMES):
        c.run(WALL + ["right"] * i + GO)
        assert c.started == want, "tile %d started %s, not %s" % (i, c.started, want)
    c.run(SHELF + ["x"] + ["wait"] * 60)
    assert c.started == "PortMaster", c.started
    c.run(SHELF, "-shelf")
    for i in (0, 3):
        c.run(WALL + ["right"] * i, "-wall%d" % i)
    c.run(WALL + ["down"] + GO)
    assert c.started == NAMES[2], "three tiles in a row, not %s" % c.started


def whole():
    """pictures are never cut: the red edge is there on all four sides, in the wall and in the details"""
    for name, size in (("43", (640, 480)), ("wide", (854, 480)), ("54", (600, 480)), ("tall", (300, 480))):
        c = Card("whole_" + name, size=size)
        c.run(WALL + ["right"])
        cells = [(408, 185, 158, 139), (408 + 199 * 2, 185, 158, 139), (52, 312, 176, 272)]   # PortMaster, a port, the details
        if DOTS:
            cells = [(0, 0, 0, 0), (530, 220, 70, 172), (14, 290, 74, 380)]
        for x, w, y, h in cells[1:]:
            row = [red(c.px(i, 156 if DOTS else y + h // 2)) for i in range(x, x + w)]
            col = [red(c.px(x + w // 2, i)) for i in range(y, y + h)]
            for line in (row, col):
                n = len(line)
                both = sum(line[i] and not line[i - 1] for i in range(1, n)) >= 2 if DOTS else any(line[:n // 2]) and any(line[n // 2:])
                assert both, "%s: an edge is cut" % name


BLUE, YELLOW = (20, 40, 220), (240, 230, 20)   # a screenshot, a cover


def near(a, b):
    return all(abs(x - y) < 30 for x, y in zip(a, b))


def pictures():
    """a tile shows the cover, the details the screenshot; with one of them (or one that is broken) both show the other; named in port.json or not"""
    both = {"cover": "box.png", "screenshot": "shot.png"}
    cases = [("both", both, {"box.png": YELLOW, "shot.png": BLUE}, YELLOW, BLUE), ("shot", {"cover": None, "screenshot": "shot.png"}, {"shot.png": BLUE}, BLUE, BLUE),
             ("cover", {"cover": "box.png"}, {"box.png": YELLOW}, YELLOW, YELLOW), ("gone", both, {"shot.png": BLUE}, BLUE, BLUE),
             ("badcover", both, {"box.png": None, "shot.png": BLUE}, BLUE, BLUE), ("badshot", both, {"box.png": YELLOW, "shot.png": None}, YELLOW, YELLOW),
             ("plain", {}, {"cover.png": YELLOW, "screenshot.png": BLUE}, YELLOW, BLUE), ("nojson", None, {"cover.png": YELLOW, "screenshot.png": BLUE}, YELLOW, BLUE)]
    for name, image, files, tile, panel in cases:
        c = Card("pictures_" + name, ports=["One", "Two"], pics=0)
        for i, n in enumerate(("One", "Two")):
            folder = "%s/port%02d/" % (c.ports, i)
            json.dump({"items": [n + ".sh"], "attr": {} if image is None else {"image": image}}, open(folder + "port.json", "w"))
            for f, rgb in files.items():
                if rgb:
                    png(folder + f, rgb, *((200, 300) if rgb == YELLOW else (640, 480)))
                else:   # its head is right, the rest is not there
                    png(folder + f, YELLOW)
                    whole = open(folder + f, "rb").read()
                    open(folder + f, "wb").write(whole[:60])
        c.run(WALL + ["right"])
        got = [c.px(*at) for at in (((645, 154), (857, 154), (156, 187)) if DOTS else ((408 + 199 + 92, 158 + 60), (408 + 199 * 2 + 92, 158 + 60), (208, 312)))]   # the focused tile, its neighbour, the details
        assert near(got[0], tile) and (near(got[1], tile) or DOTS and near([v / 0.6 for v in got[1]], tile)) and near(got[2], panel), (name, got)
    c.shapes()
    c.run(WALL + ["right"], "-shapes")
    c.run(WALL + ["right"] * 3 + ["x"] + W, "-shapes3")
    c.run(REEL + W, "-none")
    c.run(WALL + ["right"] * 2 + GO)
    c.run(REEL + W * 3, "-reel")
    assert near(c.px(512, 344), YELLOW), "Recents shows %s, not the cover" % (c.px(512, 344),)


def favorite():
    """X is favorite: written once, shown and started from Favorites; X on PortMaster does nothing; X again takes it off"""
    c = Card("favorite")
    c.run(WALL + ["x"])
    assert c.started is None and "PortMaster" not in c.marks(), c.marks()
    c.run(WALL + ["right", "right", "x"], "-heart")
    assert c.started is None and c.marks().split("\t")[:2] == ["ports", "Lantern Keep.sh"] and c.marks().rstrip().endswith("1"), c.marks()
    c.run(GAMES + W + ["a"] + W, "-list")
    c.run(GAMES + W + ["a"] + W + GO)
    assert c.started == "Lantern Keep", c.started
    c.run(W, "-return", back=1)
    c.run(GAMES + W + ["a"] + W + GO)
    c.run(W + GO, back=1)   # Favorites again, on the same game
    assert c.started == "Lantern Keep", c.started
    c.run(WALL + ["right", "right", "x"])
    assert c.marks().rstrip().endswith("0"), c.marks()


def back():
    """after a port the same tile is in focus, on its own wall, in Favorites and in Recents; its time is counted; PortMaster leads back too"""
    c = Card("back")
    c.run(WALL + ["right"] * 5 + GO)
    assert c.started == NAMES[4], c.started
    open(c.run_dir + "/port-result", "w").write("exit=0\nsecs=7800\n")
    c.run(W, "-again", back=1)
    assert not os.path.exists(c.run_dir + "/resume"), "the way back was not taken"
    times = open(c.dir + "/.pocketos/playtime.tsv").read()
    assert "Paper Fleet.sh\t7800" in times, times
    c.run(WALL + ["right"] * 5 + GO)
    c.run(W + GO, back=1)
    assert c.started == NAMES[4], "came back to %s" % c.started
    c.run(WALL + GO)
    c.run(W + GO, back=1)
    assert c.started == "PortMaster", c.started


def recents():
    """a port is in Recents; started from there it is the first one when the page is back; PortMaster is not in it"""
    c = Card("recents")
    for i in (0, 1, 2):
        c.run(WALL + ["right"] * i + GO)
    c.run(REEL + W * 3, "-reel")
    c.run(REEL + W * 3 + ["right"] + W * 3 + GO)
    assert c.started == NAMES[0], c.started
    c.run(W * 3 + GO, back=1)
    assert c.started == NAMES[0], "came back to %s" % c.started


def options():
    """Y on a port and on PortMaster; mark as finished; find a game opens Search"""
    c = Card("options")
    c.run(WALL + ["y"], "-pm")
    c.run(WALL + ["right", "y"], "-port")
    c.run(WALL + ["right", "y", "down", "a"], "-done")
    assert "Gridlight.sh" in open(c.dir + "/.pocketos/finished.tsv").read()
    c.run(WALL + ["right", "y", "right", "down", "down", "down", "a"] + W, "-find")


def many():
    """0, 1, 6 and 60 ports, long names, ports without a picture"""
    c = Card("zero", ports=[])
    assert c.run(WALL, "-ports") == [], "PortMaster is a tile, not a page"
    c.run(WALL + GO)
    assert c.started == "PortMaster", c.started
    c = Card("empty_card", ports=[], gba=0)
    c.run(GAMES + W + ["right", "right", "a"] + W + GO)
    assert c.started == "PortMaster", c.started
    c = Card("one", ports=["Only One"])
    c.run(WALL + ["right"], "-port")
    long = "The Extraordinarily Long Adventures of a Lighthouse Keeper and Her Seventeen Cats"
    c = Card("sixty", ports=["Made Up %02d" % i for i in range(58)] + [long, "Zzz"])
    c.run(WALL + ["down"] * 19 + ["right"], "-long")
    c.run(WALL + ["down"] * 25 + GO)
    assert c.started == "Zzz", c.started
    c.run(WALL + ["down"] * 7, "-middle")
    c = Card("bare", ports=NAMES + [long], pics=0)
    c.run(WALL + ["right"], "-first")
    c.run(WALL + ["down", "down", "right"], "-long")
    for t in (1, 2):
        c.run(WALL + ["right"], "-text%d" % t, text=t)


def without():
    """PortMaster is not there: the page; with ports on the card their wall comes first, X on the shelf shows the page and B hides it"""
    c = Card("without", ports=[], pm=0)
    assert c.run(WALL, "-page") == ["Get PortMaster"]
    c = Card("without_ports", pm=0)
    assert c.run(WALL, "-wall") == []
    assert c.run(SHELF + ["x"]) == ["Get PortMaster"]
    c.run(SHELF + ["x"] + W + ["b"] + W + GO)
    assert c.started == NAMES[0], c.started


def getting():
    """on its way: the page, the question before it is stopped, B keeps it; done: the wall with PortMaster is there automatically"""
    c = Card("getting", ports=[], pm=0)
    c.status("running", "downloading", pct=42, b=10350000)
    assert c.run(WALL, "-page") == ["Getting PortMaster"]
    assert c.run(WALL + ["a"], "-ask") == ["Getting PortMaster", "Stop the download?"]
    assert c.run(WALL + ["a", "wait", "b"]) == ["Getting PortMaster", "Stop the download?", "Getting PortMaster"]
    for phase in ("connecting", "verifying", "extracting", "installing"):
        c.status("running", phase, pct=0 if phase == "connecting" else 100)
        assert c.run(WALL, "-" + phase) == ["Getting PortMaster"]
    c.status("error", "cancelled", "download cancelled")
    assert c.run(WALL) == ["Get PortMaster"], "stopping it is not a failure"
    c.status("done", "installed", "portmaster installed", 100)
    c.portmaster()
    assert c.run(WALL, "-done") == []
    assert not os.path.exists(c.dir + "/pm")


FAILS = [("nowifi", "no network: connect wi-fi or copy the zip to SD1/updates/PortMaster.zip", {}, "No Wi-Fi"),
         ("nonet", "no network: connect wi-fi or copy the zip to SD1/updates/PortMaster.zip", {"POCKET_NET_FAKE": "connected"}, "No internet"),
         ("dropped", "download failed (curl 56): check wi-fi and try again", {"POCKET_NET_FAKE": "connected"}, "Download failed"),
         ("server", "download server error: curl: (22) The requested URL returned error: 503", {"POCKET_NET_FAKE": "connected"}, "Download failed"),
         ("broken", "checksum mismatch: download discarded", {}, "Broken download"),
         ("full", "unpack failed (sd card full?)", {"POCKETOS_SNAPSHOT_FREE_MB": "12"}, "No room on the card"),
         ("full_early", "download failed (curl 23): check wi-fi and try again", {"POCKETOS_SNAPSHOT_FREE_MB": "3"}, "No room on the card"),
         ("card", "unpack failed (sd card full?)", {"POCKETOS_SNAPSHOT_FREE_MB": "9000"}, "Can't write to the card"),
         ("nocard", "cannot create /mnt/SD1/roms/ports (is the sd card mounted?)", {}, "Can't write to the card"),
         ("cut", "Download interrupted: try again", {}, "Download interrupted"),
         ("other", "unzip is missing from this build", {}, "PortMaster was not installed")]


def fails():
    """each failure has its own words, the ones the installer really writes; B hides it when there are ports, and it is not said twice"""
    script = open(HERE + "/../../os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-portmaster-install").read()
    for says in ("no network", "download failed (curl", "download server error", "checksum mismatch", "unpack failed", "cannot create", "cannot write", "cannot replace", "while moving files"):
        assert says in script, "the installer no longer says '%s': games_ports_page.c, why()" % says
    for name, msg, env, want in FAILS:
        c = Card("fail_" + name, ports=[], pm=0)
        c.env = dict({"POCKET_NET_FAKE": None}, **env)
        c.status("error", "connecting", msg)
        got = c.run(WALL, "-page")
        assert got == [want], (name, got)
    c = Card("fail_ports", pm=0)
    c.status("error", "connecting", FAILS[0][1])
    assert c.run(WALL + ["b"] + GO) == ["No Wi-Fi"] and c.started == NAMES[0], c.started
    assert c.run(WALL) == []


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(4) as pool:
    res = list(pool.map(one, [order, whole, pictures, favorite, back, recents, options, many, without, getting, fails]))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
