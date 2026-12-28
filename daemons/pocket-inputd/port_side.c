/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd side switch in a port (see port_side.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_side.h"
#include "port_levels.h"
#include "port_osd.h"
#include "port_sys.h"
#include "side_switch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { SILENT = 0, LOCK, DND, PERF, LIGHTS, STEALTH, OFF };   /* core/side_switch.h of the UI */
enum { BALANCED = 0, POWERSAVE, TURBO };                      /* core/sys_hw.h */
#define LED_BIN "/usr/libexec/pocketos/pocket-led"
#define CPU "/sys/devices/system/cpu/cpu0/cpufreq/"           /* one policy for all four cores */
#define GOV "/sys/devices/system/cpu/cpufreq/"

static int g_on, g_fn = OFF, g_invert, g_cpu, g_state, g_locked, g_batt;

static int is_on(int raw) { return raw >= 0 && (raw == 1) != g_invert; }

void port_side_active(int on) {
    if (on == g_on) return;
    g_on = on;
    g_locked = 0;
    g_fn = OFF;
    if (!on) return;
    char p[256], b[64];
    int fn, inv, cpu;
    if (ps_word(ps_run("port-side", p, sizeof(p)), b, sizeof(b)) == 0 && sscanf(b, "%d %d %d", &fn, &inv, &cpu) == 3) {
        g_fn = fn; g_invert = inv != 0; g_cpu = cpu;
    }
    g_state = is_on(side_switch_raw());   /* the UI has put this into effect already */
    g_batt = 0;
}

int port_side_locked(void) { return g_on && g_locked; }
int port_side_muted(void) { return ps_there("speaker-mute"); }

static void put_khz(const char *key, int khz) {
    char p[128], b[16];
    if (khz <= 0) return;
    snprintf(p, sizeof(p), CPU "%s", key);
    snprintf(b, sizeof(b), "%d\n", khz);
    ps_put(p, b);
}

/* cpu_apply() of core/sys_power.c. */
void port_side_cpu(int dark) {
    if (!g_on) return;
    int lo = ps_int(CPU "cpuinfo_min_freq", 0), hi = ps_int(CPU "cpuinfo_max_freq", 0), cap = hi;
    if (lo <= 0 || hi <= 0) return;
    put_khz("scaling_min_freq", lo);
    if (dark) { put_khz("scaling_max_freq", lo); return; }
    int prof = g_fn == PERF && g_state ? TURBO : g_cpu;
    if (prof == POWERSAVE) {   /* the highest step up to 60 % */
        char steps[256], *save = NULL;
        int best = 0;
        ps_word(CPU "scaling_available_frequencies", steps, sizeof(steps));
        for (char *t = strtok_r(steps, " ", &save); t; t = strtok_r(NULL, " ", &save))
            if (atoi(t) <= hi / 10 * 6 && atoi(t) > best) best = atoi(t);
        cap = best ? best : hi / 10 * 6;
    }
    ps_put(CPU "scaling_governor", prof == TURBO ? "performance\n" : prof == POWERSAVE ? "conservative\n" : "ondemand\n");
    if (prof == BALANCED) { ps_put(GOV "ondemand/sampling_rate", "50000\n"); ps_put(GOV "ondemand/up_threshold", "80\n"); }
    if (prof == POWERSAVE) { ps_put(GOV "conservative/sampling_rate", "50000\n"); ps_put(GOV "conservative/freq_step", "20\n"); }
    put_khz("scaling_max_freq", cap);
}

/* The UI left both of its settings files: leds-lit.conf and leds-dark.conf. */
void port_side_lights(int dark, int battery) {
    static const char *const BATT[3] = {"ok", "low", "critical"};
    static char env[300];
    char p[256];
    if (!g_on) return;
    g_batt = battery;
    int unlit = (g_fn == LIGHTS && !g_state) || (g_fn == STEALTH && g_state);
    ps_run(unlit ? "leds-dark.conf" : "leds-lit.conf", p, sizeof(p));
    if (access(p, R_OK) != 0) return;
    snprintf(env, sizeof(env), "POCKET_LED_CONF=%s", p);
    const char *argv[] = {LED_BIN, "state", dark ? "off" : "on", BATT[battery], NULL};
    ps_spawn(env, argv);
}

void port_side_flip(int raw, int dark, long now) {
    if (!g_on || g_fn == OFF || is_on(raw) == g_state) return;
    g_state = is_on(raw);
    if (g_fn == SILENT || g_fn == STEALTH) {
        ps_touch("speaker-mute", g_state);
        ps_touch("mute-switch", g_state);   /* a volume key says why nothing is heard (port_levels.c) */
        ps_touch("side-hand", 0);           /* a mute by hand from before counts no more */
        port_levels_sound(!dark);
    }
    if (g_fn == LOCK) g_locked = g_state;
    if (g_fn == PERF && !dark) port_side_cpu(0);
    if (g_fn == LIGHTS || g_fn == STEALTH) port_side_lights(dark, g_batt);
    if (!dark) port_osd_show(OSD_SIDE, g_state, now);
}
