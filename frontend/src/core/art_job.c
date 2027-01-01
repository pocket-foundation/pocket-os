/* SPDX-License-Identifier: AGPL-3.0-only */
/* Game art job runner: lifecycle, pause / resume rules (docs/ux/scraper.md §6.1). */
#define _POSIX_C_SOURCE 200809L
#include "core/art_priv.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/idle.h"
#include "core/sys_hw.h"
#include "platform/platform.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>

art_status_t  g_art_st;
art_summary_t g_art_sum;

static art_proc_t g_job = {0, -1, {0}, 0, -1, 0};
static char   g_roots[8][512];
static int    g_want_sum;           /* count again once the running command is done */
static int    g_nroots, g_hold_play, g_stop_pending, g_busy_tries, g_auto_toast;
static unsigned g_toasted;          /* bit per art_why_t: toast shown this job */
static char   g_toast[160];
static Uint32 g_tick_ms, g_retry_at, g_heat_until, g_hot_since, g_woke_at, g_t0;
static int    g_done0;              /* done count when this process started */

static int handheld(void) { return sys_hw_is_handheld(); }
static int wifi_ok(void) { return !handheld() || sys_hw_wifi_state() == 1; }
static int batt_low(int pct_limit) {
    int pct = -1, chg = 0;
    sys_hw_get_battery(&pct, &chg);
    return handheld() && pct >= 0 && pct <= pct_limit && !sys_hw_charger_present();
}

int art_job_fake(void) {
    const char *f = getenv("POCKET_SCRAPER_FAKE");
    return dev_snapshot_active() && f && f[0];
}
int art_job_available(void) { return art_job_fake() || art_proc_bin() != NULL; }
int art_job_online(void) { return art_job_fake() ? g_art_st.why != ART_WHY_WIFI : wifi_ok(); }
void art_toast(const char *msg) { snprintf(g_toast, sizeof(g_toast), "%s", msg); }
const char *art_job_take_toast(void) {
    static char out[160];
    if (!g_toast[0]) return NULL;
    snprintf(out, sizeof(out), "%s", g_toast);
    g_toast[0] = '\0';
    return out;
}
const art_status_t  *art_job_status(void)  { return &g_art_st; }
const art_summary_t *art_job_summary(void) { return &g_art_sum; }
int  art_job_running(void) { return g_art_st.state == ART_RUNNING || g_art_st.state == ART_STARTING; }
int  art_job_details_only(void) { return g_art_st.scope >= ART_SCOPE_DETAILS; }
int  art_job_exists(void) { return art_job_running() || g_art_st.state == ART_PAUSED || g_art_st.state == ART_ERROR; }
int  art_job_have_roots(void) { return g_nroots > 0; }
const char *art_job_root(int i) { return (i >= 0 && i < g_nroots) ? g_roots[i] : NULL; }
int  art_job_percent(void) {
    if (!art_job_exists()) return -1;
    return g_art_st.total > 0 ? g_art_st.done * 100 / g_art_st.total : 0;
}
void art_job_note_result(int found) { if (found) ++g_art_st.art_gen; }

/* Saved job.txt (read only): a job of this boot paused by the system resumes by itself. */
static void read_saved_job(void) {
    char p[600], line[256], boot[64] = "", mine[64] = "", by[16] = "";
    if (art_card_path(p, sizeof(p), "job.txt") != 0) return;
    FILE *fp = fopen(p, "r");
    if (!fp) return;
    art_status_t *st = &g_art_st;
    while (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq++ = '\0';
        if (!strcmp(line, "done")) st->done = atoi(eq);
        else if (!strcmp(line, "total")) st->total = atoi(eq);
        else if (!strcmp(line, "found")) st->found = atoi(eq);
        else if (!strcmp(line, "check")) st->check = atoi(eq);
        else if (!strcmp(line, "miss")) st->miss = atoi(eq);
        else if (!strcmp(line, "info")) st->info = atoi(eq);
        else if (!strcmp(line, "noinfo")) st->noinfo = atoi(eq);
        else if (!strcmp(line, "scope")) st->scope = !strcmp(eq, "details") ? ART_SCOPE_DETAILS : !strcmp(eq, "details-all") ? ART_SCOPE_DETAILS_ALL : ART_SCOPE_MISSING;
        else if (!strcmp(line, "systems")) snprintf(st->only, sizeof(st->only), "%.23s", strchr(eq, ',') ? "" : eq);
        else if (!strcmp(line, "boot_id")) snprintf(boot, sizeof(boot), "%s", eq);
        else if (!strcmp(line, "paused_by")) snprintf(by, sizeof(by), "%s", eq);
        else if (!strcmp(line, "wait_until")) st->wait_until = atoll(eq);
        else if (!strcmp(line, "current_system")) snprintf(st->system, sizeof(st->system), "%s", eq);
    }
    fclose(fp);
    FILE *b = fopen("/proc/sys/kernel/random/boot_id", "r");
    if (b) { if (fgets(mine, sizeof(mine), b)) mine[strcspn(mine, "\r\n")] = '\0'; fclose(b); }
    int same = boot[0] && !strcmp(boot, mine);
    st->state = ART_PAUSED;
    if (!same) st->why = ART_WHY_REBOOT;
    else if (!strcmp(by, "list")) st->why = ART_WHY_LIST;
    else if (!strcmp(by, "system") || !strcmp(by, "ui") || !strcmp(by, "none")) st->why = ART_WHY_UI;
    else st->why = ART_WHY_USER;
}

void art_job_set_roots(const char *const *roots, int n) {
    int changed = n != g_nroots;
    for (int i = 0; i < n && i < 8; ++i)
        if (i >= g_nroots || strcmp(g_roots[i], roots[i])) changed = 1;
    if (!changed) return;
    g_nroots = 0;
    for (int i = 0; i < n && i < 8; ++i) snprintf(g_roots[g_nroots++], sizeof(g_roots[0]), "%s", roots[i]);
    if (art_job_fake()) { art_fake_init(); return; }
    art_summary_load_file();
    if (g_art_st.state == ART_IDLE) read_saved_job();
}

void art_job_refresh_summary(void) {
    if (art_job_fake()) { art_fake_init(); return; }
    if (!g_art_sum.loaded) art_summary_load_file();
    if (!g_nroots || art_cmd_busy(ART_CMD_STATUS)) return;
    if (art_cmd_busy(0)) { g_want_sum = 1; return; }   /* a waiting command is replaced by a new one: never push out an edit */
    g_want_sum = 0;
    static const char *a[] = {"status", NULL}, *dry[] = {"status", "--dry-run", NULL};   /* snapshots write nothing */
    if (art_cmd_start(ART_CMD_STATUS, 0, dev_snapshot_active() ? dry : a) == 0) g_art_sum.refreshing = 1;
}

static int spawn_run(const char *const *args, char *err, size_t cap) {
    if (art_proc_spawn(&g_job, args, err, cap) != 0) return -1;
    art_status_t *st = &g_art_st;
    st->state = ART_STARTING;
    st->why = ART_WHY_NONE;
    st->msg[0] = '\0';
    st->wait_until = 0;
    st->eta_s = -1;
    g_t0 = SDL_GetTicks();
    g_done0 = -1;
    g_stop_pending = 0;
    return 0;
}

static int checks(char *err, size_t cap) {
    if (art_job_fake() || (dev_snapshot_active() && !getenv("POCKET_SCRAPER")))   /* scripts/test-covers.sh names its own helper */
        { snprintf(err, cap, "Downloads are off in snapshot mode"); return -1; }
    if (!art_proc_bin()) { snprintf(err, cap, "Covers are not part of this build"); return -1; }
    if (art_job_running() || art_proc_alive(&g_job)) { snprintf(err, cap, "Already getting covers"); return -1; }
    if (!g_nroots) { snprintf(err, cap, "No games found on the card"); return -1; }
    if (!wifi_ok()) { snprintf(err, cap, "Connect to Wi-Fi first"); return -1; }
    if (handheld() && !clock_valid()) { snprintf(err, cap, "Set the date and time first"); return -1; }
    if (batt_low(15)) { snprintf(err, cap, "Battery is low. Plug in to get covers"); return -1; }
    return 0;
}

int art_job_start(const art_plan_t *p, char *err, size_t cap) {
    if (checks(err, cap) != 0) return -1;
    struct statvfs sv;   /* §10.2: estimate x 1.2 + 50 MB */
    if (p->est_bytes && statvfs(g_roots[0], &sv) == 0) {
        unsigned long long fr = (unsigned long long)sv.f_bavail * sv.f_frsize, need = p->est_bytes * 6 / 5 + 50000000ull;
        if (fr < need) {
            char a[24], b[24];
            art_fmt_bytes(a, sizeof(a), p->est_bytes);
            art_fmt_bytes(b, sizeof(b), fr);
            snprintf(err, cap, "Not enough space on the card: needs about %s, %s free", a, b);
            return -1;
        }
    }
    static char kinds[48];
    const char *a[10 + 4 * ART_MAX_SYS];
    int n = 0;
    a[n++] = "run";
    for (int i = 0; i < p->nsystems; ++i) { a[n++] = "--system"; a[n++] = p->systems[i]; }
    for (int i = 0; i < p->nexclude; ++i) { a[n++] = "--exclude-system"; a[n++] = p->exclude[i]; }
    static const char *const k_scope[] = {"missing", "retry", "replace", "details", "details-all"};
    int scope = p->scope >= 0 && p->scope <= ART_SCOPE_DETAILS_ALL ? p->scope : ART_SCOPE_MISSING;
    a[n++] = "--scope"; a[n++] = k_scope[scope];
    if (scope < ART_SCOPE_DETAILS) {   /* a details job asks for no picture */
        snprintf(kinds, sizeof(kinds), "%s%s%s", (p->kinds & ART_K_COVER) ? "covers," : "",
                 (p->kinds & ART_K_SNAP) ? "screenshots," : "", (p->kinds & ART_K_TITLE) ? "titlescreens," : "");
        if (!kinds[0]) snprintf(kinds, sizeof(kinds), "covers");
        a[n++] = "--kinds"; a[n++] = kinds;
        a[n++] = "--size"; a[n++] = "compact";
        if (p->with_details && scope != ART_SCOPE_REPLACE) a[n++] = "--with-details";
    }
    if (!p->names) a[n++] = "--no-metadata";
    a[n] = NULL;
    memset(&g_art_st, 0, sizeof(g_art_st) - 2 * sizeof(unsigned));
    g_art_st.scope = scope;
    if (p->nsystems == 1) snprintf(g_art_st.only, sizeof(g_art_st.only), "%s", p->systems[0]);
    g_toasted = 0;
    return spawn_run(a, err, cap);
}

static int resume_now(char *err, size_t cap) {
    static const char *a[] = {"run", "--resume", NULL};
    return spawn_run(a, err, cap);
}

int art_job_resume(char *err, size_t cap) {
    if (checks(err, cap) != 0) return -1;
    g_toasted = 0;
    return resume_now(err, cap);
}

static void system_pause(art_why_t why, const char *toast) {
    art_status_t *st = &g_art_st;
    if (art_proc_alive(&g_job)) art_proc_signal(&g_job, SIGTERM);
    st->state = ART_PAUSED;
    st->why = why;
    if (toast && !(g_toasted & (1u << why))) { art_toast(toast); g_toasted |= 1u << why; }
}

void art_job_pause(void) {
    if (art_proc_alive(&g_job)) art_proc_signal(&g_job, SIGINT);
    if (art_job_exists()) { g_art_st.state = ART_PAUSED; g_art_st.why = ART_WHY_USER; }
}

static void clear_job_file(void) {
    static const char *a[] = {"job", "--clear", NULL};
    art_cmd_start(ART_CMD_NONE, 1, a);
}

void art_job_stop(void) {
    art_status_t *st = &g_art_st;
    char m[96];
    art_text_stopped(m, sizeof(m));
    art_toast(m);
    if (art_proc_alive(&g_job)) { g_stop_pending = 1; art_proc_signal(&g_job, SIGINT); }
    else clear_job_file();
    st->state = ART_IDLE;
    st->why = ART_WHY_NONE;
    ++st->fin_gen;
}

void art_job_hold_play(int on) { g_hold_play = on ? 1 : 0; }

void art_job_before_sleep(void) {
    if (!art_proc_alive(&g_job)) return;
    art_proc_stop_wait(&g_job, SIGTERM, 2000);
    if (g_stop_pending) { g_stop_pending = 0; clear_job_file(); return; }   /* the user had stopped it: nothing to resume */
    g_art_st.state = ART_PAUSED;
    g_art_st.why = ART_WHY_SLEEP;
}

void art_job_after_wake(void) { g_woke_at = SDL_GetTicks() ? SDL_GetTicks() : 1; }

void art_job_shutdown(void) {
    art_proc_stop_wait(&g_job, SIGTERM, 1000);
    art_cmd_shutdown();
}

static void finished(int code) {
    art_status_t *st = &g_art_st;
    ++st->fin_gen;
    char m[160];
    if (g_stop_pending) { g_stop_pending = 0; clear_job_file(); st->state = ART_IDLE; art_job_refresh_summary(); return; }
    switch (code) {
    case 0:
        st->state = ART_DONE;
        st->why = ART_WHY_NONE;
        art_text_done(m, sizeof(m));
        art_toast(m);
        g_busy_tries = 0;
        break;
    case 130:
        if (st->state != ART_PAUSED) { st->state = ART_PAUSED; st->why = ART_WHY_USER; }
        return;
    case 6:
        st->state = ART_PAUSED;
        st->why = ART_WHY_LIST;
        if (!st->wait_until) st->wait_until = (long long)time(NULL) + 3600;
        break;
    case 3:
        if (!wifi_ok()) { system_pause(ART_WHY_WIFI, "Covers paused: no Wi-Fi"); break; }
        if (g_busy_tries < 2) {
            g_retry_at = SDL_GetTicks() + (g_busy_tries ? 120000u : 30000u);
            ++g_busy_tries;
            st->state = ART_PAUSED;
            st->why = ART_WHY_BUSY;
            break;
        }
        st->state = ART_ERROR;
        snprintf(st->msg, sizeof(st->msg), "The cover server is busy. Try again later");
        g_busy_tries = 0;
        break;
    case 8:
        st->state = ART_PAUSED;
        st->why = ART_WHY_BUSY;
        g_retry_at = SDL_GetTicks() + 2000u;
        return;
    default:
        st->state = ART_ERROR;
        if (code == 4) snprintf(st->msg, sizeof(st->msg), "Set the date and time first");
        else if (code == 7) snprintf(st->msg, sizeof(st->msg), "Not enough space on the card");
        else if (code == 127 || !st->msg[0]) snprintf(st->msg, sizeof(st->msg), code == 127 ? "Covers are not part of this build" : "Getting covers stopped (code %d)", code);
        break;
    }
    art_job_refresh_summary();
}

static int read_temp_c(void) {
    FILE *f = fopen(DEV_CPU_TEMP, "r");
    if (!f) return -1;
    int v = -1;
    if (fscanf(f, "%d", &v) != 1) v = -1;
    fclose(f);
    return v > 1000 ? v / 1000 : v;
}

/* Automatic pauses while running and resumes while paused by the system (1 Hz). */
static void rules(Uint32 now) {
    art_status_t *st = &g_art_st;
    if (st->state == ART_RUNNING || st->state == ART_STARTING) {
        if (g_hold_play) system_pause(ART_WHY_PLAY, NULL);
        else if (!wifi_ok()) system_pause(ART_WHY_WIFI, "Covers paused: no Wi-Fi");
        else if (batt_low(10)) system_pause(ART_WHY_POWER, "Covers paused: battery low");
        else if (handheld()) {
            int t = read_temp_c();
            if (t >= 80) { if (!g_hot_since) g_hot_since = now; }
            else g_hot_since = 0;
            if (g_hot_since && now - g_hot_since >= 10000u) {
                g_heat_until = now + 180000u;
                g_hot_since = 0;
                system_pause(ART_WHY_HEAT, "Covers paused to cool down");
            }
        }
        return;
    }
    if (st->state != ART_PAUSED || art_proc_alive(&g_job) || g_hold_play) return;
    int go = 0;
    switch (st->why) {
    case ART_WHY_PLAY: go = 1; g_auto_toast = 1; break;
    case ART_WHY_WIFI: go = wifi_ok(); g_auto_toast = 1; break;
    case ART_WHY_SLEEP:
        if (wifi_ok()) { go = 1; g_auto_toast = 1; }
        else if (g_woke_at && now - g_woke_at > 30000u) system_pause(ART_WHY_WIFI, "Covers paused: no Wi-Fi");
        break;
    case ART_WHY_POWER: go = !batt_low(15); break;
    case ART_WHY_HEAT:  go = (Sint32)(now - g_heat_until) >= 0; break;
    case ART_WHY_LIST:  go = st->wait_until > 0 && (long long)time(NULL) >= st->wait_until && wifi_ok(); break;
    case ART_WHY_BUSY:  go = (Sint32)(now - g_retry_at) >= 0 && wifi_ok(); break;
    case ART_WHY_UI:    go = g_nroots > 0 && wifi_ok(); break;
    case ART_WHY_CMD:   go = !art_cmd_busy(0); break;
    default: break;
    }
    if (!go) return;
    char err[96];
    if (resume_now(err, sizeof(err)) == 0 && g_auto_toast) art_toast(art_job_details_only() ? "Looking up details again" : "Getting covers again");
    g_auto_toast = 0;
}

static void on_job_line(char *line, void *u) { (void)u; art_parse_job_line(line); }

void art_job_tick(void) {
    art_one_tick();
    if (art_job_fake()) { static int seeded; if (!seeded) { seeded = 1; art_fake_init(); } return; }
    art_status_t *st = &g_art_st;
    if (art_proc_alive(&g_job) || g_job.fd >= 0) {
        if (art_proc_poll(&g_job, on_job_line, NULL)) finished(g_job.exit);
    }
    if (art_cmd_tick(art_proc_alive(&g_job)) && art_proc_alive(&g_job) && st->state == ART_RUNNING)
        system_pause(ART_WHY_CMD, NULL);   /* an edit waits for the batch to stop */
    if (g_want_sum && !art_cmd_busy(0)) art_job_refresh_summary();
    Uint32 now = SDL_GetTicks();
    if (now - g_tick_ms >= 1000u) {
        g_tick_ms = now;
        rules(now);
        if (st->state == ART_RUNNING) {
            if (g_done0 < 0 && st->total > 0) { g_done0 = st->done; g_t0 = now; }
            int n = g_done0 >= 0 ? st->done - g_done0 : 0;
            st->eta_s = (n >= 30) ? (int)((double)(now - g_t0) / n * (st->total - st->done) / 1000.0) : -1;
        }
    }
}
