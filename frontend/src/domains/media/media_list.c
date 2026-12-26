/* SPDX-License-Identifier: AGPL-3.0-only */
/* Animated media list viewport (media_ui.h): the focus fill follows the cursor
 * (MO_FOCUS) and the rows follow the scroll offset (MO_SCROLL). Rows are drawn
 * unfocused, then the fill, then the rows under the fill again with focused
 * colours clipped to it, so console ui's inverse text stays readable while the
 * fill slides. At rest the picture equals a plain "focused row" draw. */
#include "domains/media/media_ui.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "core/kb_form.h"

static SDL_Rect clip_and(SDL_Renderer *r, SDL_Rect want, int *had, SDL_Rect *old) {
    *had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, old);
    if (*had) SDL_IntersectRect(old, &want, &want);
    SDL_RenderSetClipRect(r, &want);
    return want;
}

static void clip_restore(SDL_Renderer *r, int had, const SDL_Rect *old) {
    if (had) SDL_RenderSetClipRect(r, old); else SDL_RenderSetClipRect(r, NULL);
}

void media_list_draw(app_ctx_t *ctx, SDL_Renderer *r, media_list_mo_t *mo, const media_list_t *l,
                     media_row_fn fn, void *u) {
    const theme_t *th = app_theme(ctx);
    int pitch = l->row_h + l->gap;
    if (l->cnt <= 0 || pitch <= 0) return;
    if (!mo->init || mo->key != l->key) {   /* another list: no slide from the old one */
        motion_set(&mo->fill, (float)(l->sel * pitch));
        motion_set(&mo->scroll, (float)(l->top * pitch));
        mo->key = l->key; mo->init = 1;
    }
    int sy = motion_follow(&mo->scroll, l->top * pitch, MO_SCROLL);
    int fy = motion_follow(&mo->fill, l->sel * pitch, MO_FOCUS);
    int had; SDL_Rect old;
    SDL_Rect box = {l->x - 8, l->y, l->w + 16, l->h};
    box = clip_and(r, box, &had, &old);
    int first = sy / pitch, last = (sy + l->h) / pitch;
    if (first < 0) first = 0;
    for (int i = first; i <= last && i < l->cnt; ++i) {
        int ry = l->y + i * pitch - sy;
        if (l->surface) kb_row(r, th, l->x, ry, l->w, l->row_h, 0);
        fn(ctx, r, i, l->x, ry, l->w, l->row_h, 0, u);
    }
    if (l->sel >= 0 && l->sel < l->cnt && !kb_focus_suppressed()) {
        int fill_y = l->y + fy - sy;
        kb_focus_row(r, th, l->x, fill_y, l->w, l->row_h);
        SDL_Rect fr = {l->x, fill_y, l->w, l->row_h};
        if (SDL_IntersectRect(&box, &fr, &fr)) {
            SDL_RenderSetClipRect(r, &fr);
            for (int i = first; i <= last && i < l->cnt; ++i) {
                int ry = l->y + i * pitch - sy;
                if (ry + l->row_h <= fill_y || ry >= fill_y + l->row_h) continue;
                fn(ctx, r, i, l->x, ry, l->w, l->row_h, 1, u);
            }
        }
    }
    clip_restore(r, had, &old);
}

/* Static focused row helper used by sheets: kb_row for console (surface rows),
 * focus fill only for modern (today's look). */
void media_row_bg(SDL_Renderer *r, const theme_t *th, int x, int y, int w, int h, int foc) {
    kb_list_row(r, th, x, y, w, h, foc);
}

/* Console icon tile: surface_2 tile + text glyph, inverse on a focused row. */
void media_icon_tile(SDL_Renderer *r, const theme_t *th, int icon, int x, int y, int foc) {
    const ui_metrics_t *m = ui_m();
    int inv = kb_row_focused(foc);
    draw_rrect(r, x, y, m->icon_tile, m->icon_tile, 14, inv ? th->inv_fg : th->surface_2);
    sprite_icon(r, icon, m->icon_px, x + m->icon_tile / 2, y + m->icon_tile / 2, inv ? th->inv_fill : th->text);
}
