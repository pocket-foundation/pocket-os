/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_direct.h"
#include "domains/games/game_overlay_screen.h"
#include "domains/games/games_ports.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_direct;

static void end_process(void) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_QUIT;
    SDL_PushEvent(&e);
}

int games_direct_start(app_ctx_t *ctx) {
    const char *core = getenv("POCKET_DIRECT_CORE");
    if (g_direct || !core || !core[0]) return 0;
    const char *content = getenv("POCKET_DIRECT_CONTENT");
    const char *title = getenv("POCKET_DIRECT_TITLE");
    char c[512], p[1024], t[128];
    snprintf(c, sizeof(c), "%s", core);
    snprintf(p, sizeof(p), "%s", content ? content : "");
    if (!title || !title[0]) {   /* "2048_libretro.so.aarch64" -> "2048" */
        const char *sl = strrchr(c, '/');
        snprintf(t, sizeof(t), "%.127s", sl ? sl + 1 : c);
        char *u = strstr(t, "_libretro");
        if (u) *u = '\0';
    } else {
        snprintf(t, sizeof(t), "%.127s", title);
    }
    unsetenv("POCKET_DIRECT_CORE"); unsetenv("POCKET_DIRECT_CONTENT"); unsetenv("POCKET_DIRECT_TITLE");
    g_direct = 1;
    int con = games_ports_con();
    if (con < 0 || game_overlay_play(ctx, con, c, p, t) != 0) {
        fprintf(stderr, "[PocketOS] direct: could not start core %s\n", c);
        end_process();
    }
    return 1;
}

int games_direct_on(void) { return g_direct; }

void games_direct_quit(void) {
    if (g_direct) end_process();
}
