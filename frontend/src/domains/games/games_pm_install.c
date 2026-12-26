/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* setsid, kill, fsync, unsetenv (pkg-config sdl2 usually defines it) */
#endif
#include "domains/games/games_pm_install.h"
#include "core/dev_mode.h"
#include "core/launcher.h"

#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static pid_t        g_pid = 0;        /* our child (0 = none) */
static pid_t        g_ext_pid = 0;    /* pid from the status file (installer outlived a UI restart) */
static pmi_status_t g_st;
static Uint32       g_last_poll = 0;
static char         g_status_path[320];
static int          g_child_rc = -1;  /* exit code of our finished child, -1 = none */

static void reap(void) {
    int wst = 0;
    if (g_pid > 0 && waitpid(g_pid, &wst, WNOHANG) == g_pid) {
        g_pid = 0;
        g_child_rc = WIFEXITED(wst) ? WEXITSTATUS(wst) : 128 + (WIFSIGNALED(wst) ? WTERMSIG(wst) : 0);
    }
}

/* Status lives next to the handoff files; desktop falls back to $XDG_RUNTIME_DIR or /tmp. */
static const char *status_path(void) {
    if (g_status_path[0]) return g_status_path;
    if (dev_snapshot_active()) {   /* snapshots read a read-only fixture (or nothing), never /run */
        const char *fx = getenv("POCKETOS_SNAPSHOT_PM_STATUS");
        if (!fx || !fx[0]) return NULL;
        snprintf(g_status_path, sizeof(g_status_path), "%s", fx);
        return g_status_path;
    }
    const char *dir = launcher_run_dir();
    char alt[256];
    if (!dir) {
        const char *x = getenv("XDG_RUNTIME_DIR");
        snprintf(alt, sizeof(alt), "%s/pocketos", (x && x[0]) ? x : "/tmp");
        if (mkdir(alt, 0700) != 0 && errno != EEXIST) return NULL;
        dir = alt;
    }
    snprintf(g_status_path, sizeof(g_status_path), "%s/portmaster-install", dir);
    return g_status_path;
}

static const char *find_installer(void) {
    static const char *cands[] = {
        NULL, /* $POCKET_PM_INSTALLER */
        "/usr/libexec/pocketos/pocket-portmaster-install",
        "../os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-portmaster-install",
    };
    cands[0] = getenv("POCKET_PM_INSTALLER");
    for (size_t i = 0; i < sizeof(cands) / sizeof(cands[0]); ++i)
        if (cands[i] && cands[i][0] && access(cands[i], X_OK) == 0) return cands[i];
    return NULL;
}

int pm_install_start(const char *ports_dir, char *err, size_t cap) {
    if (dev_snapshot_active()) { snprintf(err, cap, "Downloads are off in snapshot mode"); return -1; }
    if (pm_install_running()) { snprintf(err, cap, "PortMaster download already running"); return -1; }
    const char *sh = find_installer(), *st = status_path();
    if (!sh) { snprintf(err, cap, "Installer missing from this build"); return -1; }
    if (!st || !ports_dir || !ports_dir[0]) { snprintf(err, cap, "No place to save PortMaster"); return -1; }
    unlink(st);
    memset(&g_st, 0, sizeof(g_st));
    pid_t pid = fork();
    if (pid < 0) { snprintf(err, cap, "Could not start installer"); return -1; }
    if (pid == 0) {
        setsid();                                 /* own process group: cancel kills curl too */
        char logp[352];
        snprintf(logp, sizeof(logp), "%s.log", st);
        int fd = open(logp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        int nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) { dup2(nul, 0); close(nul); }
        if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
        execl(sh, sh, "--ports-dir", ports_dir, "--status", st, (char *)NULL);
        _exit(127);
    }
    g_pid = pid;
    g_ext_pid = 0;
    g_child_rc = -1;
    g_st.state = PMI_RUNNING;
    snprintf(g_st.phase, sizeof(g_st.phase), "connecting");
    snprintf(g_st.msg, sizeof(g_st.msg), "Starting");
    g_last_poll = 0;
    return 0;
}

static void parse_status(void) {
    const char *p = status_path();
    FILE *f = p ? fopen(p, "r") : NULL;
    if (!f) { if (!g_pid) g_st.state = PMI_IDLE; return; }
    char line[256];
    pmi_status_t s;
    memset(&s, 0, sizeof(s));
    pid_t pid = 0;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        if (!strcmp(k, "state")) s.state = !strcmp(v, "done") ? PMI_DONE : !strcmp(v, "error") ? PMI_ERROR : PMI_RUNNING;
        else if (!strcmp(k, "phase")) snprintf(s.phase, sizeof(s.phase), "%s", v);
        else if (!strcmp(k, "pct"))   s.pct = atoi(v);
        else if (!strcmp(k, "bytes")) s.bytes = atoll(v);
        else if (!strcmp(k, "total")) s.total = atoll(v);
        else if (!strcmp(k, "msg"))   snprintf(s.msg, sizeof(s.msg), "%s", v);
        else if (!strcmp(k, "pid"))   pid = (pid_t)atoi(v);
    }
    fclose(f);
    if (s.pct < 0) s.pct = 0;
    if (s.pct > 100) s.pct = 100;
    /* "running" from an installer that is gone (crash, power loss) is a failure, not a hang. */
    if (s.state == PMI_RUNNING && !g_pid && !dev_snapshot_active()) {
        if (pid > 0 && kill(pid, 0) == 0) g_ext_pid = pid;
        else { s.state = PMI_ERROR; snprintf(s.msg, sizeof(s.msg), "Download interrupted: try again"); g_ext_pid = 0; }
    }
    g_st = s;
}

const pmi_status_t *pm_install_status(void) {
    Uint32 now = SDL_GetTicks();
    if (g_last_poll && now - g_last_poll < 250) return &g_st;
    g_last_poll = now ? now : 1;
    if (dev_snapshot_active()) { parse_status(); return &g_st; }
    reap();
    parse_status();
    if (g_child_rc > 0 && g_st.state != PMI_ERROR) {
        g_st.state = PMI_ERROR;
        snprintf(g_st.msg, sizeof(g_st.msg), "Installer stopped (code %d)", g_child_rc);
    }
    return &g_st;
}

int pm_install_running(void) {
    if (dev_snapshot_active()) return pm_install_status()->state == PMI_RUNNING;
    reap();
    if (g_pid > 0) return 1;
    return g_ext_pid > 0 && kill(g_ext_pid, 0) == 0;
}

void pm_install_cancel(void) {
    pid_t p = g_pid > 0 ? g_pid : g_ext_pid;
    if (p > 0) kill(-p, SIGTERM);                 /* session leader pid == pgid */
    g_last_poll = 0;
}

void pm_install_clear(void) {
    if (pm_install_running()) return;
    const char *p = status_path();
    if (p) unlink(p);
    g_child_rc = -1;
    memset(&g_st, 0, sizeof(g_st));
    g_last_poll = 0;
}
