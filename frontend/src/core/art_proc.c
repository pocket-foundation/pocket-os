/* SPDX-License-Identifier: AGPL-3.0-only */
/* pocket-scraper child process helper (spawn in its own process group, progress
 * lines on fd 3 through a non-blocking pipe, bounded reads per tick). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* pipe2, kill */
#endif
#include "core/art_priv.h"
#include "core/launcher.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

#define KILL_AFTER 8000u
#define MAX_ARGS   (32 + 4 * ART_MAX_SYS + 2 * 8)   /* --system / --exclude-system per system, --root x 8 */

const char *art_proc_bin(void) {
    static const char *cands[] = {
        NULL, /* $POCKET_SCRAPER */
        "/usr/bin/pocket-scraper",
        "../daemons/pocket-scraper/target/release/pocket-scraper",   /* desktop preview (cwd frontend/) */
    };
    cands[0] = getenv("POCKET_SCRAPER");
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); ++i)
        if (cands[i] && cands[i][0] && access(cands[i], X_OK) == 0) return cands[i];
    return NULL;
}

int art_split(char *line, char **f, int max) {
    int n = 0;
    char *p = line;
    while (n < max) {
        f[n++] = p;
        char *t = strchr(p, '\t');
        if (!t) break;
        *t = '\0';
        p = t + 1;
    }
    return n;
}

int art_proc_spawn(art_proc_t *p, const char *const *args, char *err, size_t cap) {
    const char *bin = art_proc_bin();
    if (!bin) { snprintf(err, cap, "Covers are not part of this build"); return -1; }
    const char *argv[MAX_ARGS];
    int ac = 0;
    argv[ac++] = bin;
    for (int i = 0; args[i] && ac < MAX_ARGS - 20; ++i) argv[ac++] = args[i];
    argv[ac++] = "--progress-fd"; argv[ac++] = "3";
    int nroots = 0;
    for (int i = 0; i < 8 && art_job_root(i) && ac < MAX_ARGS - 3; ++i) { argv[ac++] = "--root"; argv[ac++] = art_job_root(i); ++nroots; }
    argv[ac] = NULL;
    if (!nroots) { snprintf(err, cap, "No games found on the card"); return -1; }

    int pfd[2];
    if (pipe2(pfd, O_CLOEXEC) != 0) { snprintf(err, cap, "Couldn't start getting covers"); return -1; }
    char logp[320];
    const char *run = launcher_run_dir();
    snprintf(logp, sizeof(logp), "%s/pocket-scraper.log", run ? run : "/tmp");
    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    posix_spawn_file_actions_init(&fa);
    posix_spawnattr_init(&at);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, 2, logp, O_WRONLY | O_CREAT | O_APPEND, 0644);
    posix_spawn_file_actions_adddup2(&fa, pfd[1], 3);    /* dup2 clears O_CLOEXEC on fd 3 */
    sigset_t none, def;
    sigemptyset(&none);
    sigemptyset(&def);
    sigaddset(&def, SIGPIPE); sigaddset(&def, SIGTERM); sigaddset(&def, SIGINT); sigaddset(&def, SIGCHLD);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setsigdefault(&at, &def);
    posix_spawnattr_setpgroup(&at, 0);                   /* own group: signals reach only the scraper */
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    pid_t pid = 0;
    int rc = (pfd[1] == 3) ? EINVAL : posix_spawn(&pid, bin, &fa, &at, (char *const *)argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    close(pfd[1]);
    if (rc != 0) { close(pfd[0]); snprintf(err, cap, "Couldn't start getting covers"); return -1; }
    fcntl(pfd[0], F_SETFL, fcntl(pfd[0], F_GETFL) | O_NONBLOCK);
    p->pid = pid;
    p->fd = pfd[0];
    p->len = 0;
    p->exit = -1;
    p->term_at = 0;
    return 0;
}

int art_proc_alive(const art_proc_t *p) { return p->pid > 0; }

static void feed(art_proc_t *p, const char *buf, ssize_t n, art_line_fn fn, void *user) {
    for (ssize_t i = 0; i < n; ++i) {
        if (buf[i] == '\n') { p->line[p->len] = '\0'; if (fn) fn(p->line, user); p->len = 0; }
        else if (p->len + 1 < sizeof(p->line)) p->line[p->len++] = buf[i];
    }
}

int art_proc_poll(art_proc_t *p, art_line_fn fn, void *user) {
    if (p->pid <= 0 && p->fd < 0) return 0;
    char buf[1024];
    int eof = 0;
    for (int guard = 0; p->fd >= 0 && guard < 16; ++guard) {   /* bounded per tick */
        ssize_t n = read(p->fd, buf, sizeof(buf));
        if (n > 0) { feed(p, buf, n, fn, user); continue; }
        if (n == 0) eof = 1;
        else if (errno == EINTR) continue;
        else if (errno != EAGAIN && errno != EWOULDBLOCK) eof = 1;
        break;
    }
    if (eof && p->fd >= 0) { close(p->fd); p->fd = -1; }
    if (p->term_at && p->pid > 0 && SDL_GetTicks() - p->term_at > KILL_AFTER) { kill(-p->pid, SIGKILL); p->term_at = 0; }
    if (p->pid <= 0) return 0;
    int wst = 0;
    pid_t w = waitpid(p->pid, &wst, WNOHANG);
    if (w != p->pid && !(w < 0 && errno == ECHILD)) return 0;
    p->pid = 0;
    p->exit = w < 0 ? 1 : WIFEXITED(wst) ? WEXITSTATUS(wst) : 128 + (WIFSIGNALED(wst) ? WTERMSIG(wst) : 0);
    if (p->exit == 128 + SIGTERM || p->exit == 128 + SIGKILL || p->exit == 128 + SIGINT) p->exit = 130;
    if (p->fd >= 0) {                                    /* last lines written before exit */
        ssize_t n;
        while ((n = read(p->fd, buf, sizeof(buf))) > 0) feed(p, buf, n, fn, user);
        close(p->fd);
        p->fd = -1;
    }
    return 1;
}

void art_proc_signal(art_proc_t *p, int sig) {
    if (p->pid <= 0) return;
    kill(-p->pid, sig);
    if (!p->term_at) p->term_at = SDL_GetTicks() ? SDL_GetTicks() : 1;
}

void art_proc_stop_wait(art_proc_t *p, int sig, int ms) {
    if (p->pid > 0) {
        kill(-p->pid, sig);
        for (int i = 0; i < ms / 50 && waitpid(p->pid, NULL, WNOHANG) == 0; ++i) usleep(50 * 1000);
        if (waitpid(p->pid, NULL, WNOHANG) == 0) { kill(-p->pid, SIGKILL); waitpid(p->pid, NULL, 0); }
        p->pid = 0;
        p->exit = 130;
    }
    if (p->fd >= 0) { close(p->fd); p->fd = -1; }
}
