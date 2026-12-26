/* SPDX-License-Identifier: AGPL-3.0-only */
/* Main-loop wakeup pipe (core/wake.h). A self-pipe rather than an eventfd so
 * the desktop build (macOS) shares the code. */
#define _POSIX_C_SOURCE 200809L
#include "core/wake.h"

#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

static int           g_fd[2] = {-1, -1};
static SDL_threadID  g_main;

static int on_event(void *ud, SDL_Event *e) {
    (void)ud; (void)e;
    /* Events the main thread adds itself (SDL_PumpEvents: pad, keys) are
     * drained in the same loop pass; only other threads need the pipe. */
    if (SDL_ThreadID() != g_main) wake_signal();
    return 0;
}

void wake_init(void) {
    if (g_fd[0] >= 0) return;
    g_main = SDL_ThreadID();
    if (pipe(g_fd) != 0) { g_fd[0] = g_fd[1] = -1; return; }
    for (int i = 0; i < 2; ++i) {
        fcntl(g_fd[i], F_SETFL, fcntl(g_fd[i], F_GETFL) | O_NONBLOCK);
        fcntl(g_fd[i], F_SETFD, FD_CLOEXEC);   /* games, ports and helpers never inherit it */
    }
    SDL_AddEventWatch(on_event, NULL);
}

int wake_fd(void) { return g_fd[0]; }

void wake_signal(void) {
    if (g_fd[1] < 0) return;
    int saved = errno;
    char c = 1;
    ssize_t n = write(g_fd[1], &c, 1);   /* full pipe (EAGAIN): already signalled */
    (void)n;
    errno = saved;
}

void wake_ui(void) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_USEREVENT;   /* the main loop ignores it: it only has to wake and redraw */
    SDL_PushEvent(&e);
}

Uint32 wake_timer(Uint32 interval, void *arg) { (void)interval; (void)arg; wake_ui(); return 0; }

int wake_drain(void) {
    if (g_fd[0] < 0) return 0;
    char buf[64];
    int any = 0;
    while (read(g_fd[0], buf, sizeof(buf)) > 0) any = 1;
    return any;
}
