/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* The trash of a card, storage side (core/trash.h): move in, list, put back. trash_age.c removes. */
#include "core/trash.h"
#include "core/dev_mode.h"
#include "core/fsx.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int read_only(void) { return dev_snapshot_active() && !getenv("POCKETOS_SNAPSHOT_STATES"); }

const char *trash_card(int i) {
    const char *e = getenv(i ? "POCKET_SD2_ROOT" : "POCKET_FILES_ROOT");
    return e && e[0] ? e : i ? "/mnt/SD2" : "/mnt/SD1";
}

static void join(char *o, size_t c, const char *a, const char *b) {   /* "" when it doesn't fit */
    size_t la = strlen(a);
    int n = snprintf(o, c, "%s%s%s", a, la && a[la - 1] == '/' ? "" : "/", b);
    if (n < 0 || (size_t)n >= c) o[0] = '\0';
}

void trash_dir(const char *card, char *out, size_t cap) { snprintf(out, cap, "%s/.pocketos/trash", card); }

static void index_path(const char *card, char *out, size_t cap) { snprintf(out, cap, "%s/.pocketos/trash/index.tsv", card); }

static int mkdirs(const char *path) {   /* mkdir -p */
    char p[TRASH_PATH];
    str_copy(p, sizeof(p), path);
    for (char *s = p + 1; *s; ++s) {
        if (*s != '/') continue;
        *s = '\0';
        if (mkdir(p, 0755) != 0 && errno != EEXIST) return -1;
        *s = '/';
    }
    return (mkdir(p, 0755) == 0 || errno == EEXIST) ? 0 : -1;
}

int trash_load(const char *card, trash_item_t **out) {
    *out = NULL;
    char ip[TRASH_PATH], tdir[TRASH_PATH], line[TRASH_PATH + TRASH_NAME + 64];
    index_path(card, ip, sizeof(ip));
    trash_dir(card, tdir, sizeof(tdir));
    FILE *f = fopen(ip, "r");
    if (!f) return 0;
    int n = 0, cap = 0;
    trash_item_t *v = NULL;
    while (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        char *id = line, *t = strchr(id, '\t'), *dir = t ? strchr(t + 1, '\t') : NULL, *nm = dir ? strchr(dir + 1, '\t') : NULL;
        if (!nm) continue;
        *t++ = '\0'; *dir++ = '\0'; *nm++ = '\0';
        char held[TRASH_PATH]; struct stat st;
        if (snprintf(held, sizeof(held), "%s/%s/%s", tdir, id, nm) >= (int)sizeof(held) || lstat(held, &st) != 0) continue;
        if (n == cap) {
            int nc = cap ? cap * 2 : 32;
            trash_item_t *g = realloc(v, (size_t)nc * sizeof(*g));
            if (!g) break;
            v = g; cap = nc;
        }
        trash_item_t *it = &v[n++];
        memset(it, 0, sizeof(*it));
        str_copy(it->id, sizeof(it->id), id);
        it->when = (time_t)strtoll(t, NULL, 10);
        str_copy(it->orig, sizeof(it->orig), dir);
        str_copy(it->name, sizeof(it->name), nm);
        it->is_dir = S_ISDIR(st.st_mode);
    }
    fclose(f);
    *out = v;
    return n;
}

/* Index lines whose box is still there: "3 items" in Files' drive list. */
int trash_count(const char *card) {
    char ip[TRASH_PATH], tdir[TRASH_PATH], box[TRASH_PATH + 40], line[TRASH_PATH + TRASH_NAME + 64];
    index_path(card, ip, sizeof(ip));
    trash_dir(card, tdir, sizeof(tdir));
    FILE *f = fopen(ip, "r");
    if (!f) return 0;
    int n = 0;
    while (fgets(line, sizeof(line), f)) {
        char *t = strchr(line, '\t');
        if (!t) continue;
        *t = '\0';
        if (snprintf(box, sizeof(box), "%s/%s", tdir, line) < (int)sizeof(box) && access(box, F_OK) == 0) ++n;
    }
    fclose(f);
    return n;
}

void trash_save(const char *card, const trash_item_t *v, int n) {
    if (read_only()) return;
    char ip[TRASH_PATH];
    index_path(card, ip, sizeof(ip));
    if (n == 0) { remove(ip); return; }
    fsx_out_t o;
    FILE *f = fsx_begin(&o, ip);
    if (!f) return;
    for (int i = 0; i < n; ++i) fprintf(f, "%s\t%lld\t%s\t%s\n", v[i].id, (long long)v[i].when, v[i].orig, v[i].name);
    fsx_commit(&o, 1);
}

/* Not for the trash itself, anything holding it (.pocketos), or a path off the card. */
int trash_usable(const char *card, const char *dir, const char *name) {
    char tdir[TRASH_PATH], full[TRASH_PATH];
    trash_dir(card, tdir, sizeof(tdir));
    join(full, sizeof(full), dir, name);
    size_t cl = strlen(card), fl = strlen(full), tl = strlen(tdir);
    if (!full[0] || strncmp(full, card, cl) != 0 || (full[cl] != '/' && card[cl - 1] != '/')) return 0;
    if (!strncmp(full, tdir, tl) && (full[tl] == '/' || !full[tl])) return 0;   /* inside the trash */
    if (!strncmp(tdir, full, fl) && tdir[fl] == '/') return 0;                  /* holds the trash */
    return 1;
}

int trash_move(const char *card, const char *dir, const char *name) {
    if (read_only()) return 0;
    char tdir[TRASH_PATH], box[TRASH_PATH], src[TRASH_PATH], dst[TRASH_PATH], ip[TRASH_PATH];
    trash_dir(card, tdir, sizeof(tdir));
    if (mkdirs(tdir) != 0) return -1;
    static unsigned seq;
    time_t now = time(NULL);
    char id[32];
    for (int tries = 0;; ++tries) {
        snprintf(id, sizeof(id), "%lld-%u", (long long)now, seq++);
        if (snprintf(box, sizeof(box), "%s/%s", tdir, id) >= (int)sizeof(box)) return -1;
        if (mkdir(box, 0755) == 0) break;
        if (errno != EEXIST || tries > 64) return -1;
    }
    join(src, sizeof(src), dir, name);
    join(dst, sizeof(dst), box, name);
    if (!src[0] || !dst[0] || rename(src, dst) != 0) { rmdir(box); return -1; }
    index_path(card, ip, sizeof(ip));
    FILE *f = fopen(ip, "a");
    int ok = f && fprintf(f, "%s\t%lld\t%s\t%s\n", id, (long long)now, dir, name) > 0;
    if (f) ok = (fclose(f) == 0) && ok;
    if (!ok) {   /* not in the list = could never be put back: undo the move */
        if (rename(dst, src) == 0) rmdir(box);
        return -1;
    }
    return 0;
}

void trash_sync(const char *card) {
    char ip[TRASH_PATH];
    if (read_only()) return;
    index_path(card, ip, sizeof(ip));
    FILE *f = fopen(ip, "a");
    if (!f) return;
    fsync(fileno(f));
    fclose(f);
}

/* "name (2).ext" .. until free; folders keep the whole name. */
static void free_name(const char *dir, const char *name, int is_dir, char *out, size_t cap) {
    char p[TRASH_PATH]; struct stat st;
    str_copy(out, cap, name);
    join(p, sizeof(p), dir, out);
    if (lstat(p, &st) != 0) return;
    const char *dot = is_dir ? NULL : strrchr(name, '.');
    if (dot == name) dot = NULL;
    int stem = dot ? (int)(dot - name) : (int)strlen(name);
    for (int k = 2; k < 1000; ++k) {
        snprintf(out, cap, "%.*s (%d)%s", stem, name, k, dot ? dot : "");
        join(p, sizeof(p), dir, out);
        if (lstat(p, &st) != 0) return;
    }
}

int trash_restore(const char *card, const trash_item_t *it, char *as, size_t cap) {
    str_copy(as, cap, it->name);
    if (read_only()) return 0;
    char tdir[TRASH_PATH], src[TRASH_PATH], dst[TRASH_PATH], box[TRASH_PATH];
    trash_dir(card, tdir, sizeof(tdir));
    snprintf(box, sizeof(box), "%s/%s", tdir, it->id);
    join(src, sizeof(src), box, it->name);
    if (mkdirs(it->orig) != 0) return -1;   /* its folder was removed since: made again */
    free_name(it->orig, it->name, it->is_dir, as, cap);
    join(dst, sizeof(dst), it->orig, as);
    if (!src[0] || !dst[0] || rename(src, dst) != 0) return -1;
    rmdir(box);
    return 0;
}
