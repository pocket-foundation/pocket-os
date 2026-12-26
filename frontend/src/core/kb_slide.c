/* SPDX-License-Identifier: AGPL-3.0-only */
/* Focus plate slide, check mark and bar (core/kb.h, "core/kb_slide.c"). */
#include "core/kb.h"
#include "core/ui.h"

void kb_slide_jump(kb_slide_t *s) {
    if (!s) return;
    s->x.init = s->y.init = s->w.init = s->h.init = 0;
}

void kb_focus_slide_dy(SDL_Renderer *r, const theme_t *th, kb_slide_t *s, int x, int y, int w, int h, int dy) {
    if (kb_focus_suppressed()) return;
    if (!ui_console() || !s) { kb_focus_row(r, th, x, y + dy, w, h); return; }
    int ax = motion_follow(&s->x, x, MO_FOCUS), ay = motion_follow(&s->y, y, MO_FOCUS);
    int aw = motion_follow(&s->w, w, MO_FOCUS), ah = motion_follow(&s->h, h, MO_FOCUS);
    kb_focus_row(r, th, ax, ay + dy, aw, ah);
}

void kb_focus_slide(SDL_Renderer *r, const theme_t *th, kb_slide_t *s, int x, int y, int w, int h) {
    kb_focus_slide_dy(r, th, s, x, y, w, h, 0);
}

static int pic_bar_h(void) { return ui_console() ? 8 : 6; }

SDL_Rect kb_pic_rect(int x, int y, int w, int h, int room) {
    if (kb_focus_suppressed() || w <= 0) return (SDL_Rect){x, y, w, h};
    int g = ui_console() ? 14 : 10, gh = g * h / w, down = room - pic_bar_h() - 3;
    if (down < 0) down = 0;
    if (down > gh) down = gh;
    return (SDL_Rect){x - g, y - (2 * gh - down), w + 2 * g, h + 2 * gh};
}

void kb_focus_bar(SDL_Renderer *r, const theme_t *th, int x, int y, int w) {
    if (kb_focus_suppressed()) return;
    int bw = w / 2, bh = pic_bar_h();
    draw_rrect(r, x + (w - bw) / 2, y + 3, bw, bh, bh / 2, th->inv_fill);
}

/* Thick line as two triangles. */
static void stroke(SDL_Renderer *r, float x0, float y0, float x1, float y1, float t, SDL_Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = SDL_sqrtf(dx * dx + dy * dy);
    if (len <= 0.0f) return;
    float nx = -dy / len * t / 2, ny = dx / len * t / 2;
    draw_tri(r, x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, c);
    draw_tri(r, x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
    draw_disc(r, (int)(x1 + 0.5f), (int)(y1 + 0.5f), (int)(t + 0.5f), c);   /* round joint / cap */
}

void kb_check(SDL_Renderer *r, int cx, int cy, int size, SDL_Color c) {
    float s = size / 24.0f, x = (float)cx, y = (float)cy, t = 3.0f * s;
    stroke(r, x - 7 * s, y + 0.5f * s, x - 2 * s, y + 5.5f * s, t, c);
    stroke(r, x - 2 * s, y + 5.5f * s, x + 8 * s, y - 5 * s, t, c);
}

void kb_bar(SDL_Renderer *r, int x, int y, int w, int h, double frac, SDL_Color bg, SDL_Color fg) {
    if (w <= 0 || h <= 0) return;
    draw_rrect(r, x, y, w, h, h / 2, bg);
    if (frac <= 0) return;
    if (frac > 1) frac = 1;
    int fw = (int)(w * frac + 0.5);
    if (fw < h) fw = h;
    draw_rrect(r, x, y, fw, h, h / 2, fg);
}

int kb_sheet_dy(kb_sheet_t *s, int open) {
    if (!s) return 0;
    if (open && !s->was) { motion_set(&s->m, 0.0f); motion_to(&s->m, 1.0f, MO_SHEET); }
    s->was = open;
    if (!open) return 0;
    float p = motion_get(&s->m);
    return (int)(motion_dx(40) * (1.0f - (p < 0 ? 0 : p > 1 ? 1 : p)) + 0.5f);
}

float kb_sheet_veil(kb_sheet_t *s) {
    if (!s || !s->was) return 1.0f;
    float p = motion_get(&s->m);
    return p < 0 ? 0 : p > 1 ? 1 : p;
}
