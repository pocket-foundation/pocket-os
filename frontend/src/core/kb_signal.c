/* SPDX-License-Identifier: AGPL-3.0-only */
/* Keybed kit: Wi-Fi signal level (with hysteresis) and the Wi-Fi fan glyph
 * (docs/ux/network-settings.md §2). Never a number, never an accent. */
#include "core/kb.h"
#include "core/sprite.h"

/* Thresholds (dBm) for levels 4 / 3 / 2; below the last is 1. */
static const int k_thr[3] = {-55, -67, -78};

static int plain_level(int dbm) {
    for (int i = 0; i < 3; ++i) if (dbm >= k_thr[i]) return 4 - i;
    return 1;
}

int net_signal_level(int prev_level, int dbm) {
    if (dbm >= 0 || dbm <= -120) return 0;   /* no reading: not in range */
    int lv = plain_level(dbm);
    if (prev_level <= 0 || lv >= prev_level) return lv;   /* rises at once */
    int held = plain_level(dbm + 3);                       /* falls 3 dB late */
    return held < prev_level ? held : prev_level;
}

const char *net_signal_word(int level) {
    static const char *const w[5] = {"", "Weak", "Fair", "Good", "Excellent"};
    return (level >= 0 && level <= 4) ? w[level] : "";
}

/* Pre-rendered masks (scripts/gen-icons.py, SG table of the mock): four blits
 * of a 26 x 20 (or 34 x 26) texture, no per-frame geometry. */
void kb_wifi(SDL_Renderer *r, const theme_t *th, int x, int y, int level, int small) {
    int w = small ? KB_WIFI_SW : KB_WIFI_W;
    if (level == KB_WIFI_OFF) {
        sprite_status(r, STATUS_WIFIOFF, w, x, y, th->control);
        sprite_status(r, STATUS_WIFISLASH, w, x, y, th->muted);
        return;
    }
    for (int i = 0; i < 4; ++i)
        sprite_status(r, STATUS_WIFI0 + i, w, x, y, i < level ? th->text : th->control);
}
