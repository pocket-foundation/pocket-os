/* SPDX-License-Identifier: AGPL-3.0-only */
/* Home main layout: display window, Continue row, app keypad (two rows of
 * three, then files and a wide settings key), status strip (docs/pocketos-v3-te-mock.html
 * S.home; recent activity and search are the Y and X keys, not tiles). */
#include "domains/home/home_priv.h"
#include "domains/media/media_session.h"
#include "core/clock.h"
#include "core/kb.h"
#include "core/sprite.h"
#include "core/sys_notice.h"
#include "core/sys_hw.h"
#include "core/types.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <time.h>


static const char *k_names[HOME_KEY_COUNT] = {
    "Recents", "Games", "Music", "Video", "Photos", "Reader", "Files", "Settings"
};
static const int k_icons[HOME_KEY_COUNT] = {
    APPICON_RECENT, APPICON_GAMES, APPICON_MUSIC, APPICON_VIDEO, APPICON_PHOTOS, APPICON_READER, APPICON_FILES, APPICON_SETTINGS
};


/* Generic cover stand-in (no artwork on device): blue sky, red band, yellow
 * peak, light peak and sun, scaled to sz px. */
static void draw_cover(SDL_Renderer *r, const theme_t *th, int x, int y, int sz, int rad) {
    SDL_Rect clip = {x, y, sz, sz};
    draw_rrect(r, x, y, sz, sz, rad, th->accent);
    SDL_RenderSetClipRect(r, &clip);
    draw_rect(r, x, y + sz * 30 / 100, sz, sz * 11 / 100, th->danger);
    draw_rect(r, x, y + sz * 50 / 100, sz, sz * 9 / 100, th->danger);
    draw_tri(r, x - sz * 0.05f, y + sz, x + sz * 0.33f, y + sz * 0.38f, x + sz * 0.7f, y + sz, th->play);
    draw_tri(r, x + sz * 0.45f, y + sz, x + sz * 0.75f, y + sz * 0.5f, x + sz * 1.05f, y + sz, th->display_ink);
    draw_disc(r, x + sz * 77 / 100, y + sz * 25 / 100, sz * 20 / 100, th->display_ink);
    SDL_RenderSetClipRect(r, NULL);
}

static void fmt_time(char *buf, size_t n, int sec) {
    if (sec < 0) sec = 0;
    snprintf(buf, n, "%02d:%02d", sec / 60, sec % 60);
}

static void render_display(app_ctx_t *ctx, SDL_Renderer *r, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const music_status_t *ms = media_session_status();
    const char *title = media_session_now_title();
    int x = 32, y = 86;
    kb_display(r, th, x, y, 456, 340);
    /* focus: the caption block turns into a light plate on the dark window (no ring) */
    SDL_Color ink = th->display_ink, mu = th->display_muted;
    if (focused && !kb_focus_suppressed()) {
        draw_rrect(r, x + 8, y + 194, 440, 78, 12, th->display_ink);
        ink = mu = th->display_bg;
    }

    if (!title[0]) {
        draw_rrect(r, x + 18, y + 18, 168, 168, 8, th->display_line);
        sprite_icon(r, ICON_MUSIC, 64, x + 102, y + 102, th->display_muted);
        font_draw(f, r, "Nothing playing yet", x + 18, y + 204, 26, FONT_SEMIBOLD, ink);
        font_draw_ellipsis(f, r, "Play something and it shows up here", x + 18, y + 240, 420, 18,
                           FONT_REGULAR, mu);
        return;
    }

    int is_vid = media_session_cur_video();
    int playing = media_session_now_playing();
    const media_player_prefs_t *pr = media_prefs_get();
    int pos = is_vid ? pr->video_pos_sec : ms->pos_sec;
    int dur = is_vid ? media_video_dur(-1) : ms->dur_sec;
    const char *artist = is_vid ? media_video_meta(-1) : (ms->artist[0] ? ms->artist : "Unknown artist");

    SDL_Texture *art = is_vid ? NULL : media_art_now(r, MEDIA_ART_BIG);
    if (art) home_draw_art(r, art, x + 18, y + 18, 168);
    else draw_cover(r, th, x + 18, y + 18, 168, 8);
    kb_marker(r, x + 206, y + 20 + 2, 14, th->display_yellow);
    font_draw(f, r, playing ? "Now playing" : media_session_now_stopped() ? "Stopped" : "Paused", x + 228, kb_ty(y + 29, 18), 18,
              FONT_MEDIUM, th->display_muted);
    char t[16], d[32];
    fmt_time(t, sizeof(t), pos);
    font_draw_tnum(f, r, t, x + 206, y + 98, 44, FONT_SEMIBOLD, th->display_ink);
    fmt_time(t, sizeof(t), dur);
    snprintf(d, sizeof(d), "of %s", t);
    font_draw_tnum(f, r, d, x + 208, y + 150, 16, FONT_REGULAR, th->display_muted);
    font_draw_ellipsis(f, r, title, x + 18, y + 204, 420, 24, FONT_SEMIBOLD, ink);
    font_draw_ellipsis(f, r, artist, x + 18, y + 236, 420, 18, FONT_REGULAR, mu);
    kb_progress(r, th, x + 18, y + 294, 420, dur > 0 ? (double)pos / dur : 0.0);   /* a plain bar: no made-up waveform */
}

static int cat_icon(rec_cat_t c) {
    return c == REC_GAME ? ICON_GAMES : c == REC_MUSIC ? ICON_MUSIC
         : c == REC_VIDEO ? ICON_VIDEO : c == REC_PHOTO ? ICON_PHOTOS : ICON_READER;
}

/* One row: the newest item with a real resume point ("continue"), else the
 * newest thing opened ("recent"). The full lists live in recent activity (Y). */
static void render_continue(app_ctx_t *ctx, SDL_Renderer *r, int focused) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int resumable = 0;
    const recent_item_t *it = home_continue_item(&resumable);
    static const char *cat[] = {"", "game", "music", "video", "book", "photo", "comic"};
    kb_section_label(r, f, th, 32, 446, 456, resumable || !it ? "Continue" : "Recent", it ? cat[it->cat] : NULL);
    if (focused) kb_focus_row(r, th, 32, 482, 456, 84);
    else draw_rrect(r, 32, 482, 456, 84, KB_R_ROW, th->surface);
    if (!it) {
        sprite_icon(r, ICON_RECENT, 32, 32 + 44, 482 + 42, kb_row_muted(th, focused));
        const char *np = media_session_now_title();
        int media = np && np[0];   /* the display already shows the loaded song / video */
        font_draw(f, r, media ? "Nothing else to continue" : "Nothing to continue yet", 32 + 76, kb_ty(482 + 28, 20), 20,
                  FONT_MEDIUM, kb_row_fg(th, focused));
        font_draw_ellipsis(f, r, media ? "Games and books you open land here" : "Games and media you open land here",
                           32 + 76, kb_ty(482 + 58, 16), 360, 16, FONT_REGULAR, kb_row_muted(th, focused));
        return;
    }
    SDL_Texture *art = recents_art(r, it);
    if (art) home_draw_art(r, art, 32 + 12, 482 + 12, 60);
    else {
        draw_rrect(r, 32 + 12, 482 + 12, 60, 60, 8, th->surface_2);
        sprite_icon(r, cat_icon(it->cat), 32, 32 + 42, 482 + 42, th->text);
    }
    font_draw_ellipsis(f, r, it->title, 32 + 86, 482 + 13, 250, 20, FONT_SEMIBOLD, kb_row_fg(th, focused));
    char sub[128];
    if (it->prog > 0 && it->prog < RECENTS_PROG_DONE)
        snprintf(sub, sizeof(sub), "%d%%%s%.100s", it->prog / 10, it->sub[0] ? " \xC2\xB7 " : "", it->sub);
    else snprintf(sub, sizeof(sub), "%s", it->sub);
    font_draw_ellipsis(f, r, sub, 32 + 86, 482 + 44, 250, 16, FONT_REGULAR, kb_row_muted(th, focused));
    char when[24];
    recents_fmt_when(it->ts, when, sizeof(when));
    font_draw_tnum_right(f, r, when, 32 + 456 - 16, kb_ty(482 + 42, 16), 16, FONT_MEDIUM, kb_row_muted(th, focused));
}

static void render_keypad(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    sprite_appicon_colors_t ac = sprite_appicon_theme(th);
    for (int k = 0; k < HOME_KEY_COUNT; ++k) {
        int wide = k == HOME_KEY_SETTINGS, x = 512 + (k % 3) * 164, y = 86 + (k / 3) * 164, w = wide ? 316 : 152;
        kb_key_style_t st = wide ? KEY_MOD : KEY_ALPHA;
        int foc = (g_home_zone == HOME_ZONE_KEYS && g_home_key == k);
        SDL_Color fg = kb_key(r, th, x, y, w, 152, st, foc);
        char ix[4];
        snprintf(ix, sizeof(ix), "%02d", k + 1);
        font_draw_tnum(f, r, ix, x + 12, kb_ty(y + 18, 16), 16, FONT_MEDIUM, wide && !foc ? th->text : kb_key_muted(th, foc));
        sprite_appicon(r, k_icons[k], 64, x + (w - 64) / 2, y + 26, &ac);
        if (wide && sys_notice(SYS_NOTICE_UPDATE)) draw_disc(r, x + w - 20, y + 20, 14, th->accent);   /* settings: an update waits */
        font_draw_ellipsis(f, r, k_names[k], x + 12, y + 152 - 10 - 20 - 4, w - 24, 20, FONT_SEMIBOLD, fg);
    }
}

static void render_status(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    char date[40], tmp[40], sd[40] = "SD1", ver[40];
    struct tm tmv;
    clock_local(&tmv);
    if (clock_valid()) strftime(tmp, sizeof(tmp), "%a %d %b %Y", &tmv);
    else snprintf(tmp, sizeof(tmp), "Date not set");
    kb_copy(date, sizeof(date), tmp);
    kb_section_label(r, f, th, 32, 596, 960, date, DEV_SHORT_NAME);

    /* Status probes hit the filesystem/network stack: refresh at most every 2 s. */
    static Uint32 last_probe = 0;
    static char c_sd[48] = "", c_ver[32] = "";   /* no network row: the top-bar bars say it (§8.3) */
    Uint32 nowt = SDL_GetTicks();
    if (last_probe == 0 || nowt - last_probe > 2000) {
        last_probe = nowt ? nowt : 1;
        const char *root = getenv("POCKET_FILES_ROOT");
        if (!root || !root[0]) root = getenv("HOME");
        struct statvfs sv;
        c_sd[0] = '\0';
        if (root && root[0] && statvfs(root, &sv) == 0 && sv.f_blocks > 0)
            snprintf(c_sd, sizeof(c_sd), "SD1 %.1f GB free", ((double)sv.f_bavail * (double)sv.f_frsize) / 1e9);
        /* Same source as settings / Control Center: /etc/pocketos/version. */
        snprintf(c_ver, sizeof(c_ver), "%s", POCKETOS_VERSION_FALLBACK);
        FILE *vf = fopen("/etc/pocketos/version", "r");
        if (vf) {
            char line[32];
            if (fgets(line, sizeof(line), vf)) {
                line[strcspn(line, "\r\n")] = '\0';
                if (line[0]) snprintf(c_ver, sizeof(c_ver), "%s", line);
            }
            fclose(vf);
        }
    }
    snprintf(sd, sizeof(sd), "%.*s", (int)sizeof(sd) - 1, c_sd);
    snprintf(ver, sizeof(ver), "%.*s", (int)sizeof(ver) - 1, c_ver);
    int ty = kb_ty(638, 16);
    font_draw_tnum(f, r, sd, 32, ty, 16, FONT_REGULAR, th->muted);
    font_draw_tnum_right(f, r, ver, 32 + 960, ty, 16, FONT_REGULAR, th->muted);
}

void home_render_main(app_ctx_t *ctx, SDL_Renderer *r) {
    render_display(ctx, r, g_home_zone == HOME_ZONE_DISPLAY);
    render_continue(ctx, r, g_home_zone == HOME_ZONE_CONTINUE);
    render_keypad(ctx, r);
    render_status(ctx, r);
}
