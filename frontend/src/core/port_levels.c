/* SPDX-License-Identifier: AGPL-3.0-only */
/* Hands the volume and the brightness to a port and takes them back (port_levels.h). */
#define _POSIX_C_SOURCE 200809L
#include "core/port_levels.h"
#include "core/dev_mode.h"
#include "core/fsx.h"
#include "core/leds.h"
#include "core/light.h"
#include "core/osd.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* <run>/bars: "PKB1", how many, then for each its head, then the pixels: pairs of (how many, 0xAARRGGBB
 * multiplied by alpha), row after row. The same structs are in daemons/pocket-inputd/port_osd.c. */
enum { VOL = 0, VOL_NOTE, LIGHT, SIDE, BATTERY, HINT, MAX = 80, X0 = 40, Y0 = 0, W = 944, H = 190 };
typedef struct { uint8_t kind, value, pad[2]; uint16_t x, y, w, h; uint32_t at, pairs; } head_t;
_Static_assert(sizeof(head_t) == 20, "bars file");

static int path_of(const char *name, char *out, size_t cap) {
    const char *run = getenv("POCKET_RUN_DIR");
    if ((!run || !run[0]) && dev_snapshot_active()) return 0;
    snprintf(out, cap, "%s/%s", run && run[0] ? run : "/run/pocketos", name);
    return 1;
}

typedef struct { head_t h[MAX]; uint32_t *px; size_t n, cap; int count; } book_t;

static void picture(book_t *b, SDL_Renderer *r, SDL_Surface *s, font_ctx_t *f, const theme_t *th, int kind, int value, const char *note) {
    if (b->count >= MAX) return;
    osd_state_t o = {0};
    toast_state_t t = {.is_error = kind == BATTERY, .start_ms = SDL_GetTicks() - 60000u, .until_ms = SDL_GetTicks() + 60000u};   /* neither coming nor going */
    if (kind == LIGHT) osd_show_brightness(&o, value);
    else if (kind == VOL || kind == VOL_NOTE) osd_show_volume(&o, value, 100, note);
    else snprintf(t.msg, sizeof(t.msg), "%s", note);
    SDL_Rect all = {0, 0, s->w, Y0 + H};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderFillRect(r, &all);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    if (kind >= SIDE) toast_render(&t, r, f, th, 0, 0); else osd_render(&o, r, f, th, 0);
    SDL_RenderFlush(r);
    int x0 = X0 + W, x1 = -1, y0 = Y0 + H, y1 = -1;
    for (int y = Y0; y < Y0 + H; ++y) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)s->pixels + (size_t)y * (size_t)s->pitch);
        for (int x = X0; x < X0 + W; ++x) if (row[x] >> 24) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; y1 = y; }
    }
    if (x1 < 0) return;
    size_t from = b->n;
    for (int y = y0; y <= y1; ++y) {
        const uint32_t *row = (const uint32_t *)((const uint8_t *)s->pixels + (size_t)y * (size_t)s->pitch);
        for (int x = x0; x <= x1;) {
            int k = x;
            while (k <= x1 && row[k] == row[x]) ++k;
            if (b->n + 2 > b->cap) {
                size_t cap = b->cap ? b->cap * 2 : 1u << 16;
                uint32_t *w = realloc(b->px, cap * sizeof(*w));
                if (!w) { b->n = from; return; }
                b->px = w; b->cap = cap;
            }
            b->px[b->n++] = (uint32_t)(k - x);
            b->px[b->n++] = row[x];
            x = k;
        }
    }
    b->h[b->count++] = (head_t){.kind = (uint8_t)kind, .value = (uint8_t)value, .x = (uint16_t)x0, .y = (uint16_t)y0, .w = (uint16_t)(x1 - x0 + 1), .h = (uint16_t)(y1 - y0 + 1), .at = (uint32_t)from, .pairs = (uint32_t)((b->n - from) / 2)};
}

/* Every level the keys can reach from here: 5 % (volume) or 10 % (brightness) a step, and the ends. */
static int reach(int from, int step, int lo, int v) { return v == lo || v == 100 || (v - from) % step == 0; }

void port_levels_give(SDL_Renderer *r, SDL_Surface *surf, font_ctx_t *f, const theme_t *th, const port_give_t *g) {
    char p[320], t[64];
    int vol = g->vol, bright = g->bright;
    if (path_of("port-levels", p, sizeof(p))) unlink(p);
    if (!path_of("volume", p, sizeof(p))) return;
    int n = snprintf(t, sizeof(t), "%d\n", vol);   /* may be over 100: ports get no boost, but it is kept while nobody touches it */
    fsx_write(p, t, (size_t)n, NULL, 0, 0);
    path_of("mute-switch", p, sizeof(p));   /* the switch wins over a volume key, a mute by hand does not */
    if (g->muted_by_switch) fsx_write(p, "1\n", 2, NULL, 0, 0); else unlink(p);
    path_of("port-side", p, sizeof(p));
    n = snprintf(t, sizeof(t), "%d %d %d\n", g->side_fn, g->side_invert, g->cpu);
    fsx_write(p, t, (size_t)n, NULL, 0, 0);
    path_of("", p, sizeof(p));
    leds_port_give(p);
    path_of("bars", p, sizeof(p));
    unlink(p);
    if (!r || !surf || surf->w < X0 + W || surf->h < Y0 + H || surf->format->BytesPerPixel != 4) return;
    book_t *b = calloc(1, sizeof(*b));
    if (!b) return;
    int from = vol > 100 ? 100 : vol;
    for (int v = 0; v <= 100; ++v) if (reach(from, 5, 0, v)) picture(b, r, surf, f, th, VOL, v, NULL);
    for (int v = 0; g->by_switch && v <= 100; ++v) if (reach(from, 5, 0, v)) picture(b, r, surf, f, th, VOL_NOTE, v, g->by_switch);
    for (int v = LIGHT_MIN; v <= 100; ++v) if (reach(bright, 10, LIGHT_MIN, v)) picture(b, r, surf, f, th, LIGHT, v, NULL);
    for (int v = 0; v < 2; ++v) if (g->side[v]) picture(b, r, surf, f, th, SIDE, v, g->side[v]);
    for (int v = 2; v <= 10; ++v) {   /* the same words as core/sys_power.c; at 2 % pocket-inputd ends the port */
        if (v == 2) snprintf(t, sizeof(t), "Battery empty. Closing the game...");
        else snprintf(t, sizeof(t), "Battery low (%d%%). Plug in the charger.", v);
        picture(b, r, surf, f, th, BATTERY, v, t);
    }
    picture(b, r, surf, f, th, HINT, 0, "MENU + START closes the game");
    size_t head = 8 + (size_t)b->count * sizeof(head_t);
    uint8_t *h = malloc(head);
    if (h && b->count) {
        uint32_t count = (uint32_t)b->count;
        memcpy(h, "PKB1", 4); memcpy(h + 4, &count, 4); memcpy(h + 8, b->h, head - 8);
        fsx_write(p, h, head, b->px, b->n * sizeof(*b->px), 0);
    }
    free(h); free(b->px); free(b);
}

int port_levels_take(sys_prefs_t *p) {
    char path[320], line[64];
    int v, got = 0;
    FILE *f = path_of("port-levels", path, sizeof(path)) ? fopen(path, "re") : NULL;
    if (!f) return 0;
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "volume=%d", &v) == 1 && v >= 0 && v <= 100) { p->master_vol = v; got = 1; }
        else if (sscanf(line, "light=%d", &v) == 1 && v >= LIGHT_MIN && v <= 100) { p->brightness = v; got = 1; }
    }
    fclose(f);
    unlink(path);
    return got;
}
