#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Draw the lock screen wallpapers of the collections "nature" and "sky".

Writes <name>.png (1024x768) and <name>.thumb.png (208x156) to
frontend/assets/wallpapers for each entry of WALLS.
Same rules as scripts/gen-wallpapers.py: flat shapes, no gradients, no text or
logos; grey / blue / green / yellow / red; drawn at 2x and reduced; dark enough
for light text. The run fails when the 90th percentile of the luma is above
LUMA_MAX or a file is above its size limit. All random choices use fixed seeds.
The clock (centre, y 190..420) and the status line (top centre) stay calm.

Needs Pillow. Usage: nature_sky.py [name ...]
"""
from __future__ import annotations

import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw

W, H, SS = 1024, 768, 2
TW, TH = 208, 156
LUMA_MAX = 92
FULL_MAX, FULL_GOAL, THUMB_MAX = 25 * 1024, 15 * 1024, 4 * 1024
OUT = Path(__file__).resolve().parents[2] / "frontend" / "assets" / "wallpapers"

GREY = ["#151517", "#1C1C1E", "#252527", "#2F2F32", "#3B3B3F", "#55565A", "#8E8F92", "#C6C6C2"]
BLUE = ["#0E1830", "#132345", "#19305E", "#21417E", "#2F5EC0", "#7C9DE6"]
GREEN = ["#0D2012", "#12301A", "#194224", "#22582F", "#3A8A3F", "#68B85F"]
RED = ["#210C0B", "#351210", "#4C1815", "#6A201C", "#B8302A", "#E0675C"]
YELLOW = ["#2B2408", "#473B0C", "#6B5910", "#E0B400", "#E8D27A"]


class Art:
    """A 2x canvas that is drawn on in screen pixels."""

    def __init__(self, bg: str):
        self.im = Image.new("RGB", (W * SS, H * SS), bg)
        self.d = ImageDraw.Draw(self.im)

    def poly(self, pts, fill):
        self.d.polygon([(x * SS, y * SS) for x, y in pts], fill=fill)

    def disc(self, cx, cy, r, fill, ry=None):
        ry = r if ry is None else ry
        self.d.ellipse([(cx - r) * SS, (cy - ry) * SS, (cx + r) * SS, (cy + ry) * SS], fill=fill)

    def ring(self, cx, cy, r, width, fill):
        self.d.ellipse([(cx - r) * SS, (cy - r) * SS, (cx + r) * SS, (cy + r) * SS],
                       outline=fill, width=int(width * SS))

    def rect(self, x0, y0, x1, y1, fill, rad=0):
        self.d.rounded_rectangle([x0 * SS, y0 * SS, x1 * SS, y1 * SS], radius=rad * SS, fill=fill)

    def path(self, pts, width, fill):
        """A line with round joints and ends."""
        self.d.line([(x * SS, y * SS) for x, y in pts], fill=fill, width=int(width * SS), joint="curve")
        for x, y in pts if width > 40 else (pts[0], pts[-1]):
            self.disc(x, y, width / 2 - 0.25, fill)

    def below(self, edge, fill):
        """Everything below the edge function y = edge(x)."""
        self.poly([(x, edge(x)) for x in range(0, W + 5, 4)] + [(W + 4, H + 4), (0, H + 4)], fill)

    def inside(self, shape, paint):
        """Run paint(art) and keep only what falls inside shape(art, "white")."""
        over = Art("#000000")
        over.im.paste(self.im)
        paint(over)
        mask = Art("#000000")
        shape(mask, "#FFFFFF")
        self.im.paste(over.im, (0, 0), mask.im.convert("L"))


def smooth(pts, closed=False, n=14):
    """A soft curve through the points (Catmull-Rom)."""
    k = len(pts)
    get = (lambda i: pts[i % k]) if closed else (lambda i: pts[max(0, min(k - 1, i))])
    out = []
    for i in range(k if closed else k - 1):
        p0, p1, p2, p3 = get(i - 1), get(i), get(i + 1), get(i + 2)
        for j in range(n):
            t = j / n
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - e) * t * t
                                    + (3 * b - a - 3 * c + e) * t ** 3)
                             for a, b, c, e in zip(p0, p1, p2, p3)))
    if not closed:
        out.append(pts[-1])
    return out


def place(pts, x, y, deg=0.0, k=1.0):
    """Turn, scale and move points."""
    c, n = math.cos(math.radians(deg)) * k, math.sin(math.radians(deg)) * k
    return [(x + px * c - py * n, y + px * n + py * c) for px, py in pts]


def sine(base, amp, period, phase):
    return lambda x: base + amp * math.sin((x + phase) * 2 * math.pi / period)


def spark(a, x, y, r, fill):
    """A four-point star."""
    a.poly([(x, y - r), (x + r * .24, y - r * .24), (x + r, y), (x + r * .24, y + r * .24),
            (x, y + r), (x - r * .24, y + r * .24), (x - r, y), (x - r * .24, y - r * .24)], fill)


def pine(a, x, base, h, fill, wide=0.42):
    a.rect(x - h * .025, base - h * .2, x + h * .025, base, fill)
    for i in range(4):
        top = base - h + i * h * .19
        half = h * wide * (.42 + i * .2) / 2
        a.poly([(x, top), (x + half, top + h * (.27 + i * .015)), (x - half, top + h * (.27 + i * .015))], fill)


def puffs(a, items, fill, floor=None):
    """A cloud bank from discs (x, y, r), filled down to floor."""
    for x, y, r in items:
        a.disc(x, y, r, fill)
        if floor is not None:
            a.rect(x - r, y, x + r, max(y, floor), fill)


# ---- nature -------------------------------------------------------------

def fjord():
    a = Art("#1A2F5A")
    a.poly([(250, 600), (400, 486), (452, 512), (548, 444), (640, 520), (690, 498), (820, 600)], "#23407A")
    a.poly([(548, 444), (581, 471), (562, 484), (546, 472), (530, 490), (516, 467.5)], "#8FA3C8")
    a.poly([(0, 130), (90, 190), (150, 300), (236, 372), (290, 480), (400, 600), (0, 600)], "#16274C")
    a.poly([(0, 130), (90, 190), (150, 300), (120, 420), (170, 600), (0, 600)], "#1E3768")
    a.poly([(0, 330), (70, 400), (120, 500), (250, 600), (0, 600)], "#112042")
    a.poly([(1024, 40), (940, 130), (900, 260), (806, 350), (760, 470), (640, 600), (1024, 600)], "#132345")
    a.poly([(1024, 40), (940, 130), (900, 260), (950, 380), (900, 600), (1024, 600)], "#203B70")
    a.rect(0, 596, W, H, "#0F1B38")
    for x0, x1, y, t in [(420, 690, 612, "#23407A"), (470, 640, 634, "#23407A"), (500, 600, 656, "#23407A"),
                         (60, 300, 640, "#16274C"), (0, 180, 676, "#16274C"), (330, 560, 700, "#16274C"),
                         (720, 990, 690, "#16274C"), (600, 760, 736, "#16274C"), (120, 330, 736, "#16274C")]:
        a.rect(x0, y, x1, y + 9, t, 4.5)
    a.poly([(720, 604), (752, 584), (900, 572), (1024, 566), (1024, 604)], GREEN[2])
    a.rect(806, 536, 866, 580, RED[4])
    a.poly([(796, 540), (836, 506), (876, 540)], GREY[2])
    a.rect(828, 550, 844, 566, YELLOW[3])
    a.rect(812, 618, 860, 626, RED[3], 4)
    a.rect(822, 638, 850, 645, RED[3], 3.5)
    for x, h in ((900, 74), (930, 96), (966, 70)):
        pine(a, x, 578, h, GREEN[0], .5)
    return a.im


def pines():
    a = Art("#33463C")
    rnd = random.Random(4)
    for base, tone, step, h0, h1 in [(560, "#2B3D34", 38, 90, 150), (640, "#20312A", 58, 130, 210)]:
        x = -10
        while x < W + 30:
            edge = abs(x - 512) / 512
            pine(a, x, base, rnd.uniform(h0, h1) * (.7 + .9 * edge), tone, .5)
            x += step * rnd.uniform(.8, 1.2)
        a.rect(0, base - 26, W, H, tone)
    for x, base, h in [(60, 794, 674), (188, 776, 406), (964, 794, 584), (846, 772, 340), (290, 790, 210), (742, 790, 190)]:
        pine(a, x, base, h, "#111C17", .52)
    a.below(sine(722, 10, 900, 200), "#111C17")
    a.rect(0, 700, 120, H, "#111C17")
    a.rect(900, 700, W, H, "#111C17")
    a.poly([(446, 728), (506, 640), (566, 728)], YELLOW[3])
    a.poly([(506, 640), (566, 728), (600, 716), (532, 640)], "#8A7110")
    a.poly([(492, 728), (506, 672), (520, 728)], YELLOW[1])
    return a.im


def camel(a, x, y, k, fill):
    """A small walking camel, feet at (x, y), facing right."""
    def at(pts):
        return [(x + px * k, y + py * k) for px, py in pts]
    for x0, x1 in ((-15, -19), (-10, -7), (11, 8), (15, 19)):
        a.path(at([(x0, -22), (x1, 0)]), 4 * k, fill)
    a.poly(at(smooth([(-22, -26), (-14, -36), (-1, -50), (10, -36), (20, -32), (18, -20), (-16, -19)], True)), fill)
    a.path(at(smooth([(15, -27), (27, -26), (31, -40), (32, -48)])), 6 * k, fill)
    a.path(at([(32, -49), (41, -47)]), 7 * k, fill)
    a.path(at([(-21, -28), (-25, -16)]), 2.5 * k, fill)


def dunes():
    a = Art("#332B0B")
    a.disc(196, 150, 44, YELLOW[4])
    a.below(sine(500, 20, 1100, 500), "#41370F")
    crest = smooth([(0, 600), (170, 560), (360, 580), (560, 520), (760, 440), (880, 470), (1024, 530)])
    a.poly(crest + [(W, H), (0, H)], "#6F5D14")
    ridge = smooth([(760, 440), (700, 520), (740, 590), (640, 660), (660, 768)])
    a.poly(ridge + [(1024, 768)] + crest[:crest.index((760, 440)) - 1:-1], YELLOW[1])
    for x, y, k in ((150, 566, .9), (222, 566, .9), (292, 573, .9)):
        camel(a, x, y, k, "#1C1705")
    front = smooth([(0, 690), (180, 640), (330, 620), (520, 690), (760, 740), (1024, 720)])
    a.poly(front + [(W, H), (0, H)], "#5A4B10")
    r2 = smooth([(330, 620), (290, 680), (340, 720), (300, 768)])
    a.poly([(0, 768)] + smooth([(0, 690), (180, 640), (330, 620)]) + r2, "#372E0B")
    return a.im


def cactus(a, x, base, h, fill):
    w = h * .15
    a.path([(x, base), (x, base - h + w / 2)], w, fill)
    for side, y0, y1 in ((-1, .42, .74), (1, .32, .6)):
        px = x + side * h * .22
        a.path(smooth([(x, base - h * y0), (px - side * h * .06, base - h * y0), (px, base - h * (y0 + .07)),
                       (px, base - h * y1)]), w * .72, fill)


def mesa():
    a = Art("#3A1412")
    a.poly([(0, 520), (330, 520), (350, 470), (470, 470), (486, 520), (1024, 520), (1024, 600), (0, 600)], "#4A1916")
    a.poly([(640, 610), (720, 550), (744, 430), (770, 422), (780, 360), (970, 360), (982, 410), (1016, 420),
            (1024, 470), (1024, 640), (640, 640)], "#7A2620")
    a.poly([(780, 360), (770, 422), (744, 430), (720, 550), (640, 610), (780, 610), (820, 530), (828, 360)], "#94302A")
    a.poly([(0, 380), (96, 380), (110, 440), (134, 452), (160, 570), (240, 630), (0, 630)], "#64201C")
    a.rect(0, 604, W, H, RED[2])
    a.below(sine(664, 12, 1200, 100), RED[1])
    a.below(sine(724, 9, 900, 620), RED[0])
    cactus(a, 236, 742, 250, GREEN[1])
    cactus(a, 400, 700, 90, GREEN[2])
    cactus(a, 880, 716, 120, GREEN[2])
    a.disc(236, 490, 9, YELLOW[3])
    for x, y, r in [(90, 734, 26), (126, 742, 18), (690, 744, 20)]:
        a.disc(x, y, r, RED[2], r * .7)
    return a.im


def leaf(a, x, y, deg, length, wide, dark, light, vein, ribs=0):
    """A leaf from its stem (x, y) towards deg, two tones either side of the vein."""
    top = smooth([(0, 0), (length * .2, -wide * .42), (length * .5, -wide * .5), (length * .8, -wide * .28), (length, 0)])
    bot = [(px, -py) for px, py in top]
    a.poly(place(top, x, y, deg), light)
    a.poly(place(bot, x, y, deg), dark)
    for i in range(ribs):
        u = length * (.16 + .7 * i / ribs)
        reach = wide * .5 * math.sin(math.pi * min(1, u / length + .08)) * .72
        for sgn in (-1, 1):
            a.path(place([(u, 0), (u + reach * .7, sgn * reach)], x, y, deg), 3, vein)
    a.path(place([(-20, 0), (length * .93, 0)], x, y, deg), 5, vein)


def split_leaf(a, x, y, deg, k, dark, light, vein, bg):
    """A big round leaf with cuts from the edge (bg shows through the cuts)."""
    half = smooth([(0, 0), (-62, -50), (-34, -140), (90, -184), (216, -134), (306, -44), (400, 0)])
    a.poly(place(half, x, y, deg, k), light)
    a.poly(place([(p, -q) for p, q in half], x, y, deg, k), dark)
    for sgn in (-1, 1):
        for u, ang in ((14, 104), (74, 82), (140, 62), (204, 44)):
            cut = [(62, -7), (240, -26), (240, 26), (62, 7)]
            a.poly(place(place(cut, u, 0, sgn * ang), x, y, deg, k), bg)
            cx, cy = place([(62, 0)], u, 0, sgn * ang)[0]
            px, py = place([(cx, cy)], x, y, deg, k)[0]
            a.disc(px, py, 7 * k, bg)
    a.path(place([(-60, 0), (300, 0)], x, y, deg, k), 6 * k, vein)


def jungle():
    bg = "#0C1C12"
    a = Art(bg)
    leaf(a, 1060, 60, 158, 330, 120, GREEN[1], "#153A20", GREEN[0], 3)
    leaf(a, -40, 40, 28, 300, 110, GREEN[1], "#153A20", GREEN[0], 3)
    leaf(a, 420, 830, -118, 300, 110, GREEN[1], "#153A20", GREEN[0], 3)
    leaf(a, 600, 830, -58, 300, 110, GREEN[1], "#153A20", GREEN[0], 3)
    leaf(a, 1060, 262, 166, 240, 104, GREEN[2], GREEN[3], GREEN[1], 4)
    leaf(a, -30, 270, 14, 240, 104, GREEN[2], GREEN[3], GREEN[1], 4)
    split_leaf(a, 110, 700, -38, 1.0, "#256235", "#2E7A41", GREEN[1], bg)
    split_leaf(a, 930, 690, -146, 1.12, "#22582F", "#2A6E3A", GREEN[1], bg)
    leaf(a, 560, 800, -96, 170, 74, GREEN[3], "#2E7A41", GREEN[1], 0)
    leaf(a, 505, 800, -128, 170, 70, GREEN[2], GREEN[3], GREEN[1], 0)
    for deg in range(0, 360, 72):
        a.poly(place(smooth([(0, 0), (24, -20), (52, -14), (58, 8), (30, 18)], True), 556, 640, deg + 10), RED[4])
    a.disc(556, 640, 12, YELLOW[3])
    return a.im


def branch(a, x, y, deg, length, width, depth, fill, rnd):
    x1, y1 = x + length * math.cos(math.radians(deg)), y + length * math.sin(math.radians(deg))
    a.path([(x, y), (x1, y1)], width, fill)
    if depth:
        for turn in (-28, 24):
            branch(a, x1, y1, deg + turn + rnd.uniform(-7, 7), length * rnd.uniform(.7, .85), width * .84,
                   depth - 1, fill, rnd)


def fish(a, x, y, k, body, fin, face=1):
    def pt(p):
        return [(x + px * k * face, y + py * k) for px, py in p]
    a.poly(pt(smooth([(-24, 0), (-50, -22), (-44, 0), (-50, 22)], True)), fin)
    a.poly(pt([(-10, -14), (6, -32), (16, -12)]), fin)
    a.poly(pt(smooth([(-32, 0), (0, -20), (30, -9), (38, 0), (30, 9), (0, 20)], True)), body)
    a.poly(pt([(-2, -20), (8, -19), (6, 19), (-4, 20)]), fin)
    a.disc(x + 23 * k * face, y - 4 * k, 3 * k, GREY[0])


def reef():
    a = Art("#122852")
    a.below(sine(560, 26, 800, 300), "#0F2145")
    rnd = random.Random(11)
    for x, h in ((330, 150), (362, 200), (392, 130), (660, 120), (690, 170)):
        a.path([(x + 9 * math.sin(i * .8 + x), 760 - h * i / 12) for i in range(13)], 15, GREEN[2])
    branch(a, 150, 740, -92, 84, 30, 4, "#8E2A25", rnd)
    branch(a, 900, 750, -86, 96, 32, 4, RED[4], rnd)
    for x, y, r in ((740, 600, 24), (790, 560, 27), (838, 640, 24)):
        a.rect(x - r, y, x + r, H, "#8A7110", r)
        a.disc(x, y + r, r * .56, YELLOW[0], r * .5)
    for x, y, r in ((40, 640, 20), (258, 668, 22), (296, 700, 18)):
        a.rect(x - r, y, x + r, H, BLUE[4], r)
        a.disc(x, y + r, r * .52, BLUE[0], r * .46)
    a.disc(500, 748, 74, BLUE[3], 62)
    for i in range(-3, 4):
        a.path([(500 + i * 9, 746), (500 + i * 19, 706 + abs(i) * 7)], 4, BLUE[1])
    a.below(sine(728, 8, 620, 90), "#0A1328")
    fish(a, 176, 440, 1.0, YELLOW[3], YELLOW[2])
    fish(a, 96, 372, .72, YELLOW[3], YELLOW[2])
    fish(a, 868, 236, .8, "#7C9DE6", BLUE[4], -1)
    fish(a, 600, 560, .7, RED[5], RED[3], -1)
    for x, y, r in ((452, 640, 9), (470, 600, 6), (458, 566, 4), (952, 380, 8), (936, 344, 5)):
        a.ring(x, y, r, 2.5, "#40609F")
    return a.im


def tulip(a, x, base, h, k, petal, inner, lean=0):
    top = (x + lean, base - h)
    a.path(smooth([(x, base), (x + lean * .3, base - h * .5), top]), 9 * k, GREEN[3])
    for side, tone in ((-1, GREEN[2]), (1, GREEN[3])):
        pts = smooth([(0, 0), (side * 30, -70), (side * 62, -170), (side * 26, -110), (side * 6, -30)], True)
        a.poly(place(pts, x, base, 0, k * min(1, h / 250)), tone)
    tx, ty = top
    a.poly(place(smooth([(0, 0), (-30, -14), (-40, -60), (-24, -104), (0, -74), (24, -104), (40, -60), (30, -14)], True),
                 tx, ty, lean * .2, k), inner)
    a.poly(place(smooth([(0, 0), (-30, -12), (-41, -56), (-36, -98), (-8, -62), (6, -20)], True), tx, ty, lean * .2, k), petal)
    a.poly(place(smooth([(0, 0), (30, -12), (41, -56), (36, -98), (8, -62), (-6, -20)], True), tx, ty, lean * .2, k), petal)


def tulips():
    a = Art("#232427")
    for x, h, k in ((90, 330, .7), (210, 250, .62), (340, 200, .6), (470, 150, .56), (590, 160, .56), (706, 210, .6),
                    (830, 270, .66), (950, 350, .7)):
        a.path([(x, 780), (x, 780 - h)], 6, "#2E3033")
        a.poly(place(smooth([(0, 0), (-30, -12), (-41, -56), (-32, -98), (0, -76), (32, -98), (41, -56), (30, -12)], True),
                     x, 780 - h, 0, k), "#323438")
    for x, h, k, p, i, lean in ((60, 300, 1.25, RED[4], RED[3], -10), (178, 190, 1.05, YELLOW[3], "#9A7E10", 8),
                                (296, 130, .95, RED[4], RED[3], -6), (410, 84, .85, "#8E2A25", RED[2], 6),
                                (620, 80, .85, YELLOW[3], "#9A7E10", -6), (728, 140, .95, "#8E2A25", RED[2], 6),
                                (846, 216, 1.1, RED[4], RED[3], -8), (964, 320, 1.25, YELLOW[3], "#9A7E10", 10)):
        tulip(a, x, 790, h, k, p, i, lean)
    a.below(sine(752, 5, 500, 0), GREEN[1])
    return a.im


def river():
    a = Art("#17391F")
    rnd = random.Random(23)
    tones = ["#1B4526", "#1E4B2A", "#214F2C"]
    xs, ys = [-60, 150, 330, 520, 700, 880, 1090], [-60, 120, 270, 430, 580, 700, 830]
    grid = [[(x + rnd.uniform(-34, 34), y + rnd.uniform(-26, 26) + (x - 512) * .10) for x in xs] for y in ys]
    special = {(1, 4): ("#665D16", "#595113"), (5, 1): ("#665D16", "#595113"),
               (4, 4): ("#27592F", "#214E2B"), (2, 5): ("#4F4A12", "#454010")}
    for r in range(6):
        for c in range(6):
            q = [grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]]
            mx, my = sum(p[0] for p in q) / 4, sum(p[1] for p in q) / 4
            q = [(mx + (x - mx) * (1 - 5 / 90), my + (y - my) * (1 - 5 / 70)) for x, y in q]
            if (c, r) not in special:
                a.poly(q, rnd.choice(tones))
                continue
            one, two = special[(c, r)]
            a.poly(q, one)

            def rows(o, q=q, two=two):
                for i in range(1, 8, 2):
                    e = [(q[0][0] + (q[1][0] - q[0][0]) * t / 8, q[0][1] + (q[1][1] - q[0][1]) * t / 8) for t in (i, i + 1)]
                    f = [(q[3][0] + (q[2][0] - q[3][0]) * t / 8, q[3][1] + (q[2][1] - q[3][1]) * t / 8) for t in (i + 1, i)]
                    o.poly(e + f, two)
            a.inside(lambda o, col, q=q: o.poly(q, col), rows)
    flow = smooth([(1060, 90), (900, 150), (860, 290), (930, 420), (840, 540), (640, 540), (500, 620), (330, 590),
                   (200, 650), (190, 800)])
    a.path(flow, 96, "#12301A")
    a.path(flow, 76, "#24488C")
    a.path(flow, 30, "#2B55A4")
    for x, y in ((760, 470), (724, 456), (968, 560), (1000, 590), (944, 600), (420, 500), (386, 520), (90, 560), (60, 590),
                 (800, 90), (764, 70)):
        a.disc(x + 4, y + 5, 17, "#0F2816")
        a.disc(x, y, 17, "#2E7A41")
    a.poly(place(smooth([(-26, 0), (-14, -11), (12, -10), (28, 0), (12, 10), (-14, 11)], True), 584, 566, -24), GREY[7])
    a.poly(place([(-10, -5), (8, -5), (8, 5), (-10, 5)], 584, 566, -24), RED[4])
    return a.im


def birch():
    a = Art("#26282B")
    rnd = random.Random(9)
    for x, w in ((262, 20), (352, 16), (436, 22), (548, 15), (640, 20), (742, 17)):
        a.rect(x, 0, x + w, 700, "#2F3135")
    a.below(sine(640, 10, 900, 100), "#1E2022")
    for x, w, tone in ((176, 40, "#414348"), (836, 44, "#414348"), (40, 78, "#585A5E"), (924, 70, "#585A5E")):
        a.rect(x, 0, x + w, 716, tone)
        a.rect(x + w * .72, 0, x + w, 716, "#3A3C40" if w < 60 else "#4A4C51")
        y = rnd.uniform(10, 50)
        while y < 690:
            ln, left = w * rnd.uniform(.3, .62), rnd.random() < .5
            x0 = x if left else x + w - ln
            a.rect(x0, y, x0 + ln, y + rnd.choice((5, 7, 10)), "#1B1C1E", 2.5)
            y += rnd.uniform(34, 84)
        a.poly([(x - 14, 722), (x, 690), (x + w, 690), (x + w + 14, 722)], tone)
    a.path(smooth([(966, 330), (890, 300), (800, 296)]), 9, "#585A5E")
    a.path(smooth([(80, 200), (170, 160), (232, 164)]), 8, "#585A5E")
    a.below(sine(708, 7, 700, 250), "#151617")
    for i in range(30):                                   # leaves on the ground, a few still falling
        x, y = rnd.uniform(10, 1014), rnd.uniform(722, 760)
        a.poly(place(smooth([(-13, 0), (0, -7), (13, 0), (0, 7)], True), x, y, rnd.uniform(-40, 40)),
               rnd.choice((YELLOW[3], "#9A7E10", YELLOW[2])))
    for x, y, r in ((300, 520, 30), (700, 580, -35), (770, 470, 60), (232, 610, -20), (560, 640, 15)):
        a.poly(place(smooth([(-13, 0), (0, -7), (13, 0), (0, 7)], True), x, y, r), YELLOW[3])
    bx, by = 838, 266                                     # a small red bird on the branch
    a.poly([(bx + 14, by), (bx + 58, by + 22), (bx + 50, by + 32), (bx + 8, by + 18)], RED[3])
    a.disc(bx, by, 27, RED[4], 25)
    a.disc(bx - 16, by - 18, 17, RED[4])
    a.poly([(bx - 31, by - 22), (bx - 46, by - 15), (bx - 30, by - 11)], YELLOW[3])
    a.disc(bx - 20, by - 21, 3, GREY[0])
    a.poly(smooth([(bx - 6, by - 6), (bx + 24, by), (bx + 34, by + 16), (bx + 6, by + 14)], True), RED[3])
    return a.im


def pad(a, x, y, r, notch, tone, light):
    a.disc(x + 7, y + 9, r, "#0A1822")
    a.disc(x, y, r, tone)
    a.d.pieslice([(x - r) * SS, (y - r) * SS, (x + r) * SS, (y + r) * SS], notch + 14, notch + 190, fill=light)
    a.poly([(x, y)] + [(x + r * 1.4 * math.cos(math.radians(notch + t)), y + r * 1.4 * math.sin(math.radians(notch + t)))
                       for t in (-14, 14)], "#0E2130")


def carp(a, x, y, deg, k, body, spot):
    spine = [(0, 0), (40, -7), (84, 4), (130, -6)]

    def at(p):
        return place(p, x, y, deg, k)
    a.poly(at(smooth([(122, -5), (150, -24), (184, -30), (164, -4), (178, 22), (146, 12)], True)), spot)
    for sgn in (-1, 1):
        a.poly(at(smooth([(28, sgn * 14), (44, sgn * 44), (62, sgn * 48), (54, sgn * 14)], True)), spot)
    shape = smooth([(-22, 0), (-8, -17), (30, -25), (80, -12), (132, -8), (132, 0), (82, 18), (30, 19), (-8, 15)], True)
    a.poly(at(shape), body)
    a.inside(lambda o, col: o.poly(at(shape), col),
             lambda o: [o.poly(at(smooth([(px - w, -30), (px + w, -26), (px + w * .8, q), (px - w * .7, q - 6)], True)), spot)
                        for px, w, q in ((4, 13, 10), (52, 17, 6), (100, 12, 14))])
    for sgn in (-1, 1):
        px, py = at([(-12, sgn * 9)])[0]
        a.disc(px, py, 2.6 * k, GREY[0])
    return spine


def koi():
    a = Art("#0E2130")
    for x, y, r in ((512, 660, 120), (512, 660, 84), (840, 330, 92), (840, 330, 60)):
        a.ring(x, y, r, 3, "#17324A")
    for p in ((92, 110, 96, 40, "#1C4A2A", "#22582F"), (214, 214, 44, 150, "#194224", "#1F5029"),
              (944, 86, 74, 120, "#194224", "#1F5029"), (70, 700, 120, -50, "#22582F", "#2C7040"),
              (222, 734, 62, 200, "#194224", "#22582F"), (960, 690, 110, 215, "#22582F", "#2C7040"),
              (836, 744, 52, -60, "#194224", "#1F5029"), (990, 520, 50, 160, "#194224", "#22582F")):
        pad(a, *p)
    carp(a, 392, 596, 24, 1.15, "#C6C6C2", RED[4])
    carp(a, 786, 560, 128, 1.0, "#D8AE12", "#8A7110")
    carp(a, 100, 356, 62, .8, RED[4], "#8E2A25")
    for n, r0, tone in ((8, 50, "#B4524B"), (8, 36, "#D98A84")):
        for i in range(n):
            deg = i * 360 / n + (22 if r0 < 40 else 0)
            a.poly(place(smooth([(0, 0), (r0 * .5, -r0 * .27), (r0, 0), (r0 * .5, r0 * .27)], True), 948, 676, deg), tone)
    a.disc(948, 676, 10, YELLOW[3])
    return a.im


# ---- sky ----------------------------------------------------------------

def crescent():
    a = Art("#2B2408")
    for x, y, r in ((130, 120, 11), (300, 76, 7), (905, 150, 13), (780, 90, 7), (960, 340, 8), (70, 270, 8), (690, 590, 10),
                    (930, 540, 7), (560, 540, 7), (820, 480, 6)):
        spark(a, x, y, r, "#A68A1C")
    a.disc(250, 540, 262, "#332B0A")
    a.disc(250, 540, 192, "#C4A42C")
    a.disc(322, 494, 166, "#332B0A")
    a.rect(-60, 684, 250, 724, YELLOW[1], 20)
    a.rect(640, 676, 1100, 716, "#3A300A", 20)
    a.rect(470, 712, 900, 800, "#3A300A", 20)
    a.rect(-60, 718, 540, 800, YELLOW[1], 22)
    return a.im


def saturn():
    a = Art("#121214")
    rnd = random.Random(31)
    for _ in range(44):
        a.disc(rnd.uniform(10, 1014), rnd.uniform(10, 758), rnd.choice((1.6, 2, 2.6)), GREY[4])
    cx, cy, r, tilt = 740, 610, 190, -18

    def half(rx, k, lo, hi):
        return [(rx * math.cos(math.radians(t)), rx * k * math.sin(math.radians(t))) for t in range(lo, hi + 1, 3)]

    def rings(lo, hi):
        for out, inn, tone in ((372, 318, YELLOW[2]), (308, 276, "#8A7430"), (268, 240, YELLOW[1])):
            a.poly(place(half(out, .24, lo, hi) + half(inn, .24, lo, hi)[::-1], cx, cy, tilt), tone)
    rings(180, 360)
    a.disc(cx, cy, r, "#7A2620")

    def bands(o):
        for y0, y1, tone in ((-200, -120, RED[3]), (-84, -44, "#96322B"), (-10, 34, "#A8392F"), (70, 100, RED[3]), (130, 200, RED[2])):
            o.poly(place([(-220, y0), (220, y0), (220, y1), (-220, y1)], cx, cy, tilt), tone)
    a.inside(lambda o, col: o.disc(cx, cy, r, col), bands)
    rings(0, 180)
    a.disc(196, 600, 34, GREY[5])
    a.inside(lambda o, col: o.disc(196, 600, 34, col), lambda o: o.disc(214, 612, 36, GREY[4]))
    a.disc(300, 700, 12, BLUE[4])
    a.disc(934, 130, 16, YELLOW[3])
    return a.im


def aurora():
    a = Art("#0C1822")
    rnd = random.Random(12)
    for _ in range(40):
        a.disc(rnd.uniform(10, 1014), rnd.uniform(10, 620), rnd.choice((1.5, 2, 2.6)), "#3C5560")

    def curtain(first, last, low, tall, tones):
        """A hanging fold of light: upright bars whose feet follow a curve."""
        step = 32
        for i in range(first, last):
            x = i * step - 4
            foot, h = low(i / 32), max(27, tall(i / 32) * (.88 + .12 * math.sin(i * 1.9)))
            for part, tone in ((1, tones[0]), (.62, tones[1]), (.28, tones[2])):
                a.rect(x, foot - max(27, h * part), x + step - 5, foot, tone, (step - 5) / 2)
    curtain(22, 33, lambda t: 440 - 560 * (t - .68), lambda t: 60 + 560 * (t - .68), ("#112A38", "#15402B", "#1E5A35"))
    curtain(0, 33, lambda t: 330 + 270 * math.sin(t * 2.1), lambda t: 340 * (1 - t) ** 2 + 84,
            ("#163A4C", "#1C5A36", "#3A9A4C"))
    a.poly([(0, 690), (110, 634), (190, 676), (300, 616), (420, 690), (560, 654), (700, 694), (850, 610), (960, 668),
            (1024, 640), (1024, 768), (0, 768)], "#16232C")
    for x, y in ((110, 634), (300, 616), (850, 610)):
        a.poly([(x, y), (x + 38, y + 25), (x + 14, y + 27), (x, y + 19), (x - 16, y + 30), (x - 38, y + 21)], "#6C7E8A")
    a.below(sine(712, 8, 1000, 200), "#0A1218")
    for x, h in ((40, 90), (84, 64), (900, 60), (944, 100), (992, 76)):
        pine(a, x, 740, h, "#0A1218", .5)
    return a.im


def comet():
    a = Art("#142A5C")
    rnd = random.Random(5)
    for _ in range(40):
        a.disc(rnd.uniform(10, 1014), rnd.uniform(10, 758), rnd.choice((1.6, 2.2, 3)), "#35549A")
    for x, y, r in ((120, 150, 12), (890, 130, 14), (950, 660, 12), (520, 716, 9), (90, 420, 8)):
        spark(a, x, y, r, BLUE[5])
    deg = -16
    for off, start, length, wide, tone in ((-46, 60, 560, 20, "#1C3A7C"), (44, 40, 760, 22, "#1C3A7C"), (-24, 30, 960, 30, "#25499A"),
                                           (22, 20, 560, 28, "#25499A"), (0, 0, 690, 34, BLUE[4]), (6, 0, 420, 18, BLUE[5])):
        a.path(place([(start, off), (start + length, off * .9)], 236, 634, deg), wide, tone)
    a.disc(236, 634, 56, YELLOW[3])
    a.disc(226, 640, 38, YELLOW[4])
    return a.im


def clouds():
    a = Art("#21417E")
    puffs(a, [(60, 520, 60), (140, 480, 74), (236, 530, 58), (330, 560, 44), (420, 606, 52), (520, 634, 60), (620, 606, 52), (700, 570, 46), (790, 520, 66), (890, 470, 88),
              (1000, 520, 70)], "#2A4C8C", H)
    puffs(a, [(-10, 600, 76), (100, 610, 60), (200, 600, 74), (310, 640, 60), (420, 660, 50), (520, 640, 62), (630, 650, 58),
              (740, 630, 66), (860, 650, 52), (960, 600, 84)], "#35589A", H)
    a.rect(0, 650, W, H, "#35589A")
    puffs(a, [(30, 720, 66), (150, 740, 60), (260, 760, 54), (380, 740, 56), (480, 770, 50), (600, 750, 58), (720, 730, 66),
              (840, 760, 56), (960, 730, 74)], "#425F98", H)
    a.rect(0, 742, W, H, "#425F98")
    a.poly([(690, 470), (806, 420), (744, 510), (736, 484)], GREY[7])      # paper plane
    a.poly([(690, 470), (806, 420), (736, 484)], "#A9B3C8")
    a.poly([(736, 484), (806, 420), (744, 510)], "#7F8CAA")
    trail = smooth([(668, 486), (600, 520), (530, 510), (500, 470), (450, 470), (400, 520), (300, 520)], n=6)
    for i in range(0, len(trail) - 1, 2):
        a.path([trail[i], trail[i + 1]], 4, "#5C79B4")
    return a.im


def eclipse():
    a = Art("#111113")
    cx, cy = 512, 316
    for r, tone in ((420, "#17160F"), (350, "#211D0C"), (292, YELLOW[0])):
        a.disc(cx, cy, r, tone)
    a.disc(cx, cy, 254, YELLOW[2])
    a.disc(cx + 5, cy + 7, 250, YELLOW[3])
    a.disc(cx - 3, cy - 5, 244, "#0B0B0D")
    for x, y, r in ((90, 640, 9), (930, 90, 9), (70, 110, 6), (960, 560, 7), (210, 710, 5), (800, 700, 6)):
        spark(a, x, y, r, YELLOW[4])
    return a.im


def sunset():
    a = Art("#4C1815")
    a.rect(0, 0, W, 170, "#3E1412")
    a.rect(0, 440, W, 600, "#5C1D19")
    a.disc(512, 596, 168, "#C8382F")
    for x0, x1, y in ((40, 250, 520), (150, 330, 546), (740, 990, 500), (690, 850, 526), (840, 1100, 200), (-60, 150, 236)):
        a.rect(x0, y, x1, y + 18, "#732420", 9)
    a.rect(0, 596, W, H, RED[1])
    for hw, y, tone in ((150, 610, "#C8382F"), (118, 636, "#C8382F"), (140, 662, "#94302A"), (84, 688, "#94302A"), (104, 714, "#732420"),
                        (54, 740, "#732420")):
        a.rect(512 - hw, y, 512 + hw, y + 12, tone, 6)
    for x0, x1, y in ((60, 220, 650), (800, 960, 640), (880, 1060, 700), (-30, 130, 716), (250, 340, 700), (700, 780, 736)):
        a.rect(x0, y, x1, y + 9, RED[2], 4.5)
    bx = 824                                              # sail boat
    a.poly([(bx - 46, 604), (bx + 52, 604), (bx + 34, 626), (bx - 32, 626)], RED[0])
    a.poly([(bx + 2, 596), (bx + 2, 478), (bx + 50, 596)], "#D9C08A")
    a.poly([(bx - 6, 596), (bx - 6, 500), (bx - 40, 596)], "#A88F5C")
    return a.im


def balloon(a, x, y, r, tones, basket):
    def gore(o, k, col):
        """The envelope at k of its width: a disc that runs into straight sides."""
        o.disc(x, y, r * k, col, r)
        o.poly([(x + r * k * px, y + r * py) for px, py in ((-.82, .574), (-.31, 1.3), (.31, 1.3), (.82, .574))], col)
    for sx in (-1, 1):
        a.path([(x + sx * r * .26, y + r * 1.28), (x + sx * r * .13, y + r * 1.62)], max(2, r * .025), GREY[0])
    for k, tone in ((1, tones[0]), (.72, tones[1]), (.3, tones[0])):
        gore(a, k, tone)
    a.rect(x - r * .17, y + r * 1.58, x + r * .17, y + r * 1.86, basket, r * .05)


def balloons():
    a = Art("#3A3D43")
    for x0, x1, y, h in ((-60, 170, 150, 34), (60, 260, 122, 34), (820, 1090, 96, 34), (880, 990, 70, 34)):
        a.rect(x0, y, x1, y + h, "#44474E", h / 2)
    a.poly([(0, 640), (200, 560), (360, 640), (560, 590), (760, 660), (1024, 580), (1024, 768), (0, 768)], "#303338")
    balloon(a, 430, 540, 30, ("#7C9DE6", BLUE[4]), YELLOW[2])
    balloon(a, 142, 392, 92, (YELLOW[3], "#9A7E10"), RED[3])
    balloon(a, 886, 446, 126, (RED[4], "#C6C6C2"), YELLOW[2])
    a.below(sine(712, 16, 760, 120), "#24272B")
    a.below(sine(746, 9, 520, 420), "#1C1E21")
    return a.im


def storm():
    a = Art("#262A33")
    rnd = random.Random(17)
    for r in range(9):
        for c in range(15):
            x, y = c * 74 + (r % 2) * 37 + rnd.uniform(-9, 9), 210 + r * 63 + rnd.uniform(-9, 9)
            ln = rnd.uniform(16, 30)
            a.path([(x, y), (x - ln * .36, y + ln)], 4, "#303846" if 170 < x < 850 and y < 440 else "#3B4F7E")
    for x, y, k in ((146, 170, 1.0), (880, 150, .74)):
        a.poly([(x + px * k, y + py * k) for px, py in ((30, 0), (-46, 190), (6, 190), (-40, 350), (84, 140), (30, 140), (92, 0))],
               YELLOW[3])
    for bank, tone in (([(70, 150, 84), (210, 170, 70), (330, 120, 60), (720, 120, 60), (850, 140, 76), (980, 160, 84)], "#3C404A"),
                       ([(-10, 110, 90), (130, 90, 84), (270, 80, 70), (400, 50, 62), (520, 60, 60), (640, 50, 64), (770, 70, 72),
                         (910, 80, 84), (1030, 110, 80)], "#474C57")):
        for x, y, r in bank:
            a.disc(x, y, r, tone)
            a.rect(x - r, -5, x + r, y, tone)
    a.below(sine(716, 9, 900, 0), "#171A20")
    ux, uy = 716, 640                                     # umbrella on the ground
    a.path([(ux, uy - 10), (ux, uy + 74)], 7, GREY[6])
    a.path(smooth([(ux, uy + 74), (ux + 8, uy + 88), (ux + 22, uy + 84), (ux + 24, uy + 72)]), 7, GREY[6])

    def dome(o, col):
        o.d.pieslice([(ux - 104) * SS, (uy - 100) * SS, (ux + 104) * SS, (uy + 108) * SS], 180, 360, fill=col)
    dome(a, GREEN[4])
    a.inside(dome, lambda o: (o.disc(ux, uy + 4, 62, "#4F9E4C", 104), o.disc(ux, uy + 4, 22, GREEN[4], 104)))
    for x, r in ((-78, 26), (-31, 22), (31, 22), (78, 26)):
        a.disc(ux + x, uy + 8, r, "#262A33", 12)
    a.path([(ux, uy - 100), (ux, uy - 112)], 7, GREY[6])
    return a.im


def rainbow():
    a = Art("#1E2A3C")
    a.rect(620, 120, 860, 160, "#26344A", 20)
    a.rect(740, 92, 960, 132, "#26344A", 20)
    for r, tone in ((430, "#A32D27"), (391, "#C9A20C"), (352, "#3A8A3F"), (313, "#2F5EC0"), (274, "#1E2A3C")):
        a.disc(110, 800, r, tone)
    a.below(sine(640, 34, 1100, 640), "#1C4A2A")
    a.below(sine(690, 26, 820, 100), "#256235")
    a.below(sine(742, 14, 640, 420), "#1C4A2A")
    puffs(a, [(460, 612, 34), (504, 590, 46), (560, 602, 40), (604, 620, 28)], "#8C95A5")
    a.rect(426, 610, 632, 648, "#8C95A5", 19)
    for x, y, f in ((846, 646, 1), (936, 668, -1), (300, 712, 1)):          # sheep
        for lx in (-14, 12):
            a.rect(x + lx - 3, y + 12, x + lx + 3, y + 32, GREY[1], 2)
        for px, py, r in ((-16, 0, 15), (0, -7, 17), (16, 0, 15), (0, 6, 16)):
            a.disc(x + px, y + py, r, GREY[7])
        a.disc(x + f * 31, y - 6, 10, GREY[1], 12)
    return a.im


WALLS = [
    ("fjord", "nature", fjord), ("pines", "nature", pines), ("dunes", "nature", dunes), ("reef", "nature", reef),
    ("birch", "nature", birch), ("jungle", "nature", jungle), ("mesa", "nature", mesa), ("koi", "nature", koi),
    ("tulips", "nature", tulips), ("river", "nature", river),
    ("clouds", "sky", clouds), ("crescent", "sky", crescent), ("aurora", "sky", aurora), ("sunset", "sky", sunset),
    ("saturn", "sky", saturn), ("balloons", "sky", balloons), ("comet", "sky", comet), ("eclipse", "sky", eclipse),
    ("storm", "sky", storm), ("rainbow", "sky", rainbow),
]


def luma_p90(im: Image.Image) -> int:
    hist = im.convert("L").histogram()
    need, acc = sum(hist) * 0.9, 0
    for v, n in enumerate(hist):
        acc += n
        if acc >= need:
            return v
    return 255


def reduce(im: Image.Image, colors: int) -> Image.Image:
    """A small palette that keeps the flat colours and the small accents exact:
    each step takes the colour with the most pixels far from those taken."""
    ranked = sorted(im.getcolors(im.width * im.height), key=lambda e: (-e[0], e[1]))[:6000]
    keep, best = [], [1 << 20] * len(ranked)
    while len(keep) < colors:
        i = max(range(len(ranked)), key=lambda k: ranked[k][0] * best[k])
        if best[i] == 0:
            break
        r, g, b = ranked[i][1]
        keep.append((r, g, b))
        best = [min(d, (c[0] - r) ** 2 + (c[1] - g) ** 2 + (c[2] - b) ** 2) for d, (_, c) in zip(best, ranked)]
    pal = Image.new("P", (1, 1))
    pal.putpalette([v for c in (keep + keep[:1] * 256)[:256] for v in c])
    return im.quantize(palette=pal, dither=Image.NONE)


def store(im: Image.Image, path: Path, limit: int) -> int:
    """Save with a small palette, fewer colours if the file is over its limit."""
    for colors in (64, 48, 40, 32, 26) + ((20, 16) if im.width == TW else ()):
        reduce(im, colors).save(path, optimize=True)
        if path.stat().st_size <= limit:
            break
    return path.stat().st_size


def main() -> None:
    out = OUT
    out.mkdir(parents=True, exist_ok=True)
    only, total, bad = set(sys.argv[1:]), 0, []
    for name, group, draw in WALLS:
        if only and name not in only:
            continue
        full = draw().resize((W, H), Image.BOX)      # no ringing: smaller files
        p90 = luma_p90(full)
        size = store(full, out / f"{name}.png", FULL_GOAL)
        small = store(full.resize((TW, TH), Image.LANCZOS), out / f"{name}.thumb.png", THUMB_MAX)
        total += size + small
        print(f"{group:7s} {name:10s} {size:6d} B  thumb {small:5d} B  p90 {p90}")
        if p90 > LUMA_MAX:
            bad.append(f"{name}: luma p90 {p90} > {LUMA_MAX}")
        if size > FULL_MAX or small > THUMB_MAX:
            bad.append(f"{name}: too large ({size} / {small} B)")
    print(f"total {total / 1024:.0f} KB")
    if bad:
        raise SystemExit("\n".join(bad))


if __name__ == "__main__":
    main()
