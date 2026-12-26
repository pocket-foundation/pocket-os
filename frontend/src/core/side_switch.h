/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Side switch (the two-position "FN" slide switch on the TrimUI Brick Pro).
 *
 * pocket-inputd debounces the pin and writes its RAW level to
 * /run/pocketos/side-switch ("0" or "1", replaced with rename();
 * docs/brick-pro-hardware.md "Side switch"). This module watches that file with
 * inotify on /run/pocketos (no polling; a 1 s stat fallback without inotify) and
 * turns the raw level into on / off: raw 1 = on, unless prefs side_invert (the
 * switch read raw 0 on the test unit as shipped, so that position is "off").
 * What "on" does is prefs side_fn (applied by shell/shell_keys.c).
 * Desktop / snapshots: no file, the state is off until side_switch_sim_toggle(). */

enum {
    SIDE_FN_SILENT = 0,   /* speaker and ui sounds off; headphones / bluetooth keep playing */
    SIDE_FN_LOCK,         /* pocket protection: every button but power ignored */
    SIDE_FN_DND,          /* do not disturb */
    SIDE_FN_PERF,         /* cpu profile: on = turbo, off = the saved profile (settings > battery & sleep) */
    SIDE_FN_LIGHTS,       /* on = leds follow the template, off = leds dark */
    SIDE_FN_STEALTH,      /* on = silent + leds dark */
    SIDE_FN_OFF,          /* does nothing */
    SIDE_FN_COUNT
};

/* Re-reads the level if the file changed. Returns 1 when on/off changed since
 * the last call (also after side_switch_sim_toggle / a side_invert change). */
int  side_switch_poll(void);
int  side_switch_raw(void);      /* -1 unknown (no daemon file), else 0 / 1 */
int  side_switch_on(void);       /* 1 on, 0 off (unknown counts as off) */
void side_switch_sim_toggle(void);   /* snapshots / desktop: flip a simulated level */
const char *side_switch_fn_label(int fn);   /* "silent", "lock buttons", ... */
