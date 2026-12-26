/* SPDX-License-Identifier: AGPL-3.0-only */
/* Pictures for the video library: the poster next to a file, else the frame
 * where you stopped (video_thumb.c). A small texture cache on the render
 * thread and one worker that loads one picture at a time (core/job1.h): the
 * newest request goes first, so a fast scroll loads what is on screen now.
 * Nothing is decoded from the videos themselves and nothing is scanned ahead:
 * a picture is looked for the first time its row or panel is drawn. */
#include "domains/media/media_browse_priv.h"
#include "domains/media/video_player_priv.h"
#include "core/dev_mode.h"
#include "core/job1.h"

#include <stdlib.h>
#include <string.h>

#define SLOTS 14   /* rows on screen + the panel + a few behind the cursor; <= 320 x 320 each */

enum { VS_FREE = 0, VS_WANT, VS_LOADING, VS_READY, VS_NONE };
typedef struct { char path[512]; SDL_Texture *tex; int state, w, h; Uint32 stamp; } vslot_t;
typedef struct { char path[512]; uint32_t *px; int w, h; } vjob_t;

static vslot_t       g_slot[SLOTS];
static Uint32        g_clock;
static SDL_Renderer *g_r;
static unsigned      g_gen;

static void load(void *job) { vjob_t *j = job; j->px = vt_pixels(j->path, &j->w, &j->h); }
static void drop(void *job) { free(((vjob_t *)job)->px); }
static job1_t g_work = {.name = "video-thumbs", .stack = 512 * 1024, .size = sizeof(vjob_t), .run = load, .drop = drop};

static void slot_clear(vslot_t *s) {
    if (s->tex) SDL_DestroyTexture(s->tex);
    memset(s, 0, sizeof(*s));
}

static void finish(vslot_t *s, vjob_t *j) {
    s->state = VS_NONE;
    if (!j->px) return;
    const char *oldq = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
    char keep[8];
    SDL_snprintf(keep, sizeof(keep), "%s", oldq ? oldq : "0");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");   /* rows draw it smaller than it is stored */
    s->tex = SDL_CreateTexture(g_r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, j->w, j->h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, keep);
    if (s->tex && SDL_UpdateTexture(s->tex, NULL, j->px, j->w * 4) == 0) { s->state = VS_READY; s->w = j->w; s->h = j->h; }
    free(j->px);
}

static vslot_t *find(const char *path) {
    for (int i = 0; i < SLOTS; ++i) if (g_slot[i].state != VS_FREE && strcmp(g_slot[i].path, path) == 0) return &g_slot[i];
    return NULL;
}

/* Takes the finished picture, then hands the worker the newest row still waiting. */
static void pump(void) {
    vjob_t j;
    if (job1_take(&g_work, &j)) {
        vslot_t *s = find(j.path);
        if (s && s->state == VS_LOADING) finish(s, &j); else free(j.px);
    }
    if (!job1_idle(&g_work)) return;
    vslot_t *next = NULL;
    for (int i = 0; i < SLOTS; ++i)
        if (g_slot[i].state == VS_WANT && (!next || g_slot[i].stamp > next->stamp)) next = &g_slot[i];
    if (!next) return;
    memset(&j, 0, sizeof(j));
    SDL_strlcpy(j.path, next->path, sizeof(j.path));
    if (job1_submit(&g_work, &j) == 0) next->state = VS_LOADING;
}

SDL_Texture *media_vthumb(SDL_Renderer *r, const char *path, int *w, int *h) {
    if (!r || !path || !path[0] || strlen(path) >= sizeof(g_slot[0].path)) return NULL;
    if (g_r != r) { media_vthumb_shutdown(); g_r = r; }
    if (g_gen != vt_saved_gen()) {   /* a frame was saved: look again (after a video was watched) */
        g_gen = vt_saved_gen();
        for (int i = 0; i < SLOTS; ++i) if (g_slot[i].state != VS_LOADING) slot_clear(&g_slot[i]);
    }
    pump();
    vslot_t *s = find(path);
    if (!s) {
        for (int i = 0; i < SLOTS; ++i) {
            vslot_t *c = &g_slot[i];
            if (c->state == VS_LOADING) continue;
            if (!s || c->state == VS_FREE || (s->state != VS_FREE && c->stamp < s->stamp)) s = c;
            if (s->state == VS_FREE) break;
        }
        if (!s) return NULL;
        slot_clear(s);
        SDL_strlcpy(s->path, path, sizeof(s->path));
        s->state = VS_WANT;
        if (dev_snapshot_active()) {   /* snapshots draw the finished screen in one frame */
            vjob_t j;
            memset(&j, 0, sizeof(j));
            j.px = vt_pixels(path, &j.w, &j.h);
            finish(s, &j);
        }
    }
    s->stamp = ++g_clock;
    if (s->state != VS_READY) return NULL;
    if (w) *w = s->w;
    if (h) *h = s->h;
    return s->tex;
}

void media_vthumb_shutdown(void) {
    job1_stop(&g_work);
    for (int i = 0; i < SLOTS; ++i) slot_clear(&g_slot[i]);
    g_r = NULL;
}
