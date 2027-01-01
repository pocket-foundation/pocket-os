#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Pictures drawn in code, in the moulded style of the other tiles, on the same white tile:
frontend/assets/system-icons/playtime.png (Play Time on the games shelf: three rising bars) and
frontend/assets/system-icons/emulation.png (Emulation settings on the games shelf: a chip) and
frontend/assets/system-icons/covers.png (Covers on the games shelf: two boxes) and
frontend/assets/system-icons/whattoplay.png (What to play on the games shelf: three cards in a hand) and
frontend/assets/system-icons/refresh.png (Refresh on the games shelf: two arrows in a circle)."""
import math
import os
from PIL import Image, ImageChops, ImageDraw, ImageFilter

S, N = 4, 256
Z = N * S


def rr(box, rad):
    m = Image.new("L", (Z, Z), 0)
    ImageDraw.Draw(m).rounded_rectangle([int(v * S) for v in box], int(rad * S), fill=255)
    return m


def grad(top, bot, y0, y1):
    g = Image.new("RGB", (1, Z))
    for y in range(Z):
        t = min(1.0, max(0.0, (y / S - y0) / (y1 - y0)))
        g.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bot)))
    return g.resize((Z, Z))


def shape(img, box, rad, top, bot, light, dark, soft):
    """One moulded piece: its gradient, a lit upper left edge, a shaded lower right one."""
    m = rr(box, rad)
    piece = grad(top, bot, box[1], box[3])
    for dx, dy, col, k in ((soft, soft, light, 0.75), (-soft, -soft, dark, 0.55)):
        edge = ImageChops.subtract(m, ImageChops.offset(m, int(dx * S), int(dy * S)))
        edge = edge.filter(ImageFilter.GaussianBlur(soft * S * 0.8)).point(lambda v, k=k: int(v * k))
        piece.paste(Image.new("RGB", (Z, Z), col), (0, 0), edge)
    img.paste(piece, (0, 0), m)


def tile():
    out = Image.new("RGB", (Z, Z), (240, 238, 252))
    shape(out, (2, 2, 254, 254), 54, (250, 249, 255), (226, 222, 246), (255, 255, 255), (196, 190, 226), 5)
    return out


def shadow(out, boxes, rad):
    sh = Image.new("L", (Z, Z), 0)
    for b in boxes:
        sh = ImageChops.lighter(sh, rr((b[0] + 3, b[1] + 7, b[2] + 3, b[3] + 7), rad))
    sh = sh.filter(ImageFilter.GaussianBlur(6 * S)).point(lambda v: int(v * 0.30))
    out.paste(Image.new("RGB", (Z, Z), (90, 60, 150)), (0, 0), sh)


def save(out, name):
    out = out.convert("RGBA")
    out.putalpha(rr((2, 2, 254, 254), 54))
    dst = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../frontend/assets", name)
    out.resize((N, N), Image.LANCZOS).save(dst, optimize=True)
    print(os.path.normpath(dst))


VIOLET = ((150, 84, 246), (112, 36, 214), (198, 150, 255), (82, 20, 170))
YELLOW = ((255, 214, 40), (250, 180, 0), (255, 240, 150), (214, 140, 0))
BARS = (((58, 140, 98, 204), VIOLET), ((108, 98, 148, 204), VIOLET), ((158, 54, 198, 204), YELLOW))
out = tile()
shadow(out, [b for b, _ in BARS], 16)
for b, c in BARS:
    shape(out, b, 16, *c, 4)
save(out, "system-icons/playtime.png")

BODY = (66, 66, 190, 190)   # a chip: gold legs, a violet body, a lit core
LEGS = [q for v in (88, 120, 152) for q in ((v, 42, v + 16, 214), (42, v, 214, v + 16))]
GOLD = ((255, 206, 60), (244, 168, 0), (255, 236, 160), (206, 130, 0))
out = tile()
shadow(out, [BODY] + LEGS, 8)
for b in LEGS:
    shape(out, b, 8, *GOLD, 2)
shape(out, BODY, 26, *VIOLET, 5)
shape(out, (94, 94, 162, 162), 16, (92, 224, 150), (24, 168, 92), (170, 250, 200), (8, 112, 56), 4)
save(out, "system-icons/emulation.png")

out = tile()
BACK, BOX = (84, 40, 204, 196), (48, 62, 168, 218)
shadow(out, [BACK, BOX], 18)
shape(out, BACK, 18, (255, 196, 40), (246, 160, 0), (255, 232, 150), (206, 120, 0), 4)
shape(out, BOX, 18, (255, 255, 255), (236, 236, 248), (255, 255, 255), (190, 194, 216), 4)
shape(out, (60, 74, 156, 170), 12, (60, 190, 250), (20, 120, 240), (160, 220, 255), (6, 70, 180), 3)
shape(out, (122, 86, 142, 106), 10, (255, 226, 90), (255, 200, 0), (255, 240, 160), (220, 150, 0), 1)
shape(out, (72, 128, 112, 170), 14, (70, 206, 120), (30, 160, 80), (150, 240, 180), (10, 110, 50), 2)
shape(out, (100, 140, 150, 170), 14, (50, 180, 100), (20, 140, 70), (130, 230, 160), (10, 100, 50), 2)
shape(out, (60, 184, 130, 196), 6, (190, 196, 218), (178, 184, 208), (206, 210, 228), (160, 166, 192), 1)
save(out, "system-icons/covers.png")

GREEN = ((92, 224, 150), (24, 168, 92), (170, 250, 200), (8, 112, 56))   # a hand of three cards, the front one says play
CARD = (80, 58, 176, 196)
out = tile()
for deg, col in ((22, VIOLET), (-22, GREEN), (0, YELLOW)):
    flat = tile()
    shape(flat, CARD, 18, *col, 4)
    m, sh = rr(CARD, 18), Image.new("L", (Z, Z), 0)
    turn = dict(resample=Image.BICUBIC, center=(128 * S, 214 * S))
    m, flat = m.rotate(deg, **turn), flat.rotate(deg, **turn)
    soft = ImageChops.offset(m, 3 * S, 6 * S).filter(ImageFilter.GaussianBlur(5 * S)).point(lambda v: int(v * 0.28))
    out.paste(Image.new("RGB", (Z, Z), (90, 60, 150)), (0, 0), soft)
    out.paste(flat, (0, 0), m)
play = Image.new("L", (Z, Z), 0)
ImageDraw.Draw(play).polygon([(v[0] * S, v[1] * S) for v in ((112, 103), (112, 151), (152, 127))], fill=255)
play = play.filter(ImageFilter.GaussianBlur(5 * S)).point(lambda v: 255 if v > 118 else 0).filter(ImageFilter.GaussianBlur(S * 0.7))
out.paste(Image.new("RGB", (Z, Z), (255, 252, 240)), (0, 0), play)
save(out, "system-icons/whattoplay.png")


def arrow(start):
    """Part of a ring with a head, clockwise from `start` degrees; its mask."""
    m = Image.new("L", (Z, Z), 0)
    d, c, ro, ri = ImageDraw.Draw(m), 128 * S, 78 * S, 50 * S
    d.pieslice([c - ro, c - ro, c + ro, c + ro], start, start + 112, fill=255)
    d.ellipse([c - ri, c - ri, c + ri, c + ri], fill=0)
    a = math.radians(start + 110)
    at = lambda r, deg: (c + r * S * math.cos(a + math.radians(deg)), c + r * S * math.sin(a + math.radians(deg)))
    d.polygon([at(32, 0), at(96, 0), at(66, 46)], fill=255)
    m = m.filter(ImageFilter.GaussianBlur(4 * S)).point(lambda v: 255 if v > 127 else 0)   # round corners
    return m.filter(ImageFilter.GaussianBlur(S * 0.7))


out = tile()
for start, (top, bot, light, dark) in ((196, VIOLET), (16, GREEN)):
    m = arrow(start)
    soft = ImageChops.offset(m, 3 * S, 7 * S).filter(ImageFilter.GaussianBlur(6 * S)).point(lambda v: int(v * 0.30))
    out.paste(Image.new("RGB", (Z, Z), (90, 60, 150)), (0, 0), soft)
    piece = grad(top, bot, 50, 206)
    for dx, col, k in ((4, light, 0.75), (-4, dark, 0.55)):
        edge = ImageChops.subtract(m, ImageChops.offset(m, dx * S, dx * S)).filter(ImageFilter.GaussianBlur(3 * S)).point(lambda v, k=k: int(v * k))
        piece.paste(Image.new("RGB", (Z, Z), col), (0, 0), edge)
    out.paste(piece, (0, 0), m)
save(out, "system-icons/refresh.png")
