/* SPDX-License-Identifier: AGPL-3.0-only */
#define _XOPEN_SOURCE 700   /* POSIX 2008 + st_mtim, futimens */
/* Transfer worker: the recursive copy / move / delete (files_xfer_int.h).
 * Runs on the worker thread only. Symlinks are never followed. Copies go to a
 * hidden ".pocketos-part-N" file next to the target and are renamed into
 * place once complete and size-checked, so a cancel or a pulled card never
 * leaves a half file under the real name. Cross-filesystem moves fsync each
 * file before the source is deleted; plain copies rely on one sync() at the
 * end of the job (files_xfer.c), never per block. */
#include "domains/files/files_xfer_int.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

void xf_join(char *o, size_t c, const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b);
    int sl = (la > 0 && a[la - 1] != '/');
    if (la + (size_t)sl + lb + 1 > c) { o[0] = '\0'; return; }
    memcpy(o, a, la);
    if (sl) o[la++] = '/';
    memcpy(o + la, b, lb + 1);
}

const char *xf_errno_why(int e) {
    switch (e) {
    case ENOSPC: return "The card is full";
    case EROFS:  return "The card is read-only";
    case EACCES: case EPERM: return "Not allowed";
    case ENAMETOOLONG: return "Name too long";
    case EINVAL: return "Name not allowed on this card";
    case ENOENT: return "It's gone";
    case EIO:    return "Card read/write error";
    case ENOTEMPTY: case EEXIST: return "Something with that name is in the way";
    default:     return "Couldn't finish";
    }
}

static int skip_name(const char *n) { return !strcmp(n, ".") || !strcmp(n, ".."); }

void xf_plan(xf_job_t *j, const char *path, int count_bytes) {
    struct stat st;
    if (xf_cancelled(j) || lstat(path, &st) != 0) return;
    if (!S_ISDIR(st.st_mode)) {
        long long b = 0;
        if (count_bytes && S_ISREG(st.st_mode)) {
            b = (long long)st.st_size;
            long long cl = j->cluster > 0 ? j->cluster : 4096;
            SDL_LockMutex(j->mu);
            j->st.need += (b + cl - 1) / cl * cl;
            SDL_UnlockMutex(j->mu);
        }
        SDL_LockMutex(j->mu);
        j->st.files_total++;
        j->st.bytes_total += b;
        SDL_UnlockMutex(j->mu);
        return;
    }
    if (!count_bytes) { SDL_LockMutex(j->mu); j->st.files_total++; SDL_UnlockMutex(j->mu); }  /* delete: dirs count */
    DIR *d = opendir(path);
    if (!d) return;
    struct dirent *de;
    char child[XF_PATH];
    while ((de = readdir(d)) != NULL && !xf_cancelled(j)) {
        if (skip_name(de->d_name)) continue;
        xf_join(child, sizeof(child), path, de->d_name);
        if (child[0]) xf_plan(j, child, count_bytes);
    }
    closedir(d);
}

/* Snapshot mode: walk the same progress without touching anything. */
static int simulate(xf_job_t *j, long long bytes, const char *name) {
    long long step = j->st.bytes_total / 150;
    if (step < 65536) step = 65536;
    if (bytes <= 0) { SDL_Delay(40); xf_progress(j, 0, 0, name); }
    while (bytes > 0) {
        if (xf_cancelled(j)) return -1;
        long long s = bytes < step ? bytes : step;
        SDL_Delay(40);
        xf_progress(j, s, 0, name);
        bytes -= s;
    }
    return xf_cancelled(j) ? -1 : 0;
}

static int write_all(int fd, const char *p, size_t n) {
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) { if (errno == EINTR) continue; return -1; }
        p += w; n -= (size_t)w;
    }
    return 0;
}

/* 0 ok, -1 error (recorded), -2 cancelled. */
static int copy_file(xf_job_t *j, const char *src, const char *dst, const struct stat *ss, int durable) {
    const char *base = strrchr(src, '/');
    base = base ? base + 1 : src;
    if (j->st.dry) return simulate(j, (long long)ss->st_size, base) == 0 ? 0 : -2;
    static unsigned seq;
    char dir[XF_PATH], tmp[XF_PATH], nm[40];
    snprintf(dir, sizeof(dir), "%s", dst);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = '\0';
    snprintf(nm, sizeof(nm), ".pocketos-part-%u", ++seq);
    xf_join(tmp, sizeof(tmp), dir, nm);
    int in = open(src, O_RDONLY);
    if (in < 0) { xf_err(j, src, xf_errno_why(errno)); return -1; }
    int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) { int e = errno; close(in); xf_err(j, src, xf_errno_why(e)); return -1; }
    j->wrote = 1;
    int rc = 0, e = 0;
    for (;;) {
        if (xf_cancelled(j)) { rc = -2; break; }
        ssize_t n = read(in, j->buf, XF_BUF);
        if (n < 0) { if (errno == EINTR) continue; e = errno; rc = -1; break; }
        if (n == 0) break;
        if (write_all(out, j->buf, (size_t)n) != 0) { e = errno; rc = -1; break; }
        xf_progress(j, n, 0, base);
    }
    close(in);
    if (rc == 0 && durable && fsync(out) != 0) { e = errno; rc = -1; }
    if (rc == 0) {
        struct timespec tv[2] = {ss->st_atim, ss->st_mtim};
        (void)futimens(out, tv);   /* keep the date; exFAT may round it */
        struct stat os;
        if (fstat(out, &os) != 0 || os.st_size != ss->st_size) { e = 0; rc = -1; }
    }
    if (close(out) != 0 && rc == 0) { e = errno; rc = -1; }
    if (rc == 0 && rename(tmp, dst) != 0) {
        if (unlink(dst) != 0 || rename(tmp, dst) != 0) { e = errno; rc = -1; }
    }
    if (rc != 0) {
        unlink(tmp);
        if (rc == -1) xf_err(j, src, e ? xf_errno_why(e) : "Size didn't match after copying");
    }
    return rc;
}

static void sync_parent(const char *path) {
    char dir[XF_PATH];
    snprintf(dir, sizeof(dir), "%s", path);
    char *sl = strrchr(dir, '/');
    if (!sl || sl == dir) return;
    *sl = '\0';
    int fd = open(dir, O_RDONLY);
    if (fd >= 0) { (void)fsync(fd); close(fd); }
}

int xf_copy_tree(xf_job_t *j, const char *src, const char *dst, int move) {
    struct stat ss, ds;
    if (xf_cancelled(j)) return 0;
    if (lstat(src, &ss) != 0) { xf_err(j, src, xf_errno_why(errno)); return 1; }
    int have = (lstat(dst, &ds) == 0);
    if (S_ISREG(ss.st_mode)) {
        if (have && S_ISDIR(ds.st_mode)) { xf_err(j, src, "A folder with this name is in the way"); return 1; }
        int rc = copy_file(j, src, dst, &ss, move);
        if (rc == -2) return 0;
        if (rc != 0) return 1;
        if (move && !j->st.dry) sync_parent(dst);   /* the new name is on the card before the original goes */
        if (move && !j->st.dry && unlink(src) != 0) { xf_err(j, src, "Copied, but the original couldn't be removed"); xf_progress(j, 0, 1, NULL); return 1; }
        xf_progress(j, 0, 1, NULL);
        return 0;
    }
    if (!S_ISDIR(ss.st_mode)) { xf_err(j, src, "Not a regular file"); xf_progress(j, 0, 1, NULL); return 1; }
    if (have && !S_ISDIR(ds.st_mode)) { xf_err(j, src, "A file with this name is in the way"); return 1; }
    if (!have && !j->st.dry && mkdir(dst, 0777) != 0) { xf_err(j, src, xf_errno_why(errno)); return 1; }
    if (!have) j->wrote = 1;
    DIR *d = opendir(src);
    if (!d) { xf_err(j, src, xf_errno_why(errno)); return 1; }
    int errs = 0;
    struct dirent *de;
    char cs[XF_PATH], cd[XF_PATH];
    while ((de = readdir(d)) != NULL && !xf_cancelled(j)) {
        if (skip_name(de->d_name)) continue;
        xf_join(cs, sizeof(cs), src, de->d_name);
        xf_join(cd, sizeof(cd), dst, de->d_name);
        if (!cs[0] || !cd[0]) { xf_err(j, src, "Path too long"); errs++; continue; }
        errs += xf_copy_tree(j, cs, cd, move);
    }
    closedir(d);
    if (move && !errs && !xf_cancelled(j) && !j->st.dry) rmdir(src);
    return errs;
}

int xf_move_same(xf_job_t *j, const char *src, const char *dst, int replace) {
    struct stat ss, ds;
    if (xf_cancelled(j)) return 0;
    if (lstat(src, &ss) != 0) { xf_err(j, src, xf_errno_why(errno)); return 1; }
    int have = (lstat(dst, &ds) == 0);
    if (j->st.dry) { const char *b = strrchr(src, '/'); simulate(j, 0, b ? b + 1 : src); return 0; }
    if (!have || (replace && !S_ISDIR(ss.st_mode) && !S_ISDIR(ds.st_mode))) {
        if (rename(src, dst) != 0) { xf_err(j, src, xf_errno_why(errno)); return 1; }
        return 0;
    }
    if (!(replace && S_ISDIR(ss.st_mode) && S_ISDIR(ds.st_mode))) {
        xf_err(j, src, S_ISDIR(ds.st_mode) ? "A folder with this name is in the way" : "A file with this name is in the way");
        return 1;
    }
    DIR *d = opendir(src);   /* merge: move each child, replacing files */
    if (!d) { xf_err(j, src, xf_errno_why(errno)); return 1; }
    int errs = 0;
    struct dirent *de;
    char cs[XF_PATH], cd[XF_PATH];
    while ((de = readdir(d)) != NULL && !xf_cancelled(j)) {
        if (skip_name(de->d_name)) continue;
        xf_join(cs, sizeof(cs), src, de->d_name);
        xf_join(cd, sizeof(cd), dst, de->d_name);
        if (!cs[0] || !cd[0]) { errs++; continue; }
        errs += xf_move_same(j, cs, cd, 1);
    }
    closedir(d);
    if (!errs && !xf_cancelled(j)) rmdir(src);
    return errs;
}

int xf_delete_tree(xf_job_t *j, const char *path) {
    struct stat st;
    if (xf_cancelled(j)) return 0;
    if (lstat(path, &st) != 0) { xf_err(j, path, xf_errno_why(errno)); return 1; }
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    int errs = 0;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (!d) { xf_err(j, path, xf_errno_why(errno)); return 1; }
        struct dirent *de;
        char c[XF_PATH];
        while ((de = readdir(d)) != NULL && !xf_cancelled(j)) {
            if (skip_name(de->d_name)) continue;
            xf_join(c, sizeof(c), path, de->d_name);
            if (c[0]) errs += xf_delete_tree(j, c);
        }
        closedir(d);
        if (xf_cancelled(j)) return errs;
    }
    if (j->st.dry) { simulate(j, 0, base); xf_progress(j, 0, 1, NULL); return errs; }
    if (!errs && (S_ISDIR(st.st_mode) ? rmdir(path) : unlink(path)) != 0) { xf_err(j, path, xf_errno_why(errno)); errs++; }
    xf_progress(j, 0, 1, base);
    return errs;
}

int xf_free_name(const char *dir, const char *name, int is_dir, char *out, size_t cap) {
    char stem[XF_NAME], ext[XF_NAME] = "";
    snprintf(stem, sizeof(stem), "%s", name);
    char *dot = is_dir ? NULL : strrchr(stem, '.');
    if (dot && dot != stem) { snprintf(ext, sizeof(ext), "%s", dot); *dot = '\0'; }
    int keep = 240 - (int)strlen(ext);
    if (keep < 1) keep = 1;
    for (int k = 2; k < 1000; ++k) {
        char cand[XF_NAME + 16], full[XF_PATH];
        struct stat st;
        snprintf(cand, sizeof(cand), "%.*s (%d)%s", keep, stem, k, ext);
        xf_join(full, sizeof(full), dir, cand);
        if (!full[0]) return -1;
        if (lstat(full, &st) != 0) { snprintf(out, cap, "%s", cand); return 0; }
    }
    return -1;
}
