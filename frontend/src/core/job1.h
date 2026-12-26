/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* A background thread that does one job at a time, no queue: the main thread
 * submits when it is idle and takes the finished job in its render pass (the
 * end of a job wakes the main loop). A job is a plain struct of `size` bytes,
 * copied in and out; run() fills its result fields.
 *
 *   static void decode(void *job);             // on the worker
 *   static job1_t W = {.name = "photos-decode", .stack = 1 << 20,
 *                      .size = sizeof(my_job_t), .run = decode, .drop = my_free}; */
#include <SDL.h>
#include <stddef.h>

typedef struct {
    const char *name;
    size_t      stack, size;
    void      (*run)(void *job);     /* worker thread */
    void      (*drop)(void *job);    /* frees the result of a finished job nobody took; may be NULL */
    /* private, zero */
    SDL_Thread *thr;
    SDL_mutex  *mx;
    SDL_cond   *cv;
    int         state, quit;         /* 0 idle, 1 queued / running, 2 done (waiting to be taken) */
    void       *job, *work;
} job1_t;

int  job1_start(job1_t *w);                    /* 0 running; submit starts it by itself */
int  job1_submit(job1_t *w, const void *job);  /* 0 accepted, -1 busy or no thread */
int  job1_take(job1_t *w, void *out);          /* 1: the finished job was moved to *out */
int  job1_inflight(job1_t *w, void *out);      /* 1 while queued or running, with a copy in *out (NULL ok) */
int  job1_idle(job1_t *w);                     /* nothing running and nothing left to take */
void job1_stop(job1_t *w);                     /* waits for the running job, drops its result; may be started again */
