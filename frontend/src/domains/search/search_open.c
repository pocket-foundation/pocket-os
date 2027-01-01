/* SPDX-License-Identifier: AGPL-3.0-only */
/* Search hit actions: open it in its own app (core/open_request.h hand-off,
 * or the media session for music and video) and "show in files"; Y opens
 * them as the hit's options sheet (Y = options in every content app). */
#define _POSIX_C_SOURCE 200809L
#include "domains/search/search_priv.h"
#include "domains/media/media_session.h"
#include "core/kb.h"
#include "core/open_request.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static int ext_is(const char *path, const char *const *list) {
    const char *e = strrchr(path, '.');
    if (!e || strchr(e, '/')) return 0;
    for (; *list; ++list) if (!strcasecmp(e + 1, *list)) return 1;
    return 0;
}

static const char *const AUDIO[] = {"mp3", "flac", "ogg", "opus", "m4a", "aac", "wav", "wma", NULL};
static const char *const VIDEO[] = {"mp4", "mkv", "avi", "mov", "webm", "m4v", "mpg", "mpeg", "ts", NULL};
static const char *const BOOKS[] = {"epub", "pdf", "cbz", "cbr", "cb7", "cbt", NULL};

static void open_media(app_ctx_t *ctx, int video, const char *path) {
    if (video) media_video_play_file(path);
    else media_music_play_file(path);
    media_session_set_tab(video ? MEDIA_TAB_VIDEO : MEDIA_TAB_MUSIC);
    media_session_set_from_browse(0);
    media_session_set_browse(0);
    shell_push(ctx, DOMAIN_MEDIA);
}

static void hand_off(app_ctx_t *ctx, domain_id_t d, const si_hit_t *h) {
    open_request_set(d, h->path, h->name);
    shell_push(ctx, d);
}

void ss_open_hit(app_ctx_t *ctx, const si_hit_t *h) {
    struct stat st;
    if (h->kind == SK_SETTING) {
        char row[16];
        snprintf(row, sizeof(row), "row:%d", h->ref);
        open_request_set(DOMAIN_SETTINGS, row, NULL);
        shell_push(ctx, DOMAIN_SETTINGS);
        return;
    }
    if (h->kind != SK_MUSIC && stat(h->path, &st) != 0) { shell_toast(ctx, "That file is gone. Search again to refresh", 1); return; }
    switch (h->kind) {
    case SK_GAME:  hand_off(ctx, DOMAIN_GAMES, h); return;
    case SK_VIDEO: open_media(ctx, 1, h->path); return;
    case SK_BOOK:  hand_off(ctx, DOMAIN_EBOOK, h); return;
    case SK_PHOTO: hand_off(ctx, DOMAIN_PHOTOS, h); return;
    case SK_MUSIC: {
        char cmd[32];
        snprintf(cmd, sizeof(cmd), "LIBSELECT %d", h->ref);
        media_session_cmd(cmd);
        media_session_set_tab(MEDIA_TAB_MUSIC);
        media_session_set_from_browse(0);
        media_session_set_browse(0);
        shell_push(ctx, DOMAIN_MEDIA);
        return;
    }
    default: break;
    }
    /* files: by type, else the folder in Files */
    if (S_ISDIR(st.st_mode))             ss_show_in_files(ctx, h);
    else if (open_is_photo(h->path))     hand_off(ctx, DOMAIN_PHOTOS, h);
    else if (ext_is(h->path, BOOKS))     hand_off(ctx, DOMAIN_EBOOK, h);
    else if (ext_is(h->path, AUDIO))     open_media(ctx, 0, h->path);
    else if (ext_is(h->path, VIDEO))     open_media(ctx, 1, h->path);
    else                                 ss_show_in_files(ctx, h);
}

/* Music hits carry a library index: pocket-musicd knows the file (PATH <gen> l <idx>). */
static int music_path(int idx, char *out, size_t cap) {
    char cmd[64], resp[1100];
    const music_status_t *st = media_session_status();
    snprintf(cmd, sizeof(cmd), "PATH %d l %d", st ? st->gen : 0, idx);
    if (music_client_cmd(cmd, resp, sizeof(resp)) != 0) return 0;
    resp[strcspn(resp, "\r\n")] = '\0';
    if (strncmp(resp, "OK ", 3) == 0) memmove(resp, resp + 3, strlen(resp + 3) + 1);
    if (resp[0] != '/' || strlen(resp) >= cap) return 0;
    memcpy(out, resp, strlen(resp) + 1);
    return 1;
}

void ss_show_in_files(app_ctx_t *ctx, const si_hit_t *h) {
    char path[SI_PATH + 32];
    if (h->kind == SK_MUSIC) {
        if (!music_path(h->ref, path, sizeof(path))) { shell_toast(ctx, "Can't find that song's file right now", 1); return; }
    } else snprintf(path, sizeof(path), "%s", h->path);
    open_request_set(DOMAIN_FILES, path, NULL);
    shell_push(ctx, DOMAIN_FILES);
}

/* ---- options sheet (Y on a hit): open / show in files ---- */
int ss_opts_open = 0;
static int      g_osel;
static si_hit_t g_ohit;
static const char *const OPT_LBL[2] = {"Open", "Show in files"};

void ss_opts_show(const si_hit_t *h) { g_ohit = *h; g_osel = 0; ss_opts_open = 1; }

void ss_opts_action(app_ctx_t *ctx, input_action_t act) {
    if (act == ACT_BACK || act == ACT_SEC) { ss_opts_open = 0; return; }
    if (act == ACT_UP || act == ACT_DOWN) { g_osel ^= 1; return; }
    if (act != ACT_CONFIRM) return;
    ss_opts_open = 0;
    if (g_osel == 0) ss_open_hit(ctx, &g_ohit);
    else ss_show_in_files(ctx, &g_ohit);
}

int ss_opts_sel(const char **name) { *name = g_ohit.name; return g_osel; }

void ss_opts_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!ss_opts_open) return;
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    int c = m->console, tp = c ? m->heading_px : 22, lp = ui_label_px(), rh = c ? m->row_h_sm : 60;
    int pw = c ? 820 : 640, hdr = c ? 96 : 80, ph = hdr + 2 * (rh + 8) + 24;
    int px = (SCREEN_W - pw) / 2, py = TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - ph) / 2;
    kb_panel(r, th, px, py, pw, ph);
    font_draw_ellipsis(f, r, g_ohit.name, px + 32, kb_ty(py + hdr / 2 + 4, tp), pw - 64, tp, FONT_SEMIBOLD, th->text);
    static kb_slide_t slide;
    int rx = px + 16, rw = pw - 32, ry = py + hdr;
    for (int i = 0; i < 2; ++i) kb_row(r, th, rx, ry + i * (rh + 8), rw, rh, 0);
    kb_focus_slide(r, th, &slide, rx, ry + g_osel * (rh + 8), rw, rh);
    for (int i = 0; i < 2; ++i)
        font_draw(f, r, OPT_LBL[i], rx + 24, kb_ty(ry + i * (rh + 8) + rh / 2, lp), lp, FONT_MEDIUM, kb_row_fg(th, i == g_osel));
}
