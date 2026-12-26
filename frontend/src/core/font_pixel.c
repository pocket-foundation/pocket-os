/* SPDX-License-Identifier: AGPL-3.0-only */
/* EXPERIMENT: a pixel "display" face for Console UI accents (see core/font.h).
 * Off unless POCKETOS_FONT_PIXEL names a face; then FS_PX holds it and
 * font_disp() hands FONT_PIXEL to the call sites whose role is enabled.
 * Grid faces (every outline point on a whole grid pixel) are sized with an exact
 * FreeType scale so one grid pixel is k screen pixels, and rendered 1-bit
 * without hinting: square, sharp pixels and whole-pixel advances. The fonts are
 * SIL OFL 1.1 (licences next to them in assets/fonts/pixel/). */
#include "core/font_priv.h"
#include "core/ui.h"

#include FT_MULTIPLE_MASTERS_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *name, *file;
    int unit;      /* font units per grid pixel; 0 = pixel-styled outlines (anti-aliased) */
    int weight;    /* wght for variable faces, 0 = default */
    int bold;      /* 1 = pixel bold allowed (2 px counters survive the smear; 1 px ones fill in) */
} pixel_face_t;

static const pixel_face_t k_faces[] = {
    {"departure",  "DepartureMono-Regular.otf",  50,   0, 0},   /* 11 px em, cap 8, monospaced */
    {"silkscreen", "Silkscreen-Regular.ttf",    125,   0, 0},   /* 8 px em, cap 5, caps only */
    {"jersey",     "Jersey10-Regular.ttf",       75,   0, 1},   /* cap 10, condensed */
    {"press2p",    "PressStart2P-Regular.ttf",  125,   0, 0},   /* 8 px em, cap 7, arcade */
    {"micro5",     "Micro5-Regular.ttf",        150,   0, 0},   /* 11 px em, cap 5 */
    {"pixelify",   "PixelifySans-Variable.ttf",   0, 500, 1},   /* pixel-styled, wght 400-700 */
};
#define N_FACES ((int)(sizeof(k_faces) / sizeof(k_faces[0])))

/* Inter's cap height (1490 / 2048 em) and the 20 px floor's cap, in 1/1000 px. */
#define INTER_CAP 7275
#define FLOOR_CAP 14550

static const char *k_roles[FD_COUNT] = {"clock", "greeting", "title", "keys", "battery",
                                        "time", "cc", "sticker", "system"};

static unsigned parse_roles(const char *s) {
    if (!s || !s[0]) return (1u << FD_COUNT) - 1u;
    unsigned m = 0;
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", s);
    for (char *t = strtok(buf, ", "); t; t = strtok(NULL, ", "))
        for (int i = 0; i < FD_COUNT; ++i)
            if (!strcmp(t, k_roles[i])) m |= 1u << i;
    return m;
}

void font_pixel_init(font_ctx_t *ctx) {
    const char *want = getenv("POCKETOS_FONT_PIXEL");
    if (!ctx || !want || !want[0]) return;
    const pixel_face_t *pf = NULL;
    for (int i = 0; i < N_FACES; ++i)
        if (!strcmp(want, k_faces[i].name)) pf = &k_faces[i];
    if (!pf) { fprintf(stderr, "[font] unknown POCKETOS_FONT_PIXEL '%s'\n", want); return; }
    static const char *dirs[] = {"/usr/share/pocketos/fonts/pixel", "assets/fonts/pixel",
                                 "frontend/assets/fonts/pixel", NULL};
    FT_Face face = NULL;
    for (int i = 0; dirs[i] && !face; ++i) {
        char p[256];
        snprintf(p, sizeof(p), "%s/%s", dirs[i], pf->file);
        if (FT_New_Face(ctx->ft, p, 0, &face) != 0) face = NULL;
    }
    if (!face) { fprintf(stderr, "[font] pixel face %s not found\n", pf->file); return; }
    if (pf->weight && FT_HAS_MULTIPLE_MASTERS(face)) {
        FT_MM_Var *mm = NULL;
        if (FT_Get_MM_Var(face, &mm) == 0 && mm) {
            FT_Fixed c[4] = {0};
            FT_UInt n = mm->num_axis < 4 ? mm->num_axis : 4;
            for (FT_UInt i = 0; i < n; ++i)
                c[i] = mm->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't') ? (FT_Fixed)pf->weight << 16 : mm->axis[i].def;
            FT_Set_Var_Design_Coordinates(face, n, c);
            FT_Done_MM_Var(ctx->ft, mm);
        }
    }
    if (FT_Load_Char(face, 'H', FT_LOAD_NO_SCALE) != 0 || face->glyph->metrics.height <= 0) {
        FT_Done_Face(face);
        return;
    }
    long cap = face->glyph->metrics.height;
    ctx->px_unit = pf->unit;
    ctx->px_upem = face->units_per_EM;
    ctx->px_cap = pf->unit ? (int)((cap + pf->unit / 2) / pf->unit) : (int)cap;
    if (ctx->px_cap < 1) ctx->px_cap = 1;
    ctx->px_roles = parse_roles(getenv("POCKETOS_FONT_PIXEL_USE"));
    const char *all = getenv("POCKETOS_FONT_PIXEL_ALL");
    ctx->px_all = all && all[0] == '1';
    const char *bold = getenv("POCKETOS_FONT_PIXEL_BOLD");
    ctx->px_bold = pf->bold && !(bold && bold[0] == '0');
    ctx->face[FS_PX] = face;
    fprintf(stderr, "[font] pixel face %s (grid unit %d, cap %d)\n", pf->name, pf->unit, ctx->px_cap);
}

int font_disp(const font_ctx_t *ctx, int role, int style) {
    if (!ctx || !ctx->face[FS_PX] || role < 0 || role >= FD_COUNT) return style;
    if (!(ctx->px_roles & (1u << role)) || !ui_console()) return style;
    return (style == FONT_BOLD || style == FONT_SEMIBOLD || style == FONT_BOLD_ITALIC) ? FONT_PIXEL_BOLD : FONT_PIXEL;
}

int font_pixel_bold(const font_ctx_t *ctx, int style, int cpx) {
    int bold = style == FONT_PIXEL_BOLD ||
               (ctx->px_all && (style == FONT_BOLD || style == FONT_SEMIBOLD || style == FONT_BOLD_ITALIC));
    if (!bold || !ctx->px_bold) return 0;
    if (ctx->px_unit) return cpx;                                       /* one grid pixel */
    int e = (int)(((long)cpx * ctx->px_cap / ctx->px_upem + 3) / 7);   /* ~cap / 7 (Pixelify grid) */
    return e < 1 ? 1 : e;
}

int font_pixel_px(const font_ctx_t *ctx, int slot, int px) {
    if (slot != FS_PX) return px;
    long want = (long)px * INTER_CAP / 10;   /* Inter's cap at px, 1/1000 px */
    if (want < FLOOR_CAP) want = FLOOR_CAP;
    if (ctx->px_unit) {   /* whole grid scale k: cap = k * px_cap */
        long c = (long)ctx->px_cap * 1000;
        long k = (want + c / 2) / c, kmin = (FLOOR_CAP + c - 1) / c;
        return (int)(k < kmin ? kmin : (k < 1 ? 1 : k));
    }
    return (int)((want * ctx->px_upem / ctx->px_cap + 500) / 1000);
}

void font_pixel_size(font_ctx_t *ctx, int cpx) {
    FT_Face f = ctx->face[FS_PX];
    if (!ctx->px_unit) { FT_Set_Pixel_Sizes(f, 0, (FT_UInt)cpx); return; }
    /* 16.16 scale from font units to 26.6 px: one grid pixel = cpx px exactly. */
    FT_Long s = (FT_Long)(((double)cpx * 64.0 * 65536.0) / ctx->px_unit + 0.5);
    FT_Size_RequestRec req = {FT_SIZE_REQUEST_TYPE_SCALES, s, s, 0, 0};
    FT_Request_Size(f, &req);
}

int font_pixel_load_flags(const font_ctx_t *ctx) {
    if (!ctx->px_unit) return FT_LOAD_RENDER;
    return FT_LOAD_RENDER | FT_LOAD_NO_HINTING | FT_LOAD_MONOCHROME | FT_LOAD_TARGET_MONO;
}
