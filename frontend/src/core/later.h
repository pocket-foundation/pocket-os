/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Small chores that must not hold up the main thread (a settings file, a helper program), on one thread
 * of their own. Asking again before a chore has run only moves it: run() has to take the newest values
 * itself. The thread sleeps while nothing waits. */
void later_run(void (*run)(void), unsigned wait_ms);   /* once, wait_ms after the last request for it */
void later_flush(void);                                /* all that waits runs now; returns when it is done */
