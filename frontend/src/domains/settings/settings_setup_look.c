/* SPDX-License-Identifier: AGPL-3.0-only */
/* The step of the first start that chooses the look: Console UI or Classic UI, each as a small picture of its Home. The
 * page itself is drawn in the look that has the focus. State and keys: settings_setup.c. */
#include "domains/settings/settings_setup.h"
#include "core/dkit.h"
#include "core/kb.h"
#include "core/ui.h"
#include "core/wallpaper.h"

#define HILLS 1

static SDL_Texture *g_wall;   /* the wallpaper of Classic UI, small */
void setup_look_free(void) { if (g_wall) SDL_DestroyTexture(g_wall); g_wall = NULL; }

/* Home of Console UI: flat tiles on black, the clock in dots, the chosen tile in cream. */
static void console_home(SDL_Renderer *r, SDL_Rect q) {
    static const SDL_Rect t[7] = {{0, 0, 60, 62}, {62, 0, 38, 24}, {62, 27, 38, 35}, {0, 66, 22, 34}, {24, 66, 22, 34}, {48, 66, 24, 34}, {74, 66, 26, 34}};   /* percent */
    static const char *const pic[7] = {NULL, NULL, "pad", "note", "tv", "hill", "book"};
    const SDL_Color ink = {0xF0, 0xE8, 0xD9, 255}, tile = {0x1B, 0x1C, 0x1D, 255}, dark = {0x12, 0x12, 0x12, 255};
    draw_rrect(r, q.x, q.y, q.w, q.h, 20, (SDL_Color){0, 0, 0, 255});
    SDL_Rect in = {q.x + 12, q.y + 12, q.w - 24, q.h - 24};
    for (int i = 0; i < 7; ++i) {
        SDL_Rect b = {in.x + in.w * t[i].x / 100, in.y + in.h * t[i].y / 100, in.w * t[i].w / 100, in.h * t[i].h / 100};
        int on = i == 2;
        draw_rrect(r, b.x, b.y, b.w, b.h, 12, on ? ink : tile);
        if (pic[i]) dots_pic(r, pic[i], b.x + b.w / 2, b.y + b.h / 2, (float)q.w * (i == 2 ? 0.0075f : 0.0057f), on ? dark : ink, DOTS_CENTER);
    }
    dots_text(r, "08:41", in.x + in.w * 30 / 100, in.y + in.h * 20 / 100, (float)q.w * 0.0137f, ink, DOTS_CENTER);
    draw_disc(r, in.x + in.w - 22, in.y + in.h * 12 / 100, 14, DOTS_LIVE);
}

/* Home of Classic UI: its wallpaper, and the apps as large coloured tiles in one row. */
static void classic_home(SDL_Renderer *r, SDL_Rect q, SDL_Color round) {
    static const SDL_Color c[4] = {{0x2F, 0x5E, 0xC0, 255}, {0xC4, 0x43, 0x2D, 255}, {0x3A, 0x8A, 0x3F, 255}, {0xE0, 0xB4, 0x00, 255}};
    static const char *const pic[4] = {"pad", "note", "tv", "hill"};
    if (!g_wall) g_wall = wall_thumb(r, HILLS);
    if (g_wall) { SDL_RenderCopy(r, g_wall, NULL, &q); draw_ring(r, q.x - 8, q.y - 8, q.w + 16, q.h + 16, 28, 8, round); }
    else draw_rrect(r, q.x, q.y, q.w, q.h, 20, (SDL_Color){0x13, 0x23, 0x45, 255});
    int s = (q.w - 5 * 16) / 4, y = q.y + (q.h - s) / 2;
    for (int i = 0; i < 4; ++i) {
        int big = i == 0 ? 8 : 0, x = q.x + 16 + i * (s + 16);
        draw_rrect(r, x - big, y - big, s + 2 * big, s + 2 * big, 22, c[i]);
        dots_pic(r, pic[i], x + s / 2, y + s / 2, (float)s * (big ? 0.032f : 0.026f), (SDL_Color){244, 244, 248, 255}, DOTS_CENTER);
    }
}

void setup_look_draw(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s, int top, int bot, int left) {
    static const char *const name[2] = {"Console UI", "Classic UI"}, *const what[2] = {"New: tiles and dots, dark and calm", "Big icons on your wallpaper"};
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int w = (SCREEN_W - 2 * left - 12) / 2, tp = ui_px(30), sp = ui_px(21), text = tp + sp * 2 + 34;
    for (int i = 0; i < 2; ++i) {
        int x = left + i * (w + 12), foc = i == s->sel, h = bot - top, ph = h - text - 24, pw = ph * 4 / 3;
        if (pw > w - 48) { pw = w - 48; ph = pw * 3 / 4; }
        SDL_Color bg = kb_row_focused(foc) ? th->inv_fill : th->surface;
        draw_rrect(r, x, top, w, h, 22, bg);
        SDL_Rect q = {x + (w - pw) / 2, top + 24 + (h - text - 24 - ph) / 2, pw, ph};
        if (i == 0) console_home(r, q); else classic_home(r, q, bg);
        int y = bot - text + 14 + tp / 2;
        font_draw_center(f, r, name[i], x + w / 2, kb_ty(y, tp), tp, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_center(f, r, what[i], x + w / 2, kb_ty(y + tp / 2 + sp + 4, sp), sp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
}
