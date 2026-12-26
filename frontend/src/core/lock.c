/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "core/lock.h"
#include "core/prefs.h"

#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define LOCK_ROUNDS 20000

static int g_setup_req;

char lock_pin_symbol(input_action_t act) {
    switch (act) {
    case ACT_UP: return 'U';     case ACT_DOWN: return 'D';
    case ACT_LEFT: return 'L';   case ACT_RIGHT: return 'R';
    default: return 0;
    }
}

static uint64_t mix(uint64_t z) {   /* splitmix64 finaliser */
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

/* Salted and iterated (see lock.h for what this does and does not protect). */
static uint64_t hash_code(uint64_t salt, const char *code) {
    uint64_t h = 0xcbf29ce484222325ULL ^ salt;
    for (int i = 0; i < LOCK_PIN_LEN; ++i) { h ^= (unsigned char)code[i]; h *= 0x100000001b3ULL; }
    for (int r = 0; r < LOCK_ROUNDS; ++r) h = mix(h + salt + (uint64_t)r);
    return h;
}

/* settings.conf "passcode=<16 hex>:<16 hex>"; 0 = none or unreadable. */
static int stored(uint64_t *salt, uint64_t *hash) {
    unsigned long long s = 0, h = 0;
    const char *v = prefs_get()->passcode;
    if (!v[0] || sscanf(v, "%16llx:%16llx", &s, &h) != 2) return 0;
    *salt = s; *hash = h;
    return 1;
}

int lock_pin_is_set(void) { uint64_t s, h; return stored(&s, &h); }

int lock_pin_check(const char code[LOCK_PIN_LEN]) {
    uint64_t s, h;
    return stored(&s, &h) && hash_code(s, code) == h;
}

static uint64_t new_salt(void) {
    uint64_t s = 0;
    FILE *f = fopen("/dev/urandom", "rb");
    if (f) { if (fread(&s, sizeof(s), 1, f) != 1) s = 0; fclose(f); }
    if (!s) s = mix((uint64_t)time(NULL) ^ ((uint64_t)SDL_GetPerformanceCounter() << 1));
    return s;
}

int lock_pin_set(const char code[LOCK_PIN_LEN]) {
    uint64_t salt = new_salt();
    sys_prefs_t p = *prefs_get();
    snprintf(p.passcode, sizeof(p.passcode), "%016llx:%016llx", (unsigned long long)salt,
             (unsigned long long)hash_code(salt, code));
    return sys_hw_prefs_save(&p);
}

void lock_pin_clear(void) {
    sys_prefs_t p = *prefs_get();
    p.passcode[0] = '\0';
    sys_hw_prefs_save(&p);
}

void lock_pin_setup_request(void) { g_setup_req = 1; }
int  lock_pin_setup_take(void) { int r = g_setup_req; g_setup_req = 0; return r; }
