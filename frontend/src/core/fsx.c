/* SPDX-License-Identifier: AGPL-3.0-only */
#ifdef __linux__
#define _GNU_SOURCE   /* pipe2 */
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include "core/fsx.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

extern char **environ;

FILE *fsx_begin(fsx_out_t *o, const char *path) {
    o->f = NULL;
    if (snprintf(o->path, sizeof(o->path), "%s", path) >= (int)sizeof(o->path)) return NULL;
    snprintf(o->tmp, sizeof(o->tmp), "%s.tmp", path);
    return o->f = fopen(o->tmp, "wb");
}

int fsx_commit(fsx_out_t *o, int durable) {
    if (!o->f) return -1;
    int ok = fflush(o->f) == 0 && !ferror(o->f);
    if (ok && durable) ok = fsync(fileno(o->f)) == 0 || errno == EINVAL;   /* a file system without fsync */
    ok = (fclose(o->f) == 0) && ok;
    o->f = NULL;
    if (ok && rename(o->tmp, o->path) == 0) return 0;
    remove(o->tmp);
    return -1;
}

int fsx_write(const char *path, const void *a, size_t an, const void *b, size_t bn, int durable) {
    fsx_out_t o;
    if (!fsx_begin(&o, path)) return -1;
    if (an) fwrite(a, 1, an, o.f);
    if (bn) fwrite(b, 1, bn, o.f);
    return fsx_commit(&o, durable);   /* a short write leaves ferror() set */
}

int fsx_pipe(int p[2]) {
#ifdef __linux__
    return pipe2(p, O_CLOEXEC);   /* no gap in which another thread's child could inherit it */
#else
    if (pipe(p) != 0) return -1;
    fcntl(p[0], F_SETFD, FD_CLOEXEC);
    fcntl(p[1], F_SETFD, FD_CLOEXEC);
    return 0;
#endif
}

void str_copy(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void str_size(char *out, size_t cap, long long b) {
    if (b < 1024) snprintf(out, cap, "%lld B", b);
    else if (b < 1048576) snprintf(out, cap, "%.1f KB", (double)b / 1024.0);
    else if (b < 1073741824) snprintf(out, cap, "%.1f MB", (double)b / 1048576.0);
    else snprintf(out, cap, "%.2f GB", (double)b / 1073741824.0);
}

int fsx_spawn(pid_t *pid, const char *file, const posix_spawn_file_actions_t *fa, char *const argv[]) {
    posix_spawnattr_t at;
    sigset_t none;
    sigemptyset(&none);
    posix_spawnattr_init(&at);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
    int rc = posix_spawnp(pid, file, fa, &at, argv, environ);
    posix_spawnattr_destroy(&at);
    return rc;
}

void fsx_child_signals(void) {
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
}
