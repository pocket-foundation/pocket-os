/* SPDX-License-Identifier: AGPL-3.0-only */
#define _XOPEN_SOURCE 700   /* sync(), statvfs */
/* Transfer manager job + worker thread (files_xfer.h). One job at a time; the
 * UI thread only reads a mutex-guarded status copy and answers conflicts. */
#include "domains/files/files_xfer_int.h"
#include "core/dev_mode.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <unistd.h>

static xf_job_t g;

static void ensure_init(void) {
    if (!g.mu) { g.mu = SDL_CreateMutex(); g.cv = SDL_CreateCond(); }
}

int xf_cancelled(xf_job_t *j) {
    SDL_LockMutex(j->mu);
    int c = j->cancel;
    SDL_UnlockMutex(j->mu);
    return c;
}

void xf_progress(xf_job_t *j, long long bytes, int files, const char *cur) {
    Uint32 now = SDL_GetTicks();
    SDL_LockMutex(j->mu);
    xf_status_t *s = &j->st;
    s->bytes_done += bytes;
    s->files_done += files;
    if (cur) snprintf(s->cur, sizeof(s->cur), "%s", cur);
    Uint32 dt = now - j->tick_t;
    if (dt >= 500) {   /* smoothed speed, refreshed twice a second */
        double inst = (double)(s->bytes_done - j->tick_b) * 1000.0 / (double)dt;
        s->bps = s->bps > 0 ? s->bps * 0.7 + inst * 0.3 : inst;
        j->tick_t = now;
        j->tick_b = s->bytes_done;
        s->eta_s = (s->bps > 1.0 && s->bytes_total > 0)
                 ? (int)((double)(s->bytes_total - s->bytes_done) / s->bps + 0.5) : -1;
    }
    SDL_UnlockMutex(j->mu);
}

void xf_err(xf_job_t *j, const char *path, const char *why) {
    size_t l = strlen(j->src_dir);
    const char *rel = path;
    if (!strncmp(path, j->src_dir, l) && path[l] == '/') rel = path + l + 1;
    SDL_LockMutex(j->mu);
    int i = j->st.nerr++;
    if (i < XF_MAX_ERR) { snprintf(j->err_name[i], XF_NAME, "%s", rel); j->err_why[i] = why; }
    SDL_UnlockMutex(j->mu);
}

xf_choice_t xf_ask(xf_job_t *j, const char *name, int is_dir) {
    SDL_LockMutex(j->mu);
    if (j->policy >= 0) { xf_choice_t c = (xf_choice_t)j->policy; SDL_UnlockMutex(j->mu); return c; }
    snprintf(j->st.ask_name, sizeof(j->st.ask_name), "%s", name);
    j->st.ask_dir = is_dir;
    j->st.state = XS_ASK;
    j->answer = -1;
    while (j->answer < 0 && !j->cancel) SDL_CondWait(j->cv, j->mu);
    xf_choice_t c = j->cancel ? XC_SKIP : (xf_choice_t)j->answer;
    j->st.state = XS_RUN;
    j->tick_t = SDL_GetTicks();   /* time spent in the dialog is not transfer time */
    j->tick_b = j->st.bytes_done;
    SDL_UnlockMutex(j->mu);
    return c;
}

static void set_state(xf_state_t s) { SDL_LockMutex(g.mu); g.st.state = s; SDL_UnlockMutex(g.mu); }

static int into_self(const char *src, const char *dst_dir) {
    size_t l = strlen(src);
    return !strncmp(dst_dir, src, l) && (dst_dir[l] == '\0' || dst_dir[l] == '/');
}

/* One top-level item: resolve a name clash, then copy / move it. */
static int run_item(int i, long long ib, int ifl, dev_t ddev) {
    char src[XF_PATH], dst[XF_PATH];
    xf_join(src, sizeof(src), g.src_dir, g.names[i]);
    if (!src[0]) { xf_err(&g, g.names[i], "Path too long"); return 1; }
    if (g.st.op == XF_DELETE) return xf_delete_tree(&g, src);
    xf_join(dst, sizeof(dst), g.dst_dir, g.names[i]);
    struct stat ss, ds;
    if (!dst[0] || lstat(src, &ss) != 0) { xf_err(&g, src, "It's gone"); return 1; }
    int same_fs = (ss.st_dev == ddev), replace = 0;
    if (lstat(dst, &ds) == 0) {
        int same_file = (ds.st_dev == ss.st_dev && ds.st_ino == ss.st_ino);
        xf_choice_t c = XC_KEEP;   /* pasting into the same folder: copy = duplicate */
        if (same_file && g.st.op == XF_MOVE) { xf_progress(&g, ib, ifl, NULL); return 0; }
        if (!same_file) c = xf_ask(&g, g.names[i], S_ISDIR(ds.st_mode));
        if (xf_cancelled(&g)) return 0;
        if (c == XC_SKIP) { xf_progress(&g, ib, ifl, NULL); return 0; }
        if (c == XC_REPLACE) replace = 1;
        else {
            char nm[XF_NAME];
            if (xf_free_name(g.dst_dir, g.names[i], S_ISDIR(ss.st_mode), nm, sizeof(nm)) != 0) {
                xf_err(&g, src, "No free name for a copy"); return 1;
            }
            xf_join(dst, sizeof(dst), g.dst_dir, nm);
        }
    }
    if (g.st.op == XF_MOVE && same_fs) {
        int e = xf_move_same(&g, src, dst, replace);
        xf_progress(&g, 0, 1, g.names[i]);
        return e;
    }
    return xf_copy_tree(&g, src, dst, g.st.op == XF_MOVE);
}

static int worker(void *arg) {
    (void)arg;
    xf_status_t *s = &g.st;
    if (s->op == XF_GET || s->op == XF_PUT) {   /* a child process does the work */
        xf_net_run(&g);
        SDL_LockMutex(g.mu);
        s->cancelled = g.cancel;
        s->state = XS_DONE;
        SDL_UnlockMutex(g.mu);
        return 0;
    }
    struct stat dd;
    dev_t ddev = 0;
    if (s->op != XF_DELETE) {
        struct statvfs sv;
        if (stat(g.dst_dir, &dd) == 0) ddev = dd.st_dev;
        if (statvfs(g.dst_dir, &sv) == 0) {
            g.cluster = sv.f_bsize ? (long long)sv.f_bsize : 4096;
            SDL_LockMutex(g.mu); s->avail = (long long)sv.f_bavail * (long long)sv.f_frsize; SDL_UnlockMutex(g.mu);
        }
    }
    long long *ib = calloc((size_t)g.n, sizeof(long long));
    int *ifl = calloc((size_t)g.n, sizeof(int));
    int count_need = 0;
    for (int i = 0; ib && ifl && i < g.n && !xf_cancelled(&g); ++i) {   /* plan */
        char src[XF_PATH];
        struct stat ss;
        xf_join(src, sizeof(src), g.src_dir, g.names[i]);
        if (!src[0] || lstat(src, &ss) != 0) continue;
        if (s->op != XF_DELETE && S_ISDIR(ss.st_mode) && into_self(src, g.dst_dir)) {
            SDL_LockMutex(g.mu); s->fatal = XE_INTO_SELF; SDL_UnlockMutex(g.mu);
            break;
        }
        long long b0 = s->bytes_total;
        int f0 = s->files_total;
        if (s->op == XF_MOVE && ss.st_dev == ddev) { SDL_LockMutex(g.mu); s->files_total++; SDL_UnlockMutex(g.mu); }
        else { xf_plan(&g, src, s->op != XF_DELETE); count_need |= (s->op != XF_DELETE); }
        ib[i] = s->bytes_total - b0;
        ifl[i] = s->files_total - f0;
    }
    if (!ib || !ifl) { SDL_LockMutex(g.mu); s->fatal = XE_START; SDL_UnlockMutex(g.mu); }
    if (!s->fatal && count_need && s->need > s->avail) { SDL_LockMutex(g.mu); s->fatal = XE_NOSPACE; SDL_UnlockMutex(g.mu); }
    if (!s->fatal && !xf_cancelled(&g)) {
        SDL_LockMutex(g.mu);
        s->state = XS_RUN;
        g.tick_t = SDL_GetTicks();
        g.tick_b = 0;
        SDL_UnlockMutex(g.mu);
        for (int i = 0; i < g.n && !xf_cancelled(&g); ++i)
            if (run_item(i, ib[i], ifl[i], ddev) == 0 && !xf_cancelled(&g)) { SDL_LockMutex(g.mu); s->ok++; SDL_UnlockMutex(g.mu); }
        if (g.wrote && !s->dry) sync();   /* once, at the end (not per block or per file) */
    }
    free(ib);
    free(ifl);
    SDL_LockMutex(g.mu);
    s->cancelled = g.cancel;
    s->state = XS_DONE;
    SDL_UnlockMutex(g.mu);
    return 0;
}

static int g_next_policy = -1;

int xf_start_net(xf_op_t op, const char *srv, const char *src_dir, const char (*names)[XF_NAME], int n,
                 const char *dst_dir, int policy) {
    ensure_init();
    if (xf_active()) return -1;
    snprintf(g.srv, sizeof(g.srv), "%s", srv);
    g_next_policy = policy;
    return xf_start(op, src_dir, names, n, dst_dir);
}

int xf_start(xf_op_t op, const char *src_dir, const char (*names)[XF_NAME], int n, const char *dst_dir) {
    ensure_init();
    if (xf_active()) return -1;
    xf_finish();
    if (n <= 0) return -2;
    g.names = malloc((size_t)n * sizeof(*g.names));
    g.buf = (op == XF_DELETE) ? NULL : malloc(XF_BUF);
    if (!g.names || (op != XF_DELETE && !g.buf)) { free(g.names); free(g.buf); g.names = NULL; g.buf = NULL; return -2; }
    memcpy(g.names, names, (size_t)n * sizeof(*g.names));
    g.n = n;
    snprintf(g.src_dir, sizeof(g.src_dir), "%s", src_dir);
    snprintf(g.dst_dir, sizeof(g.dst_dir), "%s", dst_dir ? dst_dir : "");
    memset(&g.st, 0, sizeof(g.st));
    g.st.op = op;
    g.st.items = n;
    g.st.eta_s = -1;
    g.st.dry = dev_snapshot_active();
    g.st.state = XS_PLAN;
    g.cancel = 0;
    g.policy = g_next_policy;
    g_next_policy = -1;
    g.answer = -1;
    g.cluster = 4096;
    g.wrote = 0;
    g.th = SDL_CreateThread(worker, "pocket-xfer", NULL);
    if (!g.th) { g.st.state = XS_IDLE; free(g.names); free(g.buf); g.names = NULL; g.buf = NULL; return -2; }
    return 0;
}

void xf_get(xf_status_t *out) {
    ensure_init();
    SDL_LockMutex(g.mu);
    *out = g.st;
    SDL_UnlockMutex(g.mu);
}

int xf_active(void) {
    ensure_init();
    SDL_LockMutex(g.mu);
    int a = g.st.state == XS_PLAN || g.st.state == XS_RUN || g.st.state == XS_ASK;
    SDL_UnlockMutex(g.mu);
    return a;
}

void xf_cancel(void) {
    ensure_init();
    SDL_LockMutex(g.mu);
    g.cancel = 1;
    SDL_CondBroadcast(g.cv);
    SDL_UnlockMutex(g.mu);
}

void xf_answer(xf_choice_t c, int apply_all) {
    ensure_init();
    SDL_LockMutex(g.mu);
    if (g.st.state == XS_ASK) {
        g.answer = (int)c;
        if (apply_all) g.policy = (int)c;
        SDL_CondBroadcast(g.cv);
    }
    SDL_UnlockMutex(g.mu);
}

int xf_error(int i, char *name, size_t cap, const char **why) {
    ensure_init();
    SDL_LockMutex(g.mu);
    int ok = (g.st.state == XS_DONE && i >= 0 && i < g.st.nerr && i < XF_MAX_ERR);
    if (ok) { snprintf(name, cap, "%s", g.err_name[i]); *why = g.err_why[i]; }
    SDL_UnlockMutex(g.mu);
    return ok;
}

void xf_finish(void) {
    ensure_init();
    if (!g.th || xf_active()) return;
    SDL_WaitThread(g.th, NULL);
    g.th = NULL;
    free(g.names); free(g.buf);
    g.names = NULL; g.buf = NULL;
    set_state(XS_IDLE);
}

/* ---- folder size: read-only walk on its own thread ---- */
static struct {
    SDL_Thread *th;
    SDL_atomic_t cancel, state;
    SDL_mutex *mu;
    long long bytes;
    int files, dirs;
    char path[XF_PATH];
} gz;

static void size_walk(const char *p, int depth) {
    DIR *d = opendir(p);
    if (!d) return;
    struct dirent *de;
    char c[XF_PATH];
    while ((de = readdir(d)) != NULL && !SDL_AtomicGet(&gz.cancel)) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        struct stat st;
        xf_join(c, sizeof(c), p, de->d_name);
        if (!c[0] || lstat(c, &st) != 0) continue;
        int dir = S_ISDIR(st.st_mode);
        SDL_LockMutex(gz.mu);
        if (dir) gz.dirs++; else { gz.files++; gz.bytes += (long long)st.st_size; }
        SDL_UnlockMutex(gz.mu);
        if (dir && depth < 64) size_walk(c, depth + 1);
    }
    closedir(d);
}

static int size_worker(void *arg) { (void)arg; size_walk(gz.path, 0); SDL_AtomicSet(&gz.state, 2); return 0; }

int xf_size_start(const char *path) {
    xf_size_stop();
    if (!gz.mu) gz.mu = SDL_CreateMutex();
    snprintf(gz.path, sizeof(gz.path), "%s", path);
    gz.bytes = 0; gz.files = gz.dirs = 0;
    SDL_AtomicSet(&gz.cancel, 0);
    SDL_AtomicSet(&gz.state, 1);
    gz.th = SDL_CreateThread(size_worker, "pocket-size", NULL);
    if (!gz.th) { SDL_AtomicSet(&gz.state, 0); return -1; }
    return 0;
}

int xf_size_get(long long *bytes, int *files, int *dirs) {
    if (!gz.mu) return 0;
    SDL_LockMutex(gz.mu);
    *bytes = gz.bytes; *files = gz.files; *dirs = gz.dirs;
    SDL_UnlockMutex(gz.mu);
    return SDL_AtomicGet(&gz.state);
}

void xf_size_stop(void) {
    if (!gz.th) return;
    SDL_AtomicSet(&gz.cancel, 1);
    SDL_WaitThread(gz.th, NULL);
    gz.th = NULL;
    SDL_AtomicSet(&gz.state, 0);
}
