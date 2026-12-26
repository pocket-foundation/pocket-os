/* SPDX-License-Identifier: AGPL-3.0-only */
/* pocket-boot: the PocketOS boot animation (docs/ux/boot-animation.md).
 *
 * Starts on top of the U-Boot splash (never clears the screen), plays the
 * "lamp test" intro + boot.wav, loops a 4-step pattern until pocketos-ui sends
 * SIGUSR1, plays exit part 1 (ready chord) and exits leaving frame E1; the UI
 * plays exit part 2. Only small dirty regions are redrawn, straight into the
 * visible /dev/fb0 page; the loop runs at 30 fps and sleeps in ppoll().
 *
 * Desktop checks:
 *   pocket-boot --dump-frames DIR [--ready MS] [--fps N] [--at 0,300,2200]
 *       simulated clock into an off-screen buffer, PNG frames
 *   pocket-boot --offscreen [--ready MS] [--sound F]
 *       real-time loop into RAM (CPU measurement), exits after X1
 */
#define _GNU_SOURCE
#include "device.h"
#include "anim.h"
#include "png.h"
#include "scene.h"
#include "sound.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

/* Audio leaves the dmix buffer late: delay the picture by this much so the
 * mark's relight lands on the glass note (tune on the device, §8). */
#define BOOT_AV_OFFSET_MS 60.0

static volatile sig_atomic_t g_ready, g_term;
static void on_usr1(int s) { (void)s; g_ready = 1; }
static void on_term(int s) { (void)s; g_term = 1; }

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static double cpu_ms(void) {
    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    return (ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000.0 + (ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1000.0;
}

typedef struct {
    const char *plate, *sound, *marker, *pidfile, *dump_dir, *at;
    double ready_ms, timeout_s, fps;
    int offscreen, no_sound;
} opts_t;

static int parse(int argc, char **argv, opts_t *o) {
    *o = (opts_t){"/usr/share/pocketos/bootlogo.bmp", "/usr/share/pocketos/sounds/boot.wav", NULL,
                  NULL, NULL, NULL, -1, 90, 30, 0, 0};
    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--offscreen")) o->offscreen = 1;
        else if (!strcmp(a, "--no-sound")) o->no_sound = 1;
        else if (!v) return -1;
        else if (!strcmp(a, "--plate")) o->plate = argv[++i];
        else if (!strcmp(a, "--sound")) o->sound = argv[++i];
        else if (!strcmp(a, "--audio-marker")) o->marker = argv[++i];
        else if (!strcmp(a, "--pidfile")) o->pidfile = argv[++i];
        else if (!strcmp(a, "--dump-frames")) o->dump_dir = argv[++i];
        else if (!strcmp(a, "--at")) o->at = argv[++i];
        else if (!strcmp(a, "--ready")) o->ready_ms = atof(argv[++i]);
        else if (!strcmp(a, "--timeout")) o->timeout_s = atof(argv[++i]);
        else if (!strcmp(a, "--fps")) o->fps = atof(argv[++i]);
        else return -1;
    }
    if (o->fps < 1) o->fps = 30;
    return 0;
}

static int open_fb(canvas_t *c, void **map, size_t *len) {
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    struct fb_var_screeninfo vi;
    struct fb_fix_screeninfo fi;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &vi) < 0 || ioctl(fd, FBIOGET_FSCREENINFO, &fi) < 0 || vi.bits_per_pixel != 32) {
        close(fd);
        return -1;
    }
    ioctl(fd, FBIOBLANK, FB_BLANK_UNBLANK);   /* no-op when S02 already unblanked */
    void *m = mmap(NULL, fi.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED) return -1;
    *map = m;
    *len = fi.smem_len;
    c->mem = (uint8_t *)m + (size_t)vi.yoffset * fi.line_length + (size_t)vi.xoffset * 4;
    c->stride = (int)fi.line_length;
    c->w = (int)vi.xres;
    c->h = (int)vi.yres;
    c->ro = (int)vi.red.offset; c->go = (int)vi.green.offset; c->bo = (int)vi.blue.offset;
    c->to = vi.transp.length ? (int)vi.transp.offset : (c->ro == 16 && c->go == 8 && c->bo == 0 ? 24 : -1);
    return 0;
}

static int dump_frames(const opts_t *o, canvas_t *c) {
    double step = 1000.0 / o->fps, xs = -1, next_at = 0;
    const char *at = o->at;
    if (at) next_at = atof(at);
    int written = 0, maxpx = 0;
    long sumpx = 0, n = 0;
    for (double t = 0;; t += step) {
        if (o->ready_ms >= 0 && t >= o->ready_ms && xs < 0) xs = boot_exit_start(t);
        boot_state_t s;
        boot_state(t, xs, &s);
        int px = s.done ? scene_finish(c) : scene_update(c, &s);
        sumpx += px; ++n;
        if (px > maxpx) maxpx = px;
        int want = !at || t + 1e-6 >= next_at || s.done;
        if (want && (!at || *at)) {
            char path[512];
            snprintf(path, sizeof(path), "%s/t%05d.png", o->dump_dir, (int)lround(t));
            if (png_write_rgb(path, (const uint32_t *)c->mem, c->w, c->h, c->stride / 4) == 0) ++written;
            if (at) { at = strchr(at, ','); at = at ? at + 1 : ""; next_at = *at ? atof(at) : 1e12; }
        }
        if (s.done || (xs < 0 && t > 20000)) break;
    }
    printf("pocket-boot: %d PNG(s) in %s, %ld frames, avg %ld px, max %d px per frame\n",
           written, o->dump_dir, n, n ? sumpx / n : 0, maxpx);
    return 0;
}

int main(int argc, char **argv) {
    opts_t o;
    if (parse(argc, argv, &o) != 0) {
        fprintf(stderr, "usage: pocket-boot [--plate BMP] [--sound WAV] [--no-sound] [--audio-marker PATH]\n"
                        "       [--timeout S] [--pidfile PATH] [--offscreen] [--dump-frames DIR]\n"
                        "       [--ready MS] [--fps N] [--at MS,MS,...]\n");
        return 2;
    }
    canvas_t c;
    void *map = NULL;
    size_t map_len = 0;
    uint32_t *ram = NULL;
    int on_fb = !o.offscreen && !o.dump_dir;
    if (on_fb) {
        if (open_fb(&c, &map, &map_len) != 0) { fprintf(stderr, "pocket-boot: no usable /dev/fb0\n"); return 1; }
    } else {
        ram = calloc(DEV_SCREEN_W * DEV_SCREEN_H, 4);
        if (!ram) return 1;
        c = (canvas_t){(uint8_t *)ram, DEV_SCREEN_W * 4, DEV_SCREEN_W, DEV_SCREEN_H, 16, 8, 0, -1};
    }
    if (scene_init(o.plate, &c) != 0) return 1;
    if (o.dump_dir) return dump_frames(&o, &c);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));   /* sa_flags = 0: no SA_RESTART, ppoll wakes */
    sa.sa_handler = on_usr1;
    sigaction(SIGUSR1, &sa, NULL);
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sa.sa_handler = SIG_IGN;
    sigaction(SIGCHLD, &sa, NULL);   /* the sound child is never waited for */
    const char *pidfile = o.pidfile ? o.pidfile : on_fb ? "/run/pocket-boot.pid" : NULL;
    if (pidfile) {   /* pocketos-ui finds us here (shell/boot_handover.c) */
        FILE *fp = fopen(pidfile, "w");
        if (fp) { fprintf(fp, "%d\n", (int)getpid()); fclose(fp); }
    }

    double start = now_ms(), av = 0;
    if (!o.no_sound) {
        int level, vol;
        sound_prefs(&level, &vol);
        if (level > 0 && vol > 0 && sound_start(o.sound, level == 1 ? 0.5 : 1.0, o.marker) == 0) av = BOOT_AV_OFFSET_MS;
    }
    double t0 = now_ms(), xs = -1, busy_ms = 0, cpu0 = cpu_ms();
    long frames = 0, sumpx = 0;
    int maxpx = 0;
    while (!g_term) {
        double now = now_ms(), t = now - t0 - av;
        if (t < 0) t = 0;
        int want_exit = g_ready || (o.ready_ms >= 0 && t >= o.ready_ms) ||
                        (o.timeout_s > 0 && now - start > o.timeout_s * 1000.0);
        if (want_exit && xs < 0) xs = boot_exit_start(t);
        boot_state_t s;
        boot_state(t, xs, &s);
        int px = s.done ? scene_finish(&c) : scene_update(&c, &s);
        ++frames; sumpx += px;
        if (px > maxpx) maxpx = px;
        double spent = now_ms() - now;
        busy_ms += spent;
        if (s.done) break;
        /* 60 fps for the intro and the exit, 30 fps in the loop; idle through the hold. */
        double period = (t < T_LOOP || xs >= 0) ? 1000.0 / 60 : 1000.0 / 30;
        double wait = t < 200 ? 200 - t : period - spent;
        if (xs >= 0 && t < xs && xs - t < wait) wait = xs - t;
        if (wait < 1) wait = 1;
        struct timespec ts = {(time_t)(wait / 1000), (long)(fmod(wait, 1000.0) * 1e6)};
        ppoll(NULL, 0, &ts, NULL);   /* SIGUSR1 / SIGTERM interrupt it */
    }
    double wall = now_ms() - start, cpu = cpu_ms() - cpu0;
    fprintf(stderr, "pocket-boot: %s after %.0f ms, %ld frames, avg %ld px, max %d px, draw %.1f ms total, "
                    "cpu %.0f ms (%.1f%% of one core)\n", g_term ? "terminated" : "exit",
            wall, frames, frames ? sumpx / frames : 0, maxpx, busy_ms, cpu, wall > 0 ? 100.0 * cpu / wall : 0);
    if (pidfile) unlink(pidfile);
    scene_free();
    if (map) munmap(map, map_len);
    free(ram);
    return 0;
}
