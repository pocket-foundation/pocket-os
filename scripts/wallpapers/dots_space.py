#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Ten Console UI wallpapers, the collection "Space": moons, orbits, maps and star pictures."""
import math
import random

import numpy as np

from dotkit import *


def stars(p, seed, n, box=(0, 0, W, H), t=0.35):
    rnd = random.Random(seed)
    for _ in range(n):
        x, y = rnd.uniform(box[0], box[2]), rnd.uniform(box[1], box[3])
        p.dot(x, y, rnd.choice((1.25, 1.5, 2)), t * rnd.uniform(0.4, 1))


def moon(p):
    cx, cy, r = 800, 880, 352
    yy, xx = np.mgrid[0:H, 0:W]
    im = ball(cx, cy, r, (-0.62, -0.6, 0.42), 0.05)
    for x, y, q in ((650, 640, 44), (760, 600, 24), (870, 660, 62), (720, 730, 34), (960, 620, 26), (590, 740, 24), (812, 752, 20)):
        far = np.hypot(xx - x, (yy - y) * 1.15) / q
        im = np.where(far < 1, im * (0.42 + 0.25 * np.clip((xx - x + yy - y) / q, 0, 1)), im)
        im = np.where((far >= 1) & (far < 1.22), np.clip(im * 1.25, 0, 1), im)
    stars(p, 4, 46, (0, 0, W, 520))
    p.half(foot(im, 0.4), 9, 4.25, tmin=0.08)


def orbits(p):
    cx, cy = 1000, 36
    p.half(ball(cx, cy, 62, (-0.4, 0.5, 0.8), 0.4), 9, 4.4, ox=1, oy=0)
    spec = [(118, 250, 5, 0.9), (190, 218, 8, 0.6), (330, 268, 6, 0.95), (640, 187, 11, 0.7), (760, 224, 20, 0.5),
            (905, 236, 13, 1), (1060, 228, 6, 0.7)]
    for i, (r, a, size, t) in enumerate(spec):
        p.path(arc(cx, cy, r, 170, 290, 200), 9 + i, 1.5, 0.3)
        x, y = arc(cx, cy, r, a, a, 1)[0]
        p.hole(x, y, size + 7)
        if i == 4:
            p.half(ball(x, y, 34, (0.6, -0.7, 0.4), 0.12), 8, 4)
        else:
            p.dot(x, y, size, t)


LAND = [  # rough outlines, longitude and latitude
    [(-166, 66), (-156, 71), (-128, 70), (-110, 68), (-95, 69), (-82, 68), (-80, 62), (-94, 60), (-92, 56), (-80, 52), (-78, 61),
     (-66, 59), (-56, 52), (-66, 48), (-64, 45), (-70, 42), (-76, 36), (-81, 30), (-80, 25), (-84, 30), (-96, 28), (-97, 21),
     (-90, 21), (-88, 16), (-83, 14), (-82, 8), (-88, 12), (-96, 15), (-106, 21), (-113, 30), (-118, 34), (-124, 41), (-124, 48),
     (-134, 57), (-150, 60), (-164, 55), (-158, 60)],
    [(-72, 78), (-60, 82), (-30, 83), (-18, 78), (-22, 70), (-42, 60), (-52, 65), (-56, 72)],
    [(-78, 8), (-62, 11), (-50, 2), (-35, -6), (-39, -18), (-48, -27), (-57, -37), (-65, -43), (-68, -54), (-74, -50), (-71, -30),
     (-70, -18), (-81, -6)],
    [(-10, 37), (-9, 43), (-1, 44), (-4, 48), (8, 54), (8, 57), (18, 55), (28, 60), (18, 60), (22, 66), (14, 56), (5, 59), (14, 68),
     (28, 71), (44, 67), (68, 69), (80, 73), (104, 77), (130, 71), (160, 70), (180, 68), (178, 62), (163, 60), (157, 51), (154, 59),
     (140, 58), (136, 54), (140, 48), (129, 40), (128, 35), (122, 39), (118, 38), (122, 30), (114, 22), (107, 20), (108, 11),
     (101, 13), (103, 2), (98, 10), (94, 17), (88, 22), (80, 14), (77, 8), (72, 20), (62, 25), (56, 26), (48, 30), (59, 22),
     (52, 15), (43, 12), (34, 29), (36, 36), (27, 37), (24, 38), (18, 41), (16, 38), (9, 44), (3, 42), (-2, 37)],
    [(-16, 14), (-17, 21), (-9, 32), (10, 37), (20, 31), (33, 31), (43, 11), (51, 12), (41, -3), (40, -15), (34, -22), (27, -34),
     (18, -34), (12, -17), (9, 1), (4, 6), (-8, 4)],
    [(114, -22), (122, -17), (131, -12), (136, -12), (137, -17), (142, -11), (153, -26), (149, -38), (140, -38), (131, -31), (116, -35)],
    [(95, 5), (105, -5), (103, -6), (97, 1)], [(109, 1), (117, 6), (118, 0), (115, -4), (110, -3)], [(106, -6), (115, -8), (106, -8)],
    [(131, -1), (141, -3), (150, -10), (138, -8)], [(44, -16), (50, -15), (47, -25), (44, -24)],
    [(130, 32), (140, 36), (142, 45), (138, 37)], [(-6, 50), (1, 51), (-2, 58), (-6, 58)], [(-24, 64), (-14, 65), (-18, 67)],
    [(120, 18), (126, 7), (122, 11)], [(173, -35), (178, -38), (168, -46), (172, -41)],
]


def atlas(p):
    def at(lon, lat):
        return 512 + lon * 2.94, 430 - lat * 4.55
    im, d = sheet()
    for land in LAND:
        d.polygon([at(*q) for q in land], fill=255)
    a = np.asarray(im)
    for y in range(6, H, 12):
        for x in range(4, W, 12):
            if a[y, x]:
                p.dot(x, y, 3.75, 0.13 if y < 530 and y > 180 else 0.2 if y < 590 and y > 120 else 0.3)
    # one dot-sized journey over the southern sea
    a0, a1 = at(-64, -30), at(134, -27)
    pts = [(a0[0] + (a1[0] - a0[0]) * i / 60, a0[1] + 8 + 128 * math.sin(math.pi * i / 60)) for i in range(61)]
    p.path(pts, 14, 2.5, 0.8)
    p.dot(a1[0], a1[1], 8, 1)
    p.hole(a0[0], a0[1], 15)
    p.dot(a0[0], a0[1], 9, 1, ORANGE)


def galaxy(p):
    rnd = random.Random(21)
    cx, cy, tilt = 560, 634, math.radians(-9)
    for i in range(1500):
        arm = i % 2
        u = rnd.random() ** 0.8
        a = u * 9.2 + arm * math.pi + rnd.gauss(0, 0.16 + 0.1 * u)
        q = 30 + 430 * u + rnd.gauss(0, 10)
        x, y = q * math.cos(a), q * math.sin(a) * 0.27
        x, y = cx + x * math.cos(tilt) - y * math.sin(tilt), cy + x * math.sin(tilt) + y * math.cos(tilt)
        p.dot(round(x / 4) * 4, round(y / 4) * 4, rnd.choice((1.25, 1.75, 1.75, 2.5, 3.25)), (1.05 - 0.75 * u) * rnd.uniform(0.45, 1))
    yy, xx = np.mgrid[0:H, 0:W]
    p.half(np.clip(1.15 - np.hypot((xx - cx) / 84, (yy - cy + (xx - cx) * 0.16) / 40), 0, 1), 8, 4)
    stars(p, 9, 60)


def satellite(p):
    cx, cy, r = 850, -250, 420
    yy, xx = np.mgrid[0:H, 0:W]
    im = ball(cx, cy, r, (-0.55, 0.62, 0.35), 0.06)
    im = im * (0.72 + 0.28 * np.sin(yy / 15 + np.sin(xx / 70) * 1.6))
    p.half(im, 9, 4.25, tmin=0.08)
    o = 1090
    p.path(arc(cx, cy, o, 196, 245, 200), 13, 1.75, 0.35)
    sx, sy = arc(cx, cy, o, 217, 217, 1)[0]
    a = math.radians(37)
    ux, uy = math.cos(a), math.sin(a)
    cells = [(i, j, sx + (i * ux - j * uy) * 10, sy + (i * uy + j * ux) * 10) for i in range(-9, 10) for j in range(-3, 4)]
    for i, j, x, y in cells:
        p.hole(x, y, 7)
    for i, j, x, y in cells:
        if abs(i) <= 1 or (abs(i) >= 3 and abs(j) <= 2) or j == 0:
            p.dot(x, y, 4, 1 if abs(i) <= 1 else 0.5 if (i + j) % 2 else 0.35)
    for k in range(3):
        p.path(arc(sx + uy * 34, sy - ux * 34, 26 + k * 20, 10, 64, 20), 9, 2.5, 0.8 - k * 0.22)
    p.dot(sx, sy, 6.5, 1, ORANGE)


def starwhale(p):
    pts = {"nose": (166, 634), "brow": (212, 562), "back": (350, 546), "hump": (520, 560), "tail": (700, 628), "root": (786, 612),
           "f1": (836, 548), "f2": (912, 600), "belly": (540, 682), "chin": (240, 712), "fin": (452, 752)}
    lines = ["nose brow back hump tail root f1", "root f2", "nose chin belly tail", "chin fin belly"]
    for ln in lines:
        q = [pts[k] for k in ln.split()]
        for a, b in zip(q, q[1:]):
            p.path([a, b], 11, 1.5, 0.45)
    p.path([(190, 654), (250, 664), (320, 650)], 11, 1.5, 0.3)
    size = dict(nose=5, brow=8, back=6, hump=5, tail=7, root=5, f1=9, f2=6, belly=5, chin=7, fin=5)
    for k, (x, y) in pts.items():
        p.hole(x, y, size[k] + 6)
        p.dot(x, y, size[k], 1)
    p.dot(318, 620, 4, 0.8)
    stars(p, 31, 80, t=0.4)


def phases(p):
    yy, xx = np.mgrid[0:H, 0:W]
    for i in range(7):
        cx, cy, r = 128 + i * 128, 620, 49
        dx, dy = (xx - cx) / r, (yy - cy) / r
        k = (i - 3) / 3
        edge = np.sqrt(np.clip(1 - dy * dy, 0, 1))
        cut = (1 - 2 * abs(k)) * edge       # where the shadow starts
        lit = dx > -cut if k < 0 else dx < cut
        inside = np.hypot(dx, dy) < 1
        shape = np.where(inside & (lit if k else True), 1.0, np.where(inside, 0.05, 0))
        p.half(shape, 8, 3.75, tmin=0.1, ox=0, oy=4)
    p.dot(512, 716, 4, 0.8)


def startrails(p):
    rnd = random.Random(5)
    cx, cy = 790, 96
    for i in range(40):
        r = 30 + i * 22
        for _ in range(1 + i // 24):
            a, n = rnd.uniform(0, 360), rnd.uniform(36, 84)
            t = rnd.choice((0.2, 0.3, 0.45, 0.8))
            p.path(arc(cx, cy, r, a, a + n, 90), 9, lambda u, t=t: 1.25 + 1.5 * t + 0.5 * u, lambda u, t=t: t * (0.25 + 0.75 * u))
    im, d = sheet()
    for x in range(-10, W + 40, 56):
        h = rnd.uniform(70, 170) * (1 - 0.55 * math.exp(-((x - 600) / 210) ** 2))
        for k in range(3):
            y = H - h + k * h * 0.26
            d.polygon([(x - h * (0.13 + k * 0.08), y + h * 0.42), (x, y), (x + h * (0.13 + k * 0.08), y + h * 0.42)], fill=110)
        p.poly([(x - h * 0.36, H), (x, H - h - 8), (x + h * 0.36, H)], 0)
    p.half(im, 8, 3.75, tmin=0.1, tmax=0.6)
    p.dot(cx, cy, 5, 1)


def corona(p):
    cx, cy, r = 512, -150, 250
    for i in range(97):
        a = 90 + i * 180 / 96
        side = abs(a - 180) / 90
        reach = (96 if i % 8 == 0 else 62 if i % 4 == 0 else 40 if i % 2 == 0 else 22) * (1 + 1.5 * side)
        n = max(2, int(reach / 11))
        for k in range(n):
            x, y = arc(cx, cy, r + 14 + k * 11, a, a, 1)[0]
            p.dot(x, y, 4.5 - 3 * k / n, 1.0 - 0.75 * k / n)
    p.path(arc(cx, cy, r, 90, 270, 300), 8, 3.5, 1)
    x, y = arc(cx, cy, r + 2, 153, 153, 1)[0]
    p.hole(x, y, 15)
    p.dot(x, y, 11, 1)


def gravity(p):
    bx, bz = 2.5, 3.5              # where the heavy ball lies, in squares

    def at(x, z):
        drop = 1 / (1 + (math.hypot(x - bx, z - bz) / 1.15) ** 2.6)
        return 512 + x * (40 + 2.6 * z), 522 + z * 20 + z * z * 1.3 + 128 * drop, drop

    def put(x, z, main):
        px, py, drop = at(x, z)
        if z > bz + 0.15 and drop > 0.22:     # the near wall of the pit is turned away from us
            return
        p.dot(px, py, 1.25 + 0.11 * z + 0.9 * drop + (0.9 if main else 0), 0.2 + 0.045 * z + 0.5 * drop + (0.15 if main else 0))

    for j in range(11):
        for i in range(-130, 131):
            put(i / 10, j, i % 10 == 0)
    for i in range(-13, 14):
        for j in range(80):
            if j % 8:
                put(i, j / 8, False)
    x, y, _ = at(bx, bz)
    p.hole(x, y - 14, 19)
    p.dot(x, y - 14, 16, 1, ORANGE)


WALLS = [("moon", moon), ("orbits", orbits), ("atlas", atlas), ("galaxy", galaxy), ("satellite", satellite),
         ("starwhale", starwhale), ("phases", phases), ("startrails", startrails), ("corona", corona), ("gravity", gravity)]

if __name__ == "__main__":
    run(WALLS)
