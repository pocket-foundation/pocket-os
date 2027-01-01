/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Photos: folder-based gallery over <SD1>/photos (plus the RetroArch
 * screenshots folder at the root), a full-screen viewer and a slideshow.
 * Only the open folder is listed (one readdir + stat per entry); thumbnails
 * are made for visible cells only, and a folder in view is read once for its
 * album tile (photos_pump.c). */
#include "domains/photos/photos_screen.h"
#include "domains/photos/photos_priv.h"
#include "core/open_request.h"
#include "core/trash.h"
#include "core/wallpaper.h"
#include "core/remote_pics.h"
#include "core/fsx.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "folder_scan.h"

ph_entry_t ph_entries[PH_MAX_ENTRIES];
int  ph_count, ph_sel, ph_top_row, ph_sort_date, ph_slide_s = 5, ph_sheet, ph_sheet_sel;
char ph_cwd[PH_MAX_P];
unsigned ph_gen = 1;
int ph_remote, ph_truncated;

static struct { char path[PH_MAX_P]; int sel, top; } g_stack[PH_DEPTH + 1];   /* + the trash, opened from any depth */
static int  g_depth;        /* folders entered below the browse root */
static int  g_foreign;      /* browse root is a Files folder, not the photos root */
int ph_from_files;
int  ph_pick;
static int  g_inited;

static void files_root(char *o, size_t c) {
    const char *e = getenv("POCKET_FILES_ROOT");
    snprintf(o, c, "%s", (e && e[0]) ? e : "/mnt/SD1");
}
void ph_root_dir(char *o, size_t c) {
    const char *e = getenv("POCKET_PHOTOS_ROOT");
    if (e && e[0]) { snprintf(o, c, "%s", e); return; }
    char fr[PH_MAX_P]; files_root(fr, sizeof(fr));
    snprintf(o, c, "%.1000s/photos", fr);
}
static void shots_dir(char *o, size_t c) { char fr[PH_MAX_P]; files_root(fr, sizeof(fr)); snprintf(o, c, "%.1000s/screenshots", fr); }
int ph_at_root(void) { return g_depth == 0 && !g_foreign; }

const char *ph_folder_label(void) {
    if (ph_remote) return rp_label();
    if (ph_trash) return "Trash";
    if (ph_at_root()) return "Photos";
    const char *sl = strrchr(ph_cwd, '/');
    return (sl && sl[1]) ? sl + 1 : ph_cwd;
}

int ph_entry_path(int idx, char *out, size_t cap) {
    if (idx < 0 || idx >= ph_count) return -1;
    if (ph_remote) return rp_path(idx, out, cap);   /* only once its copy is on the card */
    if (ph_trash) return pht_path(idx, out, cap);
    if (ph_entries[idx].special) { shots_dir(out, cap); return 0; }
    int n = snprintf(out, cap, "%s/%s", ph_cwd, ph_entries[idx].name);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

int ph_photo_count(void) { int n = 0; for (int i = 0; i < ph_count; ++i) n += !ph_entries[i].is_dir; return n; }
int ph_next_photo(int idx, int dir) {
    for (int i = idx + dir; i >= 0 && i < ph_count; i += dir) if (!ph_entries[i].is_dir) return i;
    return -1;
}

static int cmp(const void *pa, const void *pb) {
    const ph_entry_t *a = pa, *b = pb;
    if (a->special != b->special) return b->special - a->special;
    if (a->is_dir != b->is_dir) return b->is_dir - a->is_dir;
    if (ph_sort_date && a->mtime != b->mtime) return a->mtime < b->mtime ? 1 : -1;   /* newest first */
    return folder_name_cmp(a->name, b->name);
}

static void clamp_view(void) {
    if (ph_sel >= ph_count) ph_sel = ph_count > 0 ? ph_count - 1 : 0;
    if (ph_sel < 0) ph_sel = 0;
    int row = ph_sel / ph_cols();
    if (row < ph_top_row) ph_top_row = row;
    if (row >= ph_top_row + ph_rows()) ph_top_row = row - ph_rows() + 1;
    if (ph_top_row < 0) ph_top_row = 0;
}

/* Lists ph_cwd; keeps the cursor on `keep` (a name) when given. */
static void load_dir(const char *keep) {
    ++ph_gen;
    ph_count = ph_truncated = 0;
    if (ph_trash) { pht_list(); clamp_view(); return; }
    char sd[PH_MAX_P], root[PH_MAX_P]; struct stat st;
    shots_dir(sd, sizeof(sd)); ph_root_dir(root, sizeof(root));
    if (ph_at_root() && strcmp(sd, root) != 0 && stat(sd, &st) == 0 && S_ISDIR(st.st_mode)) {
        ph_entry_t *e = &ph_entries[ph_count++];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "Screenshots");
        e->is_dir = e->special = 1;
    }
    DIR *d = opendir(ph_cwd);
    struct dirent *de;
    while (d && (de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char full[PH_MAX_P];
        if (snprintf(full, sizeof(full), "%s/%s", ph_cwd, de->d_name) >= (int)sizeof(full)) continue;
        if (stat(full, &st) != 0) continue;
        int dir = S_ISDIR(st.st_mode);
        if (!dir && !(S_ISREG(st.st_mode) && open_is_photo(de->d_name))) continue;
        if (ph_count >= PH_MAX_ENTRIES) { ph_truncated = 1; break; }   /* the grid says "first 512" */
        ph_entry_t *e = &ph_entries[ph_count++];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "%s", de->d_name);
        e->is_dir = dir; e->size = st.st_size; e->mtime = st.st_mtime;
    }
    if (d) closedir(d);
    qsort(ph_entries, (size_t)ph_count, sizeof(ph_entry_t), cmp);
    if (keep && keep[0])
        for (int i = 0; i < ph_count; ++i) if (!strcmp(ph_entries[i].name, keep)) { ph_sel = i; break; }
    clamp_view();
}

void ph_reload(void) { load_dir(NULL); }

static void reset_root(void) {
    pht_close();
    ph_root_dir(ph_cwd, sizeof(ph_cwd));
    g_depth = 0; g_foreign = 0; ph_sel = 0; ph_top_row = 0;
}

static void enter_dir(int idx) {
    char p[PH_MAX_P];
    if (g_depth >= PH_DEPTH || ph_entry_path(idx, p, sizeof(p)) != 0) return;
    snprintf(g_stack[g_depth].path, PH_MAX_P, "%s", ph_cwd);
    g_stack[g_depth].sel = ph_sel; g_stack[g_depth].top = ph_top_row;
    ++g_depth;
    snprintf(ph_cwd, sizeof(ph_cwd), "%s", p);
    ph_sel = 0; ph_top_row = 0;
    load_dir(NULL);
}

static void open_trash(void) {
    str_copy(g_stack[g_depth].path, PH_MAX_P, ph_cwd);
    g_stack[g_depth].sel = ph_sel; g_stack[g_depth].top = ph_top_row;
    ++g_depth;
    ph_trash = 1;
    ph_sel = ph_top_row = 0;
    load_dir(NULL);
}

static void leave_dir(void) {
    if (ph_trash) pht_close();
    --g_depth;
    snprintf(ph_cwd, sizeof(ph_cwd), "%s", g_stack[g_depth].path);
    ph_sel = g_stack[g_depth].sel; ph_top_row = g_stack[g_depth].top;
    load_dir(NULL);
}

/* Files hand-off: browse set = the file's folder, viewer on the file. */
static int open_file(app_ctx_t *ctx, const char *path) {
    const char *sl = strrchr(path, '/');
    if (!sl || !sl[1]) return 0;
    char dir[PH_MAX_P];
    size_t dl = (size_t)(sl - path);
    if (dl >= sizeof(dir)) return 0;
    memcpy(dir, path, dl); dir[dl] = '\0';
    if (!dl) snprintf(dir, sizeof(dir), "/");
    snprintf(ph_cwd, sizeof(ph_cwd), "%s", dir);
    g_depth = 0; g_foreign = 1; ph_sel = 0; ph_top_row = 0;
    load_dir(sl + 1);
    if (ph_sel >= ph_count || strcmp(ph_entries[ph_sel].name, sl + 1) != 0) return 0;
    phv_direct = 1;
    phv_enter(ctx, ph_sel, 0);
    return 1;
}

/* Files hand-off of a network folder: the viewer opens at once on its pictures,
 * in Files' order; each one shows "loading" until its copy arrives. */
static int open_remote(app_ctx_t *ctx, int start) {
    ++ph_gen;
    ph_remote = 1;
    ph_count = ph_truncated = 0;
    for (int i = 0; i < rp_count() && ph_count < PH_MAX_ENTRIES; ++i) {
        ph_entry_t *e = &ph_entries[ph_count++];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "%s", rp_name(i));
        e->size = (off_t)rp_size(i); e->mtime = (time_t)rp_mtime(i);
    }
    if (start >= ph_count) return 0;
    snprintf(ph_cwd, sizeof(ph_cwd), "%s", rp_label());
    g_depth = 0; g_foreign = 1; ph_sel = start; ph_top_row = 0;
    phv_direct = 1;
    phv_enter(ctx, start, 0);
    return 1;
}

/* The viewer of a network folder closed: its cache is gone, the grid is the photos root again. */
static void end_remote(void) {
    if (!ph_remote) return;
    ph_remote = 0;
    rp_close();
    reset_root();
    load_dir(NULL);
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)from;
    char path[PH_MAX_P], why[16] = "";
    if (phv_open) phv_leave(ctx);
    end_remote();
    phv_direct = 0;
    ph_sheet = 0;
    if (ph_trash) leave_dir();   /* opened again: the photos, not the trash */
    trash_check();
    pht_count();
    int start = 0, req = open_request_take(DOMAIN_PHOTOS, path, sizeof(path), why, sizeof(why));
    ph_pick = req && !strcmp(why, "wallpaper");   /* settings > lock wallpaper > choose a photo */
    ph_from_files = req && !why[0];   /* Files posts no title; recents and search do (they still count) */
    if (((req && rp_take(&start)) || (!req && rp_snapshot_begin() && rp_take(&start)))) {
        if (open_remote(ctx, start)) return;
        end_remote();
        shell_toast(ctx, "Can't show this photo", 1);
        return;
    }
    if (req && path[0]) {
        if (open_file(ctx, path)) return;
        shell_toast(ctx, "Can't show this photo", 1);
        reset_root();
        load_dir(NULL);
        return;
    }
    if (!g_inited || g_foreign || ph_pick) { reset_root(); g_inited = 1; }
    char keep[256] = "";
    if (ph_sel < ph_count) snprintf(keep, sizeof(keep), "%s", ph_entries[ph_sel].name);
    load_dir(keep);   /* cheap: picks up files copied since the last visit */
}

static void start_slideshow(app_ctx_t *ctx) {
    int i = (ph_sel < ph_count && !ph_entries[ph_sel].is_dir) ? ph_sel : ph_next_photo(-1, 1);
    if (i < 0) { shell_toast(ctx, "No photos in this folder", 1); return; }
    phv_enter(ctx, i, 1);
}

/* Options: sort by name / date, then (not while choosing a wallpaper)
 * start slideshow / interval, move to trash / open it (drawn by photos_sheet.c). */
static void sheet_action(app_ctx_t *ctx, input_action_t act) {
    if (ph_trash) { pht_sheet_action(ctx, act, ph_sel, 4, &ph_sheet, &ph_sheet_sel); return; }
    if (act == ACT_BACK || act == ACT_SEC) { ph_sheet = 0; return; }
    if (act != ACT_CONFIRM) ph_sheet_sel = ph_sheet_move(ph_sheet_sel, act, ph_wall_keys());
    else {
        if (ph_sheet_sel < 2) {
            char keep[256] = "";
            if (ph_sel < ph_count) snprintf(keep, sizeof(keep), "%s", ph_entries[ph_sel].name);
            ph_sort_date = ph_sheet_sel;
            load_dir(keep);
            ph_sheet = 0;
            shell_toast(ctx, ph_sort_date ? "Sorted by date" : "Sorted by name", 0);
        } else if (ph_sheet_sel == 2) { ph_sheet = 0; start_slideshow(ctx); }
        else if (ph_sheet_sel == 3) ph_slide_next_interval();
        else if (ph_sheet_sel == 5) { ph_sheet = 0; open_trash(); }
        else if (!pht_can_delete(ph_sel)) shell_toast(ctx, "Albums are deleted in Files", 1);
        else { ph_sheet = 0; pht_delete(ctx, ph_sel); }
    }
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    if (phv_open) { phv_action(ctx, act); if (!phv_open) end_remote(); return; }
    if (ph_sheet) { sheet_action(ctx, act); return; }
    if (act == ACT_BACK) {
        if (g_depth > 0) leave_dir();
        else if (shell_has_return(ctx)) shell_back(ctx);
        else shell_goto(ctx, DOMAIN_HOME);
        return;
    }
    if (act == ACT_SEC && ph_count > 0) { ph_sheet = 1; ph_sheet_sel = !ph_trash && ph_sort_date ? 1 : 0; return; }
    if (act == ACT_SEC && !ph_trash && !ph_pick && pht_n > 0) { open_trash(); return; }   /* the last photo was deleted */
    if (ph_count == 0) {   /* nothing to sort or show: no options either */
        if (act == ACT_CONFIRM && ph_at_root() && !ph_pick) shell_push(ctx, DOMAIN_FILES);
        return;
    }
    int n = ph_count;
    switch (act) {
    case ACT_LEFT:  if (ph_sel > 0) ph_sel--; break;
    case ACT_RIGHT: if (ph_sel < n - 1) ph_sel++; break;
    case ACT_UP:    if (ph_sel >= ph_cols()) ph_sel -= ph_cols(); break;
    case ACT_DOWN:
        if (ph_sel + ph_cols() < n) ph_sel += ph_cols();
        else if (ph_sel / ph_cols() < (n - 1) / ph_cols()) ph_sel = n - 1;
        break;
    case ACT_L2:    ph_sel -= ph_cols() * ph_rows(); if (ph_sel < 0) ph_sel = 0; break;
    case ACT_R2:    ph_sel += ph_cols() * ph_rows(); if (ph_sel >= n) ph_sel = n - 1; break;
    case ACT_CTX:   if (ph_trash) pht_put_back(ctx, ph_sel); else if (!ph_pick) start_slideshow(ctx); break;
    case ACT_CONFIRM:
        if (ph_entries[ph_sel].is_dir) enter_dir(ph_sel);
        else if (ph_pick) { char p[PH_MAX_P]; if (ph_entry_path(ph_sel, p, sizeof(p)) == 0) wall_edit_request(WALL_CUSTOM, p, 1); }
        else phv_enter(ctx, ph_sel, 0);
        break;
    default: break;
    }
    clamp_view();
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (phv_open) phv_tick(ctx);
    ph_pump(r);
    if (phv_open) phv_render(ctx, r);
    else ph_grid_render(ctx, r);
}

/* B: "up" inside a folder, else "back" when a screen opened Photos, else "home". */
static const char *hint_text(const app_ctx_t *ctx) {
    if (phv_open) return NULL;
    if (ph_sheet && !pht_ask) return ui_dots() ? "[A] Choose   [B] Close" : "[Arrows] Move   [A] Choose   [B] Close";
    static char h[96];
    if (ph_trash) return pht_ask ? "[Left/Right] Choose   [A] OK   [B] Cancel" : ph_count ? "[A] View   [X] Put back   [Y] Options   [B] Back" : "[B] Back";
    const char *b = g_depth ? "[B] Up" : shell_has_return(ctx) ? "[B] Back" : "[B] Home";
    const char *keys = ph_count == 0 ? (ph_pick ? "" : ph_at_root() ? (pht_n ? "[A] Open Files   [Y] Trash   " : "[A] Open Files   ") : pht_n ? "[Y] Trash   " : "")
                     : ph_pick && !ph_entries[ph_sel].is_dir ? "[A] Choose   [Y] Options   "
                     : ph_entries[ph_sel].is_dir ? "[A] Open   [Y] Options   "
                     : "[A] View   [X] Slideshow   [Y] Options   ";
    snprintf(h, sizeof(h), "%s%s", keys, b);
    return h;
}

static const char *hint_meta(const app_ctx_t *ctx) {
    (void)ctx; static char m[32];
    if (phv_open || ph_count <= 0) return NULL;
    if (ph_truncated) snprintf(m, sizeof(m), ui_dots() ? "%d of %d, first %d" : "%d / %d \xC2\xB7 first %d", ph_sel + 1, ph_count, PH_MAX_ENTRIES);   /* a longer folder */
    else snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", ph_sel + 1, ph_count);
    return m;
}

static const char *breadcrumb(const app_ctx_t *ctx) {
    (void)ctx; static char bc[300];
    if (ph_at_root()) return ph_pick ? "Choose a photo" : "Photos";
    snprintf(bc, sizeof(bc), "%s / %.255s", ph_pick ? "Choose a photo" : "Photos", ph_folder_label());
    return bc;
}

static int modal_open(const app_ctx_t *ctx) { (void)ctx; return ph_sheet != 0 || (phv_open && phv_sheet); }

/* Back to a Photos lower in the stack (e.g. after the wallpaper picker on top): never stay in pick mode. */
static void on_return(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx; (void)from;
    if (ph_pick) { ph_pick = 0; ph_sheet = 0; reset_root(); load_dir(NULL); }
}

static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_PHOTOS, .name = "Photos", .on_enter = on_enter, .on_return = on_return,
    .on_action = on_action, .render = render, .hint_text = hint_text,
    .breadcrumb = breadcrumb, .modal_open = modal_open, .hint_meta = hint_meta, .bare = bare,
};

const screen_vtable_t *photos_screen_vtable(void) { return &g_vtable; }
int  photos_slideshow_running(void) { return phv_open && phv_slide; }
void photos_shutdown(void) { phv_shutdown(); ph_pump_shutdown(); rp_close(); }
