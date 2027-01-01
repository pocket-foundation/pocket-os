/* SPDX-License-Identifier: AGPL-3.0-only */
/* Console ui systems shelf (docs/ux/02-content-and-utility-apps.md §1.1b):
 * the systems as cartridges, four across (X resumes the last game): each the system's picture (games_sysart.h), or the pixel badge
 * when it has none, with its name under it.
 * The next row peeks in under the last full one and rows glide (MO_SCROLL).
 * Every label, sticker and tilt is baked once (games_look.h). */
#include "domains/games/games_sysgrid.h"
#include "core/draw.h"
#include "core/fun.h"
#include "core/kb.h"
#include "core/motion.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "domains/games/games_dots_shelf.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_library.h"
#include "domains/games/games_look.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_sysart.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>

#define SG_COLS  4
#define SG_GAP   20
#define SG_TW    225
#define SG_TH    264
#define SG_PITCH (SG_TH + SG_GAP)
#define SG_RAD   24
#define SG_IC    164          /* picture box, SG_IY from the tile top */
#define SG_IY    32
#define SG_LY    224          /* name: centre line */
#define SG_LW    (SG_TW - 12)
#define GRID_Y   92
#define PEEK     40

static int      g_grid = 1;   /* console ui: the shelf is the first level */
static int      g_row0;       /* first row in view (edge scrolling) */
static motion_t g_scroll;

int  games_sysgrid_shown(void) { return ui_console() && g_grid; }
void games_sysgrid_show(int on) { g_grid = on ? 1 : 0; if (on) games_ports_peek_off(); }

int games_sysgrid_on_action(input_action_t act, int *tab) {
    int n = games_wall_tab_count(), t = *tab;
    if (act == ACT_BACK) return SG_LEAVE;
    if (act == ACT_CONFIRM) return n > 0 ? SG_OPEN : SG_NONE;
    if (act == ACT_CTX) return games_sysgrid_x_ports(t) || games_jump_get()->ok ? SG_X : SG_NONE;   /* X: portmaster, else resume */
    if (ui_dots()) t = gd_shelf_move(act, t);
    else if (act == ACT_LEFT && t > 0) --t;
    else if (act == ACT_RIGHT && t < n - 1) ++t;
    else if (act == ACT_UP && t >= SG_COLS) t -= SG_COLS;
    else if (act == ACT_DOWN && (t / SG_COLS) < (n - 1) / SG_COLS) t = t + SG_COLS < n ? t + SG_COLS : n - 1;
    else if (act == ACT_L1 || act == ACT_L2) t = t >= 2 * SG_COLS ? t - 2 * SG_COLS : 0;   /* page: two rows */
    else if (act == ACT_R1 || act == ACT_R2) t = t + 2 * SG_COLS < n ? t + 2 * SG_COLS : n - 1;
    if (t == *tab) return SG_NONE;
    *tab = t;
    return SG_MOVED;
}

int games_sysgrid_x_ports(int tab) {
    int pc = games_ports_con();
    return pc >= 0 && games_wall_tab_con(tab) == pc;
}

/* Status stickers are yellow ("needs a bios"), never red (user decision 2026-12-13). */
static const char *tile_state(int con) {
    if (con >= 0 && con == games_ports_con() && games_wall_game_count(con) <= 0) return games_ports_pm_installed() ? "No ports yet" : "Get PortMaster";
    return games_sys_block(con);
}

const char *games_sysgrid_hint(int tab) {
    if (games_sysgrid_x_ports(tab)) return "[A] Open  [X] PortMaster  [Y] Options  [B] Back";
    if (games_wall_tab_con(tab) == WALL_TAB_REFRESH) return "[A] Refresh  [Y] Options  [B] Back";
    const games_jump_t *j = games_jump_get();
    if (!j->ok) return "[A] Open  [Y] Options  [B] Back";
    return j->saved ? "[A] Open  [X] Resume  [Y] Options  [B] Back" : "[A] Open  [X] Last Game  [Y] Options  [B] Back";
}

/* Shelf: the game X starts, "<title> · 2 h ago", cut here: the hint bar does not cut by width. */
const char *games_sysgrid_last(const app_ctx_t *ctx, int tab) {
    static char m[64];
    const games_jump_t *j = games_jump_get();
    if (!j->ok || games_sysgrid_x_ports(tab)) return NULL;
    const char *title = games_lib_roms(j->con, NULL)[j->idx].title;
    font_ctx_t *f = app_font(ctx);
    char t[44];
    int px = ui_m()->hint_meta_px;
    snprintf(t, sizeof(t), "%.40s", title);
    size_t l = strlen(t);
    if (strlen(title) > l || font_measure(f, t, px, FONT_MEDIUM) > 200)
        do {   /* one letter less, never half of one, until it fits with its dots */
            do --l; while (l > 0 && ((unsigned char)t[l] & 0xC0) == 0x80);
            snprintf(t + l, sizeof(t) - l, "...");
        } while (l > 1 && font_measure(f, t, px, FONT_MEDIUM) > 200);
    snprintf(m, sizeof(m), "%s%s%.14s", t, j->ago[0] ? " \xC2\xB7 " : "", j->ago);
    return m;
}

/* The system's name under its picture: one line, on every tile (user decision 2026-12-22). */
static void draw_name(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int con, int foc) {
    const char *n = games_wall_label(con);
    int px = ui_m()->secondary_px;
    /* measured in the focused weight, so the focus never changes the wording */
    if (font_measure(f, n, px, FONT_BOLD) > SG_LW) n = games_wall_label_short(con);
    int st = foc ? FONT_BOLD : FONT_SEMIBOLD, w = font_measure(f, n, px, st);
    if (w > SG_LW) w = SG_LW;
    if (kb_row_focused(foc))   /* focus: the name sits on the plate, the picture stays bare */
        draw_rrect(r, x + (SG_TW - w) / 2 - 6, y + SG_LY - px / 2 - 8, w + 12, px + 16, (px + 16) / 2, th->inv_fill);
    font_draw_ellipsis(f, r, n, x + (SG_TW - w) / 2, kb_ty(y + SG_LY, px), SG_LW, px, st, kb_row_fg(th, foc));
}

/* A shelf tile: the system's picture (the pixel badge when it has none) and its
 * name under it, no card. Focus: a highlight box behind both (no ring). No game
 * count; a state sticker ("no emulator", "needs a bios") at the top right. */
static void draw_tile(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int con, int foc) {
    const char *state = tile_state(con);
    if (foc && !kb_focus_suppressed())   /* the highlight is the box alone, no ring */
        draw_rrect(r, x, y, SG_TW, SG_TH, SG_RAD, th->surface);
    /* one square for every picture, so tall and wide ones weigh alike */
    if (!games_sysart_draw(r, con, (SDL_Rect){x + (SG_TW - SG_IC) / 2, y + SG_IY, SG_IC, SG_IC}))
        games_icon_draw_box(r, games_icon_for_tab_con(con), SG_TW - 64, 96, x + 32, y + SG_IY + (SG_IC - 96) / 2, th->text);
    draw_name(r, f, th, x, y, con, foc);
    if (state && y + SG_TH * 2 / 3 < ui_content_bot())   /* not alone at the edge; fixed 20 px: the longest one just fits the tile */
        glook_sticker(r, f, x + SG_TW - 10, y + 4, state, 20, th->play, th->play_fg, 0, 3);
}

/* ---- render ---- */

void games_sysgrid_render(app_ctx_t *ctx, SDL_Renderer *r, int tab) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int n = games_wall_tab_count(), row = tab / SG_COLS, rows = (n + SG_COLS - 1) / SG_COLS;
    int gtop = GRID_Y, ctop = ui_content_top(), cbot = ui_content_bot();
    /* edge scrolling by rows; further
     * down whole rows from the top, the next one peeking in under the last */
    int vis = (cbot - GRID_Y - PEEK + SG_GAP) / SG_PITCH;
    ui_scroll_follow(&g_row0, row, vis < 1 ? 1 : vis, rows);
    int sc = motion_follow(&g_scroll, g_row0 * SG_PITCH, MO_SCROLL);

    SDL_Rect keep, clip = {0, ctop, SCREEN_W, cbot - ctop};
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &keep);
    SDL_RenderSetClipRect(r, &clip);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    static fun_lift_t lift_st;
    int foc_ok = !kb_focus_suppressed();
    int lift = fun_lift(&lift_st, tab) * 3 / 2;   /* the focused cartridge rises */
    for (int i = 0; i < n; ++i) {
        int y = gtop + (i / SG_COLS) * SG_PITCH - sc;
        if (y + SG_TH <= ctop || y >= cbot) continue;
        if (i == tab && foc_ok) continue;   /* drawn last, over its neighbours' gaps */
        draw_tile(r, f, th, 32 + (i % SG_COLS) * (SG_TW + SG_GAP), y, games_wall_tab_con(i), 0);
    }
    if (tab >= 0 && tab < n && foc_ok)
        draw_tile(r, f, th, 32 + (tab % SG_COLS) * (SG_TW + SG_GAP), gtop + row * SG_PITCH - sc + lift,
                  games_wall_tab_con(tab), 1);
    if (games_wall_no_games()) games_wall_no_games_text(r, f, th, 56, GRID_Y + SG_TH + 56);   /* under the one row of tiles */
    SDL_RenderSetClipRect(r, had ? &keep : NULL);
}
