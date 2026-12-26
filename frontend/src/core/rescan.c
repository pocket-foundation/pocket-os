/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/rescan.h"

#define RESCAN_MAX 8

static void (*g_fn[RESCAN_MAX])(void);
static int g_n;

void rescan_register(void (*fn)(void)) {
    for (int i = 0; i < g_n; ++i) if (g_fn[i] == fn) return;
    if (fn && g_n < RESCAN_MAX) g_fn[g_n++] = fn;
}

void rescan_all(void) {
    for (int i = 0; i < g_n; ++i) g_fn[i]();
}
