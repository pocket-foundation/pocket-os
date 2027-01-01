/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/games_state.h"
#include "domains/games/achv.h"
#include "domains/games/games_shot.h"
#include "domains/games/retroarch.h"
#include "domains/games/cheat_store.h"
#include "core/clock.h"
#include "core/dev_mode.h"
#include "core/prefs.h"
#include "core/fsx.h"

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define THUMB_PX (GST_THUMB_W * GST_THUMB_H)
#define THUMB_HDR 16

static char         g_dir[480], g_legacy[480], g_stem[160];
static int          g_bound, g_fresh;   /* g_fresh: the auto save on the card was skipped */
static int          g_used[GST_ALL];
static time_t       g_time[GST_ALL];
static int         *g_q;                /* the quick saves' numbers, highest first */
static int          g_qn, g_qcap;
#define QT 32
static struct { int slot; time_t at; } g_qt[QT];   /* times of the quick saves in view */

static struct {
    SDL_Thread  *th;
    SDL_atomic_t done;
    int          kind, slot, ok, mark, full;
    char         path[640];
    void        *buf;
    size_t       n;
    void        *ach;     /* what the achievements had counted by then: <state>.ach (achv.h) */
    size_t       ach_n;
    uint32_t    *screen;  /* the game's screen: the worker makes its pictures (games_shot.h) */
} g_job;

static int writes_allowed(void) { return !dev_snapshot_active() || getenv("POCKETOS_SNAPSHOT_STATES"); }

static void slot_path(int slot, char *out, size_t cap) {
    if (slot == GST_AUTO) snprintf(out, cap, "%.460s/%.159s.state.auto", g_dir, g_stem);
    else if (slot == GST_CHEATS) snprintf(out, cap, "%.460s/%.159s.state.cheats", g_dir, g_stem);
    else if (slot == GST_FRESH) snprintf(out, cap, "%.460s/%.159s.state.fresh", g_dir, g_stem);
    else if (slot == GST_RESET) snprintf(out, cap, "%.460s/%.159s.state.reset", g_dir, g_stem);
    else snprintf(out, cap, "%.460s/%.159s.state%d", g_dir, g_stem, slot >= GST_QUICK ? slot - GST_QUICK : slot);
}

/* Existing file for a slot: the per-system path, else the old flat one. 0 = none. */
static int slot_find(int slot, char *out, size_t cap, struct stat *st) {
    slot_path(slot, out, cap);
    if (stat(out, st) == 0 && S_ISREG(st->st_mode)) return 1;
    if (slot == GST_AUTO || slot >= GST_CHEATS) return 0;
    snprintf(out, cap, "%.460s/%.159s.state%d", g_legacy, g_stem, slot);
    return stat(out, st) == 0 && S_ISREG(st->st_mode);
}

void games_state_bind(const char *system) {
    const char *base = retroarch_files_base();
    snprintf(g_legacy, sizeof(g_legacy), "%.400s/states", base);
    snprintf(g_dir, sizeof(g_dir), "%.400s/states/%.60s", base, system && system[0] ? system : "other");
    snprintf(g_stem, sizeof(g_stem), "%s", retroarch_rom_stem());
    g_bound = 1; g_fresh = 0;
    games_state_refresh();
}

void games_state_thumbs_free(void) { games_thumbs_flush(); }

void games_state_unbind(void) { games_state_thumbs_free(); g_bound = 0; memset(g_used, 0, sizeof(g_used)); g_qn = 0; }

/* ---- quick saves ---- */

static void quick_add(int n) {
    if (g_qn == g_qcap) {
        int *v = realloc(g_q, (size_t)(g_qcap + 64) * sizeof(*v));
        if (!v) return;
        g_q = v; g_qcap += 64;
    }
    int i = g_qn++;
    for (; i > 0 && g_q[i - 1] < n; --i) g_q[i] = g_q[i - 1];
    g_q[i] = n;
}

int games_state_number(const char *name, size_t *stem_len) {
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name || strncmp(dot, ".state", 6) != 0 || dot[6] < '1' || dot[6] > '9') return -1;
    int n = 0, len = 0;
    for (const char *c = dot + 6; *c; ++c) {
        if (*c < '0' || *c > '9' || ++len > 6) return -1;
        n = n * 10 + (*c - '0');
    }
    if (stem_len) *stem_len = (size_t)(dot - name);
    return n;
}

static void scan_quick(void) {   /* one folder read: when a game starts and when the menu opens */
    g_qn = 0;
    DIR *d = g_bound ? opendir(g_dir) : NULL;
    if (!d) return;
    size_t want = strlen(g_stem), len;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        int n = games_state_number(de->d_name, &len);
        if (n >= GST_SLOTS && len == want && memcmp(de->d_name, g_stem, len) == 0) quick_add(n);
    }
    closedir(d);
}

static int quick_index(int slot) {
    for (int i = 0; i < g_qn; ++i) if (g_q[i] == slot - GST_QUICK) return i;
    return -1;
}

int games_state_quicks(void) { return g_qn; }
int games_state_quick(int i) { return i >= 0 && i < g_qn ? GST_QUICK + g_q[i] : -1; }

static void refresh_slots(void) {
    char p[640]; struct stat st;
    memset(g_qt, 0, sizeof(g_qt));
    for (int i = 0; i < GST_ALL; ++i) {
        g_used[i] = g_bound && slot_find(i, p, sizeof(p), &st);
        g_time[i] = g_used[i] ? st.st_mtime : 0;
    }
    games_state_thumbs_free();
}

void games_state_refresh(void) { refresh_slots(); scan_quick(); }

static int valid(int slot) { return slot >= 0 && (slot < GST_ALL || slot >= GST_QUICK + GST_SLOTS); }
int games_state_used(int slot) { return slot >= GST_QUICK ? quick_index(slot) >= 0 : slot >= 0 && slot < GST_ALL && g_used[slot]; }
int games_state_count(void) { int n = g_qn; for (int i = 0; i < GST_ALL; ++i) n += g_used[i]; return n; }

time_t games_state_time(int slot) {
    if (!games_state_used(slot)) return 0;
    if (slot < GST_ALL) return g_time[slot];
    int k = slot % QT;   /* drawn every frame: look once per save in view */
    if (g_qt[k].slot != slot) {
        char p[640]; struct stat st;
        g_qt[k].slot = slot;
        g_qt[k].at = slot_find(slot, p, sizeof(p), &st) ? st.st_mtime : 0;
    }
    return g_qt[k].at;
}

void games_state_when(int slot, char *out, size_t cap) {
    if (!games_state_used(slot)) snprintf(out, cap, "Empty");
    else games_state_time_text(games_state_time(slot), out, cap);
}

int games_state_time_text(time_t t, char *out, size_t cap) {
    static const char *const mon[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (t < CLOCK_VALID_EPOCH) { snprintf(out, cap, "Date not set"); return 0; }
    struct tm tm, now;
    localtime_r(&t, &tm);
    char hm[16];
    if (prefs_get()->time_24h) snprintf(hm, sizeof(hm), "%02d:%02d", tm.tm_hour, tm.tm_min);
    else snprintf(hm, sizeof(hm), "%d:%02d %s", (tm.tm_hour + 11) % 12 + 1, tm.tm_min, tm.tm_hour < 12 ? "am" : "pm");
    clock_local(&now);
    if (clock_valid() && now.tm_year == tm.tm_year && now.tm_yday == tm.tm_yday) snprintf(out, cap, "Today %s", hm);
    else snprintf(out, cap, "%d %s %s", tm.tm_mday, mon[tm.tm_mon % 12], hm);
    return 1;
}

/* ---- worker ---- */
int games_write_atomic(const char *path, const void *hdr, size_t hn, const void *buf, size_t n) {
    return fsx_write(path, hdr, hn, buf, n, 1);   /* a state the user just saved must survive a battery pull */
}

static int no_room(const char *path, size_t n) {   /* asked after a failed write, whose half file is gone again */
    char dir[640]; struct statvfs v;
    snprintf(dir, sizeof(dir), "%s", path);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = '\0';
    return statvfs(dir, &v) == 0 && (unsigned long long)v.f_bavail * v.f_frsize < (unsigned long long)n + 65536;
}

static void *read_all(const char *path, size_t *n) {
    FILE *fp = fopen(path, "rb");
    long sz = -1;
    if (fp && fseek(fp, 0, SEEK_END) == 0) { sz = ftell(fp); fseek(fp, 0, SEEK_SET); }
    void *b = sz > 0 ? malloc((size_t)sz) : NULL;
    if (b && fread(b, 1, (size_t)sz, fp) != (size_t)sz) { free(b); b = NULL; }
    if (fp) fclose(fp);
    *n = b ? (size_t)sz : 0;
    return b;
}

static int worker(void *arg) {
    (void)arg;
    if (g_job.kind == GST_EV_SAVED) {
        g_job.ok = games_write_atomic(g_job.path, NULL, 0, g_job.buf, g_job.n) == 0;
        if (!g_job.ok) g_job.full = no_room(g_job.path, g_job.n);
        free(g_job.buf); g_job.buf = NULL;   /* states can be several MB (PS1): drop it right away */
        char tp[660], ap[660]; snprintf(tp, sizeof(tp), "%s.thumb", g_job.path); snprintf(ap, sizeof(ap), "%s.ach", g_job.path);
        if (g_job.ok && (!g_job.ach || games_write_atomic(ap, NULL, 0, g_job.ach, g_job.ach_n) != 0)) unlink(ap);   /* never those of an older spot */
        free(g_job.ach); g_job.ach = NULL;
        uint16_t *thumb = g_job.ok && g_job.screen ? games_shot_pack(g_job.screen, GST_THUMB_W, GST_THUMB_H) : NULL;
        if (thumb) {
            uint8_t hdr[THUMB_HDR] = {'P', 'S', 'T', 'H', GST_THUMB_W & 255, GST_THUMB_W >> 8, GST_THUMB_H & 255, GST_THUMB_H >> 8,
                                      g_job.mark ? 'C' : 0};
            size_t all = THUMB_PX * 2;
            shot_t big = {g_job.slot == GST_AUTO ? games_shot_pack(g_job.screen, GSHOT_W, GSHOT_H) : NULL, GSHOT_W, GSHOT_H, (float)GSHOT_W / GSHOT_H};
            void *both = big.px ? games_shot_join(thumb, all, &big, &all) : NULL;
            if (games_write_atomic(tp, hdr, sizeof(hdr), both ? both : thumb, all) != 0) unlink(tp);   /* never the picture of an older spot */
            free(both); games_shot_free(&big);
        } else if (g_job.ok) unlink(tp);
        free(thumb); free(g_job.screen); g_job.screen = NULL;
    } else {
        char ap[660]; snprintf(ap, sizeof(ap), "%s.ach", g_job.path);
        g_job.buf = read_all(g_job.path, &g_job.n);
        g_job.ok = g_job.buf != NULL;
        g_job.ach = g_job.ok ? read_all(ap, &g_job.ach_n) : NULL;
    }
    SDL_AtomicSet(&g_job.done, 1);
    return 0;
}

static int start_job(int kind, int slot) {
    g_job.kind = kind; g_job.slot = slot; g_job.ok = g_job.full = 0;
    SDL_AtomicSet(&g_job.done, 0);
    g_job.th = SDL_CreateThread(worker, "pocket-state", NULL);
    if (g_job.th) return 0;
    free(g_job.buf); free(g_job.screen); free(g_job.ach); g_job.buf = g_job.ach = NULL; g_job.screen = NULL; g_job.kind = 0;
    return -1;
}

int games_state_busy(void) { return g_job.th ? g_job.kind : 0; }
int games_state_writes(const char *thumb) {
    const char *a = strrchr(g_job.path, '/'), *b = strrchr(thumb, '/');
    return games_state_busy() == GST_EV_SAVED && a && b && !strncmp(a, b, strlen(a)) && !strcmp(b + strlen(a), ".thumb");
}
int games_state_busy_slot(void) { return g_job.th ? g_job.slot : -1; }

void games_state_fresh(void) { g_fresh = games_state_used(GST_AUTO); }

/* The skipped auto save moves to its own slot, picture included, before a new one takes its name. */
static void keep_skipped(void) {
    char a[640], k[640], at[660], kt[660];
    g_fresh = 0;
    slot_path(GST_AUTO, a, sizeof(a)); slot_path(GST_FRESH, k, sizeof(k));
    snprintf(at, sizeof(at), "%s.thumb", a); snprintf(kt, sizeof(kt), "%s.thumb", k);
    if (rename(a, k) != 0) return;
    if (rename(at, kt) != 0) unlink(kt);   /* never an older picture on it */
    snprintf(at, sizeof(at), "%s.ach", a); snprintf(kt, sizeof(kt), "%s.ach", k);
    if (rename(at, kt) != 0) unlink(kt);
}

int games_state_save(int slot) {
    if (!g_bound || !valid(slot) || !writes_allowed()) return -1;
    games_state_wait();
    size_t n = 0;
    void *buf = retroarch_serialize_alloc(&n);
    if (!buf) return retroarch_has_states() ? -1 : -2;
    char parent[480]; snprintf(parent, sizeof(parent), "%s", g_dir);
    char *sl = strrchr(parent, '/');
    if (sl) { *sl = '\0'; mkdir(parent, 0755); }
    if (mkdir(g_dir, 0755) != 0 && errno != EEXIST) { free(buf); return -1; }
    if (slot == GST_AUTO && g_fresh) keep_skipped();
    slot_path(slot, g_job.path, sizeof(g_job.path));
    g_job.buf = buf; g_job.n = n; g_job.screen = games_shot_screen(); g_job.ach = achv_progress(&g_job.ach_n);
    g_job.mark = cheat_store_on_count() > 0;   /* the load picker shows "cheats were on" */
    return start_job(GST_EV_SAVED, slot);
}

int games_state_save_quick(void) { return games_state_save(GST_QUICK + (g_qn ? g_q[0] + 1 : GST_SLOTS)); }

int games_state_load(int slot) {
    struct stat st;
    if (!g_bound || !valid(slot)) return -1;
    games_state_wait();
    if (!slot_find(slot, g_job.path, sizeof(g_job.path), &st)) return -1;
    if (slot == GST_AUTO) g_fresh = 0;   /* back on that spot: nothing to keep apart */
    return start_job(GST_EV_LOADED, slot);
}

int games_state_delete(int slot) {
    if (!g_bound || !valid(slot) || !writes_allowed() || games_state_busy()) return -1;
    char p[640], tp[660]; struct stat st;
    int any = 0;
    while (slot_find(slot, p, sizeof(p), &st)) {   /* both the new and an old flat copy */
        snprintf(tp, sizeof(tp), "%s.thumb", p);
        if (unlink(p) != 0) break;
        unlink(tp); any = 1;
        snprintf(tp, sizeof(tp), "%s.ach", p); unlink(tp);
    }
    games_state_refresh();
    return any ? 0 : -1;
}

int games_state_poll(gst_event_t *ev) {
    if (!g_job.th || !SDL_AtomicGet(&g_job.done)) return 0;
    SDL_WaitThread(g_job.th, NULL);
    g_job.th = NULL;
    ev->kind = g_job.kind; ev->slot = g_job.slot; ev->ok = g_job.ok; ev->full = g_job.full;
    if (g_job.kind == GST_EV_LOADED) {
        ev->ok = g_job.ok && retroarch_unserialize(g_job.buf, g_job.n) == 0;
        if (ev->ok) achv_progress_set(g_job.ach, g_job.ach_n);
        free(g_job.buf); free(g_job.ach); g_job.buf = g_job.ach = NULL; g_job.n = 0;
    }
    int quiet = ev->kind == GST_EV_SAVED && ev->slot == GST_CHEATS && ev->ok;   /* "before cheats": no toast */
    g_job.kind = 0;
    refresh_slots();
    if (ev->kind == GST_EV_SAVED && ev->slot >= GST_QUICK && ev->ok && g_bound && quick_index(ev->slot) < 0) quick_add(ev->slot - GST_QUICK);
    return !quiet;
}

void games_state_event_text(const gst_event_t *ev, char *out, size_t cap) {
    int s = ev->slot;
    if (ev->kind == GST_EV_SAVED) {
        if (!ev->ok && ev->full) snprintf(out, cap, s == GST_AUTO ? "Card full \xC2\xB7 your spot was not saved" : "Card full \xC2\xB7 not saved");
        else if (!ev->ok)       snprintf(out, cap, s == GST_AUTO ? "Auto save failed" : "Save failed");
        else if (s >= GST_QUICK) snprintf(out, cap, "Quick saved");
        else                    snprintf(out, cap, "Saved to slot %d", s);
    }
    else if (!ev->ok)         snprintf(out, cap, "Could not load that save state");
    else if (s == GST_AUTO)   snprintf(out, cap, "Loaded the auto save");
    else if (s == GST_CHEATS) snprintf(out, cap, "Loaded before cheats");
    else if (s == GST_FRESH)  snprintf(out, cap, "Loaded the skipped save");
    else if (s == GST_RESET)  snprintf(out, cap, "Loaded before reset");
    else if (s >= GST_QUICK)  snprintf(out, cap, "Quick save loaded");
    else                      snprintf(out, cap, "Loaded slot %d", s);
}

void games_state_wait(void) {
    if (!g_job.th) return;
    SDL_WaitThread(g_job.th, NULL);
    g_job.th = NULL;
    free(g_job.buf); free(g_job.ach); g_job.buf = g_job.ach = NULL;   /* a finished load nobody applied (game closed) */
    g_job.kind = 0;
    games_state_refresh();
}

SDL_Texture *games_state_thumb(SDL_Renderer *r, int slot, int *mark, int *wait) {
    char p[640]; struct stat st;
    if (mark) *mark = 0;
    if (wait) *wait = 0;
    if (!games_state_used(slot)) return NULL;
    slot_path(slot, p, sizeof(p));
    if (slot < GST_CHEATS && slot != GST_AUTO && !slot_find(slot, p, sizeof(p), &st)) return NULL;   /* an old flat file */
    return games_thumb(r, p, mark, wait);
}
