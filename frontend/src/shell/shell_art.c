/* SPDX-License-Identifier: AGPL-3.0-only */
/* Game art job in the shell chrome (docs/ux/scraper.md §6.2): the job tick and its
 * toasts (every loop, screen on or off), the top-bar mark and the Control Center
 * tile. The job itself is core/art_job.c. */
#include "shell/shell_priv.h"
#include "core/art_job.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/ui.h"

#include <stdio.h>

void shell_art_tick(app_ctx_t *ctx) {
    art_job_tick();
    const char *t = art_job_take_toast();
    if (t) shell_toast(ctx, t, 0);
}

/* Arrow into a tray, 24 px box at (x, y). */
static void tray_glyph(SDL_Renderer *r, int x, int y, SDL_Color c) {
    draw_rect(r, x + 3, y + 19, 18, 3, c);
    draw_rect(r, x + 3, y + 13, 3, 9, c);
    draw_rect(r, x + 18, y + 13, 3, 9, c);
    draw_rect(r, x + 10, y + 2, 4, 9, c);
    draw_tri(r, (float)x + 5.5f, (float)y + 10.0f, (float)x + 18.5f, (float)y + 10.0f, (float)x + 12.0f, (float)y + 17.0f, c);
}

/* Left of the clock: glyph + "18%" (running) or "Paused". Hidden in Covers itself
 * and without a job. Changes only with the whole percent: nothing animates. */
int shell_art_mark(app_ctx_t *ctx, SDL_Renderer *r, int rx) {
    if (!art_job_exists() || ctx->current == DOMAIN_COVERS) return 0;
    const theme_t *th = app_theme(ctx);
    int running = art_job_running();
    char txt[16];
    if (running) snprintf(txt, sizeof(txt), "%d%%", art_job_percent() < 0 ? 0 : art_job_percent());
    else snprintf(txt, sizeof(txt), "Paused");
    int px = ui_console() ? ui_m()->band_status_px - 4 : 16, mid = TOPBAR_H / 2;
    int tw = running ? font_measure_tnum(ctx->font, txt, px, FONT_MEDIUM) : font_measure(ctx->font, txt, px, FONT_MEDIUM);
    int ty = kb_ty(mid, px);
    if (running) font_draw_tnum_right(ctx->font, r, txt, rx, ty, px, FONT_MEDIUM, th->text);
    else font_draw_right(ctx->font, r, txt, rx, ty, px, FONT_MEDIUM, th->muted);
    tray_glyph(r, rx - tw - 6 - 24, mid - 12, running ? th->text : th->control);
    return tw + 6 + 24 + 14;
}

int shell_art_cc_visible(void) { return art_job_exists(); }

/* Control Center tile beside settings: "Covers 18%" and what A does (background
 * and focus plate: cc_draw.c). */
void shell_art_cc_draw(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int focused) {
    const theme_t *th = app_theme(ctx);
    int px = ui_console() ? ui_m()->secondary_px : 20, cy = q.y + q.h / 2, gs = 24, pct = art_job_percent();
    SDL_Color fg = kb_row_fg(th, focused);
    char t[40];
    snprintf(t, sizeof(t), "%s %d%%", art_job_details_only() ? "Details" : "Covers", pct < 0 ? 0 : pct);
    sprite_glyph(r, art_job_running() ? GLYPH_PAUSE : GLYPH_PLAY, gs, q.x + q.w - 20 - gs / 2, cy, fg);
    font_draw_ellipsis(ctx->font, r, t, q.x + 20, kb_ty(cy, px), q.w - 40 - gs - 12, px, FONT_SEMIBOLD, fg);
}

void shell_art_cc_activate(app_ctx_t *ctx) {
    if (art_job_running()) { art_job_pause(); return; }
    char err[128];
    if (art_job_resume(err, sizeof(err)) != 0) shell_toast(ctx, err, 1);
}
