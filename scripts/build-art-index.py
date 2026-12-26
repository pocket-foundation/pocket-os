#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds the per-system art lists pocket-scraper downloads from each PocketOS
release (docs/ux/scraper.md §6.5, docs/release-process.md):

    art-index-<repo>.tsv.gz      e.g. art-index-Nintendo_-_Game_Boy_Advance.tsv.gz

<repo> is the libretro-thumbnails repository name (the system's libretro name with
spaces as underscores). Format (daemons/pocket-scraper/src/index.rs):

    # pocket-art-index 1
    # repo <repo>
    # commit <tree sha of HEAD>
    # generated <unix time>
    <mask 1-7>\t<thumbnail name without .png>     (1 box art, 2 snap, 4 title)

Run it on a developer machine before a release; it uses the GitHub tree API
(1 + 3 requests per system; 60 an hour without a token, so set GITHUB_TOKEN for
the full list). Upload the files as release assets of pocket-foundation/pocket-os-releases.

    scripts/build-art-index.py [--out DIR] [--system REPO ...] [--list]
"""
import argparse, gzip, io, json, os, re, sys, time, urllib.request

API = "https://api.github.com/repos/libretro-thumbnails/{repo}/git/trees/{sha}"
KINDS = [(1, "Named_Boxarts"), (2, "Named_Snaps"), (4, "Named_Titles")]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def repos_from_scraper():
    """libretro system names from daemons/pocket-scraper/src/systems.rs."""
    src = open(os.path.join(ROOT, "daemons/pocket-scraper/src/systems.rs"), encoding="utf-8").read()
    names = re.findall(r'\bs\("[^"]*",\s*"[^"]*",\s*"([^"]+)"', src)
    out = []
    for n in names:
        r = n.replace(" ", "_")
        if r not in out:
            out.append(r)
    return out


def get(url):
    req = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json", "User-Agent": "pocketos-build"})
    tok = os.environ.get("GITHUB_TOKEN")
    if tok:
        req.add_header("Authorization", f"Bearer {tok}")
    with urllib.request.urlopen(req, timeout=120) as r:
        left = r.headers.get("X-RateLimit-Remaining")
        data = json.load(r)
    if left is not None and int(left) < 4:
        print(f"  api requests left: {left}", file=sys.stderr)
    return data


def build(repo):
    root = get(API.format(repo=repo, sha="HEAD"))
    names = {}
    for bit, folder in KINDS:
        sub = next((e for e in root.get("tree", []) if e.get("path") == folder and e.get("type") == "tree"), None)
        if not sub:
            continue
        tree = get(API.format(repo=repo, sha=sub["sha"]))
        if tree.get("truncated"):
            print(f"  warning: {repo}/{folder} listing truncated by GitHub", file=sys.stderr)
        for e in tree.get("tree", []):
            p = e.get("path", "")
            if e.get("type") == "blob" and p.endswith(".png"):
                names[p[:-4]] = names.get(p[:-4], 0) | bit
    lines = [f"# pocket-art-index 1\n# repo {repo}\n# commit {root.get('sha', '')}\n# generated {int(time.time())}\n"]
    lines += [f"{m}\t{n}\n" for n, m in sorted(names.items(), key=lambda x: x[0].encode())]
    return "".join(lines), len(names)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(ROOT, "build/art-index"))
    ap.add_argument("--system", action="append", help="libretro-thumbnails repo name (repeatable)")
    ap.add_argument("--list", action="store_true", help="print the systems and exit")
    a = ap.parse_args()
    repos = a.system or repos_from_scraper()
    if a.list:
        print("\n".join(repos))
        return
    os.makedirs(a.out, exist_ok=True)
    fails = 0
    for repo in repos:
        try:
            body, n = build(repo)
        except Exception as e:  # keep going: one missing repo must not stop a release
            print(f"{repo}: FAILED: {e}", file=sys.stderr)
            fails += 1
            continue
        buf = io.BytesIO()
        with gzip.GzipFile(filename="", mode="wb", fileobj=buf, compresslevel=9, mtime=0) as g:
            g.write(body.encode())
        path = os.path.join(a.out, f"art-index-{repo}.tsv.gz")
        with open(path, "wb") as f:
            f.write(buf.getvalue())
        print(f"{repo}: {n} names, {len(buf.getvalue())} bytes -> {path}", file=sys.stderr)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
