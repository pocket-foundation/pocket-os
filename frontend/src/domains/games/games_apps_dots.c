/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pieces of the pages inside Games in the new look (games_apps_dots.h): hint bar, system tag, pictures in a tile. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_cover.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/sfx.h"
#include "core/types.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

dk_t gd_kit(app_ctx_t *ctx, SDL_Renderer *r) { return (dk_t){r, app_font(ctx), app_theme(ctx)}; }

gd_ink_t gd_ink(const dk_t *k, int foc) {
    int on = kb_row_focused(foc);
    return (gd_ink_t){kb_row_fg(k->th, foc), kb_row_muted(k->th, foc), on ? DOTS_FOC_OFF : k->th->track};
}

void gd_page(const dk_t *k) { draw_rect(k->r, 0, 0, SCREEN_W, DK_BOT, k->th->bg); }

SDL_Rect gd_hints_rect(void) { return (SDL_Rect){0, DK_BOT, SCREEN_W, SCREEN_H - DK_BOT}; }

void gd_hints(app_ctx_t *ctx, SDL_Renderer *r, const char *hint, const char *meta) {
    const theme_t *th = app_theme(ctx);
    int px = ui_m()->hint_meta_px, right = SCREEN_W - 32, cy = DK_BOT + (SCREEN_H - DK_BOT) / 2;
    draw_rect(r, 0, DK_BOT, SCREEN_W, SCREEN_H - DK_BOT, th->bg);
    if (meta && meta[0]) right -= font_draw_tnum_right(app_font(ctx), r, meta, right, kb_ty(cy, px), px, FONT_MEDIUM, th->muted) + 22;
    shell_draw_hints(ctx, r, 16, cy - 15, right, hint);
}

int gd_con(const char *tag) {
    for (int i = 0; tag && i < GAMES_CON_COUNT; ++i) if (!strcmp(games_lib_console(i)->tag, tag)) return i;
    return -1;
}

void gd_system(const dk_t *k, int con, int x, int cy, int w, float p, SDL_Color tag, SDL_Color name, const char *more) {
    if (con < 0) return;
    const game_console_t *c = games_lib_console(con);
    int px = ui_px(20), tw = dots_caps_w(c->tag, p);
    char s[128];
    dots_caps(k->r, c->tag, x, cy - (int)(p * 3.5f), p, tag, DOTS_LEFT);
    snprintf(s, sizeof(s), "%s%s%s", c->full_name, more && more[0] ? ", " : "", more ? more : "");
    if (more && more[0] && font_measure(k->f, s, px, FONT_MEDIUM) > w - tw - 14) snprintf(s, sizeof(s), "%s", more);   /* a code is never cut */
    font_draw_ellipsis(k->f, k->r, s, x + tw + 14, kb_ty(cy, px), w - tw - 14, px, FONT_MEDIUM, name);
}

void gd_word(const dk_t *k, const char *word, int x, int y, int live) {
    draw_rrect(k->r, x, y, dots_text_w(word, 3.4f) + 30, 52, 16, live ? (SDL_Color){0x18, 0x19, 0x1B, 255} : k->th->surface);
    dots_text(k->r, word, x + 15, y + 11, 3.4f, live ? DOTS_LIVE : k->th->text, DOTS_LEFT);
}

static void smooth(SDL_Texture *t) {
#if SDL_VERSION_ATLEAST(2, 0, 12)
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#else
    (void)t;
#endif
}

static SDL_Rect whole(SDL_Texture *t, const SDL_Rect *src) {
    SDL_Rect s = {0, 0, 1, 1};
    if (src && src->w > 0 && src->h > 0) return *src;
    SDL_QueryTexture(t, NULL, NULL, &s.w, &s.h);
    return s;
}

void gd_fill(const dk_t *k, SDL_Texture *t, const SDL_Rect *src, SDL_Rect q, int rad, SDL_Color around) {
    SDL_Rect s = whole(t, src);
    if (s.w * q.h > s.h * q.w) { int w = s.h * q.w / q.h; s.x += (s.w - w) / 2; s.w = w > 0 ? w : 1; }
    else { int h = s.w * q.h / q.w; s.y += (s.h - h) / 2; s.h = h > 0 ? h : 1; }
    smooth(t);
    SDL_RenderCopy(k->r, t, &s, &q);
    if (rad) dots_round(k->r, q, rad, around);
}

SDL_Rect gd_fit(const dk_t *k, SDL_Texture *t, const SDL_Rect *src, SDL_Rect q, int rad, SDL_Color around) {
    SDL_Rect s = whole(t, src), d = {q.x, q.y, q.w, q.w * s.h / s.w};
    if (d.h > q.h) { d.h = q.h; d.w = q.h * s.w / s.h; }
    d.x = q.x + (q.w - d.w) / 2;
    d.y = q.y + (q.h - d.h) / 2;
    smooth(t);
    SDL_RenderCopy(k->r, t, &s, &d);
    if (rad) dots_round(k->r, d, rad, around);
    return d;
}

void gd_dim_box(const dk_t *k, SDL_Rect q) {
    SDL_Color c = k->th->bg;
    c.a = ui_light() ? 51 : 97;
    SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
    draw_rect(k->r, q.x, q.y, q.w, q.h, c);
}

void gd_app_cover(const dk_t *k, const game_rom_t *rom, SDL_Rect q, int rad, SDL_Color mat, SDL_Color around, int fill) {
    SDL_Rect src;
    SDL_Texture *t = rom ? games_cover_get_src(k->r, rom, &src) : NULL;
    if (t && fill) { gd_fill(k, t, &src, q, rad, around); return; }
    draw_rrect(k->r, q.x, q.y, q.w, q.h, rad, mat);
    if (t) { gd_fit(k, t, &src, q, rad, mat); return; }
    if (!rom || games_cover_pending(rom)) return;
    const char *tag = games_lib_console(rom->con)->tag;
    float p = q.w > 200 ? 8 : 3;
    while (p > 1.6f && dots_caps_w(tag, p) > q.w - 10) p -= 0.2f;
    dots_caps(k->r, tag, q.x + q.w / 2, q.y + q.h / 2 - (int)(p * 3.5f), p, k->th->muted, DOTS_CENTER);
}

int gd_first(int sel, int n, int vis) {
    int t = sel - vis / 2;
    if (t > n - vis) t = n - vis;
    return t < 0 ? 0 : t;
}

void gd_dots(const dk_t *k, int x, int y, int cols, int rows, int from, int to, float p, float size, SDL_Color c) {
    SDL_Color none = {0, 0, 0, 0};
    for (int j = from / cols; j < rows && j * cols < to; ++j) {   /* a row at a time: few shapes, whatever the numbers */
        int a = from > j * cols ? from - j * cols : 0, b = to < (j + 1) * cols ? to - j * cols : cols;
        if (b > a) dots_field(k->r, x + (int)((float)a * p + 0.5f), y + (int)((float)j * p + 0.5f), b - a, 1, b - a, p, size, c, none);
    }
}

void gd_center(const dk_t *k, const char *s, int cx, int cy, int w, int px, int style, SDL_Color c) {
    int tw = font_measure(k->f, s, px, style);
    if (tw > w) tw = w;
    font_draw_ellipsis(k->f, k->r, s, cx - tw / 2, kb_ty(cy, px), tw + 1, px, style, c);
}

void gd_right(const dk_t *k, const char *s, int rx, int cy, int px, int style, SDL_Color c) {
    font_draw_right(k->f, k->r, s, rx, kb_ty(cy, px), px, style, c);
}

void gd_ago(long long t, char *out, size_t cap) {
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    long long now = (long long)clock_now(), d = now - t;
    out[0] = '\0';
    if (t < CLOCK_VALID_EPOCH || !clock_valid() || d < 0) return;
    time_t tt = (time_t)t;
    struct tm tm, tn;
    localtime_r(&tt, &tm);
    clock_local(&tn);
    struct tm a = {.tm_year = tn.tm_year, .tm_mon = tn.tm_mon, .tm_mday = tn.tm_mday, .tm_hour = 12, .tm_isdst = -1};   /* noon to noon: */
    struct tm b = {.tm_year = tm.tm_year, .tm_mon = tm.tm_mon, .tm_mday = tm.tm_mday, .tm_hour = 12, .tm_isdst = -1};   /* whole days */
    int days = (int)((mktime(&a) - mktime(&b) + 43200) / 86400);
    if (d < 60) snprintf(out, cap, "Just now");
    else if (d < 3600) snprintf(out, cap, "%d min ago", (int)(d / 60));
    else if (days == 0) snprintf(out, cap, "%d h ago", (int)(d / 3600));
    else if (days == 1) snprintf(out, cap, "Yesterday");
    else if (days < 14) snprintf(out, cap, "%d days ago", days);
    else if (tm.tm_year == tn.tm_year || days < 180) snprintf(out, cap, "%d %s", tm.tm_mday, mon[tm.tm_mon % 12]);
    else snprintf(out, cap, "%s %d", mon[tm.tm_mon % 12], tm.tm_year + 1900);
}

void gd_plus(const dk_t *k, int cx, int cy, float p, SDL_Color c) {
    int o = (int)(p * 2.5f);
    gd_dots(k, cx - o, cy - (int)(p / 2), 5, 1, 0, 5, p, 0.9f, c);
    gd_dots(k, cx - (int)(p / 2), cy - o, 1, 5, 0, 2, p, 0.9f, c);
    gd_dots(k, cx - (int)(p / 2), cy - o, 1, 5, 3, 5, p, 0.9f, c);
}

int gd_side_head(const dk_t *k, const char *name, const char *note) {
    int h = dk_say(k, name, 24, 22, 412, 4, 2.6f, 1, k->th->text), y = 32 + h;
    if (note && note[0]) y += 6 + dk_text(k, note, 24, y + 6, 412, 18, 1, FONT_MEDIUM, k->th->muted);
    return y + 14;
}

int gd_switch(const dk_t *k, int on, int rx, int cy, int foc) {
    int px = ui_px(18), x = rx - 39;
    sfx_toggle_seen(x, cy, on);
    dots_field(k->r, x, cy - 6, 3, 1, on ? 3 : 0, 13, 0.8f, kb_row_fg(k->th, foc), kb_row_focused(foc) ? DOTS_FOC_OFF : k->th->control);
    return x - 14 - font_draw_right(k->f, k->r, on ? "On" : "Off", x - 14, kb_ty(cy, px), px, FONT_MEDIUM, on ? kb_row_fg(k->th, foc) : kb_row_muted(k->th, foc));
}

void gd_help(const dk_t *k, const char *s) {
    if (s && s[0]) dk_text(k, s, 30, ui_px(20) >= 26 ? 626 : 640, 964, 19, 2, FONT_MEDIUM, k->th->muted);
}

void gd_choice(const dk_t *k, SDL_Rect q, const char *label, int foc) {
    int on = kb_row_focused(foc);
    draw_rrect(k->r, q.x, q.y, q.w, q.h, 18, on ? k->th->inv_fill : k->th->surface_2);
    gd_center(k, label, q.x + q.w / 2, q.y + q.h / 2, q.w - 24, ui_px(23), FONT_SEMIBOLD, on ? k->th->inv_fg : k->th->text);
}
