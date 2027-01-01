/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/motion.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/ui.h"

static Uint32   g_last_run;
static unsigned g_frame = 2;

/* POCKETOS_MOTION_STEP=16 (snapshots only, scripts/test-motion.sh): every frame is that many ms after the one before,
 * however long it took, so a picture in the middle of a move can be asked for. */
static Uint32 g_step_now = 100000;
int motion_step(void) {
    static int step = -1;
    const char *e;
    if (step < 0) step = dev_snapshot_active() && (e = getenv("POCKETOS_MOTION_STEP")) != NULL ? atoi(e) : 0;
    return step;
}
Uint32   motion_now(void) { return motion_step() > 0 ? g_step_now : SDL_GetTicks(); }
void     motion_frame(void) { ++g_frame; if (motion_step() > 0) g_step_now += (Uint32)motion_step(); }
unsigned motion_frames(void) { return g_frame; }

int motion_level(void) {
    int v = prefs_get()->ui_motion;
    return v < 0 || v > 2 ? 0 : v;
}

float motion_ease(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}

float motion_ease_back(float t, float s) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float u = t - 1.0f;
    return 1.0f + (s + 1.0f) * u * u * u + s * u * u;
}

void motion_poke(void) { g_last_run = motion_now(); }

static Uint32 scaled(Uint32 dur) {
    int lv = motion_level();
    return lv == 2 ? 0 : lv == 1 ? dur / 2 : dur;
}

void motion_set(motion_t *m, float v) {
    m->from = m->to = v;
    m->dur = 0;
    m->t0 = motion_now();
    m->init = 1;
    m->ease = 0;
}

float motion_get(motion_t *m) {
    if (!m->init) return m->to;
    if (!m->dur) return m->to;
    Uint32 el = motion_now() - m->t0;
    if (el >= m->dur) { m->dur = 0; m->from = m->to; return m->to; }
    g_last_run = motion_now();
    float t = (float)el / (float)m->dur;
    return m->from + (m->to - m->from) * (m->ease ? motion_ease_back(t, 1.3f) : motion_ease(t));
}

void motion_to(motion_t *m, float to, Uint32 dur_ms) {
    if (!m->init) { motion_set(m, to); return; }
    float now = motion_get(m);
    Uint32 d = scaled(dur_ms);
    m->from = now;
    m->to = to;
    m->t0 = motion_now();
    m->dur = d;
    m->ease = 0;
    if (d) g_last_run = m->t0;
}

int motion_follow(motion_t *m, int target, Uint32 dur_ms) {
    if (!m->init) motion_set(m, (float)target);
    else if ((int)m->to != target) {
        if (dur_ms == MO_FOCUS && ui_console()) {   /* springy focus (v5): back-out, or a jump */
            if (motion_level() != 0) motion_set(m, (float)target);
            else { motion_to(m, (float)target, MO_SPRING); m->ease = 1; }
        } else motion_to(m, (float)target, dur_ms);
    }
    float v = motion_get(m);
    return (int)(v + (v >= 0 ? 0.5f : -0.5f));
}

float motion_progress(motion_t *m) {
    if (!m->init || !m->dur) return 1.0f;
    float v = motion_get(m);
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

int motion_running(const motion_t *m) {
    return m->init && m->dur && motion_now() - m->t0 < m->dur;
}

Uint32 motion_quiet_ms(void) { return motion_now() - g_last_run; }
int motion_active(void) { return motion_now() - g_last_run < 50; }

int motion_dx(int px) { return motion_level() == 0 ? px : 0; }
