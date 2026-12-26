/* SPDX-License-Identifier: AGPL-3.0-only */
/* Audio / subtitle tracks of the playing video (mpv track-list), subtitle
 * delay / size / position, and the per-video memory of those choices
 * (video_store.c). The list is rebuilt only when mpv reports a change. */
#define _POSIX_C_SOURCE 200809L
#include "domains/media/video_player.h"
#include "domains/media/video_player_priv.h"
#include "core/kb.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef struct {
    video_track_t pub;
    int           type;          /* VIDEO_TRACK_*, -1 = video */
    char          ext_name[128]; /* sidecar file name */
} track_t;

static track_t     g_tr[VIDEO_TRACK_MAX * 2];
static int         g_tr_n, g_tr_dirty = 1;
static char        g_path[1024];
static vp_choice_t g_c = {.aid = -1, .sid = -1, .size = 1};
static int         g_dirty;

static const double k_scale[VIDEO_SUB_SIZES]   = {0.8, 1.0, 1.3};
static const int    k_pos[VIDEO_SUB_POSITIONS] = {100, 92, 82};

const char *video_sub_size_name(int i) {
    static const char *n[VIDEO_SUB_SIZES] = {"Small", "Medium", "Large"};
    return n[(i >= 0 && i < VIDEO_SUB_SIZES) ? i : 1];
}
const char *video_sub_pos_name(int i) {
    static const char *n[VIDEO_SUB_POSITIONS] = {"Bottom", "Raised", "Higher"};
    return n[(i >= 0 && i < VIDEO_SUB_POSITIONS) ? i : 0];
}

static const char *lang_name(const char *code) {
    static const char *map[][3] = {
        {"en", "eng", "English"}, {"ja", "jpn", "Japanese"}, {"fr", "fre", "French"}, {"fr", "fra", "French"},
        {"de", "ger", "German"}, {"de", "deu", "German"}, {"es", "spa", "Spanish"}, {"it", "ita", "Italian"},
        {"pt", "por", "Portuguese"}, {"ru", "rus", "Russian"}, {"zh", "chi", "Chinese"}, {"zh", "zho", "Chinese"},
        {"ko", "kor", "Korean"}, {"nl", "dut", "Dutch"}, {"nl", "nld", "Dutch"}, {"sv", "swe", "Swedish"},
        {"no", "nor", "Norwegian"}, {"da", "dan", "Danish"}, {"fi", "fin", "Finnish"}, {"pl", "pol", "Polish"},
        {"ar", "ara", "Arabic"}, {"he", "heb", "Hebrew"}, {"hi", "hin", "Hindi"}, {"tr", "tur", "Turkish"},
        {"el", "gre", "Greek"}, {"el", "ell", "Greek"}, {"cs", "cze", "Czech"}, {"cs", "ces", "Czech"},
        {"hu", "hun", "Hungarian"}, {"th", "tha", "Thai"}, {"vi", "vie", "Vietnamese"}, {"id", "ind", "Indonesian"},
        {"uk", "ukr", "Ukrainian"}, {"ro", "rum", "Romanian"}, {"ro", "ron", "Romanian"},
    };
    char base[8];
    size_t n = strcspn(code, "-_");
    if (n == 0 || n >= sizeof(base)) return NULL;
    memcpy(base, code, n); base[n] = '\0';
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        if (strcasecmp(base, map[i][0]) == 0 || strcasecmp(base, map[i][1]) == 0) return map[i][2];
    return NULL;
}

static const char *codec_name(const char *c) {
    static const char *map[][2] = {{"subrip", "srt"}, {"webvtt", "vtt"}, {"hdmv_pgs_subtitle", "pgs"},
                                   {"dvd_subtitle", "vobsub"}, {"mov_text", "text"}, {"ssa", "ass"}};
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i)
        if (strcmp(c, map[i][0]) == 0) return map[i][1];
    return c;
}

static const mpv_node *field(const mpv_node *map, const char *key) {
    if (map->format != MPV_FORMAT_NODE_MAP) return NULL;
    for (int i = 0; i < map->u.list->num; ++i)
        if (strcmp(map->u.list->keys[i], key) == 0) return &map->u.list->values[i];
    return NULL;
}
static const char *fstr(const mpv_node *m, const char *k) { const mpv_node *v = field(m, k); return (v && v->format == MPV_FORMAT_STRING) ? v->u.string : NULL; }
static int64_t fint(const mpv_node *m, const char *k) { const mpv_node *v = field(m, k); return (v && v->format == MPV_FORMAT_INT64) ? v->u.int64 : 0; }
static int fflag(const mpv_node *m, const char *k) { const mpv_node *v = field(m, k); return v && v->format == MPV_FORMAT_FLAG && v->u.flag; }

static void join(char *d, size_t cap, const char *part) {
    if (!part || !part[0]) return;
    size_t l = strlen(d);
    snprintf(d + l, cap - l, "%s%s", l ? " \xC2\xB7 " : "", part);
}

static void describe(track_t *t, const mpv_node *m, int ordinal) {
    const char *lang = fstr(m, "lang"), *title = fstr(m, "title"), *codec = fstr(m, "codec");
    const char *ln = (lang && strcasecmp(lang, "und") != 0) ? lang_name(lang) : NULL;
    if (ln) snprintf(t->pub.label, sizeof(t->pub.label), "%s", ln);
    else if (lang && strcasecmp(lang, "und") != 0) kb_upper(t->pub.label, sizeof(t->pub.label), lang);
    else snprintf(t->pub.label, sizeof(t->pub.label), "Track %d", ordinal);
    char *d = t->pub.detail, low[48];
    size_t cap = sizeof(t->pub.detail);
    d[0] = '\0';
    if (!t->pub.external) join(d, cap, title);   /* mpv titles sidecars "en.srt": the file name says it */
    if (codec) { kb_upper(low, sizeof(low), codec_name(codec)); join(d, cap, low); }
    if (t->type == VIDEO_TRACK_AUDIO) {
        const char *chs = fstr(m, "demux-channels");
        int64_t ch = fint(m, "demux-channel-count");
        char cb[16] = "";
        if (ch == 1) snprintf(cb, sizeof(cb), "Mono");
        else if (ch == 2) snprintf(cb, sizeof(cb), "Stereo");
        else if (ch == 6) snprintf(cb, sizeof(cb), "5.1");
        else if (ch == 8) snprintf(cb, sizeof(cb), "7.1");
        else if (chs && strncmp(chs, "unknown", 7) != 0) kb_lower(cb, sizeof(cb), chs);
        else if (ch > 0) snprintf(cb, sizeof(cb), "%d ch", (int)ch);
        join(d, cap, cb);
    }
    if (fflag(m, "Forced")) join(d, cap, "Forced");
    if (t->pub.external) join(d, cap, t->ext_name[0] ? t->ext_name : "External");
}

static void rebuild(void) {
    mpv_handle *mh = vp_mpv();
    g_tr_n = 0;
    g_tr_dirty = 0;
    mpv_node root;
    if (!mh || !vp_active() || mpv_get_property(mh, "track-list", MPV_FORMAT_NODE, &root) < 0) return;
    int ord[2] = {0, 0};
    if (root.format == MPV_FORMAT_NODE_ARRAY) {
        for (int i = 0; i < root.u.list->num && g_tr_n < (int)(sizeof(g_tr) / sizeof(g_tr[0])); ++i) {
            const mpv_node *m = &root.u.list->values[i];
            const char *type = fstr(m, "type");
            int ty = !type ? -1 : strcmp(type, "audio") == 0 ? VIDEO_TRACK_AUDIO : strcmp(type, "sub") == 0 ? VIDEO_TRACK_SUB : -1;
            if (ty < 0) continue;
            track_t *t = &g_tr[g_tr_n++];
            memset(t, 0, sizeof(*t));
            t->type = ty;
            t->pub.id = (int)fint(m, "id");
            t->pub.selected = fflag(m, "selected");
            t->pub.external = fflag(m, "External");
            const char *ef = fstr(m, "external-filename"), *sl = ef ? strrchr(ef, '/') : NULL;
            if (ef) snprintf(t->ext_name, sizeof(t->ext_name), "%.127s", sl ? sl + 1 : ef);
            describe(t, m, ++ord[ty]);
        }
    }
    mpv_free_node_contents(&root);
}

int video_player_tracks(int type, video_track_t *out, int max) {
    if (g_tr_dirty) rebuild();
    int n = 0;
    for (int i = 0; i < g_tr_n && n < max; ++i)
        if (g_tr[i].type == type) out[n++] = g_tr[i].pub;
    return n;
}

static const track_t *find(int type, int id, const char *ext_name) {
    if (g_tr_dirty) rebuild();
    for (int i = 0; i < g_tr_n; ++i) {
        const track_t *t = &g_tr[i];
        if (t->type != type) continue;
        if (ext_name ? (t->pub.external && strcmp(t->ext_name, ext_name) == 0) : (t->pub.id == id && !t->pub.external))
            return t;
    }
    return NULL;
}

static void set_track(int type, int id) {
    mpv_handle *m = vp_mpv();
    if (!m) return;
    char v[16];
    if (id > 0) snprintf(v, sizeof(v), "%d", id); else snprintf(v, sizeof(v), "no");
    mpv_set_property_string(m, type == VIDEO_TRACK_AUDIO ? "aid" : "sid", v);
    g_tr_dirty = 1;
}

void video_player_select_track(int type, int id) {
    if (!vp_active()) return;
    set_track(type, id);
    if (type == VIDEO_TRACK_AUDIO) { g_c.aid = id; g_dirty = 1; return; }
    g_c.sid = id > 0 ? id : 0;
    g_c.sub_ext[0] = '\0';
    for (int i = 0; i < g_tr_n; ++i)
        if (g_tr[i].type == VIDEO_TRACK_SUB && g_tr[i].pub.id == id && g_tr[i].pub.external)
            snprintf(g_c.sub_ext, sizeof(g_c.sub_ext), "%s", g_tr[i].ext_name);
    g_dirty = 1;
}

static void apply_style(void) {
    mpv_handle *m = vp_mpv();
    if (!m) return;
    double sc = k_scale[g_c.size], dl = (double)g_c.delay_ms / 1000.0;
    int64_t pos = k_pos[g_c.pos];
    mpv_set_property(m, "sub-scale", MPV_FORMAT_DOUBLE, &sc);
    mpv_set_property(m, "sub-pos", MPV_FORMAT_INT64, &pos);
    mpv_set_property(m, "sub-delay", MPV_FORMAT_DOUBLE, &dl);
}

int  video_player_sub_size(void) { return g_c.size; }
int  video_player_sub_pos(void) { return g_c.pos; }
int  video_player_sub_delay_ms(void) { return g_c.delay_ms; }
void video_player_sub_size_set(int i) { if (i >= 0 && i < VIDEO_SUB_SIZES) { g_c.size = i; g_dirty = 1; apply_style(); } }
void video_player_sub_pos_set(int i) { if (i >= 0 && i < VIDEO_SUB_POSITIONS) { g_c.pos = i; g_dirty = 1; apply_style(); } }
void video_player_sub_delay_set(int ms) {
    if (ms < -VIDEO_SUB_DELAY_MAX) ms = -VIDEO_SUB_DELAY_MAX;
    if (ms > VIDEO_SUB_DELAY_MAX) ms = VIDEO_SUB_DELAY_MAX;
    g_c.delay_ms = ms;
    g_dirty = 1;
    apply_style();
}

void video_player_tracks_commit(void) {
    if (g_dirty && g_path[0]) vp_store_save(g_path, &g_c);
    g_dirty = 0;
}

void vp_tracks_observe(mpv_handle *m) {
    mpv_observe_property(m, 0, "track-list", MPV_FORMAT_NONE);
    mpv_observe_property(m, 0, "aid", MPV_FORMAT_NONE);
    mpv_observe_property(m, 0, "sid", MPV_FORMAT_NONE);
}

void vp_tracks_stop(void) { video_player_tracks_commit(); }

void vp_tracks_file_start(const char *path) {
    vp_tracks_stop();
    snprintf(g_path, sizeof(g_path), "%s", path ? path : "");
    vp_store_load(g_path, &g_c);
    g_dirty = 0;
    g_tr_dirty = 1;
    apply_style();
}

/* Remembered tracks are applied once the file's track list is known; a
 * choice whose track is gone (sidecar deleted) falls back to mpv's pick. */
void vp_tracks_event(const mpv_event *ev) {
    if (ev->event_id == MPV_EVENT_PROPERTY_CHANGE) {   /* ours are observed with id 0 (video_props.c: others) */
        if (ev->reply_userdata == 0) g_tr_dirty = 1;
        return;
    }
    if (ev->event_id != MPV_EVENT_FILE_LOADED) return;
    g_tr_dirty = 1;
    if (g_c.aid > 0 && find(VIDEO_TRACK_AUDIO, g_c.aid, NULL)) set_track(VIDEO_TRACK_AUDIO, g_c.aid);
    const track_t *s = NULL;
    if (g_c.sub_ext[0]) s = find(VIDEO_TRACK_SUB, 0, g_c.sub_ext);
    else if (g_c.sid > 0) s = find(VIDEO_TRACK_SUB, g_c.sid, NULL);
    if (s) set_track(VIDEO_TRACK_SUB, s->pub.id);
    else if (g_c.sid == 0) set_track(VIDEO_TRACK_SUB, 0);
}

static const char *current_label(int type, char *buf, size_t cap) {
    snprintf(buf, cap, "Off");
    if (!vp_active()) return buf;
    if (g_tr_dirty) rebuild();
    for (int i = 0; i < g_tr_n; ++i)
        if (g_tr[i].type == type && g_tr[i].pub.selected) { snprintf(buf, cap, "%s", g_tr[i].pub.label); break; }
    return buf;
}
const char *video_player_sub_label(void)   { static char b[64]; return current_label(VIDEO_TRACK_SUB, b, sizeof(b)); }
const char *video_player_audio_label(void) { static char b[64]; return current_label(VIDEO_TRACK_AUDIO, b, sizeof(b)); }
