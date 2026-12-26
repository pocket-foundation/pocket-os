#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Generate PocketOS icon sprite masks from the Keybed mock.

Parses the inline SVG icon tables out of docs/pocketos-v3-te-mock.html
(`const IC={...}` utility icons, `const AI={...}` app icons, `const TG={...}`
transport glyphs, `const SG={...}` status glyphs), rasterises them with rsvg-convert into 8-bit alpha masks and
emits frontend/src/core/icon_data.{c,h} (compiled into pocketos-ui).

  * IC / TG: one coverage mask per size, tinted at runtime.
  * SG: status glyphs (wi-fi dot + arcs, charging bolt). Each entry is one mask
    on its family's own box (`const SGB={family:'w h'}`), rendered at 1:1 and
    at the scales in SG_SCALES, so the runtime never scales them.
  * AI: decomposed into four tintable layers (fill, accent, ink, detail) so one
    asset serves every theme. "ink" is the outline and bare strokes (mock
    --icon_line), "detail" is whatever is drawn ON the body (--icon_ink: .fk
    fills and .sd strokes). Frost tints both with the text ink; the dark themes
    tint ink like the body (one solid soft-grey shape) and keep detail dark, so
    a dark icon is the same object as the light one instead of its negative.
    Each icon is rendered with a pure primary per role (ink+detail=#FF0000,
    fill=#00FF00, accent=#0000FF) and once more with only detail lit; the
    premultiplied channels give the visible coverage of each role. Coverages
    are converted to layer alphas for back-to-front "over" compositing in the
    order fill -> accent -> ink -> detail, which reproduces the SVG exactly
    (including occlusion, e.g. a highlight on top of an accent disc) with no
    background bleed at seams.

Masks are RLE-encoded: 0x00 n = n zero pixels, 0xFF n = n opaque pixels
(n = 1..255), any other byte is a literal coverage value (254 never collides).

Usage: scripts/gen-icons.py [--mock PATH] [--out-dir DIR] [--proof PNG] [--add APP]
--add draws one app icon that is new in the mock and keeps every other mask as it is.
Requires: rsvg-convert, python3 + Pillow. Output is committed; this is a
dev-time tool and is not run by the Buildroot package.
"""
import argparse
import io
import os
import re
import subprocess
import sys
import time

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IC_SIZES = [24, 28, 32]
TG_SIZES = [24, 28, 34]
AI_SIZES = [24, 36, 64]
SG_SCALES = {"wifi": [1.0, 1.3], "bolt": [1.0]}       # family -> scales of its SGB box (top band, rows)
LAYERS = ["fill", "accent", "ink", "detail"]          # runtime draw order (back to front)
ROLE_RGB = {"ink": "#FF0000", "detail": "#FF0000", "fill": "#00FF00", "accent": "#0000FF"}
DETAIL_RGB = {"ink": "#000000", "detail": "#FF0000", "fill": "#000000", "accent": "#000000"}
# mock CSS variable -> (role, family)
VAR_ROLE = {
    "icon_line": ("ink", None), "icon_ink": ("detail", None),
    "icon_body": ("fill", "WHITE"), "surface_2": ("fill", "SAGE"),
    "accent": ("accent", "BLUE"), "esc": ("accent", "GREEN"),
    "play": ("accent", "YELLOW"), "danger": ("accent", "RED"),
    "icon_esc": ("accent", "GREEN_INK"),
}
ACCENTS = ["NONE", "BLUE", "GREEN", "YELLOW", "RED", "GREEN_INK"]
FILLS = ["NONE", "WHITE", "SAGE"]


class ParseError(Exception):
    pass


def js_object(src, name):
    """Return {key: svg_string} for `const NAME={...}` in the mock script."""
    m = re.search(r"const\s+" + name + r"\s*=\s*\{", src)
    if not m:
        raise ParseError("const %s={ not found" % name)
    i, depth, quote = m.end(), 1, None
    start = i
    while i < len(src) and depth:
        c = src[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "'\"`":
            quote = c
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        i += 1
    if depth:
        raise ParseError("unterminated object %s" % name)
    body = src[start:i - 1]
    out = {}
    for km in re.finditer(r"([A-Za-z_]\w*)\s*:\s*(['\"`])((?:\\.|(?!\2).)*)\2", body, re.S):
        out[km.group(1)] = km.group(3).replace("\\'", "'").replace('\\"', '"')
    if not out:
        raise ParseError("object %s is empty" % name)
    return out


def ai_css_rules(src):
    """Parse `.ai ...{...}` rules: list of (class or None, {prop: value})."""
    rules = []
    for m in re.finditer(r"\.ai((?:\s+\.[\w-]+)?)\s*\{([^}]*)\}", src):
        cls = m.group(1).strip().lstrip(".") or None
        props = {}
        for decl in m.group(2).split(";"):
            if ":" in decl:
                k, v = decl.split(":", 1)
                props[k.strip()] = v.strip()
        rules.append((cls, props))
    if not any(c is None for c, _ in rules):
        raise ParseError(".ai base CSS rule not found")
    return rules


def num(src, pattern, default):
    m = re.search(pattern, src)
    return float(m.group(1)) if m else default


def parse_mock(path):
    src = open(path, encoding="utf-8").read()
    data = {
        "IC": js_object(src, "IC"), "AI": js_object(src, "AI"), "TG": js_object(src, "TG"),
        "SG": js_object(src, "SG"), "SGB": js_object(src, "SGB"),
        "rules": ai_css_rules(src),
        "ic_sw": num(src, r"const\s+ic\s*=\s*\(\s*n\s*,\s*s\s*=\s*\d+\s*,\s*sw\s*=\s*([\d.]+)", 2.5),
    }
    m = re.search(r"s<=24\?([\d.]+):s<=36\?([\d.]+):([\d.]+)", src)
    data["ai_sw"] = {24: float(m.group(1)), 36: float(m.group(2)), 64: float(m.group(3))} if m else \
        {24: 4.4, 36: 3.6, 64: 3.0}
    return data


def parse_mock_retry(path, tries=10, delay=3.0):
    for n in range(tries):
        try:
            return parse_mock(path)
        except (ParseError, OSError) as e:
            print("gen-icons: parse failed (%s); mock may be mid-edit, retry %d/%d" % (e, n + 1, tries),
                  file=sys.stderr)
            time.sleep(delay)
    sys.exit("gen-icons: giving up parsing %s" % path)


def rsvg(svg, px, h=None):
    p = subprocess.run(["rsvg-convert", "-w", str(px), "-h", str(h or px), "-f", "png"],
                       input=svg.encode(), capture_output=True)
    if p.returncode:
        raise ParseError("rsvg-convert failed: %s" % p.stderr.decode(errors="replace"))
    return Image.open(io.BytesIO(p.stdout)).convert("RGBA")


def mono_mask(body, px, vb, root_attrs):
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d" '
           'color="#FFFFFF" %s>%s</svg>') % (px, px, vb, vb, root_attrs, body)
    return bytes(rsvg(svg, px).getchannel("A").tobytes())


def status_masks(d):
    """SG entries -> [(set, enum, w, layer, w, h, rle)], one per scale of the family box."""
    out = []
    for name, body in d["SG"].items():
        fam = next((f for f in d["SGB"] if name.startswith(f)), None)
        if fam is None or fam not in SG_SCALES:
            raise ParseError("status glyph %s has no box in SGB / SG_SCALES" % name)
        vw, vh = (float(v) for v in d["SGB"][fam].split())
        for sc in SG_SCALES[fam]:
            w, h = int(round(vw * sc)), int(round(vh * sc))
            svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %g %g" '
                   'preserveAspectRatio="none" color="#FFFFFF" fill="currentColor">%s</svg>') % (w, h, vw, vh, body)
            out.append(("SPRITE_SET_STATUS", "STATUS_" + cname(name), w, 0, w, h,
                        rle(bytes(rsvg(svg, w, h).getchannel("A").tobytes()))))
    return out


def ai_roles(rules, classes):
    """Return (fill_family, accent_family) used by an icon's class list."""
    fill, accent = set(), set()
    var_of = lambda v: re.match(r"var\(--([\w-]+)\)", v or "")
    for cls_set in classes:
        props = {}
        for c, pr in rules:
            if c is None or c in cls_set:
                props.update(pr)
        for key in ("fill", "stroke"):
            m = var_of(props.get(key))
            if not m:
                continue
            if m.group(1) not in VAR_ROLE:
                raise ParseError("unknown CSS var --%s in .ai rules" % m.group(1))
            role, fam = VAR_ROLE[m.group(1)]
            (fill if role == "fill" else accent if role == "accent" else set()).add(fam)
    if len(fill) > 1 or len(accent) > 1:
        raise ParseError("icon mixes fill %s / accent %s families; add layers" % (fill, accent))
    return (fill.pop() if fill else "NONE"), (accent.pop() if accent else "NONE")


def ai_render(body, px, sw, rules, role_rgb):
    css = []
    for cls, props in rules:
        sel = ".ai" if cls is None else ".ai ." + cls
        decl = []
        for k, v in props.items():
            m = re.match(r"var\(--([\w-]+)\)", v)
            if m:
                if m.group(1) not in VAR_ROLE:
                    raise ParseError("unknown CSS var --%s" % m.group(1))
                v = role_rgb[VAR_ROLE[m.group(1)][0]]
            decl.append("%s:%s" % (k, v))
        css.append("%s{%s}" % (sel, ";".join(decl)))
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" class="ai" width="%d" height="%d" viewBox="0 0 48 48" '
           'style="stroke-width:%s"><style>%s</style>%s</svg>') % (px, px, sw, "".join(css), body)
    return [list(ch.tobytes()) for ch in rsvg(svg, px).split()]


def ai_layers(body, px, sw, rules):
    r, g, b, a = ai_render(body, px, sw, rules, ROLE_RGB)
    dr, _, _, da = ai_render(body, px, sw, rules, DETAIL_RGB)
    out = {k: bytearray(px * px) for k in LAYERS}
    for i in range(px * px):
        al = a[i] / 255.0
        c_det = min(dr[i] / 255.0 * da[i] / 255.0, r[i] / 255.0 * al)
        cov = (("detail", c_det), ("ink", r[i] / 255.0 * al - c_det),
               ("accent", b[i] / 255.0 * al), ("fill", g[i] / 255.0 * al))
        # visible coverage -> layer alpha for over-compositing, top layer first
        rem = 1.0
        for k, c in cov:
            v = c / rem if rem > 1e-3 else (1.0 if c > 0 else 0.0)
            rem -= c
            out[k][i] = max(0, min(255, int(round(v * 255))))
    return {k: bytes(v) for k, v in out.items()}


def rle(mask):
    out, i, n = bytearray(), 0, len(mask)
    while i < n:
        v = mask[i]
        if v in (0, 255):
            j = i
            while j < n and mask[j] == v and j - i < 255:
                j += 1
            out += bytes((v, j - i))
            i = j
        else:
            out.append(v)
            i += 1
    return bytes(out)


def unrle(data, n):
    out, i = bytearray(), 0
    while i < len(data):
        v = data[i]
        if v in (0, 255):
            out += bytes([v]) * data[i + 1]
            i += 2
        else:
            out.append(v)
            i += 1
    assert len(out) == n
    return bytes(out)


def cname(s):
    return re.sub(r"\W", "_", s).upper()


def app_masks(d, name, masks, meta):
    body = d["AI"][name]
    classes = [set(m.group(1).split()) for m in re.finditer(r'class="([^"]*)"', body)] + [set()]
    fill, accent = ai_roles(d["rules"], classes)
    meta.append(("APPICON_" + cname(name), fill, accent))
    for px in AI_SIZES:
        lay = ai_layers(body, px, d["ai_sw"].get(px, 3.0), d["rules"])
        for li, ln in enumerate(LAYERS):
            if any(lay[ln]):
                masks.append(("SPRITE_SET_APP", "APPICON_" + cname(name), px, li, px, px, rle(lay[ln])))


def read_c(path):
    """The masks and app icon colours of an icon_data.c written by write_c()."""
    src = open(path).read()
    blob = bytes(int(v) for v in re.search(r"icon_rle\[ICON_RLE_BYTES\] = \{(.*?)\};", src, re.S).group(1).split(",") if v.strip())
    masks = [(st, en, int(w), int(la), int(w), int(h), blob[int(o):int(o) + int(n)]) for st, la, w, h, en, o, n in
             re.findall(r"\{(SPRITE_SET_\w+),(\d+),(\d+),(\d+),(\w+),(\d+),(\d+)\}", src)]
    return masks, re.findall(r"\[(APPICON_\w+)\] = \{APPICON_FILL_(\w+), APPICON_ACCENT_(\w+)\}", src)


def add_app(mock, out_dir, name):
    d = parse_mock_retry(mock)
    masks, meta = read_c(os.path.join(out_dir, "icon_data.c"))
    if any(m[0] == "APPICON_" + cname(name) for m in meta):
        sys.exit("gen-icons: %s is already there" % name)
    app_masks(d, name, masks, meta)
    write_c(out_dir, d, masks, meta)
    return d, masks, meta


def generate(mock, out_dir):
    d = parse_mock_retry(mock)
    ic_attrs = ('fill="none" stroke="currentColor" stroke-width="%s" stroke-linecap="round" '
                'stroke-linejoin="round"') % d["ic_sw"]
    masks = []      # (set, enum_name, size, layer, w, h, rle)
    for name, body in d["IC"].items():
        for px in IC_SIZES:
            masks.append(("SPRITE_SET_ICON", "ICON_" + cname(name), px, 0, px, px,
                          rle(mono_mask(body, px, 24, ic_attrs))))
    for name, body in d["TG"].items():
        for px in TG_SIZES:
            masks.append(("SPRITE_SET_GLYPH", "GLYPH_" + cname(name), px, 0, px, px,
                          rle(mono_mask(body, px, 24, 'fill="currentColor"'))))
    masks += status_masks(d)
    meta = []
    for name in d["AI"]:
        app_masks(d, name, masks, meta)
    write_c(out_dir, d, masks, meta)
    return d, masks, meta


HDR = "/* GENERATED by scripts/gen-icons.py from docs/pocketos-v3-te-mock.html. Do not edit. */\n"


def write_c(out_dir, d, masks, meta):
    h = [HDR, "#pragma once\n\n#include <stdint.h>\n\n",
         "enum { SPRITE_SET_ICON = 0, SPRITE_SET_GLYPH = 1, SPRITE_SET_APP = 2, SPRITE_SET_STATUS = 3 };\n",
         "/* App icon layers, drawn back to front. */\n",
         "enum { APPICON_LAYER_FILL = 0, APPICON_LAYER_ACCENT = 1, APPICON_LAYER_INK = 2, APPICON_LAYER_DETAIL = 3,\n"
         "       APPICON_LAYER_COUNT = 4 };   /* INK = outline (icon_line), DETAIL = marks on the body (icon_ink) */\n",
         "/* Accent family: BLUE=accent, GREEN=esc, YELLOW=play, RED=danger, GREEN_INK=icon_esc. */\n",
         "typedef enum { %s, APPICON_ACCENT_COUNT } appicon_accent_t;\n" %
         ", ".join("APPICON_ACCENT_%s" % a for a in ACCENTS),
         "/* Fill family: WHITE=icon_body (.fw), SAGE=surface_2 (.fs). */\n",
         "typedef enum { %s } appicon_fill_t;\n\n" % ", ".join("APPICON_FILL_%s" % f for f in FILLS)]
    for title, keys in (("utility icons (24-unit grid, tinted)", d["IC"]),
                        ("transport glyphs (filled, tinted)", d["TG"]),
                        ("status glyphs (own box per family, one tintable mask each)", d["SG"]),
                        ("app icons (48-unit grid, layered)", d["AI"])):
        pre = {"utility": "ICON_", "transport": "GLYPH_", "status": "STATUS_", "app": "APPICON_"}[title.split()[0]]
        h.append("/* %s */\ntypedef enum {\n" % title)
        h += ["    %s%s,\n" % (pre, cname(k)) for k in keys]
        h.append("    %sCOUNT\n} %s_id_t;\n\n" % (pre, pre.rstrip("_").lower()))
    h += ["typedef struct {\n    uint8_t  set, layer, w, h;\n    uint16_t id;\n",
          "    uint32_t off, len;   /* RLE bytes in icon_rle[] */\n} icon_mask_t;\n\n",
          "typedef struct { uint8_t fill, accent; } appicon_meta_t;\n\n",
          "#define ICON_MASK_COUNT %d\n" % len(masks),
          "#define ICON_RLE_BYTES %d\n" % sum(len(m[6]) for m in masks),
          "extern const uint8_t        icon_rle[ICON_RLE_BYTES];\n",
          "extern const icon_mask_t    icon_masks[ICON_MASK_COUNT];\n",
          "extern const appicon_meta_t appicon_meta[APPICON_COUNT];\n"]
    blob = b"".join(m[6] for m in masks)
    c = [HDR, "/* RLE: 0x00 n = n zero px, 0xFF n = n opaque px, other bytes literal. */\n",
         '#include "core/icon_data.h"\n\n', "const uint8_t icon_rle[ICON_RLE_BYTES] = {\n"]
    CH = 24000
    for i in range(0, len(blob), CH):
        c.append(",".join(str(b) for b in blob[i:i + CH]) + ",\n")
    c.append("};\n\nconst icon_mask_t icon_masks[ICON_MASK_COUNT] = {\n")
    off, row = 0, []
    for (st, en, px, layer, w, hh, data) in masks:
        row.append("{%s,%d,%d,%d,%s,%d,%d}" % (st, layer, w, hh, en, off, len(data)))
        off += len(data)
        if len(row) == 6:
            c.append("    " + ",".join(row) + ",\n")
            row = []
    if row:
        c.append("    " + ",".join(row) + ",\n")
    c.append("};\n\nconst appicon_meta_t appicon_meta[APPICON_COUNT] = {\n")
    c += ["    [%s] = {APPICON_FILL_%s, APPICON_ACCENT_%s},\n" % m for m in meta]
    c.append("};\n")
    for fn, lines in (("icon_data.h", h), ("icon_data.c", c)):
        text = "".join(lines)
        if text.count("\n") > 400:
            sys.exit("gen-icons: %s would exceed 400 lines" % fn)
        with open(os.path.join(out_dir, fn), "w") as f:
            f.write(text)
    print("gen-icons: %d masks, %d RLE bytes (%d raw) -> %s" % (
        len(masks), len(blob), sum(m[4] * m[5] for m in masks), out_dir))


def proof(masks, path):
    """Preview of decoded masks (dev aid; the real proof is rendered by the C sprite code)."""
    cols, cell = 16, 72
    rows = (len(masks) + cols - 1) // cols
    im = Image.new("RGB", (cols * cell, rows * cell), (240, 240, 236))
    for i, (_, _, px, _, w, h, data) in enumerate(masks):
        a = Image.frombytes("L", (w, h), unrle(data, w * h))
        im.paste((20, 20, 20), ((i % cols) * cell + 4, (i // cols) * cell + 4), a)
    im.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--mock", default=os.path.join(ROOT, "docs/pocketos-v3-te-mock.html"))
    ap.add_argument("--out-dir", default=os.path.join(ROOT, "frontend/src/core"))
    ap.add_argument("--proof", help="also write a PNG contact sheet of the decoded masks")
    ap.add_argument("--add", metavar="APP", help="only draw this new app icon")
    a = ap.parse_args()
    _, masks, _ = add_app(a.mock, a.out_dir, a.add) if a.add else generate(a.mock, a.out_dir)
    if a.proof:
        proof(masks, a.proof)


if __name__ == "__main__":
    main()
