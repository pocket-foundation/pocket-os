/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/retroarch_pace.h"
#include "core/vblank.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VSYNC_TOL 0.02   /* core fps within 2 % of the panel: lock to it */
#define MAX_CATCH 4      /* frames per tick at most (no spiral after a stall) */

static struct {
    int    vs;          /* locked to the vblank */
    Uint64 last_vb;     /* vblank index the last frames ran at */
    double acc_ms;      /* wall clock: time not yet run */
    Uint32 last_ms;
    double logged_fps;  /* the decision was logged for this core rate */
    int    logged_vs;
} p;

static int vsync_allowed(void) {
    static int on = -1;
    if (on < 0) { const char *e = getenv("POCKETOS_VSYNC_PACE"); on = !(e && strcmp(e, "0") == 0); }
    return on;
}

void ra_pace_reset(void) { memset(&p, 0, sizeof(p)); p.last_ms = SDL_GetTicks(); vblank_pace(0); }

static void log_mode(double fps, double hz, int vs) {
    if (p.logged_fps == fps && p.logged_vs == vs) return;
    p.logged_fps = fps; p.logged_vs = vs;
    if (vs) fprintf(stderr, "[games] pacing: vsync (core %.3f fps, panel %.3f Hz, audio x%.4f)\n", fps, hz, fps / hz);
    else fprintf(stderr, "[games] pacing: wall clock (core %.3f fps, panel %s%.3f Hz)\n", fps, hz > 0 ? "" : "unknown ", hz);
}

int ra_pace_frames(double fps, int paused, double *skew) {
    Uint32 now = SDL_GetTicks();
    *skew = 1.0;
    if (paused || fps <= 0) {
        p.last_ms = now; p.acc_ms = 0; p.vs = 0;
        vblank_pace(0);
        return 0;
    }
    double hz = vblank_hz();
    int vs = vsync_allowed() && hz > 0 && fabs(fps / hz - 1.0) <= VSYNC_TOL;
    log_mode(fps, hz, vs);
    if (vs) {
        Uint64 v = vblank_index();
        if (!p.vs) { p.vs = 1; p.last_vb = v - 1; }   /* resume / switch: one frame now */
        Uint64 d = v - p.last_vb;
        p.last_vb = v;
        p.last_ms = now; p.acc_ms = 0;
        vblank_pace(1);
        *skew = fps / hz;
        return d > MAX_CATCH ? MAX_CATCH : (int)d;
    }
    if (p.vs) { p.vs = 0; p.last_ms = now; p.acc_ms = 0; vblank_pace(0); }
    double frame_ms = 1000.0 / fps;   /* real-time pacing: catch up when a UI frame took longer than a core frame */
    p.acc_ms += (double)(now - p.last_ms);
    p.last_ms = now;
    if (p.acc_ms > frame_ms * MAX_CATCH) p.acc_ms = frame_ms * MAX_CATCH;
    int n = 0;
    for (; p.acc_ms >= frame_ms; p.acc_ms -= frame_ms) ++n;
    return n;
}
