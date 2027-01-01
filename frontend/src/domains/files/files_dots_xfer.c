/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Copying, moving and deleting in the new look: how far it is, a name that is taken, what did not work (files_dots.h). */
#include "domains/files/files_dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

static void left_text(char *o, size_t c, const xf_status_t *s) {
    int e = s->eta_s;
    if (s->nerr > 0) { snprintf(o, c, "%d problem%s", s->nerr, s->nerr == 1 ? "" : "s"); return; }
    if (s->state != XS_RUN || s->bps <= 0 || s->bytes_total <= 0 || e < 0) { o[0] = '\0'; return; }
    if (e < 60) snprintf(o, c, "About %d seconds", e < 5 ? 5 : (e + 4) / 5 * 5);
    else if (e < 3600) snprintf(o, c, "About %d minute%s", (e + 30) / 60, (e + 30) / 60 == 1 ? "" : "s");
    else snprintf(o, c, "About %d h %d min", e / 3600, e % 3600 / 60);
}

static void progress(const dk_t *k, const xf_status_t *s) {
    const theme_t *th = k->th;
    int done = s->state == XS_DONE, plan = s->state == XS_PLAN, p = fs_xfer_pct(), px = ui_px(23), sp = ui_px(19), room = 0;
    char pc[16], a[24], b[24], l[96], r[48];
    kb_veil(k->r, th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(k->r, 130, 132, 764, 440, 26, th->surface);
    dots_text(k->r, plan ? "Preparing" : done ? "Finished" : fs_xfer_verb(s->op, 0), 166, 168, 5.4f, th->text, DOTS_LEFT);
    snprintf(pc, sizeof(pc), "%d%%", p < 0 ? 0 : p);
    dots_text(k->r, pc, 858, 168, 5.4f, th->text, DOTS_RIGHT);
    snprintf(l, sizeof(l), "%d item%s", s->items, s->items == 1 ? "" : "s");
    if (s->items > 1) room = font_draw_right(k->f, k->r, l, 858, kb_ty(266, sp), sp, FONT_MEDIUM, th->muted) + 20;
    font_draw_ellipsis(k->f, k->r, s->cur[0] ? s->cur : plan ? "Looking at what there is" : " ", 168, kb_ty(266, px), 690 - room, px, FONT_SEMIBOLD, plan ? th->muted : th->text);
    dk_track(k, 160, 300, 32, 4, 22, p < 0 ? 0 : p / 100.0, !done && p > 0);
    if (plan) snprintf(l, sizeof(l), "%d file%s found", s->files_total, s->files_total == 1 ? "" : "s");
    else if (s->bytes_total > 0) {
        fs_fsize(a, sizeof(a), (off_t)s->bytes_done, 0);
        fs_fsize(b, sizeof(b), (off_t)s->bytes_total, 0);
        snprintf(l, sizeof(l), s->files_total > 1 ? "%s of %s, %d of %d files" : "%s of %s", a, b, s->files_done, s->files_total);
    } else snprintf(l, sizeof(l), "%d of %d", s->files_done, s->files_total);
    left_text(r, sizeof(r), s);
    room = r[0] ? font_draw_right(k->f, k->r, r, 858, kb_ty(420, sp), sp, FONT_MEDIUM, s->nerr ? th->danger_ink : th->muted) + 20 : 0;
    font_draw_ellipsis(k->f, k->r, l, 168, kb_ty(420, sp), 690 - room, sp, FONT_MEDIUM, th->muted);
    if (s->dry) font_draw(k->f, k->r, "Snapshot: nothing is written", 168, kb_ty(452, 17), 17, FONT_MEDIUM, th->muted);
    static const char *const key[2] = {"A", "X"};
    for (int i = 0; i < (done ? 1 : 2); ++i) {   /* they carry their buttons, nothing here is chosen */
        SDL_Rect q = {150 + i * 368, 476, 356, 76};
        const char *w = done ? "Close" : !i ? "Go on in the background" : s->cancelled ? "Stopping\xE2\x80\xA6" : "Stop";
        int cw = kb_keychip(NULL, k->f, th, 0, 0, key[i]), lp = ui_px(20), tw;
        if (done) q.w = 724;
        draw_rrect(k->r, q.x, q.y, q.w, q.h, 18, th->surface_2);
        while ((tw = font_measure(k->f, w, lp, FONT_SEMIBOLD)) + cw + 8 > q.w - 20 && lp > 16) --lp;
        int x = q.x + (q.w - cw - 8 - tw) / 2, cy = q.y + q.h / 2;
        draw_rrect(k->r, x, cy - ui_m()->keycap_h / 2, cw, ui_m()->keycap_h, 10, DOTS_ON);   /* a key cap that stands off this tile */
        font_draw_center(k->f, k->r, key[i], x + cw / 2, kb_ty(cy, 16), 16, FONT_BOLD, th->text);
        font_draw(k->f, k->r, w, x + cw + 8, kb_ty(cy, lp), lp, FONT_SEMIBOLD, th->text);
    }
}

static void taken(const dk_t *k, const xf_status_t *s) {
    static const char *const keys[3] = {"Skip it", "Keep both", "Replace"};
    int all, sel = fs_xfer_foc(&all), h = ui_px(62);
    char b[XF_NAME + 128];
    snprintf(b, sizeof(b), s->ask_dir ? "A folder named %s is in the new folder too. Replace puts both together and writes over files with the same name."
                                      : "%s is in the new folder too. Replace writes over the one that is there.", s->ask_name);
    int y = fs_dots_choice(k, "It is already there", b, keys, 3, sel, 1, h + 10) + 14, foc = sel == 3;
    SDL_Rect q = {150, y, 724, h};
    dk_row(k, q, &(dk_row_t){.label = "The same for all the others"}, foc, 1);
    fs_dots_switch(k, q.x + q.w - 18, y + h / 2, all, foc);
}

static void result(const dk_t *k, const xf_status_t *s) {
    const theme_t *th = k->th;
    char t[96], nm[XF_NAME];
    const char *why = "";
    int h = ui_px(74), top, n = 0;
    kb_veil(k->r, th, 0, 0, SCREEN_W, DK_BOT);
    draw_rrect(k->r, 130, 40, 764, 626, 26, th->surface);
    snprintf(t, sizeof(t), "%d file%s couldn't be %s", s->nerr, s->nerr == 1 ? "" : "s", s->op == XF_MOVE ? "moved" : s->op == XF_DELETE ? "deleted" : s->op == XF_GET ? "downloaded" : s->op == XF_PUT ? "uploaded" : "copied");
    top = 74 + dk_title(k, t, 168, 74, 690, 40, 28, 2, th->text) + 8;
    snprintf(t, sizeof(t), "%d of %d went well", s->ok, s->items);
    top += dk_text(k, t, 168, top, 690, 20, 1, FONT_MEDIUM, th->muted) + 14;
    int fit = (566 - ui_px(26) - top) / h;
    for (; n < s->nerr && n < fit && xf_error(n, nm, sizeof(nm), &why); ++n) {
        SDL_Rect q = {150, top + n * h, 724, h};
        dk_row(k, q, &(dk_row_t){.label = nm, .sub = why}, 0, n == s->nerr - 1 || n == fit - 1);
    }
    snprintf(t, sizeof(t), "And %d more", s->nerr - n);
    if (s->nerr > n) dk_text(k, t, 168, top + n * h + 2, 690, 19, 1, FONT_MEDIUM, th->muted);
    draw_rrect(k->r, 150, 574, 724, 72, 18, th->inv_fill);
    font_draw_center(k->f, k->r, "OK", 512, kb_ty(610, ui_px(23)), ui_px(23), FONT_SEMIBOLD, th->inv_fg);
}

void fs_dots_xfer(const dk_t *k) {
    xf_status_t s;
    xf_get(&s);
    if (s.state == XS_ASK) taken(k, &s);
    else if (fs_sheet == SHEET_RESULT && s.state == XS_DONE) result(k, &s);
    else if (fs_sheet == SHEET_XFER && s.state != XS_IDLE) progress(k, &s);
}
