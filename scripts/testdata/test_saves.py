# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-saves.sh. Each has its own card and runs beside the others."""
import glob, hashlib, os, signal, struct, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

D = sys.argv[1]
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
W = "wait"
SOME = [W] * 14
LONG = [W] * 110   # over two seconds: the next press is a new one
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # Console UI; its tiles are in other places
WALL = ["right", "a", "down", "a"] if DOTS else ["a", "down", "right", "right", "a"]   # Home, Games on Favorites, the first system
START = WALL + ["a"] + SOME   # its first game
EMU = ["right", "a"] + SOME + ["right"] * 4 + ["a"] if DOTS else ["a"] + SOME + ["up", "left", "left", "right", "right", "right", "a"]   # Games, Emulation settings


class Card:
    def __init__(self, name, root=None):
        self.name, self.dir = name, root or "%s/%s" % (D, name)
        os.makedirs(self.dir + "/roms/gba", exist_ok=True)
        open(self.dir + "/roms/gba/Counter.gba", "wb").write(b"x" * 64)
        self.st = self.dir + "/states/gba/"
        os.makedirs(self.st, exist_ok=True)
        if not os.path.exists("%s/%s.conf" % (D, name)):
            open("%s/%s.conf" % (D, name), "w").write("rewind_strip=0\n")   # its moments are saves of the core too
        self.n = 0

    def start(self, keys, env=None, shot=None):
        self.n += 1
        self.log = "%s/%s-log%d" % (D, self.name, self.n)
        e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE="console", POCKETOS_THEME="1",
                 POCKETOS_SNAPSHOT=shot or "%s/%s.bmp" % (D, self.name), POCKETOS_SNAPSHOT_STATES="1", POCKETOS_KEYS=",".join(keys),
                 POCKETOS_PREFS="%s/%s.conf" % (D, self.name), POCKETOS_RECENTS="%s/%s.tsv" % (D, self.name), POCKET_FILES_ROOT=self.dir,
                 POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=self.dir + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none",
                 POCKET_BOOKS_ROOT=D + "/none", POCKET_LIBRETRO_CORES=D + "/cores", FAKE_LOG=self.log, FAKE_KB="700")
        e.update(env or {})
        assert len(keys) <= 512, "too many keys for one run"
        return subprocess.Popen([os.environ["POCKETOS_UI_BIN"]], cwd=ROOT + "/frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def play(self, keys, env=None):
        p = self.start(START + keys, env)
        assert p.wait(90) == 0, "the UI ended with %s" % p.returncode
        return self.did()

    def did(self):   # [("save", counter), ...]
        return [(l.split()[0], int(l.split()[1])) for l in open(self.log)] if os.path.exists(self.log) else []

    def at(self, ext):   # the counter inside a save
        with open(self.st + "Counter.state" + ext, "rb") as f:
            return struct.unpack("<I", f.read(4))[0]

    def files(self):
        return sorted(f[len("Counter.state"):] for f in os.listdir(self.st) if not f.endswith(".thumb"))

    def sums(self):
        return {f: hashlib.md5(open(self.st + f, "rb").read()).hexdigest() for f in os.listdir(self.st)}


def seed(card, ext, n, kb=1, when=None):
    p = card.st + "Counter.state" + ext
    with open(p, "wb") as f:
        f.write(struct.pack("<I", n) + b"\7" * (kb * 1024 - 4))
    if when is not None:
        os.utime(p, (when, when))


def accident():
    """slot 1, load it, reset, quick save: slot 1 is still what it was, and so is the spot before the reset"""
    c = Card("accident")
    c.play(["fn-b", "down", "a", "a"] + SOME)
    one = c.at("1")
    before = c.sums()["Counter.state1"]
    did = c.play(["fn-b", "down", "right", "a", "a"] + SOME + SOME + ["fn-a", "fn-a"] + SOME + SOME + ["fn-y"] + SOME)
    assert ("load", one) in did, did
    kinds = [k for k, _ in did]
    assert "reset" in kinds and kinds.index("reset") > kinds.index("save"), did
    spot = dict((k, v) for k, v in did if k == "reset")["reset"]
    assert c.sums()["Counter.state1"] == before
    assert c.at(".reset") == spot > one, (c.at(".reset"), spot, one)
    assert c.at("6") < spot and c.files() == [".reset", "1", "6"], c.files()


def twelve():
    """12 quick saves over 3 sessions: 12 files, none ever touched again"""
    c, seen = Card("twelve"), {}
    for _ in range(3):
        c.play((["fn-y"] + LONG) * 4)
        now = c.sums()
        assert all(now[f] == h for f, h in seen.items()), "an older save changed"
        seen = now
    assert c.files() == sorted(str(i) for i in range(6, 18)), c.files()


def newest():
    """the newest is the highest number, whatever the clock said; other games' files are left out"""
    c = Card("newest")
    seed(c, "9", 900, when=2000000000)
    seed(c, "41", 4100, when=1000)
    seed(c, "5", 500, when=2100000000)
    for f in ("Counter 2.state99", "Counter.state99x", "Counter.state077", "Counter.state88.thumb"):
        open(c.st + f, "wb").write(b"x" * 64)
    did = c.play(["fn-x"] + SOME + ["fn-x"] + SOME + ["fn-y"] + SOME)
    assert ("load", 4100) in did, did
    assert c.at("42") > 4100


def once():
    """X once loads nothing, a double Y is one save, up / down do nothing"""
    c = Card("once")
    seed(c, "6", 600)
    did = c.play(["fn-x"] + SOME + ["fn-up", "fn-down", "fn-y", "fn-y"] + SOME + ["fn-y"] + SOME)
    assert not [d for d in did if d[0] == "load"], did
    assert c.files() == ["6", "7"], c.files()


def twice():
    """a second reset within a minute keeps the first spot"""
    c = Card("twice")
    did = c.play(["fn-a", "fn-a"] + SOME + SOME + ["fn-a", "fn-a"] + SOME)
    r = [v for k, v in did if k == "reset"]
    assert len(r) == 2 and c.at(".reset") == r[0], (did, c.at(".reset"))


def menu():
    """reset from the menu's first page, two presses"""
    c = Card("menu")
    did = c.play(["fn-b", "up", "left", "a", "a"] + SOME + SOME)
    assert [k for k, _ in did if k != "start"][:2] == ["save", "reset"], did


def turbo():
    """the turbo speed is kept for its game, the buttons that repeat are not; back at normal there is no line"""
    c, page = Card("turbo"), ["fn-b"] + ["down"] * (4 if DOTS else 3) + ["a", "down", "down", "down", "down", "a"]
    f = c.dir + "/.pocketos/turbo.tsv"
    os.makedirs(c.dir + "/.pocketos", exist_ok=True)
    open(f, "w").write("nes\tCounter.gba\t0\ngba\tOther.gba\t2\n")
    keep = open(f).read()
    read = lambda: open(f).read()
    c.play(page + ["right", "down", "a"] + SOME)
    assert read() == keep + "gba\tCounter.gba\t2\n", read()
    c.play(page + ["right"] + SOME)            # fast was read at the start: one further is slow
    assert read() == keep + "gba\tCounter.gba\t0\n", read()
    c.play(page + ["a"] + SOME)
    assert read() == keep, read()


def stateless():
    """a game without save states resets at once; one whose saving fails only the second time"""
    c = Card("stateless")
    did = c.play(["fn-y"] + SOME + ["fn-a", "fn-a"] + SOME, {"FAKE_KB": "0"})
    assert "reset" in [k for k, _ in did] and c.files() == [], (did, c.files())
    did = c.play(["fn-a", "fn-a"] + SOME, {"FAKE_NOSTATE": "1"})
    assert "reset" not in [k for k, _ in did], did
    did = c.play(["fn-a", "fn-a"] + SOME + ["fn-a", "fn-a"] + SOME, {"FAKE_NOSTATE": "1"})
    assert "reset" in [k for k, _ in did], did


def full():
    """a full card: not saved, not reset, older saves whole, no half files; asked again it resets"""
    if sys.platform != "darwin":
        return "skipped (needs a small disk image, macOS only)"
    img, mnt = D + "/full.dmg", D + "/fullcard"
    subprocess.run(["hdiutil", "create", "-size", "8m", "-fs", "HFS+", "-volname", "savestest", img], check=True, capture_output=True)
    subprocess.run(["hdiutil", "attach", "-nobrowse", "-mountpoint", mnt, img], check=True, capture_output=True)
    try:
        c = Card("full", mnt)
        seed(c, "6", 600, 900)
        with open(mnt + "/fill", "wb") as f:
            v = os.statvfs(mnt)
            f.write(b"x" * max(0, v.f_bavail * v.f_frsize - 400 * 1024))
        before = c.sums()
        did = c.play(["fn-y"] + SOME + ["fn-a", "fn-a"] + SOME)
        assert "reset" not in [k for k, _ in did], did
        assert c.sums() == before, (c.sums().keys(), before.keys())
        did = c.play(["fn-a", "fn-a"] + SOME + ["fn-a", "fn-a"] + SOME)
        assert "reset" in [k for k, _ in did], did
        assert c.sums() == before
    finally:
        subprocess.run(["hdiutil", "detach", "-force", mnt], capture_output=True)


def cut():
    """killed while a big save is written: the older saves are whole, the new one is whole or not there"""
    c = Card("cut")
    seed(c, "6", 600)
    before = c.sums()
    big = 160 * 1024
    hit = 0
    for wait in (0.0, 0.03, 0.08):
        p = c.start(START + ["fn-y"] + LONG, {"FAKE_KB": str(big)})
        end = time.time() + 40
        while time.time() < end and not any(k == "save" for k, _ in c.did()):
            time.sleep(0.002)
        time.sleep(wait)
        p.send_signal(signal.SIGKILL)
        p.wait()
        for f in glob.glob(c.st + "Counter.state*"):
            if f.endswith(("state6", ".thumb")):
                continue
            size = os.path.getsize(f)
            if ".tmp" in f or f.endswith((".part", "~")):
                hit += 1
            else:
                assert size == big * 1024, (f, size)
    assert c.sums()["Counter.state6"] == before["Counter.state6"]
    did = c.play(["fn-x", "fn-x"] + SOME + SOME, {"FAKE_KB": str(big)})
    assert [d for d in did if d[0] == "load"], did
    left = [f for f in c.files() if not f.lstrip(".").isalnum()]
    return "%d cut in the middle, left over: %s" % (hit, left or "nothing")


def here():
    """save states app, play from here: that save is loaded, the automatic one is kept apart; delete takes one file"""
    c = Card("here")
    seed(c, "7", 7000, when=1700000300)
    seed(c, "6", 6000, when=1700000100)
    seed(c, ".auto", 5000, when=1700000200)
    app = EMU + SOME + ["a"]   # Games, Save states, the game
    p = c.start(app + ["down", "right", "right", "a"] + SOME + SOME + ["fn-start"] + SOME + SOME)
    assert p.wait(90) == 0
    did = c.did()
    assert ("load", 6000) in did and not [d for d in did if d == ("load", 5000)], did
    assert c.at(".fresh") == 5000 and c.at(".auto") > 6000, (c.at(".fresh"), c.at(".auto"))
    p = c.start(app + ["x"] + SOME + ["x"] + SOME)
    assert p.wait(90) == 0
    assert len(c.files()) == 3, c.files()



def bios():
    """BIOS files: Y opens the same page for one system and for all, B leads back to the wall and A starts the game; the tab in the app too"""
    c = Card("bios")
    for keys in (["y", "right", "right", "down", "a"] + SOME + ["down", "a"] + SOME + ["b", "b"], ["y", "right", "down", "down", "down", "a"] + SOME + ["b", "b"]):
        p = c.start(WALL + SOME + keys + SOME)
        assert p.wait(90) == 0 and not c.did(), c.did()
        p = c.start(WALL + SOME + keys + SOME + ["a"] + SOME)
        assert p.wait(90) == 0 and [k for k, _ in c.did()][:1] == ["start"], c.did()
    seed(c, "7", 7000)
    app = EMU + SOME
    p = c.start(app + ["l1", "l1", "down", "right", "a", "l1", "a", "b", "l1", "x", "a"] + SOME + ["x"] + SOME + ["x"] + SOME)   # there and back: the saves still work
    assert p.wait(90) == 0 and c.files() == [], c.files()


def slim():
    """FBNeo: new states are the complete ones, one from 1.0.0 (without the pictures of CPS3 games) still loads, and the next is complete"""
    c, fb = Card("slim"), {"FAKE_SLIM": "1"}
    seed(c, "6", 6000, kb=700 - 64)
    did = c.play(["fn-x"] + SOME + ["fn-x"] + SOME + ["fn-y"] + SOME, fb)
    kinds = [k for k, _ in did]
    assert ("slimload", 6000) in did and "save" in kinds and "slimsave" not in kinds and "mixup" not in kinds, did
    assert os.path.getsize(c.st + "Counter.state7") == 700 * 1024
    did = c.play(["fn-x"] + SOME + ["fn-x"] + SOME, fb)
    assert "load" in [k for k, _ in did] and "slimload" not in [k for k, _ in did], did


CASES = [slim, accident, twelve, newest, once, twice, menu, turbo, stateless, full, cut, here, bios]


def run(f):
    try:
        return f, None, f()
    except Exception as e:   # noqa: BLE001 (a test reports whatever went wrong)
        return f, "%s: %s" % (type(e).__name__, e), None


only = os.environ.get("ONLY", "").split()
bad = 0
with ThreadPoolExecutor(5) as ex:
    for f, err, note in ex.map(run, [c for c in CASES if not only or c.__name__ in only]):
        print("%s  %-9s %s%s" % ("FAIL" if err else "ok  ", f.__name__, f.__doc__, " (%s)" % note if note else ""))
        if err:
            print("      " + err[:600])
            bad += 1
print("test-saves: %s" % ("%d FAILED" % bad if bad else "all passed"))
sys.exit(bad > 0)
