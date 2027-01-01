#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Turn the Saturn cheats of the libretro database into the files of the cheats menu.

usage: python3 -I pack-saturn-cheats.py <libretro-database/cht/Sega - Saturn> <out dir>

Action Replay codes for our YabaSanshiro (os/package/libretro-yabasanshiro, 0007-cheats.patch),
written one way: <8 digits> <4 digits>, lines joined by +. Writes saturn.pak + saturn.idx
(format: pack-cheats.py). Left out: "master codes" (they start the cartridge itself and do
nothing here), codes whose value the player has to fill in (????), entries without a code, and
lines that cannot be right. FIXES are slips of the list, each seen from the same cheat of the
other player.
"""
import importlib.util, os, re, sys, zlib

_s = importlib.util.spec_from_file_location("pc", os.path.join(os.path.dirname(os.path.abspath(__file__)), "pack-cheats.py"))
pc = importlib.util.module_from_spec(_s)
_s.loader.exec_module(pc)

FIELD = re.compile(r'^\s*cheat(\d+)_(\w+)\s*=\s*"?([^"\r\n]*)"?', re.M)
DESC_MAX = 120   # bytes; CS_DESC in cheat_store.h
FIXES = {
    "16052C89 0600": "16052C88 0600",                               # an odd address; player 1 has ...38, all of player 2 is 50 further
    "16052C4E 0500+16052C4E B094": "16052C4A 0500+16052C4E B094",   # the same address twice; player 2 has ...9A and ...9E
}


def code(text):
    """The code as "ADDRESS VALUE+...", None = not usable."""
    digits = re.sub(r"[\s+:]", "", text).upper()
    if not re.fullmatch(r"(?:[0-9A-F]{12})+", digits):
        return None
    lines = [(digits[i:i + 8], digits[i + 8:i + 12]) for i in range(0, len(digits), 12)]
    c = "+".join("%s %s" % x for x in lines if x[0][0] not in "BF")
    c = FIXES.get(c, c)
    for line in c.split("+") if c else []:
        op, addr = line[0], int(line[1:8], 16)
        if op not in "013D" or addr >> 20 not in (0x002, 0x060) or (op != "3" and addr & 1):
            return None
    return c or None


def convert(text):
    """[(description, code)] of one file."""
    entries = {}
    for i, k, v in FIELD.findall(text):
        entries.setdefault(int(i), {})[k] = v.strip()
    out = []
    for i in sorted(entries):
        desc = re.sub(r"\s+", " ", entries[i].get("desc", "").replace('"', "'").replace("|", "/")).strip()
        c = code(entries[i].get("code", ""))
        if desc and c:
            out.append((desc, c))
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    rows, blob, total = [], bytearray(), 0
    for fn in sorted(os.listdir(src)):
        if not fn.endswith(".cht") or "\t" in fn or "\n" in fn:
            continue
        with open(os.path.join(src, fn), encoding="utf-8", errors="replace") as f:
            cheats = convert(f.read())
        if not cheats:
            continue
        raw = "".join('cheat%d_desc = "%s"\ncheat%d_code = "%s"\n' % (i, d.encode()[:DESC_MAX].decode("utf-8", "ignore"), i, c)
                      for i, (d, c) in enumerate(cheats)).encode()
        z = zlib.compress(raw, 9)
        rows.append((pc.norm_key(fn[:-4]), fn[:-4], len(blob), len(z), len(raw), len(cheats)))
        blob += z
        total += len(cheats)
    if len(rows) < 100:
        sys.exit("only %d games: has the format of the database changed?" % len(rows))
    rows.sort(key=lambda r: (r[0].encode(), r[1].encode()))
    with open(os.path.join(out, "saturn.pak"), "wb") as f:
        f.write(blob)
    with open(os.path.join(out, "saturn.idx"), "w", encoding="utf-8", newline="\n") as f:
        for r in rows:
            f.write("%s\t%s\t%d\t%d\t%d\t%d\n" % r)
    print("%-16s %5d files %8d bytes, %d cheats" % ("saturn", len(rows), len(blob), total))


if __name__ == "__main__":
    main()
