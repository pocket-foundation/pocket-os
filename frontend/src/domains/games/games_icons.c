/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/games_icons.h"
#include "domains/games/games_library.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_wall.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* d = 2-unit round stroke, f = filled detail (NULL = none). SVG path subset:
 * M L H V A Z, absolute and relative, implicit repeats. Same shapes as SIC in
 * docs/pocketos-v4-large-mock.html; dot(x, y, r) written out as two arcs. */
typedef struct { const char *d, *f; } gicon_src_t;

static const gicon_src_t SRC[GICON_COUNT] = {
    [GICON_ALL] = {"M4 4h6.5v6.5H4zM13.5 4H20v6.5h-6.5zM4 13.5h6.5V20H4zM13.5 13.5H20V20h-6.5z",
        NULL},
    [GICON_FAV] = {"M12 20L5.17 11.83A4 4 0 1 1 12 9A4 4 0 1 1 18.83 11.83z",
        NULL},
    [GICON_HEART] = {NULL, "M12 21L4.4 12.3A4.6 4.6 0 1 1 12 7.9A4.6 4.6 0 1 1 19.6 12.3z"},
    [GICON_TIME] = {"M4 20V13h4v7zM10 20V8h4v12zM16 20V4h4v16z", NULL},
    [GICON_SAVES] = {"M6 6h12v12H6zM10 10h4v4h-4zM9 2v4M15 2v4M9 18v4M15 18v4M2 9h4M2 15h4M18 9h4M18 15h4", NULL},
    [GICON_COVERS] = {"M9 7V4h11v13h-3M4 7h13v14H4zM4 18l4.5-5 3 3.5 2-2 3.500 3.500M8 10.500h.1", NULL},
    [GICON_BAG] = {"M4 9h16l-1.5 10h-13zM8 9V7a4 4 0 0 1 8 0v2M12 12.5v4M10 14.5h4", NULL},
    [GICON_FOLDER] = {"M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z", NULL},
    [GICON_FILE] = {"M6 3h8l4 4v14H6zM14 3v4h4", NULL},
    [GICON_SWITCH] = {"M4 8h15M15 4l4 4-4 4M20 16H5M9 12l-4 4 4 4", NULL},
    [GICON_CUP] = {"M7 4h10v6a5 5 0 0 1-10 0zM7 6H4v1a3.5 3.5 0 0 0 3.5 3.5M17 6h3v1a3.5 3.5 0 0 1-3.5 3.5M12 15v4M8 20h8", NULL},
    [GICON_DONE] = {"M3 12a9 9 0 1 1 18 0a9 9 0 1 1-18 0M8 12.5l3 3 5-6", NULL},
    [GICON_FRESH] = {"M4.500 4v5.500h5.500M5 9.500a8 8 0 1 1-1 4", NULL},
    [GICON_PEN] = {"M4 20l1-5L16 4l4 4L9 19zM13 7l4 4", NULL},
    [GICON_INFO] = {"M3 12a9 9 0 1 1 18 0a9 9 0 1 1-18 0M12 11.5v5M12 7.500h.1", NULL},
    [GICON_LIST] = {"M4 6h.1M4 12h.1M4 18h.1M9 6h11M9 12h11M9 18h11", NULL},
    [GICON_BIG] = {"M7 4h10v16H7zM2.500 7v10M21.500 7v10", NULL},
    [GICON_RESCAN] = {"M20 10.500A8 8 0 0 0 5.500 7.500L4 9.500M4 4v5.500h5.500M4 13.500a8 8 0 0 0 14.500 3L20 14.500M20 20v-5.500h-5.500", NULL},
    [GICON_FIND] = {"M4 11a7 7 0 1 1 14 0a7 7 0 1 1-14 0M16 16l4.500 4.500", NULL},
    [GICON_CARDS] = {"M9 5h11v16H9zM9 17.500l-2.500.5L3.500 5.500 13 3", NULL},
    [GICON_STAR] = {NULL, "M12 1L13.6 7.2L16.8 10.4L23 12L16.8 13.6L13.6 16.8L12 23L10.4 16.8L7.200 13.6L1 12L7.200 10.4L10.4 7.200z"},
    [GICON_CLOCK] = {"M3 12a9 9 0 1 1 18 0a9 9 0 1 1-18 0M12 7v5.500l3.500 3", NULL},
};

/* Badge text per system: the system's tag (games_systems.c), except where the tag
 * is too long for a badge (4 letters at most) or a shorter name reads better. */
static const struct { const char *folder, *text; } BADGE[] = {
    {"psx", "PS"}, {"sg-1000", "SG"}, {"pcenginecd", "PCD"}, {"arcade", "ARC"},
    {"fbneo", "FBN"}, {"neogeo", "NEO"}, {"ports", "PORT"},
};

const char *games_icon_text(int con) {
    const game_console_t *c = games_lib_console(con);
    for (size_t i = 0; i < sizeof(BADGE) / sizeof(BADGE[0]); ++i)
        if (strcmp(BADGE[i].folder, c->folder) == 0) return BADGE[i].text;
    return c->tag;
}

games_icon_t games_icon_for_con(int con_idx) {
    if (con_idx < 0 || con_idx >= GAMES_CON_COUNT) return GICON_ALL;
    return (games_icon_t)(GICON_COUNT + con_idx);
}

games_icon_t games_icon_for_tab_con(int tab_con) {
    if (tab_con == WALL_TAB_FAV) return GICON_FAV;
    if (tab_con == WALL_TAB_TIME) return GICON_TIME;
    if (tab_con == WALL_TAB_SAVES) return GICON_SAVES;
    if (tab_con == WALL_TAB_COVERS) return GICON_COVERS;
    if (tab_con == WALL_TAB_PICK) return GICON_CARDS;
    if (tab_con == WALL_TAB_REFRESH) return GICON_RESCAN;
    if (tab_con < 0) return GICON_ALL;
    return games_icon_for_con(tab_con);
}

/* ---- path flattening ---- */

#define MAXP 768
#define MAXS 48
typedef struct {
    float x[MAXP], y[MAXP];
    int   n, start[MAXS + 1], ns;   /* subpath s = points start[s] .. start[s + 1] - 1 */
} poly_t;

static void add_pt(poly_t *p, float x, float y) { if (p->n < MAXP) { p->x[p->n] = x; p->y[p->n] = y; p->n++; } }
static void new_sub(poly_t *p) {
    if (p->ns > 0 && p->start[p->ns - 1] == p->n) return;   /* empty subpath: reuse */
    if (p->ns < MAXS) p->start[p->ns++] = p->n;
}

static void arc_to(poly_t *p, float x1, float y1, float rx, float ry, int fa, int fs, float x2, float y2) {
    const float PI = 3.14159265f;
    rx = fabsf(rx); ry = fabsf(ry);
    if (rx < 1e-4f || ry < 1e-4f) { add_pt(p, x2, y2); return; }
    float xp = (x1 - x2) / 2, yp = (y1 - y2) / 2;
    float lam = xp * xp / (rx * rx) + yp * yp / (ry * ry);
    if (lam > 1) { float s = sqrtf(lam); rx *= s; ry *= s; }
    float num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp;
    float den = rx * rx * yp * yp + ry * ry * xp * xp;
    float co = den > 0 ? sqrtf(fmaxf(0, num / den)) : 0;
    if (fa == fs) co = -co;
    float cxp = co * rx * yp / ry, cyp = -co * ry * xp / rx;
    float cx = cxp + (x1 + x2) / 2, cy = cyp + (y1 + y2) / 2;
    float t1 = atan2f((yp - cyp) / ry, (xp - cxp) / rx);
    float t2 = atan2f((-yp - cyp) / ry, (-xp - cxp) / rx);
    float dt = t2 - t1;
    if (!fs && dt > 0) dt -= 2 * PI;
    if (fs && dt < 0) dt += 2 * PI;
    int n = (int)ceilf(fabsf(dt) / (PI / 18));
    if (n < 2) n = 2;
    for (int i = 1; i <= n; ++i) {
        float t = t1 + dt * i / n;
        add_pt(p, cx + rx * cosf(t), cy + ry * sinf(t));
    }
}

static int next_num(const char **s, float *v) {
    const char *q = *s;
    while (*q == ' ' || *q == ',') ++q;
    char *e;
    float f = strtof(q, &e);
    if (e == q) return 0;
    *v = f; *s = e;
    return 1;
}

static void flatten(const char *d, poly_t *p) {
    p->n = p->ns = 0;
    float cx = 0, cy = 0, sx = 0, sy = 0;
    char cmd = 0;
    while (d && *d) {
        while (*d == ' ' || *d == ',') ++d;
        if (!*d) break;
        if ((*d >= 'A' && *d <= 'Z') || (*d >= 'a' && *d <= 'z')) cmd = *d++;
        else if (cmd == 'M') cmd = 'L';
        else if (cmd == 'm') cmd = 'l';
        int rel = cmd >= 'a';
        float a[7];
        switch (cmd | 0x20) {
        case 'm':
            if (!next_num(&d, &a[0]) || !next_num(&d, &a[1])) return;
            cx = rel ? cx + a[0] : a[0]; cy = rel ? cy + a[1] : a[1];
            sx = cx; sy = cy;
            new_sub(p); add_pt(p, cx, cy);
            break;
        case 'l':
            if (!next_num(&d, &a[0]) || !next_num(&d, &a[1])) return;
            cx = rel ? cx + a[0] : a[0]; cy = rel ? cy + a[1] : a[1];
            add_pt(p, cx, cy);
            break;
        case 'h':
            if (!next_num(&d, &a[0])) return;
            cx = rel ? cx + a[0] : a[0]; add_pt(p, cx, cy);
            break;
        case 'v':
            if (!next_num(&d, &a[0])) return;
            cy = rel ? cy + a[0] : a[0]; add_pt(p, cx, cy);
            break;
        case 'a': {
            for (int i = 0; i < 7; ++i) if (!next_num(&d, &a[i])) return;
            float ex = rel ? cx + a[5] : a[5], ey = rel ? cy + a[6] : a[6];
            arc_to(p, cx, cy, a[0], a[1], a[3] != 0, a[4] != 0, ex, ey);
            cx = ex; cy = ey;
            break;
        }
        case 'z':
            add_pt(p, sx, sy); cx = sx; cy = sy;
            cmd = 0;
            break;
        default: return;   /* unsupported command */
        }
    }
    if (p->ns < MAXS) p->start[p->ns] = p->n;
}

static float seg_dist2(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy, t = 0;
    if (l > 1e-8f) { t = ((px - ax) * dx + (py - ay) * dy) / l; t = t < 0 ? 0 : t > 1 ? 1 : t; }
    float ex = ax + t * dx - px, ey = ay + t * dy - py;
    return ex * ex + ey * ey;
}

static int inside(const poly_t *p, float x, float y) {
    for (int s = 0; s < p->ns; ++s) {
        int c = 0, a = p->start[s], b = p->start[s + 1];
        for (int i = a, j = b - 1; i < b; j = i++)
            if (((p->y[i] > y) != (p->y[j] > y)) &&
                x < (p->x[j] - p->x[i]) * (y - p->y[i]) / (p->y[j] - p->y[i]) + p->x[i]) c = !c;
        if (c) return 1;
    }
    return 0;
}

static SDL_Texture *rasterise(SDL_Renderer *r, games_icon_t icon, int px) {
    static poly_t st, fi;   /* ~13 KB each: kept off the stack */
    flatten(SRC[icon].d, &st);
    flatten(SRC[icon].f, &fi);
    Uint32 *buf = calloc((size_t)px * px, sizeof(Uint32));
    if (!buf) return NULL;
    float sc = px / 24.0f;
    for (int j = 0; j < px; ++j)
        for (int i = 0; i < px; ++i) {
            float u = (i + 0.5f) / sc, v = (j + 0.5f) / sc, d2 = 1e9f;
            for (int s = 0; s < st.ns; ++s) {
                int a = st.start[s], b = st.start[s + 1];
                if (b - a == 1) { float e = seg_dist2(u, v, st.x[a], st.y[a], st.x[a], st.y[a]); if (e < d2) d2 = e; }
                for (int k = a; k + 1 < b; ++k) {
                    float e = seg_dist2(u, v, st.x[k], st.y[k], st.x[k + 1], st.y[k + 1]);
                    if (e < d2) d2 = e;
                }
            }
            float al = (1.0f - sqrtf(d2)) * sc + 0.5f;   /* 1-unit half width, 1 px AA ramp */
            al = al < 0 ? 0 : al > 1 ? 1 : al;
            if (fi.ns && al < 1) {
                int hit = 0;
                for (int sy = 0; sy < 4; ++sy)
                    for (int sx = 0; sx < 4; ++sx)
                        hit += inside(&fi, (i + (sx + 0.5f) / 4) / sc, (j + (sy + 0.5f) / 4) / sc);
                if (hit / 16.0f > al) al = hit / 16.0f;
            }
            buf[j * px + i] = ((Uint32)(al * 255.0f + 0.5f) << 24) | 0xFFFFFFu;
        }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, px, px);
    if (t) {
        SDL_UpdateTexture(t, NULL, buf, px * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    free(buf);
    return t;
}

/* ---- pixel badges: a system's letters in a built-in 5 x 7 pixel face ---- */

/* Rows top to bottom, bit 4 = left column. A-Z then 0-9. */
static const unsigned char GLYPH[36][7] = {
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},   /* A B C D */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, {0x0E,0x11,0x10,0x13,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},   /* E F G H */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},   /* I J K L */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},   /* M N O P */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, {0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E}, {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},   /* Q R S T */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},   /* U V W X */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},   /* Y Z 0 1 */
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},   /* 2 3 4 5 */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},   /* 6 7 8 9 */
};

const unsigned char *games_icon_glyph(char ch) {
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
    if (ch >= 'A' && ch <= 'Z') return GLYPH[ch - 'A'];
    if (ch >= '0' && ch <= '9') return GLYPH[26 + ch - '0'];
    return NULL;
}

/* Fits the text in w x h at a whole-pixel scale (crisp, never blurred): pixel
 * bold (each glyph again one cell right) when it fits at the same scale, the
 * height capped at ~55% of the box so two letters do not outgrow four. */
static SDL_Texture *badge(SDL_Renderer *r, const char *txt, int w, int h) {
    int n = 0;
    while (txt[n] && n < 4) ++n;
    if (!n) return NULL;
    int hcap = (int)(h * 0.55f) / 7, sr = (int)(w * 0.96f) / (6 * n - 1), sb = (int)(w * 0.96f) / (7 * n - 1);
    if (sr > hcap) sr = hcap;
    if (sb > hcap) sb = hcap;
    int bold = sb >= sr && sb >= 1, s = bold ? sb : sr;
    if (s < 1) s = 1;
    int cw = bold ? 6 : 5, tw = (n * (cw + 1) - 1) * s, th = 7 * s;
    if (tw > w) w = tw;
    if (th > h) h = th;
    Uint32 *buf = calloc((size_t)w * h, sizeof(Uint32));
    if (!buf) return NULL;
    int ox = (w - tw) / 2, oy = (h - th) / 2;
    for (int k = 0; k < n; ++k) {
        const unsigned char *g = games_icon_glyph(txt[k]);
        if (!g) continue;
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < cw; ++col) {
                int on = (col < 5 && (g[row] >> (4 - col) & 1)) || (bold && col > 0 && (g[row] >> (5 - col) & 1));
                if (!on) continue;
                int px0 = ox + (k * (cw + 1) + col) * s, py0 = oy + row * s;
                for (int y = py0; y < py0 + s; ++y)
                    for (int x = px0; x < px0 + s; ++x) buf[y * w + x] = 0xFFFFFFFFu;
            }
    }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, buf, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    free(buf);
    return t;
}

#define CACHE_N 48
static struct { int icon, w, h; SDL_Texture *t; } g_cache[CACHE_N];
static int g_next;

void games_icon_draw_box(SDL_Renderer *r, games_icon_t icon, int w, int h, int x, int y, SDL_Color c) {
    int is_badge = (int)icon >= GICON_COUNT;
    if ((int)icon < 0 || (int)icon >= GICON_COUNT + GAMES_CON_COUNT || w < 8 || h < 8 || w > 256 || h > 256) return;
    if (!is_badge) {   /* line icons stay square, centred in the box */
        int px = w < h ? w : h;
        x += (w - px) / 2; y += (h - px) / 2; w = h = px;
    }
    SDL_Texture *t = NULL;
    for (int i = 0; i < CACHE_N; ++i)
        if (g_cache[i].t && g_cache[i].icon == (int)icon && g_cache[i].w == w && g_cache[i].h == h) {
            t = g_cache[i].t;
            break;
        }
    if (!t) {
        t = is_badge ? badge(r, games_icon_text((int)icon - GICON_COUNT), w, h) : rasterise(r, icon, w);
        if (!t) return;
        if (g_cache[g_next].t) SDL_DestroyTexture(g_cache[g_next].t);
        g_cache[g_next].icon = (int)icon; g_cache[g_next].w = w; g_cache[g_next].h = h; g_cache[g_next].t = t;
        g_next = (g_next + 1) % CACHE_N;
    }
    int tw, th;
    SDL_QueryTexture(t, NULL, NULL, &tw, &th);
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_Rect dst = {x + (w - tw) / 2, y + (h - th) / 2, tw, th};
    SDL_RenderCopy(r, t, NULL, &dst);
}

void games_icon_draw(SDL_Renderer *r, games_icon_t icon, int px, int x, int y, SDL_Color c) {
    games_icon_draw_box(r, icon, px, px, x, y, c);
}

void games_icon_shutdown(void) {
    games_sysart_shutdown();   /* the system icon pictures go with the badges */
    for (int i = 0; i < CACHE_N; ++i)
        if (g_cache[i].t) { SDL_DestroyTexture(g_cache[i].t); g_cache[i].t = NULL; }
    g_next = 0;
}
