/* SPDX-License-Identifier: AGPL-3.0-only */
#define _DEFAULT_SOURCE            /* struct dirent d_type / DT_* */
#define _POSIX_C_SOURCE 200809L
/* Files listing: one readdir per folder into a growable array (cap
 * MAX_ENTRIES). With the default name sort, rows are not stat()ed while
 * listing: d_type says folder or file, and size / date / access are read only
 * for rows that are drawn (fs_entry_ensure), so a folder of thousands of ROMs
 * opens with one directory read. Recent / size sorts need every stat. */
#include "domains/files/files_priv.h"
#include "domains/media/media_session.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/kb.h"
#include "core/prefs.h"
#include "folder_scan.h"

f_entry_t *fs_entries;
int fs_truncated;
static int g_cap;

void fs_jpath(char *o, size_t c, const char *a, const char *b) {
    size_t la = strlen(a), lb = strlen(b); int sl = (la > 0 && a[la - 1] != '/');
    if (la + (size_t)sl + lb + 1 > c) { o[0] = '\0'; return; }
    memcpy(o, a, la); if (sl) o[la++] = '/'; memcpy(o + la, b, lb + 1);
}
const char *fs_fext(const char *n) { const char *d = strrchr(n, '.'); return (d && d[1] && d != n) ? d + 1 : ""; }

fkind_t fs_classify(const char *n, int dir) {
    if (dir) return KIND_DIR;
    const char *e = fs_fext(n);
    if (!strcasecmp(e, "mp3") || !strcasecmp(e, "flac") || !strcasecmp(e, "wav") || !strcasecmp(e, "ogg") || !strcasecmp(e, "m4a") ||
        !strcasecmp(e, "opus") || !strcasecmp(e, "aac") || !strcasecmp(e, "oga")) return KIND_AUDIO;
    if (!strcasecmp(e, "mp4") || !strcasecmp(e, "mkv") || !strcasecmp(e, "avi") || !strcasecmp(e, "webm") || !strcasecmp(e, "mov")) return KIND_VIDEO;
    if (!strcasecmp(e, "epub") || !strcasecmp(e, "pdf") || !strcasecmp(e, "mobi") || !strcasecmp(e, "cbz") ||
        !strcasecmp(e, "cbr") || !strcasecmp(e, "cb7") || !strcasecmp(e, "cbt")) return KIND_BOOK;   /* comics open in the reader */
    if (!strcasecmp(e, "png") || !strcasecmp(e, "jpg") || !strcasecmp(e, "jpeg") || !strcasecmp(e, "bmp") || !strcasecmp(e, "gif") || !strcasecmp(e, "webp")) return KIND_IMAGE;
    if (!strcasecmp(e, "sfc") || !strcasecmp(e, "smc") || !strcasecmp(e, "gba") || !strcasecmp(e, "gbc") || !strcasecmp(e, "gb") ||
        !strcasecmp(e, "nes") || !strcasecmp(e, "nds") || !strcasecmp(e, "iso") || !strcasecmp(e, "chd") || !strcasecmp(e, "n64")) return KIND_ROM;
    /* the text viewer (files_text.c) */
    if (!strcasecmp(e, "txt") || !strcasecmp(e, "cfg") || !strcasecmp(e, "ini") || !strcasecmp(e, "json") || !strcasecmp(e, "log") ||
        !strcasecmp(e, "md") || !strcasecmp(e, "xml") || !strcasecmp(e, "csv") || !strcasecmp(e, "m3u") || !strcasecmp(e, "cue") ||
        !strcasecmp(e, "nfo") || !strcasecmp(e, "conf")) return KIND_TEXT;
    return KIND_OTHER;
}
/* The reader opens EPUB, PDF and comic archives; other "books" (.mobi) and
 * text files go to the unsupported-file sheet instead of a reader dead end. */
int fs_reader_opens(const char *n) {
    const char *e = fs_fext(n);
    return !strcasecmp(e, "epub") || !strcasecmp(e, "pdf") || !strcasecmp(e, "cbz") || !strcasecmp(e, "cbr") ||
           !strcasecmp(e, "cb7") || !strcasecmp(e, "cbt");
}
const char *fs_ktag(const f_entry_t *e) {
    if (e->is_dir) return "DIR";
    const char *ext = fs_fext(e->name); if (!ext[0]) return "FILE";
    static char b[8]; size_t i = 0; for (; ext[i] && i < 4; ++i) b[i] = (char)toupper((unsigned char)ext[i]);
    b[i] = '\0'; return b;
}
void fs_fsize(char *o, size_t c, off_t sz, int dir) {
    if (dir) str_copy(o, c, "Folder"); else str_size(o, c, (long long)sz);
}
void fs_sd1_root(char *o, size_t c) {
    const char *e = getenv("POCKET_FILES_ROOT"); if (!e || !e[0]) e = getenv("HOME");
    str_copy(o, c, (e && e[0]) ? e : ".");
}

/* "sd1/roms" for a path on a card (the drive name, then the path inside it);
 * "sd1" for a card's top. Other paths come back unchanged. */
void fs_card_path(char *o, size_t c, const char *path) {
    char sd1[MAX_P]; fs_sd1_root(sd1, sizeof(sd1));
    const char *roots[3] = {fs_drive_root, sd1, fs_sd2_root()};
    char names[3][32];
    if (fs_remote) str_copy(names[0], sizeof(names[0]), fs_drive_name); else kb_copy(names[0], sizeof(names[0]), fs_drive_name);
    str_copy(names[1], sizeof(names[1]), "SD1"); str_copy(names[2], sizeof(names[2]), "SD2");
    for (int i = fs_remote ? 0 : 1; i < 3; ++i) {   /* a server's root "/" matches only as the open drive */
        size_t l = strlen(roots[i]);
        if (!l || strncmp(path, roots[i], l) != 0 || (path[l] && path[l] != '/' && roots[i][l - 1] != '/')) continue;
        const char *rel = path + l;
        while (*rel == '/') ++rel;
        snprintf(o, c, "%s%s%s", names[i], rel[0] ? "/" : "", rel);
        return;
    }
    str_copy(o, c, path);
}
const char *fs_sd2_root(void) {
    const char *e = getenv("POCKET_SD2_ROOT");
    return (e && e[0]) ? e : "/mnt/SD2";
}
static int g_sd2;
int fs_sd2_present(void) { return g_sd2; }
static void sd2_probe(void);
void fs_sd2_refresh(void) { sd2_probe(); fs_trash_refresh(); }   /* the trash rows follow the cards */
static void sd2_probe(void) {
    const char *e = getenv("POCKET_SD2_ROOT");
    struct stat st;
    if (e && e[0]) { g_sd2 = stat(e, &st) == 0 && S_ISDIR(st.st_mode); return; }   /* desktop / test override */
    g_sd2 = 0;   /* the device: only a mounted card counts, not an empty mount point */
    FILE *f = fopen("/proc/mounts", "r");
    if (!f) return;
    char line[512], dev[256], mnt[256];
    while (fgets(line, sizeof(line), f))
        if (sscanf(line, "%255s %255s", dev, mnt) == 2 && !strcmp(mnt, "/mnt/SD2")) { g_sd2 = 1; break; }
    fclose(f);
}

static int g_sort, g_hidden;   /* prefs the current listing was built with */
int fs_list_sort(void) { return g_sort; }
int fs_list_hidden(void) { return g_hidden; }
/* Folders first; then settings > games & apps > sort files by: name, recent (newest
 * first) or size (largest first; folders by name). Ties fall back to the name. */
static int cmp_e(const void *pa, const void *pb) {
    const f_entry_t *a = (const f_entry_t *)pa, *b = (const f_entry_t *)pb;
    if (a->is_dir != b->is_dir) return b->is_dir - a->is_dir;
    if (g_sort == 1 && a->mtime != b->mtime) return a->mtime < b->mtime ? 1 : -1;
    if (g_sort == 2 && !a->is_dir && a->size != b->size) return a->size < b->size ? 1 : -1;
    return folder_name_cmp(a->name, b->name);   /* same order as the folder playlists */
}

static f_entry_t *push(void) {
    if (fs_count >= g_cap) {
        if (g_cap >= MAX_ENTRIES) { fs_truncated = 1; return NULL; }
        int nc = g_cap ? g_cap * 2 : 256;
        if (nc > MAX_ENTRIES) nc = MAX_ENTRIES;
        f_entry_t *p = realloc(fs_entries, (size_t)nc * sizeof(*p));
        if (!p) { fs_truncated = 1; return NULL; }
        fs_entries = p; g_cap = nc;
    }
    f_entry_t *e = &fs_entries[fs_count++];
    memset(e, 0, sizeof(*e));
    return e;
}

void fs_entry_ensure(int i) {
    if (fs_remote || i < 0 || i >= fs_count || fs_entries[i].statd) return;
    f_entry_t *e = &fs_entries[i];
    e->statd = 1;
    if (!strcmp(e->name, "..")) return;
    char full[MAX_P]; struct stat st;
    fs_jpath(full, sizeof(full), fs_cwd, e->name);
    if (!full[0] || stat(full, &st) != 0) return;
    e->size = st.st_size; e->mtime = st.st_mtime; e->writable = (access(full, W_OK) == 0);
}

void fs_list_reset(const char *path) {
    g_sort = prefs_get()->sort_order; g_hidden = prefs_get()->show_hidden;
    fs_count = 0; fs_truncated = 0; fs_select_mode = 0;
    if (strcmp(path, fs_drive_root) != 0 && strcmp(path, "/") != 0) {
        f_entry_t *up = push();
        if (up) { str_copy(up->name, sizeof(up->name), ".."); up->is_dir = 1; up->kind = KIND_DIR; up->statd = 1; }
    }
}
f_entry_t *fs_push_entry(void) { return push(); }
void fs_list_finish(const char *keep) {
    int base = fs_has_parent();
    if (fs_count - base > 1) qsort(fs_entries + base, (size_t)(fs_count - base), sizeof(f_entry_t), cmp_e);
    if (fs_sel >= fs_count) fs_sel = (fs_count > 0) ? fs_count - 1 : 0;
    for (int i = 0; keep && keep[0] && i < fs_count; ++i) if (!strcmp(fs_entries[i].name, keep)) { fs_sel = i; break; }
}

void fs_load_dir(const char *path) {
    if (fs_remote) { fs_count = 0; fs_rnet_list(path, NULL); return; }
    g_sort = prefs_get()->sort_order; g_hidden = prefs_get()->show_hidden;
    fs_count = 0; fs_truncated = 0; fs_select_mode = 0;
    DIR *d = opendir(path); if (!d) return;
    int base = 0, lazy = (g_sort == 0);
    if (strcmp(path, fs_drive_root) != 0 && strcmp(path, "/") != 0) {
        f_entry_t *up = push();
        if (up) { str_copy(up->name, sizeof(up->name), ".."); up->is_dir = 1; up->kind = KIND_DIR; up->statd = 1; base = 1; }
    }
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (!strncmp(de->d_name, ".pocketos-part-", 15)) continue;   /* a copy in progress */
        int is_dir = -1;
        if (lazy && de->d_type == DT_DIR) is_dir = 1;
        else if (lazy && de->d_type == DT_REG) is_dir = 0;
        struct stat st; char full[MAX_P];
        memset(&st, 0, sizeof(st)); full[0] = '\0';
        if (is_dir < 0) {   /* unknown type, a link, or a sort that needs size / date */
            fs_jpath(full, sizeof(full), path, de->d_name);
            if (!full[0] || stat(full, &st) != 0) continue;
            is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
        }
        if (prefs_hide_entry(path, de->d_name, is_dir)) continue;
        f_entry_t *e = push();
        if (!e) break;
        str_copy(e->name, sizeof(e->name), de->d_name);
        e->is_dir = is_dir; e->kind = fs_classify(e->name, is_dir);
        if (!lazy) { e->size = st.st_size; e->mtime = st.st_mtime; e->writable = (access(full, W_OK) == 0); e->statd = 1; }
    }
    closedir(d);
    if (fs_count - base > 1) qsort(fs_entries + base, (size_t)(fs_count - base), sizeof(f_entry_t), cmp_e);
    if (fs_sel >= fs_count) fs_sel = (fs_count > 0) ? fs_count - 1 : 0;
}

void fs_reload_select(const char *name) {
    char keep[FS_NAME]; str_copy(keep, sizeof(keep), name ? name : "");
    if (fs_remote) { fs_count = 0; fs_rnet_list(fs_cwd, keep); return; }   /* focus applied when it arrives */
    fs_load_dir(fs_cwd);
    for (int i = 0; keep[0] && i < fs_count; ++i) if (strcmp(fs_entries[i].name, keep) == 0) { fs_sel = i; break; }
}

int fs_at_top(void) { return strcmp(fs_cwd, fs_drive_root) == 0 || strcmp(fs_cwd, "/") == 0; }

void fs_go_up(void) {
    if (strcmp(fs_cwd, fs_drive_root) == 0 || strcmp(fs_cwd, "/") == 0) {
        fs_lvl = LVL_ROOTS;
        if (fs_remote) fs_rnet_leave(); else fs_sd2_refresh();
        return;
    }
    char prev_dir[FS_NAME] = ""; char *sl = strrchr(fs_cwd, '/'); if (sl) str_copy(prev_dir, sizeof(prev_dir), sl + 1);
    if (sl && sl != fs_cwd) *sl = '\0'; else str_copy(fs_cwd, sizeof(fs_cwd), fs_drive_root);
    fs_sel = 0; fs_reload_select(prev_dir);
}

int fs_is_playing(const f_entry_t *e) {
    const music_status_t *ms = media_session_status();
    if (!ms || !ms->playing || !ms->title[0] || e->is_dir) return 0;
    char stem[FS_NAME]; str_copy(stem, sizeof(stem), e->name); char *dot = strrchr(stem, '.'); if (dot) *dot = '\0';
    return (strcasecmp(stem, ms->title) == 0 || strcasecmp(e->name, ms->title) == 0);
}
int fs_has_parent(void) { return fs_count > 0 && strcmp(fs_entries[0].name, "..") == 0; }
int fs_sel_count(void) { int n = 0; for (int i = 0; i < fs_count; ++i) if (fs_entries[i].selected) n++; return n; }
int fs_sel_has_playing(void) {
    if (fs_sel_count() == 0) return (fs_count > 0) ? fs_is_playing(&fs_entries[fs_sel]) : 0;
    for (int i = 0; i < fs_count; ++i) if (fs_entries[i].selected && fs_is_playing(&fs_entries[i])) return 1;
    return 0;
}
void fs_clear_sel(void) { for (int i = 0; i < fs_count; ++i) fs_entries[i].selected = 0; }
void fs_select_all(int on) { for (int i = fs_has_parent(); i < fs_count; ++i) fs_entries[i].selected = on; }
int fs_all_selected(void) { int n = fs_count - fs_has_parent(); return n > 0 && fs_sel_count() == n; }

int fs_targets(char (**out)[FS_NAME]) {
    int n = fs_sel_count();
    *out = NULL;
    if (n == 0) {
        if (fs_count == 0 || strcmp(fs_entries[fs_sel].name, "..") == 0) return 0;
        if (!(*out = malloc(sizeof(**out)))) return 0;
        str_copy((*out)[0], FS_NAME, fs_entries[fs_sel].name);
        return 1;
    }
    if (!(*out = malloc((size_t)n * sizeof(**out)))) return 0;
    int k = 0;
    for (int i = 0; i < fs_count && k < n; ++i)
        if (fs_entries[i].selected && strcmp(fs_entries[i].name, "..") != 0) str_copy((*out)[k++], FS_NAME, fs_entries[i].name);
    return k;
}
