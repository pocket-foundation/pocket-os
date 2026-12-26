/* SPDX-License-Identifier: AGPL-3.0-only */
/* Switches the speaker amplifier off in the dark while nothing plays (sys_amp.h). */
#include "core/sys_amp.h"
#include "core/sys_hw.h"
#include "core/sys_hw_priv.h"
#include "platform/platform.h"

#include <stdio.h>
#include <unistd.h>

static int g_rest;

/* The route script knows every rule (headphones, bluetooth, muted, silent switch). */
static void restore(void) {
    if (unlink(SYS_AMP_FLAG) != 0) return;   /* it was off anyway, or musicd was first */
    const char *argv[] = {"/bin/sh", "-c", "/usr/libexec/pocketos/pocket-audio-route auto >/dev/null 2>&1 </dev/null &", NULL};
    sys_hw_run(argv);
}

void sys_amp_rest(int on) {
    on = on ? 1 : 0;
    if (on == g_rest || !sys_hw_is_handheld()) return;
    g_rest = on;
    if (!on) { restore(); return; }
    if (plat_amp_is_on() != 1) return;
    FILE *f = fopen(SYS_AMP_FLAG, "w");   /* first the flag: without it nobody would switch it on again */
    if (!f) return;
    fclose(f);
    plat_amp(0);
}

void sys_amp_recover(void) { if (sys_hw_is_handheld()) restore(); }

void sys_amp_awake(void) { g_rest = 0; unlink(SYS_AMP_FLAG); }
