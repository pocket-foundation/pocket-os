/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_gamelist.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define GL_MAX_BYTES (4u * 1024u * 1024u)

static size_t put_utf8(unsigned long cp, char *o, size_t cap) {
    if (cp < 0x80 && cap >= 1) { o[0] = (char)cp; return 1; }
    if (cp < 0x800 && cap >= 2) { o[0] = (char)(0xC0 | (cp >> 6)); o[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000 && cap >= 3) {
        o[0] = (char)(0xE0 | (cp >> 12)); o[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[2] = (char)(0x80 | (cp & 0x3F)); return 3;
    }
    if (cp < 0x110000 && cap >= 4) {
        o[0] = (char)(0xF0 | (cp >> 18)); o[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        o[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[3] = (char)(0x80 | (cp & 0x3F)); return 4;
    }
    return 0;
}

/* Decodes entities and CDATA from s[0..n) into out (NUL-terminated, trimmed). */
static void decode(const char *s, size_t n, char *out, size_t cap) {
    size_t o = 0, i = 0;
    while (i < n && o + 1 < cap) {
        if (s[i] == '<' && n - i >= 9 && strncmp(s + i, "<![CDATA[", 9) == 0) {
            i += 9;
            while (i < n && !(n - i >= 3 && strncmp(s + i, "]]>", 3) == 0) && o + 1 < cap) out[o++] = s[i++];
            if (i < n) i += 3;
        } else if (s[i] == '&') {
            const char *semi = memchr(s + i, ';', n - i < 12 ? n - i : 12);
            size_t len = semi ? (size_t)(semi - (s + i)) : 0;
            char ch = 0;
            if (len == 4 && strncmp(s + i, "&amp", 4) == 0) ch = '&';
            else if (len == 3 && strncmp(s + i, "&lt", 3) == 0) ch = '<';
            else if (len == 3 && strncmp(s + i, "&gt", 3) == 0) ch = '>';
            else if (len == 5 && strncmp(s + i, "&quot", 5) == 0) ch = '"';
            else if (len == 5 && strncmp(s + i, "&apos", 5) == 0) ch = '\'';
            if (ch) { out[o++] = ch; i += len + 1; }
            else if (len > 2 && s[i + 1] == '#') {
                unsigned long cp = (s[i + 2] == 'x' || s[i + 2] == 'X') ? strtoul(s + i + 3, NULL, 16) : strtoul(s + i + 2, NULL, 10);
                size_t w = cp ? put_utf8(cp, out + o, cap - 1 - o) : 0;
                if (w) { o += w; i += len + 1; } else out[o++] = s[i++];
            } else out[o++] = s[i++];
        } else out[o++] = s[i++];
    }
    out[o] = '\0';
    size_t a = 0;
    while (out[a] && isspace((unsigned char)out[a])) ++a;
    while (o > a && isspace((unsigned char)out[o - 1])) --o;
    memmove(out, out + a, o - a);
    out[o - a] = '\0';
}

/* Finds <tag>...</tag> inside the NUL-terminated block; 1 if present. */
static int field(const char *blk, const char *tag, char *out, size_t cap) {
    char open[24], close[24];
    snprintf(open, sizeof(open), "<%s>", tag);
    snprintf(close, sizeof(close), "</%s>", tag);
    const char *s = strstr(blk, open);
    if (!s) return 0;
    s += strlen(open);
    const char *e = strstr(s, close);
    if (!e) return 0;
    decode(s, (size_t)(e - s), out, cap);
    return 1;
}

static int truthy(const char *s) { return !strcasecmp(s, "true") || !strcmp(s, "1") || !strcasecmp(s, "yes"); }

static void parse_game(char *blk, gamelist_cb cb, void *ud) {
    gamelist_entry_t e;
    char tmp[40];
    memset(&e, 0, sizeof(e));
    if (!field(blk, "path", e.path, sizeof(e.path)) || !e.path[0]) return;
    field(blk, "name", e.name, sizeof(e.name));
    if (!field(blk, "cover", e.image, sizeof(e.image)) || !e.image[0])
        if (!field(blk, "image", e.image, sizeof(e.image)) || !e.image[0])
            if (!field(blk, "thumbnail", e.image, sizeof(e.image)) || !e.image[0])
                field(blk, "marquee", e.image, sizeof(e.image));
    if (field(blk, "genre", e.genre, sizeof(e.genre))) {   /* "Action / Platform" -> "action" */
        size_t k = strcspn(e.genre, "/,;");
        while (k > 0 && e.genre[k - 1] == ' ') --k;
        e.genre[k] = '\0';
        for (char *p = e.genre; *p; ++p) *p = (char)tolower((unsigned char)*p);
    }
    field(blk, "developer", e.dev, sizeof(e.dev));
    field(blk, "publisher", e.pub, sizeof(e.pub));
    field(blk, "players", e.players, sizeof(e.players));
    if (field(blk, "releasedate", tmp, sizeof(tmp)) && isdigit((unsigned char)tmp[0]) && strlen(tmp) >= 4) {
        e.year = (tmp[0] - '0') * 1000 + (tmp[1] - '0') * 100 + (tmp[2] - '0') * 10 + (tmp[3] - '0');
        if (e.year < 1950 || e.year > 2100) e.year = 0;
    }
    if (field(blk, "favorite", tmp, sizeof(tmp))) e.favorite = truthy(tmp);
    if (field(blk, "hidden", tmp, sizeof(tmp))) e.hidden = truthy(tmp);
    if (field(blk, "playcount", tmp, sizeof(tmp))) { e.playcount = atoi(tmp); if (e.playcount < 0) e.playcount = 0; }
    if (field(blk, "lastplayed", tmp, sizeof(tmp))) {
        for (const char *p = tmp; *p; ++p) if (isdigit((unsigned char)*p)) e.lastplayed = e.lastplayed * 10 + (unsigned)(*p - '0');
    }
    cb(&e, ud);
}

int games_gamelist_parse(const char *file, gamelist_cb cb, void *ud) {
    FILE *f = fopen(file, "rb");
    if (!f) return -1;
    char *buf = malloc(GL_MAX_BYTES + 1);
    if (!buf) { fclose(f); return -1; }
    size_t n = fread(buf, 1, GL_MAX_BYTES, f);
    fclose(f);
    buf[n] = '\0';
    int count = 0;
    char *p = buf;
    for (;;) {
        char *g = strstr(p, "<game");
        if (!g) break;
        char c = g[5];
        if (c != '>' && !isspace((unsigned char)c)) { p = g + 5; continue; }
        char *start = strchr(g, '>');
        if (!start) break;
        ++start;
        char *end = strstr(start, "</game>");
        if (!end) break;
        *end = '\0';
        parse_game(start, cb, ud);
        ++count;
        p = end + 7;
    }
    free(buf);
    return count;
}
