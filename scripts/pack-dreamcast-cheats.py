#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Turn the Dreamcast cheats of the libretro database into the files of the cheats menu.

usage: python3 -I pack-dreamcast-cheats.py <libretro-database/cht/Sega - Dreamcast> <out dir>

These files have no codes: they name an address, a size and a value for RetroArch's own
cheat engine. Here they become codes for our Flycast (os/package/libretro-flycast,
0002-pocketos-cheats.patch): <op><bits>:<address>:<value>[:<count>:<add to value>:<add to
address>], joined by +. Writes dreamcast.pak + dreamcast.idx (format: pack-cheats.py).

What belongs together becomes one cheat: a condition and what it guards, and lines that
say "(Continued)". Left out: lines that only explain values (they have no address; there
are 4,000), codes whose value the player has to fill in, "enable" codes of the cheat discs,
and anything that does not fit its size.
"""
import importlib.util, os, re, sys, zlib

_s = importlib.util.spec_from_file_location("pc", os.path.join(os.path.dirname(os.path.abspath(__file__)), "pack-cheats.py"))
pc = importlib.util.module_from_spec(_s)
_s.loader.exec_module(pc)

RAM = 16 << 20
OPS = {1: "S", 4: "E", 5: "N", 6: "G", 7: "L"}   # RetroArch's cheat_type
FIELD = re.compile(r'^\s*cheat(\d+)_(\w+)\s*=\s*"?([^"\r\n]*)"?', re.M)
CONT = re.compile(r"\s*\(cont(inued|'d)?\)\s*$", re.I)
FILL_IN = re.compile(r"replace\b|below code|\bxx+\b|\?\?", re.I)
ENABLE = re.compile(r"\b(enable|master) code\b|must be on", re.I)
DESC_MAX = 120   # bytes; CS_DESC in cheat_store.h


def number(x, k, d=None):
    v = x.get(k, "")
    return int(v) if v.isdigit() else d


def code(x):
    """One entry as a code, None = not usable."""
    op, size, addr, val = OPS.get(number(x, "cheat_type")), number(x, "memory_search_size"), number(x, "address"), number(x, "value")
    if not op or size not in (3, 4, 5) or not addr or val is None or number(x, "address_bit_position", 0) not in (0, 255):
        return None
    bits = 1 << size
    n, dv, da = number(x, "repeat_count", 1) or 1, number(x, "repeat_add_to_value", 0), number(x, "repeat_add_to_address", 0)
    if addr % (bits // 8) or val >> bits or addr + (n - 1) * da * (bits // 8) + bits // 8 > RAM:
        return None
    c = "%s%d:%06X:%0*X" % (op, bits, addr, bits // 4, val)
    return c if n == 1 else c + ":%X:%X:%X" % (n, dv, da)


def convert(text):
    """[(description, code)] of one file."""
    entries = {}
    for i, k, v in FIELD.findall(text):
        entries.setdefault(int(i), {})[k] = v.strip()
    out, name, parts, waits = [], None, [], False

    def close():
        if name and parts and None not in parts and not waits and not FILL_IN.search(name) and not ENABLE.search(name):
            out.append((name, "+".join(parts)))

    for i in sorted(entries):
        x = entries[i]
        desc = re.sub(r"\s+", " ", x.get("desc", "").replace('"', "'").replace("|", "/")).strip()
        base = CONT.sub("", desc)
        if not (waits or (CONT.search(desc) and base == name)):
            close()
            name, parts = base, []
        c = code(x)
        parts.append(c)
        waits = c is not None and c[0] != "S"   # a condition: the next entry is what it guards
    close()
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
    with open(os.path.join(out, "dreamcast.pak"), "wb") as f:
        f.write(blob)
    with open(os.path.join(out, "dreamcast.idx"), "w", encoding="utf-8", newline="\n") as f:
        for r in rows:
            f.write("%s\t%s\t%d\t%d\t%d\t%d\n" % r)
    print("%-16s %5d files %8d bytes, %d cheats" % ("dreamcast", len(rows), len(blob), total))


if __name__ == "__main__":
    main()
