/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Rewind with a film strip (games_rewind.h): the ring of moments, choosing one, and the drawing. A moment is a save state
 * of a fixed size plus the picture in 16-bit colour (at most 320 x 288, larger ones lose every second line). The ring is
 * one malloc: memory is only used once moments fill it. */
#include "domains/games/achv.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_rewind.h"
#include "domains/games/games_hotkeys.h"
#include "domains/games/retroarch.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/prefs.h"
#include "core/types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Frames between two moments: 2 s of play, 4 s where a state is large. Measured on the handheld: a state takes 0.3 ms
 * for NES, 4 ms for SNES, 7 ms for GBA, out of 16.7 ms for a frame. */
#define EVERY     (g_sz > (256u << 10) ? 240 : 120)
#define MAX_N     90             /* 3 minutes, large states about as long */
#define CAP       (40u << 20)    /* bytes of states */
#define MAX_STATE (2u << 20)
#define PIC_W     320
#define PIC_H     288
#define PIC_PX    (PIC_W * PIC_H)

typedef struct { unsigned id, frame; int w, h; float ar; void *ach; size_t ach_n; } moment_t;   /* id: never used twice in a session */
static moment_t       g_m[MAX_N];
static unsigned char *g_st;      /* g_n states of g_sz bytes */
static uint16_t      *g_px;      /* g_n pictures of PIC_PX */
static size_t         g_sz;
static int            g_n, g_head, g_count, g_tick, g_off, g_sys;
static unsigned       g_id, g_frame;
static int            g_sel;     /* 0 = oldest; the chosen moment while the strip is open */

#define THUMBS 24
static struct { unsigned id; int w; SDL_Texture *t; unsigned used; } g_th[THUMBS];
static SDL_Texture *g_big;
static unsigned     g_big_id, g_clock;
static motion_t     g_mo;
static Uint64       g_slow;      /* the slowest moment so far (log) */

static int slot(int i) { return (g_head - g_count + i + 2 * g_n) % g_n; }   /* i-th oldest */

static void drop_ring(void) {
    for (int i = 0; i < MAX_N; ++i) { free(g_m[i].ach); g_m[i].ach = NULL; }
    free(g_st); free(g_px);
    g_st = NULL; g_px = NULL; g_sz = 0;
    g_n = g_head = g_count = g_tick = g_off = 0;
}

void games_rw_begin(const char *folder) {
    static const char *const sys[] = {"nes", "famicom", "fc", "snes", "megadrive", "genesis", "gb", "gbc", "gba"};
    games_rw_end();
    for (size_t i = 0; i < sizeof(sys) / sizeof(sys[0]); ++i) if (!strcmp(folder, sys[i])) g_sys = 1;
}
void games_rw_close(void) {
    for (int i = 0; i < THUMBS; ++i) { if (g_th[i].t) SDL_DestroyTexture(g_th[i].t); g_th[i].t = NULL; g_th[i].id = 0; }
    if (g_big) { SDL_DestroyTexture(g_big); g_big = NULL; }
    g_big_id = 0;
}
void games_rw_end(void) {
    if (g_slow) fprintf(stderr, "[PocketOS] rewind: %u moments, the slowest took %.1f ms\n", g_id, (double)g_slow * 1e3 / (double)SDL_GetPerformanceFrequency());
    games_rw_close(); drop_ring();
    g_sys = 0; g_frame = g_id = 0; g_slow = 0;
}

static int ready(void) {
    size_t sz = retroarch_state_size();
    if (g_st && sz == g_sz) return 1;
    if (g_st) drop_ring();       /* the game changed what it saves: the old moments no longer fit */
    if (g_off) return 0;
    int n = sz && sz <= MAX_STATE ? (int)(CAP / sz) : 0;
    if (n > MAX_N) n = MAX_N;
    g_st = n ? malloc((size_t)n * sz) : NULL;
    g_px = g_st ? malloc((size_t)n * PIC_PX * sizeof(uint16_t)) : NULL;
    if (!g_px) { drop_ring(); g_off = 1; return 0; }
    g_sz = sz; g_n = n;
    fprintf(stderr, "[PocketOS] rewind: up to %d moments of %zu KB\n", n, sz / 1024);
    return 1;
}

static void keep_pic(moment_t *m, uint16_t *out) {
    unsigned w = 0, h = 0;
    const uint32_t *p = retroarch_peek_frame(&w, &h, &m->ar);
    m->w = m->h = 0;
    if (!p) return;
    unsigned sx = (w + PIC_W - 1) / PIC_W, sy = (h + PIC_H - 1) / PIC_H;
    m->w = (int)(w / sx); m->h = (int)(h / sy);
    for (int y = 0; y < m->h; ++y) {
        const uint32_t *s = p + (size_t)y * sy * w;
        for (int x = 0; x < m->w; ++x, s += sx) *out++ = (uint16_t)(((*s >> 8) & 0xF800) | ((*s >> 5) & 0x07E0) | ((*s >> 3) & 0x001F));
    }
}

static int capture(void) {
    if (!ready()) return -1;
    moment_t *m = &g_m[g_head];
    Uint64 t0 = SDL_GetPerformanceCounter();
    if (retroarch_serialize_to(g_st + (size_t)g_head * g_sz, g_sz) != 0) return -1;
    m->id = ++g_id; m->frame = g_frame;
    free(m->ach); m->ach = achv_progress(&m->ach_n);   /* counted achievements go back too */
    keep_pic(m, g_px + (size_t)g_head * PIC_PX);
    g_head = (g_head + 1) % g_n;
    if (g_count < g_n) ++g_count;
    Uint64 dt = SDL_GetPerformanceCounter() - t0;
    if (dt > g_slow) g_slow = dt;
    return 0;
}

void games_rw_frame(void) {
    if (!g_sys || !prefs_get()->game_rewind) { if (g_st) drop_ring(); return; }
    ++g_frame;
    if (g_off || ++g_tick < EVERY) return;
    g_tick = 0;
    capture();
}

int games_rw_open(app_ctx_t *ctx) {
    const char *no = !g_sys ? "Rewind works in NES, SNES, Mega Drive, Game Boy and GBA"
                   : !prefs_get()->game_rewind ? "Rewind is off in Settings" : !g_count && !g_off ? "Nothing to rewind yet" : NULL;
    if (!no && capture() != 0) no = "This game can't rewind";   /* the last picture of the strip is now */
    if (no) { shell_toast(ctx, no, 0); return 0; }
    g_tick = 0;
    g_sel = g_count - 1;
    g_mo.init = 0;
    return 1;
}

int games_rw_action(app_ctx_t *ctx, input_action_t act) {
    int d = 0;
    switch (act) {
    case ACT_LEFT: case ACT_GK_REWIND: d = -1; break;
    case ACT_RIGHT: case ACT_GK_FFWD:  d = 1; break;
    case ACT_L1: case ACT_L2: d = -5; break;
    case ACT_R1: case ACT_R2: d = 5; break;
    case ACT_BACK: g_head = (g_head - 1 + g_n) % g_n; --g_count; games_rw_close(); return RWS_BACK;   /* "now" was only for the strip */
    case ACT_CONFIRM: {
        int s = slot(g_sel);
        if (g_sel < g_count - 1 && retroarch_unserialize(g_st + (size_t)s * g_sz, g_sz) != 0) { shell_toast(ctx, "Couldn't go back there", 1); return RWS_STAY; }
        if (g_sel < g_count - 1) achv_progress_set(g_m[s].ach, g_m[s].ach_n);
        g_head = (s + 1) % g_n;
        g_count = g_sel + 1;
        g_frame = g_m[s].frame;
        games_hk_rewound();
        games_rw_close();
        return RWS_PLAY;
    }
    default: return RWS_STAY;
    }
    g_sel += d;
    if (g_sel < 0) g_sel = 0;
    if (g_sel >= g_count) g_sel = g_count - 1;
    return RWS_STAY;
}

/* ---- drawing ---- */

/* The picture averaged down (or, for the large one, as it is) into a texture. */
static SDL_Texture *texture(SDL_Renderer *r, int s, int tw, int th) {
    const moment_t *m = &g_m[s];
    const uint16_t *p = g_px + (size_t)s * PIC_PX;
    uint32_t *o = m->w > 0 && m->h > 0 ? malloc((size_t)tw * (size_t)th * 4) : NULL;
    if (!o) return NULL;
    for (int y = 0; y < th; ++y) {
        int y0 = y * m->h / th, y1 = (y + 1) * m->h / th;
        if (y1 <= y0) y1 = y0 + 1;
        for (int x = 0; x < tw; ++x) {
            int x0 = x * m->w / tw, x1 = (x + 1) * m->w / tw;
            if (x1 <= x0) x1 = x0 + 1;
            unsigned a = 0, b = 0, c = 0, k = (unsigned)((y1 - y0) * (x1 - x0));
            for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) { unsigned v = p[j * m->w + i]; a += v >> 11; b += (v >> 5) & 63; c += v & 31; }
            o[y * tw + x] = 0xFF000000u | (a * 255 / (31 * k)) << 16 | (b * 255 / (63 * k)) << 8 | c * 255 / (31 * k);
        }
    }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, tw, th);
    if (t) { SDL_UpdateTexture(t, NULL, o, tw * 4); SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE); }
    free(o);
    return t;
}

static SDL_Texture *thumb(SDL_Renderer *r, int s, int w, int h) {
    int at = 0;
    for (int i = 0; i < THUMBS; ++i) {
        if (g_th[i].t && g_th[i].id == g_m[s].id && g_th[i].w == w) { g_th[i].used = ++g_clock; return g_th[i].t; }
        if (!g_th[i].t || (g_th[at].t && g_th[i].used < g_th[at].used)) at = i;
    }
    if (g_th[at].t) SDL_DestroyTexture(g_th[at].t);
    g_th[at].t = texture(r, s, w, h);
    g_th[at].id = g_m[s].id; g_th[at].w = w; g_th[at].used = ++g_clock;
    return g_th[at].t;
}

static void age_text(int s, char *out, size_t cap) {
    unsigned sec = (g_frame - g_m[s].frame + 30) / 60;
    if (g_sel == g_count - 1) snprintf(out, cap, "Now");
    else if (sec < 60) snprintf(out, cap, "%u s ago", sec);
    else snprintf(out, cap, "%u min %u s ago", sec / 60, sec % 60);
}

static void big(SDL_Renderer *r, int s) {
    const moment_t *m = &g_m[s];
    if (g_big_id == m->id) return;
    if (g_big) SDL_DestroyTexture(g_big);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    g_big = m->w > 0 ? texture(r, s, m->w, m->h) : NULL;
    g_big_id = m->id;
}

/* The new look: the moment large, how long ago it was in dots beside it, eight moments and a line of dots under them. */
static void render_dots(app_ctx_t *ctx, SDL_Renderer *r, int s, float ar) {
    const SDL_Color black = {0x0C, 0x0C, 0x0D, 255};
    const int pitch = 127, vis = 8;
    dk_t k = gd_kit(ctx, r);
    char num[16];
    int now = g_sel == g_count - 1, sec = (int)((g_frame - g_m[s].frame + 30) / 60), x0 = 10, w = 748, h = (int)((float)w / ar);
    gd_page(&k);
    draw_rrect(r, 6, 6, 748, 561, DK_R, black);
    if (h > 561) { h = 561; w = (int)((float)h * ar); }
    SDL_Rect d = {6 + (748 - w) / 2, 6 + (561 - h) / 2, w, h};
    if (g_big) SDL_RenderCopy(r, g_big, NULL, &d);
    dots_round(r, (SDL_Rect){6, 6, 748, 561}, DK_R, k.th->bg);
    dk_tile(&k, (SDL_Rect){766, 6, 252, 561});
    if (now) dots_text(r, "Now", 892, 76, 8, k.th->text, DOTS_CENTER);
    else {
        float p = 17;
        snprintf(num, sizeof(num), "%d", sec);
        while (p > 4 && dots_text_w(num, p) > 206) p -= 0.5f;
        dots_text(r, num, 892, 162 - (int)(p * 6), p, k.th->text, DOTS_CENTER);
        gd_center(&k, sec == 1 ? "second ago" : "seconds ago", 892, 288, 230, ui_px(24), FONT_SEMIBOLD, k.th->text);
    }
    dk_text(&k, now ? "This is where you stopped" : ui_ab("Nothing changes until you press A"), 788, 440, 212, 21, 4, FONT_MEDIUM, k.th->muted);

    int first = gd_first(g_sel, g_count, vis), off = motion_follow(&g_mo, first * pitch, MO_SCROLL);
    if (g_count < vis) x0 = (SCREEN_W - g_count * pitch) / 2;
    for (int i = off / pitch; i < g_count; ++i) {
        int big_one = i == g_sel, tw = big_one ? 125 : 109, tm = big_one ? 94 : 82, th = (int)((float)tw / ar);
        if (th > tm) { th = tm; tw = (int)((float)th * ar); }
        SDL_Rect q = {x0 + i * pitch - off + (pitch - tw) / 2, 620 - th / 2, tw, th};
        if (q.x >= SCREEN_W) break;
        SDL_Texture *t = thumb(r, slot(i), tw, th);
        if (t) SDL_RenderCopy(r, t, NULL, &q); else draw_rect(r, q.x, q.y, q.w, q.h, black);
        dots_round(r, q, 12, k.th->bg);
        if (!big_one) gd_dim_box(&k, q);
    }
    int at = g_count > 1 ? g_sel * 59 / (g_count - 1) : 59;
    dots_field(r, 8, 680, 60, 1, at + 1, 16.8f, 0.6f, k.th->muted, k.th->track);
    gd_dots(&k, 8 + (int)((float)at * 16.8f + 0.5f), 680, 1, 1, 0, 1, 16.8f, 0.94f, DOTS_LIVE);
    gd_hints(ctx, r, "[A] Play from here  [</>] Choose  [L1/R1] Further  [B] Back to now", NULL);
}

void games_rw_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    if (g_count < 1) return;
    if (ui_dots()) {
        const moment_t *m = &g_m[slot(g_sel)];
        big(r, slot(g_sel));
        render_dots(ctx, r, slot(g_sel), m->ar > 0.5f && m->ar < 2.5f ? m->ar : 4.0f / 3.0f);
        return;
    }
    int s = slot(g_sel), px = ui_label_px(), hint_h = HINTBAR_H, sh = 104, bh = 132, top = SCREEN_H - hint_h - 26 - bh - 46;
    const moment_t *m = &g_m[s];
    float ar = m->ar > 0.5f && m->ar < 2.5f ? m->ar : 4.0f / 3.0f;
    draw_rect(r, 0, 0, SCREEN_W, top, (SDL_Color){0, 0, 0, 255});
    big(r, s);
    int h = top, w = (int)((float)h * ar + 0.5f);
    if (w > SCREEN_W) { w = SCREEN_W; h = (int)((float)w / ar); }
    if (g_big) SDL_RenderCopy(r, g_big, NULL, &(SDL_Rect){(SCREEN_W - w) / 2, (top - h) / 2, w, h});

    draw_rect(r, 0, top, SCREEN_W, SCREEN_H - top, th->surface);
    char age[40];
    age_text(s, age, sizeof(age));
    font_draw_center(app_font(ctx), r, age, SCREEN_W / 2, kb_ty(top + 24, px), px, FONT_SEMIBOLD, th->text);
    int sw = (int)((float)sh * ar), bw = (int)((float)bh * ar), pitch = sw + 18, cy = top + 46 + bh / 2;
    int off = motion_follow(&g_mo, g_sel * pitch, MO_SCROLL);
    for (int i = 0; i < g_count; ++i) {
        if (i == g_sel) continue;
        int x = SCREEN_W / 2 + i * pitch - off + (i < g_sel ? -(bw - sw) / 2 : (bw - sw) / 2);
        if (x + sw / 2 <= 0 || x - sw / 2 >= SCREEN_W) continue;
        SDL_Rect d = {x - sw / 2, cy - sh / 2, sw, sh};
        SDL_Texture *t = thumb(r, slot(i), sw, sh);
        if (t) SDL_RenderCopy(r, t, NULL, &d); else draw_rect(r, d.x, d.y, d.w, d.h, (SDL_Color){0, 0, 0, 255});
    }
    SDL_Rect d = {SCREEN_W / 2 + g_sel * pitch - off - bw / 2, cy - bh / 2, bw, bh};   /* the chosen one, larger, over the others */
    SDL_Texture *t = thumb(r, s, bw, bh);
    if (t) SDL_RenderCopy(r, t, NULL, &d); else draw_rect(r, d.x, d.y, d.w, d.h, (SDL_Color){0, 0, 0, 255});
    kb_focus_bar(r, th, d.x, d.y + d.h, d.w);
    shell_draw_hints(ctx, r, 32, SCREEN_H - hint_h / 2 - 15 + (ui_console() ? 0 : -3), SCREEN_W - 32, "[Left/Right] Choose   [A] Play from here   [B] Back to now");
}
