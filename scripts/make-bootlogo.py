#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Render the PocketOS boot logo as a 1024x768 24-bit BMP.

The Allwinner A133P U-Boot build on the Brick Pro loads `bootlogo.bmp` from the
FAT BOOT partition (p4).  It rejects BMPs larger than the framebuffer
(1024x768) and older decoders are happiest with a plain 24-bit BMP3 file, so we
write exactly that.

Usage: scripts/make-bootlogo.py [output.bmp]
"""
from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "os/board/tui-brick-pro/bootlogo.bmp"

W, H = 1024, 768
SS = 4  # supersampling factor for the anti-aliased sub-line

# Keybed "Onyx" tokens (frontend/src/core/theme.h): the boot is always dark and
# this is frame 0 of the boot animation (docs/ux/boot-animation.md). Flat, no gradients.
BG = (0x18, 0x18, 0x1A)        # bg
MUTED = (0x9A, 0x9A, 0x97)     # sub-line

# Brand art (scripts/make-logo-assets.py), dark variants. Geometry is shared with
# daemons/pocket-boot/scene.c (REG, OS_X) and frontend/src/shell/boot_handover.c
# (PLATE_Y, PLATE_H): change them together.
LOGO = ROOT / "frontend/assets/logo"
MARK_H, MARK_Y = 172, 262      # mark: 172 px tall, centred, top at y 262
WORD_H, WORD_Y = 62, 489       # lettering: 62 px tall, centred, top at y 489

FONT_REG = ROOT / "frontend/assets/fonts/Inter-Regular.ttf"
FONT_SERIF = ROOT / "frontend/assets/fonts/Literata-Regular.ttf"


def font(size: int, weight: str = "Bold") -> ImageFont.FreeTypeFont:
    candidates = []
    if weight == "Bold":
        candidates += [ROOT / "frontend/assets/fonts/Inter-Bold.ttf"]
    candidates += [FONT_REG, FONT_SERIF]
    for path in candidates:
        if not path.exists():
            continue
        f = ImageFont.truetype(str(path), size)
        try:
            names = {n.decode() if isinstance(n, bytes) else n for n in f.get_variation_names()}
            if weight in names:
                f.set_variation_by_name(weight)
            return f
        except (OSError, AttributeError, ValueError):
            return f
    return ImageFont.load_default()


def centered(draw: ImageDraw.ImageDraw, text: str, f: ImageFont.FreeTypeFont,
             cy: int, fill: tuple[int, int, int], width: int = W) -> None:
    left, top, right, bottom = draw.textbbox((0, 0), text, font=f)
    x = (width - (right - left)) / 2 - left
    y = cy - (bottom - top) / 2 - top
    draw.text((x, y), text, font=f, fill=fill)


def art(name: str, h: int) -> Image.Image:
    """The PNG area-scaled (box filter, premultiplied) to h px tall, as core/logo.c does."""
    im = Image.open(LOGO / name).convert("RGBA")
    w = (im.width * h + im.height // 2) // im.height
    return im.convert("RGBa").resize((w, h), Image.BOX).convert("RGBA")


def main() -> int:
    sub_img = Image.new("RGB", (W * SS, H * SS), BG)
    sub = font(22 * SS, "Medium")
    centered(ImageDraw.Draw(sub_img), "trimui brick pro", sub, 586 * SS, MUTED, W * SS)
    img = sub_img.resize((W, H), Image.LANCZOS)

    mark = art("logo-mark-dark.png", MARK_H)
    mx = (W - mark.width) // 2
    img.paste(mark, (mx, MARK_Y), mark)
    word = art("logo-wordmark-dark.png", WORD_H)
    wx = (W - word.width) // 2
    img.paste(word, (wx, WORD_Y), word)

    # First column of the coral "OS" (pocket-boot recolours it in the lamp test).
    px = word.load()
    os_x = next(x for x in range(word.width)
                if any(px[x, y][3] > 40 and px[x, y][0] > 200 and px[x, y][1] < 150 for y in range(word.height)))
    print(f"[PocketOS] boot plate geometry: mark {{{mx}, {MARK_Y}, {mark.width}, {MARK_H}}}, "
          f"wordmark {{{wx}, {WORD_Y}, {word.width}, {WORD_H}}}, OS_X {wx + os_x}")

    # Keep it a plain 24-bit BMP3 for the vendor U-Boot decoder.
    img.convert("RGB").save(OUT, format="BMP")
    print(f"[PocketOS] Wrote boot logo {OUT} ({OUT.stat().st_size} bytes, {W}x{H} 24-bit BMP)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
