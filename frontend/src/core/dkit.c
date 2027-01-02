/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pages of the new Console UI: name, tabs, letter strip, titles, skylines, key tiles, empty pages (core/dkit.h). */
#include "core/dkit.h"
#include "core/dots_priv.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/motion.h"
#include "core/moves.h"
#include "core/types.h"
#include "core/ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

void dk_tile(const dk_t *k, SDL_Rect q) { draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, k->th->surface); }

void dk_bar(const dk_t *k, int x, int y, int w) {
    draw_rrect(k->r, x, y, w, 5, 2, kb_focus_suppressed() ? k->th->track : k->th->inv_fill);
}

/* The same under the tab one is on, in orange. */
static void tab_line(const dk_t *k, int x, int y, int w) {
    draw_rrect(k->r, x, y, w, 5, 2, kb_focus_suppressed() ? k->th->track : DOTS_LIVE);
}

void dk_head(const dk_t *k, const char *name, const char *right) {
    dots_text(k->r, name, 24, 16, 5, k->th->text, DOTS_LEFT);
    if (!right || !right[0]) return;
    int px = ui_px(20), x = 24 + dots_text_w(name, 5) + 32, w = font_measure(k->f, right, px, FONT_MEDIUM);
    if (w > SCREEN_W - 24 - x) w = SCREEN_W - 24 - x;
    font_draw_ellipsis(k->f, k->r, right, SCREEN_W - 24 - w, kb_ty(40, px), w + 1, px, FONT_MEDIUM, k->th->muted);
}

static void ends(const dk_t *k) {
    int h = ui_m()->keycap_h;
    kb_keychip(k->r, k->f, k->th, 12, 34 - h / 2, "L1");
    kb_keychip(k->r, k->f, k->th, SCREEN_W - 12 - kb_keychip(NULL, k->f, k->th, 0, 0, "R1"), 34 - h / 2, "R1");
}

void dk_tabs(const dk_t *k, const char *const *names, int n, int sel) {
    if (n < 1) return;
    ends(k);
    int w = 892 / n, px = ui_px(20);
    for (int i = 0; i < n; ++i) while (px > 16 && font_measure(k->f, names[i], px, FONT_SEMIBOLD) > w - 14) --px;
    for (int i = 0; i < n; ++i) {
        int cx = 66 + i * w + w / 2, tw = font_measure(k->f, names[i], px, FONT_SEMIBOLD);
        if (tw > w - 14) tw = w - 14;
        if (i == sel) tab_line(k, cx - tw / 2, 58, tw);
        font_draw_ellipsis(k->f, k->r, names[i], cx - tw / 2, kb_ty(34, px), tw + 1, px, FONT_SEMIBOLD, i == sel ? k->th->text : k->th->muted);
    }
}

#define TAG_P 3.0f
static int tag_w(const char *s) { return s[0] == '*' ? 28 : dots_caps_w(s, TAG_P); }

/* It goes over to the next one. */
static void tag_bar(const dk_t *k, int x, int w) {
    static mv_t m;
    static int fx, fw, tx, tw;
    static unsigned seen;
    unsigned now = motion_frames();
    if (seen != now) {
        int next = seen == now - 1;
        if (!next) m.dur = 0;
        if (next && (x != tx || w != tw)) {
            fx = tx; fw = tw; m.dur = 0;
            if (mv_pressed() && (mv_act() == ACT_L1 || mv_act() == ACT_R1)) mv_start(&m, MV_SIDE, 150, 0);
        }
        tx = x; tw = w; seen = now;
    }
    float e = mv_on(&m) ? motion_ease(mv_at(&m)) : 1;
    tab_line(k, x + (int)((float)(fx - x) * (1 - e)), 58, w + (int)((float)(fw - w) * (1 - e)));
}

void dk_tags(const dk_t *k, const char *const *tags, int n, int sel) {
    const int x0 = 82, x1 = SCREEN_W - 76, gap = 24;
    int at = 0, sx = 0, sw = 0, all = 0;
    for (int i = 0; i < n; ++i) { if (i == sel) { sx = all; sw = tag_w(tags[i]); } all += tag_w(tags[i]) + gap; }
    all -= gap;
    if (all > x1 - x0) {   /* the chosen one near the middle, never past either end */
        at = sx + sw / 2 - (x1 - x0) / 2;
        if (at > all - (x1 - x0)) at = all - (x1 - x0);
        if (at < 0) at = 0;
    }
    ends(k);
    for (int i = 0, x = x0 - at; i < n; x += tag_w(tags[i]) + gap, ++i) {
        int w = tag_w(tags[i]);
        if (x < x0 - 6 || x + w > x1 + 6) continue;   /* whole or not at all */
        SDL_Color c = i == sel ? k->th->text : k->th->muted;
        if (tags[i][0] == '*') dots_pic(k->r, tags[i] + 1, x, 34, 2.5f, c, DOTS_LEFT);
        else dots_caps(k->r, tags[i], x, 34 - 11, TAG_P, c, DOTS_LEFT);
        if (i == sel) tag_bar(k, x, w);
    }
}

void dk_rail(const dk_t *k, const char *const *names, int n, int cur, int y0, int y1) {
    if (n < 2) return;
    int step = 1, px = 17, cx = SCREEN_W - 26;
    while ((y1 - y0) * step / n < 22) ++step;
    int shown = (n + step - 1) / step;
    float p = (float)(y1 - y0) / (float)shown;
    if (p > 44) p = 44;
    for (int i = 0; i < n; i += step) {
        int here = cur >= i && cur < i + step, j = here ? cur : i, y = y0 + (int)(((float)(i / step) + 0.5f) * p);
        int w = font_measure(k->f, names[j], px, FONT_SEMIBOLD);
        if (here) draw_rrect(k->r, cx - (w + 16 > 26 ? w + 16 : 26) / 2, y - 13, w + 16 > 26 ? w + 16 : 26, 26, 9, k->th->surface_2);
        font_draw(k->f, k->r, names[j], cx - w / 2, kb_ty(y, px), px, here ? FONT_SEMIBOLD : FONT_MEDIUM, here ? k->th->text : k->th->muted);
    }
}

/* ---- words ---- */

int dk_text(const dk_t *k, const char *s, int x, int y, int w, int px, int max_lines, int style, SDL_Color c) {
    if (!s || !s[0]) return 0;
    px = ui_px(px);
    int lh = px * 132 / 100;
    return kb_wrap(k->r, k->f, s, x, y, w, px, lh, max_lines, style, c) * lh;
}

int dk_title(const dk_t *k, const char *s, int x, int y, int w, int big, int small, int max_lines, SDL_Color c) {
    if (!s || !s[0]) return 0;
    int px = big, lh = 0;
    for (; px > small; px -= 2) {
        int n = kb_wrap(NULL, k->f, s, 0, 0, w, px, px, max_lines + 1, FONT_SEMIBOLD, c), wide = 0;
        for (const char *q = s; *q && !wide;) {   /* no word cut in the middle at this size */
            char word[96];
            size_t len = strcspn(q, " ");
            snprintf(word, sizeof(word), "%.*s", (int)len, q);
            wide = font_measure(k->f, word, px, FONT_SEMIBOLD) > w;
            q += len;
            while (*q == ' ') ++q;
        }
        if (n <= max_lines && !wide) break;
    }
    lh = px * 116 / 100;
    return kb_wrap(k->r, k->f, s, x, y, w, px, lh, max_lines, FONT_SEMIBOLD, c) * lh;
}

/* Lines of dot letters no wider than w; draws when k is set. Returns how many, 0 = a word is too wide. */
static int say_lines(const dk_t *k, const char *s, int x, int y, int w, float p, int cap, SDL_Color c) {
    char line[96] = "", next[96];
    int n = 0;
    for (const char *q = s;;) {
        size_t len = strcspn(q, " ");
        if (len) {
            snprintf(next, sizeof(next), "%s%s%.*s", line, line[0] ? " " : "", (int)len, q);
            if (line[0] && dots_text_w(next, p) > w) {
                if (k && n < cap) dots_text(k->r, line, x, y + (int)((float)n * p * 13.0f), p, c, DOTS_LEFT);
                ++n;
                snprintf(line, sizeof(line), "%.*s", (int)len, q);
            } else memcpy(line, next, sizeof(line));
            if (dots_text_w(line, p) > w) return 0;
        }
        if (!q[len]) break;
        q += len + 1;
    }
    if (line[0]) { if (k && n < cap) dots_text(k->r, line, x, y + (int)((float)n * p * 13.0f), p, c, DOTS_LEFT); ++n; }
    return n;
}

int dk_say(const dk_t *k, const char *s, int x, int y, int w, float big, float small, int max_lines, SDL_Color c) {
    float p = big;
    int n = 0;
    for (; p >= small; p -= 0.4f) if ((n = say_lines(NULL, s, 0, 0, w, p, 0, c)) > 0 && n <= max_lines) break;
    if (p < small) return dk_title(k, s, x, y, w, (int)(big * 9), (int)(small * 7), max_lines + 1, c);   /* too long for dots */
    say_lines(k, s, x, y, w, p, max_lines, c);
    return (int)((float)(n - 1) * p * 13.0f + p * 9.0f);
}

void dk_fact(const dk_t *k, int x, int y, int w, const char *name, const char *value) {
    int px = ui_px(19), nw = name && name[0] ? font_measure(k->f, name, px, FONT_MEDIUM) : 0, vw = value ? font_measure(k->f, value, px, FONT_MEDIUM) : 0;
    if (nw) font_draw_ellipsis(k->f, k->r, name, x, kb_ty(y, px), w, px, FONT_MEDIUM, k->th->muted);
    if (!vw) return;
    if (nw + 12 + vw > w) vw = w - nw - 12;
    font_draw_ellipsis(k->f, k->r, value, x + w - vw, kb_ty(y, px), vw + 1, px, FONT_MEDIUM, k->th->text);
}

/* ---- dots ---- */

void dk_sky(const dk_t *k, int x, int y, const int *v, int n, int max, int rows, float p, int at) {
    if (n < 1 || rows < 1) return;
    char key[64];
    unsigned h = 2166136261u;
    for (int i = 0; i < n; ++i) h = (h ^ (unsigned)(max > 0 ? v[i] * 64 / max : 0)) * 16777619u;
    for (int pass = 0; pass < 3; ++pass) {   /* out, lit, the bright one */
        if (pass == 2 && (at < 0 || at >= n)) break;
        snprintf(key, sizeof(key), "sky%d %d %d %.1f %d %x", pass, n, rows, (double)p, at, h);
        if (!dots_have(k->r, key) && dots_open((int)ceilf((float)n * p) + 1, (int)ceilf((float)rows * p) + 1)) {
            for (int i = 0; i < n; ++i) {
                int up = max > 0 && v[i] > 0 ? (v[i] * rows + max / 2) / max : 0;
                if (v[i] > 0 && up < 1) up = 1;
                if (up > rows) up = rows;
                for (int j = 0; j < rows; ++j)
                    if ((j >= up ? 0 : i == at ? 2 : 1) == pass)
                        dots_put(((float)i + 0.5f) * p, ((float)(rows - j) - 0.5f) * p, p * (pass == 0 ? 0.62f : pass == 1 ? 0.8f : 0.94f));
            }
            dots_close(k->r, key);
        }
        dots_show(k->r, key, x, y, pass == 0 ? k->th->track : k->th->text);
    }
}

void dk_track(const dk_t *k, int x, int y, int cols, int rows, float p, double part, int live) {
    if (part < 0) part = 0;
    if (part > 1) part = 1;
    int on = (int)(part * (double)cols + 0.5);
    if (live && on < 1) on = 1;
    float d = p * 0.82f;
    char key[64];
    for (int pass = 0; pass < 3; ++pass) {   /* whole columns, so time runs left to right */
        int a = pass == 0 ? on : pass == 1 ? 0 : on - 1, b = pass == 0 ? cols : pass == 1 ? on - (live ? 1 : 0) : live ? on : on - 1;
        if (a >= b) continue;
        snprintf(key, sizeof(key), "tr%.1f %d %d", (double)p, rows, b - a);
        if (!dots_have(k->r, key) && dots_open((int)ceilf((float)(b - a) * p) + 1, (int)ceilf((float)rows * p) + 1)) {
            for (int i = 0; i < b - a; ++i) for (int j = 0; j < rows; ++j) dots_put(((float)i + 0.5f) * p, ((float)j + 0.5f) * p, d);
            dots_close(k->r, key);
        }
        dots_show(k->r, key, x + (int)((float)a * p), y, pass == 0 ? k->th->track : pass == 1 ? k->th->text : DOTS_LIVE);
    }
}

void dk_art(const dk_t *k, const char *name, int cx, int cy, float p) {
    const char *s = NULL;
    for (const dots_pic_t *d = DOTS_ART; d->name && !s; ++d) if (strcmp(d->name, name) == 0) s = d->rows;
    if (!s) return;
    static const char TONE[] = ".+#@";
    const SDL_Color c[4] = {k->th->track, k->th->muted, k->th->text, k->th->inv_fill};
    for (int t = 0; t < 4; ++t) {
        char key[64];
        snprintf(key, sizeof(key), "a%.1f %d %.40s", (double)p, t, name);
        if (!dots_have(k->r, key) && dots_open((int)(40 * p) + 2, (int)(24 * p) + 2)) {
            for (int i = 0; i < 40 * 24 && s[i]; ++i)
                if (s[i] == TONE[t]) dots_put(((float)(i % 40) + 0.5f) * p, ((float)(i / 40) + 0.5f) * p, p * (t == 0 ? 0.6f : t == 3 ? 0.96f : 0.84f));
            dots_close(k->r, key);
        }
        dots_show(k->r, key, cx - (int)(20 * p), cy - (int)(12 * p), c[t]);
    }
}

void dk_key(const dk_t *k, SDL_Rect q, const char *key, const char *label, int on) {
    int px = ui_px(21), cw = kb_keychip(NULL, k->f, k->th, 0, 0, key), ch = ui_m()->keycap_h, tw;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, DK_R, on ? DOTS_ON : k->th->surface);
    while ((tw = font_measure(k->f, label, px, FONT_SEMIBOLD)) + cw + 10 > q.w - 28 && px > 16) --px;
    if (tw > q.w - 28 - cw - 10) tw = q.w - 28 - cw - 10;
    int x = q.x + (q.w - cw - 10 - tw) / 2, cy = q.y + q.h / 2;
    kb_keychip(k->r, k->f, k->th, x, cy - ch / 2, key);
    font_draw_ellipsis(k->f, k->r, label, x + cw + 10, kb_ty(cy, px), tw + 1, px, FONT_SEMIBOLD, k->th->text);
}

void dk_empty(const dk_t *k, SDL_Rect q, const char *art, const char *title, const char *body) {
    dk_tile(k, q);
    int small = q.w < 700 || q.h < 260, w = small ? q.w - 68 : q.w * 47 / 100, px = small ? 20 : 24;
    SDL_Color none = {0, 0, 0, 0};
    dk_t dry = {NULL, k->f, k->th};
    int bh = dk_text(&dry, body, 0, 0, w, px, 7, FONT_MEDIUM, none), fits = say_lines(NULL, title, 0, 0, w, small ? 4.6f : 6.4f, 0, none);
    int th = (int)((float)((fits > 0 ? fits : 2) - 1) * 6.0f * 13 + 58), y = q.y + (q.h - th - 26 - bh) / 2;
    if (y < q.y + 24) y = q.y + 24;
    y += dk_say(k, title, q.x + 34, y, w, small ? 4.6f : 6.4f, small ? 3.4f : 4.6f, 3, k->th->text) + (small ? 34 : 46);
    dk_text(k, body, q.x + 34, y, w, px, 7, FONT_MEDIUM, k->th->muted);
    float p = (float)(q.h - 40) / 24;
    if (p > 11.4f) p = 11.4f;
    if (!small && art) dk_art(k, art, q.x + q.w - 24 - (int)(20 * p), q.y + q.h / 2, p);
}
