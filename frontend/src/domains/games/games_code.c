/* SPDX-License-Identifier: AGPL-3.0-only */
/* The maker's code of the running game (games_code.h). Everything read is checked: a file without a proper code shows none. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_code.h"
#include "domains/games/cheat_psp_id.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define ENV_LOG 27          /* RETRO_ENVIRONMENT_GET_LOG_INTERFACE */
#define LOG_WARN 2          /* RETRO_LOG_WARN */
struct log_cb { void (*log)(int level, const char *fmt, ...); };

static char g_code[24], g_sys[24];

const char *games_code(void) { return g_code; }

void games_code_begin(const char *system) {
    g_code[0] = '\0';
    snprintf(g_sys, sizeof(g_sys), "%s", system ? system : "");
}

static int is(const char *s) { return !strcmp(g_sys, s); }

/* n capitals and digits, the first `alpha` of them letters. */
static int word(const char *s, int n, int alpha) {
    for (int i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (i < alpha ? !isupper(c) : !(isupper(c) || isdigit(c))) return 0;
    }
    return 1;
}

/* "SLUS00594" -> "SLUS-00594" */
static void disc_code(const char *s) {
    char u[10];
    for (int i = 0; i < 9; ++i) { if (!s[i]) return; u[i] = (char)toupper((unsigned char)s[i]); }
    u[9] = '\0';
    for (int i = 4; i < 9; ++i) if (!isdigit((unsigned char)u[i])) return;
    if (word(u, 4, 4)) snprintf(g_code, sizeof(g_code), "%.4s-%.5s", u, u + 4);
}

void games_code_line(const char *line) {
    const char *p;
    if (is("psx") && (p = strstr(line, "CD-ROM ID: "))) disc_code(p + 11);
    else if (is("dreamcast") && (p = strstr(line, "Game ID is ["))) {
        char id[16];
        size_t n = strcspn(p += 12, "]");
        while (n > 0 && p[n - 1] == ' ') --n;
        if (n < 3 || n >= sizeof(id)) return;
        for (size_t i = 0; i < n; ++i) if (!isalnum((unsigned char)p[i]) && p[i] != '-') return;
        snprintf(g_code, sizeof(g_code), "%.*s", (int)n, p);
    }
}

static void core_log(int level, const char *fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    games_code_line(b);
    if (level >= LOG_WARN) fputs(b, stderr);
}

/* Only these two are asked to talk: the others write to the log themselves, as before. They are told
 * "none" in so many words: Handy (Lynx) never looks at the answer and calls whatever is in there. */
int games_code_env(unsigned cmd, void *data) {
    if (cmd != ENV_LOG || !data) return 0;
    int talk = is("psx") || is("dreamcast");
    ((struct log_cb *)data)->log = talk ? core_log : NULL;
    return talk;
}

static int get(FILE *f, long at, char *out, size_t n) { return fseek(f, at, SEEK_SET) == 0 && fread(out, 1, n, f) == n; }

/* "GM 00001009-00", "GM T-12345 -00": the number without its kind. */
static void mega(FILE *f) {
    char h[16], id[12];
    if (!get(f, 0x100, h, 4) || memcmp(h, "SEGA", 4) != 0 || !get(f, 0x180, h, 14)) return;
    if (!word(h, 2, 2) || h[2] != ' ') return;
    size_t n = 0;
    for (int i = 3; i < 14; ++i) {
        unsigned char c = (unsigned char)h[i];
        if (c == ' ' || c == '\0') continue;
        if (!isalnum(c) && c != '-') return;
        id[n++] = (char)c;
    }
    id[n] = '\0';
    if (n >= 5) snprintf(g_code, sizeof(g_code), "%s", id);
}

/* The header sits at the end of the first 32 or 64 KB, after 512 more bytes in old dumps. */
static void snes(FILE *f) {
    char h[64];
    fseek(f, 0, SEEK_END);
    long skip = ftell(f) % 1024 == 512 ? 512 : 0;
    for (int hi = 0; hi < 2; ++hi) {
        if (!get(f, skip + (hi ? 0xFFB0 : 0x7FB0), h, sizeof(h)) || (unsigned char)h[0x2A] != 0x33) continue;
        const unsigned char *u = (const unsigned char *)h;
        if (((u[0x2C] | u[0x2D] << 8) ^ (u[0x2E] | u[0x2F] << 8)) != 0xFFFF) continue;   /* checksum and its opposite */
        int n = word(h + 2, 4, 0) ? 4 : word(h + 2, 2, 0) && h[4] == ' ' && h[5] == ' ' ? 2 : 0;
        if (n) { snprintf(g_code, sizeof(g_code), "SNS-%.*s", n, h + 2); return; }
    }
}

void games_code_file(const char *path) {
    char h[16], id[16];
    if (!path || !path[0] || g_code[0]) return;
    if (is("psp")) {   /* "ulus 10041" */
        if (cheat_psp_id(path, id, sizeof(id)) && strlen(id) == 10) { memmove(id + 4, id + 5, 6); disc_code(id); }
        return;
    }
    int md = is("megadrive") || is("genesis"), sn = is("snes"), gb = is("gb") || is("gbc") || is("gba");
    FILE *f = md || sn || gb ? fopen(path, "rb") : NULL;
    if (!f) return;
    if (md) mega(f);
    else if (sn) snes(f);
    else if (is("gba") && get(f, 0xAC, h, 7) && (unsigned char)h[6] == 0x96 && word(h, 4, 1)) snprintf(g_code, sizeof(g_code), "AGB-%.4s", h);
    else if (get(f, 0x13F, h, 13) && (h[4] & 0x80) && h[12] == 0x33 && word(h, 4, 1)) snprintf(g_code, sizeof(g_code), "CGB-%.4s", h);
    fclose(f);
}
