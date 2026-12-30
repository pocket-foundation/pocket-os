/* SPDX-License-Identifier: AGPL-3.0-only */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE   /* setsid, kill, fsync, unsetenv (pkg-config sdl2 usually defines it) */
#endif
#include "core/launcher.h"
#include "core/dev_mode.h"
#include "core/motion.h"

#include <SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int  g_exit_code = 0;
static Uint32 g_armed_at;   /* handoff armed: the "starting …" toast gets to show fully first */
static char g_run[256];

const char *launcher_run_dir(void) {
    const char *env = getenv(dev_snapshot_active() ? "POCKETOS_SNAPSHOT_RUN" : "POCKET_RUN_DIR");
    if (dev_snapshot_active() && (!env || !env[0])) return NULL;
    snprintf(g_run, sizeof(g_run), "%s", (env && env[0]) ? env : "/run/pocketos");
    if (mkdir(g_run, 0755) != 0 && errno != EEXIST) return NULL;
    if (access(g_run, W_OK) != 0) return NULL;
    return g_run;
}

static int write_atomic(const char *dir, const char *name, const char *text) {
    char tmp[320], dst[320];
    snprintf(tmp, sizeof(tmp), "%s/.%s.tmp", dir, name);
    snprintf(dst, sizeof(dst), "%s/%s", dir, name);
    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    int ok = fputs(text, f) >= 0;
    ok = (fflush(f) == 0) && ok;
    ok = (fsync(fileno(f)) == 0 || errno == EINVAL) && ok;
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, dst) != 0) { unlink(tmp); return -1; }
    return 0;
}

/* Values are single-line: a newline in a path would forge extra keys. */
static int clean_value(const char *v) { return v && !strpbrk(v, "\r\n"); }

int launcher_handoff(const char *kind, const char *script, const char *name,
                     const char *resume_kv, char *err, size_t cap) {
    const char *dir = launcher_run_dir();
    if (!dir) { if (err && cap) snprintf(err, cap, "launch needs the device supervisor"); return -1; }
    if (!clean_value(kind) || !clean_value(script) || !clean_value(name ? name : "")) {
        if (err && cap) snprintf(err, cap, "invalid launch path");
        return -1;
    }
    if (write_atomic(dir, "resume", resume_kv ? resume_kv : "") != 0) {
        if (err && cap) snprintf(err, cap, "could not write resume state");
        return -1;
    }
    char body[1024];
    int n = snprintf(body, sizeof(body), "kind=%s\nscript=%s\nname=%s\n", kind, script, name ? name : "");
    if (n < 0 || (size_t)n >= sizeof(body) || write_atomic(dir, "launch", body) != 0) {
        if (err && cap) snprintf(err, cap, "could not write launch request");
        return -1;
    }
    g_exit_code = LAUNCHER_EXIT_HANDOFF;
    g_armed_at = SDL_GetTicks();
    return 0;
}

int launcher_exit_code(void) { return g_exit_code; }

/* The UI's last frame stays on the panel until the port draws: hold the exit
 * until the "starting …" toast has finished fading in (MO_POP + a frame), so
 * that frame never shows it half transparent. Keeps frames coming meanwhile. */
#define HANDOFF_HOLD_MS (MO_POP + 60u)
static int g_hold;
void launcher_hold(int on) { g_hold = on; }
int launcher_exit_ready(void) {
    if (!g_exit_code) return 0;
    if (SDL_GetTicks() - g_armed_at >= (g_hold ? 2000u : HANDOFF_HOLD_MS)) return g_exit_code;
    motion_poke();
    return 0;
}

static int read_kv(const char *path, const char *key, char *out, size_t cap) {
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    size_t kl = strlen(key);
    int found = -1;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, key, kl) == 0 && line[kl] == '=') {
            snprintf(out, cap, "%s", line + kl + 1);
            found = 0;
            break;
        }
    }
    fclose(f);
    return found;
}

int launcher_resume_get(const char *key, char *out, size_t cap) {
    const char *r = getenv("POCKET_RESUME");
    if (!r || r[0] != '1' || !out || !cap) return -1;
    const char *dir = launcher_run_dir();
    if (!dir) return -1;
    char p[320];
    snprintf(p, sizeof(p), "%s/resume", dir);
    return read_kv(p, key, out, cap);
}

void launcher_resume_done(void) {
    const char *dir = launcher_run_dir();
    if (!dir) return;
    char p[320];
    snprintf(p, sizeof(p), "%s/resume", dir);
    unlink(p);
    unsetenv("POCKET_RESUME");
}

int launcher_port_display_ready(void) {
    const char *force = getenv("POCKET_PORTS_FORCE");
    if (force && force[0] == '1') return 1;
    if (dev_snapshot_active()) return 0;          /* deterministic snapshots: host state ignored */
    /* Asked per frame by the games wall (stickers, hints): re-checked about once a second. */
    static Uint32 last;
    static int    cached;
    Uint32 now = SDL_GetTicks();
    if (last && now - last < 1000) return cached;
    last = now ? now : 1;
    cached = 0;
    /* 1) kernel side: S08pocket-gpu (brick-pro-vendor) writes "1" once pvrsrvkm + dc_sunxi load. */
    const char *env = getenv("POCKET_RUN_DIR");
    char p[320];
    snprintf(p, sizeof(p), "%s/gpu", (env && env[0]) ? env : "/run/pocketos");
    FILE *f = fopen(p, "r");
    int gpu = f && fgetc(f) == '1';
    if (f) fclose(f);
    if (!gpu) return 0;
    /* 2) SDL side: the shared libSDL2 must carry the GE8300 fbdev EGL driver ("mali",
     *    os/patches/sdl2, enabled by brick-pro-vendor.mk). Stock SDL2 only has "dummy". */
    for (int i = 0; i < SDL_GetNumVideoDrivers(); ++i) {
        const char *d = SDL_GetVideoDriver(i);
        if (d && strcmp(d, LAUNCHER_PORT_VIDEO_DRIVER) == 0) return cached = 1;
    }
    return 0;
}
