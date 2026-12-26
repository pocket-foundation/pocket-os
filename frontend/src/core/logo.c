/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/logo.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "stb_image.h"

static const char *const FILES[LOGO_PART_N][2] = {
    {"logo-mark.png", "logo-mark-dark.png"},
    {"logo-wordmark.png", "logo-wordmark-dark.png"},
    {"logo-lockup.png", "logo-lockup-dark.png"},
};

typedef struct { SDL_Texture *tex; int part, dark, h, w; } entry_t;
#define CACHE_N 12
static entry_t g_cache[CACHE_N];
static int     g_next;
static char    g_dir[256];
static int     g_dir_state;              /* 0 unknown, 1 found, -1 missing */
static int     g_src_w[LOGO_PART_N], g_src_h[LOGO_PART_N];

static const char *asset_dir(void) {
    if (g_dir_state) return g_dir_state > 0 ? g_dir : NULL;
    const char *env = getenv("POCKETOS_LOGO");
    const char *dirs[] = {env, "/usr/share/pocketos/logo", "assets/logo", "frontend/assets/logo"};
    g_dir_state = -1;
    for (int i = 0; i < 4; ++i) {
        char probe[320];
        if (!dirs[i] || !dirs[i][0]) continue;
        snprintf(probe, sizeof(probe), "%s/%s", dirs[i], FILES[0][0]);
        if (access(probe, R_OK) != 0) continue;
        snprintf(g_dir, sizeof(g_dir), "%s", dirs[i]);
        g_dir_state = 1;
        for (int p = 0; p < LOGO_PART_N; ++p) {
            snprintf(probe, sizeof(probe), "%s/%s", g_dir, FILES[p][0]);
            int c;
            if (!stbi_info(probe, &g_src_w[p], &g_src_h[p], &c)) g_src_w[p] = g_src_h[p] = 0;
        }
        break;
    }
    if (g_dir_state < 0) fprintf(stderr, "[PocketOS] logo: no assets/logo found\n");
    return g_dir_state > 0 ? g_dir : NULL;
}

int logo_is_dark(const theme_t *th) {
    return th && (th->bg.r * 299 + th->bg.g * 587 + th->bg.b * 114) / 1000 < 128;
}

int logo_width(logo_part_t part, int h) {
    if (part < 0 || part >= LOGO_PART_N || h <= 0 || !asset_dir() || !g_src_h[part]) return 0;
    return (g_src_w[part] * h + g_src_h[part] / 2) / g_src_h[part];
}

/* One axis of an area-average (box) resample over premultiplied RGBA floats:
 * out[i] = mean of in over [i*s, (i+1)*s), s = n_in / n_out (>= 1). */
static void box_axis(const float *in, float *out, int n_in, int n_out, int lines,
                     int in_step, int in_line, int out_step, int out_line) {
    double s = (double)n_in / n_out;
    for (int l = 0; l < lines; ++l)
        for (int i = 0; i < n_out; ++i) {
            double a = i * s, b = a + s, acc[4] = {0, 0, 0, 0};
            for (int j = (int)a; j < n_in && j < b; ++j) {
                double w = fmin(b, j + 1.0) - fmax(a, (double)j);
                const float *p = in + (size_t)l * in_line + (size_t)j * in_step;
                for (int c = 0; c < 4; ++c) acc[c] += p[c] * w;
            }
            float *q = out + (size_t)l * out_line + (size_t)i * out_step;
            for (int c = 0; c < 4; ++c) q[c] = (float)(acc[c] / s);
        }
}

/* Decodes the PNG and area-scales it to h px tall into an ARGB8888 texture. */
static SDL_Texture *build(SDL_Renderer *r, int part, int dark, int h, int *out_w) {
    char path[320];
    snprintf(path, sizeof(path), "%s/%s", g_dir, FILES[part][dark ? 1 : 0]);
    int sw, sh, comp;
    unsigned char *img = stbi_load(path, &sw, &sh, &comp, 4);
    if (!img) return NULL;
    if (h > sh) h = sh;   /* never upscale the art; SDL stretches the rest */
    int w = (sw * h + sh / 2) / sh;
    if (w < 1) w = 1;
    float *pm = malloc((size_t)sw * sh * 4 * sizeof(float));
    float *hx = malloc((size_t)w * sh * 4 * sizeof(float));
    float *out = malloc((size_t)w * h * 4 * sizeof(float));
    Uint32 *px = malloc((size_t)w * h * sizeof(Uint32));
    SDL_Texture *tex = NULL;
    if (pm && hx && out && px) {
        for (size_t i = 0; i < (size_t)sw * sh; ++i) {
            float a = img[i * 4 + 3] / 255.0f;
            for (int c = 0; c < 3; ++c) pm[i * 4 + c] = img[i * 4 + c] / 255.0f * a;
            pm[i * 4 + 3] = a;
        }
        box_axis(pm, hx, sw, w, sh, 4, sw * 4, 4, w * 4);    /* rows */
        box_axis(hx, out, sh, h, w, w * 4, 4, w * 4, 4);     /* columns */
        for (size_t i = 0; i < (size_t)w * h; ++i) {
            const float *q = out + i * 4;
            float a = q[3];
            Uint32 c[3] = {0, 0, 0};
            for (int k = 0; k < 3 && a > 0; ++k) c[k] = (Uint32)lroundf(fminf(q[k] / a, 1.0f) * 255.0f);
            px[i] = (Uint32)lroundf(a * 255.0f) << 24 | c[0] << 16 | c[1] << 8 | c[2];
        }
        tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
        if (tex) {
            SDL_UpdateTexture(tex, NULL, px, w * 4);
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
            SDL_SetTextureScaleMode(tex, SDL_ScaleModeLinear);
#endif
        }
    }
    free(pm); free(hx); free(out); free(px);
    stbi_image_free(img);
    *out_w = w;
    return tex;
}

static entry_t *get(SDL_Renderer *r, logo_part_t part, int dark, int h) {
    if (!r || part < 0 || part >= LOGO_PART_N || h <= 0 || !asset_dir()) return NULL;
    dark = dark ? 1 : 0;
    for (int i = 0; i < CACHE_N; ++i)
        if (g_cache[i].tex && g_cache[i].part == (int)part && g_cache[i].dark == dark && g_cache[i].h == h)
            return &g_cache[i];
    int w = 0;
    SDL_Texture *tex = build(r, part, dark, h, &w);
    if (!tex) return NULL;
    entry_t *e = &g_cache[g_next];
    g_next = (g_next + 1) % CACHE_N;
    if (e->tex) SDL_DestroyTexture(e->tex);
    *e = (entry_t){tex, (int)part, dark, h, w};
    return e;
}

int logo_draw(SDL_Renderer *r, logo_part_t part, int dark, int x, int y, int h, Uint8 alpha) {
    entry_t *e = get(r, part, dark, h);
    if (!e || !alpha) return e ? logo_width(part, h) : 0;
    int w = logo_width(part, h);
    SDL_Rect dst = {x, y, w, h};
    SDL_SetTextureAlphaMod(e->tex, alpha);
    SDL_RenderCopy(r, e->tex, NULL, &dst);
    return w;
}

void logo_draw_scaled(SDL_Renderer *r, logo_part_t part, int dark, int base_h, const SDL_Rect *dst, Uint8 alpha) {
    entry_t *e = get(r, part, dark, base_h);
    if (!e || !dst || !alpha) return;
    SDL_SetTextureAlphaMod(e->tex, alpha);
    SDL_RenderCopy(r, e->tex, NULL, dst);
}

int pocket_logo_draw(SDL_Renderer *r, const theme_t *th, int x, int y, int h) {
    return logo_draw(r, LOGO_MARK, logo_is_dark(th), x, y, h, 255);
}

int pocket_wordmark_draw(font_ctx_t *f, SDL_Renderer *r, const theme_t *th, int x, int y, int h, Uint8 alpha) {
    if (logo_width(LOGO_WORDMARK, h) > 0)
        return logo_draw(r, LOGO_WORDMARK, logo_is_dark(th), x, y, h, alpha);
    if (!f || !th) return 0;
    SDL_Color ink = th->text, os = th->accent_ink;
    ink.a = os.a = alpha;
    int px = h * 4 / 5, w = font_draw(f, r, "Pocket", x, y, px, FONT_BOLD, ink);
    return w + font_draw(f, r, "OS", x + w, y, px, FONT_BOLD, os);
}

void logo_shutdown(void) {
    for (int i = 0; i < CACHE_N; ++i) {
        if (g_cache[i].tex) SDL_DestroyTexture(g_cache[i].tex);
        g_cache[i].tex = NULL;
    }
}
