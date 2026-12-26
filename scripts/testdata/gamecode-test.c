/* SPDX-License-Identifier: AGPL-3.0-only */
/* The cases of scripts/test-gamecode.sh; with a core and a game it asks that core instead. */
#include "domains/games/games_code.h"
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static int bad;
static void want(const char *what, const char *code) { if (strcmp(games_code(), code)) { printf("FAIL  %s: \"%s\", not \"%s\"\n", what, games_code(), code); bad = 1; } }
static void file(const char *sys, const char *f, const char *code) { games_code_begin(sys); games_code_file(f); want(f, code); }
static void line(const char *sys, const char *l, const char *code) { games_code_begin(sys); games_code_line(l); want(l, code); }
static _Bool env(unsigned c, void *d) {
    if (games_code_env(c, d)) return 1;
    if (c == 9 || c == 31) { *(const char **)d = "/tmp"; return 1; }
    return c == 10;
}
static void v(const void *p, unsigned w, unsigned h, size_t z) { (void)p; (void)w; (void)h; (void)z; }
static size_t ab(const int16_t *p, size_t n) { (void)p; return n; }
static void as(int16_t a, int16_t b) { (void)a; (void)b; }
static void ip(void) {}
static int16_t is(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }
struct gi { const char *path; const void *data; size_t size; const char *meta; };
#define F(t, n) ((t)dlsym(h, "retro_" n))
int main(int c, char **a) {
    if (c == 4) {   /* core system game */
        void *h = dlopen(a[1], RTLD_NOW);
        if (!h) { puts(dlerror()); return 1; }
        games_code_begin(a[2]);
        F(void (*)(void *), "set_environment")(env); F(void (*)(void *), "set_video_refresh")(v); F(void (*)(void *), "set_audio_sample")(as);
        F(void (*)(void *), "set_audio_sample_batch")(ab); F(void (*)(void *), "set_input_poll")(ip); F(void (*)(void *), "set_input_state")(is);
        F(void (*)(void), "init")();
        struct gi g = {a[3], 0, 0, 0};
        int ok = F(_Bool (*)(const struct gi *), "load_game")(&g);
        printf("loaded %d, code \"%s\"\n", ok, games_code());
        fflush(stdout);
        return 0;
    }
    file("gba", "good.gba", "AGB-ZZ9E"); file("gba", "none.gba", ""); file("gbc", "good.gbc", "CGB-BZZE"); file("gb", "none.gb", "");
    file("megadrive", "good.md", "T-99999-00"); file("genesis", "none.md", ""); file("snes", "good.sfc", "SNS-ZZ"); file("snes", "old.sfc", "SNS-ZZ"); file("snes", "none.sfc", "");
    file("psp", "good.iso", "ZZZZ-12345"); file("psp", "cut.iso", ""); file("nes", "good.gba", ""); file("gba", "not there", "");
    line("psx", "CD-ROM ID: SLUS99999\n", "SLUS-99999"); line("psx", "CD-ROM ID: \n", ""); line("psx", "CD-ROM ID: SL", ""); line("psx", "CD-ROM ID: ../../etc", "");
    line("dreamcast", "Game ID is [T-9999N   ]", "T-9999N"); line("dreamcast", "Game ID is [", ""); line("dreamcast", "Game ID is [aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa]", ""); line("gba", "CD-ROM ID: SLUS99999", "");
    games_code_begin("gba"); want("a new game forgets the last one", "");
    puts(bad ? "FAILED" : "ALL PASSED");
    return bad;
}
