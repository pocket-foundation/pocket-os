/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The Folders tab of the music and video libraries: one readdir per folder
 * (folders first, then the media files by name), entering and leaving
 * folders with the cursor kept, and A on a file (the folder becomes the
 * queue, as in Files). */
#include "domains/media/media_browse_priv.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/fsx.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>

static char g_mcwd[512] = {0}, g_vcwd[512] = {0};

void mb_jpath(char *out, size_t cap, const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b); int sl = (la > 0 && a[la - 1] != '/');
    if (la + (size_t)sl + lb + 1 > cap) { out[0] = '\0'; return; }
    memcpy(out, a, la); if (sl) out[la++] = '/'; memcpy(out + la, b, lb + 1);
}

static int is_media_file(const char *name, int is_music) {
    const char *dot = strrchr(name, '.'); if (!dot || !dot[1]) return 0;
    static const char *aext[] = {".mp3", ".flac", ".wav", ".ogg", ".oga", ".opus", ".m4a", ".aac"};   /* pocket-musicd's list */
    static const char *vext[] = {".mp4", ".mkv", ".avi", ".webm", ".mov"};
    const char **exts = is_music ? aext : vext;
    int n = is_music ? 8 : 5;
    for (int i = 0; i < n; ++i) if (strcasecmp(dot, exts[i]) == 0) return 1;
    return 0;
}

static void get_root(int is_music, char *root, size_t cap) {
    const char *env = getenv(is_music ? "POCKET_MUSIC_DIR" : "POCKET_VIDEO_DIR");
    if (env && env[0]) str_copy(root, cap, env);
    else if (is_music) str_copy(root, cap, "/mnt/external2/musics");
    else if (dev_snapshot_active()) str_copy(root, cap, "/nonexistent"); /* never browse host media */
    else str_copy(root, cap, access("/mnt/external2/tv", R_OK) == 0 ? "/mnt/external2/tv" : "/mnt/ROMS/Videos");
    size_t len = strlen(root);
    while (len > 1 && root[len - 1] == '/') root[--len] = '\0';
}

int mbf_active(int is_music, int folders_tab, char **cwd_out, char *root, size_t rcap) {
    get_root(is_music, root, rcap);
    if (!folders_tab) return 0;
    DIR *chk = opendir(root);
    if (!chk) return 0;
    closedir(chk);
    char *cwd = is_music ? g_mcwd : g_vcwd;
    if (!cwd[0]) str_copy(cwd, 512, root);
    *cwd_out = cwd;
    return 1;
}

static int cmp_fentry(const void *a, const void *b) {
    const fentry_t *fa = a, *fb = b;
    return (fa->kind != fb->kind) ? (fa->kind - fb->kind) : strcasecmp(fa->name, fb->name);
}

int mbf_scan(const char *cwd, const char *root, int is_music, fentry_t out[MAX_ITEMS]) {
    int n = 0, start = 0;
    if (strcmp(cwd, root) != 0) { str_copy(out[n].name, 256, ".."); out[n++].kind = FE_UP; start = 1; }
    DIR *d = opendir(cwd); if (!d) return n;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL && n < MAX_ITEMS) {
        if (!strcmp(ent->d_name, ".") || !strcmp(ent->d_name, "..")) continue;
        char full[768]; mb_jpath(full, sizeof(full), cwd, ent->d_name);
        struct stat st; if (!full[0] || stat(full, &st) != 0) continue;
        if (prefs_hide_entry(cwd, ent->d_name, S_ISDIR(st.st_mode))) continue;   /* show hidden folders */
        if (S_ISDIR(st.st_mode)) { str_copy(out[n].name, 256, ent->d_name); out[n++].kind = FE_DIR; }
        else if (S_ISREG(st.st_mode) && is_media_file(ent->d_name, is_music)) {
            str_copy(out[n].name, 256, ent->d_name); out[n++].kind = FE_FILE;
        }
    }
    closedir(d);
    if (n - start > 1) qsort(out + start, (size_t)(n - start), sizeof(fentry_t), cmp_fentry);
    return n;
}

/* Up one folder; the cursor lands on the folder just left. */
static void climb_folder(browse_view_t *v, char *cwd) {
    char *sl = strrchr(cwd, '/'); char exited[256] = {0};
    if (sl) { str_copy(exited, sizeof(exited), sl + 1); if (sl == cwd) cwd[1] = '\0'; else *sl = '\0'; }
    if (strlen(cwd) < strlen(v->root)) str_copy(cwd, 512, v->root);
    media_browse_invalidate();
    v = media_browse_view();
    *v->sel = 0; *v->scroll = 0;
    for (int i = 0; i < v->cnt; ++i) if (strcmp(v->entries[i].name, exited) == 0) { *v->sel = i; break; }
    mb_clamp_nav(v->sel, v->scroll, v->cnt);
}

void mbf_on_action(app_ctx_t *ctx, browse_view_t *v, input_action_t act) {
    char *cwd = v->is_music ? g_mcwd : g_vcwd;
    if (act == ACT_BACK) {
        if (strcmp(cwd, v->root) != 0) climb_folder(v, cwd);
        else shell_back(ctx);
        return;
    }
    if (v->cnt <= 0) return;
    if (act != ACT_CONFIRM) { mb_step_nav(act, v->sel, v->scroll, v->cnt); return; }
    const fentry_t *e = &v->entries[*v->sel];
    if (e->kind == FE_UP) { climb_folder(v, cwd); return; }
    char full[768]; mb_jpath(full, sizeof(full), cwd, e->name);
    if (!full[0]) return;
    if (e->kind == FE_DIR) {
        if (strlen(full) >= 512) return;
        str_copy(cwd, 512, full);
        media_browse_invalidate();
        v = media_browse_view();   /* the cursor starts on the first real entry, not on "parent folder" */
        *v->sel = v->cnt > 1 && v->entries[0].kind == FE_UP ? 1 : 0; *v->scroll = 0;
        return;
    }
    if (v->is_music) media_music_play_in_folder(full);   /* the folder becomes the queue, as in Files */
    else media_video_play_in_folder(full);
    mb_opened_player();
}
