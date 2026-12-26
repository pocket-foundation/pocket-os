/* SPDX-License-Identifier: AGPL-3.0-only */
/* Chores for a helper thread, the newest request wins (later.h). */
#include "core/later.h"

#include <SDL.h>

enum { MAX = 4 };
static struct { void (*run)(void); Uint32 at; } g_wait[MAX];
static SDL_mutex  *g_mx;
static SDL_cond   *g_cv, *g_idle;
static SDL_Thread *g_thr;
static int         g_busy, g_hurry;

static int next(void) {   /* the one that is due first */
    int k = -1;
    for (int i = 0; i < MAX; ++i)
        if (g_wait[i].run && (k < 0 || (Sint32)(g_wait[i].at - g_wait[k].at) < 0)) k = i;
    return k;
}

static int worker(void *arg) {
    (void)arg;
    SDL_LockMutex(g_mx);
    for (;;) {
        Uint32 now = SDL_GetTicks();
        int k = next();
        if (k < 0) { SDL_CondBroadcast(g_idle); SDL_CondWait(g_cv, g_mx); continue; }
        Sint32 left = (Sint32)(g_wait[k].at - now);
        if (left > 0 && !g_hurry) { SDL_CondWaitTimeout(g_cv, g_mx, (Uint32)left); continue; }
        void (*run)(void) = g_wait[k].run;
        g_wait[k].run = NULL;
        g_busy = 1;
        SDL_UnlockMutex(g_mx);
        run();
        SDL_LockMutex(g_mx);
        g_busy = 0;
    }
    return 0;
}

void later_run(void (*run)(void), unsigned wait_ms) {
    if (!g_thr) {   /* always asked from the main thread */
        if (!g_mx) { g_mx = SDL_CreateMutex(); g_cv = SDL_CreateCond(); g_idle = SDL_CreateCond(); }
        if (g_mx && g_cv && g_idle) g_thr = SDL_CreateThread(worker, "later", NULL);
        if (!g_thr) { run(); return; }
        SDL_DetachThread(g_thr);   /* it lives as long as the process */
    }
    SDL_LockMutex(g_mx);
    int at = -1;
    for (int i = MAX - 1; i >= 0; --i) if (!g_wait[i].run) at = i;
    for (int i = 0; i < MAX; ++i) if (g_wait[i].run == run) at = i;
    if (at >= 0) { g_wait[at].run = run; g_wait[at].at = SDL_GetTicks() + wait_ms; }
    SDL_CondSignal(g_cv);
    SDL_UnlockMutex(g_mx);
    if (at < 0) run();   /* more kinds of chores than places: not lost */
}

void later_flush(void) {
    if (!g_thr) return;
    SDL_LockMutex(g_mx);
    g_hurry = 1;
    SDL_CondSignal(g_cv);
    while (next() >= 0 || g_busy) SDL_CondWait(g_idle, g_mx);
    g_hurry = 0;
    SDL_UnlockMutex(g_mx);
}
