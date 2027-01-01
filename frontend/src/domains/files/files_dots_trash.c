/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The trash of a card in the new look: what is in it and, for the chosen one, a dot for each day it still waits (files_dots.h). */
#include "domains/files/files_dots.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>

static void days_word(int d, char *o, size_t c) {
    if (d < 0) o[0] = '\0';   /* the clock is not set: nothing goes on its word */
    else if (d == 0) snprintf(o, c, "Goes next");
    else snprintf(o, c, "%d day%s left", d, d == 1 ? "" : "s");
}

static void side(const dk_t *k, const trash_item_t *it) {
    const theme_t *th = k->th;
    int d = trash_days_left(it->when), few = d >= 0 && d < 7;
    char s[MAX_P + 8], where[MAX_P];
    dk_tile(k, FD_TOP2);
    if (d >= 0) {
        snprintf(s, sizeof(s), "%d", d);
        dots_text(k->r, s, 664, 104, 9, th->text, DOTS_LEFT);
        int x = 664 + dots_text_w(s, 9) + 14, px = ui_px(23);
        font_draw_ellipsis(k->f, k->r, d == 1 ? "day left" : "days left", x, kb_ty(170, px), 1002 - x, px, FONT_SEMIBOLD, th->text);
        dots_field(k->r, 660, 218, 10, 3, d > TRASH_DAYS ? TRASH_DAYS : d, 34.4f, 0.74f, few ? th->danger : th->text, th->track);
        dk_text(k, "Then it is gone for good", 668, 346, 330, 19, 2, FONT_MEDIUM, th->muted);
    } else {
        dk_art(k, "trash", 832, 210, 7);
        dk_text(k, "It waits here until the date is known", 668, 340, 330, 19, 3, FONT_MEDIUM, th->muted);
    }
    dk_tile(k, FD_LOW2);
    int y = 462 + dk_title(k, it->name, 668, 462, 330, 35, 24, 3, th->text) + 10;
    fs_card_path(where, sizeof(where), it->orig);
    snprintf(s, sizeof(s), "From %s", where);
    dk_text(k, s, 668, y, 330, 19, (690 - y) / ui_px(26) < 1 ? 1 : (690 - y) / ui_px(26), FONT_MEDIUM, th->muted);
}

void fs_dots_trash(app_ctx_t *ctx, const dk_t *k) {
    (void)ctx;
    int n = fs_trash_n(), sel = fs_trash_sel(), open = fs_trash_sheet();
    if (n == 0) dk_empty(k, FD_FULL, "trash", "The trash is empty", "Files and photos you delete stay here for 30 days before they are gone for good.");
    else {
        static int first;
        char when[40], left[32], note[40];
        int h = FD_ROW2, vis = ui_rows_fit(614, h, 4);
        if (open) kb_focus_suppress(1);
        snprintf(note, sizeof(note), "%s, %d item%s", fs_trash_card_open() ? "SD2" : "SD1", n, n == 1 ? "" : "s");
        dk_head(k, "Trash", note);
        ui_scroll_follow(&first, sel, vis, n);
        for (int d = first; d < n && d < first + vis; ++d) {
            const trash_item_t *it = fs_trash_item(d);
            fs_trash_when(it->when, when, sizeof(when));
            days_word(trash_days_left(it->when), left, sizeof(left));
            dk_row(k, (SDL_Rect){FD_X, 84 + (d - first) * (h + 4), FD_W, h},
                   &(dk_row_t){.label = it->name, .sub = when, .value = left, .pic = fs_dots_pic(fs_classify(it->name, it->is_dir))}, d == sel, d == n - 1);
        }
        side(k, fs_trash_item(sel));
        if (open) kb_focus_suppress(0);
    }
    if (!open) return;
    char t[FS_NAME + 48], sub[MAX_P + 32];
    int all, sure;
    fs_trash_words(t, sizeof(t), sub, sizeof(sub), &all);
    sure = fs_trash_asks();
    if (all && !sure) snprintf(t, sizeof(t), "All %d of them", n);
    dk_ask(k, t, sub, sure ? "Cancel" : all ? "Put back all" : "Put back", all ? "Empty trash" : sure ? "Delete" : "Delete for good", fs_trash_ksel(), 1);
}
