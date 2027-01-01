# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-achievements.sh. Each has its own card and its own made-up site."""
import glob, hashlib, json, os, shutil, struct, subprocess, sys, threading, time, zipfile, zlib
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs

D, HERE = sys.argv[1], os.path.dirname(os.path.abspath(__file__))
W = "wait"
SOME = [W] * 14
PLAY = [W] * 300
LONG = [W] * 400
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"   # the new look: other places on the shelf of Games
FIRST = ["down"] if DOTS else ["down", "right", "right"]
START = ["a"] + FIRST + ["a", "a"] + SOME   # Home, Games on Favorites, the first system (one down, two right), its first game
ROM = b"NES\x1a\x01\x01\0\0" + bytes(8) + bytes(range(256)) * 96
HASH = hashlib.md5(ROM[16:]).hexdigest()
SOON = "d0xH0011!=0xH0011"          # the next full second
HITS = "0xH0011!=0xFF.%d."          # so many frames


def png(rgb):
    row = b"\0" + bytes(rgb) * 64
    def chunk(t, b): return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(row * 64)) + chunk(b"IEND", b"")


def site(ach, had=(), award=200, login=200, anypw=False, down=0, slow=0, lib=None, prog=None, down_at=()):
    log, sick = [], [down]   # the first `down` requests get no real answer; slow: seconds before each

    class H(BaseHTTPRequestHandler):
        def say(self, code, b, kind="application/json"):
            self.send_response(code); self.send_header("Content-Type", kind); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)

        def do_GET(self):
            log.append(("GET", self.path, self.headers["User-Agent"]))
            self.say(200, png((70, 160, 64)), "image/png")

        def do_POST(self):
            q = {k: v[0] for k, v in parse_qs(self.rfile.read(int(self.headers["Content-Length"])).decode()).items()}
            log.append((q["r"], q, self.headers["User-Agent"]))
            r, code, a = q["r"], 200, {"Success": True}
            if slow: time.sleep(slow)
            if sick[0]:
                sick[0] -= 1
                return self.say(503, b"{}")
            if r in down_at and log.count(log[-1]) and [l[0] for l in log].count(r) == 1:   # the first of this kind gets no answer
                return self.say(503, b"{}")
            if r == "hashlibrary":
                a = {"Success": True, "MD5List": lib if lib is not None else {HASH: 7}}
            elif r == "allprogress":
                a = {"Success": True, "Response": prog if prog is not None else {"7": {"Achievements": len(ach), "Unlocked": len(had), "UnlockedHardcore": 0}}}
            elif r == "unlocks":
                a = {"Success": True, "UserUnlocks": [i for i, _ in had] if q["h"] == "0" else [], "GameID": int(q["g"]), "HardcoreMode": q["h"] == "1"}
            elif r == "login2":
                code = login
                a = {"Success": True, "User": "Tester", "Token": "key123", "Score": 1000, "SoftcoreScore": 240, "Messages": 0} if login == 200 and (anypw or "p" not in q) else {
                    "Success": False, "Error": "Invalid user/password combination.", "Code": "invalid_credentials", "Status": 401}
                code = 200 if a["Success"] else 401
            elif r == "achievementsets":
                known = q["m"] == HASH or q["m"] in (lib or {})
                sets = [{"AchievementSetId": 1, "GameId": 7, "Title": None, "Type": "core", "ImageIconUrl": "http://%s/i.png" % self.headers["Host"], "Leaderboards": [], "Achievements": [
                    {"ID": i + 1, "Title": t, "Description": d, "Flags": 3, "Points": p, "MemAddr": m, "Author": "a", "BadgeName": "%05d" % (i + 1), "Created": 1, "Modified": 1,
                     "BadgeURL": "http://%s/Badge/%05d.png" % (self.headers["Host"], i + 1), "BadgeLockedURL": "http://%s/Badge/%05d_lock.png" % (self.headers["Host"], i + 1)}
                    for i, (t, d, p, m) in enumerate(ach)]}]
                a = {"Success": True, "GameId": 7, "Title": "Counter", "ConsoleId": 7, "ImageIconUrl": "http://%s/i.png" % self.headers["Host"], "RichPresenceGameId": 7, "RichPresencePatch": "", "Sets": sets} if known else {
                    "Success": False, "Error": "Unknown game", "Code": "not_found", "Status": 404}
                code = 200 if known else 404
            elif r == "startsession":
                a = {"Success": True, "Unlocks": [{"ID": i, "When": w} for i, w in had], "HardcoreUnlocks": [], "ServerNow": 1798400000}
            elif r == "awardachievement":
                code = award
                a = {"Success": True, "Score": 1000, "SoftcoreScore": 245, "AchievementID": int(q["a"]), "AchievementsRemaining": 1}
            self.say(code, json.dumps(a).encode())

        def log_message(self, *a): pass

    s = ThreadingHTTPServer(("127.0.0.1", 0), H)
    s.daemon_threads = True
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return "http://127.0.0.1:%d" % s.server_port, log


ACC = "user=Tester\nkey=key123\npoints=1240\nquiet=0\nold=0\n"
TWO = [("First second", "Play for a second", 5, SOON), ("The long way round", "Play for an hour", 25, HITS % 216000)]


def run(name, keys, url, acc=ACC, folder="nes", ext="nes", prefs="", start=START, rom=ROM, card=None, **env):
    d = "%s/%s" % (D, card or name)   # card: the same card as another run
    os.makedirs("%s/roms/%s" % (d, folder), exist_ok=True)
    os.makedirs(d + "/.pocketos/achievements", exist_ok=True)
    open("%s/roms/%s/Counter.%s" % (d, folder, ext), "wb").write(rom)
    if acc: open(d + "/.pocketos/achievements/account", "w").write(acc)
    open(d + "/prefs", "w").write(prefs)
    shot = "%s/%s.bmp" % (D, name)
    e = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", POCKETOS_THEME="1", POCKETOS_SNAPSHOT=shot, POCKETOS_KEYS=",".join(start + keys),
             POCKETOS_PREFS=d + "/prefs", POCKETOS_RECENTS=d + "/recents", POCKET_FILES_ROOT=d, POCKET_SD2_ROOT=D + "/none", POCKET_ROMS_DIR=d + "/roms", POCKET_MUSIC_DIR=D + "/none",
             POCKET_VIDEO_DIR=D + "/none", POCKET_BOOKS_ROOT=D + "/none", POCKET_LIBRETRO_CORES=D + "/cores", FAKE_LOG=d + "/log", FAKE_KB="200", FAKE_RAM="1", POCKET_RA_HOST=url, POCKETOS_SNAPSHOT_STATES="1")
    e.update(env)
    assert len(start + keys) <= 512, "too many keys for one run"
    p = subprocess.run([os.environ["POCKETOS_UI_BIN"]], cwd=HERE + "/../../frontend", env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=90)
    open(d + "/err", "wb").write(p.stderr)
    assert p.returncode == 0, "the UI ended with %s" % p.returncode
    if os.environ.get("KEEP"): shutil.copy(shot, os.environ["KEEP"])
    return d


def words(log): return [l[0] for l in log if l[0] != "GET"]
def text(p): return open(p).read() if os.path.exists(p) else ""
def known(d): return text((glob.glob(d + "/.pocketos/achievements/games/*.tsv") or ["-"])[0])


def unlock():
    """one is unlocked: told to the site, on the card, with its pictures, and nothing waits"""
    url, log = site(TWO)
    d = run("unlock", PLAY + ["menu"] + SOME * 2, url)
    assert words(log)[:3] == ["login2", "achievementsets", "startsession"], words(log)
    a = [q for r, q, _ in log if r == "awardachievement"]
    assert len(a) == 1 and a[0]["a"] == "1" and a[0]["h"] == "0" and a[0]["u"] == "Tester" and a[0]["t"] == "key123", a
    assert all(ua.startswith("PocketOS/") and "Fake/1" in ua for _, _, ua in log), log[0]
    k = known(d).splitlines()
    assert k[0] == "1\t1\t2\tTester" and "First second" in k[1] and k[2].split("\t")[2] == "0", k
    assert text(d + "/.pocketos/achievements/unsent.tsv") == ""
    assert len(glob.glob(d + "/.pocketos/thumbs/achievements/*.png")) == 2 and not glob.glob(d + "/.pocketos/thumbs/achievements/*.part")


def nothing():
    """no account, incognito, a system the site does not know here: not one request"""
    for n, kw in (("noacc", {"acc": ""}), ("system", {"folder": "mastersystem", "ext": "sms"}), ("oldkey", {"acc": ACC.replace("old=0", "old=1")})):
        url, log = site(TWO)
        run("nothing_" + n, PLAY[:120], url, **kw)
        assert not log, (n, words(log))


def unknown():
    """a game the site does not know: asked once, nothing kept"""
    url, log = site(TWO)
    d = run("unknown", PLAY[:200], url, rom=ROM + b"other")
    assert words(log) == ["login2", "achievementsets"] and not known(d), words(log)


def later():
    """no answer to an unlock: it waits on the card, and is the first thing sent the next time, with its age"""
    url, log = site(TWO, award=503)
    d = run("later", PLAY, url)
    u = text(d + "/.pocketos/achievements/unsent.tsv").split("\t")
    assert u[0] == "1" and u[2] == HASH and u[3].strip() == "Tester", u
    open(d + "/.pocketos/achievements/unsent.tsv", "w").write("\t".join([u[0], str(int(u[1]) - 500)] + u[2:]))
    url, log = site(TWO, had=[(1, 1798000000)])
    run("later", PLAY[:200], url)
    assert words(log)[0] == "awardachievement" and int(log[0][1]["o"]) >= 500, log[:2]
    assert not os.path.exists(d + "/.pocketos/achievements/unsent.tsv") and words(log).count("awardachievement") == 1


def offline():
    """the site can't be reached at all: the game just runs"""
    d = run("offline", PLAY[:200], "http://127.0.0.1:9")
    assert "start" in text(d + "/log") and not known(d)


def refused():
    """the key is no longer good: remembered, so it is not tried with every game"""
    url, log = site(TWO, login=401)
    d = run("refused", PLAY[:150], url)
    assert words(log) == ["login2"] and "old=1" in text(d + "/.pocketos/achievements/account"), words(log)


def states():
    """counted frames lie beside a save state and come back with it"""
    url, log = site([("Two hundred", "x", 5, HITS % 200000)])
    d = run("states", PLAY + ["fn-y"] + SOME * 3 + ["fn-x"] + [W] * 4 + ["fn-x"] + SOME * 2, url)
    a = glob.glob(d + "/states/nes/*.ach")
    assert a and os.path.getsize(a[0]) > 20, os.listdir(d + "/states/nes")
    assert "load" in text(d + "/log")
    d2 = run("states_off", PLAY[:100] + ["fn-y"] + SOME * 3, url, acc="")
    assert not glob.glob(d2 + "/states/nes/*.ach")


def looks():
    """pictures: the card, the list from the menu, the account page"""
    many = [("First second", "Play for a second", 5, SOON), ("Not a scratch", "Beat a boss without being hit", 25, HITS % 999999), ("Treasure hunter", "Find all coins in one stage", 10, HITS % 999999),
            ("Night owl", "Finish the cave without a light", 25, HITS % 999999), ("The long way round", "Find the hidden door in the tower", 10, HITS % 999999), ("A very long name that goes on and on until it no longer fits in one line at all", "And its text does the same, on and on, much longer than anybody would ever write it down", 1, HITS % 999999)]
    had = [(2, 1797900000), (3, 1797800000)]
    menu = ["menu"] + SOME + ["down"] * (4 if DOTS else 3) + ["a"] + SOME + ["up", "up"] + SOME
    for n, k, p in (("card", [W] * 75, ""), ("menu", PLAY + menu, ""), ("list", PLAY + menu + ["a"] + SOME * 2 + ["down"] + SOME, ""), ("listbig", PLAY + menu + ["a"] + SOME * 2, "ui_text=2\n")):
        url, log = site(many, had)
        run("look_" + n, k, url, prefs=p)
    # what the card knows is enough for the game's own page: no site, no game running
    d = "%s/look_about" % D
    os.makedirs(d + "/.pocketos/achievements", exist_ok=True)
    shutil.copytree(D + "/look_list/.pocketos/achievements/games", d + "/.pocketos/achievements/games")
    shutil.copytree(D + "/look_list/.pocketos/thumbs", d + "/.pocketos/thumbs")
    url, log = site(many)
    for n, k in (("sheet", ["y"] + SOME), ("details", []), ("about", ["y"] + SOME + ["down"] * 3 + ["a"] + SOME), ("aboutlist", ["y"] + SOME + ["down"] * 3 + ["a"] + SOME + ["x"] + SOME)):
        if n != "about": shutil.copytree(d, D + "/look_" + n)
        run("look_" + n, k, url, start=["a"] + FIRST + ["a"] + SOME * 3)
    assert not log, words(log)


def why():
    """the menu says how it stands: every reason (pictures), A asks again when the site was away, a card at the start"""
    menu = ["menu"] + SOME + ["down"] * (4 if DOTS else 3) + ["a"] + SOME + ["up", "up"] + SOME
    old = ACC.replace("old=0", "old=1")
    for n, kw, st in (("signin", {"acc": ""}, {}), ("again", {"acc": old}, {}), ("checking", {}, {"slow": 20}), ("nothere", {"rom": ROM + b"other"}, {}), ("empty", {}, {"none": 1})):
        url, log = site([] if st.pop("none", 0) else TWO, **st)
        run("look_why_" + n, [W] * 60 + menu, url, **kw)
        assert bool(log) == (n not in ("signin", "again")), (n, words(log))
    run("look_why_offline", [W] * 60 + menu, "http://127.0.0.1:9")
    url, log = site(TWO, down=1)
    run("look_why_retry", [W] * 60 + menu + ["a"] + [W] * 60, url)
    assert words(log)[:4] == ["login2", "login2", "achievementsets", "startsession"], words(log)
    url, log = site(TWO, had=[(1, 1797900000)])
    run("look_why_begin", [W] * 30, url)
    run("look_why_quiet", [W] * 30, url, acc=ACC.replace("quiet=0", "quiet=1"))


def account():
    """signing in with the keyboard: a wrong password says so, the right one is kept as a key only; signing out"""
    page = ["start"] + SOME + ["down", "a"] + SOME + ["down"] * 3 + ["a"] + SOME
    typed = ["a"] + SOME + ["a", "start"] + SOME + ["a"] + SOME + ["a", "start"] + SOME   # one letter in each field
    url, log = site(TWO)
    run("look_signin", typed[:1] + SOME, url, acc="", start=page)
    d = run("look_wrong", typed + ["a"] + [W] * 60, url, acc="", start=page)
    assert words(log) == ["login2"] and log[0][1]["p"] == log[0][1]["u"] and len(log[0][1]["p"]) == 1 and not os.path.exists(d + "/.pocketos/achievements/account"), log
    url, log = site(TWO, anypw=True)
    d = run("look_account", typed + ["a"] + [W] * 60, url, acc="", start=page)
    f = d + "/.pocketos/achievements/account"
    assert text(f) == ACC and oct(os.stat(f).st_mode)[-3:] == "600", text(f)
    d = run("look_out", ["down", "a", "a"] + SOME, url, start=page)
    assert not os.path.exists(d + "/.pocketos/achievements/account")
    d = "%s/look_waits" % D
    os.makedirs(d + "/.pocketos/achievements")
    open(d + "/.pocketos/achievements/unsent.tsv", "w").write("3\t1798000000\t%s\tTester\n4\t0\t%s\tTester\n" % (HASH, HASH))
    run("look_waits", [], "http://127.0.0.1:9", start=page)
    url, log = site(TWO)
    run("look_waits", [W] * 60, url, start=page)
    assert words(log) == ["awardachievement"] * 2 and not os.path.exists(d + "/.pocketos/achievements/unsent.tsv"), words(log)


TAB = ["a"] + SOME + (["right"] * 4 if DOTS else ["up", "left", "left", "right", "right", "right"]) + ["a"] + SOME + ["l1"] + SOME * 3      # Games > Emulation settings > Achievements


def games(d, names, folder="nes"):
    """more games for the card: every one its own bytes; gives their fingerprints"""
    os.makedirs("%s/roms/%s" % (d, folder), exist_ok=True)
    out = []
    for i, n in enumerate(names):
        b = ROM + bytes([i + 1]) * 64
        if n.endswith(".zip"):
            with zipfile.ZipFile("%s/roms/%s/%s" % (d, folder, n), "w", zipfile.ZIP_DEFLATED) as z: z.writestr("inside.nes", b)
        else: open("%s/roms/%s/%s" % (d, folder, n), "wb").write(b)
        out.append(hashlib.md5(b[16:]).hexdigest() if folder == "nes" else hashlib.md5(b).hexdigest())
    return out


def tab(name, keys, url, **kw): return run(name, keys, url, start=kw.pop("start", TAB), **kw)


def getall():
    """all games at once: only what the site knows is asked for, a packed game too, never that a game is played"""
    d = D + "/look_off_all"
    h = games(d, ["Two.nes", "Three.zip", "Stranger.nes"])
    m = games(d, ["Four.gb"], "gb")
    lib = {HASH: 7, h[0]: 8, h[1]: 9, m[0]: 10}
    prog = {"7": {"Achievements": 2, "Unlocked": 1, "UnlockedHardcore": 0}, "8": {"Achievements": 2, "Unlocked": 0, "UnlockedHardcore": 0}, "9": {"Achievements": 0, "Unlocked": 0, "UnlockedHardcore": 0}}
    url, log = site(TWO, had=[(2, 0)], lib=lib, prog=prog)
    tab("look_off_first", [], url, card="look_off_all")
    assert not log, words(log)
    tab("look_off_all", ["a"] + LONG, url, POCKET_RA_GAP="150")
    w = words(log)
    asked = sorted(q["m"] for r, q, _ in log if r == "achievementsets")
    assert asked == sorted([HASH, h[0], m[0]]) and w.count("unlocks") == 1 and w.count("hashlibrary") == 2, (asked, w)   # Three has none
    assert not {"startsession", "login2", "ping"} & set(w), w
    assert all("name" not in str(q).lower() and "Two" not in str(q) for _, q, _ in log)
    o = d + "/.pocketos/achievements/offline"
    assert len(glob.glob(o + "/*.set")) == 3 and text(o + "/%s.got" % HASH).split() == ["1", "Tester", "2", "1"], os.listdir(o)
    assert "Two" not in text(o + "/games.tsv")
    # again: nothing new, so only the lists are asked for; a new game is the only one fetched
    n = len(log)
    tab("look_off_again", ["a"] + LONG[:200], url, card="look_off_all", POCKET_RA_GAP="150")
    assert "achievementsets" not in words(log)[n:] and "hashlibrary" in words(log)[n:], words(log)[n:]
    tab("look_off_sheet", ["y"] + SOME, url, card="look_off_all")
    tab("look_off_armed", ["y"] + SOME + ["down", "a"] + SOME, url, card="look_off_all")
    tab("look_off_gone", ["y"] + SOME + ["down", "a", "a"] + SOME * 4, url, card="look_off_all")
    assert not glob.glob(o + "/*.set") and not glob.glob(o + "/*.got")


def hold():
    """pause, go on, stop; no answer in the middle: says so, A tries again"""
    d = D + "/look_off_pause"
    h = games(d, ["G%02d.nes" % i for i in range(12)])
    lib = dict({HASH: 7}, **{x: 20 + i for i, x in enumerate(h)})
    prog = {str(v): {"Achievements": 2, "Unlocked": 0, "UnlockedHardcore": 0} for v in lib.values()}
    url, log = site(TWO, lib=lib, prog=prog)
    tab("look_off_pause", ["a"] + LONG[:260] + ["a"] + SOME * 8, url)
    n = words(log).count("achievementsets")
    assert 0 < n < 13, n
    tab("look_off_run", ["a"] + LONG[:330], url, card="look_off_pause", POCKET_RA_GAP="400")
    tab("look_off_stop", ["a"] + LONG[:60] + ["x"] + SOME * 5, url, card="look_off_pause")
    assert words(log).count("achievementsets") <= 13, words(log)
    url, log = site(TWO, down_at=("hashlibrary",))
    tab("look_off_net", ["a"] + LONG[:150], url)
    url, log = site(TWO, down_at=("hashlibrary",))
    e = tab("look_off_retry", ["a"] + LONG[:150] + ["a"] + LONG[:250], url)
    assert glob.glob(e + "/.pocketos/achievements/offline/*.set"), words(log)
    tab("look_off_signin", [], url, acc="")
    tab("look_off_big", [], url, prefs="ui_text=2\n")
    for n, k in (("saves", 3), ("bios", 2), ("sys", 1)):   # the other tabs have room beside four names
        tab("look_tab_" + n, ["l1"] * k + SOME, url, card="look_off_pause")
        tab("look_tabbig_" + n, ["l1"] * k + SOME, url, prefs="ui_text=2\n", card="look_off_pause")


def check():
    """big files take a while to be told apart: the page counts that too (look at the picture)"""
    d = D + "/look_off_check"
    os.makedirs(d + "/roms/megadrive")
    for i in range(40):
        with open(d + "/roms/megadrive/B%02d.md" % i, "wb") as f: f.write(bytes([i + 1]) * 64); f.truncate(48 << 20)
    url, log = site(TWO)
    tab("look_off_check", ["a"] + LONG[:90], url, POCKET_RA_GAP="50")
    shutil.rmtree(d + "/roms")
    assert words(log).count("hashlibrary") == 2 and words(log).count("achievementsets") == 1, words(log)   # the NES game first


def goon():
    """goes on after a stop: the system that is not finished comes first, a finished one is only looked at after it"""
    d = D + "/look_off_goon"
    h = games(d, ["A.gb"], "gb")
    m = games(d, ["N%d.nes" % i for i in range(6)])
    lib = dict({HASH: 7, h[0]: 8}, **{x: 20 + i for i, x in enumerate(m)})
    prog = {str(v): {"Achievements": 2, "Unlocked": 0, "UnlockedHardcore": 0} for v in lib.values()}
    url, log = site(TWO, lib=lib, prog=prog)
    tab("look_off_goon", ["a"] + LONG, url, POCKET_RA_GAP="150")
    sets = sorted(glob.glob(d + "/.pocketos/achievements/offline/*.set"))
    assert len(sets) == 8, len(sets)
    for x in m[:3]: os.unlink(d + "/.pocketos/achievements/offline/%s.set" % x)
    f = d + "/.pocketos/achievements/offline/games.tsv"
    t = text(f)
    open(f, "w").write("\n".join("\t".join([c[0], "h"] + c[2:]) if len(c) > 5 and c[5] in m[:3] else "\t".join(c) for c in (l.split("\t") for l in t.split("\n"))))
    n = len(log)
    tab("look_off_goon", ["a"] + LONG, url, POCKET_RA_GAP="150")
    w = [(r, q.get("c") or q.get("m")) for r, q, _ in log[n:]]
    assert w[0] == ("hashlibrary", "7") and [x[0] for x in w[2:5]] == ["achievementsets"] * 3 and w[5] == ("hashlibrary", "4"), w


def road():
    """got at home, played without Wi-Fi: it counts, waits on the card, and is sent with its age the next time"""
    url, log = site(TWO)
    d = tab("look_road", ["a"] + LONG[:300], url)
    assert glob.glob(d + "/.pocketos/achievements/offline/*.set"), words(log)
    dead = "http://127.0.0.1:9"
    run("look_road", [W] * 30, dead)
    if os.environ.get("KEEP"): shutil.copy(D + "/look_road.bmp", os.environ["KEEP"] + "/look_road_card.bmp")
    run("look_road", PLAY + ["menu"] + SOME + ["down"] * (4 if DOTS else 3) + ["a"] + SOME + ["up", "up"] + SOME, dead)
    if os.environ.get("KEEP"): shutil.copy(D + "/look_road.bmp", os.environ["KEEP"] + "/look_road_menu.bmp")
    u = text(d + "/.pocketos/achievements/unsent.tsv").split("\t")
    assert u[0] == "1" and u[2] == HASH, u
    assert text(glob.glob(d + "/.pocketos/achievements/offline/*.got")[0]).splitlines()[1].startswith("1\t"), "not remembered"
    # a second time without Wi-Fi: it is not earned again
    run("look_road", PLAY, dead)
    assert "watching, 1 of 2, offline" in text(d + "/err"), text(d + "/err")
    url, log = site(TWO, had=[(1, 1798000000)])
    run("look_road", PLAY[:200], url)
    assert words(log)[0] == "awardachievement" and words(log).count("awardachievement") == 1, words(log)
    assert not os.path.exists(d + "/.pocketos/achievements/unsent.tsv")


def kept():
    """a game started once with Wi-Fi works without it, nothing else needed; another account's unlocks are not taken"""
    url, log = site(TWO, had=[(1, 1797900000)])
    d = run("kept", PLAY[:200], url)
    run("kept", PLAY[:200], "http://127.0.0.1:9")
    assert "watching, 1 of 2, offline" in text(d + "/err"), text(d + "/err")
    run("kept", PLAY[:200], "http://127.0.0.1:9", acc=ACC.replace("Tester", "Other"))
    assert "watching" not in text(d + "/err")


def latest():
    """Play Time lists what was unlocked in all games, the newest on top; A opens that game's list on it"""
    d = D + "/look_dash"
    games(d, ["Two.nes"])
    keys = []
    for p in ("nes/Counter.nes", "nes/Two.nes", "nes/Gone.nes"):   # the name of the card file: achv_key()
        h = 1469598103934665603
        for c in p.encode(): h = ((h ^ c) * 1099511628211) % 2**64
        keys.append("nes-%016x" % h)
    g = d + "/.pocketos/achievements/games"
    os.makedirs(g); os.makedirs(d + "/.pocketos/thumbs/achievements")
    for i in range(1, 5): open(d + "/.pocketos/thumbs/achievements/%05d.png" % i, "wb").write(png((40 * i, 160, 200 - 40 * i)))
    def put(k, rows, user="Tester"): open("%s/%s.tsv" % (g, k), "w").write("1\t%d\t%d\t%s\n" % (sum(r[1] > 0 for r in rows), len(rows), user) + "".join("%d\t5\t%d\t%05d\t%s\tDo it\n" % (r[0], r[1], r[0], r[2]) for r in rows))
    put(keys[0], [(1, 1798000000, "Newest of all"), (2, 1797000000, "Oldest with a day"), (9, 0, "Still locked")])
    put(keys[1], [(3, 1797900000, "Second newest"), (4, 1, "Day not known")])
    put(keys[2], [(5, 1797800000, "A game that is gone")])
    put("nes-0000000000000001", [(6, 1799000000, "Somebody else's")], "Other")
    open(d + "/.pocketos/playtime.tsv", "w").write("nes\tCounter.nes\t5400\t3\t1797000000\t1798000000\nnes\tTwo.nes\t600\t1\t1797900000\t1797900000\n")
    go = ["a"] + SOME + (["right"] * 2 if DOTS else ["up", "left", "left", "right", "right"]) + ["a"] + SOME + ["l1"] + SOME * 3
    dead = "http://127.0.0.1:9"
    for n, k, kw in (("", [], {}), ("_open", ["down", "a"] + SOME * 2, {}), ("_back", ["down", "a"] + SOME + ["b"] + SOME, {}), ("_big", [], {"prefs": "ui_text=2\n"}), ("_none", [], {"acc": ACC.replace("Tester", "Nobody")})):
        run("look_dash" + n, k, dead, start=go, card="look_dash", **kw)
    pic = {n: open("%s/look_dash%s.bmp" % (D, n), "rb").read() for n in ("", "_open", "_back", "_none")}
    assert len({pic[""], pic["_open"], pic["_back"], pic["_none"]}) == 4, "a list did not open, or shows what is not this player's"
    # earned without Wi-Fi: no picture yet. The list fetches it, and only what is missing
    url, log = site(TWO)
    run("look_dash_fetch", [W] * 60, url, start=go, card="look_dash")
    assert [q for r, q, _ in log] == ["/Badge/00005.png"] and os.path.exists(d + "/.pocketos/thumbs/achievements/00005.png"), log
    os.unlink(d + "/.pocketos/achievements/account")
    run("look_dash_out", [], dead, start=go, card="look_dash", acc="")
    run("look_dash_first", ["r1"] + SOME, dead, start=go, card="look_dash")


def places():
    """Games opens on Favorites; back from a system its tile is still focused, and every system keeps its game"""
    d = D + "/look_place"
    games(d, ["A%d.nes" % i for i in range(6)])
    dead, pic = "http://127.0.0.1:9", {}
    sys_, moved = ["a"] + FIRST + ["a"] + SOME, ["down", "right"] + SOME
    for n, k in (("first", ["a"] + SOME), ("tile", ["a"] + FIRST + SOME), ("back", sys_ + moved + ["b"] + SOME), ("again", sys_ + moved + ["b"] + SOME + ["b"] + SOME + ["a"] + SOME),
                 ("game", sys_ + moved), ("kept", sys_ + moved + ["b"] + SOME + ["a"] + SOME), ("kept_home", sys_ + moved + ["b"] + SOME + ["b"] + SOME + ["a"] + SOME + FIRST + ["a"] + SOME), ("start", sys_)):
        run("look_place_" + n, [], dead, start=k, card="look_place", acc="", POCKETOS_FAKE_CLOCK="1798400000")
        pic[n] = open("%s/look_place_%s.bmp" % (D, n), "rb").read()
    same = [(a, b) for a, b in (("tile", "back"), ("first", "again"), ("game", "kept"), ("game", "kept_home")) if pic[a] != pic[b]]
    assert not same and pic["first"] != pic["tile"] and pic["start"] != pic["game"], same


def one(t):
    try:
        t()
        return "ok    " + t.__name__, 0
    except Exception as e:   # noqa: BLE001 (every failure is a line of the report)
        return "FAIL  %s: %s %s" % (t.__name__, type(e).__name__, e), 1


only = os.environ.get("ONLY", "").split()
cases = [t for t in (unlock, nothing, unknown, later, offline, refused, states, looks, why, account, getall, hold, check, goon, road, kept, latest, places) if not only or t.__name__ in only]
with ThreadPoolExecutor(8) as pool:
    res = list(pool.map(one, cases))
print("\n".join(r for r, _ in res))
sys.exit(any(b for _, b in res))
