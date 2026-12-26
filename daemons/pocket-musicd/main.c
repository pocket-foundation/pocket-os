/* SPDX-License-Identifier: AGPL-3.0-only */
#define _GNU_SOURCE
#include "audio_engine.h"
#include "remote_out.h"
#include "eq.h"
#include "ffdec.h"
#include "folder_scan.h"
#include "music_client.h"
#include "music_lists.h"
#include "music_playlists.h"
#include "music_tags.h"
#include "music_info.h"
#include "tag_cache.h"

#include <fcntl.h>
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

typedef struct { int flags, track_cdb, album_cdb, track_pk, album_pk; } rg_t;   /* mtag_t rg_* */

typedef struct {
    char path[512];
    char title[128];
    char artist[128];
    char album[128];
    char folder[128];
    int  dur_sec;
    int  liked;    /* path is in music_likes.txt */
    int  track;    /* tag track number, else a "01. " file-name prefix, 0 = none */
    char albumartist[128];
    int  disc;     /* tag disc number, 0 = none */
    int  year;     /* tag year, 0 = none */
    rg_t rg;       /* ReplayGain tags (not in LIST: playback only) */
    int  video;    /* a video item (mixed queue): never played here, the UI plays it (vseq) */
    long long added;   /* the file's time: the web companion's "newest first"; 0 = not known */
    int  uid;      /* queue row: its own number while it is in the queue (JUMP); library: 0 */
    int  turn;     /* a browser's list: when it was played in this round, 0 = not yet, -1 = its file is gone */
    int  autop;    /* added by itself (refill_locked) */
    int  soon;     /* put in as "play next": before the other songs, shuffle too */
} daemon_track_t;

/* Two buffers, one active queue: the scanned library (g_lib) and g_q, which
 * holds either a folder (PLAYDIR from Files, q=1) or a list of library tracks
 * (QUEUE from an album / artist / playlist, q=2). g_tracks/g_track_count always
 * name the active one, so playback, NEXT/PREV, SELECT, LIST and STATUS follow
 * whichever the user started from; LIBSELECT returns to the library without
 * rescanning it. g_gen bumps whenever either list changes (clients refetch).
 * Both buffers grow on demand up to POCKET_MUSIC_MAX_TRACKS. */
static daemon_track_t *g_lib;
static int g_lib_cap = 0;
static daemon_track_t *g_q;
static int g_q_cap = 0;
static daemon_track_t *g_tracks;
static int g_track_count = 0;
static int g_lib_count = 0;
static int g_lib_more = 0;     /* audio files found past the cap (not listed) */
static int g_lib_real = 0;     /* library holds real files (not the POCKET_DEMO list) */
static int g_folder_q = 0;     /* 0 = library, 1 = folder queue, 2 = list queue (g_tracks == g_q) */
static int *g_by_path;         /* library indices sorted by path (playlist lookup) */
static int g_eq_dirty = 0;     /* EQ / playback setting changed: music.conf is written 2 s after the last change */
static time_t g_eq_changed = 0;
static music_conf_t g_conf;    /* music.conf: EQ, crossfade, ReplayGain (docs/ux/music-playback.md) */
/* Gapless queueing: every opened track gets a fresh id; the player reports
 * which id is being heard, so a switch it made on its own (end of track ->
 * pre-opened next) moves g_index here. */
static int g_id_seq = 0;
static int g_cur_id = 0;       /* id of g_tracks[g_index] (or the PLAYFILE track) */
static int g_next_id = 0;      /* id of the armed next track, 0 = none */
static int g_next_index = -1;  /* its queue index */
static int g_armed_for = 0;    /* g_cur_id the next track was decided for (incl. "none: end of queue") */
static int g_force_next = -1;  /* queue index a "play next" (QADD at g_index + 1) put there: one shot, shuffle too */
static rg_t g_custom_rg;       /* PLAYFILE track's ReplayGain tags */
static int g_gen = 0;
/* A list started from a browser (WEB / WEBAUTO before the request) stays as it was
 * opened: shuffle plays each item once per round without moving any, and PREV goes
 * back to what was played. g_auto: it came from the library, so random songs follow
 * when it runs out. Lists started on the handheld are not touched by any of this. */
static int g_web = 0;
static int g_auto = 0;
static int g_turn = 0;         /* the last item's turn */
static int g_uid = 0;
static int g_qrev = 0;         /* bumps when the queue's rows change ... */
static int g_lid = 0;          /* another list plays (not: the same one, edited) */
static int g_lrev = 0;         /* ... and when the library, likes or playlists do (g_gen: either) */
#define AUTO_LEFT 5            /* this many items left to play, or fewer: more are added */
#define AUTO_ADD  20
#define AUTO_LIST 500          /* a longer list loses played items from its top ... */
#define AUTO_KEEP 100          /* ... but never the last ones before the current */
/* Mixed queues (docs/ux/01-media-apps.md §4): a Files folder or a playlist may
 * hold videos. Reaching one stops the audio here and bumps g_vseq; the UI sees it
 * in STATUS (kind=1), plays the file in libmpv and sends NEXT at its end. */
static int g_vseq = 0;
static int g_miss = 0;         /* bumps per item skipped because its file is gone */
static int g_index = 0;
static int g_playing = 0;
static int g_pos_sec = 0;
static int g_volume = 85;
static int g_has_real_files = 0;
static int g_shuffle = 0;
static int g_repeat = 0; /* 0=off, 1=all, 2=one */
static char g_custom_title[128] = {0};
static char g_custom_path[600] = {0};
static int g_custom_dur = 0;
static int g_using_custom = 0;
static int g_loaded_once = 0;
/* RELEASE/ACQUIRE (PortMaster handoff): while released the PCM device is closed so a port can
 * open ALSA; the track + position are kept and restored PAUSED on ACQUIRE (never auto-play). */
static int g_released = 0;
static int g_rel_engine = 0;   /* engine was open before RELEASE */
static int g_rel_loaded = 0;   /* a real file was loaded before RELEASE */
static int g_rel_custom = 0;   /* it was a PLAYFILE track (g_custom_path) */
static int g_rel_pos = 0;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_tick_cv = PTHREAD_COND_INITIALIZER;   /* ticker: idle until playing or EQ dirty */
static volatile sig_atomic_t g_running = 1;

/* Self-pipe: the accept loop blocks in poll() with no timeout, and a signal may
 * land on any thread (audio engine, ticker); the pipe wakes the loop anyway. */
static int g_sig_pipe[2] = {-1, -1};
static void on_sig(int s) {
    (void)s;
    g_running = 0;
    if (g_sig_pipe[1] >= 0) { ssize_t n = write(g_sig_pipe[1], "x", 1); (void)n; }
}

/* Make room for `need` tracks in *buf (capacity *cap); 0 = ok. */
static int grow(daemon_track_t **buf, int *cap, int need) {
    if (need <= *cap) return 0;
    if (need > POCKET_MUSIC_MAX_TRACKS) return -1;
    int nc = *cap ? *cap * 2 : 256;
    if (nc < need) nc = need;
    if (nc > POCKET_MUSIC_MAX_TRACKS) nc = POCKET_MUSIC_MAX_TRACKS;
    daemon_track_t *n = realloc(*buf, (size_t)nc * sizeof(daemon_track_t));
    if (!n) return -1;
    if (g_tracks == *buf) g_tracks = n;
    *buf = n;
    *cap = nc;
    return 0;
}

static int has_audio_ext(const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot) return 0;
    return strcasecmp(dot, ".mp3") == 0 || strcasecmp(dot, ".flac") == 0 ||
           strcasecmp(dot, ".wav") == 0 || ffdec_wants(name);   /* .opus .m4a .aac .ogg .oga: FFmpeg */
}

static int cmp_track(const void *a, const void *b) {
    return strcasecmp(((const daemon_track_t *)a)->title, ((const daemon_track_t *)b)->title);
}

static void trim_spaces(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (unsigned char)s[len - 1] <= ' ') s[--len] = '\0';
    size_t lead = 0;
    while (s[lead] && (unsigned char)s[lead] <= ' ') lead++;
    if (lead > 0) memmove(s, s + lead, len - lead + 1);
}

static void sanitize_field(char *s, const char *fallback) {
    for (char *p = s; *p; ++p) {
        if (*p == '|') *p = '-';
        else if (*p == '\r' || *p == '\n') *p = ' ';
    }
    trim_spaces(s);
    if (s[0] == '\0') snprintf(s, 128, "%s", fallback);
}

/* Tags (cached by path + size + mtime during a scan, tag_cache.c), then the
 * file name ("01. Artist - Title"), then the folder name for the album. */
static void read_tags(const char *path, const struct stat *st, mtag_t *tg) {
    if (st && tagc_lookup(path, (int64_t)st->st_size, (int64_t)st->st_mtime, tg)) {
        tagc_put(path, (int64_t)st->st_size, (int64_t)st->st_mtime, tg, 0);
        return;
    }
    if (mtag_read(path, tg) != 0) memset(tg, 0, sizeof(*tg));
    if (st) tagc_put(path, (int64_t)st->st_size, (int64_t)st->st_mtime, tg, 1);
}

/* album_hint: the containing folder's name, NULL for files in the music root. */
static void extract_metadata(const char *path, const char *dir_leaf, const char *album_hint, const char *fname,
                             daemon_track_t *t, const struct stat *st) {
    t->video = 0;   /* list buffers are reused and grown without clearing */
    t->added = st ? (long long)st->st_mtime : 0;
    snprintf(t->folder, sizeof(t->folder), "%.127s", (dir_leaf && dir_leaf[0]) ? dir_leaf : "Music");
    sanitize_field(t->folder, "Music");
    mtag_t tg;
    read_tags(path, st, &tg);

    char clean[128] = "";   /* "Some.Album.MP3" -> "Some Album" */
    if (album_hint && album_hint[0]) {
        snprintf(clean, sizeof(clean), "%.127s", album_hint);
        for (char *p = clean; *p; ++p) if (*p == '.' || *p == '_') *p = ' ';
        trim_spaces(clean);
        size_t clen = strlen(clean);
        if (clen >= 4 && (strcasecmp(clean + clen - 4, " MP3") == 0 || strcasecmp(clean + clen - 4, " OGG") == 0)) clean[clen - 4] = '\0';
        else if (clen >= 5 && strcasecmp(clean + clen - 5, " FLAC") == 0) clean[clen - 5] = '\0';
        trim_spaces(clean);
    }

    char stem[256];
    snprintf(stem, sizeof(stem), "%.255s", fname);
    char *dot = strrchr(stem, '.');
    if (dot && dot != stem) *dot = '\0';
    const char *p = stem;
    int nd = 0, fn_track = 0;
    while (isdigit((unsigned char)p[nd]) && nd < 4) nd++;
    if (nd >= 1 && nd <= 3) {
        const char *after = NULL;
        if (p[nd] == '.' && p[nd + 1] == ' ') after = p + nd + 2;
        else if (strncmp(p + nd, " - ", 3) == 0) after = p + nd + 3;
        else if (p[nd] == ' ') after = p + nd + 1;
        if (after) {
            while (*after == ' ') after++;
            if (*after != '\0') { fn_track = atoi(p); p = after; }
        }
    }
    char fn_artist[128] = "";
    const char *fn_title = p, *sep = strstr(p, " - ");
    if (sep && sep != p && sep[3] != '\0') {
        snprintf(fn_artist, sizeof(fn_artist), "%.*s", (int)(sep - p < 127 ? sep - p : 127), p);
        fn_title = sep + 3;
    }
    snprintf(t->title, sizeof(t->title), "%.127s", tg.title[0] ? tg.title : fn_title);
    snprintf(t->artist, sizeof(t->artist), "%.127s", tg.artist[0] ? tg.artist : fn_artist);
    snprintf(t->album, sizeof(t->album), "%.127s", tg.album[0] ? tg.album : clean);
    snprintf(t->albumartist, sizeof(t->albumartist), "%.127s", tg.albumartist);
    sanitize_field(t->title, stem[0] ? stem : "Untitled");
    sanitize_field(t->artist, "");     /* empty = unknown: the UI words it */
    sanitize_field(t->album, "");
    sanitize_field(t->albumartist, "");
    t->track = tg.track ? tg.track : fn_track;
    t->disc = tg.disc;
    t->year = tg.year;
    t->dur_sec = tg.dur_sec;
    t->rg = (rg_t){tg.rg_flags, tg.rg_track_cdb, tg.rg_album_cdb, tg.rg_track_pk, tg.rg_album_pk};
    t->liked = lists_is_liked(t->path);
}

/* "show hidden folders" (Settings > storage, settings.conf show_hidden=1). Off:
 * skip dot-entries and folders holding a ".hidden" file, like the Files browser. */
static int g_show_hidden;

static void read_show_hidden(void) {
    const char *ov = getenv("POCKETOS_PREFS"), *root = getenv("POCKET_FILES_ROOT");
    char path[512], line[128];
    if (ov && ov[0]) snprintf(path, sizeof(path), "%.511s", ov);
    else snprintf(path, sizeof(path), "%.480s/.pocketos/settings.conf", (root && root[0]) ? root : "/mnt/SD1");
    g_show_hidden = 0;
    FILE *fp = fopen(path, "r");
    if (!fp) return;
    while (fgets(line, sizeof(line), fp))
        if (strncmp(line, "show_hidden=", 12) == 0) g_show_hidden = atoi(line + 12) == 1;
    fclose(fp);
}

#define SCAN_DEPTH 6   /* music/a/b/c/d/e/f */

static void scan_dir(const char *dir_path, int depth) {
    DIR *d = opendir(dir_path);
    if (!d) return;

    char clean_dir[512];
    snprintf(clean_dir, sizeof(clean_dir), "%.511s", dir_path);
    size_t dlen = strlen(clean_dir);
    while (dlen > 1 && clean_dir[dlen - 1] == '/') clean_dir[--dlen] = '\0';
    const char *slash = strrchr(clean_dir, '/');
    const char *leaf = slash ? (slash + 1) : clean_dir;
    if (!leaf[0]) leaf = "Music";

    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;
        if (!g_show_hidden && ent->d_name[0] == '.') continue;
        char full[768];
        snprintf(full, sizeof(full), "%.500s/%.255s", clean_dir, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            char mark[800];
            snprintf(mark, sizeof(mark), "%s/.hidden", full);
            if (!g_show_hidden && access(mark, F_OK) == 0) continue;
            if (depth < SCAN_DEPTH) scan_dir(full, depth + 1);
            continue;
        }
        if (!S_ISREG(st.st_mode) || !has_audio_ext(ent->d_name)) continue;
        if (strlen(full) >= sizeof(g_lib[0].path) || grow(&g_lib, &g_lib_cap, g_lib_count + 1) != 0) {
            g_lib_more++;   /* over the cap (or the path cannot be stored): counted, not listed */
            continue;
        }
        daemon_track_t *t = &g_lib[g_lib_count++];
        snprintf(t->path, sizeof(t->path), "%s", full);
        lists_path_norm(t->path);
        extract_metadata(t->path, leaf, depth > 0 ? leaf : NULL, ent->d_name, t, &st);
        g_lib_real = 1;
    }
    closedir(d);
}

static const char *g_music_dir;

static int cmp_by_path(const void *a, const void *b) {
    return strcasecmp(g_lib[*(const int *)a].path, g_lib[*(const int *)b].path);
}

/* Library index of a normalised path (case-insensitive: exFAT), -1 if absent. */
static int find_lib_path(const char *path) {
    int lo = 0, hi = g_lib_real ? g_lib_count : 0;
    while (g_by_path && lo < hi) {
        int mid = (lo + hi) / 2, c = strcasecmp(g_lib[g_by_path[mid]].path, path);
        if (c == 0) return g_by_path[mid];
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    return -1;
}

/* #EXTINF text of a library track: "artist - title" (title alone when untagged). */
static void describe_lib(int li, char *info, size_t cap, int *secs) {
    if (li < 0 || li >= g_lib_count) return;
    const daemon_track_t *t = &g_lib[li];
    if (t->artist[0]) snprintf(info, cap, "%s - %s", t->artist, t->title);
    else snprintf(info, cap, "%s", t->title);
    *secs = t->dur_sec > 0 ? t->dur_sec : -1;
}

static int find_pl_item(const char *path);

static void load_library(const char *dir_path) {
    g_music_dir = dir_path;
    read_show_hidden();
    g_lib_count = 0;
    g_lib_more = 0;
    g_lib_real = 0;
    g_gen++;
    g_lrev++;
    if (grow(&g_lib, &g_lib_cap, 1) != 0 || grow(&g_q, &g_q_cap, 1) != 0) {   /* never NULL */
        fprintf(stderr, "pocket-musicd: out of memory\n");
        exit(1);
    }
    if (dir_path && dir_path[0]) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        tagc_begin();
        scan_dir(dir_path, 0);
        int hits = tagc_end();
        if (g_lib_count > 1) qsort(g_lib, (size_t)g_lib_count, sizeof(daemon_track_t), cmp_track);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        fprintf(stderr, "pocket-musicd: scanned %d files in %ld ms (%d from the tag cache)\n", g_lib_count,
                (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000), hits);
    }
    free(g_by_path);
    g_by_path = g_lib_count > 0 ? malloc((size_t)g_lib_count * sizeof(int)) : NULL;
    if (g_by_path) {
        for (int i = 0; i < g_lib_count; ++i) g_by_path[i] = i;
        qsort(g_by_path, (size_t)g_lib_count, sizeof(int), cmp_by_path);
    }
    static const pl_lib_t lib = {find_pl_item, describe_lib};
    pl_scan(dir_path, &lib);

    const char *demo_env = getenv("POCKET_DEMO");
    if (g_lib_count == 0 && demo_env && demo_env[0] && (demo_env[0] != '0' || demo_env[1] != '\0')) {
        const daemon_track_t demo[] = {
            {"", "Midnight City Drive", "Kavinsky & Neon",  "Night Drive OST", "Night.Drive.OST.MP3",  245, 0, 0, "", 0, 0, {0, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 0},
            {"", "Warm Tape Glow",      "Kavinsky & Neon",  "Night Drive OST", "Night.Drive.OST.MP3",  261, 0, 0, "", 0, 0, {0, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 0},
            {"", "Corridors of Time",   "Yasunori Mitsuda", "Chrono Acoustic", "Chrono.Acoustic.FLAC", 222, 0, 0, "", 0, 0, {0, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 0},
            {"", "Rainy Shibuya",       "Nujabes Tribute",  "Chrono Acoustic", "Chrono.Acoustic.FLAC", 198, 0, 0, "", 0, 0, {0, 0, 0, 0, 0}, 0, 0, 0, 0, 0, 0},
        };
        if (grow(&g_lib, &g_lib_cap, (int)(sizeof(demo) / sizeof(demo[0]))) == 0) {
            g_lib_count = (int)(sizeof(demo) / sizeof(demo[0]));
            memcpy(g_lib, demo, sizeof(demo));
        }
    }
    if (!g_folder_q) {   /* a folder / list queue in use stays put; only the library changed */
        g_tracks = g_lib;
        g_track_count = g_lib_count;
        g_has_real_files = g_lib_real;
    }
}

static int accept_audio(const char *name) { return has_audio_ext(name); }
static int accept_media(const char *name) { return has_audio_ext(name) || folder_video_ext(name); }

/* A video item: the file name (or a playlist's #EXTINF text) as its title. */
static void video_item(daemon_track_t *t, const char *path, const char *label, const char *folder) {
    memset(t, 0, sizeof(*t));
    snprintf(t->path, sizeof(t->path), "%.511s", path);
    const char *b = strrchr(path, '/');
    snprintf(t->title, sizeof(t->title), "%.127s", label && label[0] ? label : (b && b[1] ? b + 1 : path));
    char *dot = (label && label[0]) ? NULL : strrchr(t->title, '.');
    if (dot && dot != t->title) *dot = '\0';
    snprintf(t->folder, sizeof(t->folder), "%.127s", folder && folder[0] ? folder : "Videos");
    t->video = 1;
}

/* Playlist items: a library track, or a video file that is there (PL_VIDEO). */
static int find_pl_item(const char *path) {
    int li = find_lib_path(path);
    if (li < 0 && folder_video_ext(path) && access(path, R_OK) == 0) return PL_VIDEO;
    return li;
}

/* PLAYDIR: make the audio files directly inside `dir` the active queue, in the
 * Files browser's order, and return the index of `pick` (-1 = not playable). */
static void own_rows_locked(int n);

static int load_folder_locked(const char *dir, const char *pick, int sort, int show_hidden, int mixed) {
    int at = -1, max = FOLDER_SCAN_CAP < POCKET_MUSIC_MAX_TRACKS ? FOLDER_SCAN_CAP : POCKET_MUSIC_MAX_TRACKS;
    if (strlen(dir) + FOLDER_NAME_MAX >= sizeof(g_q[0].path)) return -1;   /* every path must fit */
    char (*names)[FOLDER_NAME_MAX] = malloc((size_t)max * FOLDER_NAME_MAX);   /* transient, 256 KB */
    if (!names) return -1;
    int n = folder_scan(dir, pick, sort, show_hidden, mixed == 2 ? folder_video_ext : mixed ? accept_media : accept_audio, names, max, &at);
    if (n <= 0 || at < 0 || grow(&g_q, &g_q_cap, n) != 0) { free(names); return -1; }
    const char *slash = strrchr(dir, '/');
    const char *leaf = (slash && slash[1]) ? slash + 1 : dir;
    for (int i = 0; i < n; ++i) {
        daemon_track_t *t = &g_q[i];
        snprintf(t->path, sizeof(t->path), "%s/%s", dir, names[i]);
        lists_path_norm(t->path);
        if (folder_video_ext(names[i])) { char p[512]; snprintf(p, sizeof(p), "%s", t->path); video_item(t, p, NULL, leaf); continue; }
        int li = find_lib_path(t->path);   /* a library file: its tags are known */
        if (li >= 0) *t = g_lib[li];
        else extract_metadata(t->path, leaf, leaf, names[i], t, NULL);
    }
    free(names);
    g_tracks = g_q;
    g_track_count = n;
    g_folder_q = 1;
    own_rows_locked(n);
    if (!g_has_real_files) audio_init();
    g_has_real_files = 1;
    return at;
}

/* The queue was made anew: fresh numbers, nothing played, nobody's list until said. */
static void own_rows_locked(int n) {
    for (int i = 0; i < n; ++i) { g_q[i].uid = ++g_uid; g_q[i].turn = g_q[i].autop = g_q[i].soon = 0; }
    g_web = g_auto = 0;
    g_force_next = -1;
    g_gen++;
    g_qrev++;
    g_lid++;
}

/* QUEUE: the given library tracks, in order, become the active queue. An index
 * below 0 is a playlist's video item: -1 - (playlist * PL_MAX_ITEMS + position). */
static int load_list_locked(const int *idx, int n) {
    if (n <= 0 || grow(&g_q, &g_q_cap, n) != 0) return -1;
    for (int i = 0; i < n; ++i) {
        if (idx[i] >= 0) { g_q[i] = g_lib[idx[i]]; continue; }
        int code = -1 - idx[i];
        const playlist_t *pl = pl_get(code / PL_MAX_ITEMS);
        const pl_item_t *it = &pl->it[code % PL_MAX_ITEMS];
        video_item(&g_q[i], it->path, it->info, pl->name);
    }
    g_tracks = g_q;
    g_track_count = n;
    g_folder_q = 2;
    own_rows_locked(n);
    if (g_lib_real && !g_has_real_files) audio_init();
    if (g_lib_real) g_has_real_files = 1;
    return 0;
}

static void use_library_locked(void) {
    if (!g_folder_q) return;
    g_tracks = g_lib;
    g_track_count = g_lib_count;
    g_folder_q = 0;
    g_lid++;
    g_web = g_auto = 0;
    g_force_next = -1;
    g_gen++;
    g_qrev++;
    if (g_lib_real && !g_has_real_files) audio_init();
    if (g_lib_real) g_has_real_files = 1;
    if (g_index >= g_track_count) g_index = 0;
}

/* Response buffer: grows for LIST / LIBLIST / PLAYLISTS (sent after the lock is released). */
typedef struct { char *buf; size_t len, cap; } resp_t;

static void out_printf(resp_t *o, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void out_printf(resp_t *o, const char *fmt, ...) {
    for (int tries = 0; tries < 2; ++tries) {
        va_list ap;
        va_start(ap, fmt);
        int w = vsnprintf(o->buf + o->len, o->cap - o->len, fmt, ap);
        va_end(ap);
        if (w < 0) return;
        if ((size_t)w < o->cap - o->len) { o->len += (size_t)w; return; }
        size_t nc = o->cap * 2 + (size_t)w + 1;
        char *n = realloc(o->buf, nc);
        if (!n) { o->buf[o->len] = '\0'; return; }
        o->buf = n; o->cap = nc;
    }
}

/* One line per track: dur|title|artist|album|folder|liked|track|disc|year|albumartist|video|file time|type|number|automatic
 * (artist, album and albumartist may be empty = unknown). */
static int file_gone_locked(int i) { return g_tracks[i].path[0] && access(g_tracks[i].path, R_OK) != 0; }

static void list_tracks(const daemon_track_t *tr, int n, resp_t *o) {
    int look = tr == g_tracks && g_web;   /* a browser's list says which of its files are not there any more */
    for (int i = 0; i < n; ++i) {
        const char *dot = strrchr(tr[i].path, '.');
        out_printf(o, "%d|%s|%s|%s|%s|%d|%d|%d|%d|%s|%d|%lld|%.5s|%d|%d|%d\n", tr[i].dur_sec, tr[i].title, tr[i].artist, tr[i].album,
                   tr[i].folder, tr[i].liked, tr[i].track, tr[i].disc, tr[i].year, tr[i].albumartist, tr[i].video, tr[i].added,
                   dot && !strchr(dot, '/') && !strpbrk(dot, "|\r\n") ? dot + 1 : "", tr[i].uid, tr[i].autop, look && file_gone_locked(i));
    }
}

/* Set or clear the like on `path` and mirror it into both buffers. */
static int like_path_locked(const char *path, int on) {
    if (!path || !path[0] || lists_like_set(path, on) != 0) return -1;
    for (int i = 0; i < g_lib_count; ++i) if (strcmp(g_lib[i].path, path) == 0) g_lib[i].liked = on;
    if (g_tracks == g_q)
        for (int i = 0; i < g_track_count; ++i) if (strcmp(g_q[i].path, path) == 0) g_q[i].liked = on;
    g_gen++;
    g_lrev++;
    return 0;
}

/* A browser's list with shuffle: is there an item this round has not played yet? */
static int round_left_locked(void) {
    int n = 0;
    for (int i = 0; i < g_track_count; ++i) n += !g_q[i].turn && i != g_index;
    return n;
}

/* Nothing follows the current item. */
static int last_one_locked(void) {
    if (g_repeat) return 0;
    if (g_web && g_shuffle && g_force_next < 0) {
        int fwd = 0;   /* after PREV: what was played next already */
        for (int i = 0; g_q[g_index].turn > 0 && i < g_track_count; ++i) fwd |= g_q[i].turn > g_q[g_index].turn;
        return !fwd && round_left_locked() == 0;
    }
    return !g_shuffle && g_index + 1 >= g_track_count;
}

/* The next / previous row of a browser's list in shuffle: back and forth through what
 * was played, then the ones asked for, then any that is left; a full round starts over. */
static int pick_round_locked(int delta) {
    int cur = g_q[g_index].turn, best = -1, left = 0;
    for (int i = 0; i < g_track_count; ++i) {
        int t = g_q[i].turn;
        if (t > 0 && cur > 0 && (delta > 0 ? t > cur : t < cur) && (best < 0 || (delta > 0 ? t < g_q[best].turn : t > g_q[best].turn))) best = i;
    }
    if (best >= 0) return best;
    if (delta < 0) return g_index;
    for (int i = 0; i < g_track_count; ++i) if (!g_q[i].turn && g_q[i].soon && i != g_index) return i;
    left = round_left_locked();
    if (left == 0) {
        for (int i = 0; i < g_track_count; ++i) g_q[i].turn = 0;
        g_q[g_index].turn = ++g_turn;
        left = g_track_count - 1;
        if (left <= 0) return g_index;
    }
    int k = rand() % left;
    for (int i = 0; i < g_track_count; ++i) if (!g_q[i].turn && i != g_index && k-- == 0) return i;
    return g_index;
}

static int pick_next_index_locked(int delta) {
    if (g_track_count <= 0) return 0;
    /* What was already chosen to follow is what NEXT plays (both sides show it as up next). */
    if (delta > 0 && g_next_id && g_repeat != 2 && g_next_index >= 0 && g_next_index < g_track_count) return g_next_index;
    if (delta > 0 && g_force_next >= 0 && g_force_next < g_track_count && g_force_next != g_index) return g_force_next;
    if (g_web && g_shuffle && g_track_count > 1) return pick_round_locked(delta);
    if (g_shuffle && g_track_count > 1) {
        int next = rand() % (g_track_count - 1);
        if (next >= g_index) next++;
        return next;
    }
    return ((g_index + delta) % g_track_count + g_track_count) % g_track_count;
}

/* Linear ReplayGain for a track: off / track (album gain as fallback) /
 * album (track gain as fallback), + pre-amp, held under 0 dBFS by the
 * matching peak. 1.0 when off or untagged. */
static float rg_gain(const rg_t *r) {
    if (g_conf.rg_mode == 0 || !r) return 1.0f;
    int f = r->flags, cdb, pk;
    int album = (g_conf.rg_mode == 2 && (f & MTAG_RG_ALBUM)) || !(f & MTAG_RG_TRACK);
    if (album && !(f & MTAG_RG_ALBUM)) return 1.0f;
    if (album) { cdb = r->album_cdb; pk = (f & MTAG_RG_APEAK) ? r->album_pk : (f & MTAG_RG_TPEAK) ? r->track_pk : 0; }
    else { cdb = r->track_cdb; pk = (f & MTAG_RG_TPEAK) ? r->track_pk : 0; }
    float g = powf(10.0f, ((float)cdb / 100.0f + (float)g_conf.rg_preamp) / 20.0f);
    if (pk > 0 && g * ((float)pk / 100000.0f) > 1.0f) g = 100000.0f / (float)pk;
    return g;
}

static int g_out_lost;   /* bumps when a browser that was playing went away */
static unsigned g_touch; /* bumps with every command that runs the player (touches()) */

static int new_id(void) { if (++g_id_seq <= 0) g_id_seq = 1; return g_id_seq; }

/* Forget the armed next track (the player drops it too); re-decided on the next tick. */
static void reset_next_locked(int cancel) {
    if (cancel && g_next_id) audio_cancel_next();
    g_next_id = 0;
    g_next_index = -1;
    g_armed_for = 0;
}

/* Random songs of the library behind a list that came from it and runs out. They are
 * picked from the library in memory, none that is in the list already. A list of
 * AUTO_LIST items first loses played ones from its top (the pages keep their place
 * by the items' numbers). */
static void refill_locked(void) {
    if (!g_auto || !g_conf.autoplay || g_repeat || g_folder_q != 2 || g_using_custom || !g_lib_real || g_index >= g_track_count) return;
    if ((g_shuffle ? round_left_locked() : g_track_count - 1 - g_index) > AUTO_LEFT) return;
    unsigned char *in = calloc((size_t)g_lib_count + 1, 1);
    int *pool = malloc(((size_t)g_lib_count + 1) * sizeof(int)), n = 0, add;
    if (in && pool) {
        for (int i = 0; i < g_track_count; ++i) { int li = find_lib_path(g_q[i].path); if (li >= 0) in[li] = 1; }
        for (int i = 0; i < g_lib_count; ++i) if (!in[i]) pool[n++] = i;
    }
    free(in);
    add = n < AUTO_ADD ? n : AUTO_ADD;
    int cut = 0, over = g_track_count + add - AUTO_LIST;
    while (add > 0 && cut < over && cut < g_index - AUTO_KEEP && (!g_shuffle || g_q[cut].turn)) cut++;
    if (add > 0 && grow(&g_q, &g_q_cap, g_track_count - cut + add) == 0) {
        if (cut) {
            memmove(g_q, g_q + cut, (size_t)(g_track_count - cut) * sizeof(daemon_track_t));
            g_track_count -= cut; g_index -= cut;
            g_force_next = g_force_next >= cut ? g_force_next - cut : -1;
        }
        for (int i = 0; i < add; ++i) {
            int k = i + rand() % (n - i), li = pool[k];
            pool[k] = pool[i];
            daemon_track_t *t = &g_q[g_track_count++];
            *t = g_lib[li];
            t->uid = ++g_uid; t->autop = 1; t->turn = t->soon = 0;
        }
        g_gen++;
        g_qrev++;
    }
    free(pool);
}

/* Autoplay switched off: the random songs still to come leave the list. What played, and
 * what was added by hand, stays; so do rows above the current one that were passed over. */
static void drop_auto_locked(void) {
    int n = 0, at = g_index, force = g_force_next;
    if (g_folder_q != 2) return;
    for (int i = 0; i < g_track_count; ++i) {
        if (g_q[i].autop && !g_q[i].turn && (i > at || (g_shuffle && i != at))) { if (i == force) g_force_next = -1; continue; }
        if (i == at) g_index = n;
        if (i == force) g_force_next = n;
        if (n != i) g_q[n] = g_q[i];
        n++;
    }
    if (n == g_track_count) return;
    g_track_count = n;
    g_gen++;
    g_qrev++;
}

/* Another item is the current one now. */
static void mark_turn_locked(void) {
    if (g_folder_q && g_index >= 0 && g_index < g_track_count) {
        int top = 0;   /* going back through the round keeps its order; a click makes it the newest */
        for (int i = 0; i < g_track_count; ++i) if (g_q[i].turn > top) top = g_q[i].turn;
        if (g_q[g_index].turn <= 0) g_q[g_index].turn = g_turn = top + 1;
        g_q[g_index].soon = 0;
    }
}
static void moved_on_locked(void) { mark_turn_locked(); refill_locked(); }

/* Before a queue edit or a shuffle / repeat change: drop the armed next track.
 * Once the decoder already runs it (gapless switch, crossfade: up to ~0.6 s
 * before it is heard) it can't be dropped: it is the current track from now on
 * (else STATUS would stay on the old index with nothing armed after it), and
 * the edit applies relative to it. */
static void drop_next_locked(void) {
    if (g_next_id && !audio_cancel_next() && g_next_index >= 0 && g_next_index < g_track_count) {
        g_index = g_next_index;
        g_cur_id = g_next_id;
        if (g_force_next == g_index) g_force_next = -1;
        mark_turn_locked();   /* the caller refills: it may hold row numbers */
    }
    reset_next_locked(0);
}

/* Same album, next track number (or disc change to track 1): no crossfade, so
 * live albums and DJ mixes keep running (album continuity). */
static int album_continues(const daemon_track_t *c, const daemon_track_t *n) {
    if (!c->album[0] || strcasecmp(c->album, n->album) != 0 || strcasecmp(c->albumartist, n->albumartist) != 0) return 0;
    if (c->track <= 0 || n->track <= 0) return 0;
    return (n->disc == c->disc && n->track == c->track + 1) || (c->disc > 0 && n->disc == c->disc + 1 && n->track == 1);
}

/* Pre-open the track that follows (ARM_LEAD s before the end): the player
 * starts it on the sample boundary, or crossfades. Decided once per track. A
 * browser gets it as soon as the track plays: it must go on by itself when the
 * network drops or the phone is locked, so what it can't play is passed over here. */
#define ARM_LEAD 10
static void arm_next_locked(void) {
    g_armed_for = g_cur_id;
    if (!g_has_real_files || g_using_custom || g_track_count <= 0 || g_index >= g_track_count) return;
    int nx;
    if (g_repeat == 2) nx = g_index;
    else if (last_one_locked()) return;   /* end of the queue */
    else nx = pick_next_index_locked(+1);
    for (int k = 0; remote_on() && g_repeat != 2 && k < g_track_count && (file_gone_locked(nx) || (k && nx == g_index)); ++k) {
        if (!k) g_qrev++;    /* the list shows it as gone */
        if (g_web && g_shuffle) {   /* not there: counted as played */
            g_q[nx].turn = -1;
            if (last_one_locked()) return;
            nx = pick_round_locked(+1);
            continue;
        }
        if (g_repeat == 0 && !g_shuffle && nx + 1 >= g_track_count) return;
        nx = (nx + 1) % g_track_count;
    }
    const daemon_track_t *c = &g_tracks[g_index], *n = &g_tracks[nx];
    if (!n->path[0] || n->video || c->video) return;   /* a video: this one ends, then the UI or the browser's video player takes over */
    int xf = (g_repeat == 2 || album_continues(c, n)) ? 0 : g_conf.xfade;
    int id = new_id();
    if (audio_queue_next(n->path, id, rg_gain(&n->rg), xf) == 0) { g_next_id = id; g_next_index = nx; }
}

/* Follow the player: a gapless / crossfade switch moves g_index; time + length. */
static void sync_heard_locked(void) {
    if (!g_has_real_files || !g_loaded_once || (!g_using_custom && g_track_count <= 0)) return;
    player_state_t st;
    audio_state(&st);
    if (g_next_id && st.id == g_next_id) {
        if (g_next_index >= 0 && g_next_index < g_track_count) g_index = g_next_index;
        if (g_force_next == g_index) g_force_next = -1;
        g_cur_id = g_next_id;
        g_next_id = 0;
        g_next_index = -1;
        g_armed_for = 0;
        moved_on_locked();
    }
    if (st.id != g_cur_id) return;
    int *dur_ptr = g_using_custom ? &g_custom_dur : &g_tracks[g_index].dur_sec;
    g_pos_sec = (int)st.pos;
    if (st.len > 0.5) *dur_ptr = (int)st.len;
}

/* Resume needs a loaded sound. An ACQUIRE whose audio_init() failed (the device was
 * still busy) or a load that failed leaves none, and audio_resume() would then be a
 * silent no-op with g_playing = 1 forever: reopen the device and reload the current
 * track at the kept position instead. Returns 0 when a sound is ready. */
static int ensure_sound_locked(void) {
    if (!g_has_real_files || audio_sound_ready()) return 0;
    if (audio_init() != 0) return -1;
    if (g_using_custom ? !g_custom_path[0] : (g_track_count <= 0 || !g_tracks[g_index].path[0])) return -1;
    const char *p = g_using_custom ? g_custom_path : g_tracks[g_index].path;
    const rg_t *rg = g_using_custom ? &g_custom_rg : &g_tracks[g_index].rg;
    int id = new_id();
    if (audio_load_paused(p, g_volume, g_pos_sec, id, rg_gain(rg)) != 0) return -1;
    g_cur_id = id;
    fprintf(stderr, "pocket-musicd: reopened output and reloaded the track at %ds\n", g_pos_sec);
    return 0;
}

/* The last track ended with repeat off: stop, and park the track paused at 0:00
 * (A plays it from the start; the UI shows 00:00, not the end). */
static int item_video_locked(void) {
    return !g_using_custom && g_index >= 0 && g_index < g_track_count && g_tracks[g_index].video;
}
/* A video for the handheld's own screen: the UI plays it, not this daemon. With the
 * sound on a browser a video is an item like a song: that browser plays it. */
static int cur_video_locked(void) { return !remote_on() && item_video_locked(); }

static void rewind_stopped_locked(void) {
    g_playing = 0;
    g_pos_sec = 0;
    reset_next_locked(0);
    if (cur_video_locked()) { if (g_has_real_files) audio_stop_reset(); return; }   /* nothing to park here */
    if (g_using_custom ? !g_custom_path[0] : (g_track_count <= 0 || !g_tracks[g_index].path[0])) { audio_pause(); return; }
    const char *p = g_using_custom ? g_custom_path : g_tracks[g_index].path;
    const rg_t *rg = g_using_custom ? &g_custom_rg : &g_tracks[g_index].rg;
    int id = new_id();
    if (audio_load_paused(p, g_volume, 0, id, rg_gain(rg)) == 0) g_cur_id = id;
    else audio_pause();
}

/* The current item is a video: no sound here; the UI plays it (STATUS kind=1, vseq). */
static void start_video_locked(void) {
    reset_next_locked(1);
    if (g_has_real_files) audio_stop_reset();
    g_playing = 0;
    g_pos_sec = 0;
    g_loaded_once = 1;
    g_vseq++;
}

static void start_current_track_locked(void) {
    if (cur_video_locked()) { start_video_locked(); return; }
    if (g_has_real_files && audio_init() != 0) fprintf(stderr, "pocket-musicd: audio device unavailable\n");
    g_pos_sec = 0;
    g_playing = 1;
    g_loaded_once = 1;
    reset_next_locked(0);   /* audio_play_file drops anything queued */
    if (g_has_real_files && g_track_count > 0) {
        int id = new_id();
        if (audio_play_file(g_tracks[g_index].path, g_volume, id, rg_gain(&g_tracks[g_index].rg)) == 0) {
            g_cur_id = id;
            audio_get_time(&g_pos_sec, &g_tracks[g_index].dur_sec);
        } else {
            g_playing = 0;   /* show paused, not "playing" with no sound; the next PLAY retries */
        }
    }
}

/* OUTPUT: the sound goes to a browser (id) or comes back here (NULL), at the same
 * place. play 0 = it arrives paused. A video the UI was playing arrives paused at
 * the start: only the UI knows its place, and tells it (SEEKMS, PLAY). While the
 * audio device is lent out (RELEASE) a browser can play; coming back is refused
 * by the caller, or arrives paused (a lost browser). */
static int g_moved_id, g_moved_ms;   /* where the song goes on after a move, until the new output says so itself */
static int set_output_locked(const char *id, const char *name, int play) {
    int loaded = g_loaded_once && g_has_real_files, run = g_playing && play, vid = item_video_locked();
    double at = g_pos_sec;
    if (id && remote_on() && strcmp(id, remote_id()) == 0) { remote_rename(name); return 0; }
    if (!id && !remote_on()) return 0;
    if (loaded && !cur_video_locked()) {
        sync_heard_locked();
        vid = item_video_locked();
        player_state_t st;
        audio_state(&st);
        if (st.id == g_cur_id) at = remote_on() && !play ? remote_last_pos() : st.pos;
        g_pos_sec = (int)at;
    }
    reset_next_locked(1);
    if (remote_on()) remote_end();
    else { audio_stop_reset(); audio_rest(); }
    if (id) remote_begin(id, name);
    g_rel_loaded = 0;   /* lent out: ACQUIRE has nothing to put back, the track is loaded again below */
    if (!id && g_released) {   /* a game has the device: ACQUIRE puts the track back, paused */
        g_playing = 0;
        g_rel_engine = 1; g_rel_loaded = loaded && !vid; g_rel_custom = g_using_custom; g_rel_pos = (int)at;
        return 0;
    }
    if (!loaded) { g_playing = 0; return 0; }
    if (!id && vid) {   /* back on the handheld's screen: the UI goes on where the browser was */
        int pos = (int)at;
        if (run) start_video_locked();
        g_playing = 0;
        g_pos_sec = pos;
        return 0;
    }
    const char *p = g_using_custom ? g_custom_path : g_tracks[g_index].path;
    const rg_t *rg = g_using_custom ? &g_custom_rg : &g_tracks[g_index].rg;
    int tid = new_id();
    g_playing = 0;
    if (audio_init() != 0 || audio_load_paused(p, g_volume, at, tid, rg_gain(rg)) != 0) return 0;
    g_cur_id = g_moved_id = tid;
    g_moved_ms = (int)(at * 1000.0);
    if (run) { g_playing = 1; audio_resume(); }
    return 0;
}

/* The browser that was given up, as it was then: when it answers again and nobody
 * used the player since, it goes on as if it had never been away (a phone out of
 * reach for half a minute, a page that was loaded again). */
#define BACK_PLAYING 120   /* s: longer than this in silence and it comes back paused */
static struct { char id[40], name[64]; int seq, next, gen, playing; unsigned touch; time_t at; } g_gone;

static time_t mono_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }

/* The browser is not there any more: back here, paused at the last place it told.
 * Never sound from the handheld that nobody asked for. */
static void lose_output_locked(void) {
    snprintf(g_gone.id, sizeof(g_gone.id), "%s", remote_id());
    snprintf(g_gone.name, sizeof(g_gone.name), "%s", remote_name());
    g_gone.seq = remote_seq(); g_gone.next = g_next_id ? g_next_index : -1; g_gone.gen = g_gen;
    g_gone.playing = g_playing; g_gone.touch = g_touch; g_gone.at = mono_s();
    if (g_playing) g_out_lost++;
    set_output_locked(NULL, NULL, 0);
}

/* A report from the browser that was given up. 1 = it is the output again. */
static int back_again_locked(const char *id, const char *state) {
    if (remote_on() || !g_gone.id[0] || strcmp(id, g_gone.id) != 0 || g_touch != g_gone.touch || g_playing) return 0;
    int run = g_gone.playing && (strcmp(state, "playing") == 0 || strcmp(state, "ended") == 0 || mono_s() - g_gone.at < BACK_PLAYING);
    if (set_output_locked(id, g_gone.name, 0) != 0) return 0;
    g_gone.id[0] = '\0';
    remote_keep_seq(g_gone.seq);
    if (g_gone.next >= 0 && g_gone.next < g_track_count && g_gone.gen == g_gen && !g_using_custom) {
        int nid = new_id();   /* it may be playing this one already ("ended" is on its way) */
        if (audio_queue_next(g_tracks[g_gone.next].path, nid, 1.0f, 0) == 0) { g_next_id = nid; g_next_index = g_gone.next; g_armed_for = g_cur_id; }
    }
    if (run) { g_playing = 1; audio_resume(); }
    return 1;
}

static void check_output_locked(void) {
    if (!remote_on()) return;
    if (remote_err() && g_playing) { g_playing = 0; audio_pause(); }   /* it can't: shown paused, with the reason (oerr) */
    if (!remote_lost(g_playing)) return;
    fprintf(stderr, "pocket-musicd: the browser that played went away\n");
    lose_output_locked();
}

/* Play queue row idx. A file that is gone is passed over. */
static void switch_to_index_locked(int idx) {
    g_using_custom = 0;
    g_force_next = -1;   /* played, or skipped over by a pick */
    for (int k = 0; k < g_track_count; ++k) {
        if (!file_gone_locked(idx)) break;
        g_miss++;
        g_qrev++;    /* the list shows it as gone */
        int round = g_web && g_shuffle;
        if (round) g_q[idx].turn = -1;
        if (round ? last_one_locked() : idx + 1 >= g_track_count && g_repeat == 0 && !g_shuffle) {   /* nothing after it: stopped */
            g_index = idx;
            g_playing = 0; g_pos_sec = 0; g_loaded_once = 0;
            reset_next_locked(1);
            if (g_has_real_files) audio_stop_reset();
            return;
        }
        idx = round ? pick_round_locked(+1) : (idx + 1) % g_track_count;
    }
    g_index = idx;
    moved_on_locked();
    if (g_tracks[g_index].path[0] == '\0') {
        if (g_has_real_files) {
            audio_stop_reset();
            g_has_real_files = 0;
        }
        g_pos_sec = 0;
        g_playing = 1;
        g_loaded_once = 1;
    } else {
        start_current_track_locked();
    }
}

/* The current item is over and nothing was armed behind it. */
static void ended_locked(void) {
    if (g_repeat == 2 && g_using_custom && g_custom_path[0]) {
        g_pos_sec = 0;
        g_playing = 1;
        int id = new_id();
        if (audio_play_file(g_custom_path, g_volume, id, rg_gain(&g_custom_rg)) == 0) {
            g_cur_id = id;
            audio_get_time(&g_pos_sec, &g_custom_dur);
        }
    } else if (g_repeat == 2) {
        start_current_track_locked();
    } else if (last_one_locked()) {
        rewind_stopped_locked();   /* end of the queue: stopped at 00:00 */
        if (g_web) for (int i = 0; i < g_track_count; ++i) g_q[i].turn = 0;   /* the next press begins a new round */
        if (g_web) g_q[g_index].turn = ++g_turn;
    } else {
        switch_to_index_locked(pick_next_index_locked(+1));
    }
}

static void *ticker_thread(void *arg) {
    (void)arg;
    while (g_running) {
        /* Paused / stopped with nothing to save: no 4 Hz wakeups. The accept loop
         * signals g_tick_cv after every request; shutdown broadcasts it. */
        pthread_mutex_lock(&g_lock);
        while (g_running && !g_playing && !g_eq_dirty && !audio_device_on()) pthread_cond_wait(&g_tick_cv, &g_lock);
        pthread_mutex_unlock(&g_lock);
        usleep(250000);
        pthread_mutex_lock(&g_lock);
        static int quiet;   /* 2 s without playback: long enough for the visualiser to settle and for a track change */
        if (g_playing) quiet = 0;
        else if (audio_device_on() && ++quiet >= 8) { audio_rest(); quiet = 0; }
        if (g_eq_dirty && time(NULL) - g_eq_changed >= 2) {   /* held D-pad: one write when it settles */
            eq_get(g_conf.eq);
            if (lists_conf_save(&g_conf) != 0) fprintf(stderr, "pocket-musicd: could not save music.conf\n");
            g_eq_dirty = 0;
        }
        check_output_locked();
        if (g_playing && (g_track_count > 0 || g_using_custom)) {
            if (g_has_real_files) {
                sync_heard_locked();
                player_state_t st;
                audio_state(&st);
                /* Stall watchdog: "playing" but the position has not moved for 4 s. Seen
                 * when the process owning the shared dmix stream (the first opener,
                 * often the UI) was killed: our stream stalls silently. Reopen the
                 * device and carry on at the same spot. */
                static double wd_pos = -1.0;
                static int wd_ticks;
                if (!remote_on() && !st.ended && st.id == g_cur_id && !g_released && audio_sound_ready() && st.pos == wd_pos) {
                    if (++wd_ticks >= 16) {
                        int at = (int)st.pos;
                        const char *p = g_using_custom ? g_custom_path : g_tracks[g_index].path;
                        const rg_t *rg = g_using_custom ? &g_custom_rg : &g_tracks[g_index].rg;
                        fprintf(stderr, "pocket-musicd: playback stalled at %ds, reopening the audio device\n", at);
                        audio_shutdown();
                        if (audio_init() == 0 && p[0]) {
                            int id = new_id();
                            if (audio_load_paused(p, g_volume, at, id, rg_gain(rg)) == 0) { g_cur_id = id; audio_resume(); }
                        }
                        wd_ticks = 0;
                        wd_pos = -1.0;
                    }
                } else {
                    wd_ticks = 0;
                    wd_pos = st.pos;
                }
                if (st.ended) {
                    ended_locked();
                } else if (g_armed_for != g_cur_id && st.id == g_cur_id &&
                           (remote_on() || (st.len > 0.0 && st.len - st.pos < (double)(g_conf.xfade + ARM_LEAD)))) {
                    arm_next_locked();
                }
            } else {
                static int sub = 0;
                if (++sub >= 4) {
                    sub = 0;
                    g_pos_sec++;
                    if (g_pos_sec >= g_tracks[g_index].dur_sec) {
                        if (g_repeat == 2) {
                            g_pos_sec = 0;
                        } else if (g_repeat == 0 && !g_shuffle && g_index + 1 >= g_track_count) {
                            g_pos_sec = 0;   /* end of the queue: stopped at 00:00 */
                            g_playing = 0;
                        } else {
                            g_index = pick_next_index_locked(+1);
                            g_pos_sec = 0;
                        }
                    }
                }
            }
        }
        pthread_mutex_unlock(&g_lock);
    }
    return NULL;
}

#define REQ_MAX (POCKET_MUSIC_MAX_TRACKS * 6 + 64)   /* QUEUE with every library index */

/* Reads one '\n'-terminated request (clients write the command, then "\n"). */
static char *read_request(int cfd) {
    size_t cap = 1024, len = 0;
    char *req = malloc(cap);
    if (!req) return NULL;
    for (;;) {
        if (len + 1 >= cap) {
            if (cap >= REQ_MAX) break;
            char *n = realloc(req, cap * 4);
            if (!n) break;
            req = n; cap *= 4;
        }
        struct pollfd pfd = {.fd = cfd, .events = POLLIN, .revents = 0};
        if (poll(&pfd, 1, 1000) <= 0) break;   /* a stalled client never wedges the daemon */
        ssize_t n = read(cfd, req + len, cap - 1 - len);
        if (n <= 0) break;
        len += (size_t)n;
        req[len] = '\0';
        if (memchr(req, '\n', len)) break;
    }
    req[len] = '\0';
    char *nl = strchr(req, '\n');
    if (nl) *nl = '\0';
    if (len == 0) { free(req); return NULL; }
    return req;
}

/* "QUEUE <start> <i,i,...>": parse library indices (all must be valid); "v<k>:<pos>"
 * is playlist k's video item at pos, coded as in load_list_locked. */
static int parse_queue(const char *args, int **out, int *start) {
    char *end = NULL;
    long st = strtol(args, &end, 10);
    if (!end || *end != ' ') return -1;
    const char *p = end + 1;
    int n = 1;
    for (const char *c = p; *c; ++c) if (*c == ',') n++;
    if (n > POCKET_MUSIC_MAX_TRACKS || st < 0 || st >= n) return -1;
    int *idx = malloc((size_t)n * sizeof(int));
    if (!idx) return -1;
    for (int i = 0; i < n; ++i) {
        if (*p == 'v') {
            long k = strtol(p + 1, &end, 10), pos = (*end == ':') ? strtol(end + 1, &end, 10) : -1;
            const playlist_t *pl = k >= 0 && k < PL_MAX_LISTS ? pl_get((int)k) : NULL;
            if (!pl || pos < 0 || pos >= pl->n || pl->it[pos].lib != PL_VIDEO) { free(idx); return -1; }
            idx[i] = -1 - (int)(k * PL_MAX_ITEMS + pos);
            p = (*end == ',') ? end + 1 : end;
            continue;
        }
        long v = strtol(p, &end, 10);
        if (end == p || v < 0 || v >= g_lib_count) { free(idx); return -1; }
        idx[i] = (int)v;
        p = (*end == ',') ? end + 1 : end;
    }
    *out = idx;
    *start = (int)st;
    return n;
}

/* PLAYLISTS: per playlist "name|i,i,-1,..." (library indices in order, -1 =
 * not in the library), then "?<pos>|<label>" for each unavailable item
 * (#EXTINF text, else the file name). */
static void list_playlists(resp_t *o) {
    for (int k = 0; k < pl_count(); ++k) {
        const playlist_t *pl = pl_get(k);
        out_printf(o, "%s|", pl->name);
        for (int i = 0; i < pl->n; ++i) out_printf(o, i ? ",%d" : "%d", pl->it[i].lib);
        out_printf(o, "\n");
        for (int i = 0; i < pl->n; ++i) {
            if (pl->it[i].lib >= 0) continue;
            char lab[256];
            if (pl->it[i].info && pl->it[i].info[0]) snprintf(lab, sizeof(lab), "%s", pl->it[i].info);
            else {
                const char *b = strrchr(pl->it[i].path, '/');
                snprintf(lab, sizeof(lab), "%s", b && b[1] ? b + 1 : pl->it[i].path);
                char *dot = strrchr(lab, '.');
                if (dot && dot != lab) *dot = '\0';
            }
            for (char *c = lab; *c; ++c) if (*c == '\n' || *c == '\r') *c = ' ';
            out_printf(o, "?%d|%s\n", i, lab);
        }
    }
}

typedef struct { char **p; int n, cap; } paths_t;

static int paths_push(paths_t *ps, const char *path) {
    if (!path || !path[0]) return 0;
    if (ps->n == ps->cap) {
        int nc = ps->cap ? ps->cap * 2 : 32;
        char **n = realloc(ps->p, (size_t)nc * sizeof(char *));
        if (!n) return -1;
        ps->p = n; ps->cap = nc;
    }
    if (!(ps->p[ps->n] = strdup(path))) return -1;
    ps->n++;
    return 0;
}

static void paths_free(paths_t *ps) {
    for (int i = 0; i < ps->n; ++i) free(ps->p[i]);
    free(ps->p);
}

/* What a playlist edit adds: "q" the active queue, "c" the current track,
 * "i:<i,i,...>" library tracks, "p:<path>" a file, or the audio files directly
 * inside a folder in Files' name order. -1 = nothing playable. */
static int gather_locked(const char *src, paths_t *ps) {
    memset(ps, 0, sizeof(*ps));
    if (strcmp(src, "q") == 0) {
        for (int i = 0; i < g_track_count && (g_folder_q || g_lib_real); ++i) paths_push(ps, g_tracks[i].path);
    } else if (strcmp(src, "c") == 0) {
        if (g_loaded_once && g_using_custom) paths_push(ps, g_custom_path);
        else if (g_loaded_once && g_index < g_track_count) paths_push(ps, g_tracks[g_index].path);
    } else if (strncmp(src, "i:", 2) == 0 && g_lib_real) {
        for (const char *p = src + 2; *p;) {
            char *end = NULL;
            long v = strtol(p, &end, 10);
            if (end == p) break;
            if (v >= 0 && v < g_lib_count) paths_push(ps, g_lib[v].path);
            p = (*end == ',') ? end + 1 : end;
        }
    } else if (strncmp(src, "p:", 2) == 0 && src[2] == '/') {
        struct stat st;
        char dir[600];
        snprintf(dir, sizeof(dir), "%.599s", src + 2);
        size_t dl = strlen(dir);
        while (dl > 1 && dir[dl - 1] == '/') dir[--dl] = '\0';
        if (stat(dir, &st) == 0 && S_ISREG(st.st_mode) && accept_media(dir)) paths_push(ps, dir);
        else if (stat(dir, &st) == 0 && S_ISDIR(st.st_mode)) {
            char (*names)[FOLDER_NAME_MAX] = malloc((size_t)FOLDER_SCAN_CAP * FOLDER_NAME_MAX);
            int n = names ? folder_scan(dir, NULL, 0, g_show_hidden, accept_media, names, FOLDER_SCAN_CAP, NULL) : -1;
            for (int i = 0; i < n; ++i) {
                char full[900];
                snprintf(full, sizeof(full), "%s/%s", dir, names[i]);
                paths_push(ps, full);
            }
            free(names);
        }
    }
    return ps->n > 0 ? ps->n : -1;
}

/* Playlist edits (music_playlists.h), "<CMD> <name>[\t<arg>...]":
 *   PLNEW <name>[\t<src>]   PLADD <name>\t<src>   -> "OK <added> <items>"
 *   PLRM <name>\t<pos>      PLMOVE <name>\t<from>\t<to>
 *   PLREN <name>\t<new>     PLDEL <name>           -> "OK"
 * else "ERR <name|exists|none|io|full|range|empty>". Each bumps gen. */
static int playlist_cmd(char *req, char *resp, size_t cap) {
    static const char *const cmds[6] = {"PLNEW ", "PLADD ", "PLRM ", "PLMOVE ", "PLREN ", "PLDEL "};
    int c = -1;
    for (int i = 0; i < 6; ++i) if (strncmp(req, cmds[i], strlen(cmds[i])) == 0) { c = i; break; }
    if (c < 0) return 0;
    char *name = req + strlen(cmds[c]), *a1 = strchr(name, '\t'), *a2 = NULL;
    if (a1) { *a1++ = '\0'; a2 = strchr(a1, '\t'); if (a2) *a2++ = '\0'; }
    int rc = PL_ERR_RANGE, added = 0;
    if (c <= 1) {
        paths_t ps = {0};
        if (a1 && a1[0] && gather_locked(a1, &ps) < 0) rc = 1;   /* nothing playable to add */
        else if (c == 0) rc = pl_create(name, (const char *const *)ps.p, ps.n, &added);
        else if (a1) rc = pl_add(name, (const char *const *)ps.p, ps.n, &added);
        paths_free(&ps);
        if (rc == PL_ERR_FULL && added > 0) rc = PL_OK;   /* what fits was added */
    } else if (c == 2 && a1) rc = pl_remove(name, atoi(a1));
    else if (c == 3 && a1 && a2) rc = pl_move(name, atoi(a1), atoi(a2));
    else if (c == 4 && a1) rc = pl_rename(name, a1);
    else if (c == 5) rc = pl_delete(name);
    if (rc == PL_OK) {
        g_gen++;
        g_lrev++;
        int k = pl_find(c == 4 ? a1 : name);
        if (c <= 1) snprintf(resp, cap, "OK %d %d\n", added, k >= 0 ? pl_get(k)->n : 0);
        else snprintf(resp, cap, "OK\n");
    } else snprintf(resp, cap, "ERR %s\n", rc == 1 ? "empty" : pl_err_word(rc));
    return 1;
}

/* QMOVE <from> <to> / QRM <pos>: edit the list that plays (never a playlist
 * file). The library queue becomes a list queue first, so the library itself
 * keeps its order. Removing the playing song goes on to the next one (paused
 * stays paused); with none after it, playback stops. The last song stays.
 * QADD <pos> <library index>: that song into the list at pos (play next / add
 * to queue; pos -1 = right after the current item, as the daemon sees it now);
 * QCLEAR: only the current item stays. Neither touches playback. *at = the
 * position QADD used. A song added right after the current one plays next,
 * shuffle or not (g_force_next); pos -2 = behind the chosen ones, before those
 * added by themselves. QMOVE and QRM may end with the qrev the caller saw: "ERR
 * stale" when the rows are others by now. */
static int queue_edit_locked(const char *req, int *at) {
    int from = -1, to = -1, rm = req[1] == 'R', add = req[1] == 'A', clr = req[1] == 'C';
    if (clr) { if (g_track_count < 1 || g_index < 0 || g_index >= g_track_count) return -1; }
    else if (add) {
        if (sscanf(req + 5, "%d %d", &to, &from) != 2 || !g_lib_real || from < 0 || from >= g_lib_count ||
            to < -2 || to > g_track_count || g_track_count >= POCKET_MUSIC_MAX_TRACKS) return -1;
    } else if (rm ? sscanf(req + 4, "%d", &from) != 1 : sscanf(req + 6, "%d %d", &from, &to) != 2) return -1;
    else if (from < 0 || from >= g_track_count || (!rm && (to < 0 || to >= g_track_count)) || (rm && g_track_count < 2)) return -1;
    int cur_vid = cur_video_locked();   /* the UI is showing it: removing it goes on, like a playing song */
    if (!g_folder_q) {   /* library queue -> a copy of it */
        if (grow(&g_q, &g_q_cap, g_lib_count) != 0) return -1;
        memcpy(g_q, g_lib, (size_t)g_lib_count * sizeof(daemon_track_t));
        g_tracks = g_q;
        g_folder_q = 2;
        own_rows_locked(g_track_count);
    }
    drop_next_locked();   /* may move g_index onto the track about to be heard */
    if (add) {
        /* It was coming up by itself already: it moves to where it is wanted. */
        for (int i = g_index + 1; g_web && to < 0 && i < g_track_count; ++i) {
            if (!g_q[i].autop || g_q[i].turn || strcmp(g_q[i].path, g_lib[from].path) != 0) continue;
            memmove(g_q + i, g_q + i + 1, (size_t)(g_track_count - i - 1) * sizeof(daemon_track_t));
            g_track_count--;
            if (g_force_next == i) g_force_next = -1;
            else if (g_force_next > i) g_force_next--;
            break;
        }
        int next = to == -1;
        if (next) to = g_index + 1 <= g_track_count ? g_index + 1 : g_track_count;
        else if (to == -2) for (to = g_index + 1 <= g_track_count ? g_index + 1 : g_track_count; to < g_track_count && !g_q[to].autop;) to++;
        if (grow(&g_q, &g_q_cap, g_track_count + 1) != 0) return -1;
        memmove(g_q + to + 1, g_q + to, (size_t)(g_track_count - to) * sizeof(daemon_track_t));
        g_q[to] = g_lib[from];
        g_q[to].uid = ++g_uid;
        g_q[to].turn = g_q[to].autop = 0;
        g_q[to].soon = next;
        g_track_count++;
        if (to <= g_index) g_index++;   /* the playing item keeps playing */
        if (g_force_next >= to) g_force_next++;
        if (to == g_index + 1 && (next || !g_web)) g_force_next = to;   /* play next */
        g_gen++;
        g_qrev++;
        if (at) *at = to;
        return 0;
    }
    if (clr) {
        if (g_index > 0) g_q[0] = g_q[g_index];
        g_track_count = 1;
        g_index = 0;
        g_force_next = -1;
        g_gen++;
        g_qrev++;
        return 0;
    }
    daemon_track_t t = g_q[from];
    if (!rm) {
        if (from < to) memmove(g_q + from, g_q + from + 1, (size_t)(to - from) * sizeof(daemon_track_t));
        else memmove(g_q + to + 1, g_q + to, (size_t)(from - to) * sizeof(daemon_track_t));
        if (t.autop) {   /* moved by hand up to the chosen ones: it is one of them */
            int hand = 0;
            for (int i = to + 1; i < g_track_count; ++i) hand |= !g_q[i].autop;
            t.autop = to > 0 && g_q[to - 1].autop && !hand;
        } else if (to > 0 && g_q[to - 1].autop) for (int i = 0; i < to; ++i) g_q[i].autop = 0;
        g_q[to] = t;
        if (g_index == from) g_index = to;
        else if (from < g_index && g_index <= to) g_index--;
        else if (to <= g_index && g_index < from) g_index++;
        if (g_force_next == from) g_force_next = to;
        else if (from < g_force_next && g_force_next <= to) g_force_next--;
        else if (to <= g_force_next && g_force_next < from) g_force_next++;
        g_gen++;
        g_qrev++;
        return 0;
    }
    memmove(g_q + from, g_q + from + 1, (size_t)(g_track_count - from - 1) * sizeof(daemon_track_t));
    g_track_count--;
    if (g_force_next == from) g_force_next = -1;
    else if (from < g_force_next) g_force_next--;
    if (from < g_index) g_index--;
    else if (from == g_index && !g_using_custom) {
        if (from >= g_track_count) {   /* it was the last one: stop */
            g_index = g_track_count - 1;
            g_playing = 0; g_pos_sec = 0; g_loaded_once = 0;
            if (g_has_real_files) audio_stop_reset();
        } else if (g_playing || cur_vid) switch_to_index_locked(from);
        else if (g_loaded_once) rewind_stopped_locked();
    }
    g_gen++;
    g_qrev++;
    return 0;
}

/* Requests that run the player or change its queue: whoever sent one is using it. */
static int touches(const char *req) {
    static const char *const k[] = {"TOGGLE", "PLAY", "PAUSE", "STOP", "NEXT", "PREV", "SELECT", "SEEK", "QUEUE", "LIBSELECT", "OUTPUT",
                                    "RELEASE", "ACQUIRE", "QMOVE", "QRM", "QADD", "QCLEAR", "SHUFFLE", "REPEAT", "AUTOPLAY", "RESCAN", "JUMP"};
    if (strncmp(req, "PLAYBACK", 8) == 0 || strncmp(req, "PLAYLISTS", 9) == 0) return 0;
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) if (strncmp(req, k[i], strlen(k[i])) == 0) return 1;
    return 0;
}

static void handle_client(int cfd) {
    char *req = read_request(cfd);
    if (!req) return;
    resp_t out = {malloc(1024), 0, 1024};
    if (!out.buf) { free(req); return; }
    out.buf[0] = '\0';
    char resp[1024] = {0};
    pthread_mutex_lock(&g_lock);

    /* "WEB <request>" / "WEBAUTO <request>": this QUEUE or PLAYDIR comes from a browser (g_web, g_auto). */
    int web = strncmp(req, "WEB ", 4) == 0 ? 1 : strncmp(req, "WEBAUTO ", 8) == 0 ? 2 : 0;
    if (web) memmove(req, req + (web == 1 ? 4 : 8), strlen(req + (web == 1 ? 4 : 8)) + 1);

    /* Commands that would (re)open the PCM device are refused while released. */
    int blocked = g_released && !remote_on() &&
        (strcmp(req, "TOGGLE") == 0 || strcmp(req, "PLAY") == 0 || strcmp(req, "NEXT") == 0 ||
         strcmp(req, "PREV") == 0 || strncmp(req, "SELECT ", 7) == 0 || strncmp(req, "JUMP ", 5) == 0 ||
         strncmp(req, "PLAYFILE ", 9) == 0 || strncmp(req, "SEEK", 4) == 0 ||
         strncmp(req, "PLAYDIR ", 8) == 0 || strncmp(req, "LIBSELECT ", 10) == 0 ||
         strncmp(req, "QUEUE ", 6) == 0 || (strncmp(req, "QRM ", 4) == 0 && atoi(req + 4) == g_index));

    check_output_locked();
    if (touches(req)) g_touch++;
    if (strncmp(req, "REPORT ", 7) == 0) {
        /* REPORT <id> <seq> <pos ms> <length ms> <state>: the browser that plays; answered with STATUS */
        char id[40] = "", state[16] = "";
        int seq = -1, pos = 0, len = 0, n = sscanf(req + 7, "%39s %d %d %d %15s", id, &seq, &pos, &len, state);
        if (n == 5) back_again_locked(id, state);
        if (n != 5 || remote_report(id, seq, pos / 1000.0, len / 1000.0, state) != 0) snprintf(resp, sizeof(resp), "ERR gone\n");
        else if (remote_err() == ROUT_FAILED && g_playing && !g_using_custom && g_index < g_track_count && file_gone_locked(g_index))
            switch_to_index_locked(g_index);   /* not the browser's fault: the file went away, on to the next */
        else {
            check_output_locked();
            player_state_t st;
            audio_state(&st);
            if (remote_on() && g_playing && st.ended) ended_locked();   /* its answer already names the next one */
        }
    }

    if (resp[0]) {
        /* answered above */
    } else if (strncmp(req, "OUTPUT ", 7) == 0) {   /* OUTPUT handheld | OUTPUT <browser id> <name> */
        char *id = req + 7, *name = strchr(id, ' ');
        if (name) *name++ = '\0';
        int home = strcmp(id, "handheld") == 0;
        if (home && g_released && remote_on()) snprintf(resp, sizeof(resp), "ERR released\n");   /* a game has the sound here */
        else {
            int rc = home ? set_output_locked(NULL, NULL, 1) : id[0] ? set_output_locked(id, name, 1) : -1;
            snprintf(resp, sizeof(resp), rc == 0 ? "OK\n" : "ERR\n");
        }
    } else if (strncmp(req, "OUTDROP ", 8) == 0) {   /* OUTDROP <browser id>: its page was closed, or it lost its access */
        if (remote_on() && strcmp(req + 8, remote_id()) == 0) lose_output_locked();
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "OVOL ", 5) == 0) {      /* OVOL <0..100>: the browser's volume */
        remote_set_vol(atoi(req + 5));
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "OUTFILES") == 0) {      /* "cur <path>", "next <path>": what the browser has to stream */
        const char *cur = !g_loaded_once || !g_has_real_files || cur_video_locked() ? "" :
                          g_using_custom ? g_custom_path : g_tracks[g_index].path;
        sync_heard_locked();
        const char *nxt = g_next_id && g_next_index >= 0 && g_next_index < g_track_count ? g_tracks[g_next_index].path : "";
        out_printf(&out, "seq %d\ncur %s\nnext %s\n", remote_seq(), cur, nxt);
    } else if (blocked) {
        snprintf(resp, sizeof(resp), "ERR released\n");
    } else if (strcmp(req, "RELEASE") == 0) {
        if (remote_on()) {   /* the sound is not here: it plays on in the browser */
            g_released = 1; g_rel_engine = 1; g_rel_loaded = 0;
        } else if (!g_released) {
            g_rel_engine = audio_ready();
            g_rel_custom = g_using_custom;
            g_rel_loaded = g_loaded_once && g_has_real_files && !cur_video_locked();
            if (g_rel_loaded) audio_get_time(&g_pos_sec, NULL);
            g_rel_pos = g_pos_sec;
            g_playing = 0;
            reset_next_locked(0);
            audio_shutdown();               /* ma_sound_uninit + ma_engine_uninit: PCM closed */
            g_released = 1;
            fprintf(stderr, "pocket-musicd: released audio device (pos %ds)\n", g_rel_pos);
        }
        snprintf(resp, sizeof(resp), "OK released\n");
    } else if (strcmp(req, "ACQUIRE") == 0) {
        int ok = 1;
        if (g_released && remote_on()) g_released = 0;
        else if (g_released) {
            g_released = 0;
            if (g_rel_engine) {
                if (audio_init() != 0) ok = 0;
                else if (g_rel_loaded) {
                    const char *p = g_rel_custom ? g_custom_path : g_tracks[g_index].path;
                    const rg_t *rg = g_rel_custom ? &g_custom_rg : &g_tracks[g_index].rg;
                    int id = new_id();
                    if (audio_load_paused(p, g_volume, g_rel_pos, id, rg_gain(rg)) == 0) { g_pos_sec = g_rel_pos; g_cur_id = id; }
                    else { g_loaded_once = 0; g_pos_sec = 0; }
                }
            }
            g_playing = 0;
            fprintf(stderr, "pocket-musicd: re-acquired audio device (%s)\n", ok ? "ok" : "init failed");
        }
        snprintf(resp, sizeof(resp), ok ? "OK acquired\n" : "ERR audio init\n");
    } else if ((strcmp(req, "TOGGLE") == 0 || strcmp(req, "PLAY") == 0) && g_loaded_once && !g_using_custom &&
               g_track_count > 0 && file_gone_locked(g_index)) {
        switch_to_index_locked(g_index);   /* its file is gone: the next one that is there (never a silent no-op) */
        snprintf(resp, sizeof(resp), "OK\n");
    } else if ((strcmp(req, "TOGGLE") == 0 || strcmp(req, "PLAY") == 0) && cur_video_locked()) {
        start_video_locked();   /* play a video item = ask the UI to start it */
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "TOGGLE") == 0) {
        if (g_track_count == 0 && !g_using_custom) {
            g_playing = 0;
        } else {
            g_playing = !g_playing;
            if (g_playing && g_has_real_files && !g_loaded_once) {
                start_current_track_locked();
            } else if (g_has_real_files) {
                if (!g_playing) audio_pause();
                else if (ensure_sound_locked() == 0) audio_resume();
                else start_current_track_locked();
            } else if (g_playing) {
                g_loaded_once = 1;
            }
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "PLAY") == 0) {
        if (g_track_count == 0 && !g_using_custom) {
            g_playing = 0;
        } else if (g_has_real_files && !g_loaded_once) {
            start_current_track_locked();
        } else {
            g_playing = 1;
            g_loaded_once = 1;
            if (g_has_real_files) {
                if (ensure_sound_locked() == 0) audio_resume();
                else start_current_track_locked();
            }
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "PAUSE") == 0) {
        g_playing = 0;
        if (g_has_real_files) audio_pause();
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "HUSH") == 0) {   /* headphones pulled out, a game starts: silence here; a browser plays on */
        if (!remote_on()) {
            g_playing = 0;
            if (g_has_real_files) audio_pause();
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "STOP") == 0) {   /* a clean stop: nothing stays loaded, song or video (docs/ux/01 §2.2.2) */
        g_playing = 0;
        g_pos_sec = 0;
        g_loaded_once = 0;   /* STATUS has no title from here on; PLAY starts the queue's item from 0:00 */
        g_using_custom = 0;
        g_rel_loaded = 0;    /* stopped while released: ACQUIRE brings nothing back */
        reset_next_locked(0);
        if (g_has_real_files) { audio_stop_reset(); audio_shutdown(); }   /* decoder and PCM closed */
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "SEEK ", 5) == 0) {
        int d = atoi(req + 5);
        if (cur_video_locked() || !g_loaded_once) {
            /* a video seeks in the UI; after a stop nothing is loaded */
        } else if (g_has_real_files) {
            audio_seek_rel(d);
            int *dur_ptr = g_using_custom ? &g_custom_dur : &g_tracks[g_index].dur_sec;
            audio_get_time(&g_pos_sec, dur_ptr);
        } else if (g_track_count > 0) {
            int dur = g_tracks[g_index].dur_sec;
            g_pos_sec += d;
            if (g_pos_sec < 0) g_pos_sec = 0;
            if (g_pos_sec > dur) g_pos_sec = dur;
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "SEEKMS ", 7) == 0) {   /* SEEKMS <ms from the start> */
        double to = atof(req + 7) / 1000.0;
        if (cur_video_locked() || !g_loaded_once) {
            /* as SEEK */
        } else if (g_has_real_files) {
            audio_seek_abs(to);
            audio_get_time(&g_pos_sec, NULL);
        } else g_pos_sec = (int)to;
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "SHUFFLE ", 8) == 0) {
        g_shuffle = atoi(req + 8) ? 1 : 0;
        drop_next_locked();   /* the armed next track was picked for the old mode */
        refill_locked();
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "AUTOPLAY ", 9) == 0) {   /* AUTOPLAY <0|1>: random songs behind a browser's list (music.conf) */
        g_conf.autoplay = atoi(req + 9) != 0;
        g_eq_dirty = 1; g_eq_changed = time(NULL);
        pthread_cond_signal(&g_tick_cv);
        drop_next_locked();
        if (g_conf.autoplay) refill_locked(); else drop_auto_locked();
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "REPEAT ", 7) == 0) {
        int r = atoi(req + 7);
        if (r < 0) r = 0;
        if (r > 2) r = 2;
        g_repeat = r;
        drop_next_locked();
        refill_locked();
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "PLAYFILE ", 9) == 0) {
        const char *fpath = req + 9;
        audio_init();   /* also after STOP closed it; no-op when open */
        mtag_t ctg;
        if (mtag_read(fpath, &ctg) != 0) memset(&ctg, 0, sizeof(ctg));
        g_custom_rg = (rg_t){ctg.rg_flags, ctg.rg_track_cdb, ctg.rg_album_cdb, ctg.rg_track_pk, ctg.rg_album_pk};
        reset_next_locked(0);
        int cid = new_id();
        if (audio_play_file(fpath, g_volume, cid, rg_gain(&g_custom_rg)) == 0) {
            g_cur_id = cid;
            snprintf(g_custom_path, sizeof(g_custom_path), "%.599s", fpath);
            g_has_real_files = 1;
            g_playing = 1;
            g_using_custom = 1;
            g_loaded_once = 1;
            g_pos_sec = 0;
            g_custom_dur = 0;
            audio_get_time(&g_pos_sec, &g_custom_dur);
            const char *base = strrchr(fpath, '/');
            base = base ? (base + 1) : fpath;
            snprintf(g_custom_title, sizeof(g_custom_title), "%.127s", base);
            char *dot = strrchr(g_custom_title, '.');
            if (dot && dot != g_custom_title) *dot = '\0';
            snprintf(resp, sizeof(resp), "OK\n");
        } else {
            g_playing = 0;   /* the old track was let go: never "playing" in silence */
            snprintf(resp, sizeof(resp), "ERR\n");
        }
    } else if (strncmp(req, "PLAYDIR ", 8) == 0) {
        /* PLAYDIR <dir>\t<file>[\t<sort 0|1|2>[\t<show_hidden 0|1>[\t<mixed 0|1|2>]]] (tabs: paths have
         * spaces). mixed: 1 the folder's videos queue too (docs/ux/01-media-apps.md §4), 2 only they. */
        char *dir = req + 8, *file = strchr(dir, '\t'), *opt = NULL;
        int sort = 0, hidden = -1, mixed = 0;
        if (file) { *file++ = '\0'; opt = strchr(file, '\t'); }
        if (opt) {
            *opt++ = '\0'; sort = atoi(opt);
            char *h = strchr(opt, '\t');
            if (h) { hidden = atoi(h + 1) ? 1 : 0; char *m = strchr(h + 1, '\t'); if (m) mixed = atoi(m + 1); }
        }
        size_t dl = strlen(dir);
        while (dl > 1 && dir[dl - 1] == '/') dir[--dl] = '\0';
        if (hidden < 0) { read_show_hidden(); hidden = g_show_hidden; }
        int at = (file && file[0] && dir[0]) ? load_folder_locked(dir, file, sort, hidden, mixed) : -1;
        if (at >= 0) {
            g_web = web > 0;
            switch_to_index_locked(at);
            snprintf(resp, sizeof(resp), "OK %d %d\n", at, g_track_count);
        } else {
            snprintf(resp, sizeof(resp), "ERR\n");   /* caller falls back to PLAYFILE */
        }
    } else if (strncmp(req, "LIBSELECT ", 10) == 0) {   /* pick from the library: library queue again */
        int sel = atoi(req + 10);
        if (sel >= 0 && sel < g_lib_count) {
            use_library_locked();
            switch_to_index_locked(sel);
            snprintf(resp, sizeof(resp), "OK\n");
        } else {
            snprintf(resp, sizeof(resp), "ERR\n");
        }
    } else if (strcmp(req, "NEXT") == 0 && g_track_count > 0) {
        if (!g_using_custom && last_one_locked()) {
            snprintf(resp, sizeof(resp), "ERR end\n");   /* repeat off: the queue does not wrap */
        } else {
            switch_to_index_locked(pick_next_index_locked(+1));
            snprintf(resp, sizeof(resp), "OK\n");
        }
    } else if (strcmp(req, "PREV") == 0 && g_track_count > 0) {
        if (g_loaded_once && !g_using_custom && g_pos_sec > 3) {   /* > 3 s in: back to the start */
            if (g_has_real_files) { audio_seek_rel(-g_pos_sec - 1); audio_get_time(&g_pos_sec, NULL); }
            else g_pos_sec = 0;
        } else if (g_repeat == 0 && !g_shuffle && g_index == 0) {   /* repeat off: first track restarts, no wrap */
            if (cur_video_locked()) start_video_locked();
            else if (!g_loaded_once) start_current_track_locked();
            else if (g_has_real_files && g_loaded_once) { audio_seek_rel(-g_pos_sec - 1); audio_get_time(&g_pos_sec, NULL); }
            else g_pos_sec = 0;
        } else {
            switch_to_index_locked(pick_next_index_locked(-1));
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "QUEUE ", 6) == 0) {
        int *idx = NULL, start = 0, n = parse_queue(req + 6, &idx, &start);
        if (n > 0 && load_list_locked(idx, n) == 0) {
            g_web = web > 0; g_auto = web == 2;
            switch_to_index_locked(start);
            snprintf(resp, sizeof(resp), "OK %d %d\n", start, n);
        } else {
            snprintf(resp, sizeof(resp), "ERR\n");
        }
        free(idx);
    } else if (strncmp(req, "LIKE ", 5) == 0) {   /* LIKE <library index | -1 = current> <0|1> */
        int li = -1, on = 0;
        const char *path = NULL;
        if (sscanf(req + 5, "%d %d", &li, &on) == 2) {
            if (li >= 0 && li < g_lib_count && g_lib_real) path = g_lib[li].path;
            else if (li < 0 && g_loaded_once && g_using_custom) path = g_custom_path;
            else if (li < 0 && g_loaded_once && g_index < g_track_count) path = g_tracks[g_index].path;
        }
        snprintf(resp, sizeof(resp), like_path_locked(path, on ? 1 : 0) == 0 ? "OK\n" : "ERR\n");
    } else if (strcmp(req, "PLAYLISTS") == 0) {
        list_playlists(&out);
    } else if (strncmp(req, "PL", 2) == 0 && playlist_cmd(req, resp, sizeof(resp))) {
        /* PLNEW / PLADD / PLRM / PLMOVE / PLREN / PLDEL: answered in resp */
    } else if (strncmp(req, "QMOVE ", 6) == 0 || strncmp(req, "QRM ", 4) == 0 || strncmp(req, "QADD ", 5) == 0 ||
               strcmp(req, "QCLEAR") == 0) {
        int at = -1, a = 0, b = 0, rev = g_qrev;
        if (req[1] == 'M') { if (sscanf(req + 6, "%d %d %d", &a, &b, &rev) < 3) rev = g_qrev; }
        else if (req[1] == 'R' && sscanf(req + 4, "%d %d", &a, &rev) < 2) rev = g_qrev;
        int stale = rev != g_qrev, bad = stale || queue_edit_locked(req, &at) != 0;
        if (!bad) refill_locked();
        if (stale) snprintf(resp, sizeof(resp), "ERR stale\n");
        else if (bad) snprintf(resp, sizeof(resp), "ERR\n");
        else if (at >= 0) snprintf(resp, sizeof(resp), "OK %d\n", at);   /* QADD: where it went */
        else snprintf(resp, sizeof(resp), "OK\n");
    } else if (strcmp(req, "EQ") == 0 || strncmp(req, "EQ ", 3) == 0) {   /* EQ [<bass> <mid> <treble>] */
        int db[EQ_BANDS];
        if (req[2] == ' ' && sscanf(req + 3, "%d %d %d", &db[0], &db[1], &db[2]) == 3) {
            eq_set(db);
            g_eq_dirty = 1;
            g_eq_changed = time(NULL);
        }
        eq_get(db);
        snprintf(resp, sizeof(resp), "EQ %d %d %d\n", db[0], db[1], db[2]);
    } else if (strcmp(req, "PLAYBACK") == 0 || strncmp(req, "XFADE ", 6) == 0 || strncmp(req, "RGAIN ", 6) == 0) {
        /* PLAYBACK -> "PLAYBACK <crossfade s> <replaygain 0 off|1 track|2 album> <preamp dB>";
         * XFADE <0..12 s> / RGAIN <0|1|2> set one and answer the same line. */
        if (req[0] == 'X') {
            int v = atoi(req + 6);
            g_conf.xfade = v < 0 ? 0 : v > 12 ? 12 : v;
            if (g_next_id && !g_using_custom) drop_next_locked();   /* re-armed with the new fade (unless it already began) */
            g_eq_dirty = 1; g_eq_changed = time(NULL);
        } else if (req[0] == 'R') {
            int v = atoi(req + 6);
            g_conf.rg_mode = v < 0 ? 0 : v > 2 ? 2 : v;
            if (g_loaded_once && g_has_real_files) {
                if (g_using_custom) audio_set_gain(g_cur_id, rg_gain(&g_custom_rg));
                else if (g_index < g_track_count) audio_set_gain(g_cur_id, rg_gain(&g_tracks[g_index].rg));
                if (g_next_id && g_next_index >= 0 && g_next_index < g_track_count)
                    audio_set_gain(g_next_id, rg_gain(&g_tracks[g_next_index].rg));
            }
            g_eq_dirty = 1; g_eq_changed = time(NULL);
        }
        snprintf(resp, sizeof(resp), "PLAYBACK %d %d %d\n", g_conf.xfade, g_conf.rg_mode, g_conf.rg_preamp);
    } else if (strcmp(req, "TIME") == 0) {   /* TIME -> "TIME <pos ms> <dur ms> <playing> <idx>" */
        int pos_ms = 0, dur_ms = 0;
        if (g_loaded_once && g_has_real_files) {
            sync_heard_locked();
            player_state_t st;
            audio_state(&st);
            if (st.id == g_cur_id) { pos_ms = (int)(st.pos * 1000.0); dur_ms = (int)(st.len * 1000.0); }
            else pos_ms = g_pos_sec * 1000;
        } else if (g_loaded_once) {
            pos_ms = g_pos_sec * 1000;
            dur_ms = (g_track_count > 0 ? g_tracks[g_index].dur_sec : 0) * 1000;
        }
        snprintf(resp, sizeof(resp), "TIME %d %d %d %d\n", pos_ms, dur_ms, g_playing, g_index);
    } else if (strcmp(req, "INFO") == 0) {
        /* INFO -> "INFO\n" + key=value lines for the current song (music_info.h): read once per
         * request when the UI's info sheet opens, from the headers only. */
        const char *path = NULL;
        if (g_loaded_once && g_using_custom) path = g_custom_path;
        else if (g_index >= 0 && g_index < g_track_count && g_tracks[g_index].path[0]) path = g_tracks[g_index].path;
        char info[4096];
        minfo_format(path, info, sizeof(info));
        out_printf(&out, "%s", info);
    } else if (strncmp(req, "SELECT ", 7) == 0 && g_track_count > 0) {
        int sel = atoi(req + 7);
        if (sel >= 0 && sel < g_track_count) {
            switch_to_index_locked(sel);
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "JUMP ", 5) == 0) {
        /* JUMP <number> <index> <qrev>: play this row of the queue, wherever it is by now; a library
         * row has no number: only while the list is the one the caller saw. Never another item. */
        int uid = 0, sel = -1, rev = -1, at = -1;
        if (sscanf(req + 5, "%d %d %d", &uid, &sel, &rev) == 3) {
            if (!uid) { if (rev == g_qrev && sel >= 0 && sel < g_track_count) at = sel; }
            else for (int i = 0; g_folder_q && i < g_track_count; ++i) if (g_q[i].uid == uid) { at = i; break; }
        }
        if (at >= 0) {
            if (g_web && at != g_index) g_q[at].turn = 0;   /* chosen: it is the newest of the round */
            switch_to_index_locked(at);
        }
        snprintf(resp, sizeof(resp), at >= 0 ? "OK\n" : "ERR stale\n");
    } else if (strcmp(req, "RESCAN") == 0) {   /* library filters changed (show hidden folders) */
        drop_next_locked();
        char cur[512] = "";
        if (g_index >= 0 && g_index < g_track_count) snprintf(cur, sizeof(cur), "%s", g_tracks[g_index].path);
        load_library(g_music_dir);
        if (!g_folder_q) {
            g_index = 0;
            g_force_next = -1;
            for (int i = 0; cur[0] && i < g_track_count; ++i) if (strcmp(g_tracks[i].path, cur) == 0) { g_index = i; break; }
            g_qrev++;
        }
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "VOL ", 4) == 0) {
        int v = atoi(req + 4);
        if (v < 0) v = 0;
        if (v > 150) v = 150;
        g_volume = v;
        audio_set_volume(g_volume);
        snprintf(resp, sizeof(resp), "OK\n");
    } else if (strncmp(req, "PATH ", 5) == 0) {    /* PATH <gen> <l|q|c> <index>: file of a library / queue row */
        int gen = -1, idx = -1;     /* c: the current item (a PLAYFILE track, else the queue's; index ignored) */
        char kind = 0;
        const daemon_track_t *t = NULL;
        const char *cp = NULL;
        if (sscanf(req + 5, "%d %c %d", &gen, &kind, &idx) == 3 && gen == g_gen && idx >= 0) {
            if (kind == 'c' && g_using_custom) cp = g_custom_path;
            else if (kind == 'c') { idx = g_index; kind = 'q'; }
            if (kind == 'l' && g_lib_real && idx < g_lib_count) t = &g_lib[idx];
            else if (kind == 'q' && idx < g_track_count && (g_folder_q || g_lib_real)) t = &g_tracks[idx];
        }
        if (cp && cp[0]) out_printf(&out, "OK %s\n", cp);
        else if (t && t->path[0]) out_printf(&out, "OK %s\n", t->path);
        else snprintf(resp, sizeof(resp), "ERR\n");
    } else if (strcmp(req, "LIST") == 0) {          /* the active queue */
        list_tracks(g_tracks, g_track_count, &out);
    } else if (strcmp(req, "LIBLIST") == 0) {       /* the library, whichever queue is active */
        list_tracks(g_lib, g_lib_count, &out);
    } else {
        sync_heard_locked();   /* a gapless switch since the last tick shows at once */
        char ex[420];
        player_state_t xs = {0};
        if (g_loaded_once && g_has_real_files) audio_state(&xs);
        snprintf(ex, sizeof(ex), "|shuf=%d|rep=%d|cust=%d|posms=%d|next=%d|out=%d|oseq=%d|oerr=%d|olost=%d|ovol=%d|oup=%d|rel=%d|vid=%d|qrev=%d|lrev=%d|auto=%d|aplay=%d|lid=%d|oid=%s|oname=%s", g_shuffle, g_repeat,
                 g_using_custom, xs.id == g_cur_id && xs.id ? (int)(xs.pos * 1000.0) : g_moved_id == g_cur_id && g_moved_ms / 1000 == g_pos_sec ? g_moved_ms : g_pos_sec * 1000, g_next_id ? g_next_index : -1,
                 remote_on(), remote_seq(), remote_err(), g_out_lost, remote_vol(), remote_up(), g_released, g_loaded_once && item_video_locked(), g_qrev, g_lrev, g_auto, g_conf.autoplay, g_lid, remote_id(), remote_name());
        if (!g_loaded_once) {
            snprintf(resp, sizeof(resp), "playing=0|idx=%d|count=%d|pos=0|dur=0|vol=%d|q=%d|gen=%d|more=%d|kind=0|vseq=%d|"
                     "miss=%d|stop=0%s|title=|artist=\n", g_index, g_track_count, g_volume, g_folder_q, g_gen, g_lib_more, g_vseq, g_miss, ex);
        } else {
            const daemon_track_t *t = &g_tracks[g_index];
            const char *title = g_using_custom ? g_custom_title : t->title;
            int vid = cur_video_locked();
            const char *artist = g_using_custom ? "Local Music" : item_video_locked() ? "video" : t->artist;
            int dur = g_using_custom ? g_custom_dur : t->dur_sec;
            snprintf(resp, sizeof(resp), "playing=%d|idx=%d|count=%d|pos=%d|dur=%d|vol=%d|q=%d|gen=%d|more=%d|kind=%d|vseq=%d|"
                     "miss=%d|stop=0%s|title=%.127s|artist=%.127s\n", g_playing, g_index, g_track_count, g_pos_sec, dur, g_volume,
                     g_folder_q, g_gen, g_lib_more, vid, g_vseq, g_miss, ex, title, artist);
        }
    }

    pthread_mutex_unlock(&g_lock);
    if (out.len == 0) out_printf(&out, "%s", resp);
    for (size_t off = 0; off < out.len;) {   /* large lists need several writes */
        ssize_t w = write(cfd, out.buf + off, out.len - off);
        if (w <= 0) break;
        off += (size_t)w;
    }
    free(out.buf);
    free(req);
}

int main(int argc, char **argv) {
    /* Client mode for shell scripts (pocket-port-run): pocket-musicd --cmd RELEASE|ACQUIRE|... */
    if (argc > 2 && strcmp(argv[1], "--cmd") == 0) {
        char *out = music_client_cmd_alloc(argv[2], NULL);
        if (!out) {
            fprintf(stderr, "pocket-musicd: daemon not reachable at %s\n", music_sock_path());
            return 1;
        }
        fputs(out, stdout);
        int rc = strncmp(out, "ERR", 3) == 0 ? 2 : 0;
        free(out);
        return rc;
    }
    if (pipe(g_sig_pipe) != 0) g_sig_pipe[0] = g_sig_pipe[1] = -1;   /* no pipe: 200 ms poll as before */
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_sig;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);

    const char *music_dir = (argc > 1) ? argv[1] : getenv("POCKET_MUSIC_DIR");
    lists_conf_load(&g_conf);
    eq_set(g_conf.eq);   /* the engine picks it up when it opens */
    lists_likes_load();
    load_library(music_dir);

    srand((unsigned int)time(NULL));
    g_vseq = (int)(time(NULL) % 100000) * 10;   /* a restarted daemon never repeats a number the UI saw */
    remote_seed((int)(time(NULL) % 1000000) * 100);   /* nor one a browser has */
    g_playing = 0;
    if (g_has_real_files) {
        audio_init();
    }

    const char *sock_path = music_sock_path();
    unlink(sock_path);

    int sfd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sfd < 0) { perror("socket"); audio_shutdown(); return 1; }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path);

    if (bind(sfd, (struct sockaddr *)&addr, sizeof(addr)) < 0 || listen(sfd, 16) < 0) {
        perror("bind/listen");
        close(sfd);
        audio_shutdown();
        return 1;
    }

    pthread_t tid;
    pthread_create(&tid, NULL, ticker_thread, NULL);

    fprintf(stderr, "pocket-musicd: listening on %s (%d %s tracks)\n",
            sock_path, g_track_count, g_has_real_files ? "real audio" : "demo");
    while (g_running) {
        struct pollfd pfd[2] = {{.fd = sfd, .events = POLLIN, .revents = 0}, {.fd = g_sig_pipe[0], .events = POLLIN, .revents = 0}};
        if (poll(pfd, g_sig_pipe[0] >= 0 ? 2 : 1, g_sig_pipe[0] >= 0 ? -1 : 200) <= 0 || !(pfd[0].revents & POLLIN)) continue;
        int cfd = accept(sfd, NULL, NULL);
        if (cfd < 0) continue;
        fcntl(cfd, F_SETFD, FD_CLOEXEC);   /* a helper (audio route) must not keep the reply open */
        struct timeval tmo = {2, 0};   /* a stuck client must not hold up the one accept thread */
        setsockopt(cfd, SOL_SOCKET, SO_SNDTIMEO, &tmo, sizeof(tmo));
        handle_client(cfd);
        close(cfd);
        pthread_mutex_lock(&g_lock);
        pthread_cond_signal(&g_tick_cv);   /* PLAY / EQ: the ticker runs again */
        pthread_mutex_unlock(&g_lock);
    }

    pthread_mutex_lock(&g_lock);
    pthread_cond_broadcast(&g_tick_cv);
    pthread_mutex_unlock(&g_lock);
    pthread_join(tid, NULL);
    if (g_eq_dirty) { eq_get(g_conf.eq); lists_conf_save(&g_conf); }
    close(sfd);
    unlink(sock_path);
    audio_shutdown();
    return 0;
}
