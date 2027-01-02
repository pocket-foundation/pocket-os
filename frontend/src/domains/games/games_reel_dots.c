/* SPDX-License-Identifier: AGPL-3.0-only */
/* The words of the reel in the new look: a tile under the middle card with the game, its system, when it was left and
 * where it stands among the others. The cards themselves are games_reel.c. */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_facts.h"
#include "domains/games/games_reel.h"

#include <stdio.h>
#include <string.h>

void games_reel_running(app_ctx_t *ctx, SDL_Renderer *r, SDL_Rect card) {
    dk_t k = gd_kit(ctx, r);
    gd_word(&k, "Running", card.x + 16, card.y + 16, 1);
}

void games_reel_words(app_ctx_t *ctx, SDL_Renderer *r, const game_rom_t *rom, int now, int shown, int sel, int n, const char *hint) {
    dk_t k = gd_kit(ctx, r);
    const theme_t *th = k.th;
    const int rx = 850;
    char when[48], pos[24];
    dk_tile(&k, (SDL_Rect){152, 558, 720, 140});
    snprintf(pos, sizeof(pos), "%d of %d", sel + 1, n);
    int dots = n < 15 ? n : 15, at = n > 1 ? sel * (dots - 1) / (n - 1) : 0, x = rx - dots * 13;
    gd_dots(&k, x, 662, dots, 1, 0, dots, 13, 0.76f, th->track);
    gd_dots(&k, x + at * 13, 662, 1, 1, 0, 1, 13, 0.9f, DOTS_LIVE);
    if (hint[0]) gd_hints(ctx, r, hint, pos);
    if (!shown) return;
    dk_title(&k, rom->title, 174, 570, 490, 40, 28, 2, th->text);
    gd_system(&k, rom->con, 175, 673, x - 24 - 175, 3.2f, th->text, th->muted, NULL);
    if (now) snprintf(when, sizeof(when), "Playing now");
    else if (games_block(rom)) snprintf(when, sizeof(when), "Can't start %s", games_block(rom));
    else games_when_text(rom, when, sizeof(when));
    char *b = strstr(when, "start ");   /* a quiet word over what matters */
    b = b ? b + 5 : strchr(when, ' ');
    if (b) *b++ = '\0';
    if (b) b[0] = b[0] >= 'a' && b[0] <= 'z' ? (char)(b[0] - 32) : b[0];
    gd_right(&k, when, rx, 594, ui_px(19), FONT_SEMIBOLD, th->muted);
    if (b) gd_right(&k, b, rx, 626, ui_px(22), FONT_SEMIBOLD, th->text);
}
