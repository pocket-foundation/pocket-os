/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pictures of Music and Video in the new Console UI: covers, posters and the grey plates that stand in for them, with
 * round corners, from the same caches as before (media_artwork.c, media_vthumb.c). */
#include "domains/media/media_dots.h"
#include "domains/media/media_library.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

void md_plus(const dk_t *k, int cx, int cy, float p, SDL_Color c) {
    char key[24];
    snprintf(key, sizeof(key), "md+%.1f", (double)p);
    if (!dots_have(k->r, key) && dots_open((int)(8 * p) + 2, (int)(8 * p) + 2)) {
        for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x)
            if ((x == 3 || x == 4) || (y == 3 || y == 4)) dots_put(((float)x + 0.5f) * p, ((float)y + 0.5f) * p, p * 0.88f);
        dots_close(k->r, key);
    }
    dots_show(k->r, key, cx - (int)(4 * p), cy - (int)(4 * p), c);
}

void md_plate(const dk_t *k, const char *pic, SDL_Rect q, int rad, SDL_Color behind) {
    (void)behind;
    draw_rrect(k->r, q.x, q.y, q.w, q.h, rad, k->th->surface_2);
    int s = q.w < q.h ? q.w : q.h, cx = q.x + q.w / 2, cy = q.y + q.h / 2;
    float p = s > 200 ? 13.0f : (float)s / 24.0f;
    if (p < 2.0f) p = 2.0f;
    if (strcmp(pic, "plus") == 0) md_plus(k, cx, cy, p, k->th->text);
    else dots_pic(k->r, pic, cx, cy, p, k->th->muted, DOTS_CENTER);
}

/* t (w x h) fills q, the middle of it. */
static void fill(const dk_t *k, SDL_Texture *t, int w, int h, SDL_Rect q, int rad, SDL_Color behind) {
    SDL_Rect s = {0, 0, w, h};
    if ((long)w * q.h > (long)h * q.w) { s.w = (int)((long)h * q.w / q.h); s.x = (w - s.w) / 2; }
    else { s.h = (int)((long)w * q.h / q.w); s.y = (h - s.h) / 2; }
    SDL_RenderCopy(k->r, t, &s, &q);
    dots_round(k->r, q, rad, behind);
}

void md_cover(const dk_t *k, int lib_idx, SDL_Rect q, int rad, SDL_Color behind) {
    int size = q.w > 216 ? MEDIA_ART_BIG : MEDIA_ART_MID, w = 0, h = 0;
    SDL_Texture *t = lib_idx >= 0 ? media_art_lib(k->r, lib_idx, size) : lib_idx == -1 ? media_art_now(k->r, size) : NULL;
    if (t && SDL_QueryTexture(t, NULL, NULL, &w, &h) == 0 && w > 0 && h > 0) fill(k, t, w, h, q, rad, behind);
    else if (lib_idx == -1 && media_art_loading()) draw_rrect(k->r, q.x, q.y, q.w, q.h, rad, k->th->surface);
    else md_plate(k, "note", q, rad, behind);
}

void md_video(const dk_t *k, const char *path, SDL_Rect q, int rad, SDL_Color behind) {
    int w = 0, h = 0;
    SDL_Texture *t = media_vthumb(k->r, path, &w, &h);
    if (t && w > 0 && h > 0) fill(k, t, w, h, q, rad, behind);
    else md_plate(k, "tv", q, rad, behind);
}

void md_dim(const dk_t *k, SDL_Rect q) {
    SDL_BlendMode old;
    SDL_Color b = k->th->bg;
    SDL_GetRenderDrawBlendMode(k->r, &old);
    SDL_SetRenderDrawBlendMode(k->r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(k->r, b.r, b.g, b.b, ui_light() ? 51 : 97);
    SDL_RenderFillRect(k->r, &q);
    SDL_SetRenderDrawBlendMode(k->r, old);
}

const char *md_state(int is_music) {
    if (is_music) return media_session_status()->playing ? "Playing" : "Paused";
    return media_video_stopped() ? "Stopped" : media_prefs_get()->video_playing ? "Playing" : "Paused";
}

void md_pos(int sec, char *b, size_t cap) {
    if (sec > 0) media_fmt_short(sec, b, cap); else snprintf(b, cap, "0:00");
}

void md_long(int sec, char *b, size_t cap) {
    int m = (sec + 30) / 60;
    if (m < 1) snprintf(b, cap, "%d s", sec);
    else if (m < 60) snprintf(b, cap, "%d min", m);
    else snprintf(b, cap, "%d h %02d min", m / 60, m % 60);
}

int md_scroll(md_scroll_t *s, unsigned key, int sel, int cnt, int pitch, int view) {
    int rows = (view + pitch / 8) / pitch, top = sel - rows / 2;
    if (top > cnt - rows) top = cnt - rows;
    if (top < 0) top = 0;
    if (!s->init || s->key != key) { motion_set(&s->mo, (float)(top * pitch)); s->key = key; s->init = 1; }
    return motion_follow(&s->mo, top * pitch, MO_SCROLL);
}
