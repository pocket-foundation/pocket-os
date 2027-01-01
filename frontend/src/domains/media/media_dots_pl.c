/* SPDX-License-Identifier: AGPL-3.0-only */
/* The playlist panels of the new Console UI over the library or Up next: the menu of a song or a playlist, "Add to" with
 * the playlists, and the question before something is deleted. What they do is in media_pl.c. */
#include "domains/media/media_dots.h"
#include "domains/media/media_pl.h"
#include "core/ui.h"

#include <stdio.h>

static const struct { const char *label, *pic; } ACT[] = {
    [PLA_ADD] = {"Add to playlist", "note"}, [PLA_LIKE] = {"Favorite", "heart"}, [PLA_MOVE] = {"Move", "swap"},
    [PLA_REMOVE] = {"Remove from playlist", "door"}, [PLA_PLAY] = {"Play", "play"}, [PLA_SHUFFLE] = {"Shuffle", "shuf"},
    [PLA_RENAME] = {"Rename", "text"}, [PLA_DELETE] = {"Delete playlist", "door"}, [PLA_NEXT] = {"Play next", "next"},
    [PLA_QUEUE] = {"Add to queue", "list"}, [PLA_RESCAN] = {"Rescan library", "back"},
};

static void pick_row(const dk_t *k, int i, SDL_Rect q, int foc, int last, void *u) {
    const pl_view_t *v = u;
    char val[32] = "";
    dk_row_t w = {.label = i ? media_playlist_name(i - 1) : "New playlist", .value = val, .pic = i ? "note" : ""};
    if (i) {
        int n = 0;
        media_playlist_tracks(i - 1, &n);
        if (media_playlist_has(i - 1, v->single)) snprintf(val, sizeof(val), "Added");
        else snprintf(val, sizeof(val), "%d %s", n, n == 1 ? "song" : "songs");
    }
    dk_row(k, q, &w, foc, last);
    if (!i) md_plus(k, q.x + 38, q.y + q.h / 2, 2.6f, kb_row_fg(k->th, foc));
}

void md_pl(app_ctx_t *ctx, SDL_Renderer *r, const pl_view_t *v) {
    dk_t k = md_kit(ctx, r);
    if (v->kind == PLS_CONFIRM) { dk_ask(&k, v->title, v->body, "Cancel", v->act, v->confirm - 1, 1); return; }
    if (v->kind == PLS_PICK) {
        kb_veil(r, k.th, 0, 0, SCREEN_W, DK_BOT);
        draw_rrect(r, 512, 6, 506, 692, 24, k.th->surface);
        dots_text(r, "Add to", 538, 28, 5, k.th->text, DOTS_LEFT);
        md_list(&k, (SDL_Rect){520, 92, 490, 600}, ui_px(66), v->n, v->sel, 0x760u, pick_row, (void *)v);
        return;
    }
    dk_row_t rows[12];
    int n = v->n < 12 ? v->n : 12;
    for (int i = 0; i < n; ++i) {
        int a = v->acts[i];
        rows[i] = (dk_row_t){.label = ACT[a].label, .pic = ACT[a].pic, .go = a == PLA_ADD || a == PLA_RENAME, .danger = a == PLA_DELETE};
        if (a == PLA_LIKE) rows[i].value = v->liked ? "On" : "Off";
    }
    dk_menu(&k, v->title, rows, n, v->sel);
}
