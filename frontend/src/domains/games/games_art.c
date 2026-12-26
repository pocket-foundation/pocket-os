/* SPDX-License-Identifier: AGPL-3.0-only */
/* Games wall <-> covers glue (games_art.h). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_art.h"
#include "domains/games/art_priv.h"
#include "domains/games/covers_app.h"
#include "domains/games/covers_priv.h"
#include "domains/games/games_cover.h"
#include "domains/games/games_library.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <string.h>

static unsigned g_art_seen, g_fin_seen;
static Uint32   g_flushed;

int games_art_bg(int game_running) {
    art_job_hold_play(game_running || (media_session_video_active() && media_session_now_playing()));
    const art_status_t *st = art_job_status();
    Uint32 now = SDL_GetTicks();
    int fin = st->fin_gen != g_fin_seen;
    if ((st->art_gen != g_art_seen && now - g_flushed > 2000u) || fin) {   /* covers pop in */
        if (st->art_gen != g_art_seen) games_cover_flush();
        g_art_seen = st->art_gen;
        g_flushed = now;
    }
    g_fin_seen = st->fin_gen;
    return fin;
}

void games_art_option(app_ctx_t *ctx, gopt_t o, int con, const wall_ref_t *focused) {
    const char *folder = con >= 0 ? games_lib_console(con)->folder : NULL;
    if (o == GOPT_FIX && focused) {
        art_game_t g;
        art_game_from_rom(focused->con, focused->idx, &g);
        art_fix_open(&g);
    } else if (o == GOPT_COVERS_SYS && folder) {
        covers_open_system(ctx, folder);
    } else if (o == GOPT_COVERS) {
        covers_open(ctx);
    }
}

int  games_art_overlay_open(void) { return art_fix_is_open(); }
void games_art_overlay_action(app_ctx_t *ctx, input_action_t act) { art_fix_action(ctx, act); }
const char *games_art_overlay_hint(void) { return art_fix_hint(); }

void games_art_overlay_render(app_ctx_t *ctx, SDL_Renderer *r) {
    art_fix_poll(ctx);
    art_fix_render(ctx, r);
}

const char *games_art_meta(void) {
    static char m[48];
    if (!art_job_running()) return NULL;
    char a[16], b[16];
    const art_status_t *st = art_job_status();
    art_fmt_count(a, sizeof(a), st->done);
    art_fmt_count(b, sizeof(b), st->total);
    snprintf(m, sizeof(m), "%s %s / %s", art_job_details_only() ? "Details" : "Covers", a, b);
    return m;
}

void games_art_pane_words(char *out, size_t cap) {
    char a[24], b[24];
    int with = 0, all = 0;
    const art_summary_t *s = art_job_summary();
    const art_status_t *st = art_job_status();
    for (int i = 0; i < s->n; ++i) if (art_included(s->sys[i].folder)) { with += s->sys[i].with_art; all += s->sys[i].games; }
    art_fmt_count(a, sizeof(a), art_job_exists() ? st->done : with);
    art_fmt_count(b, sizeof(b), art_job_exists() ? st->total : all);
    if (art_job_exists()) snprintf(out, cap, "%s \xC2\xB7 %s of %s", art_job_running() ? "Getting them now" : "Paused", a, b);
    else if (all > 0) snprintf(out, cap, "%s of %s games have a cover", a, b);
    else snprintf(out, cap, "Get covers, names and details for your games");
}

void games_art_shutdown(void) { art_fix_close(); art_data_free(); cov_draw_shutdown(); art_job_shutdown(); }
