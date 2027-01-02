#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Pack the libretro cheat database (CC BY-SA 4.0) for the PocketOS image.

usage: pack-cheats.py <libretro-database/cht dir> <out dir>

One pair of files per system (ES-DE folder name, docs/ux/cheats.md §8):
  <sys>.pak  every .cht of the system, each one its own zlib stream, back to back
  <sys>.idx  one line per file, sorted by key:
             key \t file name (no .cht) \t offset \t packed len \t raw len \t cheats
The UI binary-searches the .idx by key (cheat_store.c, same normalisation as
norm_key() below) and inflates one stream, so nothing is unpacked on disk.
Only systems with a core in the image that applies retro_cheat_set.
"""
import os, re, sys, zlib

SYSTEMS = {
    "nes": "Nintendo - Nintendo Entertainment System",
    "fds": "Nintendo - Family Computer Disk System",
    "snes": "Nintendo - Super Nintendo Entertainment System",
    "gb": "Nintendo - Game Boy",
    "gbc": "Nintendo - Game Boy Color",
    "gba": "Nintendo - Game Boy Advance",
    "nds": "Nintendo - Nintendo DS",
    "megadrive": "Sega - Mega Drive - Genesis",
    "mastersystem": "Sega - Master System - Mark III",
    "gamegear": "Sega - Game Gear",
    "segacd": "Sega - Mega-CD - Sega CD",
    "pcengine": "NEC - PC Engine - TurboGrafx 16",
    "pcenginecd": "NEC - PC Engine CD - TurboGrafx-CD",
    "psx": "Sony - PlayStation",
    "ngp": "SNK - Neo Geo Pocket",
    "ngpc": "SNK - Neo Geo Pocket Color",
    "wonderswan": "Bandai - WonderSwan",
    "wonderswancolor": "Bandai - WonderSwan Color",
    "atari2600": "Atari - 2600",
    "atari7800": "Atari - 7800",
    "atarilynx": "Atari - Lynx",
}


def norm_key(name):
    """Title key: lower-case, (...) and [...] dropped, & -> and, a trailing
    ', the' moved to the front, a leading 'the ' dropped, anything not a-z0-9
    becomes one space. Must match cheat_norm_key() in cheat_store.c."""
    s = name.lower()
    s = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", s)
    s = s.replace("&", " and ")
    s = s.strip()
    m = re.match(r"^(.*?),\s*the(\s*[-:].*)?$", s)
    if m:
        s = "the " + m.group(1) + (m.group(2) or "")
    s = re.sub(r"[^a-z0-9]+", " ", s).strip()
    if s.startswith("the "):
        s = s[4:]
    return s


def count_cheats(text):
    return len(set(re.findall(r"^\s*cheat(\d+)_code\s*=", text, re.M)))


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    total = 0
    for sysname, folder in SYSTEMS.items():
        d = os.path.join(src, folder)
        if not os.path.isdir(d):
            print("skip (missing): " + folder)
            continue
        rows, blob = [], bytearray()
        for fn in sorted(os.listdir(d)):
            if not fn.endswith(".cht") or "\t" in fn or "\n" in fn:
                continue
            with open(os.path.join(d, fn), "rb") as f:
                raw = f.read()
            text = raw.decode("utf-8", "replace")
            n = count_cheats(text)
            if n == 0:
                continue
            z = zlib.compress(raw, 9)
            stem = fn[:-4]
            rows.append((norm_key(stem), stem, len(blob), len(z), len(raw), n))
            blob += z
        rows.sort(key=lambda r: (r[0].encode(), r[1].encode()))
        with open(os.path.join(out, sysname + ".pak"), "wb") as f:
            f.write(blob)
        with open(os.path.join(out, sysname + ".idx"), "w", encoding="utf-8", newline="\n") as f:
            for r in rows:
                f.write("%s\t%s\t%d\t%d\t%d\t%d\n" % r)
        total += len(blob)
        print("%-16s %5d files %8d bytes" % (sysname, len(rows), len(blob)))
    print("total %d bytes" % total)


if __name__ == "__main__":
    main()
