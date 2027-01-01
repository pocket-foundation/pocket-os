# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-motion.sh."""
import itertools, os, re, shutil, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor

D, HERE = os.path.realpath(sys.argv[1]), os.path.dirname(os.path.abspath(__file__))
KEEP = os.environ.get("KEEP")
STEP, END = 16, 24          # ms a frame; frames after the last key: 384 ms, longer than the longest move (260)
NEW_YEAR = 1767225540 - 100  # a minute to the full hour; the stepped clock begins at 100 s
NAMES = ["Acorn Keeper", "Bramble Run", "Copper Kites", "Dusk Ferry", "Ember Lanes", "Fern Patrol", "Garnet Maze", "Harbor Lights", "Inkwell", "Juniper", "Kettle Boy", "Lantern Row"]


def w(n): return ["wait"] * n


def png(path, i, width=150, height=150):
    line = b"\0" + bytes((60 + i * 53 % 190, 50 + i * 31 % 190, 40 + i * 97 % 190)) * width
    part = lambda t, d: len(d).to_bytes(4, "big") + t + d + zlib.crc32(t + d).to_bytes(4, "big")
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", width.to_bytes(4, "big") + height.to_bytes(4, "big") + b"\x08\x02\0\0\0") + part(b"IDAT", zlib.compress(line * height)) + part(b"IEND", b""))


def card(d):
    for s, ext in (("gba", "gba"), ("snes", "sfc")):
        os.makedirs("%s/roms/%s/images" % (d, s))
        for i, n in enumerate(NAMES):
            open("%s/roms/%s/%s.%s" % (d, s, n, ext), "wb").write(b"x" * 64)
            png("%s/roms/%s/images/%s.png" % (d, s, n), i)
    with open(d + "/recents", "w") as f:
        for i in range(3):
            f.write("1\t%d\t%s\tGame Boy Advance\t%s/roms/gba/%s.gba\t-1\n" % (1767000000 - i * 5000, NAMES[i], d, NAMES[i]))


count = itertools.count()


def run(keys, motion=0, tail=END, prefs="", **env):
    """(the picture, which ideas moved, how long it has been still)"""
    d = "%s/%d" % (D, next(count))
    shutil.copytree(D + "/card", d)
    text = open(d + "/recents").read().replace(D + "/card/", d + "/")
    open(d + "/recents", "w").write(text)
    open(d + "/prefs", "w").write("ui_motion=%d\n%s" % (motion, prefs))
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE="console", POCKETOS_UI_LOOK="dots", POCKETOS_MOTION_STEP=str(STEP), POCKETOS_SNAPSHOT=d + "/shot.bmp",
             POCKETOS_KEYS=",".join(keys), POCKETOS_SNAPSHOT_FRAMES=str(tail), POCKETOS_SNAPSHOT_STATES="1", POCKETOS_PREFS=d + "/prefs", POCKETOS_RECENTS=d + "/recents", POCKET_FILES_ROOT=d,
             POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=d + "/roms", POCKET_MUSIC_DIR=D + "/none", POCKET_VIDEO_DIR=D + "/none", POCKET_BOOKS_ROOT=D + "/none", POCKET_MUSIC_SOCK=D + "/none.sock",
             POCKETOS_FAKE_BATTERY="86", POCKETOS_FAKE_CLOCK=str(NEW_YEAR + 600), TZ="UTC")
    e.update(env)
    p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace", timeout=90)
    assert p.returncode == 0, "the UI ended with %s: %s" % (p.returncode, p.stderr[-300:])
    m = re.search(r"\[moves\]([a-z ]*); drawn \d+ times; still for (\d+) ms", p.stderr)
    assert m, "no report"
    pic = open(d + "/shot.bmp", "rb").read()
    shutil.rmtree(d)
    return pic, set(m.group(1).split()), int(m.group(2))


def same(a, b, what, name):
    if a == b: return
    if KEEP:
        for p, s in ((a, "a"), (b, "b")): open("%s/%s-%s.bmp" % (KEEP, re.sub(r"\W+", "-", name + " " + what), s), "wb").write(p)
    at = int.from_bytes(a[10:14], "little")
    n = sum(a[i:i + 4] != b[i:i + 4] for i in range(at, min(len(a), len(b)), 4))
    raise AssertionError("%s: %d pixels differ" % (what, n))


def blank(pic, name):
    """without what differs for another reason: the free space of this computer on Home's Files tile; and Settings count what is
    not as it came, which animations off is"""
    box = (170, 80, 160, 50) if "Settings" in name else (730, 655, 92, 34) if re.search("Home|minute$|OSD", name) else None
    if not box: return pic
    b, at, wide, high = bytearray(pic), *(int.from_bytes(pic[i:i + 4], "little", signed=True) for i in (10, 18, 22))
    for y in range(box[1], box[1] + box[3]):
        i = at + ((y if high < 0 else high - 1 - y) * wide + box[0]) * 4
        b[i:i + box[2] * 4] = bytes(box[2] * 4)
    return bytes(b)


R = w(14)                                   # everything at rest again
HOME = w(3) + ["right"] + R                 # from the game played last to Games
SHELF = HOME + ["a"] + R
WALL = SHELF + ["down"] + R + ["a"] + R
SETS = ["start"] + w(24)
ROWS = SETS + ["right"] + R + ["a"] + R + ["down"] + w(2) + ["down"] + w(2) + ["down"] + R
CC = w(3) + ["menu"] + w(30)
# name, the idea that has to move, what comes before, the press, what the finger does in the middle of it
CASES = [
    ("fill, Home",            "fill",   w(3),                       ["down"],   ["down", "left", "up"]),
    ("fill, shelf",           "fill",   SHELF,                      ["right"],  ["right", "down", "left"]),
    ("fill, Settings",        "fill",   SETS,                       ["right"],  ["down", "left", "right"]),
    ("fill, Control Center",  "fill",   CC,                         ["down"],   ["down", "down", "right"]),
    ("page, Home to Games",   "page",   HOME,                       ["a"],      ["right", "down"]),
    ("page, Games to Home",   "page",   SHELF,                      ["b"],      ["down", "a"]),
    ("page, shelf to wall",   "page",   SHELF + ["down"] + R,       ["a"],      ["b", "a"]),
    ("page, wall to shelf",   "page",   WALL,                       ["b"],      ["right", "left"]),
    ("page, Settings",        "page",   SETS + ["right"] + R,                     ["a"],      ["b", "right", "a"]),
    ("bar",                   "bar",    WALL,                       ["x"],      ["right", "x", "x"]),
    ("bar, back",             "bar",    WALL + ["x"] + w(137),      ["wait"],   ["right"]),
    ("cover",                 "cover",  WALL,                       ["right"],  ["right", "down", "left"]),
    ("meter, Control Center", "meter",  CC,                         ["left"],   ["left", "left", "right"]),
    ("meter, OSD",            "meter",  w(3) + ["volup"] + w(5),    ["voldown"], ["voldown", "voldown", "volup"]),
    ("meter, switch",         "meter",  ROWS,                       ["a"],      ["a", "a"]),
    ("side, Home",            "side",   w(3),                       ["r1"],     ["r1", "l1", "right"]),
    ("side, systems",         "side",   WALL,                       ["r1"],     ["l1", "r1", "down"]),
    ("menu, up",              "menu",   WALL,                       ["y"],      ["down", "b"]),
    ("menu, down",            "menu",   WALL + ["y"] + R,           ["b"],      ["y", "b", "right"]),
    ("heart",                 "heart",  WALL,                       ["x"],      ["x", "x"]),
    ("heart, off",            "heart",  WALL + ["x"] + R,           ["x"],      ["x", "down", "up"]),
    ("edge, Home",            "edge",   HOME,                       ["right"],  ["right", "down"]),
    ("edge, shelf",           "edge",   SHELF,                      ["left"],   ["left", "right"]),
    ("minute",                "minute", w(3),                       [],         ["down", "down"]),
    ("minute, lock screen",   "minute", w(3) + ["power"] + w(3) + ["power"], [], ["up"]),
    ("minute, Control Center", "minute", w(3) + ["menu"],           [],         ["down", "up"]),
]
LOOKS = [("", {}), (", light and large", {"prefs": "ui_text=2\n", "POCKETOS_UI_LIGHT": "1"})]


def case(c, look):
    name, idea, before, press, more = c
    lname, kw = look
    if idea == "minute":   # the clock changes by itself 60 frames in
        kw, before = dict(kw, POCKETOS_FAKE_CLOCK=str(NEW_YEAR + 59)), before + w(61 - len(before))
    once, quick = before + press, before + press + w(2) + [k for m in more for k in (m, "wait")]
    for what, keys in (("one press", once), ("quick presses", quick)):
        on, off = run(keys, 0, **kw), run(keys, 2, **kw)
        assert idea in on[1], "%s: it did not move (%s)" % (what, " ".join(on[1]) or "nothing did")
        assert not off[1], "off: %s moved" % " ".join(off[1])
        assert on[2] >= 80, "%s: still drawing after %d ms" % (what, END * STEP)
        same(blank(on[0], name), blank(off[0], name), what + " ends elsewhere than without animations", name + lname)
    if lname: return
    red, off = run(once, 1, **kw), run(once, 2, **kw)
    assert red[1] <= {"page", "bar"}, "reduced: %s moved" % " ".join(red[1])
    assert idea not in ("page", "bar") or idea in red[1], "reduced: no fade"
    same(blank(red[0], name), blank(off[0], name), "reduced ends elsewhere", name)
    at = (4, 7) if idea == "minute" else (2, 5)   # an edge leans and comes back: not the same distance from its middle
    mid = [run(once, 0, t, **kw)[0] for t in at]
    assert mid[0] != off[0] and mid[0] != mid[1], "nothing to see in the middle"
    for t, p in zip(at, mid): same(blank(p, name), blank(run(once, 0, t, POCKETOS_FULL_FRAMES="1", **kw)[0], name), "frame %d is not what a whole frame shows" % t, name)


def held():
    for name, before, key in (("shelf", SHELF, "right"), ("wall", WALL, "right"), ("Settings", SETS, "right")):
        keys = before + [key] + R + ["~" + key]
        same(blank(run(keys, 0, 1)[0], name), blank(run(keys, 2, 1)[0], name), "held, %s: it does not jump" % name, "held")


def one(job):
    name, fn = job
    try:
        fn()
        return "ok    " + name
    except Exception as e:
        return "FAIL  %s: %s" % (name, e if isinstance(e, AssertionError) else "%s: %s" % (type(e).__name__, e))


os.makedirs(D + "/card")
card(D + "/card")
jobs = [(c[0] + l[0], lambda c=c, l=l: case(c, l)) for l in LOOKS for c in CASES] + [("a direction held down jumps", held)]
with ThreadPoolExecutor(2 * (os.cpu_count() or 4)) as ex:
    out = list(ex.map(one, jobs))
print("\n".join(out))
sys.exit(any(l.startswith("FAIL") for l in out))
