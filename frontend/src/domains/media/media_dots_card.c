/* SPDX-License-Identifier: AGPL-3.0-only */
/* What plays and its three buttons in the new Console UI, and the music list beside it, for the Control Center and the
 * in-game menu. It fits the box it is given: tall ones get a large cover, low ones put it beside the title. What the
 * buttons do is in media_card.c, the lists in media_quick.c. */
#include "domains/media/media_dots.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

#define GAP 12

static void words(const dk_t *k, const char *s, int x, int cy, int w, int px, int style, SDL_Color c) {
    font_draw_ellipsis(k->f, k->r, s, x, kb_ty(cy, px), w, px, style, c);
}

/* A button of the card: its picture over chip and word, or beside the chip where it is low. */
static void key(const dk_t *k, SDL_Rect q, const char *chip, const char *pic, const char *label, int on, int lit, int dim) {
    int ch = ui_m()->keycap_h, cw = kb_keychip(NULL, k->f, k->th, 0, 0, chip), cx = q.x + q.w / 2, px = ui_px(19);
    SDL_Color fg = lit ? k->th->inv_fg : dim ? k->th->muted : k->th->text;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, lit ? k->th->inv_fill : on ? DOTS_ON : k->th->surface);
    if (q.h < 92) {
        kb_keychip(k->r, k->f, k->th, cx - (cw + 58) / 2, q.y + (q.h - ch) / 2, chip);
        dots_pic(k->r, pic, cx + (cw + 58) / 2 - 20, q.y + q.h / 2, 3.6f, fg, DOTS_CENTER);
        return;
    }
    dots_pic(k->r, pic, cx, q.y + (q.h - ch - 8) / 2, 4.6f, fg, DOTS_CENTER);
    int cy = q.y + q.h - 10 - ch / 2, tw;
    while ((tw = font_measure(k->f, label, px, FONT_SEMIBOLD)) > q.w - cw - 24 && px > 15) --px;
    if (tw > q.w - cw - 20) { kb_keychip(k->r, k->f, k->th, cx - cw / 2, cy - ch / 2, chip); return; }   /* the picture says it */
    int x = cx - (cw + 8 + tw) / 2;
    kb_keychip(k->r, k->f, k->th, x, cy - ch / 2, chip);
    words(k, label, x + cw + 8, cy, tw + 1, px, FONT_SEMIBOLD, fg);
}

static void volume(const dk_t *k, SDL_Rect q, const md_card_t *c) {
    int ch = ui_m()->keycap_h, a = kb_keychip(NULL, k->f, k->th, 0, 0, "L2"), b = kb_keychip(NULL, k->f, k->th, 0, 0, "R2"), px = ui_px(19), cy = q.y + q.h / 2;
    int v = c->vol < 0 ? 0 : c->vol > 100 ? 100 : c->vol;
    char s[16];
    if (v) snprintf(s, sizeof(s), "%d%%", v); else snprintf(s, sizeof(s), "Muted");
    dk_tile(k, q);
    if (q.h >= 92) {   /* its name over it */
        words(k, "Music volume", q.x + 20, q.y + 30, q.w - 110, px, FONT_SEMIBOLD, k->th->text);
        words(k, s, q.x + q.w - 20 - font_measure(k->f, s, px, FONT_MONO), q.y + 30, 90, px, FONT_MONO, k->th->text);
        cy = q.y + q.h - 14 - ch / 2;
    }
    kb_keychip(k->r, k->f, k->th, q.x + 12, cy - ch / 2, "L2");
    kb_keychip(k->r, k->f, k->th, q.x + q.w - 12 - b, cy - ch / 2, "R2");
    int x0 = q.x + 12 + a + 12, w = q.w - 48 - a - b, n = w / 13;
    if (q.h >= 92) { if (n > 0) dk_track(k, x0 + (w - n * 13) / 2, cy - 6, n, 1, 13.0f, v / 100.0, 0); return; }
    px = ui_px(18);
    int sw = font_measure(k->f, s, px, FONT_SEMIBOLD);
    words(k, s, x0 + (w - sw) / 2, n > 3 ? cy - 9 : cy, sw + 1, px, FONT_SEMIBOLD, k->th->text);
    n = w / 9;
    if (n > 3) dk_track(k, x0 + (w - n * 9) / 2, cy + 8, n, 1, 9.0f, v / 100.0, 0);
}

static void list_key(const dk_t *k, SDL_Rect q, const md_card_t *c) {
    const char *chip = c->away ? "R3" : "Y", *s = c->away ? "Play here" : c->list_open ? "Close list" : "Music list";
    int cw = kb_keychip(NULL, k->f, k->th, 0, 0, chip), px = ui_px(20), cy = q.y + q.h / 2, big = q.h >= 92, x = q.x + (big ? 84 : 16);
    dk_tile(k, q);
    if (big) dots_pic(k->r, "list", q.x + 46, cy, 3.4f, k->th->text, DOTS_CENTER);
    int w = q.x + q.w - 14 - cw - 8 - x;
    while (px > 16 && font_measure(k->f, s, px, FONT_SEMIBOLD) > w) --px;
    words(k, s, x, cy, w, px, FONT_SEMIBOLD, k->th->text);
    kb_keychip(k->r, k->f, k->th, q.x + q.w - 14 - cw, cy - ui_m()->keycap_h / 2, chip);
}

static void now(const dk_t *k, SDL_Rect q, const md_card_t *c) {
    const music_status_t *ms = media_session_status();
    int tall = q.h >= 210, pad = 18, tp = ui_px(tall ? 26 : 23), sp = ui_px(19), x = q.x + pad, w = q.w - 2 * pad;
    int cs = tall ? q.h - 2 * pad - tp - sp - 52 : q.h - 2 * pad;
    if (tall && cs > 240) cs = 240;
    dk_tile(k, q);
    SDL_Rect p = {x, q.y + pad, cs, cs};
    if (c->video) md_video(k, media_video_cur_path(), p, DK_PIC_R, k->th->surface); else md_cover(k, -1, p, DK_PIC_R, k->th->surface);
    if (!c->playing) md_dim(k, p), dots_round(k->r, p, DK_PIC_R, k->th->surface);
    int rx = p.x + cs + 20, rw = q.x + q.w - 14 - rx;
    char t[16], of[24];
    if (tall) {
        int ty = p.y + 30, fp = ui_px(28);
        if (c->playing) dots_pic(k->r, "bars", rx, ty, 4.0f, DOTS_LIVE, DOTS_LEFT); else dots_pic(k->r, "pause", rx, ty, 4.0f, k->th->muted, DOTS_LEFT);
        if (c->frac >= 0) {
            md_pos(ms->pos_sec, t, sizeof(t));
            media_fmt_short(ms->dur_sec, of + 3, sizeof(of) - 3);
            memcpy(of, "of ", 3);
            words(k, t, rx, p.y + cs / 2 + 8, rw, fp, FONT_MONO, k->th->text);
            words(k, of, rx, p.y + cs / 2 + 8 + fp / 2 + 24, rw, sp, FONT_MEDIUM, k->th->muted);
        }
        words(k, c->title, x, p.y + cs + 14 + tp / 2, w, tp, FONT_SEMIBOLD, k->th->text);
        words(k, c->sub, x, p.y + cs + 14 + tp + 8 + sp / 2, w, sp, FONT_MEDIUM, k->th->muted);
        int n = w / 13;
        if (c->frac >= 0) dk_track(k, x + (w - n * 13) / 2, q.y + q.h - pad - 9, n, 1, 13.0f, c->frac, 0);
        return;
    }
    int cy = q.y + q.h / 2 - (c->frac >= 0 ? 12 : 0), n = rw / 12;
    words(k, c->title, rx, cy - sp / 2 - 4, rw, tp, FONT_SEMIBOLD, k->th->text);
    words(k, c->sub, rx, cy + tp / 2 + 5, rw, sp, FONT_MEDIUM, k->th->muted);
    if (c->frac >= 0) dk_track(k, rx, q.y + q.h - pad - 12, n, 1, 12.0f, c->frac, c->playing);
}

void md_card(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b, const md_card_t *c) {
    dk_t k = md_kit(ctx, r);
    int tall = b.h >= 400;
    if (!c->has) {   /* one thing to do: pick something (not while the list for it is open) */
        int kh = c->up && !c->list_open ? (tall ? 84 : 64) : 0;
        SDL_Rect t = {b.x, b.y, b.w, b.h - kh - (kh ? GAP : 0)};
        dk_tile(&k, t);
        dk_t dry = {NULL, k.f, k.th};
        int th = dk_say(&dry, c->title, 0, 0, t.w - 48, 4.6f, 3.4f, 2, k.th->text), ph = tall ? 96 : 0, y = t.y + (t.h - th - ph) / 2;
        if (ph) dots_pic(r, c->up ? "note" : "mute", t.x + 24, y + 28, 6.0f, k.th->muted, DOTS_LEFT);
        dk_say(&k, c->title, t.x + 24, y + ph, t.w - 48, 4.6f, 3.4f, 2, k.th->text);
        if (kh) dk_key(&k, (SDL_Rect){b.x, b.y + b.h - kh, b.w, kh}, "X", "Pick music", 0);
        return;
    }
    int roomy = b.h >= 620, kh = roomy ? 116 : tall ? 100 : 68, fh = roomy ? 116 : tall ? 72 : 60, foot = roomy ? 2 * fh + GAP : fh;
    if (roomy && c->video) foot = fh;
    int ky = b.y + b.h - foot - GAP - kh, kw = (b.w - 2 * GAP) / 3;
    now(&k, (SDL_Rect){b.x, b.y, b.w, ky - GAP - b.y}, c);
    key(&k, (SDL_Rect){b.x, ky, kw, kh}, "L1", "prev", "Back", 0, c->lit == 0, 0);
    key(&k, (SDL_Rect){b.x + kw + GAP, ky, b.w - 2 * (kw + GAP), kh}, "X", c->playing ? "pause" : "play", c->playing ? "Pause" : "Play", c->playing, c->lit == 1, 0);
    key(&k, (SDL_Rect){b.x + b.w - kw, ky, kw, kh}, "R1", "next", "Next", 0, c->lit == 2, !c->next);
    int fy = b.y + b.h - fh, half = (b.w - GAP) / 2;
    if (c->video) { list_key(&k, (SDL_Rect){b.x, fy, b.w, fh}, c); return; }   /* a film has no volume of its own */
    if (roomy) { volume(&k, (SDL_Rect){b.x, fy - GAP - fh, b.w, fh}, c); list_key(&k, (SDL_Rect){b.x, fy, b.w, fh}, c); return; }
    volume(&k, (SDL_Rect){b.x, fy, half, fh}, c);
    list_key(&k, (SDL_Rect){b.x + half + GAP, fy, b.w - half - GAP, fh}, c);
}

/* ---- the music list ---- */

static void quick_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    md_qrow_t w;
    memset(&w, 0, sizeof(w));
    ((const md_quick_t *)u)->row(i, &w);
    dk_row_t d = {.label = w.t, .sub = w.s, .value = w.v, .live = w.live, .off = w.off, .go = w.go, .art_w = 56};
    dk_row(k, q, &d, foc, last);
    md_cover(k, w.art, (SDL_Rect){q.x + 8, q.y + (q.h - 56) / 2, 56, 56}, 8, kb_row_focused(foc) ? k->th->inv_fill : k->th->surface);
}

void md_quick(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect b, const md_quick_t *q) {
    dk_t k = md_kit(ctx, r);
    char of[32];
    int px = ui_px(19), x = b.x + 22, w = b.w - 44, ty = b.y + 88;
    dk_tile(&k, b);
    dots_text(r, "Music", x, b.y + 18, 4.4f, k.th->text, DOTS_LEFT);
    if (q->n > 0) {
        snprintf(of, sizeof(of), "%d of %d", q->sel + 1, q->n);
        words(&k, of, x + w - font_measure(k.f, of, px, FONT_MEDIUM), b.y + 40, w, px, FONT_MEDIUM, k.th->muted);
    }
    if (q->name) {   /* an open playlist or album: its name where the lists were */
        float c = (float)ty;
        draw_tri(r, (float)x + 9, c - 8, (float)x + 9, c + 8, (float)x, c, k.th->muted);
        words(&k, q->name, x + 22, ty, w - 22, ui_px(22), FONT_SEMIBOLD, k.th->text);
    } else {
        int tot, tw[8] = {0}, n = q->ntab < 8 ? q->ntab : 8, tp = ui_px(20) + 1;
        do { --tp; tot = 0; for (int i = 0; i < n; ++i) tot += tw[i] = font_measure(k.f, q->tabs[i], tp, FONT_SEMIBOLD); } while (tot > w - 16 * (n - 1) && tp > 15);
        int gap = n > 1 ? (w - tot) / (n - 1) : 0;
        if (gap > 40) gap = 40;
        for (int i = 0, tx = x; i < n; tx += tw[i] + gap, ++i) {
            words(&k, q->tabs[i], tx, ty, tw[i] + 1, tp, FONT_SEMIBOLD, i == q->tab ? k.th->text : k.th->muted);
            if (i == q->tab) dk_bar(&k, tx, ty + 18, tw[i]);
        }
    }
    int top = b.y + 122;
    if (q->n <= 0) {
        int h = dk_say(&k, q->none, x, top + 30, w, 4.2f, 3.0f, 3, k.th->text);
        dk_text(&k, q->hint, x, top + 30 + h + 28, w, 20, 5, FONT_MEDIUM, k.th->muted);
        return;
    }
    md_list(&k, (SDL_Rect){b.x + 6, top, b.w - 12, b.y + b.h - 6 - top}, ui_px(70) < 84 ? ui_px(70) : 84, q->n, q->sel, q->key, quick_row, (void *)q);
}
