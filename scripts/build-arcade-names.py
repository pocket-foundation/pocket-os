#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds daemons/pocket-scraper/data/arcade-names.tsv.gz: MAME / FBNeo short set
names -> full titles, for the game art matcher (docs/ux/scraper.md §10.4).

Source data: libretro-database (CC BY-SA 4.0, see NOTICE)
  metadat/fbneo-split/FBNeo - Arcade Games.dat        (wins on conflicts)
  metadat/mame-nonmerged/MAME 2003-Plus.dat
Output: one "short<TAB>title" line per set, sorted by short name (byte order),
gzip -9 with a fixed mtime so reruns are reproducible. The scraper reads it with a
binary search after inflating it in memory (arcade systems only).

  scripts/build-arcade-names.py [--ref master] [--from DIR] [--out FILE]
--from reads the two .dat files from DIR instead of downloading them.
"""
import argparse, gzip, io, os, re, sys, urllib.parse, urllib.request

BASE = "https://raw.githubusercontent.com/libretro/libretro-database/{ref}/metadat/"
DATS = ["fbneo-split/FBNeo - Arcade Games.dat", "mame-nonmerged/MAME 2003-Plus.dat"]
GAME = re.compile(r'^game \($(.*?)^\)', re.S | re.M)
NAME = re.compile(r'^\s*name "((?:[^"\\]|\\.)*)"', re.M)
ROM = re.compile(r'rom \( name (?:"([^"]+)"|(\S+))')

def load(path_or_url):
    if os.path.exists(path_or_url):
        with open(path_or_url, "rb") as f:
            return f.read().decode("utf-8", "replace")
    req = urllib.request.Request(path_or_url, headers={"User-Agent": "pocketos-build"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read().decode("utf-8", "replace")

def parse(text):
    out = {}
    for m in GAME.finditer(text):
        blk = m.group(1)
        n, r = NAME.search(blk), ROM.search(blk)
        if not n or not r:
            continue
        rom = (r.group(1) or r.group(2)).strip()
        short = rom.rsplit(".", 1)[0] if rom.lower().endswith((".zip", ".7z")) else rom
        title = n.group(1).replace('\\"', '"').strip()
        if short and title and "\t" not in title and "\n" not in title:
            out.setdefault(short.lower(), title)
    return out

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ref", default="master")
    ap.add_argument("--from", dest="src")
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    ap.add_argument("--out", default=os.path.join(root, "daemons/pocket-scraper/data/arcade-names.tsv.gz"))
    a = ap.parse_args()
    names = {}
    for d in DATS:
        src = os.path.join(a.src, os.path.basename(d)) if a.src else BASE.format(ref=a.ref) + urllib.parse.quote(d)
        got = parse(load(src))
        print(f"{d}: {len(got)} sets", file=sys.stderr)
        for k, v in got.items():
            names.setdefault(k, v)
    body = "".join(f"{k}\t{names[k]}\n" for k in sorted(names, key=lambda s: s.encode()))
    buf = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=buf, compresslevel=9, mtime=0) as g:
        g.write(body.encode())
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "wb") as f:
        f.write(buf.getvalue())
    print(f"{a.out}: {len(names)} names, {len(body)} bytes plain, {len(buf.getvalue())} bytes gzip", file=sys.stderr)

if __name__ == "__main__":
    main()
