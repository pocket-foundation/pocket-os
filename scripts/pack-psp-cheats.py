#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Turn a CWCheat database for PSP games (cheat.db) into the files of the cheats menu.

usage: python3 -I pack-psp-cheats.py <cheat.db> <out dir>

Writes psp.pak + psp.idx (format: scripts/pack-cheats.py). os/package/pocketos-cheats
puts them in the image (user decision 2026-12-26: the database states no licence);
a pair in <SD1>/.pocketos/cheats/db/ is used instead. Neither the database nor the
output goes into this repo.

Codes differ between the releases of a game, and the wrong ones can crash it. So
each release gets two index lines: one under its disc id ("ucus 12345", what the
UI applies by itself) and one under its title (only offered in the picker).
A cheat with any line that is not two whole hex numbers is left out.
"""
import importlib.util, os, re, sys, zlib

_s = importlib.util.spec_from_file_location("pc", os.path.join(os.path.dirname(os.path.abspath(__file__)), "pack-cheats.py"))
pc = importlib.util.module_from_spec(_s)
_s.loader.exec_module(pc)

REGION = {"US": "USA", "EU": "Europe", "JP": "Japan"}
LINE = re.compile(r"_([LM])\s+(0x[0-9A-Fa-f]{8})\s+(0x[0-9A-Fa-f]{8})$")
DESC_MAX = 120  # bytes; CS_DESC in cheat_store.h


def clean(s):
    return re.sub(r"\s+", " ", s.replace('"', "'").replace("|", "/").replace("\u2715", "\u00d7").replace("\u2610", "\u25a1")).strip()


def cut(s, n):
    return s.encode()[:n].decode("utf-8", "ignore").strip()


def title_name(raw, disc):
    """"Game [US]" -> "Game (USA) [UCUS-12345]": the key drops both groups."""
    m = re.match(r"^(.*?)\s*\[([^\]]*)\]\s*$", clean(raw))
    t, reg = (m.group(1), m.group(2)) if m else (clean(raw), "")
    reg = REGION.get(reg, reg)
    return cut(t, 110) + (" (%s)" % cut(reg, 24) if reg else "") + " [%s]" % disc


def parse(text):
    """-> {disc id: (title, [[desc, [code lines], broken], ...])}"""
    games, cur, cheat = {}, None, None
    for line in text.replace("\r", "").split("\n"):
        tag, rest = line[:2], line[2:].strip()
        if tag == "_S":
            m = re.match(r"^([A-Z]{4})-?(\d{5})$", rest)
            cur, cheat = (games.setdefault(m.group(1) + "-" + m.group(2), ["", []]) if m else None), None
        elif cur is None:
            continue
        elif tag == "_G":
            cur[0] = cur[0] or rest
        elif tag == "_C":
            name = clean(re.sub(r"^\d+\s*", "", rest))
            note = re.match(r"^\u2191\s*\[#?(.*?)\]?$", name)
            if note and cur[1]:  # an explanation of the cheat above it
                cur[1][-1][0] += " - " + note.group(1).strip()
                cheat = None
            else:
                cheat = [name, [], False]
                cur[1].append(cheat)
        elif tag in ("_L", "_M") and cheat is not None:
            m = LINE.match(line.strip())
            if not m:
                cheat[2] = True
            elif int(m.group(2), 16) or int(m.group(3), 16) or cheat[1]:
                cheat[1].append(("_M " if m.group(1) == "M" else "") + m.group(2) + " " + m.group(3))
    return games


def to_cht(cheats):
    out, n, codes = [], 0, 0
    for desc, code, broken in cheats:
        head = re.match(r"^_+\[>*(.*?)<*\]_+( - .*)?$", desc)
        if broken or (not code and not head):
            continue
        out.append('cheat%d_desc = "%s"' % (n, cut(head.group(1) + (head.group(2) or "") if head else desc or "cheat", DESC_MAX)))
        if code:
            out.append('cheat%d_code = "%s"' % (n, "+".join(code)))
            codes += 1
        n += 1
    return "cheats = %d\n%s\n" % (n, "\n".join(out)), codes


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], "rb") as f:
        games = parse(f.read().decode("utf-8", "replace"))
    rows, blob, total = [], bytearray(), 0
    for disc in sorted(games):
        title, cheats = games[disc]
        text, codes = to_cht(cheats)
        if not codes:
            continue
        raw = text.encode()
        z, name = zlib.compress(raw, 9), title_name(title, disc)
        for key in {pc.norm_key(disc), pc.norm_key(name)}:
            if key:
                rows.append((key, name, len(blob), len(z), len(raw), codes))
        blob += z
        total += codes
    rows.sort(key=lambda r: (r[0].encode(), r[1].encode()))
    os.makedirs(sys.argv[2], exist_ok=True)
    with open(os.path.join(sys.argv[2], "psp.pak"), "wb") as f:
        f.write(blob)
    with open(os.path.join(sys.argv[2], "psp.idx"), "w", encoding="utf-8", newline="\n") as f:
        for r in rows:
            f.write("%s\t%s\t%d\t%d\t%d\t%d\n" % r)
    print("%d releases, %d cheats, %d bytes" % (len({r[2] for r in rows}), total, len(blob)))


if __name__ == "__main__":
    main()
