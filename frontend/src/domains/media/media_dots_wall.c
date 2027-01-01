/* SPDX-License-Identifier: AGPL-3.0-only */
/* The albums of the new Console UI: three covers across, the chosen one at full brightness, a little larger, with the
 * thin bar under it; its name, artist and songs are in the tile at the left (media_dots_side.c). */
#include "domains/media/media_dots.h"

#include <string.h>
#include <strings.h>

#define WX 328
#define WY  78
#define CW 214
#define CH 212
#define PIC 208

static int plays(const browse_group_t *g) {
    int n = 0, li = media_session_lib_index();
    const music_track_t *tr = media_session_tracks(&n);
    return li >= 0 && li < n && g->first >= 0 && g->first < n && media_session_status()->title[0] &&
           strcasecmp(tr[li].album, tr[g->first].album) == 0 && strcasecmp(tr[li].albumartist, tr[g->first].albumartist) == 0;
}

void md_wall(const dk_t *k, const browse_view_t *v) {
    static md_scroll_t sc;
    int rows = (v->cnt + 2) / 3, sel = *v->sel, sy = md_scroll(&sc, 1, sel / 3, rows, CH, DK_BOT - WY + 16), on = !kb_focus_suppressed();
    SDL_Rect old, clip = {320, WY - 8, 660, DK_BOT - WY + 8};
    SDL_bool had = SDL_RenderIsClipEnabled(k->r);
    SDL_RenderGetClipRect(k->r, &old);
    if (had) SDL_IntersectRect(&old, &clip, &clip);
    SDL_RenderSetClipRect(k->r, &clip);
    for (int pass = 0; pass < 2; ++pass)   /* the chosen one last: it lies over its neighbours' air */
        for (int i = sy / CH * 3; i < v->cnt && i / 3 * CH - sy < DK_BOT - WY; ++i) {
            int foc = i == sel && on, m = foc ? 0 : 8;
            if (foc != pass) continue;
            SDL_Rect q = {WX + i % 3 * CW + m, WY + i / 3 * CH - sy + m, PIC - 2 * m, PIC - 2 * m};
            md_cover(k, v->groups[i].first >= 0 ? v->groups[i].first : -2, q, DK_PIC_R, k->th->bg);
            if (on && !foc) md_dim(k, q);
            if (plays(&v->groups[i])) {   /* the one mark of what is on */
                SDL_Rect b = {q.x + q.w - 50, q.y + q.h - 42, 42, 34};
                draw_rrect(k->r, b.x, b.y, b.w, b.h, 10, k->th->bg);
                dots_pic(k->r, "bars", b.x + b.w / 2, b.y + b.h / 2, 2.3f, DOTS_LIVE, DOTS_CENTER);
            }
            if (foc) dk_bar(k, q.x, q.y + q.h + 3 > DK_BOT - 6 ? DK_BOT - 6 : q.y + q.h + 3, q.w);
        }
    SDL_RenderSetClipRect(k->r, had ? &old : NULL);
}
