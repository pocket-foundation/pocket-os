/* SPDX-License-Identifier: AGPL-3.0-only */
/* Game speed counters and their log line (retroarch_perf.h). */
#include "domains/games/retroarch_perf.h"
#include "domains/games/retroarch_abi.h"
#include "domains/games/retroarch_fx.h"
#include "domains/games/retroarch_hw.h"

#include <stdio.h>
#include <stdlib.h>

#define MIN_LOG_S 5   /* shorter bits of play say nothing */

typedef struct { Uint32 t0, shown, skipped, ran, drawn, ff, dry, longer; Uint64 core, draw, sound; Uint32 core_max, draw_max; } acc_t;
static acc_t g_all, g_sec;
static int   g_dev = -1;
static int   g_rate;   /* sound frames a second at full speed */

/* The speed fast forward really reaches, a second at a time. */
static struct { Uint32 t0, ran; Uint64 sound; double speed; } g_ff;

static void report(const char *what, const acc_t *a, Uint32 now) {
    double s = (now - a->t0) / 1000.0;
    if (s <= 0 || !a->ran) return;
    char speed[24] = "";
    if (a->sound && g_rate > 0) snprintf(speed, sizeof(speed), " speed %.0f %%,", (double)a->sound * 100.0 / g_rate / s);
    char snd[48] = "";
    if (a->dry || a->longer) snprintf(snd, sizeof(snd), ", sound dry %u, stretched %u", a->dry, a->longer);
    char ff[40] = "";
    if (a->ff) snprintf(ff, sizeof(ff), ", fast forward %.2fx", g_ff.speed);
    fprintf(stderr, "[games] %s: %.0f s,%s %.1f shown/s, %u skipped, core %.1f ms (max %.1f), draw %.1f ms (max %.1f)%s%s\n",
            what, s, speed, a->shown / s, a->skipped, (double)a->core / a->ran / 1000.0, a->core_max / 1000.0,
            a->drawn ? (double)a->draw / a->drawn / 1000.0 : 0.0, a->draw_max / 1000.0, ff, snd);
}

static void add_core(acc_t *a, int n, Uint64 us, Uint32 now) {
    if (!a->t0) a->t0 = now ? now : 1;
    a->ran += (Uint32)n;
    a->core += us;
    Uint32 one = (Uint32)(us / (Uint64)n);
    if (one > a->core_max) a->core_max = one;
}

void ra_perf_core(int frames, Uint64 us) {
    if (frames <= 0) return;
    Uint32 now = SDL_GetTicks();
    if (g_dev < 0) g_dev = getenv("POCKETOS_GAME_STATS") != NULL;
    add_core(&g_all, frames, us, now);
    if (!g_dev) return;
    add_core(&g_sec, frames, us, now);
    if (now - g_sec.t0 >= 1000) { report("second", &g_sec, now); SDL_zero(g_sec); g_sec.t0 = now; }
}

void ra_perf_sound(size_t frames, int rate) { g_rate = rate; g_all.sound += frames; g_sec.sound += frames; g_ff.sound += frames; }

void ra_perf_dry(void) { ++g_all.dry; ++g_sec.dry; }
void ra_perf_stretch(void) { ++g_all.longer; ++g_sec.longer; }

static void add_shown(acc_t *a, int skipped, int ff) {
    ++a->shown;
    if (ff) a->ff = 1; else a->skipped += (Uint32)skipped;
}


static void ff_measure(int frames, int ff, double fps) {
    Uint32 now = SDL_GetTicks();
    if (!ff || fps <= 0) { SDL_zero(g_ff); return; }
    if (!g_ff.t0) { g_ff.t0 = now ? now : 1; return; }   /* the clock starts after this turn */
    g_ff.ran += (Uint32)frames;
    if (now - g_ff.t0 < 1000) return;
    double s = (now - g_ff.t0) / 1000.0;
    /* A gpu core runs on until the next picture it draws: its sound says how much of the game passed. */
    g_ff.speed = ra_hw_on() && g_ff.sound && g_rate > 0 ? (double)g_ff.sound / g_rate / s : g_ff.ran / s / fps;
    g_ff.t0 = now; g_ff.ran = 0; g_ff.sound = 0;
}
double ra_perf_ff(void) { return g_ff.speed; }

int ra_perf_env(unsigned cmd, void *data, double fps) {
    if (cmd != RETRO_ENVIRONMENT_GET_THROTTLE_STATE || !data || !ra_hw_on()) return 0;
    struct retro_throttle_state *t = data;
    int ff = ra_fx_cfg()->ff_mult;
    t->mode = ff > 1 ? RETRO_THROTTLE_FAST_FORWARD : 0;
    t->rate = (float)((fps > 1 ? fps : 60.0) * (ff > 1 ? ff : 1));
    return 1;
}

void ra_perf_shown(int skipped, int ff, double fps) {
    add_shown(&g_all, skipped, ff); add_shown(&g_sec, skipped, ff);
    ff_measure(skipped + 1, ff, fps);
}

static void add_draw(acc_t *a, Uint64 us) { ++a->drawn; a->draw += us; if (us > a->draw_max) a->draw_max = (Uint32)us; }
void ra_perf_draw(Uint64 us) { add_draw(&g_all, us); add_draw(&g_sec, us); }

void ra_perf_pause(void) {
    Uint32 now = SDL_GetTicks();
    if (g_all.t0 && now - g_all.t0 >= MIN_LOG_S * 1000) report("speed", &g_all, now);
    SDL_zero(g_all); SDL_zero(g_sec); SDL_zero(g_ff);
}
