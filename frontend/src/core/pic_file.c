/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/pic_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "stb_image.h"

#define MAX_DIM 1024   /* larger pictures are refused (decoded size, main thread) */

/* Bounding box of the pixels that show (alpha > 8). */
static SDL_Rect opaque_box(const unsigned char *img, int w, int h) {
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (img[((size_t)y * w + x) * 4 + 3] > 8) {
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    return x1 < 0 ? (SDL_Rect){0, 0, w, h} : (SDL_Rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

static int find(int i, const char *set, const char *name, char *out, size_t cap) {   /* the i-th place to look; 0 = no more */
    static const char *const dirs[] = {"/usr/share/pocketos", "assets", "frontend/assets"};
    const char *root = getenv("POCKET_FILES_ROOT");
    if (i == 0) snprintf(out, cap, "%.440s/.pocketos/%.32s/%.64s.png", root && root[0] ? root : "/mnt/SD1", set, name);
    else if (i < 4) snprintf(out, cap, "%s/%.32s/%.64s.png", dirs[i - 1], set, name);
    return i < 4;
}

int pic_exists(const char *set, const char *name) {
    char p[640];
    for (int i = 0; find(i, set, name, p, sizeof(p)); ++i) if (access(p, R_OK) == 0) return 1;
    return 0;
}

unsigned char *pic_pixels(const char *set, const char *name, int *w, int *h) {
    unsigned char *img = NULL;
    char p[640];
    int comp;
    for (int i = 0; !img && find(i, set, name, p, sizeof(p)); ++i) {
        if (!stbi_info(p, w, h, &comp) || *w > MAX_DIM || *h > MAX_DIM) continue;
        img = stbi_load(p, w, h, &comp, 4);
    }
    return img;
}

static SDL_Texture *load(SDL_Renderer *r, const char *set, const char *name, SDL_Rect *src) {
    int w = 0, h = 0;
    unsigned char *img = pic_pixels(set, name, &w, &h);
    if (!img) return NULL;
    *src = opaque_box(img, w, h);
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, img, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    stbi_image_free(img);
    return t;
}

int pic_draw(SDL_Renderer *r, pic_t *p, const char *set, const char *name, SDL_Rect box) {
    if (box.w <= 0 || box.h <= 0) return 0;
    if (p->state == 0) {
        p->tex = load(r, set, name, &p->src);
        p->state = p->tex ? 1 : -1;
    }
    if (p->state < 0) return 0;
    int w = box.w, h = p->src.h * box.w / p->src.w;
    if (h > box.h) { h = box.h; w = p->src.w * box.h / p->src.h; }
    SDL_Rect d = {box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
    SDL_RenderCopy(r, p->tex, &p->src, &d);
    return 1;
}

void pic_free(pic_t *p) {
    if (p->tex) SDL_DestroyTexture(p->tex);
    memset(p, 0, sizeof(*p));
}
