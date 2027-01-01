/* SPDX-License-Identifier: AGPL-3.0-only */
/* Media domain helpers: time formatting, seeded flat cover art, app icon,
 * Keybed empty state and key legends (see media_ui.h). */
#include "domains/media/media_ui.h"
#include "core/fun.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void media_fmt_time(int sec, char *buf, size_t cap) {
    if (sec < 0) sec = 0;
    int h = sec / 3600, m = (sec % 3600) / 60, s = sec % 60;
    if (h > 0) snprintf(buf, cap, "%d:%02d:%02d", h, m, s);
    else       snprintf(buf, cap, "%02d:%02d", m, s);
}

void media_fmt_clock(int sec, char *buf, size_t cap) {
    if (sec < 0) sec = 0;
    snprintf(buf, cap, "%02d:%02d:%02d", sec / 3600, (sec % 3600) / 60, sec % 60);
}

void media_fmt_short(int sec, char *buf, size_t cap) {
    if (sec <= 0) { snprintf(buf, cap, "--:--"); return; }
    int h = sec / 3600, m = (sec % 3600) / 60, s = sec % 60;
    if (h > 0) snprintf(buf, cap, "%d:%02d:%02d", h, m, s);
    else       snprintf(buf, cap, "%d:%02d", m, s);
}

void media_ruler_labels(int dur, char lab[5][16]) {
    for (int i = 0; i < 5; ++i) {
        if (dur <= 0) snprintf(lab[i], 16, i == 0 ? "0:00" : "--:--");
        else media_fmt_short(i == 0 ? 0 : (dur * i) / 4, lab[i], 16);
        if (dur > 0 && i == 0) snprintf(lab[i], 16, "0:00");
    }
}

unsigned media_seed(const char *s) {
    unsigned h = 2166136261u;
    for (; s && *s; ++s) h = (h ^ (unsigned char)*s) * 16777619u;
    return h;
}

/* The mock's art(seed): 8 flat palettes x 4 compositions on a 100x100 grid. */
static const Uint32 k_pal[8][4] = {
    {0x16324F, 0xC4201D, 0xF4F4F0, 0x8FB8DE}, {0x1D1D1F, 0xF6C900, 0xF4F4F0, 0x6E6E6A},
    {0x0B3D2E, 0xF6C900, 0xF4F4F0, 0x2FCB6A}, {0x0B3F8A, 0xF6C900, 0xF4F4F0, 0xC4201D},
    {0x111111, 0x3D94FF, 0xE6E6E2, 0xF6C900}, {0x5A0E12, 0xF4F4F0, 0xD8D8D4, 0x0B5FC0},
    {0x2A2B2D, 0xB2B2AC, 0xF4F4F0, 0x0A7A36}, {0x0A2A4A, 0xC4201D, 0xF1E9A8, 0x2FCB6A},
};

static SDL_Color hexc(Uint32 h) {
    SDL_Color c = {(Uint8)(h >> 16), (Uint8)(h >> 8), (Uint8)h, 255};
    return c;
}

static void cover_draw(SDL_Renderer *r, int x, int y, int sz, unsigned seed, SDL_Color mask_bg) {
    const Uint32 *p = k_pal[seed % 8u];
    SDL_Color c0 = hexc(p[0]), c1 = hexc(p[1]), c2 = hexc(p[2]), c3 = hexc(p[3]);
    unsigned k = ((seed >> 3) ^ seed) % 4u;
    float s = (float)sz / 100.0f;
#define U(v) ((int)((v) * s + 0.5f))
    SDL_Rect old; SDL_bool had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &old);
    SDL_Rect clip = {x, y, sz, sz};
    if (had) SDL_IntersectRect(&old, &clip, &clip);
    SDL_RenderSetClipRect(r, &clip);
    draw_rect(r, x, y, sz, sz, c0);
    if (k == 0) {
        draw_disc(r, x + U(50), y + U(58), U(64), c1);
        draw_rect(r, x, y + U(60), sz, sz - U(60), c2);
        draw_rect(r, x, y + U(72), sz, U(6), c3);
        draw_rect(r, x, y + U(84), sz, U(4), c3);
    } else if (k == 1) {
        draw_rect(r, x + U(14), y + U(14), U(72), U(72), c2);
        draw_disc(r, x + U(50), y + U(50), U(52), c1);
        draw_disc(r, x + U(50), y + U(50), U(16), c0);
    } else if (k == 2) {
        draw_rect(r, x, y + U(18), sz, U(8), c3);
        draw_rect(r, x, y + U(34), sz, U(8), c3);
        draw_tri(r, (float)x, (float)(y + sz), x + 45 * s, y + 34 * s, x + 90 * s, (float)(y + sz), c1);
        draw_tri(r, x + 40 * s, (float)(y + sz), x + 75 * s, y + 56 * s, x + 110 * s, (float)(y + sz), c2);
        draw_disc(r, x + U(80), y + U(24), U(20), c2);
    } else {
        draw_rect(r, x, y, U(50), U(50), c1);
        draw_rect(r, x + U(50), y + U(50), sz - U(50), sz - U(50), c3);
        draw_disc(r, x + U(50), y + U(50), U(48), c2);
        draw_rect(r, x + U(46), y + U(26), U(8), U(48), c0);
    }
#undef U
    if (had) SDL_RenderSetClipRect(r, &old); else SDL_RenderSetClipRect(r, NULL);
    /* Round the corners (radius 10) by painting the outside in the parent colour. */
    draw_ring(r, x - 8, y - 8, sz + 16, sz + 16, 18, 8, mask_bg);
}

/* Covers use large AA discs (up to 460 px): render each (seed, size, parent
 * colour) once into a target texture and blit it afterwards. Two slots cover
 * Now Playing + fullscreen. Falls back to direct drawing without targets. */
typedef struct { SDL_Texture *tex; SDL_Renderer *r; unsigned seed; int sz; Uint32 bg; Uint32 used; } cover_slot_t;
static cover_slot_t g_cover[2];
static Uint32       g_cover_tick;

void media_cover(SDL_Renderer *r, int x, int y, int sz, unsigned seed, SDL_Color mask_bg) {
    Uint32 bg = ((Uint32)mask_bg.r << 16) | ((Uint32)mask_bg.g << 8) | mask_bg.b;
    cover_slot_t *hit = NULL, *victim = &g_cover[0];
    for (int i = 0; i < 2; ++i) {
        cover_slot_t *c = &g_cover[i];
        if (c->tex && c->r == r && c->seed == seed && c->sz == sz && c->bg == bg) { hit = c; break; }
        if (c->used < victim->used) victim = c;
    }
    if (!hit && SDL_RenderTargetSupported(r)) {
        if (victim->tex && (victim->r != r || victim->sz != sz)) { SDL_DestroyTexture(victim->tex); victim->tex = NULL; }
        if (!victim->tex) victim->tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, sz, sz);
        if (victim->tex) {
            SDL_Texture *old_t = SDL_GetRenderTarget(r);
            SDL_Rect clip; SDL_bool had = SDL_RenderIsClipEnabled(r);
            SDL_RenderGetClipRect(r, &clip);
            SDL_BlendMode bm; SDL_GetRenderDrawBlendMode(r, &bm);
            if (SDL_SetRenderTarget(r, victim->tex) == 0) {
                SDL_SetTextureBlendMode(victim->tex, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
                SDL_SetRenderDrawColor(r, mask_bg.r, mask_bg.g, mask_bg.b, 255);
                SDL_RenderClear(r);
                SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
                cover_draw(r, 0, 0, sz, seed, mask_bg);
                SDL_SetRenderTarget(r, old_t);
                victim->r = r; victim->seed = seed; victim->sz = sz; victim->bg = bg;
                hit = victim;
            } else { SDL_DestroyTexture(victim->tex); victim->tex = NULL; }
            SDL_SetRenderDrawBlendMode(r, bm);
            if (had) SDL_RenderSetClipRect(r, &clip); else SDL_RenderSetClipRect(r, NULL);
        }
    }
    if (!hit) { cover_draw(r, x, y, sz, seed, mask_bg); return; }
    hit->used = ++g_cover_tick;
    SDL_Rect dst = {x, y, sz, sz};
    SDL_RenderCopy(r, hit->tex, NULL, &dst);
}

SDL_Texture *media_round_art(SDL_Renderer *r, SDL_Texture *src, unsigned seed, int sz, int rad) {
    Uint32 *px = malloc((size_t)sz * (size_t)sz * 4);
    if (!px) return NULL;
    fun_target_t sv;
    SDL_Texture *t = fun_target_begin(r, sz, sz, (SDL_Color){0, 0, 0, 255}, &sv), *out = NULL;
    if (!t) { free(px); return NULL; }
    if (src) SDL_RenderCopy(r, src, NULL, NULL); else cover_draw(r, 0, 0, sz, seed, hexc(k_pal[seed % 8u][0]));
    SDL_Rect all = {0, 0, sz, sz};
    int ok = SDL_RenderReadPixels(r, &all, SDL_PIXELFORMAT_ARGB8888, px, sz * 4) == 0;
    fun_target_end(r, &sv);
    SDL_DestroyTexture(t);
    for (int y = 0; ok && y < sz; ++y) for (int x = 0; x < sz; ++x) {
        float dx = x < rad ? rad - x - 0.5f : x >= sz - rad ? x + 0.5f - (sz - rad) : 0;
        float dy = y < rad ? rad - y - 0.5f : y >= sz - rad ? y + 0.5f - (sz - rad) : 0;
        float a = rad + 0.5f - SDL_sqrtf(dx * dx + dy * dy);
        a = a < 0 ? 0 : a > 1 ? 1 : a;
        px[y * sz + x] = (px[y * sz + x] & 0xFFFFFFu) | ((Uint32)(a * 255.0f) << 24);
    }
    if (ok && (out = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, sz, sz)) != NULL) {
        SDL_UpdateTexture(out, NULL, px, sz * 4);
        SDL_SetTextureBlendMode(out, SDL_BLENDMODE_BLEND);
    }
    free(px);
    return out;
}

/* Real cover art at sz x sz with the placeholder's rounded corners (radius 10;
 * 6 for thumbs), painted in the parent colour like cover_draw does. */
void media_cover_tex(SDL_Renderer *r, SDL_Texture *tex, int x, int y, int sz, SDL_Color mask_bg) {
    SDL_Rect dst = {x, y, sz, sz};
    SDL_RenderCopy(r, tex, NULL, &dst);
    if (sz > 96) draw_ring(r, x - 8, y - 8, sz + 16, sz + 16, 18, 8, mask_bg);
    else draw_ring(r, x - 4, y - 4, sz + 8, sz + 8, 10, 4, mask_bg);
}

/* Cheap stand-in while a thumb loads or when an album has none: a flat tile
 * with the music glyph (no per-seed AA artwork for a list of 8 rows). */
void media_thumb_blank(SDL_Renderer *r, const theme_t *th, int x, int y, int sz) {
    draw_rrect(r, x, y, sz, sz, 6, th->track);
    sprite_icon(r, ICON_MUSIC, 24, x + sz / 2, y + sz / 2, th->muted);
}

void media_appicon(SDL_Renderer *r, const theme_t *th, int app, int px, int x, int y) {
    sprite_appicon_colors_t c = sprite_appicon_theme(th);
    sprite_appicon(r, app, px, x, y, &c);
}

static void centred_lines(SDL_Renderer *r, font_ctx_t *f, const char *text, int cx, int cy,
                          int px, int style, int lh, SDL_Color c) {
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", text ? text : "");
    int lines = 1;
    for (char *p = buf; *p; ++p) if (*p == '\n') lines++;
    int y = cy - ((lines - 1) * lh) / 2;
    char *line = buf;
    for (int i = 0; i < lines; ++i, y += lh) {
        char *nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        font_draw_center(f, r, line, cx, kb_ty(y, px), px, style, c);
        if (!nl) break;
        line = nl + 1;
    }
}

void media_empty(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int top, int app,
                 const char *caption, const char *title, const char *body,
                 const char *action, int action_icon, const char *foot) {
    /* modern: Keybed sizes; console: title 40, body 24, meta 20, an 84 px key */
    const ui_metrics_t *m = ui_m();
    int con = m->console, cx = SCREEN_W / 2;
    int mpx = ui_meta_px(), tpx = con ? m->title_px : 30, bpx = con ? m->secondary_px : 20;
    int kpx = ui_label_px(), kh = con ? m->key_h : 60, ipx = con ? 32 : 24;
    if (con) top -= 16;
    if (con && app == APPICON_MUSIC) fun_ill(r, th, ILL_MUSIC, cx - 95, top, 190);   /* v5: crate with notes */
    else {
        draw_rrect(r, cx - 120, top, 240, 135, 20, th->track);
        media_appicon(r, th, app, 64, cx - 32, top + 35); /* 64 = stored size, drawn 1:1 */
    }
    int y = top + 158;
    if (caption) { font_draw_center(f, r, caption, cx, kb_ty(y, mpx), mpx, FONT_MEDIUM, th->muted); y += con ? 64 : 84; }
    else y += con ? 46 : 56;
    font_draw_center(f, r, title, cx, kb_ty(y, tpx), tpx, FONT_SEMIBOLD, th->text);
    y += con ? 50 : 44;
    centred_lines(r, f, body, cx, y, bpx, FONT_REGULAR, con ? 32 : 28, th->muted);
    y += con ? 46 : 70;
    if (action) {
        int lw = font_measure(f, action, kpx, FONT_SEMIBOLD), gw = action_icon >= 0 ? ipx + 10 : 0;
        int kw = lw + 34 + gw + (con ? 30 : 0);
        if (kw < 222) kw = 222;
        int kx = cx - kw / 2;
        SDL_Color lc = kb_key(r, th, kx, y, kw, kh, KEY_PRI, 1);
        int gx = cx - (lw + gw) / 2;
        if (action_icon >= 0) { sprite_icon(r, action_icon, ipx, gx + ipx / 2, y + kh / 2, lc); gx += gw; }
        font_draw(f, r, action, gx, kb_ty(y + kh / 2, kpx), kpx, FONT_SEMIBOLD, lc);
        y += kh;
    } else y -= con ? 6 : 40;
    if (foot) font_draw_center(f, r, foot, cx, kb_ty(y + (con ? 30 : 34), mpx), mpx, FONT_MEDIUM, th->muted);
}

/* kb_scrub with the playhead kept inside the track ends (the 26 px head and
 * its 3 px halo never overhang the content margin at 0 % / 100 %). */
void media_scrub(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w,
                 double frac, const char *const *labels, int n_labels) {
    if (!(frac >= 0.0)) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    int px = x + (int)(w * frac + 0.5);
    draw_rrect(r, x, y + 4, w, 12, 6, th->track);
    if (px - x > 0) draw_rrect(r, x, y + 4, px - x < 12 ? 12 : px - x, 12, 6, th->text);
    for (int i = 0; labels && i < n_labels; ++i) {
        if (!labels[i]) continue;
        int lx = (n_labels > 1) ? x + (w * i) / (n_labels - 1) : x, ty = kb_ty(y + 37, 16);
        if (i == 0) font_draw_tnum(f, r, labels[i], lx, ty, 16, FONT_MEDIUM, th->muted);
        else if (i == n_labels - 1) font_draw_tnum_right(f, r, labels[i], lx, ty, 16, FONT_MEDIUM, th->muted);
        else font_draw_tnum(f, r, labels[i], lx - font_measure_tnum(f, labels[i], 16, FONT_MEDIUM) / 2, ty, 16,
                            FONT_MEDIUM, th->muted);
    }
    int hx = px < x + 16 ? x + 16 : (px > x + w - 16 ? x + w - 16 : px);
    draw_disc(r, hx, y + 10, 32, th->bg);
    draw_disc(r, hx, y + 10, 26, th->play);
}
