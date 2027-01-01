#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Stands in for pocket-scraper in scripts/test-covers.sh: writes its arguments to $FAKE_DIR/log, talks protocol 2 on fd 3
and downloads nothing. Two systems with 12 games each; $FAKE_MS is the time per game."""
import os, shutil, signal, sys, time

D, args = os.environ["FAKE_DIR"], sys.argv[1:]
PIC = os.path.dirname(os.path.abspath(__file__)) + "/../../frontend/assets/system-icons/covers.png"
out = os.fdopen(3, "w", buffering=1)
cmd = args[0]
if cmd != "status":
    open(D + "/log", "a").write(" ".join(a for a in args if not a.startswith(D)) + "\n")


def say(*f):
    out.write("\t".join(str(x) for x in f) + "\n")


def end(code, *f):
    if f:
        say(*f)
    open(D + "/log", "a").write("exit %s %d\n" % (cmd, code))
    sys.exit(code)


def stopped(sig, _):
    open(D + "/log", "a").write("signal %d\n" % sig)
    end(130, "fatal", 130, "cancelled")


JOB, SYS, N = D + "/job", ("gba", "snes"), 12
done = int(open(JOB).read().split()[0]) if os.path.exists(JOB) else 0
if cmd == "status":
    fix = os.environ.get("FAKE_FIX")
    for s in SYS:
        say("sys", s, N, 0 if not fix else N - 4, 0 if fix else N, 2 if fix else 0, 2 if fix else 0, 0, 0, 9000000, 8, 1, N, 0)
    say("stat", 50000, 0, 600, 9000000000)
elif cmd == "run":
    signal.signal(signal.SIGINT, stopped)
    signal.signal(signal.SIGTERM, stopped)
    if "--resume" in args:
        only = open(JOB).read().split()[1:]
    else:
        only, done = [args[i + 1] for i, a in enumerate(args) if a == "--system"] or list(SYS), 0
    total = N * len(only)
    say("start", total)
    for k, s in enumerate(only):
        b = min(N, max(0, done - k * N))
        say("plan", s, N - b, b)
    for i in range(done, total):
        s = only[i // N]
        if i == done or i % N == 0:
            say("system", s, 0, 0)
        time.sleep(int(os.environ.get("FAKE_MS", "60")) / 1000)
        open(JOB, "w").write("%d %s" % (i + 1, " ".join(only)))
        st = "miss" if i % N == 5 else "check" if i % N == 7 else "found"
        if st == "found":   # a cover, so the list beside the progress has something to show
            c = "%s/ES-DE/downloaded_media/%s/covers" % (D, s)
            os.makedirs(c, exist_ok=True)
            shutil.copy(PIC, "%s/Made Up %02d.png" % (c, i % N))
        say("result", st, 100, "-", s, "Made Up %02d.%s" % (i % N, "gba" if s == "gba" else "sfc"), "x", 1000)
        say("progress", i + 1, total, s, "Made Up %02d" % (i % N))
    os.remove(JOB)
    say("done", total, 0, 0, 0, 0, 0)
    end(0)
elif cmd == "search" and os.environ.get("FAKE_NET") == "off":
    end(3, "fatal", 3, "offline")
elif cmd == "job" and os.path.exists(JOB):
    os.remove(JOB)
say("ok", cmd)
