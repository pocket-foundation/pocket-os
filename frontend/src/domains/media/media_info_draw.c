/* SPDX-License-Identifier: AGPL-3.0-only */
/* Info sheet renderer: the options panel's frame (veil, bg fill, 2 px control
 * edge), then a two-column table with no focus: muted label, value
 * in the text colour. Long values end in an ellipsis; a path keeps its head
 * and its file name (ellipsis in the middle). The fitted path is cached per
 * width and size, so a frame costs one measure per visible row. */
#include "domains/media/media_sheets.h"
#include "domains/media/media_session.h"
#include "domains/media/media_dots.h"
#include "core/kb.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

typedef struct { int con, w, top_y, avail, title_h, rh, lpx, vpx, lab_w; } ilay_t;

static ilay_t lay(void) {
    const ui_metrics_t *m = ui_m();
    ilay_t L;
    L.con = m->console;
    L.w = L.con ? 760 : 640;
    L.top_y = TOPBAR_H + 24;
    L.avail = KB_CONTENT_H - 24 - L.top_y;   /* 24 px clear of both bands, as the options panel */
    L.title_h = L.con ? 84 : 72;
    L.rh = L.con ? ui_px(60) : 46;
    L.lpx = ui_meta_px();
    L.vpx = ui_value_px();
    L.lab_w = L.con ? ui_px(232) : 184;
    return L;
}

int media_info_visible(void) {
    if (ui_dots()) return md_info_rows();
    ilay_t L = lay();
    return ui_rows_fit(L.avail - L.title_h - 16, L.rh, 0);
}

/* UTF-8 safe: step back to a lead byte. */
static size_t lead(const char *s, size_t i) { while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) --i; return i; }

/* head + "…" + tail of s that fits max_w (binary search on the kept length). */
void media_info_fit(font_ctx_t *f, const char *s, int max_w, int px, char *out, size_t cap) {
    size_t n = strlen(s);
    if (font_measure(f, s, px, FONT_SEMIBOLD) <= max_w || n < 8) { snprintf(out, cap, "%s", s); return; }
    size_t lo = 2, hi = n - 1, best = 2;
    while (lo <= hi) {
        size_t keep = (lo + hi) / 2, tail = keep * 3 / 5, head = lead(s, keep - tail), ts = lead(s, n - tail);
        snprintf(out, cap, "%.*s\xE2\x80\xA6%s", (int)head, s, s + ts);
        if (font_measure(f, out, px, FONT_SEMIBOLD) <= max_w) { best = keep; lo = keep + 1; } else hi = keep - 1;
    }
    size_t tail = best * 3 / 5, head = lead(s, best - tail), ts = lead(s, n - tail);   /* the tail holds the file name */
    snprintf(out, cap, "%.*s\xE2\x80\xA6%s", (int)head, s, s + ts);
}

void media_info_render(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const media_info_row_t *rows;
    int n = media_info_rows(&rows), vis = media_info_visible(), top = st->info_top;
    ilay_t L = lay();
    if (vis > n) vis = n;
    if (vis < 1) vis = 1;
    if (top > n - vis) top = n - vis;
    if (top < 0) top = 0;
    int h = L.title_h + vis * L.rh + 16, x = (SCREEN_W - L.w) / 2, y = L.top_y + (L.avail - h) / 2;
    kb_panel(r, th, x, y, L.w, h);
    int tp = ui_title_px(), mp = ui_meta_px(), cy = y + (L.con ? 44 : 38);
    font_draw(f, r, "Info", x + 28, kb_ty(cy, tp), tp, FONT_SEMIBOLD, th->text);
    char right[32];
    if (n > vis) snprintf(right, sizeof(right), "%d\xE2\x80\x93%d / %d", top + 1, top + vis, n);
    else snprintf(right, sizeof(right), "%s", media_session_tab() == MEDIA_TAB_VIDEO ? "Video" : "Song");
    font_draw_tnum_right(f, r, right, x + L.w - 28, kb_ty(cy, mp), mp, FONT_MEDIUM, th->muted);
    int lx = x + 28, vx = lx + L.lab_w, vw = x + L.w - 28 - vx;
    static char fit[320];
    static int fit_w, fit_px, fit_row = -1;
    static const media_info_row_t *fit_src;
    static char fit_val[320];
    for (int i = 0; i < vis; ++i) {
        const media_info_row_t *row = &rows[top + i];
        int ry = y + L.title_h + i * L.rh, rcy = ry + L.rh / 2;
        font_draw_ellipsis(f, r, row->label, lx, kb_ty(rcy, L.lpx), L.lab_w - 16, L.lpx, FONT_MEDIUM, th->muted);
        if (!row->mid) {
            font_draw_ellipsis(f, r, row->val, vx, kb_ty(rcy, L.vpx), vw, L.vpx, FONT_SEMIBOLD, th->text);
            continue;
        }
        if (fit_row != top + i || fit_src != rows || fit_w != vw || fit_px != L.vpx || strcmp(fit_val, row->val) != 0) {
            media_info_fit(f, row->val, vw, L.vpx, fit, sizeof(fit));
            fit_row = top + i; fit_src = rows; fit_w = vw; fit_px = L.vpx;
            snprintf(fit_val, sizeof(fit_val), "%s", row->val);
        }
        font_draw(f, r, fit, vx, kb_ty(rcy, L.vpx), L.vpx, FONT_SEMIBOLD, th->text);
    }
}
