/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/wallpaper.h"
#include "core/prefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "stb_image.h"

#define NPX ((size_t)SCREEN_W * SCREEN_H)

static unsigned g_gen = 1;
static char     g_req_path[1024];
static int      g_req, g_req_id, g_req_back, g_looked;

static const char *stock_dir(void) {
    static char dir[256];
    static int  state;   /* 0 unknown, 1 found, -1 missing */
    if (state) return state > 0 ? dir : NULL;
    const char *dirs[] = {getenv("POCKETOS_WALLPAPERS"), "/usr/share/pocketos/wallpapers", "assets/wallpapers",
                          "frontend/assets/wallpapers"};
    state = -1;
    for (int i = 0; i < 4 && state < 0; ++i) {
        char probe[320];
        if (!dirs[i] || !dirs[i][0]) continue;
        snprintf(probe, sizeof(probe), "%s/%s.png", dirs[i], wall_file(1));
        if (access(probe, R_OK) != 0) continue;
        snprintf(dir, sizeof(dir), "%s", dirs[i]);
        state = 1;
    }
    return state > 0 ? dir : NULL;
}

static int file_path(int id, int thumb, char *out, size_t cap) {
    if (id == WALL_CUSTOM) {
        char d[544];
        prefs_dir(d, sizeof(d));
        if (!d[0]) return -1;
        snprintf(out, cap, "%s/lock-wallpaper.bmp", d);
        return 0;
    }
    if (!wall_is_stock(id) || !stock_dir()) return -1;
    snprintf(out, cap, "%s/%s%s.png", stock_dir(), wall_file(id), thumb ? ".thumb" : "");
    return 0;
}

int wall_readable(int id) {
    char p[640];
    return id == WALL_PLAIN || (file_path(id, 0, p, sizeof(p)) == 0 && access(p, R_OK) == 0);
}

int wall_custom_exists(void) { return wall_readable(WALL_CUSTOM); }
unsigned wall_gen(void) { return g_gen; }
void wall_changed(void) { ++g_gen; }

/* ---- pixels ---- */

static uint32_t *load_png(const char *path, int want_w, int want_h) {
    int w, h, comp;
    if (!stbi_info(path, &w, &h, &comp) || w != want_w || h != want_h) return NULL;
    unsigned char *img = stbi_load(path, &w, &h, &comp, 3);
    uint32_t *px = img ? malloc((size_t)w * h * sizeof(*px)) : NULL;
    for (size_t i = 0; px && i < (size_t)w * h; ++i)
        px[i] = 0xFF000000u | (uint32_t)img[i * 3] << 16 | (uint32_t)img[i * 3 + 1] << 8 | img[i * 3 + 2];
    stbi_image_free(img);
    return px;
}

static uint32_t *load_bmp(const char *path) {
    SDL_Surface *raw = SDL_LoadBMP(path);
    SDL_Surface *s = raw ? SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0) : NULL;
    uint32_t *px = (s && s->w == SCREEN_W && s->h == SCREEN_H) ? malloc(NPX * sizeof(*px)) : NULL;
    for (int y = 0; px && y < SCREEN_H; ++y)
        memcpy(px + (size_t)y * SCREEN_W, (const Uint8 *)s->pixels + (size_t)y * s->pitch, SCREEN_W * 4);
    if (s) SDL_FreeSurface(s);
    if (raw) SDL_FreeSurface(raw);
    return px;
}

uint32_t *wall_pixels(int id) {
    char p[640];
    if (file_path(id, 0, p, sizeof(p)) != 0) return NULL;
    if (id != WALL_CUSTOM) return load_png(p, SCREEN_W, SCREEN_H);
    uint32_t *px = load_bmp(p);
    if (px) wall_grade(px);
    return px;
}

/* Rows that carry text on the lock screen (status line, clock + date, hint). */
static int text_row(int y) { return (y >= 16 && y < 72) || (y >= 110 && y < 480) || (y >= 650 && y < 736); }

void wall_grade(uint32_t *px) {
    unsigned hist[256] = {0}, n = 0;
    for (int y = 0; y < SCREEN_H; y += 4) {
        if (!text_row(y)) continue;
        for (int x = 192; x < SCREEN_W - 192; x += 4, ++n) {
            uint32_t c = px[(size_t)y * SCREEN_W + x];
            ++hist[(((c >> 16) & 255) * 77 + ((c >> 8) & 255) * 150 + (c & 255) * 29) >> 8];
        }
    }
    unsigned p90 = 0, acc = 0;
    while (p90 < 255 && (acc += hist[p90]) < n * 9 / 10) ++p90;
    unsigned gain = p90 > 88 ? 88u * 256 / p90 : 256;   /* 8.8 fixed point */
    for (int y = 0; y < SCREEN_H; ++y) {
        unsigned g = gain;
        if (y < 110) g = g * (160 + (unsigned)y * 96 / 110) / 256;                   /* top: 62 % .. 100 % */
        else if (y >= 600) g = g * (256 - (unsigned)(y - 600) * 128 / 168) / 256;    /* foot: 100 % .. 50 % */
        uint32_t *row = px + (size_t)y * SCREEN_W;
        for (int x = 0; x < SCREEN_W; ++x) {
            uint32_t c = row[x];
            row[x] = 0xFF000000u | ((((c >> 16) & 255) * g) >> 8) << 16 | ((((c >> 8) & 255) * g) >> 8) << 8 |
                     (((c & 255) * g) >> 8);
        }
    }
}

void wall_crop(const uint32_t *src, int sw, int sh, double cx, double cy, double scale, uint32_t *dst) {
    if (scale <= 0 || sw < 1 || sh < 1) return;
    Sint64 step = (Sint64)(65536.0 / scale), maxx = ((Sint64)sw - 1) << 16, maxy = ((Sint64)sh - 1) << 16;
    Sint64 x0 = (Sint64)(cx * 65536.0) - step * (SCREEN_W / 2) - 32768 + step / 2;
    Sint64 y0 = (Sint64)(cy * 65536.0) - step * (SCREEN_H / 2) - 32768 + step / 2;
    for (int y = 0; y < SCREEN_H; ++y) {
        Sint64 fy = y0 + step * y;
        fy = fy < 0 ? 0 : fy > maxy ? maxy : fy;
        int iy = (int)(fy >> 16), iy1 = iy + 1 < sh ? iy + 1 : iy;
        unsigned wy = (unsigned)(fy & 0xFFFF) >> 8;
        const uint32_t *r0 = src + (size_t)iy * sw, *r1 = src + (size_t)iy1 * sw;
        uint32_t *out = dst + (size_t)y * SCREEN_W;
        for (int x = 0; x < SCREEN_W; ++x) {
            Sint64 fx = x0 + step * x;
            fx = fx < 0 ? 0 : fx > maxx ? maxx : fx;
            int ix = (int)(fx >> 16), ix1 = ix + 1 < sw ? ix + 1 : ix;
            unsigned wx = (unsigned)(fx & 0xFFFF) >> 8;
            uint32_t a = r0[ix], b = r0[ix1], c = r1[ix], d = r1[ix1], o = 0xFF000000u;
            for (int sft = 0; sft < 24; sft += 8) {
                unsigned top = ((a >> sft) & 255) * (256 - wx) + ((b >> sft) & 255) * wx;
                unsigned bot = ((c >> sft) & 255) * (256 - wx) + ((d >> sft) & 255) * wx;
                o |= (uint32_t)((top * (256 - wy) + bot * wy) >> 16) << sft;
            }
            out[x] = o;
        }
    }
}

int wall_delete_custom(void) {
    char p[640];
    int rc = file_path(WALL_CUSTOM, 0, p, sizeof(p)) == 0 ? unlink(p) : -1;
    wall_changed();
    return rc;
}

int wall_save_custom(const uint32_t *px) {
    char p[640], tmp[660];
    if (!px || file_path(WALL_CUSTOM, 0, p, sizeof(p)) != 0) return -1;
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom((void *)(uintptr_t)px, SCREEN_W, SCREEN_H, 32, SCREEN_W * 4,
                                                        SDL_PIXELFORMAT_ARGB8888);
    SDL_Surface *rgb = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_BGR24, 0) : NULL;   /* 24-bit file */
    int rc = rgb ? SDL_SaveBMP(rgb, tmp) : -1;
    if (rgb) SDL_FreeSurface(rgb);
    if (s) SDL_FreeSurface(s);
    if (rc == 0 && rename(tmp, p) != 0) rc = -1;
    if (rc != 0) remove(tmp);
    else ++g_gen;
    return rc;
}

/* ---- textures ---- */

static SDL_Texture *texture_of(SDL_Renderer *r, const uint32_t *px, int w, int h) {
    SDL_Texture *t = px ? SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h) : NULL;
    if (t) { SDL_UpdateTexture(t, NULL, px, w * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE); }
    return t;
}

SDL_Texture *wall_texture(SDL_Renderer *r, int id) {
    uint32_t *px = wall_pixels(id);
    SDL_Texture *t = texture_of(r, px, SCREEN_W, SCREEN_H);
    free(px);
    return t;
}

SDL_Texture *wall_thumb(SDL_Renderer *r, int id) {
    char p[640];
    uint32_t *px = NULL;
    if (wall_is_stock(id) && file_path(id, 1, p, sizeof(p)) == 0) px = load_png(p, WALL_TW, WALL_TH);
    uint32_t *full = px ? NULL : wall_pixels(id);   /* the user's picture, or a missing thumb: area average */
    if (full && (px = malloc((size_t)WALL_TW * WALL_TH * sizeof(*px))) != NULL) {
        for (int y = 0; y < WALL_TH; ++y)
            for (int x = 0; x < WALL_TW; ++x) {
                int x0 = x * SCREEN_W / WALL_TW, x1 = (x + 1) * SCREEN_W / WALL_TW;
                int y0 = y * SCREEN_H / WALL_TH, y1 = (y + 1) * SCREEN_H / WALL_TH;
                unsigned acc[3] = {0, 0, 0}, cnt = (unsigned)((x1 - x0) * (y1 - y0));
                for (int sy = y0; sy < y1; ++sy)
                    for (int sx = x0; sx < x1; ++sx) {
                        uint32_t c = full[(size_t)sy * SCREEN_W + sx];
                        acc[0] += (c >> 16) & 255; acc[1] += (c >> 8) & 255; acc[2] += c & 255;
                    }
                px[(size_t)y * WALL_TW + x] = 0xFF000000u | (acc[0] / cnt) << 16 | (acc[1] / cnt) << 8 | acc[2] / cnt;
            }
    }
    free(full);
    SDL_Texture *t = texture_of(r, px, WALL_TW, WALL_TH);
    free(px);
    return t;
}

/* ---- editor hand-off ---- */

void wall_look_done(int id) { g_looked = id; }
int  wall_look_take(void)   { int id = g_looked; g_looked = WALL_NONE; return id; }

void wall_edit_request(int id, const char *path, int back) {
    g_req = 1; g_req_id = id; g_req_back = back;
    snprintf(g_req_path, sizeof(g_req_path), "%s", path ? path : "");
}

int wall_edit_take(int *id, char *path, size_t cap, int *back) {
    if (!g_req) return 0;
    g_req = 0;
    *id = g_req_id; *back = g_req_back;
    snprintf(path, cap, "%s", g_req_path);
    return 1;
}
