/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system -> storage (docs/system-maintenance.md §storage): card
 * total / used / free (statvfs), space per category from a du-like walk on a
 * worker thread (on demand: opening the panel with no result, or Y), cached
 * with its time in memory and in <prefs dir>/storage.cache, and the running
 * system slot's usage. The card is internal to the handheld, so there is no
 * eject. Nothing is measured in the background. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_ctrl.h"
#include "domains/settings/settings_dots.h"
#include "core/dots.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NCAT 7
static const char *const k_label[NCAT + 1] = {"Games", "Music", "Videos", "Books", "Photos",
                                              "Saves & states", "Screenshots", "Other"};
static const char *const k_dirs[NCAT][3] = {
    {"roms", "bios", NULL}, {"musics", "music", NULL}, {"videos", NULL, NULL}, {"books", NULL, NULL},
    {"photos", NULL, NULL}, {"saves", "states", NULL}, {"screenshots", NULL, NULL},
};

typedef struct { long long cat[NCAT]; time_t when; int valid; } result_t;

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static result_t   g_res;            /* last finished walk */
static volatile int g_walking;
static int        g_loaded;
static long long  g_free = -1, g_total;
static char       g_sum[32];

static long long walk(int dfd, int depth) {
    if (depth > 24) return 0;
    DIR *d = fdopendir(dfd);
    if (!d) { close(dfd); return 0; }
    long long sum = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        struct stat st;
        if (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
        sum += (long long)st.st_blocks * 512;
        if (S_ISDIR(st.st_mode)) {
            int sub = openat(dirfd(d), e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
            if (sub >= 0) sum += walk(sub, depth + 1);
        }
    }
    closedir(d);
    return sum;
}

static void cache_path(char *out, size_t cap) {
    char d[480];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/storage.cache", d);
}

static void cache_save(const result_t *r) {
    char p[512];
    cache_path(p, sizeof(p));
    if (dev_snapshot_active() || !strncmp(p, "/tmp/", 5)) return;
    FILE *fp = fopen(p, "w");
    if (!fp) return;
    fprintf(fp, "when=%lld\n", (long long)r->when);
    for (int i = 0; i < NCAT; ++i) fprintf(fp, "cat%d=%lld\n", i, r->cat[i]);
    fclose(fp);
}

static void cache_load(void) {
    char p[512], line[96];
    cache_path(p, sizeof(p));
    FILE *fp = dev_snapshot_active() ? NULL : fopen(p, "r");
    if (!fp) return;
    result_t r = {0};
    long long v;
    int i, n = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (sscanf(line, "when=%lld", &v) == 1) r.when = (time_t)v;
        else if (sscanf(line, "cat%d=%lld", &i, &v) == 2 && i >= 0 && i < NCAT) { r.cat[i] = v; ++n; }
    }
    fclose(fp);
    if (n == NCAT) { r.valid = 1; g_res = r; }
}

static void *walker(void *arg) {
    (void)arg;
    result_t r = {0};
    const char *root = sys_data_root();
    char p[640];
    for (int c = 0; c < NCAT; ++c)
        for (int k = 0; k < 3 && k_dirs[c][k]; ++k) {
            snprintf(p, sizeof(p), "%.600s/%s", root, k_dirs[c][k]);
            int fd = open(p, O_RDONLY | O_DIRECTORY);
            if (fd >= 0) r.cat[c] += walk(fd, 0);
        }
    r.when = clock_now();
    r.valid = 1;
    pthread_mutex_lock(&g_mu);
    g_res = r;
    pthread_mutex_unlock(&g_mu);
    cache_save(&r);
    g_walking = 0;
    sys_wake();
    return NULL;
}

static void measure(void) {
    if (g_walking) return;
    g_walking = 1;
    if (sys_thread(walker, NULL) != 0) g_walking = 0;
}

const char *stor_summary(void) {
    long long tot = 0;
    if (sys_free_bytes(sys_data_root(), &g_free, &tot) != 0) { g_free = -1; return "No card"; }
    g_total = tot;
    char b[24];
    sys_fmt_bytes(g_free, b, sizeof(b));
    snprintf(g_sum, sizeof(g_sum), "%s free", b);
    return g_sum;
}

void stor_open(void) {
    stor_summary();
    if (!g_loaded) { g_loaded = 1; cache_load(); }
    if (!g_res.valid) measure();
}

int stor_on_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    if (act == ACT_BACK) return 0;
    if (act == ACT_CTX) { stor_summary(); measure(); }   /* X: secondary (Y is options) */
    return 1;
}

static void when_text(time_t when, char *out, size_t cap) {
    time_t now = clock_now();
    long ago = (long)(now - when);
    if (!clock_valid() || when < CLOCK_VALID_EPOCH || ago < 0) snprintf(out, cap, "Measured earlier");
    else if (ago < 90) snprintf(out, cap, "Measured just now");
    else if (ago < 3600) snprintf(out, cap, "Measured %ld min ago", ago / 60);
    else if (ago < 86400) snprintf(out, cap, "Measured %ld h ago", ago / 3600);
    else snprintf(out, cap, "Measured %ld days ago", ago / 86400);
}

static void bar(SDL_Renderer *r, const theme_t *th, int x, int y, int w, double part) {
    if (!ui_dots()) { kb_progress(r, th, x, y, w, part); return; }
    int cols = w / 13, n = (int)(part * cols + 0.5);
    if (part > 0 && n < 1) n = 1;
    dots_field(r, x, y - 1, cols, 1, n > cols ? cols : n, (float)w / (float)cols, 0.76f, th->text, th->track);
}

void stor_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    result_t res;
    pthread_mutex_lock(&g_mu);
    res = g_res;
    pthread_mutex_unlock(&g_mu);
    char note[48], a[24], b[24], line[96];
    if (g_walking) snprintf(note, sizeof(note), "Measuring\xE2\x80\xA6");
    else if (res.valid) when_text(res.when, note, sizeof(note));
    else note[0] = '\0';
    ctrl_panel(ctx, r, "Storage", note);

    int con = ui_console(), x = PNL_X + 32, w = PNL_W - 64, y = PNL_LIST_Y;
    int sp = pn_sub_px(), bp = con ? pn_title_px() : 26, vp = pn_value_px(), np = pn_body_px();
    int hy = y + (con ? 52 : 48), pitch = con ? 74 : 76;
    font_draw(f, r, "SD card", x, kb_ty(y + (con ? 12 : 10), sp), sp, FONT_MEDIUM, th->muted);
    if (g_free < 0) {
        font_draw(f, r, "No card found", x, kb_ty(hy, bp), bp, FONT_SEMIBOLD, th->text);
        return;
    }
    long long used = g_total - g_free;
    sys_fmt_bytes(used, a, sizeof(a));
    sys_fmt_bytes(g_total, b, sizeof(b));
    snprintf(line, sizeof(line), "%s used of %s", a, b);
    font_draw(f, r, line, x, kb_ty(hy, bp), bp, FONT_SEMIBOLD, th->text);
    sys_fmt_bytes(g_free, a, sizeof(a));
    snprintf(line, sizeof(line), "%s free", a);
    font_draw_right(f, r, line, x + w, kb_ty(hy, vp), vp, FONT_SEMIBOLD,
                    g_free < 500LL * 1024 * 1024 ? th->danger_ink : th->text);
    bar(r, th, x, y + (con ? 84 : 76), w, g_total > 0 ? (double)used / (double)g_total : 0.0);

    /* 2 x 4 grid: 7 categories + other (used minus the categories). */
    long long other = used;
    for (int i = 0; i < NCAT; ++i) other -= res.cat[i];
    if (other < 0) other = 0;
    int gy = y + (con ? 120 : 112), cw = (w - 32) / 2;
    for (int i = 0; i <= NCAT; ++i) {
        int cx = x + (i % 2) * (cw + 32), cy = gy + (i / 2) * pitch;
        long long v = i < NCAT ? res.cat[i] : other;
        font_draw(f, r, k_label[i], cx, kb_ty(cy + 22, vp), vp, FONT_SEMIBOLD, th->text);
        if (res.valid) {
            sys_fmt_bytes(v, a, sizeof(a));
            font_draw_tnum_right(f, r, a, cx + cw, kb_ty(cy + 22, vp), vp, FONT_MEDIUM, th->text);
            bar(r, th, cx, cy + 44, cw, used > 0 ? (double)v / (double)used : 0.0);
        } else {
            font_draw_right(f, r, "\xE2\x80\xA6", cx + cw, kb_ty(cy + 22, vp), vp, FONT_MEDIUM, th->muted);
            bar(r, th, cx, cy + 44, cw, 0.0);
        }
    }

    int sy = gy + 4 * pitch + 8;
    long long sf = 0, st = 0;
    if (sys_hw_is_handheld() && sys_free_bytes("/", &sf, &st) == 0) {
        char slot[8] = "a";
        FILE *fp = fopen("/run/pocketos/slot", "r");
        if (fp) { if (fgets(slot, sizeof(slot), fp)) slot[strcspn(slot, "\r\n")] = '\0'; fclose(fp); }
        sys_fmt_bytes(st - sf, a, sizeof(a));
        sys_fmt_bytes(st, b, sizeof(b));
        snprintf(line, sizeof(line), "System (slot %s): %s used of %s", slot, a, b);
    } else snprintf(line, sizeof(line), "System slot: shown on the handheld");
    font_draw_ellipsis(f, r, line, x, kb_ty(sy + 12, np), w, np, FONT_MEDIUM, th->muted);
    if (g_free < 500LL * 1024 * 1024)
        font_draw_ellipsis(f, r, "Almost full: delete videos or games you no longer need", x, kb_ty(sy + (con ? 42 : 44), np), w, np,
                           FONT_MEDIUM, th->danger_ink);
}

const char *stor_hint(void) { return g_walking ? "[B] Back" : "[X] Measure again  [B] Back"; }
