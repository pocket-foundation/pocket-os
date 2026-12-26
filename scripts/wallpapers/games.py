#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Draw the "games" lock screen wallpapers: hardware, pixel worlds, table games.

One function per picture returns a 1024x768 RGB image; WALLS is the ordered
table. Running the file writes <name>.png and <name>.thumb.png (208x156) to
frontend/assets/wallpapers, and fails when a picture is too bright or too large.

Everything is invented here: no real console, no logo, no known character or
level. Style rules and the calm areas are those of little_things.py, whose
drawing kit this file uses. Needs Pillow only. Usage: games.py [name ...]
"""
from __future__ import annotations

import math
import random
import sys

from PIL import Image

from little_things import CREAM, CREAM_LO, FULL_MAX, LUMA_MAX, OUT, TH, THUMB_MAX, TW, W, Art, luma_p90, save, tf

BLUE, GREEN, RED, YELLOW = "#2F5EC0", "#3A8A3F", "#B8302A", "#D8AE12"


def sprite(a: Art, rows: list[str], x: float, y: float, px: float, ink: dict[str, str], t=None) -> None:
    """Pixel art: one letter per pixel, '.' is empty. Runs are joined, so no seams show."""
    for j, row in enumerate(rows):
        i = 0
        while i < len(row):
            n = i
            while n < len(row) and row[n] == row[i]:
                n += 1
            if row[i] != ".":
                x0, y0, x1, y1 = x + i * px, y + j * px, x + n * px, y + (j + 1) * px
                a.poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], ink[row[i]], *([t] if t else []))
            i = n


# ---- hardware ------------------------------------------------------------

def gamepad() -> Image.Image:
    """A controller with its cable, on blue."""
    a = Art("#132345")
    a.line("M512 560 C512 500 640 520 720 470 C820 410 900 430 1050 360", 12, "#0B1630")
    body = ("M330 500 C400 476 440 500 512 500 C584 500 624 476 694 500 C770 520 812 640 812 716 "
            "C812 770 760 790 720 750 C690 720 670 690 630 690 L394 690 C354 690 334 720 304 750 "
            "C264 790 212 770 212 716 C212 640 254 520 330 500 Z")
    a.path(body, "#0B1630", tf(8, 14))
    a.box(300, 478, 400, 530, 20, "#33353E")
    a.box(624, 478, 724, 530, 20, "#33353E")
    a.path(body, "#4A4D58")
    with a.clip(body):
        a.path("M200 700 C360 640 664 640 824 700 L824 800 L200 800 Z", "#40434D")
    a.disc(340, 584, 54, "#3A3C45")
    a.box(323, 543, 357, 625, 7, "#1A1B20")
    a.box(299, 567, 381, 601, 7, "#1A1B20")
    a.disc(340, 584, 9, "#33353E")
    a.disc(684, 584, 58, "#3A3C45")
    for x, y, c in ((684, 552, BLUE), (716, 584, RED), (684, 616, YELLOW), (652, 584, GREEN)):
        a.disc(x, y, 17, c)
    a.box(452, 566, 494, 582, 8, "#1A1B20")
    a.box(530, 566, 572, 582, 8, "#1A1B20")
    a.disc(512, 532, 8, RED)
    return a.done()


def arcade() -> Image.Image:
    """Three cabinets in a dark hall, the middle one lit and waiting."""
    a = Art("#14141A")
    a.box(-10, 660, 1034, 780, 0, "#1D1D25")
    for k in range(9):
        a.poly([(k * 150 - 120, 768), (k * 150 - 96, 768), (512 + (k - 4) * 62 + 4, 660), (512 + (k - 4) * 62 - 6, 660)], "#24242E")

    def cabinet(cx, side, front, screen, lit, sc=.9):
        t = tf(cx, 806, 0, sc)
        a.path("M-92 0 L-92 -120 L-104 -150 L-84 -176 L-84 -300 L-96 -314 L-96 -360 L96 -360 L96 -314 L84 -300 L84 -176 "
               "L104 -150 L92 -120 L92 0 Z", side, t)
        a.box(-84, -350, 84, -318, 4, lit, t)
        a.box(-72, -298, 72, -184, 6, "#0A0A0E", t)
        a.box(-62, -290, 62, -192, 4, screen, t)
        a.path("M-84 -172 L84 -172 L98 -148 L-98 -148 Z", front, t)
        a.box(-82, -138, 82, -8, 4, front, t)
        a.box(-30, -110, 30, -36, 4, side, t)
        a.box(-16, -98, -8, -80, 1, lit, t)
        a.box(8, -98, 16, -80, 1, lit, t)
        a.line("M-52 -160 L-52 -178", 5, "#5A5A64", t)
        a.disc(-52, -182, 9, RED, t)
        for x, c in ((14, YELLOW), (36, GREEN), (58, BLUE)):
            a.disc(x, -160, 7, c, t)
        return t
    cabinet(196, "#1C2136", "#232A45", "#18223F", "#2A3A6A")
    cabinet(828, "#2A1616", "#371C1C", "#34191A", "#6A2A26")
    a.path("M400 660 L624 660 L760 768 L264 768 Z", "#2B2A22")
    t = cabinet(512, "#24407E", BLUE, "#1A3A24", "#E0B400")
    ship = ["...w...", "..www..", ".wwwww.", "wwwwwww", "w.w.w.w"]
    sprite(a, ship, -14, -216, 4, {"w": CREAM}, t)
    ufo = [".ggg.", "ggggg", "g.g.g"]
    for i in range(5):
        sprite(a, ufo, -56 + i * 24, -282 + (i % 2) * 6, 3.4, {"g": "#68B85F"}, t)
    a.box(-1.5, -240, 1.5, -224, 0, YELLOW, t)
    return a.done()


def handheld() -> Image.Image:
    """A made-up pocket console with a small landscape on its screen."""
    a = Art("#12301A")
    a.disc(700, 640, 330, "#153A20")
    t = tf(690, 610, -8)
    a.box(-268, -138, 276, 160, 46, "#0B2012", t)
    a.box(-276, -150, 268, 148, 46, "#6E1C18", t)
    a.box(-276, -150, 268, 136, 46, "#9A2A24", t)
    a.box(-150, -122, 142, 108, 16, "#2A2B30", t)
    a.box(-132, -104, 124, 88, 6, "#17305E", t)
    with a.clip("M-132 -104 L124 -104 L124 88 L-132 88 Z", t=t):
        a.disc(70, -54, 20, "#E8D27A", t)
        a.path("M-140 40 L-70 -30 L-10 30 L40 -10 L130 60 L130 100 L-140 100 Z", "#21417E", t)
        a.box(-140, 48, 130, 100, 0, "#22582F", t)
        sprite(a, ["..bbb.", ".bbbbb", ".ccck.", "..rrr.", "..rrr.", "..k.k."], -60, 6, 7, {"b": BLUE, "c": CREAM, "r": YELLOW, "k": "#101014"}, t)
    a.box(-226, -34, -200, 40, 5, "#2A2B30", t)
    a.box(-250, -10, -176, 16, 5, "#2A2B30", t)
    for x, y, c in ((204, -28, BLUE), (230, 0, CREAM), (178, 0, GREEN), (204, 28, YELLOW)):
        a.disc(x, y, 13, c, t)
    a.box(-232, 74, -194, 86, 6, "#6E1C18", t)
    a.box(186, 74, 224, 86, 6, "#6E1C18", t)
    return a.done()


def cartridges() -> Image.Image:
    """A row of game cartridges, one pulled out a little."""
    a = Art("#1C1C1E")
    a.box(-10, 716, 1034, 780, 0, "#2A2A2D")
    a.box(-10, 704, 1034, 718, 0, "#3B3B3F")
    labels = [("#4A4B52", BLUE), ("#6A201C", CREAM_LO), ("#4A4B52", GREEN), ("#5A5B62", RED), ("#21417E", YELLOW),
              ("#4A4B52", CREAM_LO), ("#22582F", RED), ("#5A5B62", BLUE)]
    shapes = ["heart", "star", "gem", "bolt", "key", "gem", "star", "heart"]
    for i, ((shell, lab), kind) in enumerate(zip(labels, shapes)):
        t = tf(78 + i * 124, 704 - (56 if i == 6 else 0))
        a.path("M-54 0 L-54 -150 Q-54 -162 -42 -162 L42 -162 Q54 -162 54 -150 L54 0 Z", shell, t)
        for k in range(4):
            a.box(-34, -153 + k * 7, 34, -150 + k * 7, 0, "#1C1C1E", t)
        a.box(-40, -116, 40, -34, 6, lab, t)
        ink = "#1C1C1E"
        if kind == "heart":
            sprite(a, [".x.x.", "xxxxx", "xxxxx", ".xxx.", "..x.."], -22, -98, 9, {"x": ink}, t)
        elif kind == "star":
            a.poly([(math.sin(k * math.pi / 5) * (28 if k % 2 == 0 else 12), -74 - math.cos(k * math.pi / 5) * (28 if k % 2 == 0 else 12))
                    for k in range(10)], ink, t)
        elif kind == "gem":
            a.path("M-26 -82 L-14 -98 L14 -98 L26 -82 L0 -50 Z", ink, t)
        elif kind == "bolt":
            a.path("M8 -104 L-20 -70 L-2 -70 L-8 -46 L20 -80 L2 -80 Z", ink, t)
        else:
            a.ring(-12, -76, 10, 8, ink, lab, t)
            a.box(-2, -80, 28, -72, 1, ink, t)
            a.box(18, -74, 26, -62, 1, ink, t)
        a.path("M-10 -20 L10 -20 L0 -8 Z", "#1C1C1E", t)
    return a.done()


def joystick() -> Image.Image:
    """An arcade stick and its buttons, close up."""
    a = Art("#210C0B")
    a.path("M-20 560 L1044 520 L1044 788 L-20 788 Z", "#4C1815")
    a.path("M-20 560 L1044 520 L1044 534 L-20 576 Z", "#6A201C")
    a.oval(232, 662, 96, 40, "#351210")
    a.oval(232, 656, 74, 30, "#2A2A2E")
    a.line("M232 652 L206 500", 22, "#8E8F92")
    a.line("M226 652 L200 500", 6, "#B4B5B8")
    a.disc(202, 462, 58, "#8E2822")
    a.disc(202, 462, 54, "#C8372F")
    a.oval(184, 440, 16, 11, "#E0675C")
    for x, y, c, lo in ((632, 612, YELLOW, "#8A6C0A"), (760, 590, BLUE, "#1D3C80"), (890, 584, GREEN, "#235727"),
                        (668, 704, CREAM, "#8C887A"), (800, 684, RED, "#6E1C18"), (932, 676, "#77777C", "#45464A")):
        a.oval(x, y + 12, 50, 26, "#210C0B")
        a.oval(x, y + 4, 44, 23, lo)
        a.oval(x, y - 6, 44, 23, c)
    return a.done()


# ---- pixel worlds --------------------------------------------------------

def lives() -> Image.Image:
    """Three hearts left, one already gone."""
    a = Art("#1A1A1D")
    heart = ["..kkk...kkk..", ".krrrk.krrrk.", "krwwrrkrrrrrk", "krwrrrrrrrrdk", "krrrrrrrrrrdk", "krrrrrrrrrrdk",
             ".krrrrrrrrdk.", "..krrrrrrdk..", "...krrrrdk...", "....krrdk....", ".....kdk.....", "......k......"]
    full = {"k": "#0A0A0C", "r": RED, "w": "#E9B5AE", "d": "#7E211C"}
    gone = {"k": "#0A0A0C", "r": "#2B2B2F", "w": "#3A3A3F", "d": "#232326"}
    for i in range(4):
        sprite(a, heart, 104 + i * 212, 494 - (10 if i == 0 else 0), 13, full if i < 3 else gone)
    return a.done()


def platforms() -> Image.Image:
    """A side-scrolling world at dusk: ledges, coins, a flag on the hill."""
    a = Art("#132345")
    u = 16
    for x, y, n in ((2, 6, 7), (48, 4, 9), (30, 2, 5)):
        a.box(x * u, y * u, (x + n) * u, (y + 1) * u, 0, "#1D3463")
        a.box((x + 1) * u, (y - 1) * u, (x + n - 2) * u, y * u, 0, "#1D3463")
    for x, h in enumerate([3, 4, 5, 6, 6, 5, 4, 3, 3, 4, 5, 7, 8, 8, 7, 5, 4, 3, 3, 4, 6, 7, 7, 6, 5, 4, 3, 3, 4, 5, 5, 4]):
        a.box(x * 32, 664 - h * 16, x * 32 + 32, 700, 0, "#19305E")

    def ground(x0, x1, y):
        a.box(x0 * u, y * u, x1 * u, 780, 0, "#4B3414")
        for x in range(x0, x1):
            for j in range(y + 2, 48, 3):
                if (x * 7 + j) % 5 == 0:
                    a.box(x * u, j * u, (x + 1) * u, (j + 1) * u, 0, "#5C4119")
        a.box(x0 * u, y * u, x1 * u, (y + 1) * u, 0, GREEN)
        for x in range(x0, x1, 2):
            a.box(x * u, (y + 1) * u, (x + 1) * u, (y + 1) * u + 8, 0, GREEN)
    ground(0, 24, 42)
    ground(30, 64, 42)
    ground(46, 64, 36)
    for x0, x1, y in ((8, 14, 34), (33, 40, 35)):
        a.box(x0 * u, y * u, x1 * u, (y + 1) * u, 0, GREEN)
        a.box(x0 * u, (y + 1) * u, x1 * u, (y + 2) * u, 0, "#5C4119")
    coin = [".yy.", "yhyy", "yhyy", "yhyy", ".yy."]
    for x, y in ((9, 31), (11.5, 31), (25, 36), (27.5, 36), (34, 32), (37, 32)):
        sprite(a, coin, x * u, y * u, 7, {"y": YELLOW, "h": "#F0DC8A"})
    a.box(57 * u, 25 * u, 57 * u + 8, 36 * u, 0, CREAM_LO)
    a.poly([(57 * u + 8, 25 * u), (61 * u, 26.5 * u), (57 * u + 8, 28 * u)], RED)
    hero = ["..bbbb..", ".bbbbbb.", ".ccckc..", ".cccccc.", "..rrrr..", ".crrrrc.", "..rrrr..", ".kk..kk."]
    sprite(a, hero, 3 * u, 42 * u - 64, 8, {"b": BLUE, "c": CREAM, "k": "#101014", "r": YELLOW})
    return a.done()


def racer() -> Image.Image:
    """An empty road towards a striped sun."""
    a = Art("#210C0B")
    hz = 556
    a.disc(512, hz - 4, 92, "#B8302A")
    for k in range(6):
        a.box(400, hz - 70 + k * 14, 624, hz - 67 + k * 15, 0, "#210C0B")
    a.path(f"M0 {hz} L0 506 L90 466 L180 520 L260 488 L340 {hz} Z", "#351210")
    a.path(f"M1024 {hz} L1024 486 L930 454 L840 512 L770 482 L690 {hz} Z", "#351210")
    a.box(-10, hz, 1034, 780, 0, "#2B2408")
    ys = [hz + (768 - hz) * (k / 9) ** 1.9 for k in range(10)]
    road = lambda y: 14 + (y - hz) * 1.75
    for k in range(9):
        y0, y1 = ys[k], ys[k + 1] + .5
        if k % 2:
            a.poly([(0, y0), (W, y0), (W, y1), (0, y1)], "#3A300B")
        w0, w1 = road(y0), road(y1)
        a.poly([(512 - w0 * 1.12, y0), (512 + w0 * 1.12, y0), (512 + w1 * 1.12, y1), (512 - w1 * 1.12, y1)], RED if k % 2 else CREAM)
        a.poly([(512 - w0, y0), (512 + w0, y0), (512 + w1, y1), (512 - w1, y1)], "#252527" if k % 2 else "#2B2B2E")
        if k % 2 == 0:
            a.poly([(512 - w0 * .03, y0), (512 + w0 * .03, y0), (512 + w1 * .03, y1), (512 - w1 * .03, y1)], YELLOW)
    car = ["....kkkkkkkk....", "...kggggggggk...", "..kggggggggggk..", ".bbbbbbbbbbbbbb.", "bbbbbbbbbbbbbbbb", "yybbbbbbbbbbbbyy",
           "bbbbbwwwwwwbbbbb", "dddddddddddddddd", ".kkk........kkk.", ".kkk........kkk."]
    sprite(a, car, 632, 620, 10, {"k": "#0C0C0E", "g": "#7C9DE6", "b": BLUE, "y": "#E0675C", "w": CREAM, "d": "#1D3C80"})
    return a.done()


def starship() -> Image.Image:
    """A small ship among rocks, two shots on their way."""
    a = Art("#0E1420")
    rnd = random.Random(5)
    for _ in range(54):
        x, y = rnd.randint(0, 127) * 8, rnd.randint(0, 95) * 8
        a.box(x, y, x + 4, y + 4, 0, rnd.choice(("#3A4660", "#55648A", "#2A3348")))
    ship = ["......w......", "......w......", ".....www.....", ".....wbw.....", "....wwbww....", "....wwbww....", "r..wwwwwww..r",
            "w.wwwdwdwww.w", "wwwwwdwdwwwww", "wwwwddwddwwww", "ww.ddd.ddd.ww", "w...y...y...w", "....y...y...."]
    sprite(a, ship, 168, 560, 11, {"w": "#C6C6C2", "b": BLUE, "d": "#77777C", "r": RED, "y": YELLOW})
    for x, y in ((234, 500), (234, 430)):
        a.box(x, y, x + 11, y + 33, 0, YELLOW)
    rock = ["...ssss....", "..sssssss..", ".sslsssssd.", "sslllsssssd", "ssllssssddd", "ssssssdsssd", ".sssssssddd", ".ssdsssddd.",
            "..sssdddd..", "....ddd...."]
    ink = {"s": "#4C4C51", "l": "#77777C", "d": "#333338"}
    sprite(a, rock, 730, 500, 18, ink)
    sprite(a, rock, 56, 210, 8, ink)
    sprite(a, rock, 560, 608, 7, ink)
    sprite(a, rock, 900, 110, 9, ink)
    ufo = ["....gggg....", "...gcccgg...", "..gggggggg..", "rrrrrrrrrrrr", ".r.y.rr.y.r.", "...d....d..."]
    sprite(a, ufo, 700, 74, 9, {"g": GREEN, "c": "#B6E0B0", "r": "#8E2822", "y": YELLOW, "d": "#55565A"})
    return a.done()


def bricks() -> Image.Image:
    """A brick wall, a ball and a bat."""
    a = Art("#101624")
    tones = ["#8E2822", "#8A6C0A", "#2E7436", "#21417E"]
    gap = {(0, 4), (0, 5), (1, 4), (1, 5), (1, 6), (2, 3), (2, 4), (2, 5), (2, 6), (2, 7), (3, 1), (3, 3), (3, 4), (3, 5), (3, 6), (3, 7), (3, 8), (0, 6)}
    for r in range(4):
        for c in range(11):
            if (r, c) not in gap:
                a.box(c * 93 + 5, r * 38 + 6, c * 93 + 90, r * 38 + 38, 4, tones[r])
    for k in range(7):
        a.disc(700 + k * 26, 590 - k * 34, 4 + k * 1.1, "#2A3348")
    a.disc(700 + 7 * 26, 590 - 7 * 34, 15, CREAM)
    a.box(566, 636, 778, 662, 13, BLUE)
    a.box(566, 636, 606, 662, 13, RED)
    a.box(738, 636, 778, 662, 13, RED)
    a.box(590, 636, 754, 662, 0, BLUE)
    a.box(590, 636, 606, 662, 0, RED)
    a.box(738, 636, 754, 662, 0, RED)
    return a.done()


def dungeon() -> Image.Image:
    """A castle cellar from above: torches, a key, a locked chest."""
    a = Art("#1E1E22")
    u = 64
    rnd = random.Random(9)
    for r in range(12):
        for c in range(16):
            a.box(c * u + 2, r * u + 2, (c + 1) * u - 2, (r + 1) * u - 2, 4, rnd.choice(("#242429", "#27272C", "#222226")))
    walls = [(0, c) for c in range(16)] + [(r, 0) for r in range(12)] + [(r, 15) for r in range(12)] + \
            [(8, 1), (8, 2), (8, 3), (8, 4), (8, 11), (8, 12), (8, 13), (8, 14)]
    for r, c in walls:
        a.box(c * u, r * u, (c + 1) * u, (r + 1) * u, 0, "#2C3A5E")
        a.box(c * u, r * u + 44, (c + 1) * u, (r + 1) * u, 0, "#1B2540")
        a.box(c * u + 30, r * u, c * u + 34, r * u + 20, 0, "#1B2540")
        a.box(c * u, r * u + 20, (c + 1) * u, r * u + 23, 0, "#1B2540")
    flame = ["..y..", ".yy..", ".yyy.", "yyoyy", "yoooy", ".www.", "..w..", "..w.."]
    for x, y in ((178, 508), (818, 508)):
        a.disc(x + 15, y + 22, 54, "#4A3D12")
        sprite(a, flame, x - 2, y - 6, 7, {"y": YELLOW, "o": "#E8D27A", "w": "#6B4A1C"})
    chest = [".mmmmmmmm.", "mnnnnnnnnm", "mnnnnnnnnm", "yyyyyyyyyy", "mnnnyynnnm", "mnnnkknnnm", "mnnnyynnnm", "mmmmmmmmmm"]
    sprite(a, chest, 756, 612, 11, {"m": "#4A2A10", "n": "#7A4A1C", "y": YELLOW, "k": "#101014"})
    key = [".yyy......", "y...y.....", "y...yyyyyy", "y...y..y.y", ".yyy...y.."]
    sprite(a, key, 160, 640, 10, {"y": YELLOW})
    return a.done()


# ---- table ---------------------------------------------------------------

def dice() -> Image.Image:
    """Two dice and three pawns on green felt."""
    a = Art("#12301A")
    a.path("M-20 600 C300 560 720 560 1044 610 L1044 790 L-20 790 Z", "#194224")

    def die(cx, cy, s, top, left, right, tone):
        hi, mid, lo = tone
        t = tf(cx, cy, 0, s)
        a.oval(6, 104, 112, 26, "#0D2012", t)
        a.path("M0 -100 L88 -50 L0 0 L-88 -50 Z", hi, t)
        a.path("M-88 -50 L0 0 L0 100 L-88 50 Z", mid, t)
        a.path("M88 -50 L0 0 L0 100 L88 50 Z", lo, t)
        faces = ((top, (0, -100), (.88, .5), (-.88, .5)), (left, (-88, -50), (.88, .5), (0, 1)), (right, (0, 0), (.88, -.5), (0, 1)))
        spots = {1: [(50, 50)], 2: [(26, 26), (74, 74)], 3: [(24, 24), (50, 50), (76, 76)], 5: [(24, 24), (76, 24), (50, 50), (24, 76), (76, 76)],
                 4: [(26, 26), (74, 26), (26, 74), (74, 74)], 6: [(26, 22), (26, 50), (26, 78), (74, 22), (74, 50), (74, 78)]}
        for n, o, ux, uy in faces:
            for p, q in spots[n]:
                a.poly([(o[0] + (p + 9 * math.cos(k * math.pi / 14)) * ux[0] + (q + 9 * math.sin(k * math.pi / 14)) * uy[0],
                         o[1] + (p + 9 * math.cos(k * math.pi / 14)) * ux[1] + (q + 9 * math.sin(k * math.pi / 14)) * uy[1])
                        for k in range(28)], "#1C1C1E" if hi == CREAM else CREAM, t)
    die(204, 600, 1.0, 5, 3, 6, (CREAM, "#B4B0A0", "#8C887A"))
    die(372, 632, .74, 2, 4, 1, ("#C8372F", "#9A2A24", "#701E1A"))
    for x, y, s, c, lo in ((700, 700, 1.0, BLUE, "#21417E"), (812, 676, .92, YELLOW, "#8A6C0A"), (916, 706, 1.04, RED, "#6E1C18")):
        t = tf(x, y, 0, s)
        a.oval(8, 0, 52, 14, "#0D2012", t)
        a.path("M-44 -6 C-44 -34 -18 -40 -14 -96 L14 -96 C18 -40 44 -34 44 -6 C44 10 -44 10 -44 -6 Z", c, t)
        a.path("M6 -96 L14 -96 C18 -40 44 -34 44 -6 C44 4 20 7 4 7 C24 -20 10 -60 6 -96 Z", lo, t)
        a.oval(0, -96, 26, 8, lo, t)
        a.disc(0, -122, 28, c, t)
    return a.done()


WALLS = [(f.__name__, "games", f) for f in (gamepad, arcade, handheld, cartridges, joystick, lives, platforms, racer, starship,
                                             bricks, dungeon, dice)]


def main() -> None:
    only, total, bad = sys.argv[1:], 0, []
    for name, _, draw in WALLS:
        if only and name not in only:
            continue
        full = draw()
        p90 = luma_p90(full)
        if p90 > LUMA_MAX:
            bad.append(f"{name}: luma p90 {p90} > {LUMA_MAX}")
        size = save(full, OUT / f"{name}.png", FULL_MAX, 48, Image.MEDIANCUT)
        small = save(full.resize((TW, TH), Image.LANCZOS), OUT / f"{name}.thumb.png", THUMB_MAX, 64, Image.MAXCOVERAGE)
        total += size + small
        print(f"{name:10s} {size:6d} B  thumb {small:5d} B  p90 {p90}")
    print(f"total {total / 1024:.0f} KB")
    if bad:
        raise SystemExit("\n".join(bad))


if __name__ == "__main__":
    main()
