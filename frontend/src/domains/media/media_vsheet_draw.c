/* SPDX-License-Identifier: AGPL-3.0-only */
/* Panels for the subtitle and audio sheets (veil + bg panel + 2 px control
 * edge via kb_panel). Modern ui: Keybed rows (kb_focus_row); console ui:
 * 84 px track rows / 72 px value rows, inverse focus, 28 / 20 px type. */
#include "domains/media/media_vsheet.h"
#include "domains/media/media_dots.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/ui.h"
#include "core/kb_form.h"
#include "domains/media/media_ui.h"

#include <stdio.h>

/* Centred between the top bar and the hint bar, never over either. */
static int sheet_y(int h) {
    int y = TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - h) / 2;
    return y < TOPBAR_H + 8 ? TOPBAR_H + 8 : y;
}

/* Track row: label + muted detail line, "active" on the track in use. */
static void track_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                      int foc, const char *label, const char *detail, int active) {
    const ui_metrics_t *m = ui_m();
    int con = m->console, lp = con ? m->primary_px : 21, sp = ui_meta_px(), ap = ui_value_px();
    media_row_bg(r, th, x, y, w, h, foc);
    SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
    int right = x + w - 24;
    if (active) right -= font_draw_right(f, r, "Active", right, kb_ty(y + h / 2, ap), ap, FONT_SEMIBOLD,
                                         kb_row_focused(foc) ? th->inv_fg : th->accent_ink) + 20;
    int has = detail && detail[0];
    int ly = has ? (con ? y + h / 2 - 15 : y + 23) : y + h / 2, dy = con ? y + h / 2 + 19 : y + 47;
    font_draw_ellipsis(f, r, label, x + 28, kb_ty(ly, lp), right - x - 40, lp, FONT_SEMIBOLD, fg);
    if (has) font_draw_ellipsis(f, r, detail, x + 28, kb_ty(dy, sp), right - x - 40, sp, FONT_MEDIUM, mu);
}

/* Value row: label left, value right; focused rows show the Left/Right arrows. */
static void value_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, int x, int y, int w, int h,
                      int foc, const char *label, const char *val, int can_l, int can_r) {
    const ui_metrics_t *m = ui_m();
    int con = m->console, lp = con ? m->primary_px : 21, vp = con ? m->secondary_px : 20;
    media_row_bg(r, th, x, y, w, h, foc);
    int cy = y + h / 2, vx = x + w - 28;
    SDL_Color ink = kb_row_fg(th, foc), off = kb_row_muted(th, foc);
    if (foc) {
        SDL_Color c = can_r ? ink : off;
        draw_tri(r, (float)vx - 8, (float)cy - 6, (float)vx - 8, (float)cy + 6, (float)vx, (float)cy, c);
        vx -= 22;
    }
    int vw = font_draw_tnum_right(f, r, val, vx, kb_ty(cy, vp), vp, FONT_SEMIBOLD, foc ? ink : off);
    if (foc) {
        float lx = (float)(vx - vw - 22);
        SDL_Color c = can_l ? ink : off;
        draw_tri(r, lx + 8, (float)cy - 6, lx + 8, (float)cy + 6, lx, (float)cy, c);
    }
    font_draw(f, r, label, x + 28, kb_ty(cy, lp), lp, FONT_SEMIBOLD, ink);
}

static void fmt_delay(int ms, char *b, size_t cap) {
    int a = ms < 0 ? -ms : ms;
    if (ms == 0) snprintf(b, cap, "0.0 s");
    else snprintf(b, cap, "%s%d.%d s", ms < 0 ? "\xE2\x88\x92" : "+", a / 1000, (a % 1000) / 100);
}

static void render_subs(const media_vsheet_t *vs, app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const int con = m->console, w = con ? 780 : 680, trh = con ? m->sheet_row_h : 64, vrh = con ? 72 : 60;
    const int lab = con ? 40 : 28, sec = con ? 48 : 44, x = (SCREEN_W - w) / 2, g = con ? 6 : 0;
    const int list = 1 + vs->n, shown = list < VS_SUB_VISIBLE ? list : VS_SUB_VISIBLE;   /* no empty slots */
    const int h = media_sheet_title_h() + lab + shown * (trh + g) + sec + VS_VALUE_ROWS * (vrh + g) - g + 16, y = sheet_y(h);
    kb_panel(r, th, x, y, w, h);
    char cnt[32];
    if (vs->n == 1) snprintf(cnt, sizeof(cnt), "1 track");
    else snprintf(cnt, sizeof(cnt), "%d tracks", vs->n);
    media_sheet_title(r, f, th, x, y, w, "Subtitles", cnt);
    int end = vs->top + VS_SUB_VISIBLE;
    char more[48] = "";
    if (list > VS_SUB_VISIBLE) snprintf(more, sizeof(more), "%d\xE2\x80\x93%d of %d", vs->top + 1, end < list ? end : list, list);
    kb_section_label(r, f, th, x + 28, y + media_sheet_title_h() - 2, w - 56, "Track", more[0] ? more : NULL);
    int any_on = 0;
    for (int i = 0; i < vs->n; ++i) any_on |= vs->t[i].selected;
    for (int row = vs->top, ry = y + media_sheet_title_h() + lab - 4; row < list && row < end; ++row, ry += trh + g) {
        if (row == 0) {
            track_row(r, f, th, x + 16, ry, w - 32, trh, vs->sel == 0, "Off",
                      vs->n ? "No subtitles" : "No subtitle tracks or files found", !any_on);
            continue;
        }
        const video_track_t *t = &vs->t[row - 1];
        track_row(r, f, th, x + 16, ry, w - 32, trh, vs->sel == row, t->label, t->detail, t->selected);
    }
    int sy = y + media_sheet_title_h() + lab + shown * (trh + g);
    kb_section_label(r, f, th, x + 28, sy + 10, w - 56, "Style & sync", NULL);
    char dl[24];
    fmt_delay(video_player_sub_delay_ms(), dl, sizeof(dl));
    int sz = video_player_sub_size(), ps = video_player_sub_pos(), d = video_player_sub_delay_ms();
    int base = 1 + vs->n, vy = sy + sec - 4;
    value_row(r, f, th, x + 16, vy, w - 32, vrh, vs->sel == base + VS_ROW_SIZE, "Size",
              video_sub_size_name(sz), sz > 0, sz < VIDEO_SUB_SIZES - 1);
    value_row(r, f, th, x + 16, vy + vrh + g, w - 32, vrh, vs->sel == base + VS_ROW_DELAY, "Delay", dl,
              d > -VIDEO_SUB_DELAY_MAX, d < VIDEO_SUB_DELAY_MAX);
    value_row(r, f, th, x + 16, vy + 2 * (vrh + g), w - 32, vrh, vs->sel == base + VS_ROW_POS, "Position",
              video_sub_pos_name(ps), ps > 0, ps < VIDEO_SUB_POSITIONS - 1);
}

static void render_audio(const media_vsheet_t *vs, app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const int con = m->console, w = con ? 760 : 640, rh = con ? m->sheet_row_h : 64, x = (SCREEN_W - w) / 2;
    int vis = vs->n < VS_AUDIO_VISIBLE ? vs->n : VS_AUDIO_VISIBLE;
    if (vis < 1) vis = 1;
    const int g = con ? 6 : 0, h = media_sheet_title_h() + 4 + vis * (rh + g) - g + 20, y = sheet_y(h);
    kb_panel(r, th, x, y, w, h);
    char cnt[32];
    if (vs->n > VS_AUDIO_VISIBLE) snprintf(cnt, sizeof(cnt), "%d / %d", vs->sel + 1, vs->n);
    else if (vs->n == 1) snprintf(cnt, sizeof(cnt), "1 track");
    else snprintf(cnt, sizeof(cnt), "%d tracks", vs->n);
    media_sheet_title(r, f, th, x, y, w, "Audio", cnt);
    if (vs->n <= 0) {
        int ep = con ? m->meta_px : 18;
        font_draw_center(f, r, "This video has no audio track", x + w / 2, kb_ty(y + media_sheet_title_h() + rh / 2, ep), ep,
                         FONT_MEDIUM, th->muted);
        return;
    }
    for (int i = vs->top, ry = y + media_sheet_title_h(); i < vs->n && i < vs->top + vis; ++i, ry += rh + g)
        track_row(r, f, th, x + 16, ry, w - 32, rh, vs->sel == i, vs->t[i].label, vs->t[i].detail, vs->t[i].selected);
}

void media_vsheet_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const media_vsheet_t *vs = media_vsheet_state();
    if (vs->kind == VSHEET_NONE) return;
    media_vsheet_refresh();   /* cheap copy; mpv's list is re-read only after a change */
    if (ui_dots()) { md_vsheet(ctx, r); return; }
    if (vs->kind == VSHEET_SUBS) render_subs(vs, ctx, r);
    else render_audio(vs, ctx, r);
}
