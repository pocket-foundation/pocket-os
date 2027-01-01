#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Ten Console UI wallpapers, the collection "Dot life": small creatures and things with a sense of humour."""
import math
import random

import numpy as np

from dotkit import *


def wire(p):
    def sag(x, y0, k):
        return y0 + k * (1 - ((x - 512) / 540) ** 2)
    for y0, k in ((160, 14), (52, 10)):
        p.path([(x, sag(x, y0, k)) for x in range(-4, W + 8, 8)], 9, 1.75, 0.5)

    def bird(x, f, c=CREAM, t=0.95):
        y = sag(x, 160, 14)
        im, d = sheet()
        d.polygon([(x - f * 4, y - 30), (x - f * 40, y + 20), (x - f * 27, y + 24), (x + f * 10, y - 8)], fill=120)
        d.ellipse([x - 24, y - 60, x + 24, y - 5], fill=255)
        d.ellipse([x + f * 11 - 18, y - 84, x + f * 11 + 18, y - 48], fill=255)
        d.polygon([(x + f * 24, y - 73), (x + f * 42, y - 64), (x + f * 24, y - 60)], fill=255)
        d.polygon([(x - f * 20, y - 44), (x + f * 4, y - 38), (x - f * 18, y - 14)], fill=110)
        p.half(im, 6, 3, c, tmin=0.2, tmax=t, ox=int(x) % 6, oy=1, floor=0.3)
        p.hole(x + f * 16, y - 68, 3)
    for x, f, t in ((116, 1, 0.95), (194, 1, 0.75), (272, -1, 0.95), (350, 1, 0.85), (428, 1, 0.95)):
        bird(x, f, CREAM, t)
    bird(842, 1, ORANGE, 1)


def one_sheep(p, x, y, f=1, tilt=0.0, legs=True, t=1.0):
    rnd = random.Random(int(x))
    c, s = math.cos(tilt), math.sin(tilt)

    def at(u, v):
        return x + u * c * f - v * s * f, y + u * s + v * c
    if legs:
        for u in (-20, -10, 12, 22):
            for k in range(3):
                q = at(u, 26 + k * 8)
                p.dot(q[0], q[1], 3, 0.5)
    for v in (-22, -11, 0, 11, 22):
        half = 44 * math.sqrt(1 - (v / 31) ** 2)
        n = int(half / 6.5)
        for i in range(-n, n + 1):
            if (i + v // 11) % 2 == 0:
                q = at(i * 6.5, v)
                p.dot(q[0], q[1], 7.5, t * (0.8 + 0.2 * rnd.random()))
    for u, v, r in ((46, -14, 11), (55, -8, 9), (36, -24, 5)):
        q = at(u, v)
        p.hole(q[0], q[1], r + 2)
        p.dot(q[0], q[1], r, 0.34)
    if legs:                        # the one lying down has its eyes shut
        q = at(50, -15)
        p.dot(q[0], q[1], 2, 1)


def sheep(p):
    for x in range(6, W, 12):
        p.dot(x, 742, 2.5, 0.45)
        if x % 5 == 1:
            p.dot(x + 5, 754, 1.5, 0.25)
    one_sheep(p, 108, 692)
    one_sheep(p, 250, 692)
    for x in (474, 530):
        for y in range(664, 740, 9):
            p.dot(x, y, 3.75, 0.7)
    for y in (680, 706):
        for x in range(456, 552, 9):
            p.dot(x, y, 3.25, 0.7)
    p.path([(330 + i * 6, 690 - 128 * math.sin(math.pi * i / 64)) for i in range(64)], 13, 1.75, 0.35)
    p.hole(498, 578, 62)
    one_sheep(p, 498, 580, tilt=-0.12)
    one_sheep(p, 822, 714, f=-1, legs=False, t=0.6)
    for k in range(3):
        p.dot(762 - k * 13, 676 - k * 17, 3 + k * 1.6, 0.8)


def cactus(p):
    im, d = sheet()

    def pad(x0, y0, x1, y1):
        for x in range(x0, x1 + 1):
            u = (x - x0) / (x1 - x0)
            v = int(255 * (0.35 + 0.65 * math.exp(-((u - 0.25) / 0.35) ** 2)) * (0.55 if int(u * 6) % 2 else 1))
            cut = (x1 - x0) / 2 * (1 - math.sqrt(max(0, 1 - (2 * u - 1) ** 2)))
            d.line([(x, y0 + cut), (x, y1)], fill=v)
    pad(868, 530, 930, 744)
    pad(806, 620, 838, 690)
    d.rectangle([822, 662, 872, 690], fill=150)
    pad(958, 560, 988, 656)
    d.rectangle([926, 630, 974, 656], fill=110)
    p.half(im, 8, 3.75, tmin=0.1, floor=0.1)
    for x in range(6, W, 12):
        p.dot(x, 746, 2.25, 0.45)
    for x, r in ((120, 5), (136, 3), (330, 3.5), (610, 4.5), (622, 3)):
        p.dot(x, 738, r, 0.35)
    p.path([(974 + 9 * math.sin(k / 9) * (1 - k / 60), 552 - k * 6.4) for k in range(61)], 9, 1.5, 0.7)
    p.half(ball(974, 126, 31, (-0.5, -0.6, 0.65), 0.35), 8, 4, ORANGE, tmin=0.3, ox=6, oy=3)
    p.dot(974, 166, 3.5, 1, ORANGE)


def octopus(p):
    def curl(x, y, r, a0, turn, way):
        """The tip: a spiral that closes on itself, from (x, y)."""
        cx, cy = arc(x, y, r, a0, a0, 1)[0]
        back = a0 + 180
        return [arc(cx, cy, r * (1 - 0.72 * k / 26), back + way * turn * k / 26, 0, 1)[0] for k in range(27)]
    arms = [
        (36, [(150, 810), (128, 700), (52, 620), (40, 480), (50, 380)], (34, 90, 430, 1), 1),
        (30, [(350, 810), (364, 720), (306, 660), (300, 612)], (34, -90, 430, -1), -1),
        (30, [(560, 810), (530, 720), (580, 660), (590, 618)], (36, 90, 430, 1), 1),
        (28, [(746, 810), (760, 730), (722, 680), (724, 640)], (30, -90, 400, -1), -1),
        (38, [(906, 810), (900, 700), (974, 620), (984, 440), (966, 300), (968, 232)], None, 1),
    ]
    for r0, ctrl, tip, s in arms:
        pts = spline(ctrl)
        if tip:
            pts = pts[:-1] + curl(*pts[-1], *tip)
        way = walk(pts, 2)
        im, d = sheet()
        for x, y, u in way:
            r = r0 * (1 - 0.8 * u)
            d.ellipse([x - r, y - r, x + r, y + r], fill=64)
        for x, y, u in way:
            r = r0 * (1 - 0.8 * u)
            d.ellipse([x - r * 0.5 - r * 0.4, y - r * 0.5 - r * 0.2, x + r * 0.5 - r * 0.4, y + r * 0.5 - r * 0.2], fill=150)
        p.half(im, 7, 3.25, tmin=0.1, tmax=0.85, floor=0.1)
        at = 14.0
        while at < len(way) - 6:
            i = int(at)
            (x, y, u), (x2, y2, _) = way[i], way[i + 1]
            q = math.hypot(x2 - x, y2 - y) or 1
            nx, ny = -(y2 - y) / q * s, (x2 - x) / q * s
            r = r0 * (1 - 0.8 * u)
            p.hole(x + nx * r * 0.62, y + ny * r * 0.62, r * 0.36 + 2)
            p.dot(x + nx * r * 0.62, y + ny * r * 0.62, r * 0.34, 1)
            at += r * 0.46 + 1.5
    p.dot(968, 206, 17, 1, ORANGE)


def spline(c, n=24):
    c = [c[0]] + c + [c[-1]]
    out = []
    for a, b, e, f in zip(c, c[1:], c[2:], c[3:]):
        for i in range(n):
            t = i / n
            out.append(tuple(0.5 * (2 * b[k] + (e[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * e[k] - f[k]) * t * t
                                    + (3 * b[k] - a[k] - 3 * e[k] + f[k]) * t ** 3) for k in (0, 1)))
    return out + [c[-1]]


def seed(p, x, y, a, size=1.0, t=0.9, c=CREAM):
    sx, sy = arc(x, y, 30 * size, a, a, 1)[0]
    p.path([(x, y), (sx, sy)], 6, 1.25, t * 0.6, c)
    p.dot(x, y, 3.25 * size, t, c)
    for k in range(-3, 4):
        ex, ey = arc(sx, sy, 15 * size, a + k * 24, a + k * 24, 1)[0]
        p.dot(ex, ey, 1.75, t, c)
        mx, my = arc(sx, sy, 7.5 * size, a + k * 24, a + k * 24, 1)[0]
        p.dot(mx, my, 1.25, t * 0.5, c)


def dandelion(p):
    cx, cy, rad = 868, 648, 104
    p.path([(cx, cy + 96), (cx + 4, 780)], 8, 3.25, 0.7)
    gold = math.pi * (3 - math.sqrt(5))
    for i in range(150):          # seeds spread evenly over a ball
        z = 1 - 2 * (i + 0.5) / 150
        q = math.sqrt(1 - z * z)
        sx, sy, sz = q * math.cos(i * gold), z, q * math.sin(i * gold)
        flat = math.hypot(sx, sy)
        a = math.degrees(math.atan2(sx, -sy))
        if sz < -0.25 or (-82 < a < -34 and flat > 0.55):
            continue                # the far side, and the bald spot the wind made
        x, y = cx + sx * rad, cy + sy * rad
        lit = 0.25 + 0.75 * flat ** 2
        if flat > 0.5:
            p.path([(cx + sx * 26, cy + sy * 26), (x, y)], 8, 1.25, 0.22)
        for k in range(6):
            ex, ey = arc(x, y, 9, k * 60 + i * 17, 0, 1)[0]
            p.dot(cx + (ex - cx) * 1.04, cy + (ey - cy) * 1.04, 1.5, lit * 0.75)
        p.dot(x, y, 2.25, lit)
    p.half(ball(cx, cy, 19, (-0.5, -0.5, 0.7), 0.3), 7, 3.25, tmin=0.3)
    p.dot(cx - 66, cy - 44, 2, 0.5)
    p.dot(cx - 54, cy - 60, 2, 0.5)
    seed(p, 660, 600, -40)
    seed(p, 560, 690, -58, 0.95, 0.7)
    seed(p, 420, 590, -30, 1.0, 1, ORANGE)
    seed(p, 268, 662, -66, 0.85, 0.6)
    seed(p, 92, 560, -24, 0.85, 0.55)
    seed(p, 60, 250, -50, 0.75, 0.45)
    seed(p, 262, 128, -20, 0.7, 0.4)


def ants(p):
    def one(x, y, a, t=0.95):
        c, s = math.cos(a), math.sin(a)
        for u in (-9, 0, 9):
            for v, w in ((10, 3), (-10, 3)):
                p.dot(x + (u + w * (u / 9)) * c - v * s, y + (u + w * (u / 9)) * s + v * c, 1.25, t * 0.7)
        for u, r in ((-11, 5.5), (0, 3.5), (9, 4.25)):
            p.dot(x + u * c, y + u * s, r, t)
        for v in (-5, 5):
            p.dot(x + 17 * c - v * s, y + 17 * s + v * c, 1.25, t * 0.7)

    def road(x):
        return 646 + 52 * math.sin(x / 150 + 0.6) + 18 * math.sin(x / 61)
    p.path([(x, road(x)) for x in range(-6, W + 8, 6)], 12, 1.25, 0.25)
    xs = [30, 92, 150, 214, 270, 330, 396, 452, 600, 664, 720, 790, 846, 912, 980]
    for x in xs:
        one(x, road(x), math.atan2(road(x + 4) - road(x - 4), 8))
    x = 526
    one(x, road(x), math.atan2(road(x + 4) - road(x - 4), 8))
    p.hole(x + 6, road(x) - 23, 18)
    p.dot(x + 6, road(x) - 23, 16, 1, ORANGE)
    one(884, 112, -2.5)
    p.path([(980, 176), (940, 150), (906, 126)], 12, 1.25, 0.25)


def dominoes(p):
    pips = {1: [(0, 0)], 2: [(-1, -1), (1, 1)], 3: [(-1, -1), (0, 0), (1, 1)], 4: [(-1, -1), (1, -1), (-1, 1), (1, 1)],
            5: [(-1, -1), (1, -1), (0, 0), (-1, 1), (1, 1)], 6: [(-1, -1), (-1, 0), (-1, 1), (1, -1), (1, 0), (1, 1)]}
    spec = [(70, 78, 3, 5), (172, 66, 6, 1), (272, 52, 2, 4), (372, 38, 5, 5), (470, 24, 1, 3), (566, 10, 4, 6), (676, 0, 2, 2), (786, 0, 6, 3), (896, 0, 1, 5)]
    for n, (x, tilt, a, b) in reversed(list(enumerate(spec))):
        t = math.radians(tilt)
        c, s = math.cos(t), math.sin(t)
        px, py = x + 34, 748            # turns on its lower right corner

        def at(u, v):
            return px + u * c - v * s, py + u * s + v * c
        poly = [at(-68, -140), at(0, -140), at(0, 0), at(-68, 0)]
        p.poly([at(-71, -143), at(3, -143), at(3, 3), at(-71, 3)], 0)
        p.poly(poly, 0.13 if n % 2 else 0.17)
        for half, num in ((-105, a), (-35, b)):
            for dx, dy in pips[num]:
                q = at(-34 + dx * 18, half + dy * 20)
                p.dot(q[0], q[1], 6.5, 1)
        for k in range(-5, 6):
            q = at(-34 + k * 5.5, -70)
            p.dot(q[0], q[1], 1.25, 0.5)
    for x in range(6, W, 12):
        p.dot(x, 758, 2, 0.4)


def ladybird(p):
    cx, cy, r = 742, 772, 214
    head = ball(cx - 196, cy - 30, 66, (-0.4, -0.7, 0.5), 0.12)
    p.half(head, 9, 4, tmin=0.12, tmax=0.8)
    im = ball(cx, cy, r, (-0.45, -0.75, 0.5), 0.14)
    yy, xx = np.mgrid[0:H, 0:W]
    spots = np.zeros((H, W), bool)
    for x, y, q in ((650, 648, 34), (760, 610, 30), (742, 716, 38), (862, 676, 34), (610, 738, 24), (906, 760, 26)):
        spots |= np.hypot((xx - x) / 1.05, yy - y) < q
    p.hole(cx, cy, r + 5)
    p.half(np.where(spots, 0, im), 9, 4.5, RED, tmin=0.24)
    for a, b in (((520, 690), (462, 640)), ((556, 678), (522, 612))):
        p.path([a, b], 9, 2, 0.8)
        p.dot(b[0], b[1], 5.5, 1)
    p.dot(516, 716, 6, 1)
    pts = spline([(486, 742), (420, 716), (340, 722), (262, 738), (196, 700), (208, 630), (268, 612), (318, 650), (296, 712),
                  (200, 744), (110, 738), (-10, 752)])
    p.path(pts, 15, 2, 0.45)
    p.im = p.im.transpose(Image.FLIP_LEFT_RIGHT)      # on the left, so it is not the moon's twin


def peas(p):
    a = math.radians(-9)
    c, s = math.cos(a), math.sin(a)
    yy, xx = np.mgrid[0:H, 0:W]
    u = (xx - 500) * c + (yy - 640) * s
    v = -(xx - 500) * s + (yy - 640) * c
    half = 92 * np.clip(1 - (u / 440) ** 2, 0, 1) ** 0.62
    pod = np.where(np.abs(v) < half, 0.3 + 0.5 * np.clip(v / (half + 1), 0, 1), 0)
    for i in range(7):
        q = (i - 3) * 108
        size = 50 - 4.2 * abs(i - 3)
        pod = np.where(np.hypot(u - q, v) < size + 9, 0, pod)
    p.half(pod, 8, 3.5, GREEN, tmin=0.14, tmax=0.95, floor=0.1)
    for i in range(7):
        q = (i - 3) * 108
        size = 50 - 4.2 * abs(i - 3)
        x, y = 500 + q * c, 640 + q * s
        p.half(ball(x, y, size, (-0.5, -0.6, 0.6), 0.2), 8, 3.9, CREAM if i == 4 else GREEN, tmin=0.3, tmax=1.0 if i == 4 else 1.15)
    p.path([(932, 572), (962, 552), (1000, 556)], 8, 4, 0.9, GREEN)
    p.path([(66, 706), (40, 716), (18, 708)], 8, 2, 0.7, GREEN)


def cobweb(p):
    rnd = random.Random(19)
    cx, cy = 1000, 26
    rays = [176 + i * 13.4 for i in range(8)] + [283]
    ends = [700, 560, 500, 520, 590, 720, 850, 700, 640]
    for a, e in zip(rays, ends):
        p.path([(cx, cy), arc(cx, cy, e, a, a, 1)[0]], 10, 1.25, 0.4)
    for k in range(13):
        r = 46 + k * 30 + k * k * 1.1
        for a0, a1, e0, e1 in zip(rays, rays[1:], ends, ends[1:]):
            if r > min(e0, e1):
                continue
            pts = []
            for i in range(13):
                u = i / 12
                pts.append(arc(cx, cy, r * (1 - 0.3 * u * (1 - u)), a0 + (a1 - a0) * u, 0, 1)[0])
            for x, y, u in walk(pts, 11):
                big = rnd.random() < 0.16
                p.dot(x, y, rnd.choice((3, 4, 5)) if big else 1.75, 1 if big else 0.45)
    x = 74
    p.path([(x, -4), (x, 560)], 10, 1.5, 0.5)
    p.dot(x, 582, 15, 1, ORANGE)
    p.dot(x, 606, 8.5, 1, ORANGE)
    for side in (-1, 1):
        for k, (u, v) in enumerate(((34, -26), (40, -8), (38, 14), (28, 34))):
            p.path([(x + side * 13, 584 + k * 5 - 6), (x + side * u, 584 + v - 8), (x + side * (u + 4), 592 + v + 8)], 7, 1.75, 0.9)


WALLS = [("wire", wire), ("sheep", sheep), ("cactus", cactus), ("octopus", octopus), ("dandelion", dandelion), ("ants", ants),
         ("dominoes", dominoes), ("ladybird", ladybird), ("peas", peas), ("cobweb", cobweb)]

if __name__ == "__main__":
    run(WALLS)
