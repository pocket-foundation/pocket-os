# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-rewind.sh. Each has its own card and runs beside the others."""
import os, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

D, HERE = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
W = "wait"
SOME = [W] * 14
PLAY = [W] * 380
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # the new look: other places on the shelf of Games
START = ["a"] + (["down"] if DOTS else ["down", "right", "right"]) + ["a", "a"] + SOME   # Home, Games on Favorites, the first system (one down, two right), its first game


def run(name, keys, folder="gba", ext="gba", mode="console", prefs="", **env):
    d = "%s/%s" % (D, name)
    os.makedirs("%s/roms/%s" % (d, folder), exist_ok=True)
    open("%s/roms/%s/Counter.%s" % (d, folder, ext), "wb").write(b"x" * 64)
    open(d + "/prefs", "w").write(prefs)
    shot = "%s/%s.bmp" % (D, name)
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_UI_MODE=mode, POCKETOS_THEME="1", POCKETOS_SNAPSHOT=shot, POCKETOS_KEYS=",".join(START + keys),
             POCKETOS_PREFS=d + "/prefs", POCKETOS_RECENTS=d + "/recents", POCKET_FILES_ROOT=d, POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=d + "/roms", POCKET_MUSIC_DIR=D + "/none",
             POCKET_VIDEO_DIR=D + "/none", POCKET_BOOKS_ROOT=D + "/none", POCKET_LIBRETRO_CORES=D + "/cores", FAKE_LOG=d + "/log", FAKE_KB="200")
    e.update(env)
    assert len(START + keys) <= 512, "too many keys for one run"
    p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=90)
    assert p.returncode == 0, "the UI ended with %s" % p.returncode
    if os.environ.get("KEEP"):
        shutil.copy(shot, os.environ["KEEP"])
    log = [l.split() for l in open(d + "/log")] if os.path.exists(d + "/log") else []
    assert log, "the game never started"
    return [(l[0], int(l[1])) for l in log]


def of(log, k):
    return [n for w, n in log if w == k]


def back():
    """on without a setting (also where the old one was off): two to the left, A: that moment, exactly"""
    log = run("back", PLAY + ["fn-left"] + SOME + ["left", "left", "a"] + SOME, prefs="game_rewind=0\n")
    s = of(log, "save")
    assert len(s) >= 4 and all(b - a == 120 for a, b in zip(s[:-2], s[1:-1])), log
    assert of(log, "load") == [s[-3]], log


def cancel():
    """B, and A on the last picture, load nothing"""
    log = run("cancel", PLAY + ["fn-left"] + SOME + ["left", "left", "b"] + SOME + ["fn-left", "a"] + SOME)
    assert len(of(log, "save")) >= 4 and not of(log, "load"), log


def again():
    """after going back, what came later is gone: the oldest moment is still the first one"""
    log = run("again", PLAY + ["fn-left", "left", "a"] + SOME + ["fn-left"] + ["left"] * 9 + ["a"] + SOME)
    s = of(log, "save")
    assert of(log, "load")[1] == s[0] and of(log, "load")[0] == s[-3], log


def off():
    """switched off: no state is ever made"""
    assert not of(run("off", PLAY + ["fn-left", "left", "a"] + SOME, prefs="rewind_strip=0\n"), "save")


def other():
    """a Master System game keeps no moments"""
    assert not of(run("other", PLAY + ["fn-left", "left", "a"] + SOME, "mastersystem", "sms"), "save")


def five():
    """every system with rewind does"""
    for f, e in (("nes", "nes"), ("snes", "sfc"), ("megadrive", "md"), ("genesis", "md"), ("gb", "gb"), ("gbc", "gbc")):
        assert len(of(run("five_" + f, PLAY[:200], f, e), "save")) >= 1, f


def cannot():
    """no states, failing states, huge states: the game just goes on"""
    for n, env in (("none", {"FAKE_KB": "0"}), ("fails", {"FAKE_NOSTATE": "1"}), ("huge", {"FAKE_KB": "9000"})):
        assert not of(run("cannot_" + n, PLAY[:200] + ["fn-left", "left", "a"] + SOME, **env), "load"), n


def looks():
    """pictures: the strip in both looks and with large text"""
    for m, t in (("console", 0), ("console", 2), ("modern", 0)):
        run("strip_%s%d" % (m, t), PLAY + ["fn-left", "left"] + SOME * 3, mode=m, prefs="ui_text=%d\n" % t)


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


with ThreadPoolExecutor(6) as pool:
    res = list(pool.map(one, [back, cancel, again, off, other, five, cannot, looks]))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
