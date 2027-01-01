/* SPDX-License-Identifier: AGPL-3.0-only */
/* The Ko-fi address of PocketOS as a QR code, for the about page (settings_sys.h). The code is a fixed picture of 25 x 25
 * squares (made with segno from KOFI_URL, level M; scripts/test-about.sh reads it back), so nothing makes one here. */
#include "domains/settings/settings_sys.h"
#include "core/draw.h"
#include "core/ui.h"

#define N 25
static const unsigned ROWS[N] = {   /* bit 0 = the left square */
    0x01FCCF7Fu, 0x01051841u, 0x0174CC5Du, 0x01757B5Du, 0x0175BD5Du, 0x01052341u, 0x01FD557Fu, 0x00000B00u, 0x013E97D1u,
    0x00B1C38Bu, 0x007CF45Fu, 0x00D5532Eu, 0x01EC15F5u, 0x0091D333u, 0x007DFC50u, 0x00D810ACu, 0x007F96D3u, 0x00110F00u,
    0x0015097Fu, 0x01F1D641u, 0x007F1B5Du, 0x01CEAC5Du, 0x00A6BC5Du, 0x00F8D041u, 0x01C09D7Fu,
};

int kofi_qr_size(int px) { return px * (N + 8); }   /* four squares of quiet edge all round, or phones do not see it */

void kofi_qr(SDL_Renderer *r, int x, int y, int px) {
    draw_rrect(r, x, y, kofi_qr_size(px), kofi_qr_size(px), px * 2,
               ui_dots() ? (SDL_Color){0xF0, 0xE8, 0xD9, 255} : (SDL_Color){242, 242, 238, 255});   /* squares, never dots: a reader could not read those */
    SDL_SetRenderDrawColor(r, 18, 18, 22, 255);
    for (int j = 0; j < N; ++j)
        for (int i = 0, n; i < N; i += n) {   /* one bar per run of squares */
            for (n = 1; i + n < N && (ROWS[j] >> (i + n) & 1u) == (ROWS[j] >> i & 1u); ++n) {}
            if (ROWS[j] >> i & 1u) SDL_RenderFillRect(r, &(SDL_Rect){x + (4 + i) * px, y + (4 + j) * px, n * px, px});
        }
}
