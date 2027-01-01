/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files: the file ops sheet (Y), opening a file (A) and the unsupported-file
 * sheet (F-27: "PocketOS can't open .xyz files" with info / move / delete
 * instead of nothing). Copy / move only hold names; "paste here" and delete
 * hand them to the transfer worker (files_xfer_ui.c). */
#include "domains/files/files_priv.h"
#include "domains/files/files_xfer.h"
#include "core/trash.h"
#include "domains/media/media_session.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/open_request.h"
#include "core/wallpaper.h"

static int g_ids[16], g_n;
int fs_unsup_sel;

static const f_entry_t *focused(void) { return fs_count > 0 ? &fs_entries[fs_sel] : NULL; }
static int on_parent(void) { const f_entry_t *e = focused(); return !e || !strcmp(e->name, ".."); }

/* "play" / "open" only where it does something: a song or video on the card,
 * a file on a server; "paste here" + "drop held items" while items are held. */
static void build(void) {
    static const int base[] = {OP_COPY, OP_MOVE, OP_RENAME, OP_NEWDIR, OP_SELALL, OP_INFO, OP_DELETE};
    static const int remote[] = {OP_COPY, OP_SELALL};   /* a server: read, copy to the card, upload */
    const f_entry_t *e = focused();
    g_n = 0;
    if (fs_sel_count() == 0 && e && (fs_remote ? !e->is_dir : (e->kind == KIND_AUDIO || e->kind == KIND_VIDEO)))
        g_ids[g_n++] = OP_PLAY;
    if (fs_remote) for (size_t i = 0; i < sizeof(remote) / sizeof(remote[0]); ++i) g_ids[g_n++] = remote[i];
    else for (size_t i = 0; i < sizeof(base) / sizeof(base[0]); ++i) g_ids[g_n++] = base[i];
    if (fs_clip_mode != CLIP_NONE) { g_ids[g_n++] = OP_PASTE; g_ids[g_n++] = OP_DROP; }
    if (!fs_remote && fs_sel_count() == 0 && fs_count > 0 && !fs_entries[fs_sel].is_dir && open_is_photo(fs_entries[fs_sel].name))
        g_ids[g_n++] = OP_WALL;   /* a picture on the card: crop it for the lock screen (shell/lock_wall.c) */
    xf_status_t s; xf_get(&s);
    if (s.state != XS_IDLE) g_ids[g_n++] = OP_XFER;
}
int fs_ops_count(void) { build(); return g_n; }
int fs_ops_id(int i) { return (i >= 0 && i < g_n) ? g_ids[i] : OP_PLAY; }

const char *fs_ops_label(int id) {
    static char xl[32];
    switch (id) {
    case OP_PLAY:   return fs_remote ? "Open" : "Play";
    case OP_COPY:   return "Copy";
    case OP_MOVE:   return "Move";
    case OP_RENAME: return "Rename";
    case OP_NEWDIR: return "New folder";
    case OP_SELALL: return fs_all_selected() ? "Select none" : "Select all";
    case OP_INFO:   return "Info";
    case OP_WALL:   return "Lock wallpaper";
    case OP_DELETE: return "Delete";
    case OP_PASTE:  return fs_remote ? "Upload here" : fs_clip_remote ? "Download here" : "Paste here";
    case OP_DROP:   return "Drop held items";
    default: {
        int p = fs_xfer_pct();
        if (p >= 0) snprintf(xl, sizeof(xl), "Transfer %d%%", p); else snprintf(xl, sizeof(xl), "Transfer");
        return xl;
    }
    }
}

int fs_ops_dim(int id) {
    int sc = fs_sel_count(), busy = xf_active();
    const f_entry_t *e = focused();
    switch (id) {
    case OP_PLAY:   return sc > 0 || !e || (fs_remote ? e->is_dir : (e->kind != KIND_AUDIO && e->kind != KIND_VIDEO));
    case OP_COPY:   return sc == 0 && on_parent();
    case OP_MOVE:   return (sc == 0 && on_parent()) || fs_sel_has_playing();
    case OP_RENAME: return sc > 1 || (sc == 0 && on_parent()) || fs_sel_has_playing();
    case OP_SELALL: return fs_count - fs_has_parent() <= 0;
    case OP_INFO:   return sc == 0 && on_parent();
    case OP_DELETE: return (sc == 0 && on_parent()) || fs_sel_has_playing() || busy;
    case OP_PASTE:  return busy || (fs_remote && (fs_clip_remote || fs_clip_mode != CLIP_COPY || fs_rnet_at_shares()));
    default:        return 0;
    }
}

static void clip_drop(void) { fs_clip_mode = CLIP_NONE; free(fs_clip_names); fs_clip_names = NULL; fs_clip_n = 0; }

/* Focus "paste here" while items are held, else the first key that works. */
void fs_ops_open(void) {
    fs_ops_sel = 0; fs_sheet = SHEET_OPS; build();
    for (int i = 0; i < g_n; ++i) if (g_ids[i] == OP_PASTE && !fs_ops_dim(OP_PASTE)) { fs_ops_sel = i; return; }
    for (int i = 0; i < g_n; ++i) if (!fs_ops_dim(g_ids[i])) { fs_ops_sel = i; return; }
}

static void hold(app_ctx_t *ctx, clip_mode_t mode) {
    char (*names)[FS_NAME] = NULL;
    int n = fs_targets(&names);
    if (n <= 0) { free(names); shell_toast(ctx, "Nothing to hold", 1); return; }
    free(fs_clip_names);
    fs_clip_names = names; fs_clip_n = n; fs_clip_mode = mode;
    str_copy(fs_clip_dir, sizeof(fs_clip_dir), fs_cwd);
    fs_clip_remote = fs_remote;
    str_copy(fs_clip_srv, sizeof(fs_clip_srv), fs_remote ? fs_remote_id : "");
    char m[64];
    if (n == 1) snprintf(m, sizeof(m), "Held for %s", mode == CLIP_COPY ? "copy" : "move");
    else snprintf(m, sizeof(m), "%d items held for %s", n, mode == CLIP_COPY ? "copy" : "move");
    shell_toast(ctx, m, 0);
    fs_select_mode = 0; fs_clear_sel();
}

static void start_delete(app_ctx_t *ctx) {
    char (*names)[FS_NAME] = NULL;
    int n = fs_targets(&names);
    if (n > 0) { fs_xfer_begin(ctx, XF_DELETE, fs_cwd, (const char (*)[FS_NAME])names, n, NULL); fs_select_mode = 0; fs_clear_sel(); }
    free(names);
}

/* Every delete asks in a named dialog, cancel focused (user decision D4,
 * 2026-12-13). On a card it moves to that card's trash (R-04): "move photos
 * to trash?"; the trash itself, .pocketos, or a card where the trash can't be
 * made deletes for good: "delete photos for good?". */
static sheet_t g_del_from = SHEET_OPS;
static int     g_del_trash;

/* Every target can go to the trash of the open card. */
static int trash_ok(void) {
    if (fs_remote) return 0;
    char (*names)[FS_NAME] = NULL;
    int n = fs_targets(&names), ok = n > 0;
    for (int i = 0; ok && i < n; ++i) ok = trash_usable(fs_drive_root, fs_cwd, names[i]);
    free(names);
    return ok;
}

static void del_open(void) { g_del_from = fs_sheet; fs_del_sel = 0; g_del_trash = trash_ok(); fs_sheet = SHEET_DEL; }
int  fs_del_trash(void) { return g_del_trash; }

void fs_del_title(char *out, size_t n) {
    int sc = fs_sel_count();
    const f_entry_t *e = focused();
    if (sc == 1) for (int i = 0; i < fs_count; ++i) if (fs_entries[i].selected) { e = &fs_entries[i]; break; }
    const char *nm = e ? e->name : "this";
    if (g_del_trash) {
        if (sc > 1) snprintf(out, n, "Move %d items to trash?", sc);
        else snprintf(out, n, "Move %s to trash?", nm);
    } else if (sc > 1) snprintf(out, n, "Delete %d items for good?", sc);
    else if (e && e->is_dir) snprintf(out, n, "Delete %s and everything in it for good?", nm);
    else snprintf(out, n, "Delete %s for good?", nm);
}

static void move_to_trash(app_ctx_t *ctx) {
    char (*names)[FS_NAME] = NULL;
    int n = fs_targets(&names), ok = 0;
    for (int i = 0; i < n; ++i) ok += trash_move(fs_drive_root, fs_cwd, names[i]) == 0;
    trash_sync(fs_drive_root);
    free(names);
    fs_select_mode = 0; fs_clear_sel();
    fs_reload_select(fs_count > 0 && fs_sel < fs_count ? fs_entries[fs_sel].name : NULL);
    char m[64];
    if (ok == n) { if (n == 1) snprintf(m, sizeof(m), "Moved to trash"); else snprintf(m, sizeof(m), "Moved %d items to trash", n); }
    else snprintf(m, sizeof(m), "%d of %d items couldn't go to the trash", n - ok, n);
    shell_toast(ctx, m, ok != n);
}

void fs_del_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK || (act == ACT_CONFIRM && fs_del_sel == 0)) { fs_sheet = g_del_from; return; }
    if (act == ACT_LEFT) fs_del_sel = 0;
    else if (act == ACT_RIGHT) fs_del_sel = 1;
    else if (act == ACT_CONFIRM) {
        fs_sheet = SHEET_NONE;
        if (fs_sel_has_playing()) shell_toast(ctx, "It's playing: stop it first", 1);
        else if (g_del_trash) move_to_trash(ctx);   /* renames on the card: instant, no worker */
        else if (xf_active()) shell_toast(ctx, "Wait for the transfer to finish", 1);
        else start_delete(ctx);
    }
}

void fs_info_open(void) {
    fs_sheet = SHEET_INFO;
    const f_entry_t *e = focused();
    if (fs_sel_count() == 0 && e && e->is_dir && strcmp(e->name, "..") != 0) {
        char full[MAX_P]; fs_jpath(full, sizeof(full), fs_cwd, e->name);
        if (full[0]) xf_size_start(full);   /* on its own thread: "calculating…" meanwhile */
    }
}
void fs_info_close(void) { xf_size_stop(); fs_sheet = SHEET_NONE; }

static void exec(app_ctx_t *ctx, int id) {
    const f_entry_t *e = focused();
    if (fs_ops_dim(id)) {
        if (fs_sel_has_playing() && (id == OP_MOVE || id == OP_DELETE || id == OP_RENAME)) shell_toast(ctx, "It's playing: stop it first", 1);
        else if (id == OP_RENAME && fs_sel_count() > 1) shell_toast(ctx, "Rename one item at a time", 1);
        else if ((id == OP_PASTE || id == OP_DELETE) && xf_active()) shell_toast(ctx, "Wait for the transfer to finish", 1);
        else if (id == OP_PASTE && fs_rnet_at_shares()) shell_toast(ctx, "Open a share first: uploads go inside a share", 1);
        else if (id == OP_PASTE && fs_remote && fs_clip_remote) shell_toast(ctx, "Copy it to the card first, then upload", 1);
        else if (id == OP_PASTE && fs_remote) shell_toast(ctx, "Uploads copy: hold it with copy, not move", 1);
        return;
    }
    char full[MAX_P] = "";
    if (e) fs_jpath(full, sizeof(full), fs_cwd, e->name);
    switch (id) {
    case OP_PLAY:
        if (fs_remote) { fs_sheet = SHEET_NONE; fs_rnet_open(ctx); break; }
        if (e->kind == KIND_AUDIO && full[0]) { media_music_play_in_folder(full); shell_toast(ctx, "Playing audio", 0); }
        else if (full[0]) { media_video_play_in_folder(full); shell_toast(ctx, "Playing video", 0); }
        fs_sheet = SHEET_NONE; break;
    case OP_COPY: case OP_MOVE: hold(ctx, id == OP_COPY ? CLIP_COPY : CLIP_MOVE); fs_sheet = SHEET_NONE; break;
    case OP_RENAME: fs_name_open(ctx, 1); break;
    case OP_NEWDIR: fs_name_open(ctx, 0); break;
    case OP_SELALL: { int on = !fs_all_selected(); fs_select_all(on); fs_select_mode = on; fs_sheet = SHEET_NONE; break; }
    case OP_INFO: fs_info_open(); break;
    case OP_WALL: fs_sheet = SHEET_NONE; if (full[0]) wall_edit_request(WALL_CUSTOM, full, 0); break;
    case OP_DELETE: del_open(); break;
    case OP_PASTE: {   /* once the transfer starts nothing stays held (copy or move) */
        xf_op_t op = fs_clip_mode == CLIP_MOVE ? XF_MOVE : XF_COPY;
        fs_sheet = SHEET_NONE;
        if (fs_remote || fs_clip_remote) {   /* card -> server, or server -> card: always a copy */
            if (fs_xfer_begin_net(ctx, fs_remote ? XF_PUT : XF_GET, fs_remote ? fs_remote_id : fs_clip_srv, fs_clip_dir,
                                  (const char (*)[FS_NAME])fs_clip_names, fs_clip_n, fs_cwd, -1) == 0) clip_drop();
            break;
        }
        if (fs_xfer_begin(ctx, op, fs_clip_dir, (const char (*)[FS_NAME])fs_clip_names, fs_clip_n, fs_cwd) == 0) clip_drop();
        break;
    }
    case OP_DROP: clip_drop(); fs_sheet = SHEET_NONE; shell_toast(ctx, "Held items dropped", 0); break;
    default: fs_sheet = SHEET_XFER; break;
    }
}

void fs_ops_action(app_ctx_t *ctx, input_action_t act) {
    int n = fs_ops_count();
    if (fs_ops_sel >= n) fs_ops_sel = n - 1;
    if (act == ACT_BACK || act == ACT_SEC) { fs_sheet = SHEET_NONE; return; }   /* B or Y (the key that opened it) */
    if (act == ACT_CONFIRM) { exec(ctx, fs_ops_id(fs_ops_sel)); return; }
    int s = fs_ops_sel;
    if (ui_dots()) { if (act == ACT_UP || act == ACT_DOWN) fs_ops_sel = (s + (act == ACT_UP ? n - 1 : 1)) % n; return; }   /* one column */
    if (act == ACT_LEFT || act == ACT_RIGHT) { s ^= 1; if (s >= n) s = fs_ops_sel; }
    else if (act == ACT_UP)   { s -= 2; if (s < 0) { s = fs_ops_sel + ((n - 1 - fs_ops_sel) / 2) * 2; } }
    else if (act == ACT_DOWN) { s += 2; if (s >= n) s = fs_ops_sel % 2; }
    else return;
    fs_ops_sel = s;
}

void fs_open_entry(app_ctx_t *ctx) {
    const f_entry_t *e = focused();
    if (!e) return;
    char full[MAX_P]; fs_jpath(full, sizeof(full), fs_cwd, e->name);
    if (!full[0]) return;
    if (e->is_dir) {   /* the cursor starts on the first real entry, not on ".." */
        str_copy(fs_cwd, sizeof(fs_cwd), full); fs_sel = 0; fs_load_dir(fs_cwd);
        if (fs_has_parent() && fs_count > 1) fs_sel = 1;
    }
    else if (fs_remote) fs_rnet_open(ctx);
    else if (e->kind == KIND_AUDIO) { media_music_play_in_folder(full); media_session_set_from_browse(0); media_session_set_browse(0); shell_push(ctx, DOMAIN_MEDIA); }
    else if (e->kind == KIND_VIDEO) { media_video_play_in_folder(full); media_session_set_from_browse(0); media_session_set_browse(0); shell_push(ctx, DOMAIN_MEDIA); }
    else if (e->kind == KIND_BOOK && fs_reader_opens(e->name)) { open_request_set(DOMAIN_EBOOK, full, NULL); shell_push(ctx, DOMAIN_EBOOK); }
    else if (e->kind == KIND_IMAGE && open_is_photo(e->name)) { open_request_set(DOMAIN_PHOTOS, full, NULL); shell_push(ctx, DOMAIN_PHOTOS); }
    else if (e->kind == KIND_TEXT) fs_text_open(ctx, full, e->name);   /* read only (files_text.c) */
    else { fs_unsup_sel = 0; fs_sheet = SHEET_UNSUP; }
}

/* Unsupported file: info / move / delete (delete asks first; never default). */
void fs_unsup_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK) { fs_sheet = SHEET_NONE; return; }
    if (act == ACT_LEFT)  { fs_unsup_sel = (fs_unsup_sel + 2) % 3; return; }
    if (act == ACT_RIGHT) { fs_unsup_sel = (fs_unsup_sel + 1) % 3; return; }
    if (act != ACT_CONFIRM) return;
    if (fs_unsup_sel == 0) { fs_info_open(); return; }
    if (fs_sel_has_playing()) { shell_toast(ctx, "It's playing: stop it first", 1); return; }
    if (fs_unsup_sel == 1) { hold(ctx, CLIP_MOVE); fs_sheet = SHEET_NONE; return; }
    if (xf_active()) { shell_toast(ctx, "Wait for the transfer to finish", 1); return; }
    del_open();
}
