/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/disc_refs.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define REF_MAX_BYTES 65536   /* a playlist or cue sheet bigger than this is not one */

void disc_path_norm(char *p) {
    for (char *c = p; *c; ++c) if (*c == '\\') *c = '/';
    int abs = p[0] == '/';
    char *seg[128];
    int n = 0;
    for (char *s = p + abs, *e; *s; s = e) {
        e = strchr(s, '/');
        if (e) *e++ = '\0'; else e = s + strlen(s);
        if (!*s || !strcmp(s, ".")) continue;
        if (!strcmp(s, "..")) {
            if (n > 0 && strcmp(seg[n - 1], "..")) --n;
            else if (!abs && n < 128) seg[n++] = s;   /* a relative path keeps leading ".." */
            continue;
        }
        if (n < 128) seg[n++] = s;
    }
    /* rebuild in place: segments only move left, so memmove is safe */
    char *o = p;
    if (abs) *o++ = '/';
    for (int i = 0; i < n; ++i) {
        size_t l = strlen(seg[i]);
        memmove(o, seg[i], l);
        o += l;
        if (i + 1 < n) *o++ = '/';
    }
    *o = '\0';
}

int disc_ref_join(const char *file, const char *rel, char *out, size_t cap) {
    int abs = rel[0] == '/' || rel[0] == '\\';
    const char *sl = strrchr(file, '/');
    int dl = sl ? (int)(sl - file) : 0;
    int w = abs ? snprintf(out, cap, "%s", rel) : snprintf(out, cap, "%.*s/%s", dl, file, rel);
    if (w < 0 || (size_t)w >= cap) { if (cap) out[0] = '\0'; return -1; }
    disc_path_norm(out);
    return 0;
}

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *b = malloc(REF_MAX_BYTES + 1);
    if (b) b[fread(b, 1, REF_MAX_BYTES, f)] = '\0';
    fclose(f);
    return b;
}

/* Next line of buf (CR / LF / CRLF), trimmed; NULL at the end. */
static char *next_line(char **cur) {
    char *s = *cur;
    if (!s || !*s) return NULL;
    char *e = s + strcspn(s, "\r\n");
    *cur = *e ? e + 1 : e;
    *e = '\0';
    while (*s == ' ' || *s == '\t') ++s;
    for (char *t = s + strlen(s); t > s && (t[-1] == ' ' || t[-1] == '\t'); ) *--t = '\0';
    return s;
}

int disc_m3u_each(const char *m3u, disc_ref_fn fn, void *ud) {
    char *b = slurp(m3u);
    if (!b) return -1;
    char *cur = b;
    if ((unsigned char)cur[0] == 0xEF && (unsigned char)cur[1] == 0xBB && (unsigned char)cur[2] == 0xBF) cur += 3;
    int n = 0;
    for (char *line; (line = next_line(&cur)) != NULL; ) {
        if (!*line || *line == '#') continue;
        char *bar = strchr(line, '|');   /* "disc.chd|Disc 2" */
        if (bar) { *bar = '\0'; for (char *t = bar; t > line && (t[-1] == ' ' || t[-1] == '\t'); ) *--t = '\0'; }
        if (!*line) continue;
        char full[1024];
        if (disc_ref_join(m3u, line, full, sizeof(full)) != 0) continue;
        fn(full, ud);
        ++n;
    }
    free(b);
    return n;
}

int disc_cue_each(const char *cue, disc_ref_fn fn, void *ud) {
    char *b = slurp(cue);
    if (!b) return -1;
    char *cur = b;
    if ((unsigned char)cur[0] == 0xEF && (unsigned char)cur[1] == 0xBB && (unsigned char)cur[2] == 0xBF) cur += 3;
    int n = 0;
    for (char *line; (line = next_line(&cur)) != NULL; ) {
        if (strncasecmp(line, "FILE", 4) != 0 || !isspace((unsigned char)line[4])) continue;
        char *q1 = strchr(line, '"'), *q2 = q1 ? strchr(q1 + 1, '"') : NULL, *name;
        if (q2) { *q2 = '\0'; name = q1 + 1; }
        else {   /* FILE name.bin BINARY (unquoted) */
            name = line + 5;
            while (*name == ' ' || *name == '\t') ++name;
            char *sp = strrchr(name, ' ');
            if (sp) *sp = '\0';
        }
        char full[1024];
        if (!*name || disc_ref_join(cue, name, full, sizeof(full)) != 0) continue;
        fn(full, ud);
        ++n;
    }
    free(b);
    return n;
}

unsigned disc_path_hash(const char *s) {
    unsigned h = 2166136261u;
    for (; *s; ++s) { h ^= (unsigned char)tolower((unsigned char)*s); h *= 16777619u; }
    return h;
}

void disc_set_add(disc_set_t *s, const char *path) {
    if (disc_set_has(s, path)) return;
    if ((s->n + 1) * 2 > s->cap) {
        size_t nc = s->cap ? s->cap * 2 : 64;
        char **nt = calloc(nc, sizeof(char *));
        if (!nt) return;
        for (size_t i = 0; i < s->cap; ++i) {
            if (!s->t[i]) continue;
            size_t h = disc_path_hash(s->t[i]) & (nc - 1);
            while (nt[h]) h = (h + 1) & (nc - 1);
            nt[h] = s->t[i];
        }
        free(s->t);
        s->t = nt; s->cap = nc;
    }
    size_t h = disc_path_hash(path) & (s->cap - 1);
    while (s->t[h]) h = (h + 1) & (s->cap - 1);
    if ((s->t[h] = strdup(path)) != NULL) s->n++;
}

int disc_set_has(const disc_set_t *s, const char *path) {
    if (!s->cap) return 0;
    size_t h = disc_path_hash(path) & (s->cap - 1);
    for (; s->t[h]; h = (h + 1) & (s->cap - 1))
        if (!strcasecmp(s->t[h], path)) return 1;
    return 0;
}

void disc_set_free(disc_set_t *s) {
    for (size_t i = 0; i < s->cap; ++i) free(s->t[i]);
    free(s->t);
    s->t = NULL; s->cap = s->n = 0;
}
