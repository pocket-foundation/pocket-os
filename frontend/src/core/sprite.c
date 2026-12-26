/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/sprite.h"

#include <stdlib.h>
#include <string.h>

static SDL_Texture  *g_tex[ICON_MASK_COUNT];
static SDL_Renderer *g_owner;

void sprite_shutdown(void) {
    for (int i = 0; i < ICON_MASK_COUNT; ++i)
        if (g_tex[i]) { SDL_DestroyTexture(g_tex[i]); g_tex[i] = NULL; }
    g_owner = NULL;
}

/* RLE: 0x00 n = n transparent px, 0xFF n = n opaque px, other bytes literal. */
static SDL_Texture *mask_texture(SDL_Renderer *r, int idx) {
    if (g_owner != r) {
        /* Old textures die with the old renderer: forget, never destroy them
         * through it. sprite_shutdown() before SDL_DestroyRenderer. */
        memset(g_tex, 0, sizeof(g_tex));
        g_owner = r;
    }
    if (g_tex[idx]) return g_tex[idx];
    const icon_mask_t *m = &icon_masks[idx];
    int n = (int)m->w * (int)m->h;
    Uint32 *px = calloc((size_t)n, sizeof(Uint32));
    if (!px) return NULL;
    const uint8_t *s = icon_rle + m->off, *end = s + m->len;
    int o = 0;
    while (s < end && o < n) {
        uint8_t v = *s++;
        int run = 1;
        if ((v == 0 || v == 255) && s < end) run = *s++;
        for (; run > 0 && o < n; --run) px[o++] = ((Uint32)v << 24) | 0x00FFFFFFu;
    }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, m->w, m->h);
    if (t) {
        SDL_UpdateTexture(t, NULL, px, m->w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    free(px);
    g_tex[idx] = t;
    return t;
}

int sprite_pick_size(int set, int id, int px) {
    int best = 0, above = 0, largest = 0;
    for (int i = 0; i < ICON_MASK_COUNT; ++i) {
        const icon_mask_t *m = &icon_masks[i];
        if (m->set != set || m->id != id) continue;
        int w = m->w;
        if (!best || abs(w - px) < abs(best - px)) best = w;
        if (w >= px && (!above || w < above)) above = w;
        if (w > largest) largest = w;
    }
    if (!best) return 0;
    if (abs(best - px) * 8 <= px) return best;   /* close enough: draw 1:1 */
    return above ? above : largest;              /* scale down from next larger */
}

static int find_mask(int set, int id, int size, int layer) {
    for (int i = 0; i < ICON_MASK_COUNT; ++i) {
        const icon_mask_t *m = &icon_masks[i];
        if (m->set == set && m->id == id && m->w == size && m->layer == layer) return i;
    }
    return -1;
}

static void draw_layer(SDL_Renderer *r, int set, int id, int px, int size, int layer,
                       int cx, int cy, SDL_Color c) {
    int idx = find_mask(set, id, size, layer);
    if (idx < 0) return;
    SDL_Texture *t = mask_texture(r, idx);
    if (!t) return;
    int dw = (abs(size - px) * 8 <= px) ? size : px;  /* 1:1 when close, else scaled */
    SDL_Rect dst = {cx - dw / 2, cy - dw / 2, dw, dw};
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_RenderCopy(r, t, NULL, &dst);
}

void sprite_icon(SDL_Renderer *r, int icon_id, int px, int cx, int cy, SDL_Color c) {
    if (!r || icon_id < 0 || icon_id >= ICON_COUNT) return;
    int size = sprite_pick_size(SPRITE_SET_ICON, icon_id, px);
    if (size) draw_layer(r, SPRITE_SET_ICON, icon_id, px, size, 0, cx, cy, c);
}

void sprite_glyph(SDL_Renderer *r, int glyph_id, int px, int cx, int cy, SDL_Color c) {
    if (!r || glyph_id < 0 || glyph_id >= GLYPH_COUNT) return;
    int size = sprite_pick_size(SPRITE_SET_GLYPH, glyph_id, px);
    if (size) draw_layer(r, SPRITE_SET_GLYPH, glyph_id, px, size, 0, cx, cy, c);
}

void sprite_status(SDL_Renderer *r, int status_id, int w, int x, int y, SDL_Color c) {
    if (!r || status_id < 0 || status_id >= STATUS_COUNT) return;
    int idx = find_mask(SPRITE_SET_STATUS, status_id, w, 0);
    SDL_Texture *t = idx >= 0 ? mask_texture(r, idx) : NULL;
    if (!t) return;
    SDL_Rect dst = {x, y, icon_masks[idx].w, icon_masks[idx].h};
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    SDL_RenderCopy(r, t, NULL, &dst);
}

sprite_appicon_colors_t sprite_appicon_theme(const theme_t *th) {
    sprite_appicon_colors_t c = {
        .ink = th->icon_line, .detail = th->icon_ink, .fill = th->icon_body, .fill_alt = th->surface_2,
        .accent = {th->icon_line, th->accent, th->esc, th->play, th->danger, th->icon_esc},
    };
    return c;
}

void sprite_appicon(SDL_Renderer *r, int app_id, int px, int x, int y,
                    const sprite_appicon_colors_t *colors) {
    if (!r || !colors || app_id < 0 || app_id >= APPICON_COUNT) return;
    int size = sprite_pick_size(SPRITE_SET_APP, app_id, px);
    if (!size) return;
    const appicon_meta_t *meta = &appicon_meta[app_id];
    int cx = x + px / 2, cy = y + px / 2;
    SDL_Color fill = (meta->fill == APPICON_FILL_SAGE) ? colors->fill_alt : colors->fill;
    SDL_Color acc = colors->accent[meta->accent < APPICON_ACCENT_COUNT ? meta->accent : 0];
    draw_layer(r, SPRITE_SET_APP, app_id, px, size, APPICON_LAYER_FILL, cx, cy, fill);
    draw_layer(r, SPRITE_SET_APP, app_id, px, size, APPICON_LAYER_ACCENT, cx, cy, acc);
    draw_layer(r, SPRITE_SET_APP, app_id, px, size, APPICON_LAYER_INK, cx, cy, colors->ink);
    draw_layer(r, SPRITE_SET_APP, app_id, px, size, APPICON_LAYER_DETAIL, cx, cy, colors->detail);
}
