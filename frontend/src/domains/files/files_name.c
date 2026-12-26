/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files: rename and new folder with the shared on-screen keyboard (core/osk).
 * Rename opens pre-filled with the name minus its extension; the extension is
 * kept apart (SELECT toggles editing the full name). Names are checked for
 * what exFAT (and Windows reading the card) refuses before anything is
 * touched. Snapshot mode validates but writes nothing. */
#include "domains/files/files_priv.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "core/dev_mode.h"
#include "core/osk.h"

static int  g_rename, g_full;        /* g_full: the extension is being edited too */
static char g_orig[FS_NAME], g_ext[FS_NAME], g_msg[128];

int fs_name_check(const char *n, char *why, size_t cap) {
    size_t len = strlen(n);
    if (len == 0) { snprintf(why, cap, "Type a name first"); return -1; }
    if (len > 255) { snprintf(why, cap, "That name is too long"); return -1; }
    if (!strcmp(n, ".") || !strcmp(n, "..")) { snprintf(why, cap, "That name isn't allowed"); return -1; }
    for (const unsigned char *p = (const unsigned char *)n; *p; ++p) {
        if (*p < 0x20 || *p == 0x7F) { snprintf(why, cap, "Names can't contain control characters"); return -1; }
        if (strchr("\"*/:<>?\\|", *p)) { snprintf(why, cap, "Names can't contain %c (the card doesn't allow it)", *p); return -1; }
    }
    if (n[len - 1] == ' ' || n[len - 1] == '.') { snprintf(why, cap, "Names can't end with a space or a dot"); return -1; }
    for (const unsigned char *p = (const unsigned char *)n; *p; ) {   /* a delete key can split a character */
        int k = *p < 0x80 ? 0 : (*p >> 5) == 6 ? 1 : (*p >> 4) == 14 ? 2 : (*p >> 3) == 30 ? 3 : -1;
        if (k < 0) { snprintf(why, cap, "The name has a broken character: delete it"); return -1; }
        for (++p; k > 0; --k, ++p) if ((*p & 0xC0) != 0x80) { snprintf(why, cap, "The name has a broken character: delete it"); return -1; }
    }
    if (n[0] == ' ') { snprintf(why, cap, "Names can't start with a space"); return -1; }
    /* Windows device names: legal on exFAT, but a computer can't open them. */
    static const char *dev[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
                                "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    char stem[FS_NAME]; str_copy(stem, sizeof(stem), n);
    char *dot = strchr(stem, '.'); if (dot) *dot = '\0';
    for (size_t i = 0; i < sizeof(dev) / sizeof(dev[0]); ++i)
        if (!strcasecmp(stem, dev[i])) { snprintf(why, cap, "Computers can't open a file named %s", dev[i]); return -1; }
    return 0;
}

static void set_hint_msg(void) {
    if (!g_rename) snprintf(g_msg, sizeof(g_msg), "A new folder in this one");
    else if (!g_ext[0]) snprintf(g_msg, sizeof(g_msg), "%.90s", g_orig);
    else if (g_full) snprintf(g_msg, sizeof(g_msg), "Editing the full name \xC2\xB7 select keeps %.24s", g_ext);
    else snprintf(g_msg, sizeof(g_msg), "Keeps %.24s \xC2\xB7 select edits the extension", g_ext);
}

#define NAME_EDIT_MAX 80   /* the keyboard holds at most 80 bytes (core/osk.h) */

static void reopen(const char *text, const char *err) {
    if (!err) set_hint_msg(); else str_copy(g_msg, sizeof(g_msg), err);
    osk_cfg_t c = {g_rename ? "Rename" : "New folder", "Type a name", g_rename ? "Rename" : "Create",
                   0, NAME_EDIT_MAX, 1, 0, "Type a name first"};
    osk_open_cfg(&c, text, g_msg, err != NULL);
}

static void close_kbd(void) { osk_reset(); fs_sheet = SHEET_NONE; }

void fs_name_open(app_ctx_t *ctx, int rename) {
    g_rename = rename; g_full = 0; g_ext[0] = '\0'; g_orig[0] = '\0';
    char stem[FS_NAME] = "";
    if (rename && fs_count > 0) {
        const f_entry_t *e = &fs_entries[fs_sel];
        str_copy(g_orig, sizeof(g_orig), e->name);
        str_copy(stem, sizeof(stem), e->name);
        char *dot = e->is_dir ? NULL : strrchr(stem, '.');
        if (dot && dot != stem && dot[1]) { str_copy(g_ext, sizeof(g_ext), dot); *dot = '\0'; }
    } else str_copy(stem, sizeof(stem), "New folder");
    if (strlen(stem) > NAME_EDIT_MAX) { shell_toast(ctx, "This name is too long to edit here", 1); return; }
    reopen(stem, NULL);
    fs_sheet = SHEET_NAME;
}

static void toggle_ext(void) {
    if (!g_ext[0]) return;
    char t[FS_NAME * 2];
    if (!g_full) {
        snprintf(t, sizeof(t), "%s%s", osk_text(), g_ext);
        if (strlen(t) > NAME_EDIT_MAX) { reopen(osk_text(), "Too long to edit with the extension"); return; }
        g_full = 1; reopen(t, NULL); return;
    }
    str_copy(t, sizeof(t), osk_text());   /* back to stem + kept extension (maybe a new one) */
    char *dot = strrchr(t, '.');
    if (dot && dot != t && dot[1]) { str_copy(g_ext, sizeof(g_ext), dot); *dot = '\0'; }
    else g_ext[0] = '\0';
    g_full = 0;
    reopen(t, NULL);
}

static void submit(app_ctx_t *ctx) {
    char name[FS_NAME * 2], why[96], dst[MAX_P], src[MAX_P];
    snprintf(name, sizeof(name), "%s%s", osk_text(), (g_rename && !g_full) ? g_ext : "");
    if (fs_name_check(name, why, sizeof(why)) != 0) { reopen(osk_text(), why); return; }
    fs_jpath(dst, sizeof(dst), fs_cwd, name);
    if (!dst[0]) { reopen(osk_text(), "That name is too long"); return; }
    if (g_rename && !strcmp(name, g_orig)) { close_kbd(); return; }   /* unchanged */
    struct stat ds, ss;
    int have = (lstat(dst, &ds) == 0);
    if (g_rename) {
        fs_jpath(src, sizeof(src), fs_cwd, g_orig);
        /* exFAT ignores case: "a.txt" -> "A.txt" finds itself; that is a case-only rename */
        int self = have && lstat(src, &ss) == 0 && ss.st_ino == ds.st_ino && ss.st_dev == ds.st_dev;
        if (have && !self) { reopen(osk_text(), "Something with that name is already here"); return; }
    } else if (have) { reopen(osk_text(), "Something with that name is already here"); return; }
    if (dev_snapshot_active()) { shell_toast(ctx, "Snapshot mode: files untouched", 0); close_kbd(); return; }
    int rc = g_rename ? rename(src, dst) : mkdir(dst, 0777);
    if (rc != 0) {
        int e = errno;
        reopen(osk_text(), e == EROFS ? "The card is read-only" : e == ENOSPC ? "The card is full"
                         : e == EINVAL ? "The card doesn't allow that name" : "Couldn't do that here");
        return;
    }
    close_kbd();
    shell_toast(ctx, g_rename ? "Renamed" : "Folder created", 0);
    fs_reload_select(name);
}

void fs_name_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_SELECT && g_rename) { toggle_ext(); return; }
    osk_event_t ev = osk_action(act);
    if (ev == OSK_CANCEL) close_kbd();
    else if (ev == OSK_SUBMIT) submit(ctx);
}

void fs_name_render(app_ctx_t *ctx, SDL_Renderer *r) { osk_draw(ctx, r); }

const char *fs_name_hint(void) {
    static char h[160];
    if (!g_rename || !g_ext[0]) return osk_hint();
    snprintf(h, sizeof(h), "%s  [SELECT] extension", osk_hint());
    return h;
}
