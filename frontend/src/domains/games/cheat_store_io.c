/* SPDX-License-Identifier: AGPL-3.0-only */
/* Cheat files on the SD card: the user's .cht chain, own codes (.mine.cht),
 * the per-game state file and the global cheats.conf (docs/ux/cheats.md §8.1).
 * Snapshot runs never write (POCKETOS_SNAPSHOT_STATES=1 allows it for tests). */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/cheat_store_priv.h"
#include "core/dev_mode.h"
#include "core/fsx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char *read_all(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *b = (sz >= 0 && sz < 4L * 1024 * 1024) ? malloc((size_t)sz + 1) : NULL;
    if (b && fread(b, 1, (size_t)sz, fp) == (size_t)sz) b[sz] = '\0';
    else { free(b); b = NULL; }
    fclose(fp);
    return b;
}

/* <base>/.pocketos/cheats[/<sys>], created on demand when mk. */
static void own_dir(char *out, size_t cap, int with_sys, int mk) {
    char lt[16] = "";
    for (size_t i = 0; S.tag[i] && i + 1 < sizeof(lt); ++i) { lt[i] = (char)(S.tag[i] >= 'A' && S.tag[i] <= 'Z' ? S.tag[i] + 32 : S.tag[i]); lt[i + 1] = '\0'; }
    const char *sys = S.sys[0] ? S.sys : (lt[0] ? lt : "other");
    snprintf(out, cap, "%.220s/.pocketos", S.base[0] ? S.base : "/mnt/SD1");
    if (mk) mkdir(out, 0755);
    size_t l = strlen(out);
    snprintf(out + l, cap - l, "/cheats");
    if (mk) mkdir(out, 0755);
    if (!with_sys) return;
    l = strlen(out);
    snprintf(out + l, cap - l, "/%s", sys);
    if (mk) mkdir(out, 0755);
}

static void own_path(char *out, size_t cap, const char *ext, int mk) {
    char d[320];
    own_dir(d, sizeof(d), 1, mk);
    snprintf(out, cap, "%.320s/%.160s%s", d, S.stem, ext);
}

static int writes_ok(void) { return S.active && S.stem[0] && (!dev_snapshot_active() || getenv("POCKETOS_SNAPSHOT_STATES")); }

static int write_text(const char *path, const char *text) { return fsx_write(path, text, strlen(text), NULL, 0, 0); }

/* Same chain as before the built-in list: cheats/<sys lower>/, cheats/<TAG>/,
 * cheats/, then /mnt/SD1/cheats/<TAG>/; also the ES-DE system folder name. */
int cs_read_user_file(void) {
    char p[520], lt[16] = "";
    for (size_t i = 0; S.tag[i] && i + 1 < sizeof(lt); ++i) { lt[i] = (char)(S.tag[i] >= 'A' && S.tag[i] <= 'Z' ? S.tag[i] + 32 : S.tag[i]); lt[i + 1] = '\0'; }
    const char *base = S.base[0] ? S.base : NULL;
    for (int k = 0; k < 5; ++k) {
        p[0] = '\0';
        if (k == 0 && base && lt[0]) snprintf(p, sizeof(p), "%.200s/cheats/%.32s/%.150s.cht", base, lt, S.stem);
        if (k == 1 && base && S.tag[0]) snprintf(p, sizeof(p), "%.200s/cheats/%.32s/%.150s.cht", base, S.tag, S.stem);
        if (k == 2 && base && S.sys[0] && strcmp(S.sys, lt) != 0) snprintf(p, sizeof(p), "%.200s/cheats/%.32s/%.150s.cht", base, S.sys, S.stem);
        if (k == 3 && base) snprintf(p, sizeof(p), "%.240s/cheats/%.150s.cht", base, S.stem);
        if (k == 4 && S.tag[0]) snprintf(p, sizeof(p), "/mnt/SD1/cheats/%.32s/%.150s.cht", S.tag, S.stem);
        if (!p[0]) continue;
        char *b = read_all(p);
        if (!b) continue;
        int n = cs_parse(b, CS_FROM_SD);
        free(b);
        if (n > 0) return 1;
    }
    return 0;
}

void cs_read_mine(void) {
    char p[520];
    own_path(p, sizeof(p), ".mine.cht", 0);
    char *b = read_all(p);
    if (!b) return;
    cs_parse(b, CS_FROM_MINE);
    free(b);
}

void cs_write_mine(void) {
    if (!writes_ok()) return;
    char p[520];
    own_path(p, sizeof(p), ".mine.cht", 1);
    int n = 0;
    size_t cap = 64;
    for (int i = 0; i < S.n; ++i) if (S.e[i].from == CS_FROM_MINE) cap += strlen(S.e[i].desc) + strlen(S.e[i].code) + 96;
    char *t = malloc(cap), *w = t;
    if (!t) return;
    for (int i = 0; i < S.n; ++i) if (S.e[i].from == CS_FROM_MINE) ++n;
    w += sprintf(w, "cheats = %d\n", n);
    n = 0;
    for (int i = 0; i < S.n; ++i) {
        if (S.e[i].from != CS_FROM_MINE) continue;
        w += sprintf(w, "\ncheat%d_desc = \"%s\"\ncheat%d_code = \"%s\"\ncheat%d_enable = false\n",
                     n, S.e[i].desc, n, S.e[i].code, n);
        ++n;
    }
    if (n == 0) unlink(p);
    else write_text(p, t);
    free(t);
}

void cs_read_state(void) {
    char p[520];
    own_path(p, sizeof(p), ".state", 0);
    char *b = read_all(p);
    if (!b) return;
    size_t cap = strlen(b) + 2, used = 0;
    char *on = malloc(cap);
    for (char *line = strtok(b, "\n"); line; line = strtok(NULL, "\n")) {
        line[strcspn(line, "\r")] = '\0';
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        if (strcmp(k, "source") == 0) {
            if (strncmp(v, "builtin:", 8) == 0 && v[8]) { S.src = CS_SRC_PICK; snprintf(S.picked, sizeof(S.picked), "%s", v + 8); }
            else if (strcmp(v, "none") == 0) S.src = CS_SRC_NONE;
            else S.src = CS_SRC_AUTO;
        } else if (strcmp(k, "atstart") == 0) S.start = atoi(v) != 0;   /* up to 1.0.5 "start", 0 without anybody choosing it: not read */
        else if (strcmp(k, "ask") == 0) S.ask = atoi(v) != 0;
        else if (strcmp(k, "on") == 0 && on) {
            size_t l = strlen(v) + 1;
            memcpy(on + used, v, l); used += l;
        }
    }
    if (on) on[used] = '\0';
    free(S.pending_on);
    S.pending_on = on;
    free(b);
}

/* What the list shows as on is on in the game, also after a new start. A cheat that stops the game right at its start
 * must not do so forever: a small file says "trying" until ten seconds were played or the game was left. */
#define TRY_FRAMES 600

void cs_begin_on(void) {
    char p[520];
    own_path(p, sizeof(p), ".try", 0);
    int crashed = access(p, F_OK) == 0;
    if (!S.start || crashed) { free(S.pending_on); S.pending_on = NULL; }   /* shown as off, because they are */
    if (crashed) {
        cheat_store_ensure();
        S.dirty = 1;
        cheat_store_save_state();
        if (!S.dirty) unlink(p);
        snprintf(S.start_msg, sizeof(S.start_msg), "Cheats are off: the game stopped at its last start");
        return;
    }
    if (!S.start) return;
    cheat_store_ensure();
    int on = cheat_store_on_count();
    if (on == 0) return;
    snprintf(S.start_msg, sizeof(S.start_msg), on == 1 ? "1 cheat on from last time" : "%d cheats on from last time", on);
    if (writes_ok() && write_text(p, "1\n") == 0) S.trying = TRY_FRAMES;
}

void cs_try_end(void) {
    if (!S.trying) return;
    char p[520];
    own_path(p, sizeof(p), ".try", 0);
    unlink(p);
    S.trying = 0;
}

void cheat_store_played(void) { if (S.trying == 1) cs_try_end(); else if (S.trying) --S.trying; }

void cheat_store_save_state(void) {
    if (!S.dirty || !writes_ok() || !S.loaded) return;
    char p[520];
    own_path(p, sizeof(p), ".state", 1);
    size_t cap = 256 + sizeof(S.picked);
    for (int i = 0; i < S.n; ++i) if (S.e[i].on) cap += strlen(S.e[i].code) + strlen(S.e[i].desc) + 8;
    char *t = malloc(cap), *w = t;
    if (!t) return;
    if (S.src == CS_SRC_PICK)      w += sprintf(w, "source=builtin:%s\n", S.picked);
    else if (S.src == CS_SRC_NONE) w += sprintf(w, "source=none\n");
    else                           w += sprintf(w, "source=%s\n", S.user ? "user" : "auto");
    w += sprintf(w, "atstart=%d\nask=%d\n", S.start, S.ask);
    for (int i = 0; i < S.n; ++i)
        if (S.e[i].on && S.e[i].kind == CS_CHEAT) w += sprintf(w, "on=%s|%s\n", S.e[i].code, S.e[i].desc);
    if (write_text(p, t) == 0) S.dirty = 0;
    free(t);
}

void cs_read_conf(void) {
    char d[320], p[360];
    S.warn = 1; S.codes = 0;
    own_dir(d, sizeof(d), 0, 0);
    snprintf(p, sizeof(p), "%s/cheats.conf", d);
    char *b = read_all(p);
    if (!b) return;
    const char *w = strstr(b, "warn="), *c = strstr(b, "codes=");
    if (w) S.warn = atoi(w + 5) != 0;
    if (c) S.codes = atoi(c + 6) != 0;
    free(b);
}

void cs_write_conf(void) {
    if (!writes_ok()) return;
    char d[320], p[360], t[64];
    own_dir(d, sizeof(d), 0, 1);
    snprintf(p, sizeof(p), "%s/cheats.conf", d);
    snprintf(t, sizeof(t), "warn=%d\ncodes=%d\n", S.warn, S.codes);
    write_text(p, t);
}
