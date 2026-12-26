/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pictures for music and video rows of recent activity (core/recents.h
 * recents_art): a song gets its album art (the library entry with the same
 * title and artist, through the album-art cache), a video its poster or the
 * frame where you stopped (video_thumb.c). */
#include "domains/media/media_session.h"
#include "domains/media/media_screen.h"
#include "domains/media/video_player_priv.h"
#include "core/recents.h"

#include <SDL.h>
#include <string.h>

static int lib_index(const recent_item_t *it) {
    static char title[64], artist[80];
    static int gen = -1, idx = -1;
    int g = media_session_status()->gen;
    if (g == gen && strcmp(title, it->title) == 0 && strcmp(artist, it->sub) == 0) return idx;
    gen = g;
    snprintf(title, sizeof(title), "%s", it->title);
    snprintf(artist, sizeof(artist), "%s", it->sub);
    int n = 0;
    const music_track_t *tr = media_session_tracks(&n);
    idx = -1;
    for (int i = 0; i < n && idx < 0; ++i)
        if (strncmp(tr[i].title, it->title, sizeof(it->title) - 1) == 0 &&
            strncmp(tr[i].artist, it->sub, sizeof(it->sub) - 1) == 0) idx = i;
    return idx;
}

SDL_Texture *media_recent_art(SDL_Renderer *r, const recent_item_t *it) {
    if (it->cat == REC_VIDEO) return video_thumb_tex(r, it->path);
    if (it->cat != REC_MUSIC) return NULL;
    const music_status_t *ms = media_session_status();
    if (ms->title[0] && strncmp(ms->title, it->title, sizeof(it->title) - 1) == 0) {
        SDL_Texture *t = media_art_now(r, MEDIA_ART_BIG);
        if (t) return t;
    }
    int i = lib_index(it);
    return i >= 0 ? media_art_lib(r, i, MEDIA_ART_BIG) : NULL;
}
