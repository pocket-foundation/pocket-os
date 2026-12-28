/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/sys_hw.h"
#include "core/fsx.h"
#include "core/sys_hw_priv.h"
#include "core/audio_out.h"
#include "core/later.h"
#include "core/light.h"
#include "platform/platform.h"

#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>


static int g_brightness = 80;
static int g_volume     = 80;

int sys_hw_is_handheld(void) {
    static int known = -1;   /* asked several times a frame, and access() costs 30 us in a busy game */
    if (known < 0)   /* headless dev snapshot: never touch hardware */
        known = !getenv("POCKETOS_SNAPSHOT") && !getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY") && access(PLAT_FB, F_OK) == 0;
    return known;
}

int sys_hw_read_int(const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    int v = -1;
    if (fscanf(fp, "%d", &v) != 1) v = -1;
    fclose(fp);
    return v;
}

int sys_hw_read_line(const char *path, char *out, int cap) {
    if (!out || cap <= 0) return -1;
    out[0] = '\0';
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    int ok = fgets(out, cap, fp) != NULL;
    fclose(fp);
    if (!ok) return -1;
    out[strcspn(out, "\r\n")] = '\0';
    return 0;
}

int sys_hw_write_file(const char *path, const char *val) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    size_t len = strlen(val);
    ssize_t n;
    do { n = write(fd, val, len); } while (n < 0 && errno == EINTR);
    int saved = errno;
    close(fd);
    errno = saved;
    return (n == (ssize_t)len) ? 0 : -1;
}

int sys_hw_run(const char *const argv[]) {
    pid_t pid;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&fa, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    int rc = fsx_spawn(&pid, argv[0], &fa, (char *const *)argv);
    posix_spawn_file_actions_destroy(&fa);
    if (rc != 0) return -1;
    int st = 0;
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* ---- Brightness: what a percentage means is in core/light.h, platform.h does the rest ---- */
void sys_hw_set_lcd_raw(int raw) { plat_lcd_level(raw < 0 ? 0 : raw > 255 ? 255 : raw); }

static void light_show(light_t l) {
    static int top = -1, gamma = -1;   /* -1: a UI that crashed may have left its curve */
    int night = l.top < 100;
    /* Again each time at night: the panel starts without it after the screen was off. */
    if (l.raw > 0 && (night || top != l.top || gamma != l.gamma)) { plat_lcd_curve(l.top, l.gamma); top = l.top; gamma = l.gamma; }
    plat_lcd_level(l.raw);
}

void sys_hw_set_brightness(int pct) {
    if (pct < LIGHT_MIN) pct = LIGHT_MIN;
    if (pct > 100) pct = 100;
    g_brightness = pct;
    if (!sys_hw_is_handheld()) return;
    light_show(light_at(pct, 100));
    FILE *f = fopen("/run/pocketos/light", "w");   /* pocket-inputd goes on from here while a port runs */
    if (f) { fprintf(f, "%d\n", pct); fclose(f); }
}

void sys_hw_backlight_level(int pct) { if (sys_hw_is_handheld()) light_show(light_at(g_brightness, pct)); }

/* Level 0 only: the fb stays unblanked so the wake frame can be blitted
 * before the light comes back (suspend still blanks, core/sys_power.c). */
void sys_hw_backlight_off(void) { if (sys_hw_is_handheld()) plat_lcd_level(0); }
void sys_hw_display_blank(int on) {
    if (sys_hw_is_handheld()) plat_fb_blank(on);
}
void sys_hw_backlight_on(void)  { sys_hw_set_brightness(g_brightness); }

static SDL_Thread *g_de_thr;

static int de_off_thread(void *arg) {
    (void)arg;
    Uint32 t0 = SDL_GetTicks();
    plat_lcd_output_off();
    fprintf(stderr, "[PocketOS] display engine off (%u ms)\n", (unsigned)(SDL_GetTicks() - t0));
    return 0;
}

void sys_hw_display_engine(int on) {
    if (!sys_hw_is_handheld()) return;
    if (g_de_thr) { SDL_WaitThread(g_de_thr, NULL); g_de_thr = NULL; }   /* an off still running */
    int is = plat_lcd_output_is_on();
    if (!on) {   /* only an LCD output we know how to bring back */
        if (is != 1) return;
        g_de_thr = SDL_CreateThread(de_off_thread, "deoff", NULL);
        if (!g_de_thr) de_off_thread(NULL);
        return;
    }
    if (is != 0) return;   /* on already (or the query failed: leave it) */
    Uint32 t0 = SDL_GetTicks();
    plat_lcd_output_on();
    fprintf(stderr, "[PocketOS] display engine on (%u ms)\n", (unsigned)(SDL_GetTicks() - t0));
}

int sys_hw_get_brightness(void) { return g_brightness; }

/* ---- Volume ------------------------------------------------------------------
 * UI 0 %       -> mute: amp off, speaker switch off, codec at its mute step.
 * UI 1..100 %  -> the codec's step for it (platform.h).
 * UI 101..150% -> hardware stays at the loudest; the boost is software gain in the
 *                 players (pocket-musicd / libmpv / cores scale their own samples). */

static int g_hw_muted = -1; /* -1 unknown: the first apply writes everything */
static int g_hw_atten = -1;

/* Headphones in (pocket-inputd -> pocket-audio-route writes the route file) or audio
 * on a bluetooth sink (core/audio_out.h): the speaker amp stays off whatever the volume. */
static int headphones_in(void) {
    char buf[16] = "";
    if (audio_out_bt()) return 1;
    FILE *fp = fopen("/run/pocketos/audio-route", "r");
    if (!fp) return 0;
    if (!fgets(buf, sizeof(buf), fp)) buf[0] = '\0';
    fclose(fp);
    return strncmp(buf, "headphones", 10) == 0;
}

int sys_hw_speaker_out(void) { return !headphones_in(); }

/* Bluetooth sink: the master level (0..100, 0 = mute) drives bluealsa's software
 * volume for that device (docs/bluetooth-audio.md). */
static SDL_atomic_t g_bt_want;
static void bt_send(void) {   /* a script: on the helper thread, the newest level only */
    char v[8];
    snprintf(v, sizeof(v), "%d", SDL_AtomicGet(&g_bt_want));
    const char *argv[] = {"/usr/libexec/pocketos/pocket-bt-audio", "volume", v, NULL};
    sys_hw_run(argv);
}
static void bt_volume(int hw, int force) {
    static int last = -1;
    if (!audio_out_bt()) { last = -1; return; }
    if (!force && hw == last) return;
    SDL_AtomicSet(&g_bt_want, hw);
    later_run(bt_send, 0);
    last = hw;
}

static int g_spk_mute = -1;   /* side switch silent; -1 = never set (the first call always acts) */

static void apply_volume(int force) {
    int hw = g_volume > 100 ? 100 : g_volume;
    bt_volume(hw < 0 ? 0 : hw, force);
    if (hw <= 0) {
        if (force || g_hw_muted != 1) {
            plat_amp(0);
            plat_codec_speaker(0);
            plat_codec_set(g_hw_atten = plat_codec_step(0));   /* the amp is speaker-only: this mutes headphones */
            g_hw_muted = 1;
        }
        return;
    }
    int att = plat_codec_step(hw);
    if (force || att != g_hw_atten) {
        plat_codec_set(att);
        g_hw_atten = att;
    }
    if (force || g_hw_muted != 0) {
        plat_codec_speaker(1);
        if (!headphones_in() && g_spk_mute != 1) plat_amp(1);
        g_hw_muted = 0;
    }
}

void sys_hw_set_speaker_mute(int on) {
    on = on ? 1 : 0;
    if (on == g_spk_mute) return;
    g_spk_mute = on;
    if (!sys_hw_is_handheld()) return;
    if (on) {
        FILE *fp = fopen("/run/pocketos/speaker-mute", "w");
        if (fp) fclose(fp);
        plat_amp(0);   /* the speaker only */
    } else {
        unlink("/run/pocketos/speaker-mute");
        apply_volume(1);   /* amp back on unless headphones / bluetooth or volume 0 */
    }
}

int sys_hw_speaker_muted(void) { return g_spk_mute == 1; }

void sys_hw_set_volume(int pct) {
    g_volume = pct < 0 ? 0 : (pct > 150 ? 150 : pct);
    if (!sys_hw_is_handheld()) return;
    apply_volume(0);
}

int  sys_hw_cached_volume(void) { return g_volume; }

void sys_hw_reapply_audio(void) {
    if (!sys_hw_is_handheld()) return;
    apply_volume(1);
}

int sys_hw_wifi_state(void) {
    static Uint32 next_poll = 0;
    static int state = -1;
    Uint32 now = SDL_GetTicks();
    if (!next_poll || now >= next_poll) {
        next_poll = now + 5000u;
        state = -1;
        FILE *fp = fopen("/sys/class/net/wlan0/operstate", "r");
        if (fp) {
            char buf[16] = "";
            if (fgets(buf, sizeof(buf), fp)) state = (strncmp(buf, "up", 2) == 0) ? 1 : 0;
            fclose(fp);
        }
    }
    return state;
}

/* sys_hw_prefs_load / sys_hw_prefs_save live in core/prefs.c. */
