/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/job1.h"
#include "core/wake.h"

#include <stdlib.h>
#include <string.h>

static int thread_main(void *arg) {
    job1_t *w = arg;
    SDL_LockMutex(w->mx);
    for (;;) {
        while (w->state != 1 && !w->quit) SDL_CondWait(w->cv, w->mx);
        if (w->quit) break;
        memcpy(w->work, w->job, w->size);
        SDL_UnlockMutex(w->mx);
        w->run(w->work);
        SDL_LockMutex(w->mx);
        memcpy(w->job, w->work, w->size);
        w->state = 2;
        wake_ui();
    }
    SDL_UnlockMutex(w->mx);
    return 0;
}

int job1_start(job1_t *w) {
    if (w->thr) return 0;
    if (!w->mx) w->mx = SDL_CreateMutex();
    if (!w->cv) w->cv = SDL_CreateCond();
    if (!w->job) w->job = calloc(2, w->size);
    if (!w->mx || !w->cv || !w->job) return -1;
    w->work = (char *)w->job + w->size;
    w->quit = w->state = 0;
    w->thr = SDL_CreateThreadWithStackSize(thread_main, w->name, w->stack, w);
    return w->thr ? 0 : -1;
}

int job1_submit(job1_t *w, const void *job) {
    if (job1_start(w) != 0) return -1;
    SDL_LockMutex(w->mx);
    int ok = w->state == 0;
    if (ok) { memcpy(w->job, job, w->size); w->state = 1; SDL_CondSignal(w->cv); }
    SDL_UnlockMutex(w->mx);
    return ok ? 0 : -1;
}

/* 1 when the state is `st`, with a copy of the job in *out; moves on to `next`. */
static int peek(job1_t *w, int st, int next, void *out) {
    if (!w->thr) return 0;
    SDL_LockMutex(w->mx);
    int hit = w->state == st;
    if (hit && out) memcpy(out, w->job, w->size);
    if (hit) w->state = next;
    SDL_UnlockMutex(w->mx);
    return hit;
}

int job1_take(job1_t *w, void *out) { return peek(w, 2, 0, out); }
int job1_inflight(job1_t *w, void *out) { return peek(w, 1, 1, out); }
int job1_idle(job1_t *w) { return !w->thr || peek(w, 0, 0, NULL); }

void job1_stop(job1_t *w) {
    if (w->thr) {
        SDL_LockMutex(w->mx);
        w->quit = 1;
        SDL_CondSignal(w->cv);
        SDL_UnlockMutex(w->mx);
        SDL_WaitThread(w->thr, NULL);
        if (w->state == 2 && w->drop) w->drop(w->job);
    }
    if (w->cv) SDL_DestroyCond(w->cv);
    if (w->mx) SDL_DestroyMutex(w->mx);
    free(w->job);
    w->thr = NULL; w->cv = NULL; w->mx = NULL; w->job = w->work = NULL;
    w->state = 0;
}
