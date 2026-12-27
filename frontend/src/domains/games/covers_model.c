/* SPDX-License-Identifier: AGPL-3.0-only */
/* Covers: what its first page says. The panel (how far, how long, why it waits)
 * and the rows (what to get, or what the job did, does and will do). */
#define _POSIX_C_SOURCE 200809L
#include "core/ui.h"
#include "domains/games/covers_priv.h"
#include "domains/games/games_library.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define DOT " \xC2\xB7 "
static unsigned g_seen;   /* fin_gen of the finished job whose page was read */

cov_state_t cov_state(void) {
    const art_status_t *st = art_job_status();
    const art_summary_t *s = art_job_summary();
    if (art_job_running()) return CS_RUN;
    if (art_job_exists()) return CS_HOLD;
    if (st->state == ART_DONE && (st->fin_gen != g_seen || art_job_fake())) return CS_DONE;
    if (!s->loaded) return art_job_have_roots() ? CS_LOADING : CS_NONE;
    for (int i = 0; i < s->n; ++i) if (s->sys[i].games > 0) return CS_IDLE;
    return CS_NONE;
}

void cov_done_seen(void) { g_seen = art_job_status()->fin_gen; }

typedef struct { int games, with, miss, check, fresh; } tot_t;

static tot_t totals(void) {   /* the systems that are not left out */
    const art_summary_t *s = art_job_summary();
    tot_t t = {0, 0, 0, 0, 0};
    for (int i = 0; i < s->n; ++i) {
        const art_sys_t *y = &s->sys[i];
        if (!art_included(y->folder)) continue;
        t.games += y->games; t.with += y->with_art; t.miss += y->miss; t.check += y->check; t.fresh += y->fresh;
    }
    return t;
}

int cov_to_fix(void) {
    if (art_data_ready() == 1) return art_data_count();
    tot_t t = totals();
    return t.miss + t.check;
}

/* ---- the rows ---- */

static const char *many(int n) { return n == 1 ? "" : "s"; }

static void count(char *out, size_t cap, int n, const char *after) {
    char a[24];
    art_fmt_count(a, sizeof(a), n);
    snprintf(out, cap, "%s%s", a, after);
}

static cov_row_t *add(cov_row_t *v, int *n, cov_kind_t kind, const char *folder) {
    cov_row_t *o = &v[(*n)++];
    memset(o, 0, sizeof(*o));
    o->kind = kind;
    o->bar = -1;
    o->con = folder ? art_sys_con(folder) : -1;
    if (folder) {
        snprintf(o->folder, sizeof(o->folder), "%s", folder);
        art_sys_name(folder, o->label, sizeof(o->label));
    }
    return o;
}

/* The one key for everything: only there while it would do something. */
static void go_row(cov_row_t *v, int *n) {
    int scope = art_auto_scope(NULL);
    art_est_t e = art_estimate(NULL, scope, art_pref_kinds());
    if (art_pref_scope() == ART_SCOPE_REPLACE) e = art_estimate(NULL, scope = ART_SCOPE_REPLACE, art_pref_kinds());
    if (e.games + (scope == ART_SCOPE_DETAILS ? e.details : 0) <= 0) return;
    cov_row_t *o = add(v, n, CR_GO, NULL);
    const char *l = "Get all missing covers", *s = "Covers, names and details";
    if (scope == ART_SCOPE_REPLACE) { l = "Get all covers again"; s = "Your own pictures stay"; }
    else if (scope == ART_SCOPE_DETAILS) { l = "Get missing details"; s = "Years, makers, genres and players"; }
    else if (scope == ART_SCOPE_RETRY) { l = "Look again"; s = "Not found the last time"; }
    snprintf(o->label, sizeof(o->label), "%s", l);
    snprintf(o->sub, sizeof(o->sub), "%s", s);
    count(o->val, sizeof(o->val), scope == ART_SCOPE_DETAILS ? e.details : e.games, "");
}

static void sys_row(cov_row_t *v, int *n, const art_sys_t *y) {
    cov_row_t *o = add(v, n, CR_SYS, y->folder);
    char a[24], b[24];
    int miss = y->games - y->with_art, fix = y->miss + y->check, details = art_details_wanted() && art_details_left(y) > 0;
    art_fmt_count(a, sizeof(a), y->with_art);
    art_fmt_count(b, sizeof(b), y->games);
    snprintf(o->sub, sizeof(o->sub), "%s of %s game%s", a, b, many(y->games));
    if (!art_included(y->folder)) snprintf(o->val, sizeof(o->val), "Left out");
    else if (y->fresh > 0 || (miss > 0 && fix <= 0)) count(o->val, sizeof(o->val), miss, " missing");
    else if (fix > 0) count(o->val, sizeof(o->val), fix, " to fix");   /* looked for already: pressing get again is not the way */
    else snprintf(o->val, sizeof(o->val), "%s", details ? "No details" : "Complete");
    o->todo = miss > 0 || details;
}

static void job_row(cov_row_t *v, int *n, const art_run_sys_t *y, cov_when_t w) {
    cov_row_t *o = add(v, n, CR_JOB, y->folder);
    int det = art_job_details_only(), lost = det ? y->noinfo : y->miss + y->err, neu = y->found + y->info;
    char a[24], b[24];
    o->when = w;
    if (w == CW_NEXT) {
        snprintf(o->val, sizeof(o->val), "Next");
        if (y->todo > 0) count(o->sub, sizeof(o->sub), y->todo, det ? (y->todo == 1 ? " game" : " games") : y->todo == 1 ? " cover" : " covers");
        return;
    }
    if (w == CW_NOW) {
        art_fmt_count(a, sizeof(a), y->done);
        art_fmt_count(b, sizeof(b), y->todo);
        snprintf(o->val, sizeof(o->val), "%s of %s", a, b);
        o->bar = y->todo > 0 ? (double)y->done / y->todo : 0;
        return;
    }
    if (neu + lost + y->check + y->noinfo == 0) { snprintf(o->val, sizeof(o->val), "Done"); return; }   /* done before a restart */
    count(o->val, sizeof(o->val), neu, " new");
    count(a, sizeof(a), lost, det ? " have none" : " not found");
    count(b, sizeof(b), y->check, " to check");
    snprintf(o->sub, sizeof(o->sub), "%s%s%s", lost ? a : "", lost && y->check ? DOT : "", y->check ? b : "");
    if (!o->sub[0]) snprintf(o->sub, sizeof(o->sub), "All found");
}

int cov_one(void) {
    cov_state_t cs = cov_state();
    return art_job_status()->only[0] && (cs == CS_RUN || cs == CS_HOLD || cs == CS_DONE);
}

/* A job for one system: a row with its name would say nothing new, so each finished game gets one. */
static void game_rows(cov_row_t *v, int *n) {
    static const char *const word[] = {"New", "To check", "Not found", "Details added", "No details"};
    const art_status_t *st = art_job_status();
    for (int i = st->nlog - 1; i >= 0 && i >= st->nlog - ART_LOG && *n < COV_ROWS; --i) {
        const art_log_t *g = &st->log[i % ART_LOG];
        cov_row_t *o = add(v, n, CR_GAME, NULL);
        const char *b = strrchr(g->rel, '/');
        char stem[160];
        snprintf(stem, sizeof(stem), "%.159s", b ? b + 1 : g->rel);
        char *dot = strrchr(stem, '.');
        if (dot && dot != stem) *dot = '\0';
        art_clean_title(stem, o->label, sizeof(o->label));
        snprintf(o->val, sizeof(o->val), "%s", word[g->res]);
        o->game = i;
    }
}

int cov_rows(cov_row_t *v) {
    const art_status_t *st = art_job_status();
    const art_summary_t *s = art_job_summary();
    cov_state_t cs = cov_state();
    int n = 0;
    if (cs == CS_IDLE) {
        go_row(v, &n);
        for (int c = 0; c < GAMES_CON_COUNT; ++c)   /* in the order of the shelf */
            for (int i = 0; i < s->n && n < COV_ROWS; ++i)
                if (s->sys[i].games > 0 && art_sys_con(s->sys[i].folder) == c) sys_row(v, &n, &s->sys[i]);
        for (int i = 0; i < s->n && n < COV_ROWS; ++i)
            if (s->sys[i].games > 0 && art_sys_con(s->sys[i].folder) < 0) sys_row(v, &n, &s->sys[i]);
        return n;
    }
    if (cs == CS_LOADING || cs == CS_NONE) return 0;
    int look = st->check + st->miss;
    if (cs == CS_DONE && look > 0 && !art_job_details_only()) {
        cov_row_t *o = add(v, &n, CR_LOOK, NULL);
        char a[24];
        art_fmt_count(a, sizeof(a), look);
        snprintf(o->label, sizeof(o->label), "Look at %s game%s that need%s you", a, many(look), look == 1 ? "s" : "");
        snprintf(o->sub, sizeof(o->sub), "Not found, or not sure");
    }
    if (cov_one()) { game_rows(v, &n); return n; }
    int now = -1;
    for (int i = 0; i < st->nrun; ++i) if (!strcmp(st->run[i].folder, st->system)) now = i;
    for (int i = 0; i < st->nrun && n < COV_ROWS; ++i) {
        const art_run_sys_t *y = &st->run[i];
        cov_when_t w = cs == CS_DONE || (y->todo > 0 && y->done >= y->todo) || i < now ? CW_DONE : i == now ? CW_NOW : CW_NEXT;
        job_row(v, &n, y, w);
    }
    if (st->nrun == 0 && cs != CS_DONE)   /* a job from before a restart: its list comes when it goes on */
        for (int i = 0; i < s->n && n < COV_ROWS; ++i) {
            const art_sys_t *y = &s->sys[i];
            art_run_sys_t t = {.todo = art_job_details_only() ? art_details_left(y) : y->fresh};
            if (t.todo <= 0 || (!art_included(y->folder))) continue;
            snprintf(t.folder, sizeof(t.folder), "%s", y->folder);
            job_row(v, &n, &t, CW_NEXT);
        }
    return n;
}

int cov_now(const cov_row_t *v, int n) {
    if (cov_one()) return 0;
    for (int i = 0; i < n; ++i) if (v[i].kind == CR_JOB && v[i].when != CW_DONE) return i;
    return n > 0 ? n - 1 : 0;
}

/* ---- the panel ---- */

static void fact(cov_panel_t *p, const char *k, const char *v) {
    if (p->nf >= 3) return;
    snprintf(p->f[p->nf].k, sizeof(p->f[0].k), "%s", k);
    snprintf(p->f[p->nf++].v, sizeof(p->f[0].v), "%s", v);
}

static void fact_n(cov_panel_t *p, const char *k, int n) {
    char a[24];
    art_fmt_count(a, sizeof(a), n);
    fact(p, k, a);
}

static void fact_time(cov_panel_t *p, const char *k, int secs) {
    char a[32], b[32];
    art_time_words(secs, a, sizeof(a));
    kb_sentence(b, sizeof(b), a);
    fact(p, k, b);
}

/* Why the job stands still, and what makes it go on. */
static void why_words(cov_panel_t *p) {
    const art_status_t *st = art_job_status();
    const char *w = "Paused", *n = ui_ab("Press A to go on. What you have is kept.");
    char hm[16] = "", buf[128];
    if (st->state == ART_ERROR) { w = "Stopped"; n = st->msg; }
    else switch (st->why) {
    case ART_WHY_WIFI: case ART_WHY_SLEEP: w = "No Wi-Fi"; n = "It continues automatically when Wi-Fi is back."; break;
    case ART_WHY_POWER: w = "Battery low"; n = "It continues automatically when you plug in."; break;
    case ART_WHY_HEAT:  w = "Cooling down"; n = "It continues automatically in a few minutes."; break;
    case ART_WHY_PLAY:  w = "Waiting"; n = "It goes on when you leave the game or video."; break;
    case ART_WHY_BUSY:  w = "Waiting"; n = "The cover server is busy. It tries again automatically."; break;
    case ART_WHY_UI: case ART_WHY_CMD: w = "One moment"; n = "It continues automatically."; break;
    case ART_WHY_LIST: {
        time_t t = (time_t)st->wait_until;
        struct tm tmv;
        if (localtime_r(&t, &tmv)) strftime(hm, sizeof(hm), "%H:%M", &tmv);
        snprintf(buf, sizeof(buf), "The cover server is busy. It continues automatically at %s.", hm);
        w = "Waiting"; n = buf;
        break;
    }
    default: break;
    }
    snprintf(p->big, sizeof(p->big), "%s", w);
    snprintf(p->note, sizeof(p->note), "%s", n);
}

static void job_panel(cov_panel_t *p, int run) {
    const art_status_t *st = art_job_status();
    int det = art_job_details_only(), pct = art_job_percent();
    char a[24], b[24];
    art_fmt_count(a, sizeof(a), st->done);
    art_fmt_count(b, sizeof(b), st->total);
    p->p = st->total > 0 ? (double)st->done / st->total : 0;
    if (run) {
        snprintf(p->lab, sizeof(p->lab), "Getting %s", det ? "details" : "covers");
        snprintf(p->big, sizeof(p->big), "%d%%", pct < 0 ? 0 : pct);
        if (st->total > 0) snprintf(p->sub, sizeof(p->sub), "%s of %s", a, b);
        else snprintf(p->sub, sizeof(p->sub), "Getting ready\xE2\x80\xA6");
        snprintf(p->note, sizeof(p->note), "You can leave or turn the screen off. It goes on.");
        if (st->eta_s >= 0) fact_time(p, "Time left", st->eta_s);
    } else {
        snprintf(p->lab, sizeof(p->lab), "%s %s of %s", det ? "Details" : "Covers", a, b);
        why_words(p);
    }
    fact_n(p, det ? "New details" : "New covers", det ? st->info : st->found);
    fact_n(p, det ? "Have none" : "Not found", det ? st->noinfo : st->miss + st->err);
}

static void done_panel(cov_panel_t *p) {
    const art_status_t *st = art_job_status();
    tot_t t = totals();
    int det = art_job_details_only();
    char nm[48] = "all systems";
    if (st->only[0]) art_sys_name(st->only, nm, sizeof(nm));
    snprintf(p->lab, sizeof(p->lab), "Done");
    count(p->big, sizeof(p->big), det ? st->info : st->found, " new");
    snprintf(p->sub, sizeof(p->sub), "%s for %s", det ? "Details" : "Covers", nm);
    p->p = 1;
    if (det) { fact_n(p, "Have none", st->noinfo); return; }
    fact_n(p, "Not found", st->miss + st->err);
    fact_n(p, "To check", st->check);
    fact_n(p, "Have a cover", t.with);
}

void cov_panel(cov_panel_t *p) {
    memset(p, 0, sizeof(*p));
    cov_state_t cs = cov_state();
    if (cs == CS_RUN || cs == CS_HOLD) { job_panel(p, cs == CS_RUN); return; }
    if (cs == CS_DONE) { done_panel(p); return; }
    tot_t t = totals();
    char b[24];
    snprintf(p->lab, sizeof(p->lab), "Games with a cover");
    count(p->big, sizeof(p->big), t.with, "");
    art_fmt_count(b, sizeof(b), t.games);
    snprintf(p->sub, sizeof(p->sub), "of %s", b);
    p->p = t.games > 0 ? (double)t.with / t.games : 0;
    int scope = art_pref_scope() == ART_SCOPE_REPLACE ? ART_SCOPE_REPLACE : art_auto_scope(NULL);
    art_est_t e = art_estimate(NULL, scope, art_pref_kinds());
    if (t.fresh > 0) fact_n(p, "Missing", t.fresh);
    if (e.games > 0) {
        char sz[24];
        art_fmt_bytes(sz, sizeof(sz), e.bytes);
        fact(p, "To download", sz);
    }
    if (e.games + e.details > 0) fact_time(p, "Takes", e.secs);
    snprintf(p->note, sizeof(p->note), "%s", t.games == 0 ? "Every system is left out." : e.games + e.details > 0 ? "Free. Needs Wi-Fi."
             : t.games == t.with ? "Every game has a cover." : "The rest was not found.");
}

int cov_start(app_ctx_t *ctx, const char *folder, int scope) {
    if (art_begin(ctx, folder, scope) != 0) return 0;
    g_cv.tab = CT_MAIN;
    g_cv.cur = g_cv.armed = 0;
    g_cv.scroll = -1;
    return 1;
}
