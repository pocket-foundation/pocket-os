/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Deleted photos: moving one to the trash of its card (core/trash.h, shared with Files), and the trash as a wall of its
 * own (ph_trash): the pictures in both cards' trash, newest first, with put back, delete for good and empty. Other
 * deleted files are left to Files. Nothing goes for good without a question; after 30 days it goes by itself. */
#include "domains/photos/photos_dots.h"
#include "core/fsx.h"
#include "core/kb.h"
#include "core/kb_form.h"
#include "core/open_request.h"
#include "core/trash.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int ph_trash, pht_n, pht_ask;
static trash_item_t *g_v[2];
static int           g_n[2], g_yes;

static int is_photo(const trash_item_t *it) { return !it->is_dir && open_is_photo(it->name); }

static void load(void) {
    pht_n = 0;
    for (int c = 0; c < 2; ++c) {
        free(g_v[c]);
        g_n[c] = trash_load(trash_card(c), &g_v[c]);
        for (int i = 0; i < g_n[c]; ++i) pht_n += is_photo(&g_v[c][i]);
    }
}
static void unload(void) { for (int c = 0; c < 2; ++c) { free(g_v[c]); g_v[c] = NULL; g_n[c] = 0; } }

void pht_count(void) { load(); if (!ph_trash) unload(); }

static trash_item_t *item(int idx, int *card) {
    if (idx < 0 || idx >= ph_count) return NULL;
    int c = ph_entries[idx].tr_card, i = ph_entries[idx].tr;
    *card = c;
    return i < g_n[c] ? &g_v[c][i] : NULL;
}

int pht_path(int idx, char *out, size_t cap) {
    int c;
    const trash_item_t *it = item(idx, &c);
    if (!it) return -1;
    char d[TRASH_PATH];
    trash_dir(trash_card(c), d, sizeof(d));
    int n = snprintf(out, cap, "%s/%s/%s", d, it->id, it->name);
    return n > 0 && (size_t)n < cap ? 0 : -1;
}

int pht_days(int idx) { int c; const trash_item_t *it = item(idx, &c); return it ? trash_days_left(it->when) : -1; }

static int newest(const void *pa, const void *pb) {
    const ph_entry_t *a = pa, *b = pb;
    if (a->mtime != b->mtime) return a->mtime < b->mtime ? 1 : -1;
    return b->tr - a->tr;
}

/* The wall's entries (called by the folder listing while ph_trash is on). */
void pht_list(void) {
    load();
    for (int c = 0; c < 2; ++c)
        for (int i = g_n[c] - 1; i >= 0; --i) {
            if (!is_photo(&g_v[c][i])) continue;
            if (ph_count >= PH_MAX_ENTRIES) { ph_truncated = 1; break; }
            ph_entry_t *e = &ph_entries[ph_count];
            memset(e, 0, sizeof(*e));
            str_copy(e->name, sizeof(e->name), g_v[c][i].name);
            e->tr = i; e->tr_card = c;
            ++ph_count;
            char p[PH_MAX_P]; struct stat st;
            if (pht_path(ph_count - 1, p, sizeof(p)) == 0 && stat(p, &st) == 0) e->size = st.st_size;
            e->mtime = g_v[c][i].when;   /* the day it was deleted: the order, and what the line above shows */
        }
    qsort(ph_entries, (size_t)ph_count, sizeof(ph_entry_t), newest);
}

void pht_close(void) { ph_trash = 0; pht_ask = 0; unload(); }

int pht_can_delete(int idx) { return !ph_remote && !ph_trash && idx >= 0 && idx < ph_count && !ph_entries[idx].is_dir; }

/* The photo goes to the trash of its card; one press, it can be put back. */
int pht_delete(app_ctx_t *ctx, int idx) {
    char p[PH_MAX_P];
    if (!pht_can_delete(idx) || ph_entry_path(idx, p, sizeof(p)) != 0) return -1;
    char *sl = strrchr(p, '/');
    if (!sl) return -1;
    *sl = '\0';
    for (int c = 0; c < 2; ++c) {
        if (!trash_usable(trash_card(c), p, sl + 1)) continue;
        if (trash_move(trash_card(c), p, sl + 1) != 0) break;
        trash_sync(trash_card(c));
        shell_toast(ctx, "Moved to trash", 0);
        pht_count();
        ph_reload();
        return 0;
    }
    shell_toast(ctx, "Couldn't move it to the trash", 1);
    return -1;
}

static void forget(int c, int i) {
    memmove(&g_v[c][i], &g_v[c][i + 1], (size_t)(g_n[c] - i - 1) * sizeof(trash_item_t));
    g_n[c]--;
}

int pht_put_back(app_ctx_t *ctx, int idx) {
    int c;
    trash_item_t *it = item(idx, &c);
    char as[TRASH_NAME], m[TRASH_NAME + 32];
    if (!it) return -1;
    if (trash_restore(trash_card(c), it, as, sizeof(as)) != 0) { shell_toast(ctx, "Couldn't put it back", 1); return -1; }
    const char *leaf = strrchr(it->orig, '/');
    if (strcmp(as, it->name)) snprintf(m, sizeof(m), "Put back as %s", as);
    else snprintf(m, sizeof(m), "Put back in %.200s", leaf && leaf[1] ? leaf + 1 : "its folder");
    forget(c, (int)(it - g_v[c]));
    trash_save(trash_card(c), g_v[c], g_n[c]);
    shell_toast(ctx, m, 0);
    ph_reload();
    return 0;
}

/* Every photo in the trash: back, or for good. */
static void all(app_ctx_t *ctx, int good) {
    int done = 0, bad = 0;
    char as[TRASH_NAME], m[64];
    for (int c = 0; c < 2; ++c) {
        int before = done;
        for (int i = g_n[c] - 1; i >= 0; --i) {
            if (!is_photo(&g_v[c][i])) continue;
            int rc = good ? trash_drop(trash_card(c), &g_v[c][i]) : trash_restore(trash_card(c), &g_v[c][i], as, sizeof(as));
            if (rc != 0) { ++bad; continue; }
            forget(c, i);
            ++done;
        }
        if (done > before) trash_save(trash_card(c), g_v[c], g_n[c]);
    }
    if (good) trash_purge();
    if (bad) snprintf(m, sizeof(m), "%d photo%s couldn't be %s", bad, bad == 1 ? "" : "s", good ? "deleted" : "put back");
    else snprintf(m, sizeof(m), "%s %d photo%s", good ? "Deleted" : "Put back", done, done == 1 ? "" : "s");
    shell_toast(ctx, m, bad > 0);
    ph_reload();
}

static int one_for_good(app_ctx_t *ctx, int idx) {
    int c;
    trash_item_t *it = item(idx, &c);
    if (!it || trash_drop(trash_card(c), it) != 0) { shell_toast(ctx, "Couldn't delete it", 1); return -1; }
    forget(c, (int)(it - g_v[c]));
    trash_save(trash_card(c), g_v[c], g_n[c]);
    trash_purge();
    shell_toast(ctx, "Deleted", 0);
    ph_reload();
    return 0;
}

/* The trash's Y sheet: this photo (put back, delete for good) and, on the wall, all photos (the same two).
 * *open is the sheet's flag, *sel its key. Returns 1 when photo `idx` left the trash. */
int pht_sheet_action(app_ctx_t *ctx, input_action_t act, int idx, int nk, int *open, int *sel) {
    if (pht_ask) {
        if (act == ACT_BACK || (act == ACT_CONFIRM && !g_yes)) { pht_ask = 0; return 0; }
        if (act == ACT_LEFT) g_yes = 0;
        else if (act == ACT_RIGHT) g_yes = 1;
        else if (act == ACT_CONFIRM) {
            int one = pht_ask == 1;
            pht_ask = 0; *open = 0;
            if (one) return one_for_good(ctx, idx) == 0;
            all(ctx, 1);
        }
        return 0;
    }
    if (act == ACT_BACK || act == ACT_SEC) { *open = 0; return 0; }
    if (act != ACT_CONFIRM) { *sel = ph_sheet_move(*sel, act, nk); return 0; }
    if (*sel & 1) { pht_ask = *sel == 1 ? 1 : 2; g_yes = 0; return 0; }
    *open = 0;
    if (*sel == 0) return pht_put_back(ctx, idx) == 0;
    all(ctx, 0);
    return 0;
}

void pht_sheet(app_ctx_t *ctx, SDL_Renderer *r, int idx, int nk, int sel, int foot) {
    const ph_key_t k[4] = {{"Put back", KEY_PRI, 0}, {"Delete for good", KEY_DNG, 0}, {"Put all back", KEY_ALPHA, 0}, {"Empty trash", KEY_DNG, 0}};
    char n[32];
    snprintf(n, sizeof(n), "All %d photos", pht_n);
    const char *const sec[3] = {"This photo", n, NULL};
    if (ui_dots()) phd_trash_menu(ctx, r, idx, nk, sel, foot);
    else ph_sheet_draw(ctx, r, "Trash", idx >= 0 && idx < ph_count ? ph_entries[idx].name : NULL, sec, k, nk, sel, NULL, foot);
    if (!pht_ask) return;
    char body[160];
    if (pht_ask == 2) snprintf(body, sizeof(body), "%d photo%s deleted for good. This can't be undone.", pht_n, pht_n == 1 ? " is" : "s are");
    else snprintf(body, sizeof(body), "This can't be undone.");
    int w = ui_console() ? 640 : 560, h = ui_console() ? ui_m()->key_h + 232 : 230;
    kb_confirm(r, app_font(ctx), app_theme(ctx), (SDL_Rect){ui_centre_x(w), ui_centre_y(h), w, h},
               pht_ask == 2 ? "Empty the trash?" : "Delete this photo for good?", body, pht_ask == 2 ? "Empty trash" : "Delete", g_yes);
}
