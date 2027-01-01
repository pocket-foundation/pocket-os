/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* What the Files list shows, without how it looks: card space, crumb and
 * banner words, the first row on screen, the empty folder. Both interfaces
 * draw from here (files_view.c Modern UI, files_view_c.c Console UI). */
#include "domains/files/files_priv.h"
#include "core/empty_state.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <unistd.h>

const fs_card_t *fs_cards(int *n) {
    static fs_card_t card[2] = {{.name = "SD1", .role = "Primary card"}, {.name = "SD2", .role = "Media card"}};
    static Uint32 last;
    static int primed;
    Uint32 now = SDL_GetTicks();
    *n = 1 + fs_sd2_present();   /* no sd2 row without a card */
    if (primed && now - last <= 2000) return card;   /* access + statvfs at most every 2 s */
    primed = 1; last = now;
    char sd1[MAX_P];
    fs_sd1_root(sd1, sizeof(sd1));
    const char *paths[2] = {sd1, fs_sd2_root()};
    for (int i = 0; i < 2; ++i) {
        fs_card_t *c = &card[i];
        struct statvfs sv;
        c->have = access(paths[i], R_OK) == 0;
        c->pct = c->low = 0;
        c->avail = c->total = 0;
        if (c->have && statvfs(paths[i], &sv) == 0 && sv.f_blocks > 0) {
            double total = (double)sv.f_blocks * (double)sv.f_frsize / 1e9, avail = (double)sv.f_bavail * (double)sv.f_frsize / 1e9;
            int free_pct = (int)((sv.f_bavail * 100) / sv.f_blocks);
            c->avail = avail; c->total = total;
            c->pct = 100 - free_pct;
            c->low = free_pct < 10;
            snprintf(c->space, sizeof(c->space), "%.1f GB free of %.0f GB", avail, total);
        } else snprintf(c->space, sizeof(c->space), "%s", c->have ? "Inserted" : i ? "Not inserted" : "Unavailable");
    }
    return card;
}

void fs_drive_label(char *out, size_t cap) {
    if (fs_remote) str_copy(out, cap, fs_drive_name); else kb_copy(out, cap, fs_drive_name);
}

const char *fs_crumb_path(void) {
    size_t n = strlen(fs_drive_root);
    return strncmp(fs_cwd, fs_drive_root, n) == 0 ? fs_cwd + n : fs_cwd;
}

void fs_count_label(char *out, size_t cap) {
    snprintf(out, cap, fs_truncated ? "First %d items" : "%d items", fs_count - fs_has_parent());
}

int fs_marking(void) { return fs_select_mode || fs_sel_count() > 0; }

int fs_banner(char *out, size_t cap, const char **right) {
    *right = NULL;
    if (fs_marking()) {
        snprintf(out, cap, "%d of %d selected", fs_sel_count(), fs_count - fs_has_parent());
        *right = fs_all_selected() ? "File ops \xC2\xB7 select none" : "File ops \xC2\xB7 select all";
        return 1;
    }
    if (fs_clip_mode == CLIP_NONE) return 0;
    const char *op = fs_clip_mode == CLIP_COPY ? "Copy" : "Move";
    if (fs_clip_n == 1) snprintf(out, cap, "Holding %s \xC2\xB7 %s \xC2\xB7 open file ops to paste", op, fs_clip_names[0]);
    else snprintf(out, cap, "Holding %s \xC2\xB7 %d items \xC2\xB7 open file ops to paste", op, fs_clip_n);
    return 1;
}

int fs_first_row(int visible) {
    static int first;
    static char dir[MAX_P];
    if (strcmp(dir, fs_cwd) != 0) { str_copy(dir, sizeof(dir), fs_cwd); first = 0; }
    ui_scroll_follow(&first, fs_sel, visible, fs_count);
    return first;
}

void fs_empty_render(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w) {
    if (fs_remote) { fs_rnet_render_empty(ctx, r, y); return; }
    int ok = access(fs_cwd, R_OK) == 0;
    empty_state_t es = {ok ? PH_FOLDER : PH_HARD_DRIVE,
        ok ? "This folder is empty" : "Can't open this storage",
        ok ? "Copy files here from a computer, or go back." : "The card may be missing, unreadable,\nor formatted with an unsupported filesystem.",
        NULL, fs_at_top() ? "[B] Back" : "[B] Up"};
    empty_state_render(r, app_font(ctx), app_theme(ctx), x, y, w, KB_CONTENT_H - y - 8, &es);
}
