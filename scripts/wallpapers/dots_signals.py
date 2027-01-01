#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Ten Console UI wallpapers, the collection "Signals": waves, sound and the things that send them."""
import math
import random

import numpy as np

from dotkit import *


def swell(p):
    for s in range(13):
        for i in range(74):
            x = 8 + i * 14
            a = x / 1024 * 2 * math.pi * 1.25 + s * 0.115
            amp = 30 + 72 * (0.5 + 0.5 * math.sin(x / 1024 * math.pi * 1.1))
            depth = 0.5 + 0.5 * math.cos(a + 0.4)
            p.dot(x, 642 + math.sin(a) * amp * (1 - s * 0.02) + s * 2, 1 + 3 * depth * (1 - s / 20), 0.14 + 0.86 * depth ** 2 * (1 - s / 16))


def spectrum(p):
    rnd = random.Random(8)
    for i in range(51):
        x = 12 + i * 20
        u = i / 50
        h = 2 + 9 * (0.75 * math.exp(-((u - 0.2) / 0.13) ** 2) + 0.95 * math.exp(-((u - 0.63) / 0.1) ** 2)
                     + 0.35 * math.exp(-((u - 0.9) / 0.07) ** 2)) + rnd.uniform(-0.8, 1.2)
        n = int(clamp(h, 1, 9))
        for k in range(n):
            p.dot(x, 752 - k * 20, 7, 0.16 + 0.8 * (k / 8) ** 1.3)
        top = min(10, n + (1 if i % 3 else 2))
        hot = i == 32
        p.dot(x, 752 - top * 20 + 0, 7 if hot else 3, 1 if hot else 0.55, ORANGE if hot else CREAM)


def ripple(p):
    for y in range(526, H + 12, 12):
        v = (y - 500) / 268
        for x in range(4, W, 12):
            out = 0
            for sx, sy, k in ((300, 628, 1), (742, 690, 1)):
                far = math.hypot(x - sx, (y - sy) * 2.3)
                out += math.cos(far / 15.5) * math.exp(-far / 330) * k
            b = clamp(0.5 + 0.62 * out) ** 1.7
            p.dot(x, y, 1 + 4 * b, (0.1 + 0.9 * b) * smooth(0.05, 0.4, v))


def sonar(p):
    cx, cy = 236, 700
    for i, r in enumerate((60, 120, 180, 330, 480, 630, 780)):
        p.path(arc(cx, cy, r, 0, 360, 240), 9, 1.75, 0.42 if i < 3 else 0.2)
    for k in range(40):
        a = 62 - k * 1.7
        for q in range(12, 790, 14):
            x, y = arc(cx, cy, q, a, a, 1)[0]
            if k == 0:
                p.dot(x, y, 3.5, 1)
            elif q > 30 and (q // 14 + k) % 2 == 0:
                p.dot(x, y, 2.25, 0.55 * (1 - k / 40) ** 2 * (1 - q / 1000))
    p.dot(cx, cy, 7, 1)
    x, y = 560, 590
    p.hole(x, y, 24)
    p.dot(x, y, 9, 1, ORANGE)
    p.path(arc(x, y, 20, 0, 350, 40), 9, 1.75, 1, ORANGE)
    p.dot(372, 742, 6, 0.6)


def tremor(p):
    rnd = random.Random(14)
    pts, x = [], -6.0
    while x < 812:
        e = 2 + 118 * math.exp(-((x - 560) / 58) ** 2) + 46 * math.exp(-((x - 690) / 70) ** 2) + 12 * math.exp(-((x - 250) / 40) ** 2)
        pts.append((x, 632 + (-1) ** len(pts) * e * rnd.uniform(0.55, 1)))
        x += 11
    p.path(pts, 9, 2.75, lambda u: 0.45 + 0.55 * u)
    for x in range(16, W, 24):
        p.dot(x, 632, 1.25, 0.25)
    p.hole(816, 632, 14)
    p.dot(816, 632, 10, 1, ORANGE)


def vinyl(p):
    cx, cy = 330, 880
    for i in range(20):
        r = 124 + i * 11
        for x, y, u in walk(arc(cx, cy, r, -90, 90, 300), 9):
            a = math.radians(-90 + 180 * u)
            sheen = max(0, math.cos((a + 0.62) * 2.0)) ** 14 + 0.8 * max(0, math.cos((a - 0.8) * 2.0)) ** 20
            p.dot(x, y, 2 + 1.5 * sheen, 0.13 + 0.85 * sheen if i % 6 else 0.07)
    p.half(ball(cx, cy, 112, (0, -0.3, 1), 0.5) * 0.9, 11, 4.5, tmin=0.2)
    arm = [(862, 560), (826, 660), (700, 708), (560, 716)]
    for a, b in zip(arm, arm[1:]):
        p.path([a, b], 13, 9, 0)
        p.path([a, b], 13, 4.25, 0.95)
    p.hole(862, 560, 34)
    p.half(ball(862, 560, 34, (-0.5, -0.6, 0.6), 0.2), 9, 4)
    p.hole(546, 717, 15)
    p.dot(546, 717, 10, 1, ORANGE)


def faders(p):
    pos = (0.3, 0.52, 0.78, 0.66, 0.9, 0.44, 0.6, 0.24, 0.36, 0.7, 0.86, 0.5)
    for i, v in enumerate(pos):
        x, y = 72 + i * 80, 738 - v * 190
        hot = i == 4
        for k in range(20):
            yy = 738 - k * 10
            p.dot(x, yy, 2.5, 0.75 if yy > y else 0.22)
        for k in range(5):
            for q in (-24, 24):
                if k % 2 == 0:
                    p.dot(x + q, 738 - k * 47, 1.5, 0.35)
        for dx in (-16, 0, 16):
            p.hole(x + dx, y, 12)
        for dx in (-16, 0, 16):
            p.dot(x + dx, y, 8, 1, ORANGE if hot else CREAM)


def meters(p):
    for n, (x0, at) in enumerate(((78, 14), (532, -22))):
        x1 = x0 + 414
        p.d.rounded_rectangle([x0 * SS, 538 * SS, x1 * SS, 752 * SS], 26 * SS, fill=mix(BG, CREAM, 0.07))
        cx, cy = (x0 + x1) / 2, 800
        for i in range(-22, 23):
            a = i * 2
            hot = a > 24
            for k in range(3 if i % 4 == 0 else 1):
                x, y = arc(cx, cy, 206 + k * 11, a, a, 1)[0]
                p.dot(x, y, 3.25 if i % 4 == 0 or hot else 2.25, 1 if hot else 0.6 if i % 4 == 0 else 0.35)
        for k in range(14):
            x, y = arc(cx, cy, 66 + k * 10, at, at, 1)[0]
            p.dot(x, y, 3.5, 1)
        for k in range(1, 5):
            for q in range(4, 14):
                x, y = arc(cx, cy, 66 + q * 10, at - k * 2.6, at - k * 2.6, 1)[0]
                p.dot(x, y, 2.25, 0.32 - k * 0.06)


def tincan(p):
    def can(x0, x1, mouth):
        """A tin lying on its side; the open end points away from the string."""
        cy, r = 622, 62
        yy, xx = np.mgrid[0:H, 0:W]
        v = (yy - cy) / r
        bulge = 17 * np.sqrt(np.clip(1 - v * v, 0, 1))
        back, front = (x0, x1) if mouth < 0 else (x1, x0)
        u = xx - bulge * (-mouth)
        body = (np.abs(v) < 1) & (u > x0) & (u < x1)
        lit = 0.2 + 0.8 * np.exp(-((v + 0.45) / 0.34) ** 2)
        rib = np.where((((u - x0) // 9).astype(int) % 4) == 2, 0.35, 1)
        im = np.where(body, lit * rib, 0)
        hole = np.hypot((xx - back) / 20, v * 1.0)
        im = np.where(hole < 1, 0.0, im)
        p.half(im, 8, 3.75, tmin=0.14)
        p.path(arc(back, cy, 20, 0, 360, 60, r), 7, 2.75, 1)
    can(56, 172, -1)
    can(852, 968, 1)
    pts = []
    for i in range(201):
        u = i / 200
        sag = 4 * u * (1 - u) * 84
        wave = 26 * math.sin(u * 92) * math.exp(-((u - 0.42) / 0.075) ** 2)
        pts.append((196 + u * 632, 622 + sag + wave))
    p.path(pts, 9, 2.25, 0.7)


def scope(p):
    for i in range(1500):
        a = i / 1500 * 2 * math.pi
        x, y = 512 + 486 * math.sin(3 * a + 0.5), 384 + 358 * math.sin(4 * a)
        if i % 2 == 0:
            p.dot(x, y, 2.5, 0.3 + 0.7 * (0.5 + 0.5 * math.sin(a - 0.9)) ** 2)
    a = 0.9 + math.pi / 2 + 0.105
    x, y = 512 + 486 * math.sin(3 * a + 0.5), 384 + 358 * math.sin(4 * a)
    p.hole(x, y, 14)
    p.dot(x, y, 10, 1, ORANGE)


WALLS = [("swell", swell), ("spectrum", spectrum), ("ripple", ripple), ("sonar", sonar), ("tremor", tremor),
         ("vinyl", vinyl), ("faders", faders), ("meters", meters), ("tincan", tincan), ("scope", scope)]

if __name__ == "__main__":
    run(WALLS)
