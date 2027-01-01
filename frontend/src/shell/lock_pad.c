/* SPDX-License-Identifier: AGPL-3.0-only */
/* Passcode dots, centred key hints and the Settings passcode pad (state:
 * lock_screen.c). Dots: empty = small tonal disc, entered = a larger ink disc;
 * a wrong code turns them red and shakes them sideways (the only motion, on
 * input only). Two disc sizes, so the AA corner cache stays small. */
#include "shell/shell_dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/lock.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>

void lock_dots(SDL_Renderer *r, const theme_t *th, int cx, int cy) {
    int con = ui_console(), gap = con ? 76 : 62, de = con ? 20 : 16, df = con ? 30 : 24;
    int n = lock_entered(), wrong = lock_wrong(), cool = lock_cooldown_s() > 0;
    int x0 = cx + lock_shake_dx() - gap * (LOCK_PIN_LEN - 1) / 2;
    for (int i = 0; i < LOCK_PIN_LEN; ++i) {
        int x = x0 + i * gap;
        if (i < n && !cool) draw_disc(r, x, cy, df, wrong ? th->danger_ink : th->text);
        else draw_disc(r, x, cy, de, cool ? th->surface : th->surface_2);
    }
}

/* Key chip + label pairs centred on SCREEN_W / 2 (one calm line, no bar). */
void lock_center_hints(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int cy, const char *const *keys,
                       const char *const *labels, int n) {
    font_ctx_t *f = ctx->font;
    const ui_metrics_t *m = ui_m();
    int px = ui_console() ? m->hint_px : 18, w = 0, kh = m->keycap_h;
    for (int i = 0; i < n; ++i)
        w += kb_keychip(NULL, f, th, 0, 0, keys[i]) + 12 + font_measure(f, labels[i], px, FONT_MEDIUM) + (i ? 32 : 0);
    int x = (SCREEN_W - w) / 2;
    if (th->muted.r == th->text.r && th->muted.g == th->text.g)   /* the on-a-picture palette: a dark pill, so words never sit on a bright shape */
        draw_rrect(r, x - 14, cy - kh / 2 - 9, w + 40, kh + 18, (kh + 18) / 2, (SDL_Color){10, 11, 14, 150});
    for (int i = 0; i < n; ++i) {
        if (i) x += 32;
        x += kb_keychip(r, f, th, x, cy - kh / 2, keys[i]) + 12;
        x += font_draw(f, r, labels[i], x, kb_ty(cy, px), px, FONT_MEDIUM, th->muted);
    }
}

/* Feedback under the dots: the flash (red) or the cooldown countdown (muted). */
static void feedback(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int cy) {
    int px = ui_value_px(), cool = lock_cooldown_s();
    char buf[48];
    if (cool > 0) {
        snprintf(buf, sizeof(buf), "Too many tries \xC2\xB7 try again in %d s", cool);
        font_draw_center(ctx->font, r, buf, SCREEN_W / 2, kb_ty(cy, px), px, FONT_MEDIUM, th->muted);
        return;
    }
    const char *msg = lock_flash();
    if (msg) font_draw_center(ctx->font, r, msg, SCREEN_W / 2, kb_ty(cy, px), px, FONT_MEDIUM, th->danger_ink);
}

/* Code entry on the lock screen: title, dots, feedback (lock_draw.c adds the rest). */
void lock_code_entry(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th) {
    const ui_metrics_t *m = ui_m();
    int con = m->console, tp = con ? m->title_px : 28, sp = ui_value_px();
    sprite_icon(r, ICON_LOCK, con ? 40 : 36, SCREEN_W / 2, con ? 228 : 236, th->muted);
    font_draw_center(ctx->font, r, "Enter passcode", SCREEN_W / 2, kb_ty(con ? 300 : 306, tp), tp, FONT_SEMIBOLD,
                     th->text);
    font_draw_center(ctx->font, r, "4 presses of the d-pad", SCREEN_W / 2, kb_ty(con ? 354 : 350, sp), sp,
                     FONT_MEDIUM, th->muted);
    lock_dots(r, th, SCREEN_W / 2, con ? 446 : 432);
    feedback(ctx, r, th, con ? 530 : 506);
}

static void choose(app_ctx_t *ctx, SDL_Renderer *r, const theme_t *th, int cy) {
    const ui_metrics_t *m = ui_m();
    int con = m->console, w = con ? 240 : 200, h = con ? m->key_h : 60, gap = 24, px = ui_label_px();
    int x = (SCREEN_W - 2 * w - gap) / 2, sel = lock_choose_sel();
    static const char *const lab[2] = {"Change", "Remove"};
    for (int i = 0; i < 2; ++i) {
        int kx = x + i * (w + gap);
        SDL_Color lc = kb_key(r, th, kx, cy - h / 2, w, h, i ? KEY_DNG : KEY_ALPHA, sel == i);
        font_draw_center(ctx->font, r, lab[i], kx + w / 2, kb_ty(cy, px), px, FONT_SEMIBOLD, lc);
    }
}

void lock_setup_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (lock_wall_edit_open()) { lock_wall_edit_render(ctx, r); return; }
    int step = lock_setup_step();
    if (!step) return;
    if (ui_dots()) { lock_dots_setup(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    const ui_metrics_t *m = ui_m();
    font_ctx_t *f = ctx->font;
    int con = m->console, w = con ? 780 : 620, h = con ? 450 : 380, x = (SCREEN_W - w) / 2, y = con ? 130 : 160;
    int tp = ui_title_px(), sp = ui_value_px(), mp = ui_meta_px();
    kb_panel(r, th, x, y, w, h);
    static const char *const title[] = {"", "Enter your passcode", "Passcode", "Choose a passcode", "Enter it again"};
    const char *sub = step == LOCK_SU_CHOOSE ? "Change it, or turn it off" : "4 presses of the d-pad";
    font_draw_center(f, r, title[step], SCREEN_W / 2, kb_ty(y + (con ? 64 : 56), tp), tp, FONT_SEMIBOLD, th->text);
    font_draw_center(f, r, sub, SCREEN_W / 2, kb_ty(y + (con ? 112 : 96), sp), sp, FONT_MEDIUM, th->muted);
    int mid = y + (con ? 214 : 182);
    if (step == LOCK_SU_CHOOSE) choose(ctx, r, th, mid);
    else lock_dots(r, th, SCREEN_W / 2, mid);
    feedback(ctx, r, th, y + (con ? 310 : 260));
    font_draw_center(f, r, "Forgot it? Delete the passcode line in .pocketos/settings.conf", SCREEN_W / 2,
                     kb_ty(y + h - (con ? 50 : 42), mp), mp, FONT_MEDIUM, th->muted);
}
