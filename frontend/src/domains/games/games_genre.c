/* SPDX-License-Identifier: AGPL-3.0-only */
/* The kinds of games: words and symbols (games_genre.h). */
#include "domains/games/games_genre.h"

#include <string.h>

/* The first word found decides, so the narrow ones come first: "action rpg" is role-playing. */
static const struct { const char *word; signed char g; } WORD[] = {
    {"role", GENRE_RPG}, {"rpg", GENRE_RPG}, {"puzzle", GENRE_PUZZLE}, {"maze", GENRE_PUZZLE}, {"platform", GENRE_PLATFORM},
    {"beat", GENRE_FIGHTING}, {"fight", GENRE_FIGHTING}, {"wrestl", GENRE_FIGHTING}, {"shoot", GENRE_SHOOTER}, {"gun", GENRE_SHOOTER},
    {"fps", GENRE_SHOOTER}, {"rac", GENRE_RACING}, {"driving", GENRE_RACING}, {"sport", GENRE_SPORTS}, {"fishing", GENRE_SPORTS},
    {"hunting", GENRE_SPORTS}, {"strateg", GENRE_STRATEGY}, {"tactic", GENRE_STRATEGY}, {"simul", GENRE_SIMULATION},
    {"casual", GENRE_CASUAL}, {"pinball", GENRE_CASUAL}, {"party", GENRE_CASUAL}, {"quiz", GENRE_CASUAL}, {"trivia", GENRE_CASUAL},
    {"board", GENRE_CASUAL}, {"card", GENRE_CASUAL}, {"casino", GENRE_CASUAL}, {"music", GENRE_CASUAL}, {"action", GENRE_ACTION},
    {"adventure", GENRE_ACTION}, {"stealth", GENRE_ACTION}, {"survival", GENRE_ACTION},
};

int games_genre_of(const game_rom_t *rom) {
    for (size_t i = 0; rom->genre && i < sizeof(WORD) / sizeof(WORD[0]); ++i) if (strstr(rom->genre, WORD[i].word)) return WORD[i].g;
    return GENRE_NONE;
}

static const char *const MANY[GENRE_COUNT] = {"role-playing games", "platform games", "action games", "strategy games", "puzzle games", "shooters",
                                              "fighting games", "racing games", "sports games", "simulation games", "casual games"};
static const char *const ONE[GENRE_COUNT] = {"a role-playing game", "a platform game", "an action game", "a strategy game", "a puzzle game", "a shooter",
                                             "a fighting game", "a racing game", "a sports game", "a simulation game", "a casual game"};
const char *games_genre_many(int g) { return g >= 0 && g < GENRE_COUNT ? MANY[g] : ""; }
const char *games_genre_one(int g) { return g >= 0 && g < GENRE_COUNT ? ONE[g] : ""; }

/* Phosphor Icons, fill (MIT): magic-wand, stairs, sword, castle-turret, puzzle-piece, crosshair, hand-fist, flag-checkered,
 * soccer-ball, plant, dice. SIDE x SIDE, one digit 0-F for how much of a pixel is covered; a small letter after it says how
 * often it comes (b = 2). */
#define SIDE 36
static const char *const MASK[GENRE_COUNT] = {
    /* rpg */
    "0z0z0z1Bb10n8ED60n5Fb50mBFd80m5Fb50lBFbEFc70l5Fb50kBFbE36Fc70g1BFhB10fBFbE30b6Fc50f4Fj40eBFbE20d6FbE0g7BbDFbDBb70eBFbE20e1DFE0j5Fb50gBFbE20e1DFb90j5Fb"
    "50fBFcE20d1DFbA0k4Fb40eBFeD20b2DFbA0m7b0eBFgD2bDFbA0tBFiDbFbA0tBFmA0tBFmA0tBFmA0e310mBFmA0e8FD0lBFmB0fAFb0kBFmB0gAFb0jAFmA0e34bBFb4c10eBFmB0e8FiC0dBFm"
    "B0f8FiD0cBFmA0h4cBFb4c10bBFmB0lAFb0eBFmB0mAFb0d9FmA0f3D70e8FD0dEFlB0gAFb0f410dEFkB0f24BFb430j7FjA0f3Fg70j7FhB0g3Fg80k7FfB0i34BFb4b0m7FdB0lAFb0p6EF80m4"
    "D80z0z0z0f",
    /* plat */
    "0z0z0z0z0z0z0z0z0z0g6EFh80yCFj0yCFj0yCFj0yCFj0yCFj0yCFj0q9BgEFj0p3Fs0p3Fs0p3Fs0p3Fs0p3Fs0p3Fs0h178f9Fs0h9FzF0h9FzF0h9FzF0h9FzF0h9FzF0h9FzF278fCFzFDFzF"
    "iBFzFhB0z0z0z0z0z0z0z0z0h",
    /* act */
    "0u3CFkE60t1EFn0tCFo0s8Fc40iEFb0r4Fc70jEFb0q2EFbA0kEFb0qCFbD10kEFb0p9Fc20lEFb0o5Fc50mEFb0n2EFb90nEFb0m1CFbC0e8A20gEFb0m9FbE20dAFbB0gEFb0l6Fc40dAFc80f4F"
    "c0d4CEA10b3Fc70dAFc90f8FcD0c5FdC1bDFbB0d9Fc90e1BFcD30b4FfCAFbD10c9Fc90e3DFcB10cEFj30c9Fc90e7Fd70d2Fj60c9Fc80d1AFcE40fFjD109Fc80d2DFcB10g7FjD9Fc80d5EFc"
    "80j9Fm70d8FcE40l9Fk80c1CFcC20n9FjD204EFc90qAFjD8FcE50q2EFnC20q3EFnA0r3EFoD10p3EFqC0o3EFs90m2EFiE8FiD0mCFiE306FhB0mFiE30c6Fg30mCFgE40e6FdE40n3EFf40g5Fb"
    "D30p4Fe40i2410r4CFC40z0c",
    /* strat */
    "0c8DFd70d2CFdC20d8FdD80e7Fg10c9Ff80c1Fg70dBFg10c9Ff90c1FgB0dDFg10c9Ff90c1FgD0dDFg10c9Ff90c1FgD0dDFg54cBFfA4c5FgD0dDFzFdD0dDFzFdD0dDFzFdD0dDFzFdD0dDFzF"
    "dD0dCFzFdB0d5FzFd50e7FzFb70g7Fz70iEFxE0jEFxE0jEFxE0jEFxE0jEFxE0jEFxE0jEFjE9bEFjE0jEFiD20b2DFiE0jEFi60d6FiE0jEFi20d2FiE0jEFi20d2FiE0jEFi20d2FiE0jEFi20d"
    "2FiE0jEFi20d2FiE0jEFi20d2FiE0jEFi20d2FiE0jEFi20d2FiE0jEFi20d2FiE0fAFzFfA03FzFh30AFzFfA0",
    /* puz */
    "0t130z0f6DFcB30z01BFg70z9Fi40x3FjD0x6Fk10w9Fk40o18BfEFkCBf60hDFzF90f4FzFbE0f5FzFc0f5FzFc0f5FzFc0f5FzFc0f5FzFc0c27ACFzFc0b7FzFfE09FzFbD74b94bFzFbC10eAF"
    "zFb20fDFzFC0gEFzFB0gBFzFE0g9FzFb60f2EFzFE40f4EFzFbA8bE70b19EFzFe0e28FzFc0f5FzFc0f5FzFc0f5FzFc0f5FzFc0f5FzFc0f3FzFbC0g7FzE30h14x30b",
    /* shoot */
    "0qBb0z0g4Fb40z0d149Fb9420y16CFhC610t17EFlE810q4EFdB8bFb8bCFdE30o6FcE710b4Fb40b28EFc50m5Fc910e7b0e19Fc50k3Fc70p7FbE30jDFb80r8FbD0i6FbB0tBFb60hEFE20h36b"
    "30h2EFD0g5Fb70g4EFdE40g7Fb50fAFb10f7Fh70f1FbA0fFbA0f3Fj30fAFb0e3Fb60e1DFjD0f6Fb20b147Fb730d4Fl40d37Fb741DFf80c6Fl60c9FfDbFf80c5Fl50c9FfD247Fb740d2Fl20"
    "d47Fb7410b3Fb70fCFjB0f7Fb20eFbB0f2Fj20fBFE0fBFb10f7Fh70f1FbA0f5Fb70g4EFdE40g7Fb40gDFE20h36b30h1EFD0h6FbB0t9Fb50iCFb80r7FbC0j2EFb70p7FbE20k5Fc910e7b0e1"
    "9Fc50m6FcE820b3Fb30b27EFc50o4EFdB8bFb8bBFdE30q18EFlE710t16CFhC610y249Fb9410z0d4Fb40z0f1Bb10p",
    /* fight */
    "0l230h320v2CFbE50d5EFbB20tDFe20b2FeC0s3Ff70b7Ff20k1310d4Ff90b9Ff40j6Fc60c5Ff90b9Ff50i5Fe30b5Ff90b9Ff50iDFeB0b5Ff90b58f20iFfD0b5Ff90sFfE0b5Ff90sFfE0b5F"
    "f90b58j740dFfE0b5Ff90b9FlE70bFfD0b4Ff90b9FnB0CFeB0b1Ff60b8Fo64FdE30c9FdC0c5FoB05CEA20e8DE80eBFnE0h60h10b1AFn0f2AF910e5E30c1349FjA9747BFdE9645BFbE40fCF"
    "hDCFr50e1EFhC9Fq60c4AEFjA7FpC0c9Fm72Fp40b8Fn20BFnE0b2FnC0b5FnB0b6Fn60cDFmA0b9FmD0d4FmE43EFm50eAFzFbB0f1DFzD10g2EFxE20i3EFvE30k1CFtC20n8Fr70q19FnB20t15"
    "AEFgB720z123b210o",
    /* race */
    "0e59BDFbB820y6DFiC50u1AFmD710q1DFjBEFeA30k7FD14Fk4038EFdC610f2CFc4bFk40c2CFfB5457AFe4bFk40e5AEFn4bFk40g17DFl4bFk40j5Fk4bFk40j4Fk4bFk40j4Fk4bFk40j4Fk4b"
    "FdE964b7A40j4Fk4bFbE710fBC720g4Fk4bFb90hBFcA30e4Fk4bFb90hBFeB30c4Fk4bFb90hBFgA404FgBbFb4bFb90hBFiE9bCEFDA509Fb4bFb90hBFjB0h9Fb4bFb90hBFjB0h9Fb4bFb90hB"
    "FjB0h9Fb4bFb90c24321BFjB0h9Fb4bFb929EFpB0h9Fb4bFbEFsB0h9Fb4bFeEC98bCFkB0h9Fb4bFcE70f16CFhB0g3DFb4bFbB10j5CFfC20d17Fd24Fb90m5BFgCBDFdD304Fb90o39Fk910b4"
    "Fb90q16BFeC820d4Fb90u23b10g4Fb90z0f4Fb90z0f4Fb90z0f4Fb80z0gAD20z0f",
    /* sport */
    "0l17BCEFbECB710v3AFlA30r2AFpA20o7FdEFjDFd60l1AFcC519Fh803CFcA10i1DFbE50d4EFdD40d6EFbD10hBFbC20f1BFbB10f2DFbB0gAFbD10h6Fb60h1DFb90e4Fc30i6Fb60i3Fc40dCF"
    "c50i6Fb60i5FcC0c5FdA0i6Fb60iAFd40bBFdE0h1BFbB10hEFdB01Ff30f5EFdE50f3Ff15FfC720b2BFhA10b27CFf59FiC8EFjE8CFi9BFeEFvEFeACFd9149DFpD9419FdCEFc60e4Fn40e6Fc"
    "EbFE30gBFlB0g3EFEDFD0h6Fl60hDFDBFb0h1Fl10hFbBAFb30hBFjB0h3FbA7Fb70h7Fj70h7Fb61FbD0g1EFjD10gDFb10BFb40fBFbA4fAFbB0f4FbB0b4FbC0e7FbE10f1EFb70eCFb40cBFbC"
    "BdEFb40h4FbEBdCFbB0d3Fi90j9Fi30e8Fh90j9Fh80gBFgE0jEFgB0h1DFg40h4FgD10i1CFf90hAFfB10l9FeE20f2EFe90o4CFfECbEFfC40r4AEFjEA40w48ACEbCA840m",
    /* sim */
    "0z0z0z0z0z0f14567b410y5ADFgD0v17EFk0u6EFm0s1BFo0sDFoE15765310k8FfEAFhDbFfC50h2FfE208FgBFiC40f8FeE30b9Fg8FkA0eDFdE30b7Fh5EFkB0c2Fe40b6Fi1DFl80b3Fd40b5F"
    "iB0AFhCEFbE0b2Fc50b5Fj607Fg802EFb301Fb50b4FjD0b3Fg90b3EF50bB60b4Fk50cDFg70b3E50e3EFjA0d6Fh70b20e3EFjC10eBFh60f1DFjC10f1DFh60eBFiE80i1CFh60c5Fb747ABbA6"
    "10l7CFbCADFb50bBFD0z02DFb50EF80z0b2DFb7Fb50z0c2DFd30z0d1DFc30z0e1DFb30z0f4Fb30z0f3Fb30z0f2Fb20z0g430z0z0z0z0u",
    /* cas */
    "0c5ADFxDA50d1BFzFdB10bBFzFfB06FzFh5BFzFhAEFzFhDFzFzFzFzFmD418Fj814DFr30cBFhB0c3Fr10c8Fh80c1Fr80b1EFhE10b8FsB9EFjE9BFzFzFkDbFzFg70b8FzFeD0dDFzFdD0dDFzF"
    "e70b8FzFgDbFzFzFkB9EFjE9BFs80b1EFhE10b8Fr10c9Fh80c1Fr30cBFhB0c3FrD418Fj814DFzFzFzFzFmEFzFhEBFzFhB5FzFh40BFzFfA0b1BFzFdB10d5ADFxDA50c",
};
static SDL_Texture *g_tex[GENRE_COUNT];

void games_genre_symbol(SDL_Renderer *r, int g, int px, int x, int y, SDL_Color c) {
    if (g < 0 || g >= GENRE_COUNT) return;
    if (!g_tex[g]) {
        Uint32 p[SIDE * SIDE];
        int n = 0;
        for (const char *s = MASK[g]; *s; ) {
            Uint32 a = (Uint32)(*s <= '9' ? *s - '0' : *s - 'A' + 10) * 17;
            int k = s[1] >= 'a' ? s[1] - '`' : 1;
            s += s[1] >= 'a' ? 2 : 1;
            while (k-- > 0 && n < SIDE * SIDE) p[n++] = a << 24 | 0xFFFFFFu;
        }
        while (n < SIDE * SIDE) p[n++] = 0xFFFFFFu;
        g_tex[g] = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, SIDE, SIDE);
        if (!g_tex[g]) return;
        SDL_UpdateTexture(g_tex[g], NULL, p, SIDE * 4);
        SDL_SetTextureBlendMode(g_tex[g], SDL_BLENDMODE_BLEND);
#if SDL_VERSION_ATLEAST(2, 0, 12)
        SDL_SetTextureScaleMode(g_tex[g], SDL_ScaleModeLinear);
#endif
    }
    SDL_SetTextureColorMod(g_tex[g], c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(g_tex[g], c.a);
    SDL_RenderCopy(r, g_tex[g], NULL, &(SDL_Rect){x, y, px, px});
}

void games_genre_shutdown(void) {
    for (int g = 0; g < GENRE_COUNT; ++g) if (g_tex[g]) { SDL_DestroyTexture(g_tex[g]); g_tex[g] = NULL; }
}
