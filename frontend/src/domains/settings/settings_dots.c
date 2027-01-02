/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings in the new look: nine tiles whose dot pictures show the state (volume, radio, battery, clock...),
 * and the meters and switches of the rows. The rows themselves stay in settings_view.c (settings_dots.h). */
#include "domains/settings/settings_dots.h"
#include "domains/settings/settings_net.h"
#include "domains/settings/settings_screen.h"
#include "core/clock.h"
#include "core/dots.h"
#include "core/kb.h"
#include "core/moves.h"
#include "core/prefs.h"
#include "core/sfx.h"
#include "core/sys_hw.h"
#include "core/ui.h"

#include <math.h>
#include <stdio.h>

void settings_dots_head(app_ctx_t *ctx, SDL_Renderer *r, const char *name, int at, int n) {
    const theme_t *th = app_theme(ctx);
    dots_text(r, name, 24, 16, 5, th->text, DOTS_LEFT);
    if (n < 1) return;
    char s[24];
    int px = ui_px(20);
    snprintf(s, sizeof(s), "%d of %d", at, n);
    font_draw_tnum_right(app_font(ctx), r, s, SCREEN_W - 24, kb_ty(40, px), px, FONT_MEDIUM, th->muted);
}

void settings_dots_page(app_ctx_t *ctx, SDL_Renderer *r, const char *name, const char *note) {
    const theme_t *th = app_theme(ctx);
    draw_rect(r, 0, 0, SCREEN_W, KB_CONTENT_H, th->bg);
    settings_dots_head(ctx, r, name, 0, 0);
    int px = ui_px(19), x = 24 + dots_text_w(name, 5) + 32, w = note ? font_measure(app_font(ctx), note, px, FONT_MEDIUM) : 0;
    if (w > SCREEN_W - 24 - x) w = SCREEN_W - 24 - x;
    if (note) font_draw_ellipsis(app_font(ctx), r, note, SCREEN_W - 24 - w, kb_ty(40, px), w + 1, px, FONT_MEDIUM, th->muted);
}

void settings_dots_plate(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int foc) {
    if (foc) kb_row(r, th, x, y, w, h, 1);
    else dots_line(r, x + 18, y + h + 4, w - 36, th->track);
}

/* ---- the pictures of the tiles, 78 px high ---- */

/* A shape in two tones: the lit dots and the ones that are out are a texture each. */
typedef struct { SDL_Renderer *r; int x, y; SDL_Color ink, off; } pic_t;
#define P 7.0f

static void wedge(const pic_t *c, int vol) {
    int n = (vol * 16 + 50) / 100;
    if (n > 16) n = 16;
    if (vol > 0 && n < 1) n = 1;
    for (int lit = 0; lit < 2; ++lit) {
        char key[24];
        snprintf(key, sizeof(key), "wedge%d %d", n, lit);
        if (!dots_have(c->r, key) && dots_open(114, 80)) {
            for (int i = lit ? 0 : n; i < (lit ? n : 16); ++i)
                for (int j = 0; j <= i * 10 / 15; ++j) dots_put(3.5f + (float)i * P, 73 - (float)j * P, lit ? 5.9f : 4.2f);
            dots_close(c->r, key);
        }
        dots_show(c->r, key, c->x, c->y, lit ? c->ink : c->off);
    }
}

static void fan(const pic_t *c, int bars) {   /* 0..3 rings lit */
    static const float k_r[3] = {5.4f, 9.4f, 13.4f};
    const float p = 5.2f, cx = 66, cy = 76;
    for (int k = 0; k < 4; ++k) {
        char key[16];
        snprintf(key, sizeof(key), "fan%d", k);
        if (!dots_have(c->r, key) && dots_open(134, 84)) {
            if (k == 0) {
                static const float k_d[7][2] = {{-.5f, -.5f}, {.5f, -.5f}, {-.5f, .5f}, {.5f, .5f}, {-1.5f, 0}, {1.5f, 0}, {0, -1.5f}};
                for (int i = 0; i < 7; ++i) dots_put(cx + k_d[i][0] * p, cy - 4 + k_d[i][1] * p, p * 0.92f);
            }
            for (int e = 0; k > 0 && e < 2; ++e) {
                float rr = k_r[k - 1] - (float)e * 1.15f;
                int n = (int)(rr * 1.75f + 0.5f);
                for (int i = 0; i <= n; ++i) {
                    float t = (-50 + 100 * (float)i / (float)n) * 3.14159265f / 180;
                    dots_put(cx + rr * p * sinf(t), cy - rr * p * cosf(t), p * 0.86f);
                }
            }
            dots_close(c->r, key);
        }
        dots_show(c->r, key, c->x, c->y, bars >= k && bars >= 0 ? c->ink : c->off);
    }
}

static void buttons(const pic_t *c, int swap) {
    const char *key = "cross";
    if (!dots_have(c->r, key) && dots_open(72, 80)) {
        for (int i = 0; i < 9; ++i) for (int j = 0; j < 9; ++j) if ((i > 2 && i < 6) || (j > 2 && j < 6)) dots_put(4 + (float)i * 7.6f, 9 + (float)j * 7.6f, 6.4f);
        dots_close(c->r, key);
    }
    dots_show(c->r, key, c->x, c->y, c->ink);
    static const int k_at[4][2] = {{160, 39}, {132, 67}, {132, 11}, {104, 39}};   /* right, bottom, top, left */
    for (int i = 0; i < 4; ++i) draw_disc(c->r, c->x + k_at[i][0], c->y + k_at[i][1], 24, i == (swap ? 1 : 0) ? c->ink : c->off);
}

static void battery(const pic_t *c, int pct) {
    int n = (pct * 14 + 50) / 100;
    for (int lit = 0; lit < 2; ++lit) {
        char key[24];
        snprintf(key, sizeof(key), "cell%d %d", n, lit);
        if (!dots_have(c->r, key) && dots_open(140, 80)) {
            for (int i = 0; i < 18; ++i)
                for (int j = 0; j < 10; ++j) {
                    int ex = i == 0 || i == 17, ey = j == 0 || j == 9, in = i > 1 && i < 16 && j > 1 && j < 8;
                    if ((lit && ((ex || ey) && !(ex && ey))) || (in && (i - 2 < n) == lit)) dots_put(3.5f + (float)i * P, 7 + (float)j * P, lit ? 5.9f : 4.2f);
                }
            for (int j = 3; lit && j < 7; ++j) dots_put(3.5f + 18.4f * P, 7 + (float)j * P, 5.9f);
            dots_close(c->r, key);
        }
        dots_show(c->r, key, c->x, c->y, lit ? c->ink : c->off);
    }
}

static void picture(const pic_t *c, int cat) {
    char s[16];
    int pct = -1, chg = 0, lv;
    switch (cat) {
    case CAT_LOOK:    dots_pic(c->r, "moon", c->x, c->y + 39, P, c->ink, DOTS_LEFT); break;
    case CAT_SOUND:   wedge(c, set_row(SID_VOLUME)->value); break;
    case CAT_NET:     lv = settings_net_bar_level(); fan(c, lv < 1 || lv > 4 ? -1 : lv > 2 ? 3 : lv); break;
    case CAT_APPS:    dots_pic(c->r, "pad", c->x, c->y + 39, P, c->ink, DOTS_LEFT); break;
    case CAT_BUTTONS: buttons(c, ui_swap_ab()); break;
    case CAT_POWER:   sys_hw_get_battery(&pct, &chg); battery(c, pct < 0 ? 100 : pct); break;
    case CAT_LOCK:    dots_pic(c->r, "lock", c->x, c->y + 39, P, c->ink, DOTS_LEFT); break;
    case CAT_TIME:
        clock_hm(s, sizeof(s), prefs_get()->time_24h);
        for (char *q = s; *q; ++q) if (*q == ' ') *q = '\0';   /* without am / pm: the row says it */
        dots_time(c->r, s, c->x, c->y + 14, P, c->ink, DOTS_LEFT);
        break;
    default:          dots_pic(c->r, "chip", c->x, c->y + 39, P, c->ink, DOTS_LEFT); break;
    }
}

static mv_flow_t g_fill;

SDL_Rect settings_dots_tile(int cat) { return (SDL_Rect){6 + (cat % 3) * 340, 78 + (cat / 3) * 208, 332, 200}; }

static void tile(void *ud, int i, SDL_Rect q, int on) {
    app_ctx_t *ctx = ((void **)ud)[0];
    SDL_Renderer *r = ((void **)ud)[1];
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const int x = q.x, y = q.y, w = q.w, h = q.h, pad = 22, np = ui_px(25), sp = ui_px(19), cp = ui_px(17);
    int foc = kb_row_focused(on), n = set_changed_in(i);
    SDL_Color mut = foc ? th->inv_muted : th->muted, ink = foc ? th->inv_fg : th->text;
    draw_rrect(r, x, y, w, h, 20, foc ? th->inv_fill : th->surface);
    picture(&(pic_t){r, x + pad, y + 20, ink, foc ? DOTS_FOC_OFF : th->track}, i);
    char s[96];
    if (i == CAT_SYSTEM && settings_update_waiting()) {
        int sw = font_draw_right(f, r, "Update", x + w - 20, kb_ty(y + 30, cp), cp, FONT_SEMIBOLD, mut);
        draw_disc(r, x + w - 34 - sw, y + 31, 12, DOTS_LIVE);
    } else if (n) {
        snprintf(s, sizeof(s), "%d changed", n);
        int sw = font_draw_right(f, r, s, x + w - 20, kb_ty(y + 30, cp), cp, FONT_MEDIUM, mut);
        draw_disc(r, x + w - 34 - sw, y + 31, 10, DOTS_LIVE);
    }
    set_cat_summary(i, s, sizeof(s));
    font_draw_ellipsis(f, r, g_cat_names[i], x + pad, kb_ty(y + h - 26 - sp - np / 2, np), w - 2 * pad, np, FONT_SEMIBOLD, ink);
    font_draw_ellipsis(f, r, s, x + pad, kb_ty(y + h - 26, sp), w - 2 * pad, sp, FONT_MEDIUM, mut);
}

void settings_dots_grid(app_ctx_t *ctx, SDL_Renderer *r, int cat) {
    void *ud[2] = {ctx, r};
    mv_flow_see(&g_fill, cat, mv_act(), 1);
    settings_dots_head(ctx, r, "Settings", 0, 0);
    for (int i = 0; i < SET_CAT_COUNT; ++i) {
        SDL_Rect q = settings_dots_tile(i);
        if (mv_shows(r, (SDL_Rect){q.x - 6, q.y - 6, q.w + 12, q.h + 12})) mv_flow_tile(r, &g_fill, i, q, tile, ud);
    }
}

int settings_dots_damage(int cat, SDL_Rect *out) { return cat == g_fill.to ? mv_flow_damage(&g_fill, settings_dots_tile, out, 4) : 0; }

/* ---- the right side of a row ---- */

int settings_dots_level(app_ctx_t *ctx, SDL_Renderer *r, int id, int v, int max, const char *s, int rx, int cy, int foc) {
    const theme_t *th = app_theme(ctx);
    int px = settings_value_px(), n = max > 0 ? (v * 20 + max / 2) / max : 0, w = font_measure(app_font(ctx), "100 %", px, FONT_MONO);
    if (v > 0 && n < 1) n = 1;
    font_draw_right(app_font(ctx), r, s, rx, kb_ty(cy, px), px, FONT_MONO, kb_row_muted(th, foc));
    int x = rx - w - 18 - 260;
    SDL_Color fg = kb_row_fg(th, foc), off = kb_row_focused(foc) ? DOTS_FOC_OFF : th->track;
    if (!id || !mv_meter(r, id, &(mv_meter_t){x, cy - 6, 20, 1, 13, 0.76f, fg, fg, off, 20}, n, 100)) dots_field(r, x, cy - 6, 20, 1, n, 13, 0.76f, fg, off);
    return x;
}

/* Three dots, lit or out, and the word: the word alone tells it too. */
int settings_dots_switch(app_ctx_t *ctx, SDL_Renderer *r, int id, int on, int rx, int cy, int foc) {
    const theme_t *th = app_theme(ctx);
    int px = settings_value_px(), x = rx - 39;
    sfx_toggle_seen(x, cy, on);
    SDL_Color fg = kb_row_fg(th, foc), off = kb_row_focused(foc) ? DOTS_FOC_OFF : th->control;
    if (!id || !mv_meter(r, id, &(mv_meter_t){x, cy - 6, 3, 1, 13, 0.8f, fg, fg, off, 3}, on ? 3 : 0, 70)) dots_field(r, x, cy - 6, 3, 1, on ? 3 : 0, 13, 0.8f, fg, off);
    return x - 14 - font_draw_right(app_font(ctx), r, on ? "On" : "Off", x - 14, kb_ty(cy, px), px, FONT_MEDIUM, on ? kb_row_fg(th, foc) : kb_row_muted(th, foc));
}

void settings_dots_arrow(SDL_Renderer *r, int tip, int cy, int dir, SDL_Color c) {
    const char *key = dir > 0 ? "chevron>" : "chevron<";
    if (!dots_have(r, key) && dots_open(11, 20)) {
        for (int i = 0; i <= 28; ++i) {   /* a round pen along both strokes */
            float t = (float)i / 14, at = t < 1 ? t : 2 - t;
            dots_put(dir > 0 ? 2 + 7 * at : 9 - 7 * at, 3 + 7 * t, 3.4f);
        }
        dots_close(r, key);
    }
    dots_show(r, key, dir > 0 ? tip - 11 : tip, cy - 10, c);
}
