/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files -> network: opening a picture, song or book on a server without the
 * transfer panel. Each fetch is one `pocket-netfs get` of one file into a
 * cache folder, in its own process with its own reader thread (never the
 * shared listing job), and wakes the main loop with an SDL event when it ends.
 *   pictures: a remote-pictures session (core/remote_pics.h) over the folder's
 *     pictures in Files' order; Photos opens at once and asks for the picture
 *     on screen and its neighbours. Cache: <card>/.pocketos/netfs-cache/v<n>/,
 *     at most 5 files, deleted when the viewer closes or the server is left.
 *   songs and books: one quiet fetch into netfs-cache/open/ (a toast, no
 *     panel), opened when it lands if Files still shows that folder.
 * Cancel is SIGTERM: the helper deletes its partial file; the reader thread
 * removes whatever is left, and sends SIGKILL after 5 s. */
#include "domains/files/files_priv.h"
#include "domains/files/files_netfs.h"
#include "domains/media/media_session.h"
#include "core/dev_mode.h"
#include "core/open_request.h"
#include "core/prefs.h"
#include "core/remote_pics.h"
#include "core/wake.h"

#include <SDL.h>
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    pid_t pid;
    int   out, done, ok, orphan;
    char  why[96], dir[MAX_P], name[FS_NAME];
} fetch_t;

static SDL_mutex *g_mu;

static void rm_in(const char *dir, const char *name) {
    char p[MAX_P];
    fs_jpath(p, sizeof(p), dir, name);
    if (p[0]) unlink(p);
}

static void on_line(fetch_t *f, char *line) {
    char *t[4] = {line, NULL, NULL, NULL};
    for (int i = 1; i < 4; ++i) { char *c = t[i - 1] ? strchr(t[i - 1], '\t') : NULL; if (c) { *c = '\0'; t[i] = c + 1; } }
    SDL_LockMutex(g_mu);
    if (!strcmp(t[0], "ferr") && t[2]) snprintf(f->why, sizeof(f->why), "%s", nf_why(t[2]));
    else if (!strcmp(t[0], "err") && t[1]) snprintf(f->why, sizeof(f->why), "%s", nf_why(t[1]));
    else if (!strcmp(t[0], "done") && t[1]) f->ok = atoi(t[1]) > 0;
    SDL_UnlockMutex(g_mu);
}

static int reader(void *arg) {
    fetch_t *f = arg;
    char buf[512], line[1024];
    size_t len = 0;
    Uint32 term_at = 0;
    for (;;) {
        SDL_LockMutex(g_mu);
        int orphan = f->orphan;
        SDL_UnlockMutex(g_mu);
        if (orphan && !term_at) term_at = SDL_GetTicks() | 1;
        if (term_at && SDL_GetTicks() - term_at > 5000) kill(f->pid, SIGKILL);
        struct pollfd p = {f->out, POLLIN, 0};
        int pr = poll(&p, 1, 250);   /* worker thread only, while a fetch runs: notices a cancel */
        if (pr < 0 && errno == EINTR) continue;
        if (pr == 0) continue;
        ssize_t k = read(f->out, buf, sizeof(buf));
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) break;
        for (ssize_t i = 0; i < k; ++i) {
            if (buf[i] == '\n') { line[len] = '\0'; on_line(f, line); len = 0; }
            else if (len + 1 < sizeof(line)) line[len++] = buf[i];
        }
    }
    close(f->out);
    int st = 0;
    while (waitpid(f->pid, &st, 0) < 0 && errno == EINTR) {}
    SDL_LockMutex(g_mu);
    if (!f->ok && !f->why[0]) snprintf(f->why, sizeof(f->why), "%s", nf_why(NULL));
    f->done = 1;
    int orphan = f->orphan;
    SDL_UnlockMutex(g_mu);
    if (orphan) {   /* cancelled: nothing of it stays on the card */
        char part[FS_NAME + 16];
        snprintf(part, sizeof(part), ".pocketos-part-%s", f->name);
        rm_in(f->dir, part);
        rm_in(f->dir, f->name);
        free(f);
        return 0;
    }
    wake_ui();
    return 0;
}

/* Starts `get <srv> <rdir> <dir> --policy replace -- <name>`; NULL on failure. */
static fetch_t *fetch_start(const char *srv, const char *rdir, const char *dir, const char *name, int dry) {
    if (!g_mu) g_mu = SDL_CreateMutex();
    fetch_t *f = calloc(1, sizeof(*f));
    if (!f || !g_mu) { free(f); return NULL; }
    str_copy(f->dir, sizeof(f->dir), dir);
    str_copy(f->name, sizeof(f->name), name);
    const char *args[] = {"get", srv, rdir, dir, "--policy", "replace", dry ? "--dry-run" : "--", dry ? "--" : name, dry ? name : NULL, NULL};
    int in = -1;
    f->pid = nf_spawn(args, &in, &f->out);
    if (f->pid < 0) { free(f); return NULL; }
    close(in);   /* --policy replace: the helper never asks */
    SDL_Thread *t = SDL_CreateThread(reader, "netfs-fetch", f);
    if (!t) { kill(f->pid, SIGKILL); waitpid(f->pid, NULL, 0); close(f->out); free(f); return NULL; }
    SDL_DetachThread(t);
    return f;
}

/* 1 when ended: ok / why copied, f freed. */
static int fetch_take(fetch_t *f, int *ok, char *why, size_t cap) {
    if (!f || !g_mu) return 0;
    SDL_LockMutex(g_mu);
    int d = f->done;
    if (d) { *ok = f->ok; if (why) snprintf(why, cap, "%s", f->why); }
    SDL_UnlockMutex(g_mu);
    if (d) free(f);
    return d;
}

static void fetch_cancel(fetch_t *f) {
    if (!f) return;
    SDL_LockMutex(g_mu);
    int d = f->done;
    if (!d) { f->orphan = 1; kill(f->pid, SIGTERM); }
    SDL_UnlockMutex(g_mu);
    if (d) { rm_in(f->dir, f->name); free(f); }   /* ended but unwanted */
}

static void cache_root(char *out, size_t cap) {
    char d[512];
    prefs_dir(d, sizeof(d));
    snprintf(out, cap, "%s/netfs-cache", d[0] ? d : "/tmp");
}

/* Deletes the files in dir, then dir itself when rmdir_too. */
static void clear_dir(const char *dir, int rmdir_too);

/* Leftovers of an earlier run: picture folders (v<n>) and the old one-file cache.
 * The song folder (open/) stays: a song from it may be playing. */
static void clear_stale(const char *root) {
    DIR *d = opendir(root);
    struct dirent *de;
    while (d && (de = readdir(d)) != NULL) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..") || !strcmp(de->d_name, "open")) continue;
        char p[MAX_P];
        fs_jpath(p, sizeof(p), root, de->d_name);
        struct stat st;
        if (!p[0] || lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) clear_dir(p, 1); else unlink(p);
    }
    if (d) closedir(d);
}

static void clear_dir(const char *dir, int rmdir_too) {
    DIR *d = opendir(dir);
    struct dirent *de;
    while (d && (de = readdir(d)) != NULL) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        char p[MAX_P];
        fs_jpath(p, sizeof(p), dir, de->d_name);
        struct stat st;
        if (!p[0] || lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) clear_dir(p, 1); else unlink(p);
    }
    if (d) closedir(d);
    if (rmdir_too) rmdir(dir);
}

/* ---- pictures: the remote-pictures ops ---- */
static fetch_t *g_pic;
static char g_srv[16], g_rdir[MAX_P], g_vdir[MAX_P];

static int pic_start(const char *name) {
    mkdir(g_vdir, 0777);
    g_pic = fetch_start(g_srv, g_rdir, g_vdir, name, 0);
    return g_pic ? 0 : -1;
}
static int pic_poll(int *ok, char *why, size_t cap) {
    if (!fetch_take(g_pic, ok, why, cap)) return 0;
    g_pic = NULL;
    return 1;
}
static void pic_cancel(void) { fetch_cancel(g_pic); g_pic = NULL; }
static void pic_drop(const char *name) { rm_in(g_vdir, name); }
static void pic_end(void) { pic_cancel(); if (g_vdir[0]) clear_dir(g_vdir, 1); g_vdir[0] = '\0'; }
static void pic_path(const char *name, char *out, size_t cap) { fs_jpath(out, cap, g_vdir, name); }
static const rp_ops_t PIC_OPS = {pic_start, pic_poll, pic_cancel, pic_drop, pic_end, pic_path};

static void open_pictures(app_ctx_t *ctx) {
    static unsigned seq;
    char root[MAX_P];
    cache_root(root, sizeof(root));
    const char *leaf = strrchr(fs_cwd, '/');
    rp_begin(&PIC_OPS, leaf && leaf[1] ? leaf + 1 : fs_drive_name);   /* ends an older session */
    clear_stale(root);
    mkdir(root, 0777);
    snprintf(g_vdir, sizeof(g_vdir), "%.1000s/v%u", root, ++seq);
    str_copy(g_srv, sizeof(g_srv), fs_remote_id);
    str_copy(g_rdir, sizeof(g_rdir), fs_cwd);
    int start = 0;
    for (int i = 0; i < fs_count; ++i) {
        const f_entry_t *e = &fs_entries[i];
        if (e->is_dir || e->kind != KIND_IMAGE || !open_is_photo(e->name)) continue;
        if (i == fs_sel) start = rp_count();
        rp_add(e->name, (long long)e->size, (long long)e->mtime);
    }
    rp_commit(start);
    open_request_set(DOMAIN_PHOTOS, NULL, NULL);
    shell_push(ctx, DOMAIN_PHOTOS);
}

/* ---- songs and books: one quiet fetch, then open ---- */
static fetch_t *g_q;
static fkind_t g_q_kind;
static int g_q_dry;
static char g_q_srv[16], g_q_rdir[MAX_P], g_q_path[MAX_P];

int  fs_rpics_opening(void) { return g_q != NULL; }
void fs_rpics_cancel_open(void) { fetch_cancel(g_q); g_q = NULL; }   /* B while a song / book arrives */

void fs_rpics_stop(void) {
    fetch_cancel(g_q);
    g_q = NULL;
    rp_close();
}

void fs_rnet_open_file(app_ctx_t *ctx, const f_entry_t *e) {
    if (e->kind == KIND_IMAGE) { fs_rpics_stop(); open_pictures(ctx); return; }
    fs_rpics_stop();
    char root[MAX_P], dir[MAX_P];
    cache_root(root, sizeof(root));
    snprintf(dir, sizeof(dir), "%.1000s/open", root);
    g_q_dry = dev_snapshot_active();
    if (!g_q_dry) { clear_stale(root); clear_dir(dir, 0); mkdir(root, 0777); mkdir(dir, 0777); }
    g_q = fetch_start(fs_remote_id, fs_cwd, dir, e->name, g_q_dry);
    if (!g_q) { shell_toast(ctx, nf_why("nobin"), 1); return; }
    g_q_kind = e->kind;
    str_copy(g_q_srv, sizeof(g_q_srv), fs_remote_id);
    str_copy(g_q_rdir, sizeof(g_q_rdir), fs_cwd);
    fs_jpath(g_q_path, sizeof(g_q_path), dir, e->name);
    char m[128];
    snprintf(m, sizeof(m), "Opening %.100s\xE2\x80\xA6", e->name);
    shell_toast(ctx, m, 0);
}

void fs_rpics_tick(app_ctx_t *ctx) {
    int ok = 0;
    char why[96];
    if (!fetch_take(g_q, &ok, why, sizeof(why))) return;
    g_q = NULL;
    if (!fs_remote || strcmp(g_q_srv, fs_remote_id) != 0 || strcmp(g_q_rdir, fs_cwd) != 0) return;   /* moved on */
    if (!ok) { shell_toast(ctx, why, 1); return; }
    if (g_q_dry) { shell_toast(ctx, "Snapshot mode: copied nothing, opened nothing", 0); return; }
    media_session_set_from_browse(0);
    media_session_set_browse(0);
    if (g_q_kind == KIND_AUDIO) { media_music_play_file(g_q_path); shell_push(ctx, DOMAIN_MEDIA); }
    else { open_request_set(DOMAIN_EBOOK, g_q_path, NULL); shell_push(ctx, DOMAIN_EBOOK); }
}
