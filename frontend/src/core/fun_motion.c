/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui motion extras (core/fun.h): sticker-cut plate + confirm pop,
 * lift, toggle bounce, staggered entry. All time-based, all started by a
 * press, all ending in the static pose; motion_poke() keeps frames coming
 * only while one runs. */
#include "core/fun.h"
#include "core/draw.h"
#include "core/ui.h"

#include <stdlib.h>

/* ---- confirm pop ---- */

static Uint32   g_pop_t0;
static int      g_pop_on;
static SDL_Rect g_last_plate, g_last_key, g_pop_rect;
static Uint32   g_arm_t;   /* last A / left / right: a toggle flip right after it bounces */

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

void fun_press(input_action_t act) {
    if (act == ACT_CONFIRM || act == ACT_LEFT || act == ACT_RIGHT) g_arm_t = motion_now();
    if (act != ACT_CONFIRM || !ui_console() || motion_level() != 0) return;
    /* the plate or key that had focus when A went down */
    g_pop_rect = g_last_plate.w ? g_last_plate : g_last_key;
    g_pop_on = g_pop_rect.w > 0;
    g_pop_t0 = motion_now();
    if (g_pop_on) motion_poke();
}

void fun_cancel(void) { g_pop_on = 0; }

static int near(const SDL_Rect *a, int x, int y, int w, int h) {
    return abs(a->x - x) <= 2 && abs(a->y - y) <= 6 && abs(a->w - w) <= 2 && abs(a->h - h) <= 2;
}

/* 0..1 progress of the pop on this rect, or -1. */
static float pop_progress(int x, int y, int w, int h) {
    if (!g_pop_on) return -1;
    Uint32 el = motion_now() - g_pop_t0;
    if (el >= MO_POP) { g_pop_on = 0; return -1; }
    if (!near(&g_pop_rect, x, y, w, h)) return -1;
    motion_poke();
    return (float)el / MO_POP;
}

/* Dip to 95 % by 40 % of the time, spring 1 % past full size, settle. */
static float pop_scale(float p) {
    if (p < 0.4f) return 1.0f - 0.05f * sinf(p / 0.4f * 1.5708f);
    float q = (p - 0.4f) / 0.6f;
    return 0.95f + 0.05f * motion_ease_back(q, 1.7f);
}

void fun_plate(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int rad) {
    g_last_plate = (SDL_Rect){x, y, w, h};
    float p = pop_progress(x, y, w, h);
    if (p >= 0) {
        float s = pop_scale(p);
        int ix = (int)(w * (1.0f - s) / 2 + 0.5f), iy = (int)(h * (1.0f - s) / 2 + 0.5f);
        if (ui_dots()) ix = iy = (int)lroundf((1.0f - s) * 80);   /* the same few px all around: the words of a wide row stay on it */
        x += ix; y += iy; w -= 2 * ix; h -= 2 * iy;
    }
    draw_rrect(r, x, y, w, h, rad, th->inv_fill);
}

int fun_key_pop(int x, int y, int w, int h) {
    if (!ui_console()) return 0;
    g_last_key = (SDL_Rect){x, y, w, h};
    g_last_plate.w = 0;   /* this frame's focus is a key, not a plate */
    float p = pop_progress(x, y, w, h);
    if (p < 0) return 0;
    return (int)(h * (1.0f - pop_scale(p)) / 2 + 0.5f);
}

/* ---- lift ---- */

int fun_lift(fun_lift_t *l, int key) {
    if (!ui_console() || !l) return 0;
    if (motion_level() != 0) { l->key = key; return -4; }
    if (!l->m.init || key != l->key) {
        l->key = key;
        motion_set(&l->m, 0.0f);
        motion_to(&l->m, 1.0f, MO_LIFT);
    }
    if (!motion_running(&l->m)) return -4;
    float t = (float)(motion_now() - l->m.t0) / (float)l->m.dur;
    motion_poke();
    return -(int)(4.0f * motion_ease_back(clamp01(t), 1.7f) + 0.5f);
}

/* ---- toggle bounce ---- */

#define TG_SLOTS 16
static struct { int x, y, on; Uint32 t0, seen; } g_tg[TG_SLOTS];

float fun_toggle(int x, int y, int on, int *swell) {
    Uint32 now = motion_now();
    int hit = -1, old = 0;
    for (int i = 0; i < TG_SLOTS; ++i) {
        if (g_tg[i].seen && g_tg[i].x == x && g_tg[i].y == y) { hit = i; break; }
        if (g_tg[i].seen < g_tg[old].seen) old = i;
    }
    if (hit < 0) { hit = old; g_tg[hit].x = x; g_tg[hit].y = y; g_tg[hit].on = on; g_tg[hit].t0 = 0; }
    else if (g_tg[hit].on != on) {
        g_tg[hit].on = on;
        g_tg[hit].t0 = (motion_level() == 0 && now - g_arm_t < 400) ? now : 0;
    }
    g_tg[hit].seen = now ? now : 1;
    if (swell) *swell = 0;
    float to = on ? 1.0f : 0.0f;
    if (!g_tg[hit].t0 || now - g_tg[hit].t0 >= MO_TOGGLE) return to;
    float p = (float)(now - g_tg[hit].t0) / MO_TOGGLE;
    motion_poke();
    if (swell) *swell = (int)(4.0f * sinf(p * 3.14159f) + 0.5f);
    float e = motion_ease_back(p, 1.7f);
    return on ? e : 1.0f - e;
}

/* ---- staggered entry ---- */

#define ENTER_ITEMS 6
#define ENTER_TOTAL (MO_ENTER + (ENTER_ITEMS - 1) * MO_STAGGER)
static Uint32 g_enter_t0;
static int    g_enter_on;

/* Entry from a still: a screen with nothing of its own moving calls
 * fun_enter_static() while it draws; the shell then draws it once (the first
 * entry frame, unshifted), fun_enter_capture() reads its body rows back, and
 * every entry frame is composed from them: no re-render, and the veil is
 * computed here (fade_row) with SDL's exact blend arithmetic instead of
 * SDL_BlendFillRect over ~650 k pixels (1.3 ms a frame on a desktop core,
 * ~10 ms on a desktop efficiency core: the cost of entering a screen). */
static Uint8        *g_buf;    /* body rows [g_top, g_bot) of the still, ARGB8888 */
static SDL_Texture  *g_fade;   /* streaming: this frame's body */
static SDL_Renderer *g_fade_r;
static int           g_top, g_bot, g_have, g_keep, g_static, g_dom;
static Uint32        g_static_doms;   /* screens that ever said their frame was static */

void fun_enter_static(void) {
    g_static = 1;
    if (g_dom >= 0 && g_dom < 32) g_static_doms |= 1u << g_dom;
}

void fun_enter_free(void) {
    if (g_fade && g_fade_r) SDL_DestroyTexture(g_fade);
    g_fade = NULL; g_fade_r = NULL;
    free(g_buf);
    g_buf = NULL;
    g_have = 0;
}

int fun_enter_wants_still(int dom) {
    g_dom = dom;
    g_static = 0;
    if (!g_enter_on && g_buf) fun_enter_free();   /* the entry is over: give the memory back */
    static int off = -1;   /* POCKETOS_FULL_FRAMES=1: the plain path (dev comparisons) */
    if (off < 0) off = getenv("POCKETOS_FULL_FRAMES") != NULL;
    return !off && g_enter_on && dom >= 0 && dom < 32 && (g_static_doms >> dom & 1u);
}

int  fun_enter_have_still(void) { return g_have && g_keep && g_enter_on; }
void fun_enter_drop(void) { g_have = 0; }

void fun_enter_capture(SDL_Renderer *r, int top, int bot) {
    g_have = 0;
    if (bot <= top) return;
    if (g_fade_r != r) { g_fade = NULL; g_fade_r = r; }   /* the old renderer freed it */
    if (!g_buf || g_top != top || g_bot != bot) {
        fun_enter_free();
        g_fade_r = r;
        g_buf = malloc((size_t)SCREEN_W * 4 * (size_t)(bot - top));
        g_fade = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCREEN_W, bot - top);
        if (!g_buf || !g_fade) { fun_enter_free(); return; }
        g_top = top; g_bot = bot;
    }
    SDL_Rect rc = {0, top, SCREEN_W, bot - top};
    if (SDL_RenderReadPixels(r, &rc, SDL_PIXELFORMAT_ARGB8888, g_buf, SCREEN_W * 4) == 0) g_have = 1;
    g_keep = g_static;   /* a screen with its own tween running is drawn again next frame */
}

/* SDL_BlendFillRect's arithmetic (ARGB8888, blend): out = inva * c / 255 +
 * a * bg / 255, both truncated; x / 255 == (x + 1 + (x >> 8)) >> 8 for
 * x <= 65025. A fixed 1024 px row so the compiler vectorises it. */
static void fade_row(Uint8 *restrict d, const Uint8 *restrict s, unsigned inva, const Uint8 pre[4]) {
    for (int i = 0; i < SCREEN_W * 4; i += 4) {
        unsigned b = s[i] * inva, g = s[i + 1] * inva, rr = s[i + 2] * inva, a = s[i + 3] * inva;
        d[i] = (Uint8)(((b + 1 + (b >> 8)) >> 8) + pre[0]);
        d[i + 1] = (Uint8)(((g + 1 + (g >> 8)) >> 8) + pre[1]);
        d[i + 2] = (Uint8)(((rr + 1 + (rr >> 8)) >> 8) + pre[2]);
        d[i + 3] = (Uint8)(((a + 1 + (a >> 8)) >> 8) + pre[3]);
    }
}

void fun_enter_start(void) {
    if (!ui_console() || motion_level() != 0) return;
    g_enter_on = 1;
    g_have = 0;
    g_enter_t0 = motion_now();
    motion_poke();
}

int fun_enter_active(void) {
    if (g_enter_on && motion_now() - g_enter_t0 >= ENTER_TOTAL) g_enter_on = 0;
    return g_enter_on;
}

int fun_enter_dy(void) {
    if (!fun_enter_active()) return 0;
    float p = clamp01((float)(motion_now() - g_enter_t0) / ENTER_TOTAL);
    motion_poke();
    return (int)(10.0f * (1.0f - motion_ease(p)) + 0.5f);
}

/* Band i of the entry (y0..y1) and the case-colour veil over it (255 = hidden). */
static int enter_band(int i, int top, int bot, Uint32 el, int *y0, int *y1) {
    const ui_metrics_t *m = ui_m();
    int pitch = m->row_h + m->row_gap;
    *y0 = top + i * pitch;
    *y1 = i == ENTER_ITEMS - 1 ? bot : *y0 + pitch;
    if (*y0 >= bot) return -1;
    if (*y1 > bot) *y1 = bot;
    float p = clamp01(((float)el - (float)(i * MO_STAGGER)) / MO_ENTER);
    return (int)(255.0f * (1.0f - motion_ease(p)));
}

void fun_enter_veil(SDL_Renderer *r, const theme_t *th, int top, int bot) {
    if (!fun_enter_active()) return;
    Uint32 el = motion_now() - g_enter_t0;
    for (int i = 0; i < ENTER_ITEMS; ++i) {
        int y0, y1, a = enter_band(i, top, bot, el, &y0, &y1);
        if (a < 0) break;
        SDL_Color c = th->bg;
        c.a = (Uint8)a;
        if (!c.a) continue;   /* opaque bands are a plain fill: blending 1024 px rows is the cost here */
        SDL_SetRenderDrawBlendMode(r, c.a == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        draw_rect(r, 0, y0, SCREEN_W, y1 - y0, c);
    }
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    motion_poke();
}

void fun_enter_compose(SDL_Renderer *r, const theme_t *th, int dy, int top, int bot) {
    if (!g_have || !g_fade || top != g_top || bot != g_bot) { fun_enter_veil(r, th, top, bot); return; }
    void *px;
    int pitch;
    if (SDL_LockTexture(g_fade, NULL, &px, &pitch) != 0) { fun_enter_veil(r, th, top, bot); return; }
    static Uint8 bgrow[SCREEN_W * 4];   /* the case colour: what lies above the body */
    Uint32 bgpx = 0xFF000000u | (Uint32)th->bg.r << 16 | (Uint32)th->bg.g << 8 | th->bg.b;
    for (int x = 0; x < SCREEN_W; ++x) memcpy(bgrow + 4 * x, &bgpx, 4);
    Uint32 el = motion_now() - g_enter_t0;
    int on = fun_enter_active();
    for (int i = 0; i < ENTER_ITEMS; ++i) {
        int y0, y1, a = enter_band(i, top, bot, el, &y0, &y1);
        if (a < 0) break;
        if (!on) a = 0;
        unsigned inva = 255u - (unsigned)a;
        Uint8 pre[4] = {(Uint8)(th->bg.b * a / 255), (Uint8)(th->bg.g * a / 255), (Uint8)(th->bg.r * a / 255), (Uint8)a};
        for (int y = y0; y < y1; ++y) {
            Uint8 *d = (Uint8 *)px + (size_t)(y - top) * (size_t)pitch;
            const Uint8 *src = y - dy >= top ? g_buf + (size_t)(y - dy - top) * SCREEN_W * 4 : bgrow;
            if (!a) memcpy(d, src, SCREEN_W * 4);
            else fade_row(d, src, inva, pre);
        }
    }
    SDL_UnlockTexture(g_fade);
    SDL_SetTextureBlendMode(g_fade, SDL_BLENDMODE_NONE);
    SDL_Rect dst = {0, top, SCREEN_W, bot - top};
    SDL_RenderCopy(r, g_fade, NULL, &dst);
    if (on) motion_poke();
}
