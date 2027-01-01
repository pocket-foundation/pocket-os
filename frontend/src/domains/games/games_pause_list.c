/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pause menu drawer, both looks (docs/ux/02-content-and-utility-apps.md §1.5).
 * Page 0, short: resume, save | load, change disc (multi-disc games), fast
 * forward, game options, switch game, and reset | quit on the drawer's floor. Page 1,
 * game options: volume, display & sound, cheats, core options, finished. Everything fits at the
 * standard text size; larger console text scrolls. Icons stand bare in one
 * column, values in one right-aligned column; rows that open something end in a
 * chevron, steppers show theirs only while focused. */
#include "domains/games/achv.h"
#include "domains/games/achv_pic.h"
#include "domains/games/games_code.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_time.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch_turbo.h"
#include "domains/games/games_ui.h"
#include "domains/games/retroarch.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_library.h"
#include "domains/games/games_icons.h"
#include "domains/games/games_state.h"
#include "domains/games/cheat_store.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_disk.h"
#include "domains/media/media_session.h"
#include "core/draw.h"
#include "core/ui.h"
#include "core/icons.h"
#include "core/sprite.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

typedef struct { int con, x, w, top, bot, h_res, h_pair, h_opt, gap, px_t, px_v, chev, pad, ic; } lm_t;

static lm_t lay(void) {
    const ui_metrics_t *m = ui_m();
    if (!m->console) return (lm_t){0, 32, 408, 100, 676, 64, 104, 60, 10, 20, 16, 10, 18, 24};
    return (lm_t){1, 28, 464, 112, SCREEN_H - HINTBAR_H - 16, ui_px(78), ui_px(108), ui_px(72), m->primary_px > 30 ? 9 : 12, m->secondary_px, m->meta_px, 14, 20, 28};
}

/* Row boxes in list space (0 = the first row; h 0 = not on this page); returns the list's height. */
static int boxes(const lm_t *L, SDL_Rect *b) {
    int half = (L->w - L->gap) / 2, y = 0, box = L->bot - L->top;
    memset(b, 0, sizeof(*b) * MAIN_LEFT);
    for (int i = 0; i < MAIN_LEFT; ++i) {
        if (!gp_row_on(i)) continue;
        int h = i == R_RESUME ? L->h_res : i == R_SAVE || i == R_LOAD ? L->h_pair : L->h_opt;
        int floor = i == R_RESET ? box - h : 0;   /* reset | quit: on the drawer's floor */
        if (y < floor) y = floor;
        b[i] = (SDL_Rect){L->x, y, L->w, h};
        if (i == R_SAVE || i == R_RESET) { b[i].w = half; continue; }
        if (i == R_LOAD || i == R_QUIT) { b[i].x = L->x + L->w - half; b[i].w = half; }
        y += h + L->gap;
    }
    return y - L->gap;
}

int gp_row_opens(int row) { return row == R_OPTIONS || row == R_TURBO || ((row == R_SWITCH || row == R_DISPLAY || row == R_CHEATS || row == R_CORE || row == R_ACHV) && !gp_row_dead(row)); }

const char *gp_row_title(int row) {
    static const char *const t[MAIN_LEFT] = {"Resume", "Save state", "Load state", "Change disc", "Fast forward", "Game options", "Switch game", "Reset game", "Quit game",
        "Game volume", "Display & sound", "Cheats", "Core options", "Turbo", "Achievements", "Mark as finished"};
    if (row == R_DONE && game_overlay_done()) return "Finished";
    return t[row];
}

static int icon_of(int row) {
    static const int ic[MAIN_LEFT] = {-1, ICON_SD, ICON_RECENT, ICON_REPEAT, -1, ICON_SETTINGS, -1, ICON_RESTART, ICON_POWER,
        ICON_VOL, ICON_SUN, ICON_STAR, ICON_CTRL, -1, -1, -1};
    return ic[row];
}

/* The row's value (empty = none); *accent: cheats or fast forward on, options changed, or another disc picked. */
void gp_row_value(int row, char *v, size_t cap, int *accent) {
    *accent = 0;
    v[0] = '\0';
    int n;
    switch (row) {
    case R_AUDIO:     snprintf(v, cap, "%d%%", media_mixer_get()->game_vol); break;
    case R_DISC:      snprintf(v, cap, "Disc %d of %d", gp_state()->disc_pick + 1, ra_disk_count());
                      *accent = gp_state()->disc_pick != ra_disk_index(); break;
    case R_FF:        *accent = games_ff_on();
                      games_ff_value(v, cap); break;
    case R_DISPLAY:   kb_copy(v, cap, ra_fx_shader_name(ra_fx_cfg()->shader)); break;
    case R_CHEATS:    snprintf(v, cap, "%s", gp_cheats_value(accent)); break;
    case R_CORE:      snprintf(v, cap, "%s", retroarch_opt_count() > 0 ? gp_core_name() : "None");
                      if ((n = gp_opts_changed()) > 0) { snprintf(v, cap, "%d changed", n); *accent = 1; } break;
    case R_TURBO:     *accent = ra_turbo_on() != 0; games_turbo_names(v, cap); if (!*accent) snprintf(v, cap, "Off"); break;
    case R_ACHV:      snprintf(v, cap, "%s", achv_why_value()); break;
    case R_DONE:      if (game_overlay_done()) games_day_text((time_t)game_overlay_done()->when, v, cap);
                      break;
    default: break;
    }
}

static void icon(SDL_Renderer *r, const lm_t *L, int row, int cx, int cy, SDL_Color c) {
    if (row == R_FF) sprite_glyph(r, GLYPH_FF, L->ic, cx, cy, c);
    else if (row == R_SWITCH) games_icon_draw(r, GICON_SWITCH, L->ic, cx - L->ic / 2, cy - L->ic / 2, c);
    else if (row == R_ACHV) achv_cup(r, L->ic, cx, cy, c);
    else if (row == R_TURBO) for (int i = -1; i <= 1; ++i) draw_rrect(r, cx + i * 8 - 2, cy - 9, 4, 18, 2, c);
    else if (row == R_DONE) kb_check(r, cx, cy, L->ic, c);
    else sprite_icon(r, icon_of(row), L->ic, cx, cy, c);
}

/* save | load: the icon over the name, like the Control Center's switches. */
static void draw_half(app_ctx_t *ctx, SDL_Renderer *r, const lm_t *L, int row, SDL_Rect b, int foc) {
    const theme_t *th = app_theme(ctx);
    SDL_Color fg = gp_row_dead(row) ? kb_row_muted(th, foc) : kb_row_fg(th, foc);
    int top = b.y + (b.h - L->ic - 14 - L->px_t) / 2;
    icon(r, L, row, b.x + L->pad + L->ic / 2, top + L->ic / 2, fg);
    font_draw_ellipsis(app_font(ctx), r, gp_row_title(row), b.x + L->pad, top + L->ic + 14, b.w - L->pad - 8, L->px_t, FONT_SEMIBOLD, fg);
}

static void draw_opt(app_ctx_t *ctx, SDL_Renderer *r, const lm_t *L, int row, SDL_Rect b, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int cy = b.y + b.h / 2, step = gp_row_step(row), dead = gp_row_dead(row), acc;
    SDL_Color fg = dead ? kb_row_muted(th, foc) : kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    int x = b.x + L->pad + L->ic + 16, right = b.x + b.w - L->pad;
    if ((row == R_QUIT || row == R_RESET) && !kb_row_focused(foc)) fg = th->danger_ink;
    icon(r, L, row, b.x + L->pad + L->ic / 2, cy, fg);
    char v[48];
    gp_row_value(row, v, sizeof(v), &acc);
    if (gp_row_opens(row) || (step && foc)) icon_chevron_right(r, right - 6, cy, L->chev, mu);
    int end = row == R_RESET || row == R_QUIT;   /* half a row, and no value */
    int vr = end ? b.x + b.w - 8 : right - (L->con ? 28 : 26), px = step ? L->px_t : L->px_v;   /* the value column ends here on every row */
    if (v[0]) {
        const char *t = gp_row_title(row);   /* the title wins; the value gets what is left */
        int vw = font_measure(f, v, px, FONT_MEDIUM), lim = vr - x - font_measure(f, t, L->px_t, FONT_SEMIBOLD) - 12;
        if (lim < 64) lim = 64;
        if (vw > lim) vw = lim;
        SDL_Color vc = acc && !kb_row_focused(foc) ? th->accent_ink : step && (foc || L->con) ? fg : mu;
        font_draw_ellipsis(f, r, v, vr - vw, kb_ty(cy, px), vw, px, FONT_MEDIUM, vc);
        if (step && foc) icon_chevron_left(r, vr - vw - 20, cy, L->chev, mu);
        vr -= vw + (step && foc ? 36 : 12);
    }
    const char *name = gp_row_title(row);
    if (end && font_measure(f, name, L->px_t, FONT_SEMIBOLD) > vr - x) name = row == R_RESET ? "Reset" : "Quit";   /* large text */
    font_draw_ellipsis(f, r, name, x, kb_ty(cy, L->px_t), vr - x, L->px_t, FONT_SEMIBOLD, fg);
}

/* Quit / reset after the first A: the whole row is the red key. */
static void draw_armed(app_ctx_t *ctx, SDL_Renderer *r, const lm_t *L, int row, SDL_Rect b, int foc) {
    int px = L->px_t;
    SDL_Color lg = kb_armed_row(r, app_theme(ctx), b.x, b.y, b.w, b.h, foc);
    font_draw_center(app_font(ctx), r, row == R_QUIT ? ui_ab("Press A again to quit") : ui_ab("Press A again to reset"), b.x + b.w / 2, kb_ty(b.y + b.h / 2, px), px, FONT_SEMIBOLD, lg);
}

/* The one primary key. */
static void draw_resume(app_ctx_t *ctx, SDL_Renderer *r, const lm_t *L, SDL_Rect b, int foc) {
    font_ctx_t *f = app_font(ctx);
    int px = L->con ? ui_m()->primary_px : 20, gs = L->con ? 28 : 24, cy = b.y + b.h / 2;
    SDL_Color lg = kb_key(r, app_theme(ctx), b.x, b.y, b.w, b.h, KEY_PRI, foc);
    int gx = b.x + b.w / 2 - (font_measure(f, "Resume", px, FONT_SEMIBOLD) + gs + 12) / 2;
    sprite_glyph(r, GLYPH_PLAY, gs, gx + gs / 2, cy, lg);
    font_draw(f, r, "Resume", gx + gs + 12, kb_ty(cy, px), px, FONT_SEMIBOLD, lg);
}

static void header(app_ctx_t *ctx, SDL_Renderer *r, const lm_t *L, const char *con_tag, const char *game_title) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (gp_nav_page()) { gp_header(ctx, r, "Game options", NULL, th->muted); return; }
    char sys[48];
    kb_upper(sys, sizeof(sys), con_tag ? con_tag : "");
    for (int i = 0; i < GAMES_CON_COUNT && con_tag; ++i)   /* a proper name keeps its case */
        if (strcmp(games_lib_console(i)->tag, con_tag) == 0) { snprintf(sys, sizeof(sys), "%s", games_lib_console(i)->full_name); break; }
    int hp = L->con ? (ui_m()->heading_px < 36 ? ui_m()->heading_px : 36) : 24, sp = L->con ? L->px_v : 16, y = L->con ? 26 : 28;
    font_draw_ellipsis(f, r, game_title, L->x + 4, y, L->w - 8, hp, FONT_SEMIBOLD, th->text);
    if (games_code()[0]) {   /* "PlayStation · SLUS-00594": the code is never cut, a long system name gives way */
        char full[80];
        snprintf(full, sizeof(full), "%s \xC2\xB7 %s", sys, games_code());
        if (font_measure(f, full, sp, FONT_MEDIUM) > L->w - 8) snprintf(full, sizeof(full), "%s \xC2\xB7 %s", con_tag ? con_tag : "", games_code());
        font_draw_ellipsis(f, r, full, L->x + 4, y + hp + 8, L->w - 8, sp, FONT_MEDIUM, th->muted);
        return;
    }
    font_draw_ellipsis(f, r, sys, L->x + 4, y + hp + 8, L->w - 8, sp, FONT_MEDIUM, th->muted);
}

void gp_main_list(app_ctx_t *ctx, SDL_Renderer *r, const char *con_tag, const char *game_title) {
    if (ui_dots()) { gp_dots_list(ctx, r, con_tag, game_title); return; }
    static kb_slide_t slide;
    static motion_t scroll;
    static int scroll_t, last = -1, page = -1;
    const theme_t *th = app_theme(ctx);
    const gp_state_t *st = gp_state();
    lm_t L = lay();
    SDL_Rect b[MAIN_LEFT];
    header(ctx, r, &L, con_tag, game_title);
    if (page != gp_nav_page()) { page = gp_nav_page(); last = -1; scroll_t = 0; kb_slide_jump(&slide); }
    int total = boxes(&L, b), box = L.bot - L.top, sel = st->sel;
    if (b[sel].y < scroll_t) scroll_t = b[sel].y;
    if (b[sel].y + b[sel].h > scroll_t + box) scroll_t = b[sel].y + b[sel].h - box;
    if (scroll_t > total - box) scroll_t = total - box;
    if (scroll_t < 0 || sel == R_RESUME || total <= box) scroll_t = 0;
    /* held D-pad / wrap: the plate and the list jump instead of chaining springs (GM-15) */
    if (gui_slide_hold(&slide, &scroll, &last, sel, 4)) motion_set(&scroll, (float)scroll_t);
    int sy = motion_follow(&scroll, scroll_t, MO_SCROLL), oy = L.top - sy;
    /* inside a partial frame's clip (shell_partial.c: the music and hint bar passes skip the list) */
    SDL_Rect clip = {0, L.top - 6, L.con ? 518 : 456, box + 12}, outer;
    int had = SDL_RenderIsClipEnabled(r);
    if (had) SDL_RenderGetClipRect(r, &outer);
    if (had && !SDL_IntersectRect(&clip, &outer, &clip)) return;
    SDL_RenderSetClipRect(r, &clip);
    int ask = st->confirm_row == R_RESET || st->confirm_row == R_QUIT;   /* the question takes the place of both */
    if (ask) { b[st->confirm_row].x = L.x; b[st->confirm_row].w = L.w; }
    if (!page) draw_resume(ctx, r, &L, (SDL_Rect){b[0].x, b[0].y + oy, b[0].w, b[0].h}, sel == R_RESUME);
    for (int i = 1; i < MAIN_LEFT; ++i)
        if (gp_row_on(i) && st->confirm_row != i && !(ask && (i == R_RESET || i == R_QUIT))) kb_row(r, th, b[i].x, b[i].y + oy, b[i].w, b[i].h, 0);
    /* the plate lives in list space and rides the scroll: it never chases a moving row */
    if (sel != R_RESUME && st->confirm_row != sel) kb_focus_slide_dy(r, th, &slide, b[sel].x, L.top + b[sel].y, b[sel].w, b[sel].h, -sy);
    else kb_slide_jump(&slide);
    for (int i = 1; i < MAIN_LEFT; ++i) {
        SDL_Rect q = {b[i].x, b[i].y + oy, b[i].w, b[i].h};
        if (ask && i != st->confirm_row && (i == R_RESET || i == R_QUIT)) continue;
        if (!gp_row_on(i) || q.y + q.h < L.top - 8 || q.y > L.bot + 8) continue;
        if (st->confirm_row == i) draw_armed(ctx, r, &L, i, q, i == sel);
        else if (i == R_SAVE || i == R_LOAD) draw_half(ctx, r, &L, i, q, i == sel);
        else draw_opt(ctx, r, &L, i, q, i == sel);
    }
    SDL_RenderSetClipRect(r, had ? &outer : NULL);
}
