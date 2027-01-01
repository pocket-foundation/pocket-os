/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Photo viewer drawing: the composed picture edge to edge on a near-black
 * canvas, a zoom chip while zoomed, (A) a minimal info panel with the
 * controls and (Y) the options sheet (photos_sheet.c). With both hidden the
 * picture is alone on screen. */
#include "domains/photos/photos_dots.h"
#include "core/kb.h"
#include "core/remote_pics.h"
#include "core/types.h"
#include "core/ui.h"
#include "core/fsx.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

static const SDL_Color INK = {216, 216, 212, 255}, DIM = {150, 150, 146, 255}, CHIP = {10, 10, 10, 255};

static void chip(app_ctx_t *ctx, SDL_Renderer *r, const char *txt, int right, int x, int y) {
    font_ctx_t *f = app_font(ctx);
    int c = ui_console(), px = ui_value_px(), h = c ? 52 : 40, pad = c ? 18 : 14;
    int w = font_measure(f, txt, px, FONT_SEMIBOLD) + 2 * pad;
    if (right) x -= w;
    draw_rrect(r, x, y, w, h, c ? 16 : KB_R_CHIP, CHIP);
    font_draw(f, r, txt, x + pad, kb_ty(y + h / 2, px), px, FONT_SEMIBOLD, INK);
}

static const char *HINTS = "[</>] Photo   [Up/Dn] Zoom   [X] Turn   [A] Info   [Y] Options   [B] Back";

static void info_panel(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ph_entry_t *e = &ph_entries[phv_idx];
    const ui_metrics_t *m = ui_m();
    int c = m->console, tp = c ? m->primary_px : 22, sp = ui_value_px();
    int px = 32, pw = SCREEN_W - 64, ph = c ? 196 : 168, py = SCREEN_H - 32 - ph, l1 = c ? py + 42 : py + 36, l2 = c ? py + 86 : py + 74;
    kb_panel_box(r, th, px, py, pw, ph);
    int pos = 0, tot = 0;
    for (int i = 0; i < ph_count; ++i) if (!ph_entries[i].is_dir) { ++tot; if (i <= phv_idx) ++pos; }
    char cnt[32];
    snprintf(cnt, sizeof(cnt), "%d / %d", pos, tot);
    int cw = font_measure_tnum(f, cnt, sp, FONT_MEDIUM);
    font_draw_ellipsis(f, r, e->name, px + 28, kb_ty(l1, tp), pw - 84 - cw, tp, FONT_SEMIBOLD, th->text);
    font_draw_tnum_right(f, r, cnt, px + pw - 28, kb_ty(l1, sp), sp, FONT_MEDIUM, th->muted);

    char res[40] = "", sz[24], when[40], view[40], line[200];
    int have = phv_cur.idx == phv_idx && phv_cur.gen == ph_gen;
    if (have && phv_cur.ow > 0) snprintf(res, sizeof(res), "%d \xC3\x97 %d", phv_cur.ow, phv_cur.oh);
    str_size(view, sizeof(view), (long long)e->size);
    kb_copy(sz, sizeof(sz), view);
    if (have && phv_cur.taken[0]) {
        const char *t = phv_cur.taken;   /* "YYYY:MM:DD HH:MM:SS" */
        snprintf(when, sizeof(when), "Taken %.4s-%.2s-%.2s %.5s", t, t + 5, t + 8, t + 11);
    } else {
        struct tm tmv;
        if (localtime_r(&e->mtime, &tmv))
            snprintf(when, sizeof(when), "Modified %04d-%02d-%02d %02d:%02d", (tmv.tm_year + 1900) % 10000,
                     (tmv.tm_mon + 1) % 100, tmv.tm_mday % 100, tmv.tm_hour % 100, tmv.tm_min % 100);
        else when[0] = '\0';
    }
    int zp = phv_zoom_pct();
    if (phv_rot) snprintf(view, sizeof(view), "%s%d%% \xC2\xB7 turned %d\xC2\xB0", phv_zoom ? "" : "fit ", zp, phv_rot * 90);
    else snprintf(view, sizeof(view), "%s%d%%", phv_zoom ? "" : "fit ", zp);
    const char *dot = "  \xC2\xB7  ";
    snprintf(line, sizeof(line), "%s%s%s%s%s%s%s", res, res[0] ? dot : "", sz, when[0] ? dot : "", when,
             zp > 0 ? dot : "", zp > 0 ? view : "");
    font_draw_ellipsis(f, r, line, px + 28, kb_ty(l2, sp), pw - 56, sp, FONT_MEDIUM, th->muted);
    shell_draw_hints(ctx, r, px + 28, c ? py + ph - 34 - m->keycap_h / 2 - 15 : py + ph - 66, px + pw - 28, HINTS);
}

void phv_render(app_ctx_t *ctx, SDL_Renderer *r) {
    font_ctx_t *f = app_font(ctx);
    SDL_Texture *t = phv_view_texture(r);
    if (t) SDL_RenderCopy(r, t, NULL, NULL);
    else {
        draw_rect(r, 0, 0, SCREEN_W, SCREEN_H, (SDL_Color){14, 15, 17, 255});
        int decided = phv_cur.idx == phv_idx && phv_cur.gen == ph_gen;
        if (decided && phv_cur.err) {
            int c = ui_console(), tp = c ? ui_m()->heading_px : 26, sp = ui_value_px();
            int fetch = phv_cur.err == PH_ERR_FETCH;
            if (ui_dots()) {
                const char *w = fetch ? rp_why(phv_idx) : phv_cur.err == 1 ? "It is too large to open on this handheld." : "The file is damaged or not a picture.";
                phd_cant(ctx, r, fetch ? "Can't load this photo" : "Can't show this photo", w[0] ? w : "Something went wrong talking to the server.");
                phd_view(ctx, r);
                return;
            }
            const char *why = fetch ? rp_why(phv_idx) : phv_cur.err == 1 ? "It's too large to open on this device" : "The file is damaged or not a picture";
            font_draw_center(f, r, fetch ? "Can't load this photo" : "Can't show this photo", SCREEN_W / 2, kb_ty(SCREEN_H / 2 - (c ? 24 : 18), tp), tp, FONT_SEMIBOLD, INK);
            font_draw_center(f, r, why[0] ? why : "Something went wrong talking to the server",   /* nf_why copy: short */
                             SCREEN_W / 2, kb_ty(SCREEN_H / 2 + (c ? 30 : 24), sp), sp, FONT_MEDIUM, DIM);
            if (!phv_info) {   /* the way on stays shown: other photos, or back */
                const char *h = "[</>] Photo   [B] Back";
                int hh = c ? ui_m()->keycap_h + 36 : 68, hw = c ? 340 : 290;
                kb_panel_box(r, app_theme(ctx), (SCREEN_W - hw) / 2, SCREEN_H - 32 - hh, hw, hh);
                shell_draw_hints(ctx, r, (SCREEN_W - hw) / 2 + (c ? 32 : 28), SCREEN_H - 32 - hh / 2 - 15 + (c ? 0 : -3),
                                 (SCREEN_W + hw) / 2, h);
            }
        } else {
            int lp = ui_console() ? ui_m()->secondary_px : 20;
            font_draw_center(f, r, "Loading\xE2\x80\xA6", SCREEN_W / 2, kb_ty(SCREEN_H / 2, lp), lp, FONT_MEDIUM, DIM);
        }
    }
    if (ui_dots()) { phd_view(ctx, r); return; }
    if (phv_slide) {
        char s[40];
        snprintf(s, sizeof(s), "Slideshow \xC2\xB7 %d s", ph_slide_s);
        chip(ctx, r, s, 0, 24, 24);
    }
    if (phv_zoom > 0) {
        char z[16];
        snprintf(z, sizeof(z), "%d%%", phv_zoom_pct());
        chip(ctx, r, z, 1, SCREEN_W - 24, 24);
    }
    int hint = phv_hint_until && !SDL_TICKS_PASSED(SDL_GetTicks(), phv_hint_until);
    if (phv_info || hint || (phv_pos_until && !SDL_TICKS_PASSED(SDL_GetTicks(), phv_pos_until))) {
        int n = 0, at = 0;   /* position among the folder's photos (folders not counted) */
        for (int i = 0; i < ph_count; ++i) if (!ph_entries[i].is_dir) { ++n; if (i == phv_idx) at = n; }
        if (at > 0) {
            char pos[24];
            snprintf(pos, sizeof(pos), "%d / %d", at, n);
            int c = ui_console(), px = ui_value_px(), pad = c ? 18 : 14;
            int w = font_measure(f, pos, px, FONT_SEMIBOLD) + 2 * pad;
            chip(ctx, r, pos, 0, (SCREEN_W - w) / 2, 24);
        }
    }
    if (phv_sheet) ph_viewer_sheet(ctx, r);
    else if (phv_info) info_panel(ctx, r);
    else if (hint) {   /* until phv_hint_until (the check above; this one was inverted) */
        const theme_t *th = app_theme(ctx);   /* first seconds: how to drive the viewer */
        int hh = ui_console() ? ui_m()->keycap_h + 36 : 68;
        kb_panel_box(r, th, 32, SCREEN_H - 32 - hh, SCREEN_W - 64, hh);
        shell_draw_hints(ctx, r, 60, SCREEN_H - 32 - hh / 2 - 15 + (ui_console() ? 0 : -3), SCREEN_W - 60, HINTS);
    }
}
