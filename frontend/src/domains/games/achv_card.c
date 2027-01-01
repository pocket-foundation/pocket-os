/* SPDX-License-Identifier: AGPL-3.0-only */
/* The card of an unlocked achievement over the game (achv_card.h). */
#include "domains/games/achv_card.h"
#include "domains/games/achv.h"
#include "domains/games/achv_pic.h"
#include "domains/games/games_mark_dots.h"
#include "domains/games/retroarch_chime.h"
#include "core/dots.h"
#include "core/fsx.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define MAX_Q   16
#define SHOW_MS 4000u
#define MOVE_MS 180u
#define CX      28
#define CY      28

typedef struct { char title[96], sub[48], badge[12]; int silent, points, got, all; } card_t;
static card_t   g_q[MAX_Q];
static int      g_n;
static unsigned g_no;          /* how many were shown: tells two cards apart */
static Uint32   g_from;        /* 0 = the first of the queue still waits */

void achv_card_push(const char *title, int points, const char *badge) {
    if (g_n && g_q[0].silent) { g_n = 0; g_from = 0; }   /* the card of the start makes room at once */
    if (g_n >= MAX_Q) return;
    card_t *c = &g_q[g_n++];
    c->silent = 0;
    int got = 0, all = 0;
    str_copy(c->title, sizeof(c->title), title ? title : "");
    str_copy(c->badge, sizeof(c->badge), badge ? badge : "");
    achv_count(&got, &all);
    c->points = points; c->got = got; c->all = all;
    if (all > 0) snprintf(c->sub, sizeof(c->sub), "Achievement \xC2\xB7 %d of %d", got, all);
    else snprintf(c->sub, sizeof(c->sub), "Achievement \xC2\xB7 %d points", points);
}

void achv_card_begin(int got, int all, int offline) {
    if (g_n >= MAX_Q) return;
    card_t *c = &g_q[g_n++];
    memset(c, 0, sizeof(*c));
    c->silent = 1;
    c->got = got; c->all = all;
    snprintf(c->title, sizeof(c->title), all == 1 ? "%d achievement" : "%d achievements", all);
    if (offline) str_copy(c->sub, sizeof(c->sub), "Offline, sent later");
    else if (got <= 0) str_copy(c->sub, sizeof(c->sub), "None unlocked yet");
    else if (got >= all) str_copy(c->sub, sizeof(c->sub), "All unlocked");
    else snprintf(c->sub, sizeof(c->sub), "%d unlocked", got);
}

void achv_card_clear(void) { g_n = 0; g_from = 0; achv_pic_free(); ra_chime_free(); }

/* The new look: in the middle of the top, always dark, with how far this game is in dots. */
static void dots(font_ctx_t *f, SDL_Renderer *r, const card_t *c, float k) {
    const int w = 560, x = (SCREEN_W - w) / 2, pic = 80, tp = ui_px(24), sp = ui_px(20), h = tp + sp + 40 > 104 ? tp + sp + 40 : 104;
    int y = 14 - (int)((1.0f - k) * (float)(14 + h)), mid = y + h / 2, tx = x + 12 + pic + 20, end = x + w - 84, pair = tp + sp + 8, by = mid + pair / 2 - sp / 2;
    char s[48];
    draw_rrect(r, x, y, w, h, 22, GMK_DARK);
    achv_pic_begin();
    achv_pic_draw(r, c->badge, 0, x + 12, mid - pic / 2, pic, (SDL_Color){0x2C, 0x2E, 0x31, 255}, GMK_INK);
    dots_round(r, (SDL_Rect){x + 12, mid - pic / 2, pic, pic}, 14, GMK_DARK);
    font_draw_ellipsis(f, r, c->title, tx, kb_ty(mid - pair / 2 + tp / 2, tp), end - tx, tp, FONT_SEMIBOLD, GMK_INK);
    if (c->silent) snprintf(s, sizeof(s), "%s", c->sub);
    else snprintf(s, sizeof(s), "%d point%s", c->points, c->points == 1 ? "" : "s");
    font_draw_ellipsis(f, r, s, tx, kb_ty(by, sp), end - tx, sp, FONT_MEDIUM, GMK_MUTED);
    int bx = tx + font_measure(f, s, sp, FONT_MEDIUM) + 22;
    if (c->all > 0 && bx + 15 * 13 <= end + 8) {
        int lit = c->got * 15 / c->all;
        dots_field(r, bx, by - 6, 15, 1, c->got > 0 && !lit ? 1 : lit, 13, 0.76f, GMK_INK, (SDL_Color){0x3A, 0x3C, 0x3F, 255});
    }
    static const char *const cup[11] = {"..#########..", "#############", "#..#######..#", "#..#######..#", ".#.#######.#.", "...#######...", "....#####....", ".....###.....", "......#......", ".....###.....", "...#######..."};
    if (!dots_have(r, "achv cup") && dots_open(47, 40)) {
        for (int j = 0; j < 11; ++j) for (int i = 0; i < 13; ++i) if (cup[j][i] == '#') dots_put(((float)i + 0.5f) * 3.6f, ((float)j + 0.5f) * 3.6f, 3.3f);
        dots_close(r, "achv cup");
    }
    dots_show(r, "achv cup", x + w - 22 - 47, mid - 20, GMK_INK);
}

/* One call when only asked for (r NULL), one more when it is drawn: only the clock decides, so both agree. */
int achv_card_mark(app_ctx_t *ctx, SDL_Renderer *r) {
    Uint32 now = SDL_GetTicks();
    if (g_n && g_from && now - g_from >= SHOW_MS) { memmove(g_q, g_q + 1, (size_t)--g_n * sizeof(g_q[0])); g_from = 0; }
    if (!g_n || (!g_from && shell_hud_active(ctx))) return 0;   /* an ordinary message first */
    if (!g_from) { g_from = now ? now : 1; ++g_no; if (!g_q[0].silent) ra_chime_play(); }
    Uint32 t = now - g_from, left = t < SHOW_MS ? SHOW_MS - t : 0;
    int moves = motion_level() == 0 && (t < MOVE_MS || left < MOVE_MS);
    if (r) {
        const theme_t *th = app_theme(ctx);
        font_ctx_t *f = app_font(ctx);
        const card_t *c = &g_q[0];
        if (ui_dots()) { dots(f, r, c, !moves ? 1.0f : motion_ease((float)(t < MOVE_MS ? t : left) / (float)MOVE_MS)); return moves ? (int)(0x40000000u | (now & 0x3fffffffu)) : (int)((g_no & 0xffffu) + 1u); }
        int tp = ui_px(26), sp = ui_px(20), pic = 56, h = tp + sp + 34, room = 560;
        if (h < pic + 24) h = pic + 24;
        int tw = font_measure(f, c->title, tp, FONT_BOLD), sw = font_measure(f, c->sub, sp, FONT_MEDIUM);
        if (sw > tw) tw = sw;
        if (tw > room) tw = room;
        float k = !moves ? 1.0f : motion_ease((float)(t < MOVE_MS ? t : left) / (float)MOVE_MS);
        int w = 12 + pic + 16 + tw + 28, y = CY - (int)((1.0f - k) * (float)(CY + h)), mid = y + h / 2, pair = tp + sp + 6;
        draw_rrect(r, CX, y, w, h, 22, th->bg);
        achv_pic_begin();
        achv_pic_draw(r, c->badge, 0, CX + 12, mid - pic / 2, pic, th->surface_2, th->text);
        int tx = CX + 12 + pic + 16;
        font_draw_ellipsis(f, r, c->title, tx, kb_ty(mid - pair / 2 + tp / 2, tp), tw, tp, FONT_BOLD, th->text);
        font_draw_ellipsis(f, r, c->sub, tx, kb_ty(mid + pair / 2 - sp / 2, sp), tw, sp, FONT_MEDIUM, th->muted);
    }
    return moves ? (int)(0x40000000u | (now & 0x3fffffffu)) : (int)((g_no & 0xffffu) + 1u);
}
