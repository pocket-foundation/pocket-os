/* SPDX-License-Identifier: AGPL-3.0-only */
/* PICO-8 carts: which files are carts, and whether they run in the user's own PICO-8. FAKE-08 plays them inside
 * PocketOS. When pico8_64 and pico8.dat (the Raspberry Pi download of a bought PICO-8) lie in the bios folder, carts
 * start in that instead, as a program of its own like a PortMaster game (pocket-port-run, kind=pico8). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_ports.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_library.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int there(const char *name) {
    char dir[400], p[512];
    struct stat st;
    games_bios_dir(dir, sizeof(dir));
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    return stat(p, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 0;
}

int games_pico8_own(void) {
    static Uint32 at;
    static int own = -1;
    Uint32 now = SDL_GetTicks();
    if (own < 0 || now - at > 1000) { own = there("pico8_64") && there("pico8.dat"); at = now; }
    return own;
}

int games_own_program(int con) {
    if (con < 0) return 0;
    const game_console_t *c = games_lib_console(con);
    return c->launch == GAME_LAUNCH_PORT || (!strcmp(c->folder, "pico8") && games_pico8_own());
}

/* A cart saved as a picture is 160 x 205; any other PNG in the folder is only a picture. */
int games_pico8_cart(const char *path) {
    unsigned char b[24];
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(b, 1, sizeof(b), f) : 0;
    if (f) fclose(f);
    return n == sizeof(b) && !memcmp(b, "\x89PNG\r\n\x1a\n", 8) && !memcmp(b + 16, "\0\0\0\xA0\0\0\0\xCD", 8);
}
