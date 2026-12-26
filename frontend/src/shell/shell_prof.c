/* SPDX-License-Identifier: AGPL-3.0-only */
/* Dev-only frame profiler for transitions (core/prof.h; no cost unless armed).
 *   POCKETOS_FRAME_LOG=1 or touch /tmp/pocketos-prof   per-transition stats
 *   POCKETOS_FRAME_LOG=2                               ... plus every frame
 *   POCKETOS_BENCH=1 or touch /tmp/pocketos-bench      on Home: a scripted run
 *       of home transitions (focus spring + lift, cover lean, push / pop
 *       entry), each logged; the file is removed.
 * A "transition" is a run of frames with motion_active(); the log line gives
 * frames, render ms (shell_render only) avg / max, frame period ms (render +
 * blit + vblank wait + sleep) avg / max, then avg / max ms per prof_mark()
 * section (and "blit", the fbdev write, on the device). The files are checked
 * every 2 s via access(). prof_steady(label) marks a frame as part of a steady
 * run (video playback): logged as one line a second. */
#include "shell/shell_priv.h"
#include "core/motion.h"
#include "core/prof.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NTAG 32
static int    g_on, g_env = -1, g_bench = -1, g_busy;
static Uint32 g_check, g_next_step;
static Uint64 g_t0, g_mark;
static const char *g_label = "-";
static const char *g_tag[NTAG];
static Uint64 g_fr[NTAG];                 /* this frame, per tag */
static Uint64 g_sum[NTAG], g_max[NTAG];   /* this transition, per tag */
static int    g_n, g_pn;
static Uint64 g_rsum, g_rmax, g_psum, g_pmax, g_render, g_run0;
static int    g_steady, g_steady_run;     /* prof_steady() this frame / this run */

static const struct { input_action_t act; const char *label; } k_steps[] = {
    {ACT_DOWN, "focus card->tiles (spring+lift)"}, {ACT_RIGHT, "tile right (spring+lift)"},
    {ACT_RIGHT, "tile right (spring+lift)"},       {ACT_LEFT, "tile left (spring+lift)"},
    {ACT_UP, "tiles->card (spring+lean)"},          {ACT_START, "push settings (stagger)"},
    {ACT_BACK, "pop to home (stagger)"},            {ACT_DOWN, "card->tiles (spring+lift)"},
};
#define NSTEPS ((int)(sizeof(k_steps) / sizeof(k_steps[0])))

Uint64 prof_us(void) {
    static Uint64 f;
    if (!f) f = SDL_GetPerformanceFrequency();
    Uint64 c = SDL_GetPerformanceCounter();   /* split: c * 1e6 overflows after ~5 h of ns ticks */
    return c / f * 1000000ull + c % f * 1000000ull / f;
}

int prof_on(void) { return g_on; }

static int tag_ix(const char *tag) {
    for (int i = 0; i < NTAG; ++i) {
        if (g_tag[i] == tag || (g_tag[i] && strcmp(g_tag[i], tag) == 0)) return i;
        if (!g_tag[i]) { g_tag[i] = tag; return i; }
    }
    return -1;
}

void prof_add(const char *tag, Uint64 us) {
    if (!g_on) return;
    int i = tag_ix(tag);
    if (i >= 0) g_fr[i] += us;
}

void prof_mark(const char *tag) {
    if (!g_on) return;
    Uint64 now = prof_us();
    prof_add(tag, now - g_mark);
    g_mark = now;
}

static double ms(Uint64 us) { return (double)us / 1000.0; }

static void flush(void) {
    if (g_n > 1) {
        char b[1536];
        int o = snprintf(b, sizeof(b), "[prof] %-32s frames %3d  render avg %5.2f max %5.2f  period avg %5.2f max %5.2f |",
                         g_label, g_n, ms(g_rsum / (Uint64)g_n), ms(g_rmax), g_pn ? ms(g_psum / (Uint64)g_pn) : 0.0, ms(g_pmax));
        for (int i = 0; i < NTAG && g_tag[i] && o < (int)sizeof(b) - 40; ++i)
            if (g_sum[i]) o += snprintf(b + o, sizeof(b) - (size_t)o, " %s %.2f/%.2f", g_tag[i], ms(g_sum[i] / (Uint64)g_n), ms(g_max[i]));
        fprintf(stderr, "%s\n", b);
    }
    g_n = g_pn = 0;
    g_rsum = g_rmax = g_psum = g_pmax = 0;
    memset(g_sum, 0, sizeof(g_sum));
    memset(g_max, 0, sizeof(g_max));
}

/* The previous frame is complete (its blit included): add it to the run. */
static void commit(Uint64 now) {
    if (!g_t0) return;
    Uint64 per = now - g_t0;
    if (g_busy) {
        if (g_n && (per < 100000 || g_steady_run)) { g_psum += per; g_pn++; if (per > g_pmax) g_pmax = per; }
        if (!g_n) g_run0 = now;
        g_n++;
        g_rsum += g_render;
        if (g_render > g_rmax) g_rmax = g_render;
        for (int i = 0; i < NTAG; ++i) { g_sum[i] += g_fr[i]; if (g_fr[i] > g_max[i]) g_max[i] = g_fr[i]; }
        if (g_steady_run && now - g_run0 >= 1000000) flush();   /* steady state: one line a second */
    } else if (g_n && g_bench < 0) flush();
    if (g_env == 2) {
        char b[512];
        int o = snprintf(b, sizeof(b), "[frame] %s render %5.2f period %5.2f |", g_busy ? "anim" : "idle", ms(g_render), ms(per));
        for (int i = 0; i < NTAG && g_tag[i] && o < (int)sizeof(b) - 40; ++i)
            if (g_fr[i]) o += snprintf(b + o, sizeof(b) - (size_t)o, " %s %.2f", g_tag[i], ms(g_fr[i]));
        fprintf(stderr, "%s\n", b);
    }
    memset(g_fr, 0, sizeof(g_fr));
}

void shell_prof_begin(app_ctx_t *ctx) {
    Uint32 now = SDL_GetTicks();
    if (g_env < 0) {
        const char *e = getenv("POCKETOS_FRAME_LOG");
        g_env = e && e[0] >= '1' && e[0] <= '9' ? e[0] - '0' : 0;
        if (getenv("POCKETOS_BENCH")) g_bench = -2;   /* start once Home is up */
        g_on = g_env > 0;
    }
    if (now - g_check > 2000) {
        g_check = now;
        g_on = g_env > 0 || access("/tmp/pocketos-prof", F_OK) == 0;
        if (g_bench == -1 && access("/tmp/pocketos-bench", F_OK) == 0) { unlink("/tmp/pocketos-bench"); g_bench = -2; }
    }
    if (g_bench == -2 && ctx->current == DOMAIN_HOME && now > 1500) { g_bench = 0; g_on = 1; g_next_step = now + 300; }
    if (g_bench >= 0 && now >= g_next_step) {
        commit(prof_us());
        g_t0 = 0;
        flush();
        if (g_bench >= NSTEPS) { g_bench = -1; g_label = "-"; }
        else {
            g_label = k_steps[g_bench].label;
            shell_dispatch(ctx, k_steps[g_bench].act);
            g_bench++;
            g_next_step = now + 700;
        }
    }
    if (!g_on) return;
    Uint64 t = prof_us();
    commit(t);
    g_t0 = g_mark = t;
}

void prof_steady(const char *label) {
    if (!g_on) return;
    if (g_label != label) { flush(); g_label = label; }   /* preview and fullscreen apart */
    g_steady = 1;
}

void shell_prof_end(void) {
    if (!g_on) return;
    prof_mark("rest");
    g_render = prof_us() - g_t0;
    g_busy = motion_active() || g_steady;
    g_steady_run = g_steady;
    g_steady = 0;
}
