/* SPDX-License-Identifier: AGPL-3.0-only */
/* The achievements of a game as kept on the card (achv_data.h). */
#include "domains/games/achv_data.h"
#include "core/achv_account.h"
#include "core/fsx.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define MAX_ITEMS 2000

void achv_key(const char *folder, const char *path, char *out, size_t cap) {
    const char *in = NULL;
    for (const char *p = path; (p = strstr(p, "/roms/")) != NULL; ++p) in = p + 6;   /* the same on every card */
    uint64_t h = 1469598103934665603ull;
    for (const char *p = in ? in : path; *p; ++p) h = (h ^ (unsigned char)*p) * 1099511628211ull;
    snprintf(out, cap, "%.40s-%016llx", folder && folder[0] ? folder : "other", (unsigned long long)h);
}

static void path_of(const char *key, char *out, size_t cap) {
    snprintf(out, cap, "%s/games", achv_dir());
    mkdir(out, 0755);
    snprintf(out, cap, "%s/games/%s.tsv", achv_dir(), key);
}

const char *achv_pic_path(const char *badge, char *out, size_t cap) {
    char up[600];
    snprintf(up, sizeof(up), "%.560s", achv_dir());
    char *sl = strrchr(up, '/');
    if (sl) *sl = '\0';
    snprintf(out, cap, "%s/thumbs", up); mkdir(out, 0755);
    snprintf(out, cap, "%s/thumbs/achievements", up); mkdir(out, 0755);
    snprintf(out, cap, "%s/thumbs/achievements/%.11s.png", up, badge);
    return out;
}

static void plain(FILE *f, const char *s) { for (; *s; ++s) fputc((unsigned char)*s < ' ' ? ' ' : *s, f); }

int achv_data_save(const char *key, const char *user, const achv_set_t *s) {
    char p[720];
    fsx_out_t o;
    path_of(key, p, sizeof(p));
    FILE *f = fsx_begin(&o, p);
    if (!f) return -1;
    fprintf(f, "1\t%d\t%d\t%s\n", s->got, s->all, user);
    for (int i = 0; i < s->n; ++i) {
        const achv_item_t *a = &s->v[i];
        fprintf(f, "%u\t%d\t%lld\t%s\t", a->id, a->points, a->at, a->badge[0] ? a->badge : "-");
        plain(f, a->title); fputc('\t', f); plain(f, a->text); fputc('\n', f);
    }
    return fsx_commit(&o, 0);
}

static FILE *open_mine(const char *key, int *got, int *all) {
    char p[720], line[160], user[64];
    achv_acc_t a = achv_acc();
    if (!a.user[0]) return NULL;
    path_of(key, p, sizeof(p));
    FILE *f = fopen(p, "re");
    if (!f) return NULL;
    if (fgets(line, sizeof(line), f) && sscanf(line, "1\t%d\t%d\t%63[^\t\r\n]", got, all, user) == 3 && !strcmp(user, a.user) && *all > 0) return f;
    fclose(f);
    return NULL;
}

int achv_data_count(const char *key, int *got, int *all) {
    FILE *f = open_mine(key, got, all);
    if (f) fclose(f);
    return f != NULL;
}

int achv_data_load(const char *key, achv_set_t *s) {
    char line[420];
    memset(s, 0, sizeof(*s));
    FILE *f = open_mine(key, &s->got, &s->all);
    if (!f) return 0;
    for (int cap = 0; s->n < MAX_ITEMS && fgets(line, sizeof(line), f);) {
        if (s->n == cap) {
            achv_item_t *w = realloc(s->v, (size_t)(cap += 64) * sizeof(*w));
            if (!w) break;
            s->v = w;
        }
        achv_item_t *a = &s->v[s->n];
        memset(a, 0, sizeof(*a));
        if (sscanf(line, "%u\t%d\t%lld\t%11[^\t]\t%95[^\t]\t%199[^\t\r\n]", &a->id, &a->points, &a->at, a->badge, a->title, a->text) < 5) continue;
        for (const char *c = a->badge; *c; ++c) if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '_')) { a->badge[0] = '\0'; break; }
        ++s->n;
    }
    fclose(f);
    return s->n > 0;
}

void achv_data_free(achv_set_t *s) { free(s->v); memset(s, 0, sizeof(*s)); }

/* Unlocked first, the newest on top; the others stay as the site orders them. */
void achv_data_order(achv_set_t *s) {
    for (int i = 1; i < s->n; ++i) {   /* few and nearly in order: moving them one by one keeps equals in place */
        achv_item_t a = s->v[i];
        int j = i;
        for (; j > 0 && s->v[j - 1].at < a.at; --j) s->v[j] = s->v[j - 1];
        s->v[j] = a;
    }
}
