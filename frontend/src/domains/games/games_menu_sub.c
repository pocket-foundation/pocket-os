/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pause drawer sub-views: display & sound (core options: games_core_opts.c). Both
 * looks from gp_lay() (modern 56-64 px rows in the 408 px drawer, console
 * 84 px rows in the 520 px drawer). Cheats moved to games_cheats.c. */
#include "domains/games/games_menu_sub.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_core_opts.h"
#include "domains/games/games_fx_sys.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_bezel.h"
#include "domains/games/retroarch_duo.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_opt.h"
#include "domains/games/retroarch_tone.h"
#include "core/ui.h"
#include "core/draw.h"
#include "domains/games/games_ui.h"
#include "core/icons.h"

#include <stdio.h>
#include <string.h>

static int g_sel = 0, g_last = -1;
static kb_slide_t g_slide;

void games_sub_reset(gmenu_view_t view) { if (view == GMENU_CORE_OPTS) games_core_opts_open(); else if (view == GMENU_TURBO) games_turbo_page_open(); g_sel = 0; g_last = -1; kb_slide_jump(&g_slide); }

/* Display rows. Resolution: cores that can (ra_fx_has_res()); shape: not with two screens; bezel: systems that have one. */
enum { D_PICTURE, D_RES, D_SHAPE, D_BEZEL, D_SOUND, D_RESET, D_COUNT };
static const char *const LBL[D_COUNT] = {"Picture", "Resolution", "Shape", "Bezel", "Sound filter", "Reset"};
static int shown(int d) { return d == D_RES ? ra_fx_has_res() : d == D_SHAPE ? !ra_duo_on() : d == D_BEZEL ? ra_bezel_has() && !ra_duo_on() : 1; }
static int disp_rows(void) { int n = 0; for (int d = 0; d < D_COUNT; ++d) n += shown(d); return n; }
static int disp_row(int i) { int d = 0; while (d < D_RESET && (!shown(d) || i-- > 0)) ++d; return d; }
static const char *res_name(int high) { return high ? "High" : "Original"; }
static const char *res_desc(int high) { return high ? "3D twice as fine, seen when you resume. The heaviest scenes can run a little slower." : "As many pixels as the console itself, seen when you resume."; }

int games_sub_on_action(app_ctx_t *ctx, gmenu_view_t view, input_action_t act) {
    if (view == GMENU_CORE_OPTS) return games_core_opts_on_action(ctx, act);
    if (view == GMENU_TURBO) return games_turbo_page_action(ctx, act);
    if (act == ACT_BACK) return 1;
    if (view == GMENU_DISPLAY) {
        if (act == ACT_UP)   { g_sel = (g_sel + disp_rows() - 1) % disp_rows(); return 0; }
        if (act == ACT_DOWN) { g_sel = (g_sel + 1) % disp_rows(); return 0; }
        ra_fx_cfg_t *fx = ra_fx_cfg();
        int d = (act == ACT_RIGHT || act == ACT_CONFIRM) ? +1 : (act == ACT_LEFT ? -1 : 0);
        int row = disp_row(g_sel);
        if (row == D_PICTURE && d) { fx->shader = (ra_shader_t)((fx->shader + d + RA_SHADER_COUNT) % RA_SHADER_COUNT); retroarch_mark_fx_dirty(); }
        else if (row == D_RES && d) { fx->high = !fx->high; ra_opt_touch(); }
        else if (row == D_SHAPE && d) { fx->aspect = (ra_aspect_t)((fx->aspect + d + RA_ASPECT_COUNT) % RA_ASPECT_COUNT); retroarch_mark_fx_dirty(); }
        else if (row == D_BEZEL && d) { fx->bezel = !fx->bezel; retroarch_mark_fx_dirty(); }
        else if (row == D_SOUND && d) fx->tone = (fx->tone + d + RA_TONE_COUNT) % RA_TONE_COUNT;
        else if (row == D_RESET && act == ACT_CONFIRM) {
            games_fx_sys_defaults();
            ra_opt_touch();
            shell_toast(ctx, "Display and sound are back to their defaults", 0);
        } else return 0;
        games_fx_sys_save();   /* kept for every game of this system */
        return 0;
    }
    return 0;
}

/* The new look: rows in the menu's column, the game beside them shows what they do. */
static void display_dots(app_ctx_t *ctx, SDL_Renderer *r) {
    static const char *const bz[2] = {"The handheld's own frame around the picture.", "No room for it while the picture fills the screen."};
    dk_t k = gd_kit(ctx, r);
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    const char *val[D_COUNT] = {ra_fx_shader_name(fx->shader), res_name(fx->high), ra_fx_aspect_name(fx->aspect), fx->bezel ? "On" : "Off", ra_tone_name(fx->tone), NULL};
    const char *say[D_COUNT] = {ra_fx_shader_desc(fx->shader), res_desc(fx->high), ra_fx_aspect_desc(fx->aspect), bz[fx->aspect == RA_ASPECT_4_3], ra_tone_desc(fx->tone), "Puts back the look and sound this system starts with."};
    int n = disp_rows(), rh = ui_px(68), row = disp_row(g_sel);
    draw_rect(r, 0, 0, 448, DK_BOT, k.th->bg);
    int y = gd_side_head(&k, "Display", "For all games of this system");
    for (int i = 0; i < n; ++i) {
        int d = disp_row(i);
        char v[40];
        kb_sentence(v, sizeof(v), val[d] ? val[d] : "");
        SDL_Rect q = {12, y + i * rh, 430, rh - 6};
        dk_row(&k, q, &(dk_row_t){.label = LBL[d], .value = d == D_BEZEL ? NULL : v}, i == g_sel, i == n - 1);
        if (d == D_BEZEL) gd_switch(&k, fx->bezel, q.x + q.w - 18, q.y + q.h / 2, i == g_sel);
    }
    char s[200];
    kb_copy(s, sizeof(s), say[row]);
    if (s[0] >= 'a' && s[0] <= 'z') s[0] = (char)(s[0] - 32);
    dk_text(&k, s, 30, y + n * rh + 20, 396, 20, 5, FONT_MEDIUM, k.th->muted);
}

static void render_display(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t hcap) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    gp_lay_t L = gp_lay();
    const ra_fx_cfg_t *fx = ra_fx_cfg();
    gp_header(ctx, r, "Display & sound", NULL, th->muted);
    char v0[40], v1[40];
    kb_copy(v0, sizeof(v0), ra_fx_shader_name(fx->shader));
    kb_copy(v1, sizeof(v1), ra_fx_aspect_name(fx->aspect));
    int n = disp_rows();
    gui_slide_hold(&g_slide, NULL, &g_last, g_sel, n - 1);
    const char *val[D_RESET] = {v0, res_name(fx->high), v1, fx->bezel ? "On" : "Off", ra_tone_name(fx->tone)};
    int rh = L.console ? L.row_h + 32 : 62, fit = L.console ? (L.bot - L.top + L.gap) / n - L.gap : rh;
    if (rh > fit) rh = fit;   /* five rows in the console drawer */
    int pitch = rh + (L.console ? L.gap : 10), y0 = L.console ? L.top : 88;
    for (int i = 0; i < n; ++i) kb_row(r, th, L.x, y0 + i * pitch, L.w, rh, 0);
    kb_focus_slide(r, th, &g_slide, L.x, y0 + g_sel * pitch, L.w, rh);
    for (int k = 0; k < n; ++k) {
        int i = disp_row(k), ry = y0 + k * pitch, foc = (k == g_sel);
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        if (L.console) {   /* title on top, a full-width stepper under it */
            font_draw(f, r, LBL[i], L.x + 20, ry + (rh - 62 - L.px1) / 2 - 1, L.px1, FONT_SEMIBOLD, fg);
            if (i < D_RESET) gp_stepper(ctx, r, L.x + 16, ry + rh - 62, L.w - 32, 48, val[i], foc);
            else font_draw_ellipsis(f, r, "How this system starts out", L.x + 20, ry + rh - 50, L.w - 40, L.px2, FONT_REGULAR, mu);
        } else if (i < D_RESET) {
            font_draw(f, r, LBL[i], L.x + 16, kb_ty(ry + rh / 2, 18), 18, FONT_MEDIUM, fg);
            gp_stepper(ctx, r, L.x + L.w - 196, ry + 14, 184, 34, val[i], foc);
        } else {
            font_draw(f, r, LBL[i], L.x + 16, ry + 8, 18, FONT_MEDIUM, fg);
            font_draw_ellipsis(f, r, "How this system starts out", L.x + 16, ry + 34, L.w - 32, 16, FONT_REGULAR, mu);
        }
    }
    int row = disp_row(g_sel);
    if (row == D_PICTURE)    snprintf(help, hcap, "%s kept for this system's games.", ra_fx_shader_desc(fx->shader));
    else if (row == D_RES)   snprintf(help, hcap, "%s Kept for this system's games.", res_desc(fx->high));
    else if (row == D_SHAPE) snprintf(help, hcap, "%s kept for this system's games.", ra_fx_aspect_desc(fx->aspect));
    else if (row == D_BEZEL) snprintf(help, hcap, "%s kept for this system's games.", fx->aspect == RA_ASPECT_4_3
                                      ? "No room for it while the picture fills the screen." : "The handheld's own frame around the picture.");
    else if (row == D_SOUND) snprintf(help, hcap, "%s you hear it when you resume. Kept for this system's games.", ra_tone_desc(fx->tone));
    else                     snprintf(help, hcap, "%s", ui_ab("A puts back the look and sound this system starts with."));
}

void games_sub_render(app_ctx_t *ctx, SDL_Renderer *r, gmenu_view_t view,
                      const char *con_tag, SDL_Color brand, char *help_out, size_t help_cap) {
    (void)brand; (void)con_tag;
    if (view == GMENU_DISPLAY && ui_dots()) display_dots(ctx, r);
    else if (view == GMENU_DISPLAY) render_display(ctx, r, help_out, help_cap);
    else if (view == GMENU_TURBO) games_turbo_page_render(ctx, r, help_out, help_cap);
    else                       games_core_opts_render(ctx, r, help_out, help_cap);
}

const char *games_sub_hint(gmenu_view_t view) {
    if (view == GMENU_DISPLAY)   return disp_row(g_sel) == D_RESET ? "[A] Reset  [Up/Dn] Move  [B] Back" : "[</>] Change  [Up/Dn] Move  [B] Back";
    return view == GMENU_TURBO ? games_turbo_page_hint() : games_core_opts_hint();
}
