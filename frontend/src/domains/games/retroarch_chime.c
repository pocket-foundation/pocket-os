/* SPDX-License-Identifier: AGPL-3.0-only */
/* The sound of an unlocked achievement, mixed into the game's own (retroarch_chime.h). */
#include "domains/games/retroarch_chime.h"
#include "core/sfx.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

static int16_t *g_pcm;       /* stereo, at the rate of the game's device */
static size_t   g_n, g_at;   /* frames; where it is, g_n = silent */
static int      g_rate, g_go;

static void load(int rate) {
    const char *dirs[] = {getenv("POCKETOS_SOUNDS"), "/usr/share/pocketos/sounds", "assets/sounds", "frontend/assets/sounds"};
    SDL_AudioSpec sp;
    SDL_AudioCVT cv;
    Uint8 *b = NULL;
    Uint32 len = 0;
    char p[512];
    ra_chime_free();
    g_rate = rate;
    for (int i = 0; i < 4 && !b; ++i) {
        if (!dirs[i] || !dirs[i][0]) continue;
        snprintf(p, sizeof(p), "%.480s/achievement.wav", dirs[i]);
        if (!SDL_LoadWAV(p, &sp, &b, &len)) b = NULL;
    }
    if (!b) return;
    if (SDL_BuildAudioCVT(&cv, sp.format, sp.channels, sp.freq, AUDIO_S16SYS, 2, rate) >= 0) {
        cv.len = (int)len;
        cv.buf = malloc((size_t)len * (size_t)cv.len_mult);
        if (cv.buf) {
            SDL_memcpy(cv.buf, b, len);
            cv.len_cvt = cv.len;
            if (!cv.needed || SDL_ConvertAudio(&cv) == 0) { g_pcm = (int16_t *)(void *)cv.buf; g_n = (size_t)cv.len_cvt / 4; }
            else free(cv.buf);
        }
    }
    SDL_FreeWAV(b);
    g_at = g_n;
}

void ra_chime_play(void) { g_go = sfx_get_level() > 0; }

void ra_chime_mix(int16_t *out, size_t frames, int rate, int gain) {
    if (g_go) { if (!g_pcm || rate != g_rate) load(rate); g_at = 0; g_go = 0; }
    if (g_at >= g_n) return;
    if (sfx_get_level() < 2) gain = gain * 3 / 4;
    for (size_t i = 0; i < frames && g_at < g_n; ++i, ++g_at)
        for (int c = 0; c < 2; ++c) {
            int s = out[i * 2 + c] + g_pcm[g_at * 2 + c] * gain / 100;
            out[i * 2 + c] = (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
        }
}

void ra_chime_free(void) { free(g_pcm); g_pcm = NULL; g_n = g_at = 0; }
