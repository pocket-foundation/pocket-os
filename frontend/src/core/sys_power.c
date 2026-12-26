/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE   /* sync(): X/Open, hidden by _POSIX_C_SOURCE alone on glibc */
/* Battery, low-battery policy, suspend/resume, reboot and poweroff.
 * Every hardware path is optional: a missing file is skipped, and nothing here
 * touches the system unless sys_hw_is_handheld() (desktop preview = no-op). */
#include "core/sys_hw.h"
#include "core/dev_mode.h"
#include "core/sys_hw_priv.h"
#include "core/sleep_log.h"
#include "core/sys_amp.h"
#include "core/job1.h"
#include "core/leds.h"
#include "platform/platform.h"

#include <SDL.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define BATT_DIR DEV_BATTERY
#define NET_BIN  "/usr/libexec/pocketos/pocket-net"

/* ---- Battery ---------------------------------------------------------------- */
static int    g_bat_pct = -1;
static int    g_bat_chg = 0;  /* actively charging (icon) */
static int    g_bat_ac  = 0;  /* charger present (Charging, Full, or USB online) */
static Uint32 g_bat_next = 0;
static unsigned g_bat_seq = 0;
static int    g_bat_slow;     /* screen off: each sample is AXP2202 I2C traffic */

void sys_hw_battery_slow(int on) {
    g_bat_slow = on;
    if (!on) g_bat_next = 0;   /* the lit status bar starts from a fresh sample */
}

typedef struct { int pct, chg, ac; } batt_t;

static void battery_read(void *job) {
    batt_t *b = job;
    b->pct = -1; b->chg = 0; b->ac = 0;
    static const char *cap_paths[] = {BATT_DIR "/capacity", "/sys/class/power_supply/battery/capacity", NULL};
    for (int i = 0; cap_paths[i]; ++i) {
        int v = sys_hw_read_int(cap_paths[i]);
        if (v >= 0) { b->pct = v > 100 ? 100 : v; break; }
    }
    /* status: "Charging" / "Discharging" / "Not charging" / "Full" (capitalised). */
    char st[32];
    if (sys_hw_read_line(BATT_DIR "/status", st, sizeof(st)) == 0 && st[0]) {
        b->chg = (strcmp(st, "Charging") == 0);
        b->ac  = b->chg || strcmp(st, "Full") == 0;
    }
    if (sys_hw_read_int(DEV_USB_POWER "/online") > 0) {
        b->ac = 1;
        if (!st[0]) b->chg = 1; /* no status attribute: old behaviour */
    }
    const char *fake = getenv("POCKETOS_FAKE_BATTERY"); /* desktop snapshots only */
    if (b->pct < 0 && fake && fake[0]) {
        b->pct = atoi(fake);
        const char *fc = getenv("POCKETOS_FAKE_CHARGING");   /* snapshot mode only */
        if (dev_snapshot_active() && fc && fc[0] == '1') b->chg = b->ac = 1;
    }
}

/* While a game plays a worker reads: the I2C takes 5 ms, a third of a frame. */
static job1_t g_bat_job = {.name = "battery", .stack = 128 * 1024, .size = sizeof(batt_t), .run = battery_read};
static int    g_bat_worker;

void sys_hw_battery_worker(int on) { g_bat_worker = on; }

static void battery_sample(void) {
    batt_t b = {0};
    Uint32 now = SDL_GetTicks();
    if (!job1_take(&g_bat_job, &b)) {
        if ((g_bat_next && now < g_bat_next) || job1_inflight(&g_bat_job, NULL)) return;
        g_bat_next = now + (g_bat_slow ? 30000u : 5000u);
        if (g_bat_worker && g_bat_seq && job1_submit(&g_bat_job, &b) == 0) return;
        battery_read(&b);
    }
    ++g_bat_seq;
    g_bat_pct = b.pct; g_bat_chg = b.chg; g_bat_ac = b.ac;
}

void sys_hw_get_battery(int *pct, int *charging) {
    battery_sample();
    if (pct) *pct = g_bat_pct;
    if (charging) *charging = g_bat_chg;
}

int sys_hw_charger_present(void) { battery_sample(); return g_bat_ac; }

/* ---- CPU profile -------------------------------------------------------------
 * Every cpufreq policy (the A133P has one for all four A53 cores; cpu0..7 covers
 * any layout). Balanced: ondemand (schedutil fallback). Powersave: conservative
 * with scaling_max_freq capped near 60 % (powersave fallback). Turbo: performance. */
static int has_word(const char *list, const char *w) {
    size_t n = strlen(w);
    for (const char *p = list; (p = strstr(p, w)) != NULL; p += n)
        if ((p == list || p[-1] == ' ') && (p[n] == '\0' || p[n] == ' ')) return 1;
    return 0;
}

/* D25: ondemand derives sampling_rate from the 2 ms transition latency (x1000 =
 * 2 s), far too slow to drop the clock after a burst. 50 ms + up_threshold 80
 * (ondemand), 50 ms + freq_step 20 (conservative). Tunables live in the global
 * cpufreq/<gov>/ on this 4.9 kernel, per policy where the driver asks for it;
 * they appear when the governor is chosen and reset on reboot. */
static void gov_tune(const char *dir, const char *gov) {
    static const char *const keys[2][2] = {{"up_threshold", "80\n"}, {"freq_step", "20\n"}};
    int k = !strcmp(gov, "ondemand") ? 0 : !strcmp(gov, "conservative") ? 1 : -1;
    if (k < 0) return;
    char base[2][128], p[192];
    snprintf(base[0], sizeof(base[0]), "/sys/devices/system/cpu/cpufreq/%s", gov);
    snprintf(base[1], sizeof(base[1]), "%s/%s", dir, gov);
    for (int i = 0; i < 2; ++i) {
        if (access(base[i], F_OK) != 0) continue;
        snprintf(p, sizeof(p), "%s/sampling_rate", base[i]);
        sys_hw_write_file(p, "50000\n");
        snprintf(p, sizeof(p), "%s/%s", base[i], keys[k][0]);
        sys_hw_write_file(p, keys[k][1]);
    }
}

static void put_khz(const char *dir, const char *key, int khz) {
    char p[160], buf[32];
    snprintf(p, sizeof(p), "%s/%s", dir, key);
    snprintf(buf, sizeof(buf), "%d\n", khz);
    sys_hw_write_file(p, buf);
}

static int dir_khz(const char *dir, const char *key) {
    char p[160];
    snprintf(p, sizeof(p), "%s/%s", dir, key);
    return sys_hw_read_int(p);
}

int sys_hw_cpu_floor(int khz) {   /* one policy for all four cores (see above) */
    static const char dir[] = "/sys/devices/system/cpu/cpu0/cpufreq";
    static int now;
    if (!sys_hw_is_handheld()) return 0;
    int lo = dir_khz(dir, "cpuinfo_min_freq"), cap = dir_khz(dir, "scaling_max_freq"), up = 0, down = lo;
    char p[160], steps[256] = "";
    snprintf(p, sizeof(p), "%s/scaling_available_frequencies", dir);
    if (lo <= 0 || cap <= 0 || sys_hw_read_line(p, steps, sizeof(steps)) != 0) return 0;
    char *save = NULL;
    for (char *t = strtok_r(steps, " ", &save); t; t = strtok_r(NULL, " ", &save)) {   /* ascending */
        int f = atoi(t);
        if (f > cap) continue;
        if (f >= khz && !up) up = f;
        if (f <= khz && f > down) down = f;
    }
    int want = khz <= 0 ? lo : khz == now - 1 ? down : up ? up : cap;
    if (want != now) put_khz(dir, "scaling_min_freq", want);
    now = want;
    return want;
}

void sys_hw_nice(int nice) {
#ifdef __linux__   /* there a nice value belongs to a thread, and 0 is the calling one */
    if (sys_hw_is_handheld()) setpriority(PRIO_PROCESS, 0, nice);
#else
    (void)nice;
#endif
}

static void cpu_apply(const char *dir, int profile) {
    char p[160], avail[256] = "", buf[32];
    snprintf(p, sizeof(p), "%s/scaling_available_governors", dir);
    if (sys_hw_read_line(p, avail, sizeof(avail)) != 0) return;
    const char *gov = "performance";
    if (profile == SYS_CPU_BALANCED) gov = has_word(avail, "ondemand") ? "ondemand" : "schedutil";
    else if (profile == SYS_CPU_POWERSAVE) gov = has_word(avail, "conservative") ? "conservative" : "powersave";
    if (!has_word(avail, gov)) return;
    snprintf(p, sizeof(p), "%s/cpuinfo_max_freq", dir);
    int maxf = sys_hw_read_int(p), cap = maxf;
    sys_hw_cpu_floor(0);   /* a floor above the new cap would make the kernel refuse it */
    if (profile == SYS_CPU_POWERSAVE && maxf > 0) {   /* highest listed step <= 60 % of max */
        char steps[256] = "";
        snprintf(p, sizeof(p), "%s/scaling_available_frequencies", dir);
        int want = maxf * 6 / 10, best = 0;
        if (sys_hw_read_line(p, steps, sizeof(steps)) == 0)
            for (char *t = strtok(steps, " "); t; t = strtok(NULL, " ")) {
                int f = atoi(t);
                if (f <= want && f > best) best = f;
            }
        cap = best > 0 ? best : want;
    }
    snprintf(p, sizeof(p), "%s/scaling_governor", dir);
    snprintf(buf, sizeof(buf), "%s\n", gov);
    sys_hw_write_file(p, buf);
    gov_tune(dir, gov);
    if (cap > 0) {
        snprintf(p, sizeof(p), "%s/scaling_max_freq", dir);
        snprintf(buf, sizeof(buf), "%d\n", cap);
        sys_hw_write_file(p, buf);
    }
}

static int g_cpu_prof = 1;

void sys_hw_set_cpu_profile(int profile) {
    g_cpu_prof = profile;
    if (!sys_hw_is_handheld()) return;
    for (int i = 0; i < 8; ++i) {
        char dir[96];
        snprintf(dir, sizeof(dir), "/sys/devices/system/cpu/cpu%d/cpufreq", i);
        if (access(dir, F_OK) == 0) cpu_apply(dir, profile);
    }
}

void sys_hw_cpu_screen_off(int off) {
    if (!sys_hw_is_handheld()) return;
    if (!off) { sys_hw_set_cpu_profile(g_cpu_prof); return; }
    sys_hw_cpu_floor(0);
    for (int i = 0; i < 8; ++i) {
        char dir[96], p[128], buf[32];
        snprintf(dir, sizeof(dir), "/sys/devices/system/cpu/cpu%d/cpufreq", i);
        if (access(dir, F_OK) != 0) continue;
        snprintf(p, sizeof(p), "%s/cpuinfo_min_freq", dir);
        int fmin = sys_hw_read_int(p);
        if (fmin > 0) {
            snprintf(p, sizeof(p), "%s/scaling_max_freq", dir);
            snprintf(buf, sizeof(buf), "%d\n", fmin);
            sys_hw_write_file(p, buf);
        }
    }
}

/* Warn once when crossing 10 % and 5 %; re-armed on charge or above 13 %.
 * Critical: <= 2 % on 3 consecutive 5-second samples with no charger. */
#define BATT_WARN_1   10
#define BATT_WARN_2    5
#define BATT_CRIT      2
#define BATT_CRIT_N    3

int sys_hw_battery_event(char *msg, size_t cap) {
    static unsigned seen = 0;
    static int warned = 100; /* lowest threshold already announced */
    static int crit_n = 0;
    if (!sys_hw_is_handheld()) return SYS_BATT_NONE;
    battery_sample();
    if (g_bat_seq == seen) return SYS_BATT_NONE;
    seen = g_bat_seq;
    int p = g_bat_pct;
    if (p < 0) { crit_n = 0; return SYS_BATT_NONE; }
    if (g_bat_ac) { warned = 100; crit_n = 0; return SYS_BATT_NONE; }
    if (p >= BATT_WARN_1 + 3) warned = 100;

    crit_n = (p <= BATT_CRIT) ? crit_n + 1 : 0;
    if (crit_n >= BATT_CRIT_N) {
        crit_n = 0;
        if (msg && cap) snprintf(msg, cap, "Battery empty (%d%%). Shutting down...", p);
        return SYS_BATT_CRITICAL;
    }
    int level = (p <= BATT_WARN_2) ? BATT_WARN_2 : (p <= BATT_WARN_1 ? BATT_WARN_1 : 100);
    if (level < warned) {
        warned = level;
        if (msg && cap) snprintf(msg, cap, "Battery low (%d%%). Plug in the charger.", p);
        return SYS_BATT_WARN;
    }
    return SYS_BATT_NONE;
}

/* ---- Suspend / resume ------------------------------------------------------- */
#define WAKE_GRACE_MS 1500u
static Uint32 g_resume_at = 0;
static int    g_resumed = 0;

int sys_hw_power_key_blocked(void) {
    return g_resumed && (SDL_GetTicks() - g_resume_at) < WAKE_GRACE_MS;
}

static pid_t pidfile_pid(const char *path) {
    int v = sys_hw_read_int(path);
    return v > 1 ? (pid_t)v : 0;
}

static void sleep_ms(long ms) {
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

int sys_hw_sleep(void) {
    if (!sys_hw_is_handheld()) return 1;
    sys_hw_set_lcd_raw(0);
    /* LCD output switched off by a long screen-off: back on first (dark, ~0.9 s),
     * so the vendor suspend / resume runs its usual path with the panel. */
    sys_hw_display_engine(1);
    plat_fb_blank(1);
    plat_amp(0);
    leds_sleep(1);   /* RGB LEDs dark while asleep */

    /* Quiesce pocket-inputd: its 250 Hz I2C polling must not run across suspend. */
    pid_t inputd = pidfile_pid("/var/run/pocket-inputd.pid");
    if (inputd > 0 && kill(inputd, SIGSTOP) != 0) inputd = 0;

    /* XR829 Wi-Fi can block or break suspend: pocket-net stops wpa_supplicant /
     * udhcpc, takes wlan0 down and unloads the driver (spruce/Knulli order).
     * Without pocket-net, fall back to unloading the module only. */
    int net = (access(NET_BIN, X_OK) == 0), wlan = 0;
    if (net) {
        const char *sus[] = {NET_BIN, "wifi-suspend", NULL};
        sys_hw_run(sus);
    } else if (access("/sys/module/" DEV_WIFI_MODULE, F_OK) == 0) {
        const char *rm[] = {"rmmod", DEV_WIFI_MODULE, NULL};
        wlan = (sys_hw_run(rm) == 0);
    }

    sync();
    /* The screen is dark at once, but the vendor drivers need about 2 s more to
     * suspend (display ~1 s, LED controller ~1 s timeout). A power press in that
     * window makes the kernel abort: that press is the user waking the device,
     * so a late failure counts as woken and is never retried (retrying put the
     * device back to sleep and swallowed the wake press). Only a quick refusal,
     * before the drivers were touched, is retried once. */
    int ok = 0;
    for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
        Uint32 t0 = SDL_GetTicks();
        sleep_log_begin();
        int rc = sys_hw_write_file("/sys/power/state", "mem\n");
        sleep_log_end(rc == 0, errno);
        if (rc == 0) ok = 1;
        else if (SDL_GetTicks() - t0 > 300u) { ok = 1; fprintf(stderr, "[PocketOS] suspend aborted by a wake event\n"); }
        else sleep_ms(250);
    }
    if (!ok) fprintf(stderr, "[PocketOS] suspend: /sys/power/state rejected 'mem'\n");

    /* Resumed (or suspend failed): the wake press must not re-trigger sleep. */
    g_resume_at = SDL_GetTicks();
    g_resumed = 1;
    if (net) {   /* reload + rejoin + fresh DHCP lease, detached: never blocks the wake */
        const char *res[] = {"/bin/sh", "-c", NET_BIN " wifi-resume >/dev/null 2>&1 </dev/null &", NULL};
        sys_hw_run(res);
    } else if (wlan) {
        const char *mp[] = {"modprobe", DEV_WIFI_MODULE, NULL};
        sys_hw_run(mp);
    }
    if (inputd > 0) kill(inputd, SIGCONT);
    sys_hw_display_engine(1);   /* slept with the LCD output off: resume does not restore it */
    plat_fb_blank(0);
    sys_hw_set_brightness(sys_hw_get_brightness());
    sys_hw_reapply_audio();
    sys_amp_awake();
    leds_sleep(0);
    return 0;
}

void sys_hw_wifi_powersave(int on) {
    if (!sys_hw_is_handheld() || access(NET_BIN, X_OK) != 0) return;
    const char *argv[] = {"/bin/sh", "-c", on ? NET_BIN " wifi-powersave on >/dev/null 2>&1 </dev/null &"
                                              : NET_BIN " wifi-powersave off >/dev/null 2>&1 </dev/null &", NULL};
    sys_hw_run(argv);   /* waits only for the shell, not for iw */
}

/* ---- Reboot / poweroff ------------------------------------------------------
 * busybox init runs rcK (S06 unmounts /mnt/SD1, S05 makes /boot read-only), then
 * "umount -a -r". The early remount here keeps the BOOT VFAT clean even if the
 * shutdown is cut short (10 s PMIC hard-off, flat battery). */
static void prepare_halt(void) {
    sync();
    const char *ro[] = {"mount", "-o", "remount,ro", "/boot", NULL};
    sys_hw_run(ro);
    sync();
}

int sys_hw_reboot(void) {
    if (!sys_hw_is_handheld()) return 1;
    prepare_halt();
    const char *argv[] = {"reboot", NULL};
    sys_hw_run(argv);
    return 0;
}

int sys_hw_poweroff(void) {
    if (!sys_hw_is_handheld()) return 1;
    sys_hw_set_lcd_raw(0);
    plat_fb_blank(1);
    plat_amp(0);
    prepare_halt();
    const char *argv[] = {"poweroff", NULL};
    sys_hw_run(argv);
    return 0;
}
