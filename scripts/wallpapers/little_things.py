#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Draw the "little things" lock screen wallpapers: small cosy everyday scenes.

One function per picture returns a 1024x768 RGB image; WALLS is the ordered
table. Running the file writes <name>.png and <name>.thumb.png (208x156)
to frontend/assets/wallpapers, and fails when a picture is too bright or too large.

Style rules (AGENTS.md "Visual taste"): flat shapes, no gradients, no text, no
brands; families grey / blue / green / yellow / red, the brand coral as one
tiny accent at most. Dark enough for light text (luma p90 <= LUMA_MAX). The
clock (centre, y 190..420), the status line (top centre) and the unlock hint
(centre, y 688) sit on calm areas.

Shapes are written as absolute SVG-like paths (M L Q C Z) in 1024x768 units,
drawn at 2x and reduced. Needs Pillow only. Usage: little_things.py [name ...]
"""
from __future__ import annotations

import math
import random
import re
import sys
from contextlib import contextmanager
from pathlib import Path

from PIL import Image, ImageDraw

W, H, SS = 1024, 768, 2
TW, TH = 208, 156
LUMA_MAX = 92
FULL_MAX, THUMB_MAX = 25 * 1024, 4 * 1024
OUT = Path(__file__).resolve().parents[2] / "frontend" / "assets" / "wallpapers"

CORAL = "#EE5236"
CREAM = "#DAD6C6"
CREAM_LO = "#B4B0A0"


# ---- drawing kit ---------------------------------------------------------

def tf(dx: float = 0, dy: float = 0, rot: float = 0, sc: float = 1, flip: bool = False):
    """Scale, mirror, turn (degrees, clockwise on screen), then move."""
    c, n = math.cos(math.radians(rot)) * sc, math.sin(math.radians(rot)) * sc

    def f(p):
        x, y = (-p[0] if flip else p[0]), p[1]
        return dx + x * c - y * n, dy + x * n + y * c
    return f


IDENT = tf()


def flat(path: str) -> list[list[tuple[float, float]]]:
    """An M/L/Q/C/Z path as polylines."""
    tok = re.findall(r"[MLQCZ]|-?\d+(?:\.\d+)?", path)
    out: list[list[tuple[float, float]]] = []
    i, cmd = 0, ""
    need = {"M": 1, "L": 1, "Q": 2, "C": 3}
    while i < len(tok):
        if tok[i].isalpha():
            cmd = tok[i]
            i += 1
            if cmd == "Z":
                out[-1].append(out[-1][0])
                continue
        n = need[cmd]
        p = [(float(tok[i + 2 * k]), float(tok[i + 2 * k + 1])) for k in range(n)]
        i += 2 * n
        if cmd == "M":
            out.append(p)
            cmd = "L"
        elif cmd == "L":
            out[-1].append(p[0])
        else:
            c = [out[-1][-1]] + p
            for k in range(1, 25):
                q, t = c, k / 24
                while len(q) > 1:
                    q = [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for a, b in zip(q, q[1:])]
                out[-1].append(q[0])
    return out


class Art:
    def __init__(self, bg: str):
        self.im = Image.new("RGB", (W * SS, H * SS), bg)
        self.d = ImageDraw.Draw(self.im)

    def poly(self, pts, fill, t=IDENT):
        self.d.polygon([(x * SS, y * SS) for x, y in map(t, pts)], fill=fill)

    def path(self, path, fill, t=IDENT):
        for pts in flat(path):
            self.poly(pts, fill, t)

    def line(self, path, width, fill, t=IDENT):
        """A stroke with round ends and joints."""
        r = width * SS / 2
        for pts in flat(path):
            p = [(x * SS, y * SS) for x, y in map(t, pts)]
            for a, b in zip(p, p[1:]):
                dx, dy = b[0] - a[0], b[1] - a[1]
                n = math.hypot(dx, dy)
                if n > 0:
                    ox, oy = -dy / n * r, dx / n * r
                    self.d.polygon([(a[0] + ox, a[1] + oy), (b[0] + ox, b[1] + oy),
                                    (b[0] - ox, b[1] - oy), (a[0] - ox, a[1] - oy)], fill=fill)
            for x, y in p:
                self.d.ellipse([x - r, y - r, x + r, y + r], fill=fill)

    def oval(self, cx, cy, rx, ry, fill, t=IDENT):
        self.poly([(cx + rx * math.cos(a * math.pi / 60), cy + ry * math.sin(a * math.pi / 60))
                   for a in range(120)], fill, t)

    def disc(self, cx, cy, r, fill, t=IDENT):
        self.oval(cx, cy, r, r, fill, t)

    def ring(self, cx, cy, r, width, fill, inner, t=IDENT):
        self.disc(cx, cy, r + width / 2, fill, t)
        self.disc(cx, cy, r - width / 2, inner, t)

    def box(self, x0, y0, x1, y1, r, fill, t=IDENT):
        """A rounded rectangle that can be turned."""
        pts = []
        for cx, cy, a0 in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
            pts += [(cx + r * math.cos(math.radians(a0 + k * 10)), cy + r * math.sin(math.radians(a0 + k * 10)))
                    for k in range(10)]
        self.poly(pts, fill, t)

    @contextmanager
    def clip(self, *paths, t=IDENT):
        """Only the inside of the paths keeps what is drawn meanwhile."""
        old = self.im.copy()
        yield
        mask = Image.new("L", self.im.size, 0)
        md = ImageDraw.Draw(mask)
        for path in paths:
            for pts in flat(path):
                md.polygon([(x * SS, y * SS) for x, y in map(t, pts)], fill=255)
        old.paste(self.im, (0, 0), mask)
        self.im = old
        self.d = ImageDraw.Draw(old)

    def done(self) -> Image.Image:
        return self.im.resize((W, H), Image.BOX)   # no ringing, so half the file size


def oval_path(cx, cy, rx, ry) -> str:
    k = 0.5523
    return (f"M{cx - rx} {cy} C{cx - rx} {cy - ry * k:.2f} {cx - rx * k:.2f} {cy - ry} {cx} {cy - ry} "
            f"C{cx + rx * k:.2f} {cy - ry} {cx + rx} {cy - ry * k:.2f} {cx + rx} {cy} "
            f"C{cx + rx} {cy + ry * k:.2f} {cx + rx * k:.2f} {cy + ry} {cx} {cy + ry} "
            f"C{cx - rx * k:.2f} {cy + ry} {cx - rx} {cy + ry * k:.2f} {cx - rx} {cy} Z")


# ---- the pictures --------------------------------------------------------

def catnap() -> Image.Image:
    """A cat asleep on the sill of a night window, its tail over the edge."""
    a = Art("#101C38")
    for x, y, r in ((236, 118, 3), (330, 60, 2.5), (700, 92, 3), (808, 176, 2.5), (884, 84, 3.5),
                    (930, 268, 2.5), (262, 446, 2.5), (760, 400, 2.5)):
        a.disc(x, y, r, "#6C7FB0")
    # far roofs
    a.path("M0 600 L250 600 L250 566 L316 528 L382 566 L382 588 L470 588 L470 548 L560 548 L560 600 L1024 600 "
           "L1024 572 L940 536 L856 572 L856 700 L0 700 Z", "#16264A")
    for x, y in ((296, 566), (322, 566)):
        a.box(x, y, x + 14, y + 18, 2, "#C9A93A")
    # curtain, tied back
    a.path("M0 0 L196 0 C190 210 150 360 74 470 C120 540 138 600 140 660 L0 660 Z", "#1D3160")
    a.path("M0 0 L128 0 C122 200 98 350 50 466 C76 540 86 600 88 660 L0 660 Z", "#243C74")
    a.path("M0 0 L58 0 C56 200 46 350 26 466 C38 540 42 600 42 660 L0 660 Z", "#1D3160")
    a.path("M0 452 C30 462 60 462 88 450 L92 474 C62 488 30 488 0 478 Z", "#C9A93A")
    # sill
    a.box(-20, 648, 1044, 682, 6, "#35528F")
    a.box(-20, 682, 1044, 790, 0, "#1A2C57")
    a.box(-20, 682, 1044, 692, 0, "#14234A")
    # cat
    fur, dark, lite = "#A9AEBB", "#7C8294", "#C9CCD4"
    a.path("M548 650 C536 560 610 476 730 470 C850 466 926 540 926 616 C926 640 916 650 900 650 Z", fur)
    with a.clip("M548 650 C536 560 610 476 730 470 C850 466 926 540 926 616 C926 640 916 650 900 650 Z"):
        a.path("M700 460 C716 500 716 520 706 546 C736 526 744 498 738 460 Z", dark)
        a.path("M770 460 C786 500 786 526 774 556 C806 532 816 500 808 460 Z", dark)
        a.path("M842 470 C852 508 848 536 834 566 C866 546 882 512 880 480 Z", dark)
        a.line("M772 650 C772 598 820 572 872 588", 5, dark)
    a.line("M900 634 C948 640 946 676 936 704 C928 730 940 746 962 740", 28, fur)
    a.line("M931 718 C932 736 944 744 962 740", 29, dark)
    a.path("M518 548 C512 516 514 494 524 480 C546 488 566 504 580 526 Z", fur)
    a.path("M632 524 C646 502 664 488 686 480 C696 496 698 520 690 552 Z", fur)
    a.path("M529 532 C526 516 527 506 531 499 C543 505 553 514 561 526 Z", "#C27A78")
    a.path("M650 526 C658 514 668 505 680 499 C684 508 684 520 681 534 Z", "#C27A78")
    head = "M604 508 C666 508 706 540 706 584 C706 624 664 644 604 644 C544 644 502 624 502 584 C502 540 542 508 604 508 Z"
    a.line("M598 636 C640 654 690 640 708 600", 5, dark)
    a.path(head, fur)
    with a.clip(head):
        a.path("M591 500 L599 538 L604 544 L609 538 L617 500 Z", dark)
        a.path("M562 500 L574 536 L581 500 Z", dark)
        a.path("M646 500 L634 536 L627 500 Z", dark)
    for x in (532, 584):
        a.box(x, 630, x + 60, 652, 11, lite)
        a.line(f"M{x + 20} 641 L{x + 20} 647", 3, dark)
        a.line(f"M{x + 38} 641 L{x + 38} 647", 3, dark)
    a.oval(604, 612, 38, 25, lite)
    a.line("M538 580 Q556 596 574 580", 5, "#2B3146")
    a.line("M634 580 Q652 596 670 580", 5, "#2B3146")
    a.path("M595 597 Q604 593 613 597 Q611 606 604 608 Q597 606 595 597 Z", "#B25552")
    a.line("M604 608 L604 613", 3, "#2B3146")
    a.line("M592 616 Q599 621 604 614 Q609 621 616 616", 3.5, "#2B3146")
    return a.done()


def lamp() -> Image.Image:
    """A yellow desk lamp over an open book, the only light in the room."""
    a = Art("#17171A")
    cone = "M764 462 L854 526 L552 652 L70 652 Z"
    a.path(cone, "#2E270C")
    a.box(-20, 652, 1044, 790, 0, "#232326")
    a.oval(300, 668, 262, 30, "#4A3E10")
    b = tf(-136, 0)
    with a.clip("M0 0 L1024 0 L1024 652 L0 652 Z"):
        a.path(cone, "#2E270C")
    # lamp
    a.line("M892 640 L968 536", 13, "#4A4A50")
    a.line("M968 536 L850 446", 13, "#4A4A50")
    a.disc(968, 536, 17, "#6B6B72")
    a.disc(968, 536, 6, "#2F2F32")
    a.path("M822 660 C822 634 852 624 892 624 C932 624 962 634 962 660 Z", "#D8AE12")
    a.box(812, 654, 972, 670, 8, "#A5840C")
    t = tf(838, 438, 35, .94)
    a.oval(0, 74, 46, 24, "#F0DF9A", t)
    a.path("M-26 -34 C-26 -50 26 -50 26 -34 L34 -8 C62 10 74 40 76 74 L-76 74 C-74 40 -62 10 -34 -8 Z", "#D8AE12", t)
    a.path("M26 -34 L34 -8 C62 10 74 40 76 74 L44 74 C42 40 34 14 14 -4 L10 -45 C20 -44 26 -41 26 -34 Z", "#A5840C", t)
    a.box(-34, -14, 34, -4, 5, "#7E650B", t)
    # open book
    a.path("M262 672 L282 620 L418 632 L554 620 L574 672 L418 684 Z", "#24427E", b)
    a.path("M276 664 L292 612 C340 598 392 604 418 624 L418 676 C388 658 330 654 276 664 Z", "#CFC59A", b)
    a.path("M560 664 L544 612 C496 598 444 604 418 624 L418 676 C448 658 506 654 560 664 Z", "#B3A97E", b)
    for k in range(3):
        y = 620 + k * 13
        a.line(f"M{308 - k * 3} {y + 1} C340 {y - 7} 376 {y - 5} 400 {y + 6}", 3.5, "#8E8560", b)
        a.line(f"M{528 + k * 3} {y + 1} C496 {y - 7} 460 {y - 5} 436 {y + 6}", 3.5, "#7D7553", b)
    a.path("M500 610 L516 612 L526 694 L514 684 L506 696 Z", "#A82C27", b)
    return a.done()


def teacup() -> Image.Image:
    """A cup of tea with a heart on the tag."""
    a = Art("#260F0E")
    u = tf(790 - 512 * .88, 706 - 710 * .88, 0, .88)
    a.path("M452 470 C420 420 492 380 462 320 C440 276 470 240 486 214 C480 262 512 290 502 336 C492 384 462 420 482 470 Z", "#331614", u)
    a.path("M542 470 C518 430 574 396 552 346 C536 308 556 280 570 258 C568 296 594 318 584 358 C574 398 552 430 566 470 Z", "#331614", u)
    a.oval(512, 800, 700, 160, "#421917")
    a.oval(512, 800, 640, 138, "#4E1E1B")
    # saucer
    a.oval(512, 700, 252, 34, "#2E100F", u)
    a.path("M272 676 C300 716 392 722 512 722 C632 722 724 716 752 676 Z", "#A9A08C", u)
    a.oval(512, 676, 240, 26, CREAM, u)
    a.oval(512, 676, 150, 14, "#A9A08C", u)
    # handle
    a.line("M660 540 C742 520 752 616 640 624", 24, CREAM_LO, u)
    # cup
    cup = "M352 496 C352 606 416 684 470 684 L554 684 C608 684 672 606 672 496 Z"
    a.path(cup, CREAM, u)
    with a.clip(cup, t=u):
        a.path("M600 480 L700 480 L700 700 L520 700 C580 660 612 590 612 490 Z", CREAM_LO, u)
        a.path("M340 552 C440 572 580 572 690 552 L690 572 C580 592 440 592 340 572 Z", "#A82C27", u)
    a.oval(512, 496, 160, 26, "#EAE6D8", u)
    a.oval(512, 499, 146, 20, "#6E2A16", u)
    a.oval(490, 495, 70, 7, "#84351D", u)
    # tag
    a.line("M424 508 C408 520 408 560 412 596", 3.5, "#8E8876", u)
    t = tf(*u((412, 598)), 4, .88)
    a.path("M-14 0 L14 0 L26 14 L26 62 L-26 62 L-26 14 Z", "#C9A93A", t)
    a.path("M0 50 C-22 36 -18 20 -8 20 C-3 20 0 24 0 28 C0 24 3 20 8 20 C18 20 22 36 0 50 Z", "#A82C27", t)
    # biscuit
    t = tf(*u((684, 664)), -8, .88)
    a.oval(0, 6, 50, 17, "#7A5F1C", t)
    a.oval(0, 0, 50, 17, "#B8943A", t)
    for x, y in ((-26, -2), (-6, 5), (4, -7), (22, 3), (34, -4)):
        a.oval(x, y, 5, 3, "#4C1815", t)
    return a.done()


def lily(a: Art, x: float, y: float, r: float, fill: str, dark: str, cut: float) -> None:
    """A lily pad seen at a low angle, with its notch at angle `cut`."""
    pts = [(0, 0)] + [(r * math.cos(math.radians(cut + 16 + k * 4)), r * 0.36 * math.sin(math.radians(cut + 16 + k * 4)))
                      for k in range(83)]
    a.poly(pts, dark, tf(x, y + r * 0.07))
    a.poly(pts, fill, tf(x, y))
    for ang in (cut + 70, cut + 125, cut + 180, cut + 235, cut + 290):
        a.line(f"M0 0 L{r * .72 * math.cos(math.radians(ang)):.1f} {r * .26 * math.sin(math.radians(ang)):.1f}", 3, dark, tf(x, y))


def paperboat() -> Image.Image:
    """A paper boat among the lily pads of a still pond."""
    a = Art("#0E2318")
    a.path("M0 470 C200 456 420 474 640 462 C800 454 920 466 1024 460 L1024 768 L0 768 Z", "#123020")
    a.path("M0 590 C240 572 420 600 660 584 C820 574 940 590 1024 580 L1024 768 L0 768 Z", "#163B27")
    a.path("M0 700 C240 684 460 712 700 694 C860 684 960 700 1024 692 L1024 768 L0 768 Z", "#1B4730")
    # rings round the boat
    for rx, ry, c in ((290, 58, "#1B4730"), (278, 52, "#163B27"), (218, 38, "#235A3D"), (206, 32, "#163B27")):
        a.oval(300, 632, rx * .92, ry * .92, c)
    # reflection
    a.path("M212 640 L388 640 L429 681 C371 669 336 666 300 666 C264 666 230 669 171 681 Z", "#2C6B4A")
    u = tf(300 - 388 * .86, 640 - 640 * .86, 0, .86)
    # boat
    a.path("M388 432 L478 580 L298 580 Z", CREAM, u)
    a.path("M388 432 L478 580 L388 580 Z", CREAM_LO, u)
    a.path("M222 540 C300 566 330 574 388 576 L388 640 L286 640 Z", "#E2DFD2", u)
    a.path("M554 540 C476 566 446 574 388 576 L388 640 L490 640 Z", "#C4C0B0", u)
    a.path("M222 540 L388 640 L286 640 Z", "#C4C0B0", u)
    a.path("M554 540 L388 640 L490 640 Z", "#A29E8E", u)
    a.line("M388 434 L388 392", 4, "#A29E8E", u)
    a.path("M390 392 L426 404 L390 418 Z", CORAL, u)
    # pads
    lily(a, 800, 566, 92, "#2A6E3E", "#1B4D2C", 200)
    lily(a, 912, 640, 128, "#317640", "#205532", 215)
    lily(a, 702, 712, 104, "#2A6E3E", "#1B4D2C", 320)
    lily(a, 86, 712, 118, "#317640", "#205532", 300)
    lily(a, 76, 528, 62, "#256339", "#19482A", 330)
    # flower
    t = tf(884, 628)
    for ang, c in ((-62, "#B5625F"), (62, "#B5625F"), (-34, "#CF8582"), (34, "#CF8582"), (0, "#E0A5A0")):
        a.path("M0 0 C-22 -18 -20 -48 0 -66 C20 -48 22 -18 0 0 Z", c, lambda p, g=tf(0, 0, ang): t(g(p)))
    a.oval(0, -4, 13, 8, "#D8AE12", t)
    return a.done()


def cassette() -> Image.Image:
    """A mixtape with its tape pulled out in a loop."""
    a = Art("#1A1A1D")
    a.line("M-20 668 C110 600 250 560 282 630 C308 700 206 732 188 660 C166 560 380 560 640 640", 12, "#4B3A34")
    a.line("M900 640 C960 650 980 560 1050 566", 12, "#4B3A34")
    t = tf(782, 586, -9, .94)
    a.box(-216, -132, 216, 144, 20, "#101012", tf(789, 595, -9, .94))
    a.box(-216, -138, 216, 138, 20, "#43454C", t)
    a.box(-216, -138, 216, 126, 20, "#565861", t)
    for x, y in ((-198, -120), (198, -120), (-198, 108), (198, 108)):
        a.disc(x, y, 6, "#2F3036", t)
    a.box(-180, -114, 180, 66, 12, CREAM, t)
    a.box(-180, -114, 180, -84, 12, "#A82C27", t)
    a.box(-180, -98, 180, -84, 0, "#A82C27", t)
    a.box(-180, -8, 180, 20, 0, "#D8AE12", t)
    a.line("M-150 -58 L150 -58", 3, CREAM_LO, t)
    a.box(-122, -36, 122, 48, 42, "#2A2A2E", t)
    a.box(-50, -20, 50, 32, 6, "#4A4A52", t)
    with a.clip("M-50 -20 L50 -20 L50 32 L-50 32 Z", t=t):
        a.disc(-78, 6, 62, "#4B3A34", t)
        a.disc(78, 6, 44, "#4B3A34", t)
    for x, turn in ((-78, 10), (78, 40)):
        a.disc(x, 6, 27, CREAM, t)
        a.disc(x, 6, 17, "#2A2A2E", t)
        for k in range(6):
            g = tf(x, 6, turn + k * 60)
            a.box(-3.5, -19, 3.5, -10, 1, CREAM, lambda p, g=g: t(g(p)))
    a.path("M-140 138 L-118 84 L118 84 L140 138 Z", "#43454C", t)
    for x in (-84, 84):
        a.disc(x, 114, 9, "#2A2A2E", t)
    for x in (-40, 40):
        a.box(x - 7, 107, x + 7, 121, 2, "#2A2A2E", t)
    return a.done()


def umbrella() -> Image.Image:
    """A duckling keeps dry under a red umbrella."""
    a = Art("#1B2430")
    rnd = random.Random(11)
    for row in range(10):
        for col in range(12):
            x = col * 92 + (row % 2) * 46 + rnd.randint(-14, 14)
            y = row * 72 + rnd.randint(-16, 16)
            n = rnd.choice((18, 26, 34))
            if y + n > 658 or (600 < x < 1000 and y > 470):   # the ground; dry under the canopy
                continue
            a.line(f"M{x} {y} L{x - n * .3:.1f} {y + n}", 4, "#2A3748")
    a.path("M0 664 L1024 664 L1024 768 L0 768 Z", "#26323F")
    a.oval(300, 716, 190, 24, "#35465A")
    a.oval(250, 712, 62, 9, "#4B6078")
    a.oval(250, 712, 50, 6, "#35465A")
    a.oval(372, 722, 40, 6, "#4B6078")
    a.oval(372, 722, 30, 3.5, "#35465A")
    a.oval(800, 690, 146, 13, "#1C2530")
    t = tf(822, 557, -13, .75)
    # shaft and hook
    a.line("M0 -10 L0 158 C0 196 52 196 52 162", 11, "#7E5F1C", t)
    a.line("M0 128 L0 158 C0 196 52 196 52 162", 14, "#C9A93A", t)
    dome = "M-250 0 C-250 -140 -140 -214 0 -214 C140 -214 250 -140 250 0 Q188 -46 125 0 Q62 -46 0 0 Q-62 -46 -125 0 Q-188 -46 -250 0 Z"
    a.path("M-250 0 Q0 -140 250 0 Q120 26 0 6 Q-120 26 -250 0 Z", "#5A1714", t)
    a.path(dome, "#B8302A", t)
    a.path("M0 -214 C-84 -180 -122 -90 -125 0 Q-62 -46 0 0 Z", "#D0443B", t)
    a.path("M0 -214 C84 -180 122 -90 125 0 Q188 -46 250 0 C250 -140 140 -214 0 -214 Z", "#8E2320", t)
    a.line("M0 -214 L0 -238", 9, "#C9A93A", t)
    # duckling
    g = tf(752, 690, 0, .84)
    t = lambda p: g((p[0] - 652, p[1] - 688))
    yel, dk = "#E3BE3A", "#B8931C"
    a.line("M626 664 L626 686 L614 688", 6, dk, t)
    a.line("M654 664 L654 686 L642 688", 6, dk, t)
    a.path("M580 622 C596 636 612 626 632 622 C676 616 700 624 716 602 C722 640 700 674 648 674 C604 674 580 654 580 622 Z", yel, t)
    a.path("M586 612 C578 626 578 634 584 644 L660 640 C648 630 644 618 646 606 Z", yel, t)
    a.disc(612, 594, 37, yel, t)
    a.path("M640 636 C660 626 684 628 694 634 C688 654 656 662 640 636 Z", dk, t)
    a.path("M604 560 C600 548 606 540 616 540 C612 548 614 554 620 558 Z", yel, t)
    a.path("M582 590 C566 590 554 596 550 604 C562 610 576 610 588 606 Z", CORAL, t)
    a.disc(601, 588, 5, "#23231F", t)
    a.oval(618, 604, 8, 5, "#CF9B2A", t)
    return a.done()


SOCK = ("M-34 0 L34 0 L34 96 C34 116 44 122 64 130 C92 142 88 184 56 184 "
        "C20 184 -34 168 -34 122 Z")


def socks() -> Image.Image:
    """Odd socks on a washing line."""
    a = Art("#2A1012")
    a.path("M0 716 C180 690 320 742 520 716 C720 690 860 736 1024 708 L1024 768 L0 768 Z", "#381618")

    def ly(x: float) -> float:
        return 436 + 40 * (1 - ((x - 512) / 512) ** 2)
    a.line("M-10 435 Q512 517 1034 435", 5, "#8B6A66")
    items = [(66, "#3C66B8", "#CFCBBB", "stripe", -3, .92), (212, "#D2AA20", "#7E650B", "dots", 2, .86),
             (358, "#CFCBBB", "#A82C27", "toe", -2, .95), (504, "#3A8A4C", "#D2AA20", "zig", 3, .88),
             (650, "#8E909A", "#3C66B8", "stripe2", -3, .84), (796, "#A82C27", "#CFCBBB", "heart", 2, .94),
             (936, "#24427E", "#D2AA20", "dots", -2, .87)]
    for x, main_c, c2, kind, rot, sc in items:
        t = tf(x, ly(x) + 2, rot, sc)
        a.path(SOCK, main_c, t)
        with a.clip(SOCK, t=t):
            if kind == "stripe":
                for y in range(34, 200, 34):
                    a.box(-60, y, 110, y + 15, 0, c2, t)
            elif kind == "stripe2":
                for y in (30, 48, 66):
                    a.box(-60, y, 110, y + 9, 0, c2, t)
                a.disc(-24, 150, 36, c2, t)
                a.disc(84, 158, 36, c2, t)
            elif kind == "dots":
                for r in range(6):
                    for c in range(5):
                        a.disc(-30 + c * 30 + (r % 2) * 15, 38 + r * 27, 6.5, c2, t)
            elif kind == "toe":
                a.disc(-26, 152, 38, c2, t)
                a.disc(86, 158, 38, c2, t)
                a.box(-60, 30, 110, 40, 0, c2, t)
            elif kind == "zig":
                for y in (46, 82, 118, 154):
                    a.line("M" + " L".join(f"{-50 + k * 17} {y + (8 if k % 2 else -8)}" for k in range(10)), 7, c2, t)
            else:
                a.path("M0 96 C-34 74 -28 48 -13 48 C-4 48 0 54 0 60 C0 54 4 48 13 48 C28 48 34 74 0 96 Z", c2, t)
                a.disc(86, 158, 38, c2, t)
            a.box(-60, 0, 60, 20, 0, main_c if kind not in ("heart", "zig") else c2, t)
        for px in (-22, 22):
            g = tf(x + px * sc, ly(x + px * sc), rot, .92)
            a.box(-6, -20, 6, 18, 3, "#B79A4A", g)
            a.box(-6, -4, 6, 2, 0, "#7E650B", g)
    return a.done()


def bicycle() -> Image.Image:
    """A bicycle with a basket of flowers against a mustard wall."""
    a = Art("#3A2F0C")
    a.box(-10, 676, 1034, 780, 0, "#241D08")
    a.box(-10, 660, 1034, 678, 0, "#4C3E10")
    for x, y in ((0, 84), (88, 84), (44, 126), (0, 540), (88, 540), (176, 540), (44, 582), (132, 582), (0, 624), (88, 624),
                 (176, 624), (264, 624), (872, 92), (960, 92), (916, 134), (960, 176), (828, 50)):
        a.box(x, y, x + 80, y + 34, 4, "#443811")
    t = tf(800, 597, 0, .76)
    metal, frame, dk = "#A9A694", "#6FA08A", "#14120A"
    a.oval(4, 108, 290, 9, "#181305", t)
    for cx in (-168, 172):
        for k in range(6):
            g = tf(cx, 0, k * 30 + 12)
            a.line("M-90 0 L90 0", 2.5, "#7E7656", lambda p, g=g: t(g(p)))
        # tyre: an outer and inner circle would hide the spokes, so stroke it
        a.line(oval_path(cx, 0, 98, 98), 11, dk, t)
        a.line(oval_path(cx, 0, 89, 89), 4, metal, t)
        a.disc(cx, 0, 10, metal, t)
    a.line("M-276 -18 C-272 -76 -224 -110 -168 -110 C-128 -110 -96 -92 -78 -64", 9, "#A82C27", t)
    a.line("M96 -82 C116 -102 144 -112 172 -112 C214 -112 250 -92 268 -58", 9, "#A82C27", t)
    red = "#C23A33"
    a.line("M-168 0 L-34 14", 9, red, t)
    a.line("M-168 0 L-80 -128", 9, red, t)
    a.line("M-34 14 L-92 -168", 12, red, t)
    a.line("M-34 14 C24 0 78 -50 108 -122", 13, red, t)
    a.line("M-62 -76 C-6 -76 66 -104 104 -146", 10, red, t)
    a.line("M98 -196 L124 -92 C134 -52 150 -14 172 0", 12, red, t)
    # rack
    a.line("M-246 -132 L-92 -132", 8, metal, t)
    a.line("M-222 -132 L-168 0", 5, metal, t)
    # saddle and bars
    a.line("M-86 -148 L-98 -184", 9, metal, t)
    a.path("M-150 -200 C-150 -216 -122 -214 -100 -206 C-80 -200 -58 -202 -48 -194 C-46 -186 -60 -182 -80 -180 C-100 -176 -112 -168 -128 -170 C-144 -172 -150 -186 -150 -200 Z", "#5C1A17", t)
    a.line("M98 -190 L92 -218 C76 -224 56 -216 34 -204", 9, metal, t)
    a.line("M56 -215 L34 -204", 14, "#5C1A17", t)
    # crank
    a.line(oval_path(-34, 14, 21, 21), 7, metal, t)
    a.line("M-34 14 L-4 56", 8, metal, t)
    a.box(-22, 52, 18, 63, 5, dk, t)
    a.line("M-34 14 L-62 -26", 6, metal, t)
    a.box(-82, -34, -44, -24, 5, dk, t)
    # flowers, then the basket in front of them
    for x, y in ((132, -222), (172, -248), (206, -226)):
        a.line(f"M{x} {y} L176 -160", 5, "#3A8A4C", t)
    for x, y, r in ((118, -200, -50), (238, -188, 60), (148, -240, -20), (214, -244, 28)):
        a.path("M0 14 C-14 0 -10 -20 0 -30 C10 -20 14 0 0 14 Z", "#3A8A4C", lambda p, g=tf(x, y, r): t(g(p)))
    for x, y, c, m in ((132, -222, "#D8D2B4", "#D2AA20"), (172, -248, "#D2AA20", "#7E650B"), (206, -226, "#C76A66", "#F0DF9A"), (170, -206, "#D8D2B4", "#D2AA20")):
        for k in range(6):
            an = math.radians(k * 60)
            a.disc(x + 11 * math.cos(an), y + 11 * math.sin(an), 8.5, c, t)
        a.disc(x, y, 7, m, t)
    basket = "M106 -190 L246 -190 L230 -112 L124 -112 Z"
    a.path(basket, "#B79A4A", t)
    with a.clip(basket, t=t):
        for k in range(-3, 14):
            a.line(f"M{90 + k * 20} -200 L{130 + k * 20} -100", 3.5, "#7E650B", t)
            a.line(f"M{130 + k * 20} -200 L{90 + k * 20} -100", 3.5, "#7E650B", t)
    a.line("M104 -190 L248 -190", 11, "#D0B566", t)
    return a.done()


def fishbowl() -> Image.Image:
    """Two small fish in a round bowl."""
    a = Art("#12203A")
    a.box(-10, 690, 1034, 780, 0, "#1D3258")
    a.box(-10, 690, 1034, 702, 0, "#2A4778")
    cx, cy, r = 278, 540, 172
    u = tf(196 - 278 * .87, 704 - 704 * .87, 0, .87)
    a.oval(cx, 704, 128, 12, "#0E1930", u)
    bowl = oval_path(cx, cy, r, r * .94)
    a.path(bowl, "#22406F", u)
    with a.clip(bowl, t=u):
        a.path("M60 470 C140 460 200 482 278 470 C356 458 420 480 500 468 L500 760 L60 760 Z", "#2E639E", u)
        a.path("M60 478 C140 468 200 490 278 478 C356 466 420 488 500 476 L500 760 L60 760 Z", "#27558C", u)
        # weed
        a.line("M176 690 C150 650 196 620 172 580 C156 552 176 530 170 512", 13, "#2F7A46", u)
        a.line("M206 700 C196 660 226 640 210 600 C202 580 212 566 210 556", 13, "#3A8A4C", u)
        a.line("M392 690 C410 660 380 640 396 610", 12, "#2F7A46", u)
        a.path("M60 668 C140 650 200 672 278 660 C356 650 420 668 500 660 L500 760 L60 760 Z", "#C9B06A", u)
        for x, y, c in ((170, 678, "#8D8F98"), (236, 684, "#A7853A"), (300, 678, "#DAD6C6"), (344, 688, "#8D8F98"), (386, 676, "#A7853A")):
            a.oval(x, y, 14, 9, c, u)
    # a cactus for company
    a.oval(812, 704, 76, 9, "#0E1930")
    a.line("M812 640 L812 548", 66, "#2F7A46")
    a.line("M856 590 L886 590 L886 562", 26, "#2F7A46")
    a.line("M770 612 L744 612 L744 590", 24, "#2F7A46")
    for x, y0, y1 in ((794, 542, 620), (812, 534, 620), (830, 542, 620)):
        a.line(f"M{x} {y0} L{x} {y1}", 3.5, "#1E5531")
    for ang in (-50, 50, 0):
        a.path("M0 0 C-14 -10 -12 -26 0 -34 C12 -26 14 -10 0 0 Z", "#D0443B" if ang else "#E08A84", tf(812, 520, ang))
    a.path("M758 628 L866 628 L852 704 L772 704 Z", "#C9B06A")
    a.path("M832 628 L866 628 L852 704 L824 704 Z", "#A7853A")
    a.box(748, 612, 876, 640, 6, "#D8C27E")
    a.box(836, 612, 876, 640, 6, "#B79A4A")
    # fish
    for q, c, lo in ((tf(304, 572, -6), "#D0443B", "#8E2320"), (tf(236, 522, 5, .52, True), "#E3BE3A", "#A5840C")):
        t = lambda p, q=q: u(q(p))
        a.path("M44 0 C70 -14 84 -42 112 -46 C104 -22 100 -8 98 0 C100 10 106 26 112 46 C84 40 70 16 44 0 Z", lo, t)
        a.path("M-14 -34 C0 -62 34 -62 48 -50 C40 -38 36 -28 34 -16 Z", lo, t)
        a.path("M-72 2 C-60 -30 -30 -42 0 -40 C30 -38 52 -18 66 0 C52 20 28 38 -2 38 C-34 38 -62 28 -72 2 Z", c, t)
        a.path("M-4 10 C10 6 28 12 34 28 C18 34 0 30 -4 10 Z", lo, t)
        a.line("M-26 -26 C-16 -10 -16 8 -26 24", 4, lo, t)
        a.disc(-46, -7, 7, "#101418", t)
        a.disc(-48, -9, 2.2, CREAM, t)
    for x, y, q in ((214, 566, 0), (208, 494, 6), (222, 480, 4), (352, 500, 5)):
        if q:
            a.disc(x, y, q, "#7FA6CF", u)
    # glass: rim and one highlight
    a.oval(cx, 392, 106, 17, "#6D8CB8", u)
    a.oval(cx, 392, 94, 11, "#1A2D50", u)
    a.line("M136 596 C120 556 128 500 158 464", 9, "#7FA6CF", u)
    a.disc(174, 446, 4.5, "#7FA6CF", u)
    return a.done()


def books() -> Image.Image:
    """A shelf of books, a snail on its way over them, a trailing plant."""
    a = Art("#12291C")
    base = 640
    a.box(-10, base, 1034, base + 22, 0, "#62532B")
    a.box(-10, base + 22, 1034, base + 32, 0, "#3E3519")
    a.box(-10, base + 32, 1034, 780, 0, "#102018")
    specs = [(0, 52, 190, "#2F5EB0", "a"), (54, 40, 214, "#8E2320", "b"), (96, 62, 172, "#B79A4A", "c"), (160, 34, 200, "#3B3B42", "d"),
             (196, 54, 222, "#2F7A46", "a"), (252, 44, 184, "#B8302A", "d"), (298, 66, 206, "#24427E", "c"), (366, 38, 176, "#C4C0B0", "b"),
             (406, 48, 216, "#6B5910", "a"), (456, 40, 192, "#5E616C", "d")]
    band = {"#B79A4A": "#7A5F1C", "#C4C0B0": "#A82C27"}
    for x, w, h, c, k in specs:
        x, h = x + 20, round(h * .82)
        y = base - h
        ink = band.get(c, "#CDBE84")
        a.box(x, y, x + w, base, 4, c)
        if k == "a":
            a.box(x, y + 22, x + w, y + 28, 0, ink)
            a.box(x, y + 34, x + w, y + 38, 0, ink)
            a.box(x, base - 34, x + w, base - 28, 0, ink)
        elif k == "b":
            a.box(x, y + 40, x + w, y + 86, 0, ink)
        elif k == "c":
            a.disc(x + w / 2, y + 46, 13, ink)
            a.box(x + w / 2 - 3, y + 78, x + w / 2 + 3, base - 40, 3, ink)
        else:
            a.box(x + 9, y + 24, x + w - 9, y + 96, 4, ink)
    lean = tf(556, base, -14)
    a.box(0, -166, 46, 0, 4, "#A82C27", lean)
    a.box(0, -142, 46, -134, 0, "#CDBE84", lean)
    a.box(0, -36, 46, -28, 0, "#CDBE84", lean)
    # trailing plant: stems, leaves behind, pot, leaves in front
    heart = "M0 0 C-10 -10 -34 -12 -34 -36 C-34 -56 -14 -62 0 -48 C14 -62 34 -56 34 -36 C34 -12 10 -10 0 0 Z"

    def leaf(x, y, rot, sc, hi=True):   # joined to the stem at (x, y), tip pointing down before the turn
        t = tf(x, y - 50, rot, sc)
        back = lambda p: t((p[0], p[1] + 48))
        a.path(heart, "#3A8A4C" if hi else "#2A6B3C", back)
        a.line("M0 -46 L0 -16", 3, "#215A35" if hi else "#1B4A2B", back)
    u = tf(0, -12)
    stem = "#2A6B3C"
    a.line("M 818 518 C 812 482 800 452 776 432", 6, stem, u)
    a.line("M 826 518 C 826 472 832 442 836 414", 6, stem, u)
    a.line("M 832 518 C 846 482 866 462 892 446", 6, stem, u)
    for q in ((776, 474, 128, 1.0, True), (806, 510, 100, .8, False), (836, 458, 188, 1.05, True), (892, 488, 236, 1.0, True),
              (856, 514, 250, .8, False), (816, 500, 160, .75, False)):
        leaf(*q)
    a.path("M 760 534 L 896 534 L 878 652 L 778 652 Z", "#8D8F98", u)
    a.path("M 850 534 L 896 534 L 878 652 L 842 652 Z", "#6B6D76", u)
    a.box(748, 508, 908, 540, 6, "#A3A5AD", u)
    a.box(858, 508, 908, 540, 6, "#7F818A", u)
    a.line("M 768 510 C 730 510 738 572 728 622 C 722 652 736 672 728 698", 6, stem, u)
    a.line("M 890 510 C 930 514 918 562 932 594", 6, stem, u)
    for q in ((752, 552, 62, .8, True), (736, 594, -52, .72, False), (732, 626, 62, .78, True), (727, 676, -60, .74, True),
              (732, 706, 50, .66, False), (728, 732, 10, .8, True), (908, 556, -40, .78, True), (922, 598, 50, .66, False), (932, 628, -14, .8, True)):
        leaf(*q)
    return a.done()


THEME = "little things"
WALLS = [(f.__name__, THEME, f) for f in (catnap, lamp, teacup, paperboat, cassette, umbrella, socks, bicycle, fishbowl, books)]


# ---- output --------------------------------------------------------------

def luma_p90(im: Image.Image) -> int:
    hist = im.convert("L").histogram()
    need, acc = sum(hist) * 0.9, 0
    for v, n in enumerate(hist):
        acc += n
        if acc >= need:
            return v
    return 255


def store(im: Image.Image, path: Path, colors: int, method: int) -> int:
    # half the palette is the flat fills, exact; the other half covers the edge blends
    top = [rgb for _, rgb in sorted(im.getcolors(W * H), key=lambda c: (-c[0], c[1]))[:colors // 2]]
    flat_px = set(top)
    edge = [p for p in im.getdata() if p not in flat_px]
    strip = Image.new("RGB", (len(edge), 1))
    strip.putdata(edge)
    blend = strip.quantize(colors=colors - len(top), method=method).getpalette()[:(colors - len(top)) * 3]
    vals = [v for rgb in top for v in rgb] + blend
    pal = Image.new("P", (1, 1))
    pal.putpalette(vals + vals[:3] * (256 - len(vals) // 3))
    im.quantize(palette=pal, dither=Image.NONE).save(path, optimize=True)
    return path.stat().st_size


def save(im: Image.Image, path: Path, limit: int, colors: int, method: int) -> int:
    """Store with the largest palette (at most `colors`) that fits the limit."""
    for n in range(colors, 15, -8):
        size = store(im, path, n, method)
        if size <= limit:
            return size
    raise SystemExit(f"{path.name}: {size} B > {limit}")


def main() -> None:
    out = OUT
    out.mkdir(exist_ok=True)
    only, total, bad = sys.argv[1:], 0, []
    for name, _, draw in WALLS:
        if only and name not in only:
            continue
        full = draw()
        p90 = luma_p90(full)
        if p90 > LUMA_MAX:
            bad.append(f"{name}: luma p90 {p90} > {LUMA_MAX}")
        a = save(full, out / f"{name}.png", FULL_MAX, 48, Image.MEDIANCUT)
        b = save(full.resize((TW, TH), Image.LANCZOS), out / f"{name}.thumb.png", THUMB_MAX, 64, Image.MAXCOVERAGE)   # keeps the small accents
        total += a + b
        print(f"{name:10s} {a:6d} B  thumb {b:5d} B  p90 {p90}")
    print(f"total {total / 1024:.0f} KB")
    if bad:
        raise SystemExit("\n".join(bad))


if __name__ == "__main__":
    main()
