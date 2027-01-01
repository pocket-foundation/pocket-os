#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of play time: counting, pauses, incognito, the file, the words (games_time.c); then the days (midnight, a
# clock that jumps, time zones, no clock), the lists, finished marks and favourites under one lock, the library file, and
# a card that pocket-webd must read the same way (daemons/pocket-webd/testdata/games, src/games.rs).
#   UPDATE=1 writes that card's expected answers again (then run scripts/test-companion.sh for the other side).
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
mkdir -p "$D/card/.pocketos" "$D/r/domains/games"
cat > "$D/t.c" <<'C'
#include "domains/games/games_time.h"
#include "core/clock.h"
#include "core/job1.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
static Uint32 T = 5000; static int secret; static game_rom_t R[2];
static game_console_t CON = {.folder = "gba"};
Uint32 fake_ticks(void) { return T; }
int recents_paused(void) { return secret; }
void companion_tell_game(const char *f, const char *r) { (void)f; (void)r; }
void games_forget_apply(void) {}
int dev_snapshot_active(void) { return 0; }
int clock_valid(void) { return 1; }
time_t clock_now(void) { return time(NULL); }
void clock_local(struct tm *o) { time_t t = time(NULL); localtime_r(&t, o); }
void wake_ui(void) {}
const game_console_t *games_lib_console(int c) { (void)c; return &CON; }
const char *games_lib_rel(const game_rom_t *r) { return r->path + strlen("/roms/gba/"); }
void games_lib_ensure(void) {}
const game_rom_t *games_lib_roms(int c, int *n) { *n = c ? 0 : 2; return c ? NULL : R; }
static void play(int sec, int on) { for (int i = 0; i < sec * 60; ++i) { T += i % 3 ? 17 : 16; games_time_tick(on); } }
static long long secs(int i) { const game_time_t *t = games_time_of(&R[i]); return t ? t->secs : -1; }
static int near(long long a, long long b) { return a >= b - 1 && a <= b + 1; }
int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    char f[600], w[64]; struct stat st;
    snprintf(f, sizeof(f), "%s/.pocketos/playtime.tsv", getenv("POCKET_FILES_ROOT"));
    strcpy(R[0].path, "/roms/gba/sub/Test One.gba"); strcpy(R[1].path, "/roms/gba/Two.gba");
    games_time_load(); assert(secs(0) == -1);
    games_time_begin(&R[0]); play(5, 1); games_time_end();
    assert(secs(0) == -1 && stat(f, &st)); puts("5 seconds: not a play, nothing written");
    games_time_begin(&R[0]); play(60, 1); play(300, 0); assert(near(secs(0), 60));
    play(30, 1); T += 3600000; play(30, 1); games_time_end();
    assert(near(secs(0), 122) && games_time_of(&R[0])->plays == 1); puts("pause menu and a one-hour gap: not counted");
    games_time_load(); assert(near(secs(0), 122)); puts("read back from the card");
    games_time_begin(&R[0]); play(20, 1); play(1, 0); games_time_load(); games_time_end(); games_time_load();
    assert(near(secs(0), 142) && games_time_of(&R[0])->plays == 2); puts("a background save, then quit: nothing lost or counted twice");
    secret = 1; games_time_begin(&R[1]); play(60, 1); games_time_end(); assert(secs(1) == -1); secret = 0; puts("incognito: nothing");
    games_time_add(R[1].path, 4000); games_time_add(R[1].path, 3); games_time_shutdown(); games_time_load();
    assert(secs(1) == 4000 && games_time_of(&R[1])->plays == 1); puts("a port: its time, once");
    FILE *o = fopen(f, "a"); fputs("broken line\n\t\t\t\t\t\ngba\tx\tnope\t1\t0\t0\n", o); fclose(o);
    games_time_load(); assert(secs(1) == 4000); puts("broken lines: skipped");
    R[0].path[0] = '/'; games_time_begin(&R[0]); play(30, 1); games_time_clear(); assert(secs(0) == -1 && secs(1) == -1);
    stat(f, &st); assert(st.st_size == 0); play(15, 1); games_time_end(); assert(near(secs(0), 15)); puts("cleared, also while a game is open");
    mkdir("ro", 0755); setenv("POCKET_FILES_ROOT", "ro", 1); chmod("ro", 0555);
    games_time_begin(&R[0]); play(30, 1); games_time_end(); assert(near(secs(0), 45));
    chmod("ro", 0755); games_time_shutdown(); games_time_load(); assert(near(secs(0), 45)); puts("a card that refuses once: written the next time");
    games_time_text(59, w, 64); assert(!w[0]); games_time_text(1200, w, 64); assert(!strcmp(w, "20 min"));
    games_time_text(12000, w, 64); assert(!strcmp(w, "3 h 20 min")); games_time_text(360000, w, 64); assert(!strcmp(w, "100 h"));
    games_day_text(1000, w, 64); assert(!w[0]); games_day_text(time(NULL), w, 64); assert(!strcmp(w, "Today")); puts("words");
    puts("ALL PASSED"); return 0;
}
C
S=$PWD/frontend/src
sed 's/SDL_GetTicks()/fake_ticks()/; 0,/#include <errno.h>/s//#include <errno.h>\n#include <SDL.h>\nUint32 fake_ticks(void);/' "$S/domains/games/games_time.c" > "$D/time.c" 2>/dev/null
grep -q 'Uint32 fake_ticks' "$D/time.c" || { printf '#define _POSIX_C_SOURCE 200809L\n#include <SDL.h>\nUint32 fake_ticks(void);\n' | cat - "$D/time.c" > "$D/time2.c"; mv "$D/time2.c" "$D/time.c"; }
# no address sanitizer: on macOS SDL2 (sdl2-compat) aborts at load under it
${CC:-cc} -std=c11 -g -O1 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover -I"$S" $(pkg-config --cflags sdl2) "$D/t.c" "$D/time.c" "$S/domains/games/games_days.c" "$S/core/job1.c" "$S/core/fsx.c" -o "$D/t" $(pkg-config --libs sdl2) -lpthread
(cd "$D" && POCKET_FILES_ROOT="$D/card" ./t)

cat > "$D/s.c" <<'C'
#define _DEFAULT_SOURCE
#include "domains/games/games_days.h"
#include "domains/games/games_fav.h"
#include "domains/games/games_index.h"
#include "domains/games/games_marks.h"
#include "domains/games/games_stats.h"
#include "domains/games/games_time.h"
#include "domains/games/retroarch.h"
#include "core/clock.h"
#include <assert.h>
#include <stdlib.h>
void companion_tell_game(const char *f, const char *r) { (void)f; (void)r; }
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
static Uint32 T = 5000; static time_t NOW;
Uint32 fake_ticks(void) { return T; }
int recents_paused(void) { return 0; }
void home_fact_set(int what, int n) { (void)what; (void)n; }
int games_pico8_cart(const char *p) { (void)p; return 1; }
int dev_snapshot_active(void) { return 0; }
time_t clock_now(void) { return NOW; }
int clock_valid(void) { return NOW >= CLOCK_VALID_EPOCH; }
void clock_local(struct tm *o) { localtime_r(&NOW, o); }
void wake_ui(void) {}
void games_cover_flush(void) {}
retroarch_status_t retroarch_status(const char *core_so) { (void)core_so; return (retroarch_status_t)0; }
int prefs_hide_entry(const char *d, const char *n, int k) { (void)d; (void)n; (void)k; return 0; }
void games_rules_apply(game_rom_t *r, int n, unsigned char *h, const char *a, const char *b, const char *c) { (void)r; (void)n; (void)h; (void)a; (void)b; (void)c; }
static void zone(const char *tz) { setenv("TZ", tz, 1); tzset(); }
static void at(int y, int mo, int d, int h, int mi) { struct tm t = {.tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi, .tm_isdst = -1}; NOW = mktime(&t); }
static void play(int sec) { for (int i = 0; i < sec * 20; ++i) { T += 50; if (!(T % 1000)) ++NOW; games_time_tick(1); } }
static long long day(int ymd) { return games_days_range(NULL, NULL, games_days_from_ymd(ymd), 1, NULL); }
/* every start drops its last part of a second, so a sum over many starts is a little under */
static int near(long long a, long long b) { return a >= b - 8 && a <= b + 2; }
static void words(FILE *f) {
    static const char *const NM[3] = {"most", "last", "done"};
    game_sums_t s; long long d[14];
    games_stats_sums(&s);
    fprintf(f, "total %lld today %lld week %lld clock %d day0 %d span %d games %d finished %d\ndays", s.total, s.today, s.week, s.clock, s.day0, s.span, s.games, s.finished);
    games_stats_days(NULL, NULL, 14, d);
    for (int i = 0; s.clock && i < 14; ++i) fprintf(f, " %lld", d[i]);
    fputc('\n', f);
    for (int k = 0; k < 3; ++k) {
        game_stat_t *v; int n = games_stats_list((stats_sort_t)k, &v);
        for (int i = 0; i < n; ++i) {
            fprintf(f, "%s %s/%s [%s] %lld %d %lld %lld gone %d done %lld %lld", NM[k], v[i].folder, v[i].rel, v[i].title, v[i].secs, v[i].plays, v[i].first,
                    v[i].last, !v[i].rom, v[i].done ? v[i].done_when : -1, v[i].done ? v[i].done_secs : -1);
            games_stats_days(v[i].folder, v[i].rel, 14, d);
            for (int j = 0; s.clock && j < 14; ++j) fprintf(f, " %lld", d[j]);
            fputc('\n', f);
        }
        free(v);
    }
}
static double ms(struct timespec a) { struct timespec b; clock_gettime(CLOCK_MONOTONIC, &b); return (double)(b.tv_sec - a.tv_sec) * 1e3 + (double)(b.tv_nsec - a.tv_nsec) / 1e6; }
static void put(const char *p) { FILE *f = fopen(p, "w"); assert(f); fputc('x', f); fclose(f); }
int main(int argc, char **argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 2) {   /* a card with fixed answers */
        zone("WIB-7"); NOW = !strcmp(argv[2], "none") ? 1000 : 1798250400;
        games_lib_rescan(); FILE *f = fopen(argv[1], "w"); words(f); fclose(f); games_index_shutdown(); return 0;
    }
    zone("WIB-7"); at(2026, 12, 26, 23, 58);
    int n; games_lib_rescan(); const game_rom_t *r = games_lib_roms(games_sys_find("gba"), &n); assert(n >= 2);
    const char *rel = games_lib_rel(&r[0]), *rel1 = games_lib_rel(&r[1]);
    assert(!games_days_since());
    games_time_begin(&r[0]); play(300); games_time_end();
    assert(near(day(20261226), 120) && near(day(20261227), 180) && near(games_time_of(&r[0])->secs, 300)); puts("midnight in the middle: 2 min to the old day, 3 to the new one");
    games_time_load(); assert(near(day(20261226), 120) && near(day(20261227), 180) && games_days_ymd(games_days_since()) == 20261226); puts("days read back from the card");
    games_time_begin(&r[0]); play(60); at(2026, 12, 28, 10, 0); play(60); at(2026, 12, 27, 9, 0); play(60); games_time_end();
    assert(near(day(20261227), 300) && near(day(20261228), 60)); puts("the clock jumps forward and back: each minute on the day that was shown");
    at(2026, 12, 29, 1, 0); games_time_begin(&r[1]); play(60); zone("UTC0"); play(60); games_time_end();
    assert(near(day(20261229), 60) && near(day(20261228), 120)); zone("WIB-7"); games_time_load();
    assert(near(day(20261229), 60) && near(day(20261228), 120)); puts("another time zone: new minutes on its day, old ones stay");
    NOW = 1000; games_time_begin(&r[0]); play(60);
    at(2026, 12, 30, 12, 0); play(60); games_time_end(); assert(near(day(20261230), 60)); game_sums_t s; games_stats_sums(&s);
    assert(near(s.total, 600 + 60 + 60) && near(s.week, 660) && s.span == 5 && near(s.today, 60)); puts("clock not set: in the total, on no day; days again once it is set");
    NOW = 1000; games_stats_sums(&s); assert(!s.clock && !s.week && !s.today && s.day0 == 20261226 && near(s.total, 720)); puts("no clock: only the total");
    at(2027, 1, 2, 0, 10); games_time_add(r[1].path, 1800); assert(near(day(20270102), 600) && near(day(20270101), 1200)); puts("a port over midnight: split");
    const char *f = games_lib_console(games_sys_find("gba"))->folder;
    assert(!games_done_set(f, rel, 1) && games_lib_roms(games_sys_find("gba"), NULL)[0].finished && games_done_of(f, rel)->when == NOW && games_done_of(f, rel)->secs == games_time_of(&r[0])->secs);
    assert(games_done_path(r[0].path, NOW - 5) && !games_done_path(r[0].path, NOW + 5) && !games_done_path(r[1].path, 1)); puts("finished: date and time kept; played again since: offered again");
    assert(!games_fav_set(games_sys_find("gba"), 1, 1)); game_stat_t *v; assert(games_stats_list(STATS_DONE, &v) == 1 && v[0].done); free(v);
    games_time_clear(); games_stats_sums(&s); assert(!s.total && !s.day0 && s.finished == 1 && games_lib_roms(games_sys_find("gba"), NULL)[1].favorite); games_time_load(); games_stats_sums(&s);
    assert(!s.total && !s.day0 && s.finished == 1); puts("clear history: time and days gone, finished and favorites stay");
    assert(!games_done_set(f, rel, 0) && !games_done_count()); puts("not finished after all");
    games_time_begin(&r[0]); play(120); games_time_end(); games_time_begin(&r[1]); play(120); games_time_end(); assert(!games_done_set(f, rel1, 1));
    char gone[64]; snprintf(gone, sizeof(gone), "%s", rel1); assert(!unlink(r[1].path)); games_lib_rescan();
    assert(games_stats_list(STATS_MOST, &v) == 2); int gi = strcmp(v[0].rel, gone) ? 1 : 0; assert(!v[gi].rom && near(v[gi].secs, 120) && v[gi].done); free(v); games_stats_sums(&s); assert(near(s.total, 240));
    assert(!games_stats_forget(f, gone)); games_time_load(); games_stats_sums(&s); assert(near(s.total, 120) && near(s.today, 120) && !s.finished && s.games == 1); puts("gone from the card: listed with its time; forgotten alone");
    games_time_begin(&r[0]); play(60); assert(!games_marks_edit("forget.tsv", "gba", "not here.gba", "") && !games_marks_edit("forget.tsv", f, rel, "")); games_marks_poll(); games_time_end();
    assert(games_time_get(f, rel, &(game_time_t){0})); games_time_load(); assert(!games_time_get(f, rel, &(game_time_t){0}) && !games_time_count());
    games_marks_poll(); games_time_begin(&r[0]); play(120); games_time_end(); games_time_load(); assert(games_time_count() == 1); puts("forgotten in a browser: gone here once no game runs, and only once");
    for (int k = 0; k < 4; ++k) if (!fork()) { for (int i = 0; i < 25; ++i) { char x[32]; snprintf(x, sizeof(x), "p%d-%d.nes", k, i); if (games_marks_edit("finished.tsv", "nes", x, "1\t2")) _exit(1); } _exit(0); }
    for (int k = 0, st; k < 4; ++k) { wait(&st); assert(!st); }
    assert(games_marks_poll() && games_done_count() == 100 && !games_marks_poll()); puts("four programs marking at once: no mark lost");
    games_time_clear(); 
    for (int i = 0; i < 300; ++i) { char p[600]; snprintf(p, sizeof(p), "%s/roms/snes/Game %03d.sfc", getenv("POCKET_FILES_ROOT"), i); put(p); }
    games_lib_rescan(); r = games_lib_roms(games_sys_find("snes"), &n); assert(n == 300);
    char p[600]; snprintf(p, sizeof(p), "%s/.pocketos/playtime.tsv", getenv("POCKET_FILES_ROOT")); FILE *o = fopen(p, "w");
    for (int i = 0; i < 300; ++i) fprintf(o, "snes\t%s\t%d\t9\t%lld\t%lld\n", games_lib_rel(&r[i]), 730 * 60, (long long)NOW - i, (long long)NOW - i * 7); fclose(o); games_time_load();
    int today = games_days_today(); for (int d = 799; d >= 0; --d) for (int g = 0; g < 26; ++g) games_days_add(today - d, "snes", games_lib_rel(&r[(d * 7 + g) % 300]), 60);
    long long d[730]; int k = 0; for (int i = 0; i < 800; ++i) k += games_days_range(NULL, NULL, today - i, 1, NULL) > 0;
    assert(k == DAYS_MAX / 26 && today - games_days_since() == k - 1); puts("bounded: the oldest days go, the first day moves up");
    struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0); games_stats_sums(&s); games_stats_days(NULL, NULL, 730, d); k = games_stats_list(STATS_MOST, &v); free(v); double a = ms(t0); assert(k == 300);
    clock_gettime(CLOCK_MONOTONIC, &t0); games_stats_days("snes", games_lib_rel(&r[5]), 730, d); double b = ms(t0);
    games_time_begin(&r[0]); play(20); clock_gettime(CLOCK_MONOTONIC, &t0); games_time_end(); double w = ms(t0); clock_gettime(CLOCK_MONOTONIC, &t0); games_time_load(); double l = ms(t0);
    printf("300 games, two years, %d entries: open %.2f ms, one game %.2f ms, read from disk %.1f ms, save %.1f ms\n", DAYS_MAX, a, b, l, w);
    games_time_shutdown(); games_index_shutdown(); puts("ALL PASSED"); return 0;
}
C
C2="$D/card2"; mkdir -p "$C2/.pocketos" "$C2/roms/gba/sub" "$C2/roms/snes" "$C2/roms/nes"
: > "$C2/roms/gba/One.gba"; : > "$C2/roms/gba/Two.gba"
G=$S/domains/games
make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h"
${CC:-cc} -std=c11 -g -O2 -Wall -Wextra -fsanitize=undefined -fno-sanitize-recover -I"$S" -I"$D/obj/device" $(pkg-config --cflags sdl2) "$D/s.c" "$D/time.c" "$G/games_days.c" "$G/games_stats.c" \
  "$G/games_marks.c" "$G/games_fav.c" "$G/games_index.c" "$G/games_library.c" "$G/games_systems.c" "$S/core/job1.c" "$S/core/fsx.c" -o "$D/s" $(pkg-config --libs sdl2) -lpthread
export POCKETOS_SNAPSHOT=  POCKET_ROMS_DIR=
(cd "$D" && POCKET_FILES_ROOT="$C2" ./s)

F=$PWD/daemons/pocket-webd/testdata/games; C3="$D/card3"; mkdir -p "$C3/.pocketos" "$C3/roms/gba/sub" "$C3/roms/nes"
cp "$F"/*.tsv "$C3/.pocketos/"; rm "$C3/.pocketos/games.tsv"
: > "$C3/roms/gba/Star Hopper.gba"; : > "$C3/roms/gba/sub/Garden Quest.gba"; : > "$C3/roms/nes/Brick Day.nes"; : > "$C3/roms/nes/Never.nes"
for w in "expected.txt date" "expected-no-clock.txt none"; do
  set -- $w
  POCKET_FILES_ROOT="$C3" "$D/s" "$D/$1" "$2"
  if [ "${UPDATE:-0}" = 1 ]; then cp "$D/$1" "$F/$1"; else diff -u "$F/$1" "$D/$1"; fi
done
cut -f1-6 "$F/games.tsv" | grep -v '^[vr]' | sort > "$D/a"; cut -f1-6 "$C3/.pocketos/games.tsv" | grep -v '^[vr]' | sort > "$D/b"; diff -u "$D/a" "$D/b"
echo "a card with known answers: right (the same answers are checked in pocket-webd)"
