/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd small files and helpers (see port_sys.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_sys.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

const char *ps_run(const char *name, char *out, size_t cap) {
    const char *run = getenv("POCKET_RUN_DIR");
    snprintf(out, cap, "%s/%s", run && run[0] ? run : "/run/pocketos", name);
    return out;
}

int ps_there(const char *name) {
    char p[256];
    return access(ps_run(name, p, sizeof(p)), F_OK) == 0;
}

int ps_word(const char *path, char *out, size_t cap) {
    out[0] = '\0';
    FILE *f = fopen(path, "re");
    if (!f) return -1;
    if (!fgets(out, (int)cap, f)) out[0] = '\0';
    fclose(f);
    out[strcspn(out, "\r\n")] = '\0';
    return 0;
}

int ps_int(const char *path, int none) {
    char b[32], *end;
    if (ps_word(path, b, sizeof(b)) != 0) return none;
    long v = strtol(b, &end, 10);
    return end == b ? none : (int)v;
}

int ps_put(const char *path, const char *text) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t n = strlen(text);
    ssize_t k = write(fd, text, n);
    close(fd);
    return k == (ssize_t)n ? 0 : -1;
}

void ps_touch(const char *name, int there) {
    char p[256];
    ps_run(name, p, sizeof(p));
    if (!there) { unlink(p); return; }
    int fd = open(p, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
    if (fd >= 0) close(fd);
}

void ps_spawn(const char *env, const char *const argv[]) {
    if (access(argv[0], X_OK) != 0) return;
    pid_t pid = fork();   /* SA_NOCLDWAIT (port_watchdog_init): no zombie */
    if (pid != 0) return;
    signal(SIGCHLD, SIG_DFL);   /* a script waits for its own children */
    if (env) putenv((char *)(size_t)env);
    int nul = open("/dev/null", O_RDWR);
    if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
    execv(argv[0], (char *const *)(size_t)argv);
    _exit(127);
}
