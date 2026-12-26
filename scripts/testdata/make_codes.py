# SPDX-License-Identifier: AGPL-3.0-only
"""Makes the made-up games of scripts/test-gamecode.sh: only headers, nothing of a real game."""
import struct, sys
D = sys.argv[1]


def w(name, data):
    open("%s/%s" % (D, name), "wb").write(bytes(data))


def iso(files, system):
    """a tiny ISO 9660 disc; files: {"DIR/NAME": bytes}, one folder deep"""
    both = lambda n: struct.pack("<I", n) + struct.pack(">I", n)
    def rec(name, lba, size, flags):
        n = name if isinstance(name, bytes) else name.encode()
        r = bytes([0, 0]) + both(lba) + both(size) + bytes(7) + bytes([flags, 0, 0]) + struct.pack("<H", 1) + struct.pack(">H", 1) + bytes([len(n)]) + n
        r += b"\0" * (len(r) % 2)
        return bytes([len(r)]) + r[1:]
    out, at, root, dirs = {}, 24, b"", {}
    for path, data in files.items():
        d, _, n = path.rpartition("/")
        dirs.setdefault(d, []).append((n, at, len(data)))
        out[at] = data
        at += (len(data) + 2047) // 2048
    subs = {}
    for i, d in enumerate(k for k in dirs if k):
        subs[d] = 20 + i
    dot = lambda l: rec(b"\0", l, 2048, 2) + rec(b"\1", 18, 2048, 2)
    root = dot(18) + b"".join(rec(d, l, 2048, 2) for d, l in subs.items()) + b"".join(rec(n + ";1", a, s, 0) for n, a, s in dirs.get("", []))
    out[18] = root
    for d, l in subs.items():
        out[l] = dot(l) + b"".join(rec(n + ";1", a, s, 0) for n, a, s in dirs[d])
    total = max(at, 200)
    pvd = bytearray(2048)
    pvd[0:7] = b"\1CD001\1"; pvd[8:40] = system.ljust(32).encode(); pvd[40:72] = b"MADE_UP".ljust(32)
    pvd[80:88] = both(total); pvd[120:124] = struct.pack("<HH", 1, 256); pvd[124:128] = b"\1\0\0\1"; pvd[128:132] = b"\0\x08\x08\0"
    r = rec(b"\0", 18, 2048, 2); pvd[156:156 + len(r)] = r
    out[16] = pvd; out[17] = b"\xffCD001\1"
    img = bytearray(total * 2048)
    for l, data in out.items():
        img[l * 2048:l * 2048 + len(data)] = data
    return img


def raw(img):
    """2352-byte sectors, as a PlayStation .bin has them"""
    o, bcd = bytearray(), lambda n: n // 10 << 4 | n % 10
    for i in range(len(img) // 2048):
        t = i + 150
        o += b"\0" + b"\xff" * 10 + b"\0" + bytes([bcd(t // 4500), bcd(t // 75 % 60), bcd(t % 75), 2]) + b"\0\0\x08\0" * 2 + img[i * 2048:i * 2048 + 2048] + bytes(280)
    return o


g = bytearray(4096); g[0xAC:0xB0] = b"ZZ9E"; g[0xB0:0xB2] = b"01"; g[0xB2] = 0x96; w("good.gba", g)
g[0xAC:0xB0] = b"\0\0\0\0"; w("none.gba", g)
c = bytearray(32768); c[0x13F:0x143] = b"BZZE"; c[0x143] = 0xC0; c[0x14B] = 0x33; w("good.gbc", c); c[0x14B] = 1; w("none.gb", c)
m = bytearray(4096); m[0x100:0x104] = b"SEGA"; m[0x180:0x18E] = b"GM T-99999 -00"; w("good.md", m); m[0x180:0x18E] = b"\xff" * 14; w("none.md", m)
s = bytearray(65536); s[0x7FB2:0x7FB6] = b"ZZ  "; s[0x7FDA] = 0x33; s[0x7FDC:0x7FE0] = b"\x34\x12\xcb\xed"; w("good.sfc", s); w("old.sfc", bytes(512) + s); s[0x7FDC] = 0; w("none.sfc", s)
key, val = b"DISC_ID\0", b"ZZZZ12345\0\0\0"
sfo = b"\0PSF" + struct.pack("<IIII", 0x101, 36, 44, 1) + struct.pack("<HHIII", 0, 0x204, 10, 12, 0) + key + val
w("good.iso", iso({"PSP_GAME/PARAM.SFO": sfo}, "PSP GAME")); w("cut.iso", iso({"PSP_GAME/PARAM.SFO": sfo[:30]}, "PSP GAME"))
exe = bytearray(4096); exe[0:8] = b"PS-X EXE"; exe[16:20] = struct.pack("<I", 0x80010000); exe[24:28] = struct.pack("<I", 0x80010000); exe[28:32] = struct.pack("<I", 2048)
exe[48:52] = struct.pack("<I", 0x801FFFF0); exe[2048:2056] = struct.pack("<II", 0x08004000, 0)
w("disc.bin", raw(iso({"SYSTEM.CNF": b"BOOT = cdrom:\\SLUS_999.99;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n", "SLUS_999.99": exe}, "PLAYSTATION")))
open(D + "/disc.cue", "w").write('FILE "disc.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')
