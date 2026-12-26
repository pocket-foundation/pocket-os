/* SPDX-License-Identifier: AGPL-3.0-only */
/* What each search source contains: roots, the folder walk and the change
 * stamp (search_index.h). Games read ES-DE gamelist.xml names per system
 * folder; every source honours settings > games & apps > show hidden folders. */
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "domains/search/search_index.h"
#include "domains/search/search_discs.h"
#include "core/dev_mode.h"
#include "core/open_request.h"
#include "core/prefs.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define MAX_ENTRIES 200000   /* per source: a runaway tree never fills the card */

const char *si_kind_name(int kind) {
    static const char *const n[SK_COUNT] = {"Games", "Music", "Videos", "Books", "Photos", "Files", "Settings"};
    return (kind >= 0 && kind < SK_COUNT) ? n[kind] : "Other";
}

static const char *env_or(const char *name, const char *def) {
    const char *e = getenv(name);
    return (e && e[0]) ? e : def;
}

/* Real paths, like games_library.c: an opened hit's path then matches the app's own list. */
static void add_root(char roots[][SI_PATH], int *n, int max, const char *path) {
    struct stat st, o;
    char real[4096];
    if (*n >= max || !path || !path[0] || stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    for (int i = 0; i < *n; ++i)
        if (stat(roots[i], &o) == 0 && o.st_dev == st.st_dev && o.st_ino == st.st_ino) return;
    if (!realpath(path, real) || strlen(real) >= SI_PATH) return;
    memcpy(roots[(*n)++], real, strlen(real) + 1);
}

int si_src_roots(int kind, char roots[][SI_PATH], int max) {
    int n = 0, snap = dev_snapshot_active();
    const char *fr = env_or("POCKET_FILES_ROOT", snap ? "" : "/mnt/SD1"), *sd2 = env_or("POCKET_SD2_ROOT", "");
    char p[SI_PATH];
    switch (kind) {
    case SK_GAME:   /* same roots as games_library.c */
        add_root(roots, &n, max, getenv("POCKET_ROMS_DIR"));
        if (fr[0]) { snprintf(p, sizeof(p), "%.380s/roms", fr); add_root(roots, &n, max, p);
                     snprintf(p, sizeof(p), "%.380s/sd1/roms", fr); add_root(roots, &n, max, p); }
        if (sd2[0]) { snprintf(p, sizeof(p), "%.380s/roms", sd2); add_root(roots, &n, max, p); }
        if (!snap) { add_root(roots, &n, max, "/mnt/SD1/roms"); add_root(roots, &n, max, "/mnt/ROMS/roms"); add_root(roots, &n, max, "/mnt/SD2/roms"); }
        break;
    case SK_VIDEO:
        add_root(roots, &n, max, getenv("POCKET_VIDEO_DIR"));
        if (fr[0]) { snprintf(p, sizeof(p), "%.380s/videos", fr); add_root(roots, &n, max, p); }
        break;
    case SK_BOOK:   /* the reader's shelf roots */
        add_root(roots, &n, max, getenv("POCKET_BOOKS_ROOT"));
        if (fr[0]) { snprintf(p, sizeof(p), "%.380s/books", fr); add_root(roots, &n, max, p);
                     snprintf(p, sizeof(p), "%.380s/Books", fr); add_root(roots, &n, max, p); }
        break;
    case SK_PHOTO:
        add_root(roots, &n, max, getenv("POCKET_PHOTOS_ROOT"));
        if (fr[0]) { snprintf(p, sizeof(p), "%.380s/photos", fr); add_root(roots, &n, max, p);
                     snprintf(p, sizeof(p), "%.380s/screenshots", fr); add_root(roots, &n, max, p); }
        break;
    case SK_FILE:
        add_root(roots, &n, max, fr);
        break;
    default: break;
    }
    return n;
}

/* ---------------- helpers ---------------- */

static const char *ext_of(const char *name) {
    const char *d = strrchr(name, '.');
    return (d && d != name && d[1]) ? d + 1 : "";
}

static int ext_in(const char *ext, const char *const *list) {
    for (; *list; ++list) if (!strcasecmp(ext, *list)) return 1;
    return 0;
}

static const char *const NOT_ROM[] = {"xml", "txt", "nfo", "png", "jpg", "jpeg", "gif", "bmp", "webp",
    "mp4", "srm", "sav", "state", "auto", "cfg", "ini", "dat", "db", "json", "log", "pdf", "htm", "html",
    "url", "lnk", "cht", "ips", "bps", "ups", "xdelta", "sh", "tmp", NULL};
static const char *const MEDIA_DIRS[] = {"media", "images", "imgs", "videos", "manuals", "snap", "snaps",
    "boxart", "covers", "screenshots", "marquees", "wheel", "downloaded_media", "thumbnails", "titles", NULL};
static const char *const VIDEO_EXT[] = {"mp4", "mkv", "avi", "mov", "webm", "m4v", "mpg", "mpeg", "ts",
    "wmv", "flv", "3gp", "ogv", NULL};
static const char *const BOOK_EXT[] = {"epub", "pdf", "cbz", "cbr", "cb7", "cbt", NULL};   /* what the reader opens */
static const char *const SYS_DIRS[] = {"bios", "saves", "states", "cores", "cheats", "overlays", "shaders",
    "thumbnails", "lost+found", "system volume information", "$recycle.bin", "portmaster", "retroarch", ".pocketos", NULL};

/* "Name (USA) [!]" -> "Name"; returns the stem when nothing is left. */
static void clean_title(const char *file, char *out, size_t cap) {
    snprintf(out, cap, "%s", file);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
    for (char *p = out + 1; *p; ++p)
        if ((p[0] == '(' || p[0] == '[') && p[-1] == ' ') { p[-1] = '\0'; break; }
}

static void stem_of(const char *file, char *out, size_t cap) {
    snprintf(out, cap, "%s", file);
    char *dot = strrchr(out, '.');
    if (dot && dot != out) *dot = '\0';
}

static int is_dir_entry(const char *dir, const struct dirent *de) {
#ifdef DT_DIR
    if (de->d_type == DT_DIR) return 1;
    if (de->d_type != DT_UNKNOWN && de->d_type != DT_LNK) return 0;
#endif
    char p[1024];
    struct stat st;
    snprintf(p, sizeof(p), "%s/%s", dir, de->d_name);
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

/* ---------------- gamelist.xml: rel path -> name ---------------- */

typedef struct { char *rel; char *name; int hidden; } gl_ent_t;
typedef struct { gl_ent_t *t; size_t cap, n; } gl_map_t;

static void gl_put(gl_map_t *m, const char *rel, const char *name, int hidden) {
    if (m->n * 2 >= m->cap) {
        size_t nc = m->cap ? m->cap * 2 : 256;
        gl_ent_t *nt = calloc(nc, sizeof(gl_ent_t));
        if (!nt) return;
        for (size_t i = 0; i < m->cap; ++i)
            if (m->t[i].rel) { size_t h = si_hash(m->t[i].rel) & (nc - 1); while (nt[h].rel) h = (h + 1) & (nc - 1); nt[h] = m->t[i]; }
        free(m->t); m->t = nt; m->cap = nc;
    }
    size_t h = si_hash(rel) & (m->cap - 1);
    while (m->t[h].rel) { if (!strcmp(m->t[h].rel, rel)) return; h = (h + 1) & (m->cap - 1); }
    m->t[h].rel = strdup(rel);
    m->t[h].name = strdup(name);
    m->t[h].hidden = hidden;
    if (!m->t[h].rel || !m->t[h].name) { free(m->t[h].rel); free(m->t[h].name); m->t[h].rel = NULL; return; }
    m->n++;
}

static const gl_ent_t *gl_get(const gl_map_t *m, const char *rel) {
    if (!m->cap) return NULL;
    size_t h = si_hash(rel) & (m->cap - 1);
    while (m->t[h].rel) { if (!strcmp(m->t[h].rel, rel)) return &m->t[h]; h = (h + 1) & (m->cap - 1); }
    return NULL;
}

static void gl_free(gl_map_t *m) {
    for (size_t i = 0; i < m->cap; ++i) { free(m->t[i].rel); free(m->t[i].name); }
    free(m->t);
    memset(m, 0, sizeof(*m));
}

/* Text between <tag> and </tag> on one line, XML entities decoded. */
static int xml_text(const char *line, const char *tag, char *out, size_t cap) {
    char open[24], close[24];
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    const char *a = strstr(line, open), *b;
    if (!a || !(b = strstr(a += strlen(open), close))) return 0;
    size_t j = 0;
    while (a < b && j + 1 < cap) {
        if (*a != '&') { out[j++] = *a++; continue; }
        static const struct { const char *e; char c; } ents[] = {{"&amp;", '&'}, {"&apos;", '\''}, {"&quot;", '"'}, {"&lt;", '<'}, {"&gt;", '>'}};
        int hit = 0;
        for (size_t k = 0; k < 5 && !hit; ++k)
            if (!strncmp(a, ents[k].e, strlen(ents[k].e))) { out[j++] = ents[k].c; a += strlen(ents[k].e); hit = 1; }
        if (!hit && a[1] == '#') { long v = strtol(a + 2, NULL, 10); out[j++] = (v > 31 && v < 127) ? (char)v : ' '; a = strchr(a, ';') ? strchr(a, ';') + 1 : a + 1; hit = 1; }
        if (!hit) out[j++] = *a++;
    }
    out[j] = '\0';
    return 1;
}

static void gl_load(const char *sysdir, gl_map_t *m) {
    char p[1024], line[2048], path[512] = "", name[256] = "";
    int hidden = 0;
    snprintf(p, sizeof(p), "%.1000s/gamelist.xml", sysdir);
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char tmp[16];
        if (strstr(line, "<game")) { path[0] = name[0] = '\0'; hidden = 0; }
        xml_text(line, "path", path, sizeof(path));
        xml_text(line, "name", name, sizeof(name));
        if (xml_text(line, "hidden", tmp, sizeof(tmp))) hidden = !strcmp(tmp, "true");
        if (strstr(line, "</game>") && path[0] && name[0])
            gl_put(m, strncmp(path, "./", 2) == 0 ? path + 2 : path, name, hidden);
    }
    fclose(f);
}

/* ---------------- walks ---------------- */

typedef struct {
    int kind, count;
    const char *root;      /* source root */
    const char *sys;       /* games: system folder name */
    const char *sysdir;    /* games: system folder path */
    gl_map_t gl;
    disc_set_t discs;      /* games: discs a playlist / sheet stands for */
    char (*typed)[SI_PATH];/* files: video / book / photo roots (those hits are listed there) */
    int ntyped[3];
    si_emit_fn emit;
    void *u;
} walk_t;

static int typed_ok(int kind, const char *n) {
    return kind == SK_VIDEO ? ext_in(ext_of(n), VIDEO_EXT) : kind == SK_BOOK ? ext_in(ext_of(n), BOOK_EXT) : open_is_photo(n);
}

/* A file under a video / book / photo root that the source lists. */
static const int TYPED[3] = {SK_VIDEO, SK_BOOK, SK_PHOTO};
static int typed_has(const walk_t *w, const char *full, const char *name) {
    for (int k = 0, at = 0; w->typed && k < 3; at += w->ntyped[k], ++k)
        for (int i = 0; i < w->ntyped[k]; ++i) {
            const char *r = w->typed[at + i];
            size_t l = strlen(r);
            if (!strncmp(full, r, l) && full[l] == '/' && typed_ok(TYPED[k], name)) return 1;
        }
    return 0;
}

static void emit_file(walk_t *w, const char *dir, const char *name, int is_dir) {
    char full[1024], disp[SI_NAME * 2], sub[SI_SUB * 2], extra[SI_NAME * 2] = "";
    snprintf(full, sizeof(full), "%s/%s", dir, name);
    const char *ext = ext_of(name);
    const char *parent = strrchr(dir, '/');
    parent = parent ? parent + 1 : dir;
    int at_root = !strcmp(dir, w->root);
    switch (w->kind) {
    case SK_GAME: {
        if (name[0] == '.' || ext_in(ext, NOT_ROM) || disc_set_has(&w->discs, full)) return;
        if (!strcasecmp(ext, "bin")) {   /* a .cue next to it is the game */
            char cue[1024]; struct stat st;
            snprintf(cue, sizeof(cue), "%.*s.cue", (int)(strlen(full) - 4), full);
            if (stat(cue, &st) == 0) return;
        }
        const gl_ent_t *g = gl_get(&w->gl, full + strlen(w->sysdir) + 1);
        if (g && g->hidden) return;
        if (g) { snprintf(disp, sizeof(disp), "%s", g->name); stem_of(name, extra, sizeof(extra)); }   /* file name matches too */
        else clean_title(name, disp, sizeof(disp));
        snprintf(sub, sizeof(sub), "%s", w->sys);
        for (char *c = sub; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
        break;
    }
    case SK_VIDEO: case SK_BOOK: case SK_PHOTO: {
        if (!typed_ok(w->kind, name)) return;
        stem_of(name, disp, sizeof(disp));
        if (w->kind == SK_BOOK) { si_book_row(full, disp, sizeof(disp), extra, sizeof(extra), sub, sizeof(sub)); break; }
        char up[12];
        snprintf(up, sizeof(up), "%.10s", ext);
        for (char *c = up; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
        if (w->kind == SK_PHOTO) snprintf(sub, sizeof(sub), "%s", parent);
        else if (at_root) snprintf(sub, sizeof(sub), "%s", up);
        else snprintf(sub, sizeof(sub), "%s \xC2\xB7 %s", up, parent);
        break;
    }
    default:   /* SK_FILE: names, folders included; not what a typed source lists */
        if (!is_dir && typed_has(w, full, name)) return;
        snprintf(disp, sizeof(disp), "%s", name);
        if (at_root) snprintf(sub, sizeof(sub), "%s", is_dir ? "Folder" : "SD1");
        else snprintf(sub, sizeof(sub), "%s%s", is_dir ? "Folder \xC2\xB7 " : "", dir + strlen(w->root) + 1);
        break;
    }
    w->emit(w->u, extra, disp, sub, full);
    w->count++;
}

static void walk_dir(walk_t *w, const char *dir, int depth, int max_depth) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && w->count < MAX_ENTRIES) {
        const char *nm = de->d_name;
        if (!strcmp(nm, ".") || !strcmp(nm, "..")) continue;
        int isd = is_dir_entry(dir, de);
        if (prefs_hide_entry(dir, nm, isd)) continue;
        if (isd) {
            if (w->kind == SK_GAME && ext_in(nm, MEDIA_DIRS)) continue;
            if (w->kind == SK_FILE && depth == 0 && ext_in(nm, SYS_DIRS)) continue;
            if (w->kind == SK_FILE) emit_file(w, dir, nm, 1);
            if (depth < max_depth) {
                char sub[1024];
                if (snprintf(sub, sizeof(sub), "%s/%s", dir, nm) < (int)sizeof(sub)) walk_dir(w, sub, depth + 1, max_depth);
            }
        } else emit_file(w, dir, nm, 0);
    }
    closedir(d);
}

/* Ports: only the top-level launch scripts are games (the folders next to them
 * hold each port's data), plus PortMaster itself, as the games shelf lists them. */
static void walk_ports(walk_t *w) {
    DIR *d = opendir(w->sysdir);
    if (!d) return;
    struct dirent *de;
    char full[1024], disp[SI_NAME * 2], sub[SI_SUB];
    snprintf(sub, sizeof(sub), "PORTS");
    while ((de = readdir(d)) != NULL && w->count < MAX_ENTRIES) {
        const char *nm = de->d_name;
        if (nm[0] == '.' || strcasecmp(ext_of(nm), "sh") || is_dir_entry(w->sysdir, de)) continue;
        snprintf(full, sizeof(full), "%s/%s", w->sysdir, nm);
        const gl_ent_t *g = gl_get(&w->gl, nm);
        if (g && g->hidden) continue;
        if (g) snprintf(disp, sizeof(disp), "%s", g->name);
        else clean_title(nm, disp, sizeof(disp));
        w->emit(w->u, "", disp, sub, full);
        w->count++;
    }
    closedir(d);
    struct stat st;
    snprintf(full, sizeof(full), "%s/PortMaster/PortMaster.sh", w->sysdir);
    if (stat(full, &st) == 0) { w->emit(w->u, "", "PortMaster", sub, full); w->count++; }
}

void si_src_walk(int kind, const char *root, si_emit_fn emit, void *u) {
    walk_t w;
    memset(&w, 0, sizeof(w));
    w.kind = kind; w.root = root; w.emit = emit; w.u = u;
    if (kind != SK_GAME) {
        if (kind == SK_FILE && (w.typed = malloc(24 * sizeof(*w.typed))) != NULL)
            for (int k = 0, at = 0; k < 3; at += w.ntyped[k], ++k) w.ntyped[k] = si_src_roots(TYPED[k], w.typed + at, 8);
        walk_dir(&w, root, 0, 8);   /* same depth as files: the files index skips what a typed source claims */
        free(w.typed);
        return;
    }
    DIR *d = opendir(root);   /* games: one system folder at a time, with its gamelist */
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && w.count < MAX_ENTRIES) {
        if (de->d_name[0] == '.' || !is_dir_entry(root, de) || prefs_hide_entry(root, de->d_name, 1)) continue;
        char sysdir[1024];
        snprintf(sysdir, sizeof(sysdir), "%s/%s", root, de->d_name);
        w.sys = de->d_name; w.sysdir = sysdir;
        gl_load(sysdir, &w.gl);
        if (!strcasecmp(de->d_name, "ports")) walk_ports(&w);
        else { si_disc_refs(sysdir, 2, &w.discs); walk_dir(&w, sysdir, 0, 2); disc_set_free(&w.discs); }
        gl_free(&w.gl);
    }
    closedir(d);
}

/* ---------------- change stamp ---------------- */

static uint64_t h64(uint64_t h, const void *p, size_t n) {
    const unsigned char *s = p;
    for (size_t i = 0; i < n; ++i) h = (h ^ s[i]) * 1099511628211ull;
    return h;
}

static uint64_t stat_hash(const char *path, int with_size) {
    struct stat st;
    uint64_t h = h64(1469598103934665603ull, path, strlen(path));
    if (stat(path, &st) != 0) return h;
    int64_t mt = (int64_t)st.st_mtime, sz = with_size ? (int64_t)st.st_size : 0;
    h = h64(h, &mt, sizeof(mt));
    return h64(h, &sz, sizeof(sz));
}

/* Order-independent sum over the folders at depth 1 and 2 (and gamelist.xml). */
static uint64_t dir_stamp(int kind, const char *dir, int depth) {
    uint64_t sum = 0;
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..") || !is_dir_entry(dir, de)) continue;
        if (prefs_hide_entry(dir, de->d_name, 1)) continue;
        char p[1024];
        snprintf(p, sizeof(p), "%s/%s", dir, de->d_name);
        sum += stat_hash(p, 0);
        if (kind == SK_GAME && depth == 0) {
            char g[1100];
            snprintf(g, sizeof(g), "%s/gamelist.xml", p);
            sum += stat_hash(g, 1);
        }
        if (depth == 0) sum += dir_stamp(kind, p, 1);
    }
    closedir(d);
    return sum;
}

uint64_t si_src_stamp(int kind) {
    char roots[8][SI_PATH];
    int n = si_src_roots(kind, roots, 8), hid = prefs_get()->show_hidden;
    uint64_t h = h64(1469598103934665603ull, &kind, sizeof(kind));
    h = h64(h, &hid, sizeof(hid));
    for (int i = 0; i < n; ++i) h = h64(h, &(uint64_t){stat_hash(roots[i], 0) + dir_stamp(kind, roots[i], 0)}, sizeof(uint64_t));
    if (kind == SK_BOOK) h = h64(h, &(uint64_t){si_book_meta_stamp()}, sizeof(uint64_t));   /* titles the shelf cached */
    return h;
}
