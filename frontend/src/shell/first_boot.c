/* SPDX-License-Identifier: AGPL-3.0-only */
/* Once-per-boot system checks (docs/system-maintenance.md), run from the shell's
 * frame hook, never from a timer:
 *   - first-boot setup wizard while <prefs dir>/setup-done is missing; an
 *     existing settings.conf means an existing user: the flag is written and the
 *     wizard skipped. The wizard replaces the clock prompt on that boot.
 *   - "updated to vX" / "update failed, kept vY" after an OTA restart.
 *   - the card's data partition could not be read (S06pocket-growroms leaves it
 *     alone and writes card-error): say so, and no setup, its answers would be lost.
 *   - low card space, a few seconds later so the toasts don't overlap.
 * Snapshot mode never writes the flag; POCKETOS_SETUP=1 forces the wizard there. */
#define _POSIX_C_SOURCE 200809L
#include "shell/shell_priv.h"
#include "shell/boot_handover.h"
#include "domains/settings/settings_screen.h"
#include "core/dev_mode.h"
#include "core/prefs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int    g_decided, g_setup, g_card, g_toasted, g_spaced;
static Uint32 g_space_at;

void shell_restart(app_ctx_t *ctx) { shell_power_request(ctx, SHELL_POWER_RESTART); }

static int setup_needed(void) {
    if (dev_snapshot_active()) {
        const char *e = getenv("POCKETOS_SETUP");
        return e && e[0] == '1';
    }
    char d[480], flag[512], conf[512];
    prefs_dir(d, sizeof(d));
    if (!d[0] || !strcmp(d, "/tmp")) return 0;   /* no card: nowhere to remember the answer */
    snprintf(flag, sizeof(flag), "%s/setup-done", d);
    snprintf(conf, sizeof(conf), "%s/settings.conf", d);
    if (access(flag, F_OK) == 0) return 0;
    if (access(conf, F_OK) == 0) {   /* set up before the wizard existed */
        FILE *fp = fopen(flag, "w");
        if (fp) { fputs("1\n", fp); fclose(fp); }
        return 0;
    }
    return 1;
}

static int card_unreadable(void) {
    const char *run = getenv("POCKET_RUN");
    char p[512];
    snprintf(p, sizeof(p), "%.480s/card-error", run && run[0] ? run : "/run/pocketos");
    return access(p, F_OK) == 0;
}

void first_boot_frame(app_ctx_t *ctx) {
    settings_sys_frame(ctx);
    if (!g_decided) {   /* first frame, before the clock prompt's grace can run out */
        g_decided = 1;
        g_card = card_unreadable();
        g_setup = !g_card && setup_needed();
        if (g_setup || g_card) clock_prompt_skip();
    }
    if (g_spaced || boot_handover_active() || shell_power_pending()) return;
    if (g_setup && ctx->current == DOMAIN_HOME && !ctx->quick_open) {
        g_setup = 0;
        shell_push(ctx, DOMAIN_SETTINGS);
        settings_open_setup(ctx);
    }
    if (g_card) {   /* once per start; the dialog stays until a key is chosen */
        g_card = 0;
        g_spaced = 1;
        pmenu_card(ctx);
        return;
    }
    if (!g_toasted) {
        g_toasted = 1;
        g_space_at = SDL_GetTicks() + (settings_sys_boot_result(ctx) ? 5000u : 1500u);
    }
    if (SDL_GetTicks() >= g_space_at) {
        g_spaced = 1;
        settings_sys_low_space(ctx);
    }
}
