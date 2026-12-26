/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers: the games that wait for the user, of all systems in one list. First
 * the ones it is not sure about, then the ones it did not find. */
#include "domains/games/covers_priv.h"
#include "core/ui.h"

#include <stdio.h>

static cov_list_t g_list;

static void row(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int i, int foc) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), cs = con ? (q.h - 18 < 74 ? q.h - 18 : 74) : 46, cw = con ? cs : 64, cy = q.y + q.h / 2, rx = q.x + q.w - (con ? 24 : 20);
    int tp = con ? ui_px(26) : 21, sp = con ? ui_px(20) : 17, vp = con ? ui_px(22) : 18, tx = q.x + 10 + cw + 18;
    char val[128], sys[48], guess[96];
    const char *g = art_data_guess(i);
    int check = art_data_state(i) == AST_CHECK && g[0];
    if (check) { art_clean_title(g, guess, sizeof(guess)); snprintf(val, sizeof(val), "Is it %s?", guess); }
    else snprintf(val, sizeof(val), "Not found");
    cov_thumb(ctx, r, (SDL_Rect){q.x + 10, cy - cs / 2, cw, cs}, con ? 12 : 8, art_data_image(i), art_data_con(i));
    int vw = font_measure(f, val, vp, FONT_SEMIBOLD), max = (rx - tx) / 2;
    if (vw > max) vw = max;
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    font_draw_ellipsis(f, r, val, rx - vw, kb_ty(cy, vp), vw + 2, vp, FONT_SEMIBOLD, check ? fg : mu);
    int tw = rx - vw - 24 - tx;
    art_sys_name(art_data_folder(i), sys, sizeof(sys));
    if (con) {
        font_draw_ellipsis(f, r, art_data_stem(i), tx, kb_ty(q.y + q.h * 33 / 96, tp), tw, tp, FONT_SEMIBOLD, fg);
        font_draw_ellipsis(f, r, sys, tx, kb_ty(q.y + q.h * 67 / 96, sp), tw, sp, FONT_MEDIUM, mu);
    } else font_draw_ellipsis(f, r, art_data_stem(i), tx, kb_ty(cy, tp), tw, tp, FONT_SEMIBOLD, fg);
}

void cov_fix_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    const cov_geo_t g = ui_console() ? (cov_geo_t){32, 960, 152, ui_content_bot() - 8, ui_px(94), 10} : (cov_geo_t){32, 960, 138, 702, 66, 6};
    int n = art_data_count();
    if (g_cv.fix >= n) g_cv.fix = n - 1;
    cov_list(ctx, r, &g_list, &g, n, g_cv.fix, 0, row);
}

void cov_fix_action(app_ctx_t *ctx, input_action_t act) {
    int n = art_data_ready() == 1 ? art_data_count() : 0, *s = &g_cv.fix;
    (void)ctx;
    if (n <= 0) return;
    if (*s >= n) *s = n - 1;
    if (act == ACT_UP) { if (*s > 0) --*s; }
    else if (act == ACT_DOWN) { if (*s < n - 1) ++*s; }
    else if (act == ACT_L2 || act == ACT_LEFT) *s = *s > 5 ? *s - 5 : 0;
    else if (act == ACT_R2 || act == ACT_RIGHT) *s = *s + 5 < n ? *s + 5 : n - 1;
    else if (act == ACT_CONFIRM) {
        art_game_t g;
        art_data_game(*s, &g);
        cov_sheet_fix(&g);
    }
}
