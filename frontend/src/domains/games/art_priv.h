/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Covers, the part below the app itself (covers_app.c): saved choices and
 * estimates (art_plan.c), what is missing (art_details.c), the games that wait
 * for the user (art_data.c), the fix sheet and its search (art_fix*.c) and
 * scraper.conf (art_conf.c). The job is core/art_job.c. Pictures come from
 * libretro-thumbnails, names and details from libretro-database: no account. */

#include <SDL.h>
#include "core/art_job.h"
#include "core/art_cmd.h"
#include "core/kb.h"
#include "core/screen.h"

/* ---- art_plan.c: saved choices, include toggles, estimate ---- */
/* games: looked up for art; details: looked up for details only (they have art). */
typedef struct { int games; unsigned long long bytes; int secs; int details; } art_est_t;
unsigned    art_pref_kinds(void);          /* ART_K_* (box art by default) */
int         art_pref_scope(void);
void        art_pref_set(unsigned kinds, int scope);
/* Which picture the wall shows first: 0 box art, 1 screenshot, 2 title screen. */
int         art_pref_cover(void);
void        art_pref_set_cover(int kind);
int         art_included(const char *folder);
void        art_set_included(const char *folder, int on);
/* Estimate for the included systems (folder NULL) or one system. */
art_est_t   art_estimate(const char *folder, int scope, unsigned kinds);
void        art_time_words(int secs, char *out, size_t cap);           /* "about 14 min" */
/* Fills a plan for the saved choices; folder NULL = every included system. */
void        art_make_plan(art_plan_t *p, const char *folder, int scope);
/* Plain system name ("Game Boy Advance"); console index or -1. */
void        art_sys_name(const char *folder, char *out, size_t cap);
int         art_sys_con(const char *folder);
/* Hands the games library's ROM roots to core/art_job (scans the library once). */
void        art_sync_roots(void);
/* Starts a job for `folder` (NULL = included systems). 0 started, -1 a toast said why not. */
int         art_begin(app_ctx_t *ctx, const char *folder, int scope);

/* ---- art_details.c: what is known about details, and the words for it ---- */
/* 1 when a detail (year and maker, genre, players) is switched on. */
int         art_details_wanted(void);
/* Games of one system still to ask for details, -1 = not counted yet. */
int         art_details_left(const art_sys_t *y);
/* Over one system (folder), the picked systems (NULL, picked 1) or all of them:
 * games to ask (-1 = not counted), games the database has nothing on, games in all. */
void        art_details_totals(const char *folder, int picked, int *left, int *none, int *games);
/* What one press should get there: ART_SCOPE_MISSING (covers not looked for yet, and
 * details), ART_SCOPE_DETAILS when only details are missing, else ART_SCOPE_RETRY ("look again"). */
int         art_auto_scope(const char *folder);
/* "96 missing" / "120 without details" / "Nothing missing". */
void        art_missing_words(const char *folder, char *out, size_t cap);

/* Fix-sheet data for a library game (wall: "fix art or name"). */
typedef struct art_game art_game_t;
void        art_game_from_rom(int con, int idx, art_game_t *g);

/* ---- art_data.c: the games of every system that wait for the user, read off-thread ---- */
enum { AST_NEW = 0, AST_FOUND, AST_CHECK, AST_MISS, AST_MANUAL, AST_OWN, AST_ERROR };
#define ARF_REGION 1
#define ARF_VERSION 2
#define ARF_SKIP 4
#define ARF_NAME_USER 8
#define ARF_PENDING 16
void        art_data_load(void);     /* starts the worker (needs the summary) */
void        art_data_reload(void);   /* only when it was loaded */
void        art_data_free(void);
int         art_data_ready(void);    /* 1 loaded, 0 loading, -1 not asked for */
int         art_data_count(void);
int         art_data_state(int i);   /* AST_CHECK (there is a suggestion) or AST_MISS */
int         art_data_con(int i);
const char *art_data_folder(int i);
const char *art_data_stem(int i);    /* file name without its ending (user content) */
const char *art_data_guess(int i);   /* the suggestion's full name, "" = none */
const char *art_data_image(int i);   /* its picture's path, "" = none */
void        art_data_game(int i, art_game_t *g);
void        art_data_drop(const char *folder, const char *rel);   /* that game is settled */

/* ---- art_fix.c / art_fix_draw.c: fix sheet over any screen ---- */
struct art_game {
    char folder[24];
    char rel[384];
    char stem[160];
    char title[128];
    char art[160];
    char image[512];
    int  state, flags, has_list;
};
void        art_fix_open(const art_game_t *g);
void        art_fix_search(const art_game_t *g);   /* straight to its search; B leaves it again */
int         art_fix_is_open(void);
const char *art_reason(int state, int flags);      /* "Same name", "Other region" */
/* A file or list name as people say it: no tags, no version words. */
void        art_clean_title(const char *stem, char *out, size_t cap);
void        art_fix_close(void);
/* Returns 1 when an edit landed (caller refreshes its list / covers). */
int         art_fix_action(app_ctx_t *ctx, input_action_t act);
void        art_fix_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *art_fix_hint(void);
int         art_fix_poll(app_ctx_t *ctx);   /* command results; 1 = an edit landed */

/* ---- art_conf.c: scraper.conf (region, matching, details) ---- */
#define ART_D_NAMES   1u
#define ART_D_TIDY    2u
#define ART_D_DATE    4u
#define ART_D_GENRE   8u
#define ART_D_PLAYERS 16u
#define ART_D_ALL     31u
typedef struct {
    char region[24];      /* us,eu,wor,jp in the preferred order */
    int  hash, ask_unsure;
    unsigned details;     /* ART_D_* */
} art_conf_t;
const art_conf_t *art_conf(void);
void        art_conf_reload(void);
void        art_conf_set(const char *key, const char *val);
void        art_conf_set_details(unsigned mask);
/* One muted line for sheets. */
#define ART_SOURCE_LINE "Covers and details from libretro \xC2\xB7 free \xC2\xB7 needs Wi-Fi"

/* ---- shared drawing ---- */
/* Art box w x h at (x, y): texture letterboxed, else a placeholder tile + note. */
void art_draw_box(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h, SDL_Texture *t, const char *note);
/* Dialog panel {192, 214, 640, 340} with title, body and two keys; sel 0/1. */
void art_dialog(app_ctx_t *ctx, SDL_Renderer *r, const char *title, const char *body,
                const char *k0, kb_key_style_t s0, const char *k1, kb_key_style_t s1, int sel);
