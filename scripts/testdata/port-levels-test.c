/* SPDX-License-Identifier: AGPL-3.0-only */
/* The UI's side of scripts/test-port-levels.sh: hands the levels to a port (and leaves the pictures of the bar), or
 * takes them back. With "look" it unpacks one picture into a BMP. */
#include "core/font.h"
#include "core/port_levels.h"
#include "core/theme.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t kind, value, pad[2]; uint16_t x, y, w, h; uint32_t at, pairs; } head_t;

static int look(const char *bars, int kind, int value, const char *bmp) {
    FILE *f = fopen(bars, "rb");
    static uint8_t b[8 << 20];
    size_t n = f ? fread(b, 1, sizeof(b), f) : 0;
    uint32_t c;
    memcpy(&c, b + 4, 4);
    printf("%u pictures, %zu KB\n", c, n / 1024);
    const head_t *h = (const head_t *)(void *)(b + 8);
    for (uint32_t i = 0; i < c; ++i, ++h) {
        if (h->kind != kind || h->value != value) continue;
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, h->w, h->h, 32, SDL_PIXELFORMAT_ARGB8888);
        const uint32_t *p = (const uint32_t *)(void *)(b + 8 + c * sizeof(*h)) + h->at;
        uint32_t left = 0, v = 0, used = 0;
        for (int y = 0; y < h->h; ++y) for (int x = 0; x < h->w; ++x) {
            if (!left) { left = p[0]; v = p[1]; p += 2; ++used; }
            ((uint32_t *)(void *)((uint8_t *)s->pixels + y * s->pitch))[x] = v; --left;
        }
        printf("%dx%d at %d,%d\n", h->w, h->h, h->x, h->y);
        return left || used != h->pairs || SDL_SaveBMP(s, bmp) != 0;
    }
    return 1;
}

int main(int n, char **v) {
    if (n == 6 && !strcmp(v[1], "look")) return look(v[2], atoi(v[3]), atoi(v[4]), v[5]);
    if (n >= 4 && !strcmp(v[1], "give")) {
        SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 1024, 768, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_Renderer *r = SDL_CreateSoftwareRenderer(s);
        font_ctx_t *f = font_init();
        Uint32 t = SDL_GetTicks();
        port_give_t g = {.vol = atoi(v[2]), .bright = atoi(v[3]), .side = {"Silent off", "Silent on"}, .by_switch = n > 4 ? v[4] : NULL, .muted_by_switch = n > 4, .side_fn = 0, .side_invert = 1, .cpu = 0};
        port_levels_give(r, s, f, theme_console(1), &g);
        printf("pictures took %u ms\n", SDL_GetTicks() - t);
        return !f;
    }
    sys_prefs_t p = {.master_vol = 80, .brightness = 60};
    int got = port_levels_take(&p);
    printf("%d %d %d\n", got, p.master_vol, p.brightness);
    return 0;
}
