/* SPDX-License-Identifier: AGPL-3.0-only */
/* App pictures (app_icon.h): one picture per name (core/pic_file.h). */
#include "core/app_icon.h"
#include "core/pic_file.h"

#include <stdio.h>
#include <string.h>

#define SLOTS 12

static struct { char name[24]; pic_t pic; } g_slot[SLOTS];

int app_icon_draw(SDL_Renderer *r, const char *name, SDL_Rect box) {
    if (!name || !name[0]) return 0;
    for (int i = 0; i < SLOTS; ++i) {
        if (!g_slot[i].name[0]) snprintf(g_slot[i].name, sizeof(g_slot[i].name), "%s", name);
        if (strncmp(g_slot[i].name, name, sizeof(g_slot[i].name) - 1) == 0) return pic_draw(r, &g_slot[i].pic, "app-icons", name, box);
    }
    return 0;
}

void app_icon_shutdown(void) {
    for (int i = 0; i < SLOTS; ++i) { pic_free(&g_slot[i].pic); g_slot[i].name[0] = '\0'; }
}
