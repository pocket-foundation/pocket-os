#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Makes bootlogo.bmp, the picture U-Boot shows first, from the first frame of the start animation.

U-Boot (BOOT partition, p4) takes at most 1024x768 and a plain 24-bit BMP. The picture must be the first frame
of daemons/pocket-boot exactly, so pocket-boot draws it (Linux: run it in the build container):

    pocket-boot --dump-frames DIR --at 0 --ready 0
    scripts/make-bootlogo.py DIR/t00000.png [output.bmp]
"""
import sys
from pathlib import Path

from PIL import Image

if len(sys.argv) < 2:
    sys.exit(__doc__)
out = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parent.parent / "os/board/tui-brick-pro/bootlogo.bmp"
img = Image.open(sys.argv[1]).convert("RGB")
if img.size != (1024, 768):
    sys.exit(f"{sys.argv[1]}: {img.size}, not 1024 x 768")
img.save(out, "BMP")
print(out)
