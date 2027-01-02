/* SPDX-License-Identifier: AGPL-3.0-only */
/* A running game's pictures straight into the framebuffer page (game_overlay_screen.h, main.c). */
#include "domains/games/game_overlay_screen.h"
#include "domains/games/achv_card.h"
#include "domains/games/games_ff.h"
#include "domains/games/games_hotkeys.h"
#include "domains/games/games_turbo.h"
#include "domains/games/retroarch.h"
#include "domains/games/retroarch_duo_art.h"
#include "domains/games/retroarch_show.h"
#include "core/prefs.h"

static int marked(void) { return games_ff_mark_shown() || games_turbo_mark_shown(); }

void game_overlay_direct_ready(app_ctx_t *ctx, SDL_Renderer *r) { ra_duo_words(app_font(ctx), r); }
int game_overlay_direct_gpu(int w, int h) { return retroarch_direct_gpu(w, h); }
void game_overlay_direct_view(int *w, int *h) { retroarch_direct_view(w, h); }
void game_overlay_direct_left(void) { retroarch_direct_left(); }
void *game_overlay_direct_fence(void) { return retroarch_direct_fence(); }
void game_overlay_direct_wait(void *fence) { retroarch_direct_wait(fence); }
int game_overlay_direct_later(void) { return retroarch_direct_later(); }
int game_overlay_direct_frame(app_ctx_t *ctx, void *mem, long off, int stride, int w, int h, int full, int force) {
    if (!game_overlay_direct_ok(ctx)) return 0;
    int turn = games_hk_frame(1);
    retroarch_direct_aim(mem, off, stride, w, h, force || marked(), full);
    retroarch_tick(turn);
    games_turbo_frame(ctx, 1);
    int mark = games_ff_mark_changed() | games_turbo_mark_changed(), drawn = off >= 0 ? retroarch_direct_draw_gpu(mem, stride, w, h, full || mark, force) : 0;
    ra_show_target(-1);
    if (!drawn) drawn = retroarch_direct_draw(mem, stride, w, h, full || mark, force);
    if (drawn > 1 && marked()) retroarch_direct_wait(retroarch_direct_fence());   /* it goes over the picture */
    if (drawn > 1) { games_ff_mark_direct(mem, stride, w, h); games_turbo_mark_direct(mem, stride, w, h); }
    return mark && drawn == 2 ? 3 : drawn;   /* the other page has the old mark */
}
void game_overlay_direct_hud(const uint32_t *px, int pitch_px, int rows, int x0, int x1) { retroarch_direct_hud(px, pitch_px, rows, x0, x1); }

int game_overlay_mark(app_ctx_t *ctx, SDL_Renderer *r) {
    if (r) { games_ff_mark(ctx, r); games_turbo_mark(ctx, r); }
    return (int)((unsigned)achv_card_mark(ctx, r) * 1000u + (unsigned)games_ff_mark_value() + (games_turbo_mark_value() << 12));
}
int game_overlay_card(app_ctx_t *ctx, SDL_Renderer *r) { return achv_card_mark(ctx, r); }
void game_overlay_mark_layer(int on) { games_ff_mark_layer(on); games_turbo_mark_layer(on); }
