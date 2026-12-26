/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Main-loop wakeup (docs/ux/screen-timeout.md "idle wait"). The handheld main
 * loop sleeps in poll() on the pad, power key and headphone jack evdev nodes
 * plus the read end of this pipe, not in SDL_WaitEventTimeout (SDL 2.28's
 * dummy video driver turns that into PumpEvents + SDL_Delay(1): ~900 wakeups/s).
 * Any thread with news for the UI (a decoded cover, an mpv frame, a job result)
 * calls wake_signal(). SDL_PushEvent from a worker thread wakes it too:
 * wake_init() installs an SDL event watch, so existing "push a user event to
 * wake the loop" code keeps working unchanged. Async-signal and thread safe. */

#include <SDL.h>

void wake_init(void);      /* main thread, after SDL_Init */
int  wake_fd(void);        /* read end for poll(); -1 when unavailable */
void wake_signal(void);    /* any thread: the next (or current) wait returns */
/* The same for desktop too, where the loop waits for SDL events: what workers
 * and timers call when they have news to draw. */
void wake_ui(void);
Uint32 wake_timer(Uint32 interval, void *arg);   /* one-shot SDL_AddTimer callback: wake_ui() */
/* Main thread after the wait: empties the pipe; 1 = something signalled. */
int  wake_drain(void);
