/* SPDX-License-Identifier: AGPL-3.0-only */
/* The HUD over a running game: the volume / brightness bar and the toast, without the screen beneath (main_hud.c). */
#include "core/motion.h"
#include "shell/shell_priv.h"

int shell_hud_active(const app_ctx_t *ctx) {
    return osd_is_active(&ctx->osd) || toast_is_active(&ctx->toast);
}

void shell_render_hud(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    int show_osd = osd_is_active(&ctx->osd);
    if (show_osd) osd_render(&ctx->osd, r, ctx->font, th, toast_is_active(&ctx->toast));
    toast_render(&ctx->toast, r, ctx->font, th, show_osd, 0);
}

static Uint32 mix(Uint32 h, Uint32 v) { return (h ^ v) * 16777619u; }

Uint32 shell_hud_stamp(const app_ctx_t *ctx) {
    Uint32 h = 2166136261u, now = motion_now();
    if (osd_is_active(&ctx->osd)) h = mix(mix(mix(h, (Uint32)ctx->osd.kind), (Uint32)ctx->osd.value), (Uint32)ctx->osd.max_val + (ctx->osd.note ? 1000u : 0u));
    if (toast_is_active(&ctx->toast)) {
        const toast_state_t *t = &ctx->toast;
        h = mix(h, 0x100u + (Uint32)t->is_error);
        for (const char *p = t->msg; *p; ++p) h = mix(h, (unsigned char)*p);
        if (motion_level() < 2 && (now - t->start_ms < MO_POP || t->until_ms - now < MO_TOAST)) h = mix(h, now);   /* it moves */
    }
    return h;
}
