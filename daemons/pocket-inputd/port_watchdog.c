/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd port watchdog (docs/portmaster-integration.md section 4.3). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_watchdog.h"
#include "port_osd.h"
#include "port_sys.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define HOLD_MS        2000
#define HINT_MS        1000
#define KILL_GRACE_MS  3000

static char  g_pgid_path[256];
static int   g_active = 0;
static long  g_menu_since = 0, g_term_at = 0;
static pid_t g_term_pgid = 0;
static int   g_combined = 0;       /* another button went down during this hold of the modifier */
static int   g_hint, g_hinted;     /* "MENU + START closes the game" */
static int   g_latched = 0;        /* fired: wait for the modifier release before re-arming */
static int   g_quit_mod = 1, g_hold = 1;

static long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

void port_watchdog_init(void) {
    const char *run = getenv("POCKET_RUN_DIR");
    snprintf(g_pgid_path, sizeof(g_pgid_path), "%s/port.pgid", (run && run[0]) ? run : "/run/pocketos");
    /* The audio route helper (jack.c) is fire-and-forget: let the kernel reap it (no zombies). */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = SIG_DFL;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_NOCLDWAIT;
    sigaction(SIGCHLD, &sa, NULL);
}

const char *port_watchdog_pgid_path(void) { return g_pgid_path; }
void port_watchdog_set_active(int active) { g_active = active; }
int  port_watchdog_active(void) { return g_active; }

void port_watchdog_configure(int quit_needs_mod, int hold, int hint) {
    g_hint = hint && !hold;
    g_quit_mod = quit_needs_mod;
    g_hold = hold;
}

static pid_t read_pgid(void) {
    FILE *f = fopen(g_pgid_path, "r");
    if (!f) return 0;
    long v = 0;
    if (fscanf(f, "%ld", &v) != 1) v = 0;
    fclose(f);
    return v > 1 ? (pid_t)v : 0;   /* never signal pgid 0/1 (our own group / init) */
}

void port_watchdog_signal(int sig) {
    pid_t pg = read_pgid();
    if (pg) kill(-pg, sig);
}

void port_watchdog_quit(const char *why) {
    pid_t pg = read_pgid();
    if (!pg) return;
    fprintf(stderr, "pocket-inputd: %s, SIGTERM to port group %d\n", why, (int)pg);
    char p[256];
    ps_touch("port-quit", 1);   /* why: the runner puts it in the port's log */
    ps_put(ps_run("port-quit", p, sizeof(p)), why);
    kill(-pg, SIGTERM);
    kill(-pg, SIGCONT);   /* one that stands still would not hear it */
    g_term_pgid = pg;
    g_term_at = now_ms();
}

long port_watchdog_tick(int mod, int other, int quit) {
    long now = now_ms(), next = -1;
    if (g_term_pgid && now - g_term_at >= KILL_GRACE_MS) {
        if (kill(-g_term_pgid, 0) == 0) {
            fprintf(stderr, "pocket-inputd: port group %d ignored SIGTERM, sending SIGKILL\n", (int)g_term_pgid);
            kill(-g_term_pgid, SIGKILL);
        }
        g_term_pgid = 0;
    }
    if (g_term_pgid) next = g_term_at + KILL_GRACE_MS - now;
    if (!g_active) { g_menu_since = 0; g_combined = g_latched = g_hinted = 0; return next; }

    int chord = quit > 0 && (!g_quit_mod || mod);   /* mod+start, or a lone home/f1/f2 binding */
    if (!mod && !chord) { g_menu_since = 0; g_combined = g_latched = g_hinted = 0; return next; }
    if (mod && !g_menu_since) g_menu_since = now;
    if (!mod) g_menu_since = g_combined = 0;
    else if (other) g_combined = 1;
    if (g_hint && mod && !g_combined && !g_hinted) {
        long left = g_menu_since + HINT_MS - now;
        if (left <= 0) { g_hinted = 1; port_osd_show(OSD_HINT, 0, now); }
        else if (next < 0 || left < next) next = left;
    }
    if (!mod) g_hinted = 0;
    int held = g_hold && mod && !g_combined && now - g_menu_since >= HOLD_MS;
    if (g_latched || !(chord || held)) {
        if (!g_latched && g_hold && mod && !g_combined) {
            long left = g_menu_since + HOLD_MS - now;
            if (next < 0 || left < next) next = left;
        }
        return next;
    }
    g_latched = 1;
    port_watchdog_quit(chord ? "quit binding" : "hold");
    return g_term_pgid ? KILL_GRACE_MS : next;
}
