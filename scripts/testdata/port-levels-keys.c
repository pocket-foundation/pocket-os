/* SPDX-License-Identifier: AGPL-3.0-only */
/* The keys' side of scripts/test-port-levels.sh: a port runs, keys are pressed and held (daemons/pocket-inputd/port_levels.c). */
#include "port_levels.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static char D[200];
static int bad;
static void put(const char *n, const char *t) { char p[256]; snprintf(p, sizeof(p), "%s/%s", D, n); FILE *f = fopen(p, "w"); fputs(t, f); fclose(f); }
static int there(const char *n) { char p[256]; snprintf(p, sizeof(p), "%s/%s", D, n); return access(p, F_OK) == 0; }
static void is(const char *what, const char *want) {
    char p[256], b[128] = "";
    snprintf(p, sizeof(p), "%s/port-levels", D);
    FILE *f = fopen(p, "r");
    if (f) { b[fread(b, 1, sizeof(b) - 1, f)] = '\0'; fclose(f); }
    int ok = !strcmp(b, want);
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) { printf("got <%s> want <%s>\n", b, want); bad = 1; }
}
static void start(const char *vol, const char *light) {
    char p[256];
    port_levels_active(0);
    snprintf(p, sizeof(p), "%s/port-levels", D); unlink(p);
    put("volume", vol); put("light", light);
    port_levels_active(1);
    port_levels_tick(0, 0, 0);
}
int main(void) {
    snprintf(D, sizeof(D), "%s", getenv("POCKET_RUN_DIR"));
    start("60\n", "70\n");
    is("nothing touched, nothing to save", "");
    port_levels_tick(1, 0, 1000); port_levels_tick(0, 0, 1050);
    is("one press is 5 %", "volume=65\n");
    port_levels_light(-1, 1100);
    is("brightness 10 %, both kept", "volume=65\nlight=60\n");
    long w = port_levels_tick(0, 1, 2000);
    if (w != 380) { bad = 1; printf("FAIL  waits %ld ms before it repeats\n", w); }
    for (long t = 2010; t <= 2380 + 110 * 3; t += 10) port_levels_tick(0, 1, t);
    port_levels_tick(0, 0, 2800); port_levels_tick(0, 0, 5000);
    is("held: 1 + 4 steps, none after it was let go", "volume=40\nlight=60\n");
    start("140\n", "10\n");
    port_levels_tick(1, 0, 1000); port_levels_tick(0, 0, 1050); port_levels_light(-1, 1100);
    is("over 100 % and at the darkest: nothing changed", "");
    port_levels_tick(0, 1, 2000); port_levels_tick(0, 0, 2050);
    is("down from a boost", "volume=95\n");
    start("5\n", "50\n"); put("speaker-mute", ""); put("mute-switch", "1\n"); put("side-hand", "1\n");
    port_levels_tick(0, 1, 1000); port_levels_tick(0, 0, 1050); port_levels_tick(0, 1, 1100); port_levels_tick(0, 0, 1150);
    is("down to 0 and no further", "volume=0\n");
    if (!there("speaker-mute")) { bad = 1; puts("FAIL  a key unmuted the side switch"); }
    char p[256]; snprintf(p, sizeof(p), "%s/mute-switch", D); unlink(p);
    port_levels_tick(1, 0, 2000); port_levels_tick(0, 0, 2050);
    if (there("speaker-mute") || there("side-hand")) { bad = 1; puts("FAIL  muted by hand stays muted"); } else puts("ok    a mute by hand ends with a step");
    port_levels_active(0);
    port_levels_tick(1, 0, 3000);
    is("no port, no step", "volume=5\n");
    return bad;
}
