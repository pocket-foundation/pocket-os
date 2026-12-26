/* SPDX-License-Identifier: AGPL-3.0-only */
/* The sound filter (retroarch_tone.h): one second-order section. */
#include "domains/games/retroarch_tone.h"

#include <math.h>
#include <string.h>

#define TONE_Q 0.6   /* no bump at the corner */
/* Corner per level. Light: about -1 dB at 4 kHz, -4 dB at 8 kHz. Strong: -4 and -14 dB (too dull as the start). */
static const double HZ[RA_TONE_COUNT] = {0, 8000.0, 4000.0};

static int   g_level, g_rate;
static float g_b0, g_a1, g_a2;   /* b1 = 2 b0, b2 = b0 */
static float g_z[2][2];          /* per channel */

void ra_tone_reset(void) { memset(g_z, 0, sizeof(g_z)); }

const char *ra_tone_name(int level) {
    static const char *const n[RA_TONE_COUNT] = {"Off", "Light", "Strong"};
    return n[level >= 0 && level < RA_TONE_COUNT ? level : 0];
}
const char *ra_tone_desc(int level) {
    static const char *const d[RA_TONE_COUNT] = {
        "The sound as the game made it.", "Takes the sharp edge off the sound.", "A warm, soft sound."};
    return d[level >= 0 && level < RA_TONE_COUNT ? level : 0];
}

static void setup(int rate, int level) {
    double w = 2.0 * 3.14159265358979 * HZ[level] / rate, c = cos(w), al = sin(w) / (2.0 * TONE_Q), a0 = 1.0 + al;
    g_b0 = (float)((1.0 - c) / 2.0 / a0);
    g_a1 = (float)(-2.0 * c / a0);
    g_a2 = (float)((1.0 - al) / a0);
    g_rate = rate; g_level = level;
}

void ra_tone_run(int16_t *pcm, size_t frames, int rate, int level) {
    if (level <= RA_TONE_OFF || level >= RA_TONE_COUNT || rate < 3 * (int)HZ[level]) return;
    if (rate != g_rate || level != g_level) { setup(rate, level); ra_tone_reset(); }
    for (int ch = 0; ch < 2; ++ch) {
        float z1 = g_z[ch][0], z2 = g_z[ch][1];
        for (size_t i = 0; i < frames; ++i) {
            float x = pcm[i * 2 + (size_t)ch], y = g_b0 * x + z1;
            z1 = 2.0f * g_b0 * x - g_a1 * y + z2;
            z2 = g_b0 * x - g_a2 * y;
            pcm[i * 2 + (size_t)ch] = (int16_t)lrintf(y > 32767.0f ? 32767.0f : y < -32768.0f ? -32768.0f : y);
        }
        if (fabsf(z1) + fabsf(z2) < 1e-6f) z1 = z2 = 0;   /* silence: no denormals */
        g_z[ch][0] = z1; g_z[ch][1] = z2;
    }
}
