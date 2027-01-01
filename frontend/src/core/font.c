/* SPDX-License-Identifier: AGPL-3.0-only */
/* Text: FreeType faces + cached glyph textures (core/font_cache.c). Every
 * draw / measure / ellipsis / wrap / tnum path reads cached metrics, so a
 * steady frame does no rasterising and creates no textures. */
#include "core/font_priv.h"
#include "core/ui.h"

#include FT_MULTIPLE_MASTERS_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FT_Face try_load_face(FT_Library ft, const char **paths) {
    for (int i = 0; paths[i]; ++i) {
        FT_Face face = NULL;
        if (FT_New_Face(ft, paths[i], 0, &face) == 0) return face;
    }
    return NULL;
}

static void set_var_weight(FT_Face face, long weight) {
    if (!face || !FT_HAS_MULTIPLE_MASTERS(face)) return;
    FT_MM_Var *mm = NULL;
    if (FT_Get_MM_Var(face, &mm) != 0 || !mm) return;
    FT_Fixed coords[4] = {0};
    FT_UInt n = mm->num_axis < 4 ? mm->num_axis : 4;
    for (FT_UInt i = 0; i < n; ++i) {
        coords[i] = mm->axis[i].def;
        if (mm->axis[i].tag == FT_MAKE_TAG('w', 'g', 'h', 't')) coords[i] = weight << 16;
    }
    FT_Set_Var_Design_Coordinates(face, n, coords);
    FT_Done_MM_Var(face->glyph->library, mm);
}

/* Style -> loaded face slot (SemiBold / Medium / Italic fall back to Bold). */
static int pick_slot(const font_ctx_t *ctx, int style) {
    if (!ctx) return -1;
    if (ctx->face[FS_PX] && (style == FONT_PIXEL || style == FONT_PIXEL_BOLD || (ctx->px_all && ui_console() && style != FS_SERIF &&
                                                     style != FS_SI && style != FS_SB)))
        return FS_PX;   /* experimental pixel face (core/font_pixel.c) */
    if (style == FONT_MONO) return ctx->face[FS_MONO] ? FS_MONO : ctx->face[FS_MED] ? FS_MED : FS_BOLD;
    if (style >= FS_SERIF && style <= FS_SB && ctx->face[style]) return style;
    if ((style == FS_SI || style == FS_SB) && ctx->face[FS_SERIF]) return FS_SERIF;
    if (style == FS_IT && ctx->face[FS_REG]) return FS_REG;
    if (ctx->face[FS_BOLD]) return FS_BOLD;
    return ctx->face[FS_REG] ? FS_REG : -1;
}

/* Inter / Literata keep glyph names: map 0-9 to "zero.tf".."nine.tf". */
static void find_tabular(font_ctx_t *ctx, int slot) {
    static const char *names[10] = {"zero.tf", "one.tf", "two.tf", "three.tf", "four.tf",
                                    "five.tf", "six.tf", "seven.tf", "eight.tf", "nine.tf"};
    FT_Face f = ctx->face[slot];
    if (!f || !FT_HAS_GLYPH_NAMES(f)) return;
    FT_UInt ids[10];
    for (int d = 0; d < 10; ++d)
        if (!(ids[d] = FT_Get_Name_Index(f, names[d]))) return;
    memcpy(ctx->tf[slot], ids, sizeof(ids));
}

/* The smooth letters of the interface: Geist in the new look, Space Grotesk in Classic UI. */
static void load_sans(font_ctx_t *ctx) {
    static const char *const geist[] = {"/usr/share/pocketos/fonts/Geist.ttf", "assets/fonts/Geist.ttf", "frontend/assets/fonts/Geist.ttf"};
    static const char *const mono[] = {"/usr/share/pocketos/fonts/GeistMono.ttf", "assets/fonts/GeistMono.ttf", "frontend/assets/fonts/GeistMono.ttf", NULL};
    const char *inter_paths[] = {
        NULL, NULL, NULL,   /* geist, when it is wanted */
        "/usr/share/pocketos/fonts/SpaceGrotesk.ttf",
        "assets/fonts/SpaceGrotesk.ttf",
        "frontend/assets/fonts/SpaceGrotesk.ttf",
        "/usr/share/pocketos/fonts/Inter-Regular.ttf",
        "assets/fonts/Inter-Regular.ttf",
        "frontend/assets/fonts/Inter-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", NULL
    };
    const char **sans = inter_paths + 3;
    ctx->look = ui_dots();
    if (ctx->look) { memcpy(inter_paths, geist, sizeof(geist)); sans = inter_paths; }
    FT_Face *fc = ctx->face;
    fc[FS_BOLD] = try_load_face(ctx->ft, sans);
    fc[FS_REG]  = try_load_face(ctx->ft, sans);
    set_var_weight(fc[FS_BOLD], 700);
    set_var_weight(fc[FS_REG], 450);
    /* SemiBold / Medium only exist on the variable Inter face; static fallbacks
     * resolve to the bold face via pick_slot(). */
    if (fc[FS_BOLD] && FT_HAS_MULTIPLE_MASTERS(fc[FS_BOLD])) {
        fc[FS_SEMI] = try_load_face(ctx->ft, sans);
        fc[FS_MED]  = try_load_face(ctx->ft, sans);
        set_var_weight(fc[FS_SEMI], 600);
        set_var_weight(fc[FS_MED], 500);
    }
    /* Bundled Inter has no italic axis: shear a bold instance (x += 0.21 * y). */
    fc[FS_BI] = try_load_face(ctx->ft, sans);
    if (fc[FS_BI]) {
        set_var_weight(fc[FS_BI], 700);
        FT_Matrix shear = {0x10000, 0x3600, 0, 0x10000};
        FT_Set_Transform(fc[FS_BI], &shear, NULL);
    }
    fc[FS_IT] = try_load_face(ctx->ft, sans);
    if (fc[FS_IT]) {
        set_var_weight(fc[FS_IT], 450);
        FT_Matrix shear = {0x10000, 0x3600, 0, 0x10000};
        FT_Set_Transform(fc[FS_IT], &shear, NULL);
    }
    if (ctx->look && (fc[FS_MONO] = try_load_face(ctx->ft, (const char **)mono)) != NULL) set_var_weight(fc[FS_MONO], 500);
    if (!fc[FS_REG]) fc[FS_REG] = fc[FS_BOLD];
}

void font_look(font_ctx_t *ctx) {
    static const int own[] = {FS_BOLD, FS_REG, FS_SEMI, FS_MED, FS_BI, FS_IT, FS_MONO};
    if (!ctx || ctx->look == ui_dots()) return;
    fcache_flush(ctx->cache);
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); ++i) {
        int s = own[i], shared = 0;
        for (int j = 0; j < FS_COUNT; ++j) shared |= j != s && ctx->face[j] == ctx->face[s];
        if (ctx->face[s] && !shared) FT_Done_Face(ctx->face[s]);
        ctx->face[s] = NULL;
        ctx->cur_px[s] = 0;
        memset(ctx->tf[s], 0, sizeof(ctx->tf[s]));
    }
    load_sans(ctx);
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); ++i) find_tabular(ctx, own[i]);
}

font_ctx_t *font_init(void) {
    font_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return NULL;
    if (FT_Init_FreeType(&ctx->ft) != 0) { free(ctx); return NULL; }

    const char *serif_paths[] = {
        "/usr/share/pocketos/fonts/Literata-Regular.ttf",
        "assets/fonts/Literata-Regular.ttf",
        "frontend/assets/fonts/Literata-Regular.ttf",
        "/usr/share/fonts/noto/NotoSerif-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf", NULL
    };

    load_sans(ctx);
    FT_Face *fc = ctx->face;
    fc[FS_SERIF]    = try_load_face(ctx->ft, serif_paths);
    /* Reader emphasis: Literata italic (sheared) and bold (variable weight only). */
    fc[FS_SI] = try_load_face(ctx->ft, serif_paths);
    if (fc[FS_SI]) {
        FT_Matrix shear = {0x10000, 0x3600, 0, 0x10000};
        FT_Set_Transform(fc[FS_SI], &shear, NULL);
    }
    fc[FS_SB] = try_load_face(ctx->ft, serif_paths);
    if (fc[FS_SB] && FT_HAS_MULTIPLE_MASTERS(fc[FS_SB])) set_var_weight(fc[FS_SB], 700);
    else if (fc[FS_SB]) { FT_Done_Face(fc[FS_SB]); fc[FS_SB] = NULL; }
    if (!fc[FS_SERIF])    fc[FS_SERIF] = fc[FS_REG];
    font_pixel_init(ctx);   /* FS_PX: only with POCKETOS_FONT_PIXEL */
    for (int s = 0; s < FS_COUNT; ++s) find_tabular(ctx, s);
    ctx->cache = fcache_new();
    return ctx;
}

void font_quit(font_ctx_t *ctx) {
    if (!ctx) return;
    fcache_free(ctx->cache);
    for (int i = 0; i < FS_COUNT; ++i) {
        if (!ctx->face[i]) continue;
        int dup = 0;
        for (int j = 0; j < i; ++j) dup |= (ctx->face[j] == ctx->face[i]);
        if (!dup) FT_Done_Face(ctx->face[i]);
    }
    font_fb_quit(ctx);
    FT_Done_FreeType(ctx->ft);
    free(ctx);
}

void font_flush_cache(font_ctx_t *ctx) {
    if (ctx) fcache_flush(ctx->cache);
}

/* Decodes one UTF-8 code point and advances *p (invalid bytes map to '?'). */
static unsigned utf8_next(const unsigned char **p) {
    const char *q = (const char *)*p;
    unsigned cp = font_utf8_next(&q);   /* core/font_fallback.c */
    *p = (const unsigned char *)q;
    return cp;
}

static void blit(SDL_Renderer *r, const font_glyph_t *g, int x, int y, SDL_Color col) {
    if (!g->tex) return;
    SDL_SetTextureColorMod(g->tex, col.r, col.g, col.b);
    SDL_SetTextureAlphaMod(g->tex, col.a);
    SDL_Rect dr = {x + g->left, y - g->top, g->w, g->h};
    SDL_RenderCopy(r, g->tex, NULL, &dr);
}

/* Cached glyph; a glyph the pixel face lacks comes from Inter at the asked px
 * (*fb = 1: draw it on Inter's baseline). */
static const font_glyph_t *glyph(font_ctx_t *ctx, SDL_Renderer *r, int slot, int gpx, int px, unsigned id,
                                 int *fb) {
    const font_glyph_t *g = fcache_get(ctx, r, slot, gpx, id);
    *fb = 0;
    if (!g || !g->missing) return g;
    *fb = 1;
    return fcache_get(ctx, r, ctx->face[FS_SEMI] ? FS_SEMI : FS_BOLD, px, id);
}

/* Pixel face baseline: its 'H' centred where Inter's cap centre sits (kb_ty). */
static int px_baseline(font_ctx_t *ctx, int y, int px, int gpx) {
    const font_glyph_t *h = fcache_get(ctx, NULL, FS_PX, gpx, 'H');
    if (!h || !h->ok || h->missing) return y + px;
    return y + px - (int)(px * 0.3635 + 0.5) + h->top - h->h / 2;
}

/* Widest proportional digit (fallback tabular cell when a face lacks ".tf"). */
static int tnum_cell(font_ctx_t *ctx, int slot, int px) {
    int cell = fcache_cell_get(ctx->cache, slot, px);
    if (cell) return cell;
    for (unsigned c = '0'; c <= '9'; ++c) {
        const font_glyph_t *g = fcache_get(ctx, NULL, slot, px, c);
        if (g && g->adv > cell) cell = g->adv;
    }
    if (cell) fcache_cell_put(ctx->cache, slot, px, cell);
    return cell;
}

/* Lays out `len` bytes of text (len < 0: up to NUL). r == NULL measures only.
 * tnum: digits use tabular glyphs. track64: extra spacing between glyphs in
 * 1/64 px. Returns the advance width. */
static int run(font_ctx_t *ctx, SDL_Renderer *r, const char *text, long len, int x, int y,
               int px, int style, SDL_Color col, int tnum, int track64) {
    int slot = pick_slot(ctx, style);
    if (slot < 0 || !text || !text[0] || !len) return 0;
    const unsigned char *p = (const unsigned char *)text;
    const unsigned char *end = len < 0 ? NULL : p + len;
    int gpx = font_pixel_px(ctx, slot, px), fb = 0, emb = 0;
    if (slot == FS_PX) { track64 = 0; emb = font_pixel_bold(ctx, style, gpx); }   /* grid: no tracking */
    int cell = (tnum && !ctx->tf[slot][0]) ? tnum_cell(ctx, slot, gpx) + emb : 0;
    long pen = 0;
    int baseline = slot == FS_PX ? px_baseline(ctx, y, px, gpx) : y + px, first = 1;
    while (*p && (!end || p < end)) {
        unsigned cp = utf8_next(&p), id = cp;
        int digit = tnum && cp >= '0' && cp <= '9';
        if (digit && !cell) id = FG_INDEX | ctx->tf[slot][cp - '0'];
        const font_glyph_t *g = glyph(ctx, r, slot, gpx, px, id, &fb);
        if (!g || !g->ok) continue;
        if (!first) pen += track64;
        first = 0;
        int gx = x + (int)((pen + (pen >= 0 ? 32 : -32)) / 64);
        int e = fb ? 0 : emb, adv = (digit && cell) ? cell : g->adv + e;
        int bx = gx + ((digit && cell) ? (cell - g->adv - e) / 2 : 0);
        if (r) blit(r, g, bx, fb ? y + px : baseline, col);
        if (r && e) blit(r, g, bx + e, baseline, col);   /* pixel bold: the glyph again, one grid px right */
        pen += (long)adv * 64;
    }
    return (int)((pen + (pen >= 0 ? 32 : -32)) / 64);
}

static const SDL_Color k_none = {0, 0, 0, 0};

int font_measure(font_ctx_t *ctx, const char *text, int px_size, int style) {
    return run(ctx, NULL, text, -1, 0, 0, px_size, style, k_none, 0, 0);
}

int font_draw(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
              int x, int y, int px_size, int style, SDL_Color col) {
    return run(ctx, r, text, -1, x, y, px_size, style, col, 0, 0);
}

int font_draw_ellipsis(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                       int x, int y, int max_w, int px_size, int style, SDL_Color col) {
    int slot = pick_slot(ctx, style);
    if (!text || max_w <= 0 || slot < 0) return 0;
    int ell_w = run(ctx, NULL, "...", -1, 0, 0, px_size, style, k_none, 0, 0);
    /* One pass: remember the last code point boundary where prefix + "..." fits. */
    const unsigned char *s = (const unsigned char *)text, *p = s;
    long cut = 0;
    int w = 0, w_cut = 0, over = 0, gpx = font_pixel_px(ctx, slot, px_size), fb;
    int emb = slot == FS_PX ? font_pixel_bold(ctx, style, gpx) : 0;
    while (*p) {
        unsigned cp = utf8_next(&p);
        const font_glyph_t *g = glyph(ctx, r, slot, gpx, px_size, cp, &fb);
        if (g && g->ok) w += g->adv + (fb ? 0 : emb);
        if (w + ell_w <= max_w) { cut = (long)(p - s); w_cut = w; }
        if (w > max_w) { over = 1; break; }
    }
    if (!over) return run(ctx, r, text, -1, x, y, px_size, style, col, 0, 0);
    if (cut > 0) run(ctx, r, text, cut, x, y, px_size, style, col, 0, 0);
    return w_cut + run(ctx, r, "...", -1, x + w_cut, y, px_size, style, col, 0, 0);
}

int font_draw_center(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                     int cx, int y, int px_size, int style, SDL_Color col) {
    return font_draw(ctx, r, text, cx - font_measure(ctx, text, px_size, style) / 2, y, px_size, style, col);
}

int font_draw_right(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                    int rx, int y, int px_size, int style, SDL_Color col) {
    return font_draw(ctx, r, text, rx - font_measure(ctx, text, px_size, style), y, px_size, style, col);
}

int font_draw_wrapped(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                      int x, int y, int max_w, int px_size, int line_h,
                      int style, SDL_Color col) {
    if (!ctx || !text) return y;
    int cur_y = y, lw = 0;
    const char *ls = NULL, *le = NULL;   /* current line [ls, le) */
    const char *p = text;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char *ws = p;
        unsigned prev = 0;
        while (*p && *p != ' ' && *p != '\n') {   /* a word; CJK breaks between characters */
            const char *q = p;
            unsigned cp = font_utf8_next(&q);
            if (p != ws && font_can_break(prev, cp)) break;
            prev = cp; p = q;
        }
        int ww = run(ctx, NULL, ws, p - ws, 0, 0, px_size, style, k_none, 0, 0);
        if (!ls) { ls = ws; le = p; lw = ww; }
        else {
            int gap = run(ctx, NULL, le, ws - le, 0, 0, px_size, style, k_none, 0, 0);
            if (lw + gap + ww > max_w) {
                run(ctx, r, ls, le - ls, x, cur_y, px_size, style, col, 0, 0);
                cur_y += line_h;
                ls = ws; le = p; lw = ww;
            } else { le = p; lw += gap + ww; }
        }
        if (*p == '\n') {
            if (ls) run(ctx, r, ls, le - ls, x, cur_y, px_size, style, col, 0, 0);
            cur_y += line_h + 14;
            ls = le = NULL; lw = 0; p++;
        }
    }
    if (ls) { run(ctx, r, ls, le - ls, x, cur_y, px_size, style, col, 0, 0); cur_y += line_h; }
    return cur_y;
}

int font_measure_spaced(font_ctx_t *ctx, const char *text, int px_size, int style, float track_px) {
    return run(ctx, NULL, text, -1, 0, 0, px_size, style, k_none, 0, (int)(track_px * 64.0f));
}

int font_draw_spaced(font_ctx_t *ctx, SDL_Renderer *r, const char *text, int x, int y,
                     int px_size, int style, SDL_Color col, float track_px) {
    return run(ctx, r, text, -1, x, y, px_size, style, col, 0, (int)(track_px * 64.0f));
}

int font_measure_tnum(font_ctx_t *ctx, const char *text, int px_size, int style) {
    return run(ctx, NULL, text, -1, 0, 0, px_size, style, k_none, 1, 0);
}

int font_draw_tnum(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                   int x, int y, int px_size, int style, SDL_Color col) {
    return run(ctx, r, text, -1, x, y, px_size, style, col, 1, 0);
}

int font_draw_tnum_right(font_ctx_t *ctx, SDL_Renderer *r, const char *text,
                         int rx, int y, int px_size, int style, SDL_Color col) {
    return font_draw_tnum(ctx, r, text, rx - font_measure_tnum(ctx, text, px_size, style), y, px_size, style, col);
}
