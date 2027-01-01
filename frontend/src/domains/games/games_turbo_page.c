/* SPDX-License-Identifier: AGPL-3.0-only */
/* The Turbo page of the in-game menu: the speed, kept per game, and a switch for each button the
 * console has (games_turbo.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_turbo.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/games_ui.h"
#include "domains/games/retroarch_turbo.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_NAME "turbo.tsv"
static const char *const SPEED[RA_TB_SPEEDS] = {"Slow", "Normal", "Fast"};
static char g_folder[24], g_rel[384];   /* the running game */
static int g_sel, g_last = -1;   /* row 0 = the speed */
static kb_slide_t g_slide;

static int list(int *lr) {
    static const int order[] = {8, 0, 9, 1, 10, 11, 12, 13};   /* A B X Y L1 R1 L2 R2 as libretro ids */
    int n = 0;
    for (int i = 0; i < 8; ++i) if (ra_turbo_can() >> order[i] & 1u) lr[n++] = order[i];
    return n;
}

void games_turbo_game(const char *folder, const char *rel) {
    char p[560], *line = NULL;
    size_t cap = 0, a = strlen(folder), b = strlen(rel);
    snprintf(g_folder, sizeof(g_folder), "%s", folder);
    snprintf(g_rel, sizeof(g_rel), "%s", rel);
    ra_turbo_speed_set(RA_TB_NORMAL);
    games_marks_path(FILE_NAME, p, sizeof(p), 0);
    FILE *f = a && b ? fopen(p, "r") : NULL;
    while (f && getline(&line, &cap, f) > 0)
        if (!strncmp(line, folder, a) && line[a] == '\t' && !strncmp(line + a + 1, rel, b) && line[a + 1 + b] == '\t')
            ra_turbo_speed_set(atoi(line + a + b + 2));
    if (f) fclose(f);
    free(line);
}

static void step(app_ctx_t *ctx, int d) {
    int s = (ra_turbo_speed() + d + RA_TB_SPEEDS) % RA_TB_SPEEDS;
    char v[4];
    snprintf(v, sizeof(v), "%d", s);
    ra_turbo_speed_set(s);
    if (g_folder[0] && games_marks_edit(FILE_NAME, g_folder, g_rel, s == RA_TB_NORMAL ? NULL : v) != 0) shell_toast(ctx, "Could not save the turbo speed", 1);
}

void games_turbo_page_open(void) { g_sel = 0; g_last = -1; kb_slide_jump(&g_slide); }

int games_turbo_page_action(app_ctx_t *ctx, input_action_t act) {
    int lr[8], n = list(lr) + 1;
    if (act == ACT_BACK) return 1;
    if (act == ACT_UP) g_sel = (g_sel + n - 1) % n;
    else if (act == ACT_DOWN) g_sel = (g_sel + 1) % n;
    else if (act == ACT_CONFIRM || act == ACT_LEFT || act == ACT_RIGHT) {
        if (!g_sel) step(ctx, act == ACT_LEFT ? -1 : 1);
        else ra_turbo_set(ra_turbo_on() ^ 1u << lr[g_sel - 1]);
    }
    return 0;
}

static void render_dots(app_ctx_t *ctx, SDL_Renderer *r) {
    dk_t k = gd_kit(ctx, r);
    char s[200];
    int lr[8], n = list(lr) + 1, rh = ui_px(62);
    if (n * rh > 550) rh = 550 / n;
    gd_page(&k);
    dk_head(&k, "Turbo", NULL);
    for (int i = 0; i < n; ++i) {
        SDL_Rect q = {12, 80 + i * rh, 1000, rh - 6};
        int foc = i == g_sel, on = i && ra_turbo_on() >> lr[i - 1] & 1u;
        if (i) snprintf(s, sizeof(s), "Button %s", games_turbo_btn(lr[i - 1]));
        dk_row(&k, q, &(dk_row_t){.label = i ? s : "Speed", .value = i ? NULL : SPEED[ra_turbo_speed()]}, foc, i == n - 1);
        if (i) gd_switch(&k, on, q.x + q.w - 18, q.y + q.h / 2, foc);
    }
    const char *key = games_turbo_key_name();
    if (!g_sel) snprintf(s, sizeof(s), "How fast the buttons repeat, kept for this game. Slow helps when a game misses presses.");
    else snprintf(s, sizeof(s), "While you play: hold %s and press the button. %s alone stops it, and it ends with the game.", key, key);
    gd_help(&k, s);
}

void games_turbo_page_render(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t cap) {
    if (ui_dots()) { render_dots(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    gp_lay_t L = gp_lay();
    int lr[8], n = list(lr) + 1;
    gp_header(ctx, r, "Turbo", NULL, th->muted);
    gui_slide_hold(&g_slide, NULL, &g_last, g_sel, n - 1);
    if (n > 7) L.gap = 6;   /* nine rows: the switches keep their air */
    int rh = L.row_h, fit = (L.bot - L.top + L.gap) / n - L.gap;
    if (rh > fit) rh = fit;
    int pitch = rh + L.gap;
    for (int i = 0; i < n; ++i) kb_row(r, th, L.x, L.top + i * pitch, L.w, rh, 0);
    kb_focus_slide(r, th, &g_slide, L.x, L.top + g_sel * pitch, L.w, rh);
    font_draw(app_font(ctx), r, "Speed", L.x + 20, kb_ty(L.top + rh / 2, L.px1), L.px1, FONT_SEMIBOLD, kb_row_fg(th, !g_sel));
    int sw = L.w / 2 - 24, sh = rh - 12 < 44 ? rh - 12 : 44;
    gp_stepper(ctx, r, L.x + L.w - 12 - sw, L.top + (rh - sh) / 2, sw, sh, SPEED[ra_turbo_speed()], !g_sel);
    for (int i = 1; i < n; ++i) {
        int y = L.top + i * pitch, foc = i == g_sel, b = lr[i - 1], on = (int)(ra_turbo_on() >> b & 1u);
        font_draw(app_font(ctx), r, games_turbo_btn(b), L.x + 20, kb_ty(y + rh / 2, L.px1), L.px1, FONT_SEMIBOLD, kb_row_fg(th, foc));
        if (on) font_draw(app_font(ctx), r, "Repeats", L.x + 90, kb_ty(y + rh / 2, L.px2), L.px2, FONT_REGULAR, kb_row_muted(th, foc));
        kb_toggle(r, th, L.x + L.w - 20 - kb_toggle_w(), y + (rh - kb_toggle_h()) / 2, on);
    }
    if (!g_sel) snprintf(help, cap, "How fast the buttons repeat, kept for this game. Slow helps when a game misses presses.");
    else snprintf(help, cap, "While you play: hold %s and press the button. To stop turbo, press %s. It also stops when you leave the game.", games_turbo_key_name(), games_turbo_key_name());
}

const char *games_turbo_page_hint(void) { return g_sel ? "[A] Switch  [Up/Dn] Move  [B] Back" : "[</>] Speed  [Up/Dn] Move  [B] Back"; }
