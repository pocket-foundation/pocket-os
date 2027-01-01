/* SPDX-License-Identifier: AGPL-3.0-only */
/* scripts/test-refresh.sh: the region of made-up Saturn discs (cheat_sat_id.c). */
#include "domains/games/achv_chd.h"
#include "domains/games/cheat_sat_id.h"
#include <stdio.h>
#include <string.h>

int achv_chd_is(const char *p) { (void)p; return 0; }
void *achv_chd_open(const char *p, uint32_t t) { (void)p; (void)t; return NULL; }
uint32_t achv_chd_first(void *d) { (void)d; return 0; }
size_t achv_chd_read(void *d, uint32_t s, void *b, size_t n) { (void)d; (void)s; (void)b; (void)n; return 0; }
void achv_chd_close(void *d) { (void)d; }

static int bad;
static void disc(const char *dir, const char *name, const char *area, int raw) {
    char p[600];
    unsigned char b[2352] = {0};
    if (raw) memset(b + 1, 0xFF, 10);
    unsigned char *d = b + (raw ? 16 : 0);
    memset(d, ' ', 0x60);
    memcpy(d, "SEGA SEGASATURN ", 16);
    memcpy(d + 0x40, area, strlen(area));
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    fwrite(b, 1, sizeof(b), f);
    fclose(f);
}
static void is(const char *dir, const char *name, const char *want) {
    char p[600];
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    const char *got = cheat_sat_region(p);
    int ok = strcmp(got, want) == 0;
    bad |= !ok;
    printf("%s %s: '%s'\n", ok ? "ok  " : "FAIL", name, got);
}

int main(int argc, char **argv) {
    const char *d = argc > 1 ? argv[1] : ".";
    char p[600];
    disc(d, "us.iso", "U", 0);
    disc(d, "track one.bin", "E", 1);
    disc(d, "jp.img", "JT", 1);
    disc(d, "all.mdf", "JTUBKAEL", 1);
    disc(d, "odd.iso", "K", 0);
    snprintf(p, sizeof(p), "%s/eu.cue", d);
    FILE *f = fopen(p, "w");
    fprintf(f, "FILE \"track one.bin\" BINARY\n  TRACK 01 MODE1/2352\n");
    fclose(f);
    is(d, "us.iso", " (USA)"); is(d, "eu.cue", " (Europe)"); is(d, "jp.ccd", " (Japan)"); is(d, "all.mds", " (USA)");
    is(d, "odd.iso", ""); is(d, "none.iso", "");
    return bad;
}
