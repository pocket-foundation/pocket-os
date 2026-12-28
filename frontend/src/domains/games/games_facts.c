/* SPDX-License-Identifier: AGPL-3.0-only */
/* Facts about one game (games_facts.h). */
#include "domains/games/games_facts.h"
#include "domains/games/achv_data.h"
#include "core/dev_mode.h"
#include "core/motion.h"
#include "core/prefs.h"
#include "core/recents.h"
#include "domains/games/games_bios.h"
#include "domains/games/games_jump.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_ports.h"
#include "domains/games/games_saves.h"
#include "domains/games/games_time.h"
#include "domains/games/games_wall.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#define REST_MS 140

static int is_port(int con) { return games_lib_console(con)->launch == GAME_LAUNCH_PORT; }

const char *games_sys_block(int con) {
    if (con < 0) return NULL;
    if (is_port(con)) {
        int warn = 0;
        games_ports_cell_status(&warn);
        return warn ? "Needs GPU" : NULL;
    }
    if (!games_wall_core_ok(con)) return "No emulator";   /* first: a bios is no use without it */
    int bs = games_bios_sys_status(con);
    return bs == BIOS_SYS_MISSING ? "Needs a BIOS" : bs == BIOS_SYS_BAD ? "BIOS doesn't match" : NULL;
}

const char *games_block(const game_rom_t *rom) { return games_sys_block(rom->con); }

int games_has_spot(const game_rom_t *rom) {
    return prefs_get()->game_resume && !is_port(rom->con) && games_saved_at(rom) && !games_block(rom);
}

int games_will_continue(const game_rom_t *rom) { return prefs_get()->game_resume == 1 && games_has_spot(rom); }

void games_when_text(const game_rom_t *rom, char *out, size_t cap) {
    time_t sv = games_saved_at(rom), at = sv ? sv : games_played_at(rom->path);
    char ago[32] = "";
    if (at) games_ago(at, ago, sizeof(ago));
    if (ago[0]) snprintf(out, cap, "%s %s", sv ? "Saved" : "Played", ago);
    else snprintf(out, cap, "%s", sv ? "Saved" : "");
}

int games_rest(Uint32 key) {
    static Uint32 last, since;
    Uint32 now = SDL_GetTicks();
    if (dev_snapshot_active()) return 1;
    if (key != last) { last = key; since = now; }
    if (now - since >= REST_MS) return 1;
    motion_poke();
    return 0;
}

/* ---- read from the card ---- */

/* Discs in an .m3u playlist (lines that are not blank or comments); 0 = not a playlist. */
static int disc_count(const char *path) {
    size_t n = strlen(path);
    if (n < 4 || strcasecmp(path + n - 4, ".m3u") != 0) return 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    int c = 0;
    while (fgets(line, sizeof(line), f)) {
        const char *p = line;
        while (*p == ' ' || *p == '\t' || (unsigned char)*p == 0xEF || (unsigned char)*p == 0xBB || (unsigned char)*p == 0xBF) ++p;
        c += *p && *p != '#' && *p != '\r' && *p != '\n';
    }
    fclose(f);
    return c;
}

/* True if a PortMaster port's port.json marks "rtr": false (needs commercial game files). */
static int port_needs_files(const char *sh_path) {
    FILE *f = fopen(sh_path, "r");
    if (!f) return 0;
    char buf[2048];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    const char *p = strstr(buf, "/ports/");
    if (!p) return 0;
    p += 7;
    char sub[96];
    size_t i = 0;
    while (p[i] && p[i] != '/' && p[i] != '"' && p[i] != '\'' && p[i] != '\n' && p[i] != '\r' && i < sizeof(sub) - 1) {
        sub[i] = p[i];
        ++i;
    }
    sub[i] = '\0';
    if (!sub[0]) return 0;
    const char *sl = strrchr(sh_path, '/');
    if (!sl) return 0;
    char jp[640];
    snprintf(jp, sizeof(jp), "%.*s/%s/port.json", (int)(sl - sh_path), sh_path, sub);
    f = fopen(jp, "r");
    if (!f) return 0;
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    return strstr(buf, "\"rtr\": false") != NULL || strstr(buf, "\"rtr\":false") != NULL;
}

/* ---- the focused game ---- */

/* "1-4" with an en dash. */
static void players_text(const char *in, char *out, size_t cap) {
    out[0] = '\0';
    for (size_t l; *in && (l = strlen(out)) < cap - 4; ++in) snprintf(out + l, cap - l, *in == '-' ? "\xE2\x80\x93" : "%c", *in);
}

const game_facts_t *games_facts(const game_rom_t *rom, int rest) {
    static game_facts_t k;
    static char     path[sizeof(rom->path)];   /* a rescan reuses the slots for other games */
    static unsigned rrev, srev, trev, mrev;
    static int      read_done;
    if (strcmp(path, rom->path) != 0 || rrev != recents_rev() || srev != games_saves_gen() || trev != games_time_rev() || mrev != games_marks_rev()) {
        snprintf(path, sizeof(path), "%s", rom->path);
        rrev = recents_rev(); srev = games_saves_gen(); trev = games_time_rev(); mrev = games_marks_rev(); read_done = 0;
        memset(&k, 0, sizeof(k));
        if (rom->genre && rom->genre[0]) { snprintf(k.meta, sizeof(k.meta), "%.80s", rom->genre); if (k.meta[0] >= 'a' && k.meta[0] <= 'z') k.meta[0] = (char)(k.meta[0] - 32); }
        size_t l = strlen(k.meta);
        if (rom->year) snprintf(k.meta + l, sizeof(k.meta) - l, "%s%u", l ? " \xC2\xB7 " : "", rom->year);
        if (rom->year) snprintf(k.released, sizeof(k.released), "%u", rom->year);
        players_text(rom->players, k.players, sizeof(k.players));
        time_t at = games_played_at(rom->path);
        const game_time_t *pt = games_time_of(rom);
        k.was_played = at || pt;
        if (pt) {
            if (pt->last > at) at = (time_t)pt->last;
            k.plays = pt->plays;
            games_time_text(pt->secs, k.time, sizeof(k.time));
            games_day_text((time_t)pt->first, k.first, sizeof(k.first));
        }
        games_day_text(at, k.played, sizeof(k.played));
        const char *rel = rom->finished ? games_lib_rel(rom) : NULL;
        const game_done_t *dn = rel ? games_done_of(games_lib_console(rom->con)->folder, rel) : NULL;
        if (dn) games_day_text((time_t)dn->when, k.finished, sizeof(k.finished));
        if (rom->finished) snprintf(k.line, sizeof(k.line), "finished%s%s%s%s", k.finished[0] ? " " : "", k.finished, k.time[0] ? " \xC2\xB7 " : "", k.time);
        else if (k.time[0] && k.played[0]) snprintf(k.line, sizeof(k.line), "%s \xC2\xB7 last played %s", k.time, k.played);
        else if (k.time[0]) snprintf(k.line, sizeof(k.line), "%s played", k.time);
        else if (k.played[0]) snprintf(k.line, sizeof(k.line), "Last played %s", k.played);
        k.saved = games_saved_at(rom) != 0;
        k.slots = games_saved_slots(rom);
        { char key[80]; int got, all; achv_key(games_lib_console(rom->con)->folder, rom->path, key, sizeof(key)); if (achv_data_count(key, &got, &all)) snprintf(k.achv, sizeof(k.achv), "%d of %d", got, all); }
        if (k.saved) games_when_text(rom, k.sticker, sizeof(k.sticker));
    }
    k.block = games_block(rom);
    if (k.block) snprintf(k.sticker, sizeof(k.sticker), "%s", k.block);
    if (rest && !read_done) {
        read_done = 1;
        k.discs = disc_count(rom->path);
        k.needs_files = is_port(rom->con) && port_needs_files(rom->path);
    }
    return &k;
}
