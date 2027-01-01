#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Ten Console UI wallpapers, the collection "Dials": scales, needles and other things that measure."""
import math
import random

from dotkit import *


def tuner(p):
    for i in range(81):
        x = 32 + i * 12
        n = 7 if i % 10 == 0 else 4 if i % 5 == 0 else 2
        for k in range(n):
            p.dot(x, 566 + k * 10, 3.25 if i % 10 == 0 else 2.25, 0.95 if i % 10 == 0 else 0.5 if i % 5 == 0 else 0.3)
    for i in range(61):
        p.dot(32 + i * 16, 716, 2.25 if i % 4 else 4, 0.16 if i % 4 else 0.4)
    for y in range(540, 768, 12):
        p.dot(716, y, 4.75, 1, ORANGE)


def gauge(p):
    cx, cy, r, at = 512, 1072, 530, 21
    for i in range(-26, 27):
        a = math.radians(i * 2)
        lit = i * 2 <= at
        n = 6 if i % 5 == 0 else 3
        for k in range(n):
            q = r - k * 13
            p.dot(cx + q * math.sin(a), cy - q * math.cos(a), 4.5 if i % 5 == 0 else 3,
                  (0.95 if i % 5 == 0 else 0.6) if lit else 0.2)
    p.path(arc(cx, cy, 418, -44, 44), 9, 1.75, 0.3)
    a = math.radians(at)
    for k in range(12):
        q = r - 92 - k * 15 if k else r - 84
        p.dot(cx + q * math.sin(a), cy - q * math.cos(a), 6.5 - k * 0.3, 1, ORANGE)


def dimmer(p):
    cx, cy = 752, 772
    for i in range(33):
        a = -96 + i * 6
        x, y = arc(cx, cy, 226, a, a, 1)[0]
        u = (a + 96) / 132
        p.dot(x, y, 4 + 6 * clamp(u), 0.25 + 0.75 * clamp(u) if u <= 1 else 0.13)
    im = ball(cx, cy, 168, (-0.5, -0.7, 0.35), 0.1) * 0.42
    p.half(im, 10, 4, tmin=0.08, tmax=0.75)
    for k in range(6):
        x, y = arc(cx, cy, 92 + k * 13, 36, 36, 1)[0]
        p.hole(x, y, 10)
        p.dot(x, y, 5, 1)


def bezel(p):
    cx, cy = 512, 384
    for i in range(180):
        x, y = arc(cx, cy, 462, i * 2, i * 2, 1)[0]
        p.dot(x, y, 2.5 if i % 5 else 4, 0.45 if i % 5 else 0.9)
    for i in range(60):
        for k in range(3 if i % 5 == 0 else 1):
            x, y = arc(cx, cy, 500 + k * 24, i * 6, i * 6, 1)[0]
            p.dot(x, y, 8.5 if i % 5 == 0 else 4.5, 0.92 if i % 5 == 0 else 0.4)
    for i in range(72):
        x, y = arc(cx, cy, 596, i * 5, i * 5, 1)[0]
        p.dot(x, y, 3, 0.22)
    x, y = arc(cx, cy, 500, 54, 54, 1)[0]
    p.hole(x, y, 12)
    p.dot(x, y, 11, 1, ORANGE)


def level(p):
    x0, x1, cy, h = 150, 874, 614, 56
    im, d = sheet()
    d.rounded_rectangle([x0 + 16, cy - h + 14, x1 - 16, cy + h - 14], h - 14, fill=90)
    d.ellipse([566, cy - 44, 742, cy + 40], fill=0)
    p.half(im, 11, 4.2, GREEN, tmin=0.3, tmax=1.5, ox=6, oy=3)
    im, d = sheet()
    d.ellipse([586, cy - 30, 722, cy + 24], fill=130)
    d.ellipse([606, cy - 28, 690, cy - 4], fill=255)
    p.half(im, 11, 4.6, ox=6, oy=3)
    out = [(x0 + h, cy - h), (x1 - h, cy - h)] + arc(x1 - h, cy, h, 0, 180) + [(x0 + h, cy + h)] + arc(x0 + h, cy, h, 180, 360)
    p.path(out, 9, 2.25, 0.55)
    for x in (430, 594):
        for y in range(cy - h + 6, cy + h, 11):
            p.hole(x, y, 7)
            p.dot(x, y, 3.25, 1)


def mercury(p):
    cx, by = 74, 676
    for y in range(44, 620, 12):
        for x in (cx - 6, cx + 6):
            p.dot(x, y, 4.25, 0.95 if y > 286 else 0.16, RED if y > 286 else CREAM)
    p.half(ball(cx, by, 56, (-0.5, -0.5, 0.7), 0.35), 12, 5.5, RED, tmin=0.3, ox=cx % 12 + 6, oy=8)
    p.path(arc(cx, by, 70, 16, 344), 10, 2, 0.5)
    p.path([(cx - 20, 606), (cx - 20, 44)] + arc(cx, 44, 20, -90, 90, 20) + [(cx + 20, 606)], 10, 2, 0.5)
    for i in range(46):
        for k in range(4 if i % 10 == 0 else 2 if i % 5 == 0 else 1):
            p.dot(cx + 34 + k * 8, 56 + i * 12, 2.25, 0.85 if i % 10 == 0 else 0.4)


def metronome(p):
    cx, cy, main = 512, 800, 24
    for a in range(-30, 31, 6):
        if a == main:
            continue
        near = clamp(1 - abs(a - main) / 62)
        for k in range(50):
            q = 60 + k * 13
            x, y = arc(cx, cy, q, a, a, 1)[0]
            p.dot(x, y, 1.75 + near, 0.07 + 0.22 * near ** 2)
        x, y = arc(cx, cy, 724, a, a, 1)[0]
        p.dot(x, y, 4 + 5 * near, 0.1 + 0.45 * near ** 2)
    for k in range(44):
        x, y = arc(cx, cy, 60 + k * 15, main, main, 1)[0]
        p.dot(x, y, 4.5, 1)
    x, y = arc(cx, cy, 724, main, main, 1)[0]
    p.dot(x, y, 19, 1, ORANGE)
    p.half(ball(cx, 812, 76, (0, -1, 0.5), 0.2), 10, 4.5, ox=2, oy=8)


def hourglass(p):
    rnd = random.Random(3)
    for j in range(17):
        y = 24 + j * 10
        half = 206 * (1 - (y - 24) / 176) ** 0.8 + 5
        for i in range(-22, 23):
            x = 512 + i * 10
            if abs(x - 512) < half - 7 and y > 74 + 26 * (1 - abs(i) / 16):
                p.dot(x, y, 3.75, 0.55 + 0.45 * rnd.random())
        for sgn in (-1, 1):
            p.dot(512 + sgn * half, y, 2, 0.4)
    for y in range(194, 548, 10):
        p.dot(512, y, 2.75, 0.6)
    for j in range(23):
        y = 544 + j * 10
        half = 226 * clamp((y - 534) / 226) ** 0.5 + 5
        top = 560
        for i in range(-22, 23):
            x = 512 + i * 10
            if abs(i) * 10 < min((y - top) * 1.1, half - 8):
                p.dot(x, y, 3.75, (0.45 + 0.55 * rnd.random()) * (1 - 0.55 * smooth(590, 680, y)))
        for sgn in (-1, 1):
            p.dot(512 + sgn * half, y, 2, 0.4)


def cradle(p):
    r, hang, top = 33, 132, 8
    for x in range(250, 776, 11):
        p.dot(x, top, 3, 0.7)
    for i in range(5):
        x0 = 380 + i * 2 * r
        a = math.radians(0 if i < 4 else -44)
        x, y = x0 + hang * math.sin(-a), top + hang * math.cos(a)
        p.path([(x0, top), (x, y)], 9, 1.5, 0.45)
        p.half(ball(x, y, r - 2, (-0.5, -0.6, 0.65), 0.1), 8, 3.9, tmin=0.14)


def punchtape(p):
    rnd = random.Random(12)
    a = math.radians(-5)
    ca, sa = math.cos(a), math.sin(a)

    def at(u, v):
        return 512 + u * ca - v * sa, 640 + u * sa + v * ca
    p.poly([at(-600, -78), at(600, -78), at(600, 78), at(-600, 78)], 0.13)
    for i in range(-24, 25):
        x, y = at(i * 24, 12)
        p.hole(x, y, 4)
        for k, v in enumerate((-58, -35, -12, 36, 59)):
            if rnd.random() < 0.52:
                x, y = at(i * 24, v)
                p.hole(x, y, 8.5)
                if rnd.random() < 0.3:
                    p.dot(x, y, 8.5, 0.92)


WALLS = [("tuner", tuner), ("gauge", gauge), ("dimmer", dimmer), ("bezel", bezel), ("level", level),
         ("mercury", mercury), ("metronome", metronome), ("hourglass", hourglass), ("cradle", cradle),
         ("punchtape", punchtape)]

if __name__ == "__main__":
    run(WALLS)
