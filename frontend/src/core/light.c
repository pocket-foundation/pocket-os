/* SPDX-License-Identifier: AGPL-3.0-only */
/* What the brightness slider means (light.h). No hardware here: core/sys_hw.c sets it. */
#include "core/light.h"
#include "platform/platform.h"

#include <math.h>

#define LOW   ((double)DEV_BACKLIGHT_MIN)
#define HIGH  255.0
#define NIGHT 50          /* below this the picture gets darker, not the backlight */
#define DEEP  0.24        /* white at LIGHT_MIN */
#define FAINT 0.08        /* never darker than this, also while it dims */

static int bound(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

light_t light_at(int pct, int part) {
    pct = bound(pct, LIGHT_MIN, 100);
    if (part <= 0) return (light_t){0, 100, 100};
    double share = bound(part, 1, 100) / 100.0, raw = LOW, top = 1.0, deep = 0.0;
    if (pct >= NIGHT) raw = LOW * pow(HIGH / LOW, (pct - NIGHT) / (100.0 - NIGHT));   /* every step looks as large as the next */
    else {
        deep = (double)(NIGHT - pct) / (NIGHT - LIGHT_MIN);
        top = pow(DEEP, deep);
    }
    raw *= share;
    if (raw < LOW) { top *= raw / LOW; raw = LOW; }
    if (top < FAINT) top = FAINT;
    if (deep == 0.0 && top < 1.0) deep = fmin(1.0, log(top) / log(DEEP));
    return (light_t){(int)(raw + 0.5), (int)(top * 100 + 0.5), (int)(100 + 70 * deep + 0.5)};
}

int light_from_old(int pct) {
    double raw = LOW + (bound(pct, 10, 100) - 10) * (HIGH - LOW) / 90;
    double now = NIGHT + (100 - NIGHT) * log(raw / LOW) / log(HIGH / LOW);
    return bound((int)(now / 5 + 0.5) * 5, NIGHT, 100);
}

int light_to_old(int pct) {
    return bound((int)(10 + (light_at(pct, 100).raw - LOW) * 90 / (HIGH - LOW) + 0.5), 10, 100);
}
