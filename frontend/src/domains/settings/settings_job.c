/* SPDX-License-Identifier: AGPL-3.0-only */
/* One system helper at a time (pocket-update, pocket-backup): posix_spawn in
 * its own process group, stdout + stderr on one pipe, read line by line on a
 * worker thread that blocks in read(). Each line updates job_state_t under a
 * mutex and wakes the main loop with a user event, so a running download
 * redraws about once a second (the helper prints progress once a second) and
 * an idle UI never polls. Line protocol: settings_sys.h, pocket-update header. */
#define _POSIX_C_SOURCE 200809L
#ifdef __linux__
#define _GNU_SOURCE   /* pipe2 */
#endif
#include "domains/settings/settings_sys.h"
#include "core/dev_mode.h"
#include "core/wake.h"
#include "core/fsx.h"

#include <errno.h>
#include <pthread.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

/* Plain pthreads, not SDL threads: a helper may outlive the UI's SDL_Quit
 * (the worker stays blocked on its pipe), and an SDL thread ending after
 * SDL_Quit crashes. After settings_sys_shutdown() workers make no SDL calls. */
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_wake_mu = PTHREAD_MUTEX_INITIALIZER;
static job_state_t g_job;
static pid_t       g_pid;
static int         g_down;   /* UI shutting down: no more SDL calls from workers */

static void lock(void)   { pthread_mutex_lock(&g_mu); }
static void unlock(void) { pthread_mutex_unlock(&g_mu); }

/* Any thread. */
void sys_wake(void) {
    pthread_mutex_lock(&g_wake_mu);
    if (!g_down) wake_ui();
    pthread_mutex_unlock(&g_wake_mu);
}

int sys_thread(void *(*fn)(void *), void *arg) {
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&at, 256 * 1024);
    int rc = pthread_create(&t, &at, fn, arg);
    pthread_attr_destroy(&at);
    return rc == 0 ? 0 : -1;
}

/* shell_destroy: stop the helper (a download resumes next time, a backup
 * removes its partial file) and keep workers away from SDL from now on. */
void settings_sys_shutdown(void) {
    job_cancel();
    pthread_mutex_lock(&g_wake_mu);
    g_down = 1;
    pthread_mutex_unlock(&g_wake_mu);
}

const char *sys_data_root(void) {
    const char *r = getenv("POCKET_FILES_ROOT");
    return (r && r[0]) ? r : "/mnt/SD1";
}

int sys_live(void) {
    if (!dev_snapshot_active()) return 1;
    const char *l = getenv("POCKETOS_SYS_LIVE");
    return l && l[0] == '1';
}

const char *sys_helper(const char *name) {
    static char buf[4][512];
    static int slot;
    char *p = buf[slot = (slot + 1) & 3];
    const char *dir = getenv("POCKET_LIBEXEC");
    static const char *const dirs[] = {"/usr/libexec/pocketos", "os/board/common/rootfs-overlay/usr/libexec/pocketos",
                                       "../os/board/common/rootfs-overlay/usr/libexec/pocketos"};
    if (dir && dir[0]) {
        snprintf(p, 512, "%.400s/%s", dir, name);
        if (access(p, X_OK) == 0) return p;
    }
    for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); ++i) {
        snprintf(p, 512, "%s/%s", dirs[i], name);
        if (access(p, X_OK) == 0) return p;
    }
    return NULL;
}

const char *sys_kv(const char *text, const char *key, char *out, size_t cap) {
    size_t kl = strlen(key);
    if (cap) out[0] = '\0';
    for (const char *l = text; l && *l; ) {
        const char *nl = strchr(l, '\n');
        size_t len = nl ? (size_t)(nl - l) : strlen(l);
        if (len > kl && strncmp(l, key, kl) == 0 && l[kl] == '=') {
            size_t n = len - kl - 1;
            if (n >= cap) n = cap - 1;
            memcpy(out, l + kl + 1, n);
            out[n] = '\0';
            break;
        }
        l = nl ? nl + 1 : NULL;
    }
    return out;
}

static void parse_line(char *line) {
    line[strcspn(line, "\r\n")] = '\0';
    long long d, t;
    if (sscanf(line, "progress %lld %lld", &d, &t) == 2) { g_job.done = d; g_job.total = t; return; }
    if (strncmp(line, "stage ", 6) == 0) {
        snprintf(g_job.stage, sizeof(g_job.stage), "%.31s", line + 6);
        g_job.done = g_job.total = 0;
        return;
    }
    static const char *const fin[] = {"ok ", "ready ", "done "};
    for (int i = 0; i < 3; ++i)
        if (strncmp(line, fin[i], strlen(fin[i])) == 0) { snprintf(g_job.result, sizeof(g_job.result), "%s", line); return; }
    const char *c = strstr(line, ": ");
    if (strncmp(line, "pocket-", 7) == 0 && c && (size_t)(c - line) < 20) {
        snprintf(g_job.error, sizeof(g_job.error), "%s", c + 2);
        if (g_job.error[0] >= 'a' && g_job.error[0] <= 'z') g_job.error[0] = (char)(g_job.error[0] - 32);
        return;
    }
    size_t ol = strlen(g_job.out), ll = strlen(line);
    if (ol + ll + 2 < sizeof(g_job.out)) { memcpy(g_job.out + ol, line, ll); g_job.out[ol + ll] = '\n'; g_job.out[ol + ll + 1] = '\0'; }
}

/* Raw read(), not stdio: a FILE blocked in fgets holds its lock, and exit()
 * flushes every FILE, so the UI could not quit while a helper ran. */
static void *worker(void *arg) {
    int fd = (int)(intptr_t)arg;
    char buf[1024];
    size_t len = 0;
    for (;;) {
        ssize_t got = read(fd, buf + len, sizeof(buf) - 1 - len);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        len += (size_t)got;
        char *start = buf, *nl;
        lock();
        while ((nl = memchr(start, '\n', len - (size_t)(start - buf))) != NULL) {
            *nl = '\0';
            parse_line(start);
            start = nl + 1;
        }
        unlock();
        len -= (size_t)(start - buf);
        memmove(buf, start, len);
        if (len == sizeof(buf) - 1) len = 0;   /* an endless line: drop it */
        sys_wake();
    }
    close(fd);
    int st = 0;
    pid_t pid = g_pid;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    lock();
    g_job.exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
    g_job.running = 0;
    g_job.finished = 1;
    g_pid = 0;
    unlock();
    sys_wake();
    return NULL;
}

/* Close-on-exec from the start: worker threads spawn concurrently, and a pipe
 * without it leaks into every other child, including the daemons they start
 * (wpa_supplicant, udhcpc), which then hold its write end forever: the reader
 * never sees EOF and the job stays busy ("connecting" / "turning off"). */
int job_start(int kind, const char *const argv[]) {
    if (!argv || !argv[0] || job_busy() || !sys_live()) return -1;
    int pfd[2];
    if (fsx_pipe(pfd) != 0) return -1;

    /* environ + POCKET_DATA (the helpers' data root) when the UI has none. */
    int n = 0;
    while (environ && environ[n]) ++n;
    char **envp = calloc((size_t)n + 2, sizeof(char *));
    char data[600];
    if (!envp) { close(pfd[0]); close(pfd[1]); return -1; }
    for (int i = 0; i < n; ++i) envp[i] = environ[i];
    if (!getenv("POCKET_DATA")) { snprintf(data, sizeof(data), "POCKET_DATA=%.580s", sys_data_root()); envp[n++] = data; }

    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    posix_spawn_file_actions_init(&fa);
    posix_spawnattr_init(&at);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, pfd[1], 1);
    posix_spawn_file_actions_adddup2(&fa, pfd[1], 2);
    sigset_t none, def;
    sigemptyset(&none);
    sigemptyset(&def);
    sigaddset(&def, SIGPIPE); sigaddset(&def, SIGTERM); sigaddset(&def, SIGINT); sigaddset(&def, SIGCHLD); sigaddset(&def, SIGHUP);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setsigdefault(&at, &def);
    posix_spawnattr_setpgroup(&at, 0);   /* own group: cancel stops curl / tar / gzip too */
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    pid_t pid = 0;
    int rc = posix_spawn(&pid, argv[0], &fa, &at, (char *const *)argv, envp);
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    free(envp);
    close(pfd[1]);
    if (rc != 0) { close(pfd[0]); return -1; }

    lock();
    memset(&g_job, 0, sizeof(g_job));
    g_job.kind = kind;
    g_job.running = 1;
    g_pid = pid;
    unlock();
    if (sys_thread(worker, (void *)(intptr_t)pfd[0]) != 0) {   /* cannot read it: stop it rather than leave it blocked on a full pipe */
        kill(-pid, SIGTERM);
        close(pfd[0]);
        while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) {}
        lock(); g_job.running = 0; g_job.finished = 1; g_job.exit_code = 1; g_pid = 0; unlock();
        return -1;
    }
    return 0;
}

void job_cancel(void) {
    lock();
    if (g_job.running && g_pid > 0) { kill(-g_pid, SIGTERM); g_job.cancelled = 1; }
    unlock();
}

void job_get(job_state_t *out) { lock(); *out = g_job; unlock(); }
int  job_busy(void) { lock(); int b = g_job.running; unlock(); return b; }

void job_clear(void) {
    lock();
    if (!g_job.running) memset(&g_job, 0, sizeof(g_job));
    unlock();
}
