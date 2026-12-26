/* SPDX-License-Identifier: AGPL-3.0-only */
#define _DEFAULT_SOURCE   /* on_exit() */
#include "main_exit.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#ifdef __linux__
/* Registered before any other handler, so it runs last of them (after the rom
 * cache cleanup) but before glibc's _dl_fini, which was registered before main. */
static void exit_fast(int status, void *arg) {
    (void)arg;
    fflush(NULL);
    _exit(status);
}
#endif

void main_exit_install(void) {
#ifdef __linux__
    on_exit(exit_fast, NULL);
#endif
}
