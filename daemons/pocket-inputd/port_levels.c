/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd levels over a port (see port_levels.h). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "port_levels.h"
#include "port_osd.h"
#include "port_side.h"
#include "port_sys.h"
#include "device.h"

#include <fcntl.h>
#include <math.h>
#include <sound/asound.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static int g_on, g_vol, g_light, g_moved_vol, g_moved_light;

static int read_level(const char *name, int none) {
    char p[256];
    return ps_int(ps_run(name, p, sizeof(p)), none);
}

/* Whole or not at all: the UI may start at any moment. */
static void note(void) {
    char p[256], t[260];
    ps_run("port-levels", p, sizeof(p));
    snprintf(t, sizeof(t), "%s.new", p);
    FILE *f = fopen(t, "we");
    if (!f) return;
    if (g_moved_vol) fprintf(f, "volume=%d\n", g_vol);
    if (g_moved_light) fprintf(f, "light=%d\n", g_light);
    if (fclose(f) != 0 || rename(t, p) != 0) unlink(t);
}

void port_levels_active(int on) {
    if (on == g_on) return;
    g_on = on;
    if (!on) { port_osd_end(); return; }
    g_vol = read_level("volume", 80);
    g_light = read_level("light", 80);
    g_moved_vol = g_moved_light = 0;
}

/* ---- brightness: the slider of the UI (frontend/src/core/light.c, the same numbers) ---- */

#define LCDBL "/sys/class/disp/disp/attr/lcdbl"
#define DISP_LCD_SET_BRIGHTNESS  0x102
#define DISP_LCD_SET_GAMMA_TABLE 0x10b
#define DISP_LCD_GAMMA_ENABLE    0x10c
#define RAW_MIN 16.0   /* the panel gets no darker below this */
#define RAW_MAX 255.0

static void light_apply(int pct);

void port_levels_backlight(int on) {
    if (on) { light_apply(g_light); return; }   /* the curve too: the panel starts without it */
    if (access(LCDBL, W_OK) == 0) { ps_put(LCDBL, "0\n"); return; }
    int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    unsigned long level[4] = {0};
    if (fd < 0) return;
    ioctl(fd, DISP_LCD_SET_BRIGHTNESS, level);
    close(fd);
}

static void light_apply(int pct) {
    double deep = pct < 50 ? (50 - pct) / 40.0 : 0, top = pow(0.24, deep);
    int raw = (int)(pct < 50 ? RAW_MIN : RAW_MIN * pow(RAW_MAX / RAW_MIN, (pct - 50) / 50.0) + 0.5);
    uint32_t t[256];
    for (int i = 0; i < 256; ++i) {
        uint32_t c = (uint32_t)(255.0 * top * pow(i / 255.0, 1 + 0.7 * deep) + 0.5);
        t[i] = c << 16 | c << 8 | c;
    }
    int fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
    if (fd < 0) return;
    unsigned long table[4] = {0, (unsigned long)t, sizeof(t), 0}, on[4] = {0}, level[4] = {0, (unsigned long)raw, 0, 0};
    if (ioctl(fd, DISP_LCD_SET_GAMMA_TABLE, table) == 0) ioctl(fd, DISP_LCD_GAMMA_ENABLE, on);
    FILE *f = access(LCDBL, W_OK) == 0 ? fopen(LCDBL, "we") : NULL;
    if (f) { fprintf(f, "%d\n", raw); fclose(f); }
    else ioctl(fd, DISP_LCD_SET_BRIGHTNESS, level);
    close(fd);
}

void port_levels_light(int dir, long now) {
    int v = g_light + (dir > 0 ? 10 : -10);
    v = v < 10 ? 10 : v > 100 ? 100 : v;
    if (v != g_light) { g_light = v; g_moved_light = 1; light_apply(v); note(); }
    port_osd_show(OSD_LIGHT, v, now);
}

/* ---- volume: as core/sys_hw.c and platform/a133p/codec.c of the UI ---- */

static void codec(const char *name, int value) {
    static int fd = -2;
    if (fd == -2) fd = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return;
    struct snd_ctl_elem_value v;
    memset(&v, 0, sizeof(v));
    v.id.iface = SNDRV_CTL_ELEM_IFACE_MIXER;
    snprintf((char *)v.id.name, sizeof(v.id.name), "%s", name);
    v.value.integer.value[0] = value;
    ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v);
}

static void amp(int on) {
    int fd = open(DEV_SPEAKER_AMP, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return;
    if (write(fd, on ? "1\n" : "0\n", 2) != 2) { /* nothing to be done about it */ }
    close(fd);
}

static int headphones(void) {
    char p[256], b[16];
    ps_word(ps_run("audio-route", p, sizeof(p)), b, sizeof(b));
    return strncmp(b, "headphones", 10) == 0;
}

static int bluetooth(void) {   /* pocket-bt-audio wrote where the sound goes */
    char p[256], b[16];
    ps_word(ps_run("audio-out", p, sizeof(p)), b, sizeof(b));
    return strncmp(b, "bluetooth", 9) == 0;
}

static int elsewhere(void) { return headphones() || bluetooth(); }

/* 'digital volume' is an attenuator: 0 = loudest, 41 = quietest audible, 63 = mute. */
static void volume_apply(int pct, int muted) {
    int bt = bluetooth();
    codec("digital volume", pct <= 0 ? 63 : (41 * (100 - pct) + 49) / 99);
    codec("HpSpeaker Switch", pct > 0);
    amp(pct > 0 && !muted && !bt && !headphones());
    if (!bt) return;
    char v[8];
    snprintf(v, sizeof(v), "%d", pct);
    const char *argv[] = {"/usr/libexec/pocketos/pocket-bt-audio", "volume", v, NULL};
    ps_spawn(NULL, argv);
}

void port_levels_sound(int on) {
    if (g_on) amp(on && g_vol > 0 && !port_side_muted() && !elsewhere());
}

void port_levels_volume(int dir, long now) {
    int from = g_vol > 100 ? 100 : g_vol;   /* over 100 is a boost of our own players: a port has none */
    int v = from + (dir > 0 ? 5 : -5);
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    int muted = port_side_muted(), by_switch = ps_there("mute-switch");
    if (muted && !by_switch) {   /* muted by hand: a step unmutes, as in the UI */
        ps_touch("speaker-mute", 0);
        ps_touch("side-hand", 0);
        muted = 0;
        volume_apply(v, 0);
    }
    if (v != from) { g_vol = v; g_moved_vol = 1; volume_apply(v, muted); note(); }
    port_osd_show(muted && !elsewhere() ? OSD_VOL_NOTE : OSD_VOL, v, now);
}

#define DELAY_MS  380   /* frontend/src/main_repeat.c */
#define REPEAT_MS 110

long port_levels_tick(int up, int down, long now) {
    static int was_up, was_down;
    static long next;
    long wait = port_osd_tick(now);
    if (!g_on) { was_up = up; was_down = down; next = 0; return wait; }
    int dir = up && !was_up ? 1 : down && !was_down ? -1 : 0;
    if (dir) next = now + DELAY_MS;
    else if (!up && !down) next = 0;
    else if (next && now >= next) { dir = up ? 1 : -1; next = now + REPEAT_MS; }
    was_up = up; was_down = down;
    if (dir) { port_levels_volume(dir, now); wait = port_osd_tick(now); }
    if (next && (wait < 0 || next - now < wait)) wait = next - now;
    return wait;
}
