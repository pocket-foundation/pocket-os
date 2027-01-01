/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Game art job (docs/ux/scraper.md §6, §12.1). Owns the one pocket-scraper child
 * process: spawn, non-blocking pipe, bounded line parse per tick, pause / resume /
 * stop, the automatic pause and resume rules. Polled from
 * shell_tick() on every screen and with the screen off; in core/ because the shell
 * chrome, the Control Center, settings and the games domain all read it.
 *
 * A pause is a clean stop (SIGTERM / SIGINT) and a resume is a new spawn with
 * --resume: nothing stays resident. Nothing touches the network until the user
 * presses a key that says so; after a reboot a saved job waits for `resume`.
 *
 * Short commands (status, search, preview, fetch, set, ...) run through
 * art_cmd_* (core/art_cmd.c), one process at a time; edits pause a running
 * batch first and resume it afterwards.
 *
 * Snapshot mode: POCKET_SCRAPER_FAKE=idle|running|paused|empty|done|complete|details|... fakes
 * every state with no process, no network and no writes (core/art_fake.c).
 *
 * Two things are fetched: pictures ("art") and details (year, maker, genre,
 * players). A job of scope details / details-all looks up details only and never
 * touches a picture; missing / retry jobs with with_details also fill in details
 * for games that already have art. */

#include <stddef.h>

typedef enum {
    ART_IDLE = 0,   /* no job */
    ART_STARTING,   /* spawned, no `start` line yet */
    ART_RUNNING,
    ART_PAUSED,     /* stopped; see why */
    ART_DONE,       /* finished this session (toast shown) */
    ART_ERROR,      /* stopped with a message; resume offered */
} art_state_t;

typedef enum {
    ART_WHY_NONE = 0,
    ART_WHY_USER,     /* sticky: only the user resumes */
    ART_WHY_REBOOT,   /* saved job from an earlier boot: only the user resumes */
    ART_WHY_WIFI,     /* waiting for wi-fi */
    ART_WHY_POWER,    /* battery <= 10 %, not charging */
    ART_WHY_HEAT,     /* paused to cool down (3 min) */
    ART_WHY_PLAY,     /* a game or a video is running */
    ART_WHY_SLEEP,    /* the handheld slept; resumes once wi-fi is back */
    ART_WHY_LIST,     /* art list limit: resumes at wait_until */
    ART_WHY_BUSY,     /* server busy: resumes after a back-off */
    ART_WHY_CMD,      /* a short edit command is running */
    ART_WHY_UI,       /* the UI restarted (port): resumes by itself */
} art_why_t;

/* art kinds (pocket-scraper results::K_*) */
#define ART_K_COVER 1
#define ART_K_SNAP  2
#define ART_K_TITLE 4
#define ART_K_ALL   7u
/* DETAILS: details only, for games without them (not asked in the last 14 days).
 * DETAILS_ALL: details only, every game, asked again and replaced. */
enum { ART_SCOPE_MISSING = 0, ART_SCOPE_RETRY, ART_SCOPE_REPLACE, ART_SCOPE_DETAILS, ART_SCOPE_DETAILS_ALL };

#define ART_MAX_SYS 48
/* One system of the running job (`system` + `result` lines), for the per-system rows. */
typedef struct {
    char folder[24];
    int  todo, done, found, check, miss, err;
    int  info, noinfo;        /* details added / the database has none */
} art_run_sys_t;

/* One finished game of the job, for the page of a job on one system. */
#define ART_LOG 48
typedef enum { ART_G_FOUND = 0, ART_G_CHECK, ART_G_MISS, ART_G_INFO, ART_G_NOINFO } art_game_res_t;
typedef struct {
    art_game_res_t res;
    char folder[24], rel[256];   /* user content: kept in memory only */
} art_log_t;

typedef struct {
    art_state_t state;
    art_why_t   why;
    int  done, total, found, check, miss, err;
    char system[24];          /* ES-DE folder being worked on */
    char name[96];            /* file stem being looked up (user content) */
    char msg[128];            /* error message (lower-case) */
    long long wait_until;     /* unix time (ART_WHY_LIST) */
    art_run_sys_t run[ART_MAX_SYS];
    int  nrun;
    int  eta_s;               /* seconds left, -1 unknown (after 30 games) */
    int  scope;               /* ART_SCOPE_* of this job */
    int  planned;             /* this run told all its systems before it began (`plan` lines) */
    char only[24];            /* the one system it is for, "" = several */
    char last_folder[24], last_rel[384];   /* the game whose cover landed last */
    int  info, noinfo;        /* details added / games the database has nothing on */
    art_log_t log[ART_LOG];   /* a ring: game number i is log[i % ART_LOG] */
    int  nlog;                /* games written there so far */
    unsigned art_gen;         /* +1 per downloaded game (cover cache flush) */
    unsigned fin_gen;         /* +1 per finished / stopped run (library rescan) */
} art_status_t;

typedef struct {
    char folder[24];
    int  games, with_art, fresh, check, miss, skip, own, files, has_list;
    int  with_details;        /* games with a year or a maker; -1 = not counted (old summary) */
    int  no_info;             /* asked in the last 14 days, the database has nothing; -1 = not counted */
    unsigned long long bytes;
} art_sys_t;

typedef struct {
    int       loaded;         /* summary.tsv or a status run seen */
    int       refreshing;     /* a status run is on its way */
    int       n;
    art_sys_t sys[ART_MAX_SYS];
    unsigned  mean_bytes;     /* measured bytes per picture (0 = use the seed) */
    unsigned  rate_ms;        /* measured ms per game of the last job (0 = seed) */
    unsigned long long free_bytes;
    /* saved job (status `job` line) */
    int       job_saved, job_done, job_total, job_same_boot;
    char      job_paused_by[12];
} art_summary_t;

typedef struct {
    unsigned kinds;           /* ART_K_* */
    int      scope;           /* ART_SCOPE_* */
    int      names;           /* 0 = --no-metadata */
    int      with_details;    /* missing / retry: also details for games that have art */
    const char *systems[ART_MAX_SYS];   /* ES-DE folders; empty = all */
    int      nsystems;
    const char *exclude[ART_MAX_SYS];
    int      nexclude;
    unsigned long long est_bytes;   /* free-space check (§10.2), 0 = skip */
} art_plan_t;

/* ROM roots the games library scanned (set by the games domain on rescan). */
void art_job_set_roots(const char *const *roots, int n);
int  art_job_have_roots(void);
const char *art_job_root(int i);
/* 1 when pocket-scraper exists (or fake mode). */
int  art_job_available(void);
int  art_job_online(void);          /* 0 = this handheld has no Wi-Fi link: nothing can be looked up */
int  art_job_fake(void);

/* Every main-loop pass (shell_tick). */
void art_job_tick(void);
/* One pending toast, NULL when none; consumed. */
const char *art_job_take_toast(void);

const art_status_t  *art_job_status(void);
const art_summary_t *art_job_summary(void);
/* A job exists (running, paused, waiting or saved). */
int  art_job_exists(void);
int  art_job_running(void);
/* The job (running, paused or just done) looks up details only: no pictures. */
int  art_job_details_only(void);
/* Whole percent, -1 without a job. */
int  art_job_percent(void);
/* "paused · 412 / 2,312"-style one-line state for the Control Center / settings. */
void art_job_line(char *out, size_t cap);
/* Settings row value: the job line, else "1,840 / 2,312" (games with art), else "". */
void art_job_value(char *out, size_t cap);
/* Waiting reason copy (§6.3), "" when running. */
const char *art_job_why_text(void);

/* Spawns `status` (no network). Draws summary.tsv at once when not loaded yet. */
void art_job_refresh_summary(void);

/* Checks (§5.2) then spawns. 0, or -1 + message. */
int  art_job_start(const art_plan_t *p, char *err, size_t cap);
void art_job_pause(void);                    /* by the user (sticky) */
int  art_job_resume(char *err, size_t cap);  /* by the user */
void art_job_stop(void);                     /* by the user: job forgotten, art kept */
/* System holds (balanced by the caller's edge): game / video running. */
void art_job_hold_play(int on);
/* Before a suspend: stop the child before Wi-Fi goes down (blocks <= 2 s). */
void art_job_before_sleep(void);
void art_job_after_wake(void);
/* UI shutdown (port hand-over, quit): stop and wait. */
void art_job_shutdown(void);

/* One game, now (core/art_one.c): details asked again and replaced, the cover
 * kept; with get_art also its missing art. Runs on any screen; the answer comes
 * as a toast ("details added", "no details exist for this game"). 0, or -1 + message. */
int  art_one_start(const char *folder, const char *rel, int get_art, char *err, size_t cap);
int  art_one_busy(void);

/* Splits a TAB line in place; returns the field count (<= max). */
int  art_split(char *line, char **f, int max);
/* Thousands separators: 2312 -> "2,312". */
void art_fmt_count(char *out, size_t cap, long long n);
/* Bytes as "18 MB", "1.2 GB". */
void art_fmt_bytes(char *out, size_t cap, unsigned long long b);
