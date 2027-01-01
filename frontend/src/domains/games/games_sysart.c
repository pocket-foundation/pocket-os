/* SPDX-License-Identifier: AGPL-3.0-only */
/* System icons (games_sysart.h): one picture per shelf tab (core/pic_file.h). */
#include "domains/games/games_sysart.h"
#include "domains/games/games_library.h"
#include "domains/games/games_wall.h"
#include "core/pic_file.h"

#define SLOT_FAV GAMES_CON_COUNT
#define SLOT_TIME (GAMES_CON_COUNT + 1)
#define SLOT_SAVES (GAMES_CON_COUNT + 2)
#define SLOT_COVERS (GAMES_CON_COUNT + 3)
#define SLOT_PICK (GAMES_CON_COUNT + 4)
#define SLOT_REFRESH (GAMES_CON_COUNT + 5)
#define SLOTS    (GAMES_CON_COUNT + 6)

static pic_t g_pic[SLOTS];

int games_sysart_draw(SDL_Renderer *r, int tab_con, SDL_Rect box) {
    int s = tab_con == WALL_TAB_FAV ? SLOT_FAV : tab_con == WALL_TAB_TIME ? SLOT_TIME
          : tab_con == WALL_TAB_SAVES ? SLOT_SAVES : tab_con == WALL_TAB_COVERS ? SLOT_COVERS : tab_con == WALL_TAB_PICK ? SLOT_PICK
          : tab_con == WALL_TAB_REFRESH ? SLOT_REFRESH : tab_con;
    if (s < 0 || s >= SLOTS) return 0;
    const char *name = s == SLOT_FAV ? "favorites" : s == SLOT_TIME ? "playtime" : s == SLOT_SAVES ? "emulation"
                     : s == SLOT_COVERS ? "covers" : s == SLOT_PICK ? "whattoplay" : s == SLOT_REFRESH ? "refresh" : games_lib_console(s)->folder;
    return pic_draw(r, &g_pic[s], "system-icons", name, box);
}

void games_sysart_shutdown(void) { for (int i = 0; i < SLOTS; ++i) pic_free(&g_pic[i]); }
