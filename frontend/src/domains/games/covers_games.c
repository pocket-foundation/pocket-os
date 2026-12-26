/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers: the small pictures beside the games of a job. Own copies, because the picture cache is emptied with every
 * cover that lands and the list would flicker. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/covers_priv.h"
#include "core/ui.h"
#include "domains/games/games_cover.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define PX    96
#define SLOTS 16   /* more than the rows on the screen */
static struct { int game; unsigned fin; int done; Uint32 at; SDL_Texture *t; char path[700]; } g_pic[SLOTS];

int cov_cover_path(const char *folder, const char *rel, char *out, size_t cap) {
    static const char *const ex[] = {"jpg", "png", "jpeg"};
    char stem[400];
    snprintf(stem, sizeof(stem), "%s", rel);
    char *dot = strrchr(stem, '.');
    if (dot && !strchr(dot, '/')) *dot = '\0';
    for (int k = 0; k < 8 && art_job_root(k); ++k)
        for (int i = 0; i < 3; ++i) {
            snprintf(out, cap, "%s/../ES-DE/downloaded_media/%s/covers/%s.%s", art_job_root(k), folder, stem, ex[i]);
            if (access(out, R_OK) == 0) return 1;
        }
    return 0;
}

void cov_games_free(void) {
    for (int i = 0; i < SLOTS; ++i) if (g_pic[i].t) SDL_DestroyTexture(g_pic[i].t);
    memset(g_pic, 0, sizeof(g_pic));
}

static void take(SDL_Renderer *r, int s) {   /* done = 1 with a picture, -1 without */
    SDL_Texture *t = g_pic[s].path[0] ? games_cover_get_file(r, g_pic[s].path) : NULL;
    int w = 0, h = 0;
    if (!t) { if (!g_pic[s].path[0] || SDL_GetTicks() - g_pic[s].at > 6000u) g_pic[s].done = -1; return; }   /* not decoded yet, or it never will be */
    if (!g_pic[s].t) g_pic[s].t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, PX, PX);
    if (!g_pic[s].t || SDL_QueryTexture(t, NULL, NULL, &w, &h) != 0 || w <= 0 || h <= 0) { g_pic[s].done = -1; return; }
    SDL_Texture *old = SDL_GetRenderTarget(r);
    int m = w > h ? w : h;
    SDL_Rect clip;
    SDL_RenderGetClipRect(r, &clip);
    SDL_SetTextureBlendMode(g_pic[s].t, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(r, g_pic[s].t);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);
    SDL_RenderCopy(r, t, NULL, &(SDL_Rect){(PX - w * PX / m) / 2, (PX - h * PX / m) / 2, w * PX / m, h * PX / m});
    SDL_SetRenderTarget(r, old);
    if (clip.w > 0) SDL_RenderSetClipRect(r, &clip);
    g_pic[s].done = 1;
}

void cov_game_thumb(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect q, int rad, int game) {
    const theme_t *th = app_theme(ctx);
    const art_status_t *st = art_job_status();
    const art_log_t *g = &st->log[game % ART_LOG];
    int s = game % SLOTS, has = g->res == ART_G_FOUND || g->res == ART_G_INFO || g->res == ART_G_NOINFO;
    if (g_pic[s].game != game + 1 || g_pic[s].fin != st->fin_gen) {   /* another game, or another job */
        g_pic[s].game = game + 1;
        g_pic[s].fin = st->fin_gen;
        g_pic[s].done = 0;
        g_pic[s].at = SDL_GetTicks();
        if (!has || !cov_cover_path(g->folder, g->rel, g_pic[s].path, sizeof(g_pic[s].path))) g_pic[s].path[0] = '\0';
    }
    if (!g_pic[s].done) take(r, s);
    draw_rrect(r, q.x, q.y, q.w, q.h, rad, th->surface_2);
    int in = rad / 3, px = q.h / 2;
    if (g_pic[s].done == 1) SDL_RenderCopy(r, g_pic[s].t, NULL, &(SDL_Rect){q.x + in, q.y + in, q.w - 2 * in, q.h - 2 * in});
    else if (!has) font_draw_center(app_font(ctx), r, "?", q.x + q.w / 2, kb_ty(q.y + q.h / 2, px), px, FONT_SEMIBOLD, th->muted);
}
