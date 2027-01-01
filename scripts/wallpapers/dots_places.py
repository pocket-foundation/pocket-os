#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Ten Console UI wallpapers, the collection "Places": quiet landscapes at night, in dots."""
import math
import random

import numpy as np

from dotkit import *


def peaks(p):
    im, d = sheet()
    for x, y, w, bright in ((820, 560, 330, 0.55), (560, 604, 260, 0.7), (250, 522, 380, 1.0)):
        ridge = [(x, y), (x + 18, y + 60), (x - 6, y + 120), (x + 34, y + 190), (x + 10, y + 300)]
        d.polygon([(x - w, y + 300)] + [(x - w * 0.52, y + 142), (x - w * 0.44, y + 150)] + ridge, fill=int(70 * bright))
        d.polygon(ridge[::-1] + [(x + w * 0.1, y + 46), (x + w * 0.46, y + 150), (x + w * 0.56, y + 148), (x + w, y + 300)], fill=int(250 * bright))
        d.polygon([(x, y), (x + 18, y + 60), (x - 6, y + 88), (x - 26, y + 62), (x - 44, y + 76)], fill=int(150 * bright))
    p.half(foot(im), 9, 4.25, tmin=0.08)
    p.dot(872, 104, 13, 1, ORANGE)


def skyline(p):
    rnd = random.Random(17)
    blocks = [(0, 62, 250), (62, 118, 420), (118, 190, 590), (190, 274, 548), (274, 344, 640), (344, 414, 604), (414, 512, 668),
              (512, 568, 618), (568, 652, 652), (652, 722, 562), (722, 806, 622), (806, 890, 576), (890, 960, 356), (960, 1024, 170)]
    hot = False
    for n, (x0, x1, y0) in enumerate(blocks):
        shade = 0.05 if n % 2 else 0.085
        p.poly([(x0, y0), (x1, y0), (x1, H), (x0, H)], shade)
        cols = max(2, (x1 - x0 - 8) // 14)
        left = x0 + (x1 - x0 - (cols - 1) * 14) // 2
        for y in range(y0 + 16, H, 16):
            for c in range(cols):
                v = rnd.random()
                here = n == 9 and not hot and y > 600 and c == 2
                hot = hot or here
                p.dot(left + c * 14, y, 3.5, 1 if here else 0.95 if v < 0.16 else 0.5 if v < 0.3 else 0.14, ORANGE if here else CREAM)
        if n in (0, 9, 13):
            for k in range(5):
                p.dot((x0 + x1) // 2, y0 - 8 - k * 10, 1.75, 0.5)


def lighthouse(p):
    lx, ly = 942, 112
    yy, xx = np.mgrid[0:H, 0:W]
    far = np.clip((lx - 24 - xx) / 1010, 0, 1)
    spread = 14 + far * 108
    beam = np.clip(1 - np.abs(yy - ly + far * 26) / spread, 0, 1) ** 0.7 * (1 - far) ** 0.9 * (xx < lx - 26)
    p.half(beam, 10, 4.5, tmin=0.06, tmax=0.95)
    im, d = sheet()
    for y in range(140, 690):
        half = 20 + (y - 140) * 0.05
        band = ((y - 140) // 92) % 2
        for k in range(int(-half), int(half) + 1):
            u = (k + half) / (2 * half)
            im.putpixel((min(W - 1, int(lx + k)), y), int(255 * (1 if not band else 0.22) * (1.0 - 0.75 * u)))
    d.rectangle([lx - 30, 134, lx + 30, 144], fill=200)
    d.polygon([(lx - 22, 84), (lx, 58), (lx + 22, 84)], fill=180)
    p.half(im, 8, 3.75, tmin=0.1, ox=6, oy=4)
    p.dot(lx, ly, 13, 1, ORANGE)
    for j in range(7):
        y = 640 + j * 20
        for i in range(0, W, 14):
            v = 0.5 + 0.5 * math.sin(i / 52 + j * 1.9) * math.cos(i / 131 - j)
            if y > 690 or i < lx - 60 or i > lx + 60:
                p.dot(i + j % 2 * 7, y + 5 * math.sin(i / 40 + j), 1 + 2.4 * v * (0.5 + j / 12), 0.1 + 0.45 * v)


def nightdrive(p):
    hx, hy = 640, 538
    for x in range(4, W, 10):
        p.dot(x, hy - 3 - 15 * max(0, math.sin(x / 88) + 0.6 * math.sin(x / 37)), 1.5, 0.35)
    for k in range(44):
        z = 1.0 + k * 0.24
        y = hy + 232 / z
        for side, t in ((-1, 0.95), (1, 0.95)):
            p.dot(hx + side * 372 / z - 110 / z, y, 1 + 5.5 / z, 0.25 + t * 0.75 / z ** 0.5)
    for k in range(10):
        z0 = 1.04 * 1.3 ** k
        for q in range(5):
            z = z0 * (1 + q * 0.026)
            p.dot(hx - 110 / z, hy + 232 / z, 1 + 4 / z, 0.3 + 0.6 / z ** 0.5)
    rnd = random.Random(2)
    for _ in range(330):
        z = 1 / rnd.uniform(0.06, 1)
        x = rnd.uniform(-5, 5)
        px = hx + (x * 300 - 110) / z
        if abs(x * 300) > 430:
            p.dot(px, hy + 232 / z, 0.9 + 1.5 / z, 0.3)
    z = 2.5
    for dx in (-46, 46):
        x, y = hx + (78 + dx) / z, hy + 232 / z - 14
        p.hole(x, y, 8)
        p.dot(x, y, 5.5, 1, ORANGE)
        p.dot(x, y + 17, 3, 0.35, ORANGE)


def bridge(p):
    left, right, top, deck = 74, 950, 44, 592

    def cable(x):
        return 184 - 136 * (1 - 4 * ((x - left) / (right - left)) * (1 - (x - left) / (right - left)))
    for i in range(1, 27):
        x = left + i * (right - left) / 27
        for y in range(int(cable(x)) + 12, deck, 12):
            p.dot(x, y, 1.5, 0.3)
    p.path([(x, cable(x)) for x in range(left, right + 1, 6)], 9, 3.25, 0.95)
    for x0, s in ((left, -1), (right, 1)):
        p.path([(x0, top + 4), (x0 + s * 120, deck - 300)], 9, 3.25, 0.95)
        for y in range(top, 690, 10):
            for dx in (-10, 0, 10):
                p.dot(x0 + dx, y, 4, (0.9 if dx * s < 0 else 0.4) if y > top else 0.9)
    for x in range(4, W, 10):
        p.dot(x, deck, 3.75, 0.9)
        p.dot(x, deck + 11, 2.5, 0.4)
    rnd = random.Random(6)
    for j in range(6):
        y = 692 + j * 14
        for x in range(6, W, 14):
            near = min(abs(x - left), abs(x - right))
            v = math.exp(-near / 34) if rnd.random() < 0.85 else 0
            p.dot(x, y, 1.5 + 2 * v, 0.14 + 0.6 * v * (1 - j / 8))


def firstsnow(p):
    rnd = random.Random(23)
    for _ in range(210):
        x, y, q = rnd.uniform(0, W), rnd.uniform(0, 690), rnd.random() ** 2.4
        if 120 < x < 905 and 200 < y < 512:
            q *= 0.35
        p.dot(x, y, 1.25 + 4.5 * q, 0.35 + 0.5 * q)
    yy, xx = np.mgrid[0:H, 0:W]
    hill = 690 - 46 * np.exp(-((xx - 730) / 210) ** 2) + 14 * np.sin(xx / 120)
    p.poly([(706, 548), (852, 548), (852, 680), (690, 680)], 0)
    im, d = sheet()
    d.rectangle([706, 600, 838, 672], fill=80)
    d.polygon([(686, 606), (772, 540), (858, 606)], fill=255)
    d.rectangle([800, 536, 818, 572], fill=150)
    p.half(im, 8, 3.75, tmin=0.1)
    p.half(np.where(yy > hill, np.clip(1 - (yy - hill) / 120, 0.1, 1) * (0.72 + 0.28 * np.sin(xx / 120 + 1)), 0), 10, 4.5, tmin=0.08)
    p.poly([(742, 618), (778, 618), (778, 648), (742, 648)], 0)
    for x in (748, 760, 772):
        for y in (624, 636):
            p.dot(x, y, 4.75, 1, ORANGE)
    for k in range(5):
        p.dot(810 + 9 * math.sin(k * 1.2) + k * 4, 526 - k * 13, 3 + k * 0.6, 0.55 - k * 0.07)


def volcano(p):
    yy, xx = np.mgrid[0:H, 0:W]
    smoke = np.zeros((H, W))
    rnd = random.Random(40)
    for k in range(46):
        u = k / 45
        y = 560 - 500 * u ** 0.8
        x = 962 - 20 * math.sin(u * 5) - 560 * max(0, u - 0.55) ** 1.25
        r = 16 + 76 * u
        q = 1 - 0.55 * u
        x, y = x + rnd.uniform(-1, 1) * r * 0.5, y + rnd.uniform(-1, 1) * r * 0.25
        b = ball(x, y, r, (-0.6, 0.4, 0.5), 0.1) * q
        smoke = np.where(b > 0, b, smoke)
    p.half(smoke, 9, 4, tmin=0.06, tmax=0.85)
    cone = np.abs(xx - 960) * 0.62 + 574 + 7 * np.sin(xx / 21.0)
    side = np.clip(0.55 + (960 - xx) / 420 + 0.16 * np.sin((xx - 960) / 14.0 + yy / 60), 0.06, 1)
    p.half(np.where((yy > cone) & (yy > 588), 1, 0) * 0.16 + np.where((yy > cone) & (yy > 588), side * 0.35, 0), 9, 4.25, tmin=0.07, tmax=0.9)
    for a, n in ((-58, 9), (-30, 12), (-8, 10), (22, 10)):
        for k in range(n):
            s = k / 9
            p.dot(960 + math.sin(math.radians(a)) * 120 * s, 584 - math.cos(math.radians(a)) * 130 * s + 96 * s * s, 5 - 3 * s / 1.3, 1, ORANGE)
    for k in range(13):
        p.dot(954 - k * 7 - 5 * math.sin(k), 598 + k * 11, 4, 1 - k * 0.055, ORANGE)


def turbines(p):
    def hill(x):
        return 704 - 60 * math.sin((x + 120) / 300)
    for x in range(4, W, 10):
        for k in range(8):
            y = hill(x) + 4 + k * 12
            p.dot(x, y, 3.5 - k * 0.25, 0.7 - k * 0.08)
    for hx, hy, r, turn, hot in ((928, 168, 146, 22, True), (96, 560, 74, 70, False), (392, 604, 46, 5, False)):
        for y in range(int(hy), int(hill(hx)), 9 if r > 60 else 7):
            p.dot(hx, y, 3.5 if r > 100 else 2.25 if r > 60 else 1.75, 0.6)
        p.path(arc(hx, hy, r, 0, 360, 160), 10, 1.5, 0.3)
        for b in range(3):
            a = turn + b * 120
            n = int(r / 9)
            for k in range(1, n + 1):
                x, y = arc(hx, hy, k * 9, a, a, 1)[0]
                p.dot(x, y, (6 - 4 * k / n) * (0.55 + r / 320), 1)
            for g in range(1, 7):
                x, y = arc(hx, hy, r, a - g * 7, a - g * 7, 1)[0]
                p.dot(x, y, 3.2 - g * 0.3, 0.8 - g * 0.1)
        p.hole(hx, hy, 9 if hot else 5)
        p.dot(hx, hy, 8 if hot else 4, 1)


def fireflies(p):
    rnd = random.Random(77)
    for _ in range(88):
        x, h, lean = rnd.uniform(-10, W + 10), rnd.uniform(40, 190), rnd.uniform(-46, 46)
        if x < 100 or x > 930:
            h *= 1.9
        pts = [(x + lean * u * u, 776 - h * u) for u in (k / 14 for k in range(15))]
        t = rnd.uniform(0.16, 0.5)
        p.path(pts, 8, lambda u: 3.4 - 2.2 * u, lambda u, t=t: t * (0.45 + 0.55 * u))
    for x, y, r in ((70, 330, 6), (150, 566, 8), (300, 628, 5), (470, 560, 7), (640, 640, 9), (800, 556, 5), (958, 420, 8),
                    (900, 640, 6), (966, 150, 5), (420, 130, 4)):
        p.hole(x, y, r * 3.4)
        p.path(arc(x, y, r * 2.9, 0, 345, 40), 8, 1.25, 0.4, YELLOW)
        p.dot(x, y, r, 1, YELLOW)


def tide(p):
    mx, my = 776, 104
    p.half(ball(mx, my, 50, (-0.5, -0.5, 0.75), 0.25), 8, 3.9, ox=0, oy=0)
    for j in range(17):
        v = j / 16
        y = 532 + 232 * v ** 1.45
        step = 9 + 13 * v
        for i in range(int(W / step) + 2):
            x = i * step + (j % 2) * step / 2
            w = 0.5 + 0.5 * math.sin(x / (38 + 90 * v) + j * 1.7 + 1.3 * math.sin(x / 170 + j))
            glow = math.exp(-((x - mx) / (26 + 120 * v)) ** 2) * (1 if (i * 7 + j * 3) % 5 else 0.3)
            if glow > 0.35:
                p.dot(x, y, 1.25 + (1 + 4.5 * v) * glow * (0.5 + 0.5 * w), 0.3 + 0.7 * glow)
            else:
                p.dot(x, y + 5 * v * w, 1.1 + (0.6 + 4.4 * v) * w, 0.2 + 0.7 * w, BLUE)


WALLS = [("peaks", peaks), ("skyline", skyline), ("lighthouse", lighthouse), ("nightdrive", nightdrive), ("bridge", bridge),
         ("firstsnow", firstsnow), ("volcano", volcano), ("turbines", turbines), ("fireflies", fireflies), ("tide", tide)]

if __name__ == "__main__":
    run(WALLS)
