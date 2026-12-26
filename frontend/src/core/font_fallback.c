/* SPDX-License-Identifier: AGPL-3.0-only */
/* CJK fallback face for core/font_cache.c: a code point the slot's own face
 * lacks (FT_Get_Char_Index == 0) is drawn from Noto Sans CJK SC Regular (SIL
 * OFL 1.1; Simplified + Traditional Chinese, Japanese kana / kanji, Korean
 * Hangul) at the same pixel size and on the same baseline. The face is opened
 * on the first glyph that needs it, so Latin-only use never touches the 16 MB
 * file; FreeType maps it, so only the pages of glyphs actually drawn are read.
 * The file lives on the SD card data partition, not the rootfs (too small):
 * /usr/share/pocketos/fonts/ (rootfs, pocketos-font-cjk) or <POCKET_FILES_ROOT or /mnt/SD1>/.pocketos/fonts/
 * by os/package/pocketos-font-cjk; no file there = CJK draws nothing, as before.
 * One Regular face serves every style: SemiBold / Medium / Bold are
 * emboldened outlines, italics reuse the slot's shear. Also: the UTF-8 decoder
 * and the CJK line-break rule shared by core/font.c and the reader layout. */
#include "core/font_priv.h"

#include FT_OUTLINE_H
#include <stdio.h>
#include <stdlib.h>

#define CJK_FILE "NotoSansCJKsc-Regular.otf"

static const char *k_cjk_paths[] = {
    "/usr/share/pocketos/fonts/" CJK_FILE,                   /* device: rootfs (pocketos-font-cjk) */
    "assets/fonts/" CJK_FILE,                                /* desktop: scripts/fetch-cjk-font.sh */
    "frontend/assets/fonts/" CJK_FILE,
    /* desktop previews without the bundled file */
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
    "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc",
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
    NULL
};

static FT_Face cjk_face(font_ctx_t *ctx) {
    if (ctx->cjk || ctx->cjk_tried) return ctx->cjk;
    ctx->cjk_tried = 1;
    const char *env = getenv("POCKETOS_FONT_CJK");
    if (env && env[0] && FT_New_Face(ctx->ft, env, 0, &ctx->cjk) != 0) ctx->cjk = NULL;
    const char *root = getenv("POCKET_FILES_ROOT");
    char sd[512];
    snprintf(sd, sizeof(sd), "%s/.pocketos/fonts/" CJK_FILE, root && root[0] ? root : "/mnt/SD1");
    if (!ctx->cjk && FT_New_Face(ctx->ft, sd, 0, &ctx->cjk) != 0) ctx->cjk = NULL;
    for (int i = 0; !ctx->cjk && k_cjk_paths[i]; ++i)
        if (FT_New_Face(ctx->ft, k_cjk_paths[i], 0, &ctx->cjk) != 0) ctx->cjk = NULL;
    if (!ctx->cjk) fprintf(stderr, "[font] no CJK fallback face found\n");
    return ctx->cjk;
}

void font_fb_quit(font_ctx_t *ctx) {
    if (ctx && ctx->cjk) FT_Done_Face(ctx->cjk);
    if (ctx) { ctx->cjk = NULL; ctx->cjk_tried = 0; }
}

int font_fb_pick(font_ctx_t *ctx, int slot, unsigned id) {
    if ((id & FG_INDEX) || id < 0x80 || !ctx->face[slot]) return 0;
    if (FT_Get_Char_Index(ctx->face[slot], (FT_ULong)id)) return 0;
    FT_Face f = cjk_face(ctx);
    return f && FT_Get_Char_Index(f, (FT_ULong)id) != 0;
}

/* Extra stroke per style, in 1/1000 em (Noto CJK Regular is ~400). */
static int embolden_milli(int slot) {
    switch (slot) {
    case FS_BOLD: case FS_BI: case FS_SB: return 40;
    case FS_SEMI: case FS_PX: return 26;
    case FS_MED: return 12;
    default: return 0;
    }
}

FT_GlyphSlot font_fb_load(font_ctx_t *ctx, int slot, int px, unsigned cp) {
    FT_Face f = cjk_face(ctx);
    if (!f) return NULL;
    if (ctx->cjk_px != px) {
        FT_Set_Pixel_Sizes(f, 0, (FT_UInt)px);
        ctx->cjk_px = px;
    }
    /* Same shear as the slot's own face (x += 0.21 * y on the italic slots). */
    FT_Matrix shear = {0x10000, 0x3600, 0, 0x10000};
    FT_Set_Transform(f, (slot == FS_BI || slot == FS_IT || slot == FS_SI) ? &shear : NULL, NULL);
    if (FT_Load_Char(f, (FT_ULong)cp, FT_LOAD_DEFAULT | FT_LOAD_NO_BITMAP) != 0) return NULL;
    FT_GlyphSlot g = f->glyph;
    int milli = embolden_milli(slot);
    if (milli && g->format == FT_GLYPH_FORMAT_OUTLINE) {
        FT_Pos s = (FT_Pos)px * 64 * milli / 1000;   /* 26.6; advance stays the em */
        FT_Outline_EmboldenXY(&g->outline, s, s);
    }
    if (g->format != FT_GLYPH_FORMAT_BITMAP && FT_Render_Glyph(g, FT_RENDER_MODE_NORMAL) != 0) return NULL;
    return g;
}

unsigned font_utf8_next(const char **pp) {
    const unsigned char *s = (const unsigned char *)*pp;
    unsigned cp = s[0];
    int n = 0;
    if (!cp) return 0;
    if (cp >= 0xF8) { *pp = (const char *)s + 1; return '?'; }
    if (cp >= 0xF0) { cp &= 0x07; n = 3; }
    else if (cp >= 0xE0) { cp &= 0x0F; n = 2; }
    else if (cp >= 0xC0) { cp &= 0x1F; n = 1; }
    else if (cp >= 0x80) { *pp = (const char *)s + 1; return '?'; }
    for (int i = 1; i <= n; ++i) {
        if ((s[i] & 0xC0) != 0x80) { *pp = (const char *)s + i; return '?'; }   /* stops at a NUL too */
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *pp = (const char *)s + n + 1;
    return cp;
}

/* Han, kana and CJK punctuation / fullwidth forms: lines may break between
 * them without a space. Hangul is written with spaces and wraps by word. */
static int wide(unsigned c) {
    return (c >= 0x2E80 && c <= 0x2FDF) || (c >= 0x3000 && c <= 0x30FF) || (c >= 0x31F0 && c <= 0x31FF) ||
           (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
           (c >= 0xFE30 && c <= 0xFE4F) || (c >= 0xFF00 && c <= 0xFF60) || (c >= 0x20000 && c <= 0x3FFFF);
}

/* Never at the start of a line (closing marks, small kana, prolonged sound). */
static int no_start(unsigned c) {
    switch (c) {
    case 0x3001: case 0x3002: case 0x3009: case 0x300B: case 0x300D: case 0x300F: case 0x3011:
    case 0x3015: case 0x3017: case 0x3019: case 0x301B: case 0x30FB: case 0x30FC: case 0x3005:
    case 0x309D: case 0x309E: case 0x30FD: case 0x30FE: case 0xFF01: case 0xFF09: case 0xFF0C:
    case 0xFF0E: case 0xFF1A: case 0xFF1B: case 0xFF1F: case 0xFF3D: case 0xFF5D: case 0xFF60:
    case 0x2019: case 0x201D: case 0x2026: case ')': case ']': case '}': case ',': case '.':
    case '!': case '?': case ':': case ';':
        return 1;
    default:
        return (c >= 0x3041 && c <= 0x3043 && (c & 1)) || c == 0x3063 || c == 0x3083 || c == 0x3085 ||
               c == 0x3087 || ((c >= 0x30A1 && c <= 0x30A9) && (c & 1)) || c == 0x30C3 || c == 0x30E3 ||
               c == 0x30E5 || c == 0x30E7;
    }
}

/* Never at the end of a line (opening brackets and quotes). */
static int no_end(unsigned c) {
    switch (c) {
    case 0x3008: case 0x300A: case 0x300C: case 0x300E: case 0x3010: case 0x3014: case 0x3016:
    case 0x3018: case 0x301A: case 0xFF08: case 0xFF3B: case 0xFF5B: case 0xFF5F: case 0x2018:
    case 0x201C: case '(': case '[': case '{':
        return 1;
    default:
        return 0;
    }
}

int font_can_break(unsigned prev, unsigned next) {
    if (!prev || !next || !(wide(prev) || wide(next))) return 0;
    return !no_start(next) && !no_end(prev);
}
