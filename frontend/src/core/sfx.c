/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/sfx.h"
#include "core/audio_out.h"
#include "core/dev_mode.h"
#include "core/sys_hw.h"
#include "core/sys_hw_priv.h"
#include "core/fsx.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SFX_RATE     48000
#define SFX_VOICES   2
#define SFX_IDLE_MS  10000u   /* close the device after this long without a sound */
#define SFX_TRIG_MS  300u     /* a toggle flip this soon after A / left / right is "ours" */
#define SFX_TOGGLES  16

typedef struct { Sint16 *pcm; int frames, ch; } clip_t;
typedef struct { const clip_t *c; int pos; } voice_t;

/* Mono where the stereo width is inaudible on the speaker; notify keeps its image. */
static const struct { const char *name; int mono; } k_clips[SFX_ID_COUNT] = {
    {"navigate", 1}, {"confirm", 1}, {"back", 1}, {"toggle_on", 1},
    {"toggle_off", 1}, {"notify", 0}, {"error", 1},
};

static clip_t            g_clip[SFX_ID_COUNT];
static voice_t           g_voice[SFX_VOICES];
static SDL_AudioDeviceID g_dev;
static int               g_ready, g_level = 1, g_gain = 16384, g_pending = -1;
static Uint32            g_last_play, g_last_trig;
static struct { int x, y, on; } g_tg[2][SFX_TOGGLES];
static int               g_tgn[2], g_tcur;

static void audio_cb(void *ud, Uint8 *stream, int len) {
    (void)ud;
    Sint16 *out = (Sint16 *)stream;
    int frames = len / 4;
    memset(stream, 0, (size_t)len);
    for (int v = 0; v < SFX_VOICES; ++v) {
        voice_t *vo = &g_voice[v];
        if (!vo->c) continue;
        const clip_t *c = vo->c;
        int n = c->frames - vo->pos;
        if (n > frames) n = frames;
        const Sint16 *src = c->pcm + (size_t)vo->pos * (size_t)c->ch;
        for (int i = 0; i < n; ++i) {
            int l = src[i * c->ch], r = src[i * c->ch + c->ch - 1];
            l = out[2 * i] + ((l * g_gain) >> 15);
            r = out[2 * i + 1] + ((r * g_gain) >> 15);
            out[2 * i]     = (Sint16)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            out[2 * i + 1] = (Sint16)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
        }
        vo->pos += n;
        if (vo->pos >= c->frames) vo->c = NULL;
    }
}

/* Decode one WAV (16-bit PCM, 48 kHz), optionally to mono, trim the silent tail
 * (|s| <= 32 is below the speaker's noise floor) and fade the last 10 ms. */
static void load_clip(const char *dir, int id) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.wav", dir, k_clips[id].name);
    SDL_AudioSpec spec;
    Uint8 *buf = NULL;
    Uint32 len = 0;
    if (!SDL_LoadWAV(path, &spec, &buf, &len)) return;
    if (spec.format != AUDIO_S16LSB || spec.freq != SFX_RATE || spec.channels < 1 || spec.channels > 2) {
        SDL_FreeWAV(buf);
        return;
    }
    const Sint16 *s = (const Sint16 *)buf;
    int ich = spec.channels, frames = (int)(len / (Uint32)(2 * ich)), last = 0;
    for (int i = 0; i < frames * ich; ++i)
        if (s[i] > 32 || s[i] < -32) last = i / ich;
    int keep = last + SFX_RATE / 100 < frames ? last + SFX_RATE / 100 : frames;
    int och = k_clips[id].mono ? 1 : ich;
    Sint16 *pcm = malloc((size_t)keep * (size_t)och * sizeof(Sint16));
    if (pcm) {
        int fade = SFX_RATE / 100;
        for (int i = 0; i < keep; ++i) {
            int g = keep - i < fade ? (keep - i) * 256 / fade : 256;
            for (int c = 0; c < och; ++c) {
                int v = och == ich ? s[i * ich + c] : (s[i * ich] + s[i * ich + ich - 1]) / 2;
                pcm[i * och + c] = (Sint16)(v * g / 256);
            }
        }
        g_clip[id] = (clip_t){pcm, keep, och};
    }
    SDL_FreeWAV(buf);
}

void sfx_init(void) {
    if (g_ready || dev_snapshot_active() || !SDL_WasInit(SDL_INIT_AUDIO)) return;
    const char *env = getenv("POCKETOS_SOUNDS");
    const char *dirs[] = {env, "/usr/share/pocketos/sounds", "assets/sounds", "frontend/assets/sounds", NULL};
    const char *dir = NULL;
    for (int i = 0; i < 4 && !dir; ++i) {
        char probe[512];
        if (!dirs[i] || !dirs[i][0]) continue;
        snprintf(probe, sizeof(probe), "%s/navigate.wav", dirs[i]);
        if (access(probe, R_OK) == 0) dir = dirs[i];
    }
    if (!dir) return;
    size_t bytes = 0;
    for (int i = 0; i < SFX_ID_COUNT; ++i) {
        load_clip(dir, i);
        bytes += (size_t)g_clip[i].frames * (size_t)g_clip[i].ch * 2;
    }
    fprintf(stderr, "[PocketOS] sfx: %s, %zu KiB\n", dir, bytes / 1024);
    g_ready = 1;
}

static void close_dev(void) {
    if (!g_dev) return;
    SDL_CloseAudioDevice(g_dev);   /* joins the audio thread */
    g_dev = 0;
    memset(g_voice, 0, sizeof(g_voice));
}

void sfx_shutdown(void) {
    close_dev();
    for (int i = 0; i < SFX_ID_COUNT; ++i) free(g_clip[i].pcm);
    memset(g_clip, 0, sizeof(g_clip));
    g_ready = 0;
}

void sfx_set_level(int level) {
    g_level = level < 0 ? 0 : level > 2 ? 2 : level;
    g_gain = g_level == 2 ? 32767 : 16384;
}
int sfx_get_level(void) { return g_level; }

void sfx_play(sfx_id_t id) {
    if (!g_ready || (int)id < 0 || id >= SFX_ID_COUNT) return;
    if (id == SFX_NAVIGATE || id == SFX_CONFIRM) g_last_trig = SDL_GetTicks();
    if ((int)id > g_pending) g_pending = (int)id;
}

void sfx_toggle_seen(int x, int y, int on) {
    if (!g_ready) return;
    int n = g_tgn[g_tcur];
    if (n >= SFX_TOGGLES) return;
    g_tg[g_tcur][n].x = x; g_tg[g_tcur][n].y = y; g_tg[g_tcur][n].on = on ? 1 : 0;
    g_tgn[g_tcur] = n + 1;
}

/* One toggle changed state in place: same toggles at the same spots as last frame. */
static int toggle_flip(void) {
    int c = g_tcur, p = !c, n = g_tgn[c], hit = -1;
    if (n == 0 || n != g_tgn[p]) return -1;
    for (int i = 0; i < n; ++i) {
        if (g_tg[c][i].x != g_tg[p][i].x || g_tg[c][i].y != g_tg[p][i].y) return -1;
        if (g_tg[c][i].on != g_tg[p][i].on) {
            if (hit >= 0) return -1;
            hit = i;
        }
    }
    return hit < 0 ? -1 : g_tg[c][hit].on;
}

static void start_voice(const clip_t *c) {
    if (!g_dev) {
        SDL_AudioSpec want, have;
        SDL_zero(want);
        want.freq = SFX_RATE;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 512;   /* dmix rounds up to its 1024-frame period */
        want.callback = audio_cb;
        g_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
        if (!g_dev) return;
        SDL_PauseAudioDevice(g_dev, 0);
    }
    SDL_LockAudioDevice(g_dev);
    int v = !g_voice[0].c ? 0 : !g_voice[1].c ? 1 : (g_voice[0].pos > g_voice[1].pos ? 0 : 1);
    g_voice[v].c = c;
    g_voice[v].pos = 0;
    SDL_UnlockAudioDevice(g_dev);
}

void sfx_tick(int blocked) {
    if (!g_ready) return;
    Uint32 now = SDL_GetTicks();
    int flip = toggle_flip();
    if (flip >= 0 && now - g_last_trig < SFX_TRIG_MS) {
        int id = flip ? SFX_TOGGLE_ON : SFX_TOGGLE_OFF;
        if (id > g_pending) g_pending = id;
    }
    g_tcur = !g_tcur;
    g_tgn[g_tcur] = 0;

    int id = g_pending;
    g_pending = -1;
    /* Bluetooth: the sink takes one stream (music's) and adds ~200 ms of latency, so
     * no UI sounds there (docs/bluetooth-audio.md). */
    if (blocked || audio_out_bt()) { close_dev(); return; }   /* the game / video owns audio */
    if (id >= 0 && g_level > 0 && sys_hw_cached_volume() > 0 && !sys_hw_speaker_muted() && g_clip[id].pcm) {   /* side switch silent: no ui sounds */
        start_voice(&g_clip[id]);
        g_last_play = now;
    }
    if (g_dev && now - g_last_play > SFX_IDLE_MS) {
        SDL_LockAudioDevice(g_dev);
        int busy = g_voice[0].c || g_voice[1].c;
        SDL_UnlockAudioDevice(g_dev);
        if (!busy) close_dev();
    }
}

void sfx_boot_mirror(int level, int master_vol) {
    static int last_level = -1, last_vol = -1;
    if ((level == last_level && master_vol == last_vol) || !sys_hw_is_handheld()) return;
    mkdir("/var/lib/pocketos", 0755);
    fsx_out_t o;
    FILE *fp = fsx_begin(&o, "/var/lib/pocketos/boot.conf");
    if (!fp) return;
    fprintf(fp, "ui_sounds=%d\nmaster_vol=%d\n", level, master_vol);
    if (fsx_commit(&o, 0) == 0) {
        last_level = level;
        last_vol = master_vol;
    }
}
