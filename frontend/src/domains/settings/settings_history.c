/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings > lock & privacy > clear history (REQ §13.5.6): one
 * confirmation, cancel focused first. Clears recent activity (core/recents.h),
 * play times and, through its clear counter, Search's recent queries.
 * Files, saves, save states, bookmarks and reading positions stay. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_sys.h"
#include "core/kb.h"
#include "core/recents.h"

#include <stdio.h>

static int g_sel;   /* 0 = cancel, 1 = clear */

void hist_open(void) { g_sel = 0; }

int hist_on_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK) return 0;
    if (act == ACT_LEFT) g_sel = 0;
    else if (act == ACT_RIGHT) g_sel = 1;
    else if (act == ACT_CONFIRM) {
        if (g_sel == 1) {
            recents_forget();
            shell_toast(ctx, "History cleared. Your files and saves are untouched", 0);
        }
        return 0;
    }
    return 1;
}

void hist_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), tp = pn_big_px(), vp = pn_value_px(), bp = pn_body_px();
    int w = con ? 820 : 680, h = con ? 400 : 340, x = (SCREEN_W - w) / 2, y = con ? 170 : 188;
    kb_panel(r, th, x, y, w, h);
    font_draw(f, r, "Clear history?", x + 32, kb_ty(y + (con ? 54 : 50), tp), tp, FONT_SEMIBOLD, th->text);
    font_draw(f, r, hist_summary(), x + 32, kb_ty(y + (con ? 102 : 90), vp), vp, FONT_MEDIUM, th->text);
    font_draw_wrapped(f, r, "Removes recent activity, recent searches and the play time of your games. Your media files, game saves, "
                      "save states, playlists, bookmarks and reading progress are not deleted. Finished games and favorites stay.",
                      x + 32, y + (con ? 134 : 118), w - 64, bp, con ? pn_line(bp) : 26, FONT_MEDIUM, th->muted);
    static const char *const lbl[2] = {"Cancel", "Clear history"};
    static const int st[2] = {KEY_ESC, KEY_DNG};
    sys_keys(ctx, r, x + 32, y + h - 32 - pn_key_h(), lbl, st, 2, g_sel);
}

const char *hist_hint(void) { return "[Left/Right] Choose  [A] OK  [B] Cancel"; }

const char *hist_summary(void) {
    static char buf[32];
    int n = 0;
    recents_list(&n);
    if (n == 0) snprintf(buf, sizeof(buf), "Empty");
    else snprintf(buf, sizeof(buf), "%d %s", n, n == 1 ? "item" : "items");
    return buf;
}
