/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/media/media_sheets.h"
#include "domains/media/media_session.h"
#include "domains/media/media_ui.h"
#include "domains/media/media_dots.h"
#include "core/kb.h"
#include "core/rescan.h"
#include "core/sprite.h"
#include "core/ui.h"
#include "domains/media/video_player.h"

#include <string.h>

#include <stdio.h>

void media_sheet_open(media_sheet_state_t *st, media_sheet_kind_t kind) {
    st->kind = kind;
    st->eq_row = 0;
    st->eq_adjust = 0;
    st->sleep_sel = (int)media_prefs_get()->sleep_timer;
    st->disp_zone = 0;
    st->disp_sel = (int)media_display_mode_get();
    st->viz_sel = (int)media_viz_style_get();
    if (kind == MEDIA_SHEET_OPTIONS) st->opt_sel = 0;
    st->from_options = 0;
    st->want_queue = 0;
    st->want_pl = 0;
    st->want_viz = 0;
    st->want_vsheet = 0;
}

/* Sub-panels opened from Options return to it (cursor kept); otherwise close. */
static void close_sub(media_sheet_state_t *st) {
    st->kind = st->from_options ? MEDIA_SHEET_OPTIONS : MEDIA_SHEET_NONE;
    st->from_options = 0;
}

static void toast_named(app_ctx_t *ctx, const char *prefix, const char *name) {
    char low[64], msg[96];
    kb_copy(low, sizeof(low), name);
    snprintf(msg, sizeof(msg), "%s%s", prefix, low);
    shell_toast(ctx, msg, 0);
}

#define EQ_ROWS (MEDIA_EQ_BANDS + 1)   /* three bands + reset */

/* Settings model: A enters a band, Left/Right change it (held = repeat via
 * main_repeat), A or B is done. Nothing changes the sound without that A. */
static void eq_on_action(media_sheet_state_t *st, app_ctx_t *ctx, input_action_t act) {
    if (st->eq_adjust) {
        if (act == ACT_CONFIRM || act == ACT_BACK) st->eq_adjust = 0;
        else if (act == ACT_LEFT || act == ACT_RIGHT) media_eq_adjust(st->eq_row, act == ACT_RIGHT ? +1 : -1);
        else if (act == ACT_UP || act == ACT_DOWN) {   /* moving away ends the edit, like Settings */
            st->eq_adjust = 0;
            st->eq_row += (act == ACT_DOWN) ? 1 : -1;
            if (st->eq_row < 0) st->eq_row = 0;
            if (st->eq_row >= EQ_ROWS) st->eq_row = EQ_ROWS - 1;
        }
        return;
    }
    if (act == ACT_BACK) { close_sub(st); return; }
    if (act == ACT_SEC) { st->kind = MEDIA_SHEET_NONE; st->from_options = 0; return; }   /* Y closes it all */
    if (act == ACT_UP && st->eq_row > 0) st->eq_row--;
    else if (act == ACT_DOWN && st->eq_row < EQ_ROWS - 1) st->eq_row++;
    else if (act == ACT_CONFIRM) {
        if (st->eq_row < MEDIA_EQ_BANDS) st->eq_adjust = 1;
        else if (!media_eq_is_flat()) { media_eq_reset(); shell_toast(ctx, "Equaliser reset to flat", 0); }
    }
}

enum { OPT_LIKE, OPT_DISPLAY, OPT_SPEED, OPT_STOP, OPT_QUEUE, OPT_REPEAT, OPT_SLEEP, OPT_XFADE, OPT_RGAIN, OPT_EQ,
       OPT_ADDPL, OPT_SAVEQ, OPT_VIZ, OPT_INFO, OPT_SUBS, OPT_AUDIO, OPT_ASPECT, OPT_RESCAN };
/* The same order on both kinds (docs/ux/01-media-apps.md §2.2.1): info, up next,
 * stop, then the kind's own everyday rows; then "more options". Stop is third:
 * on the first screen in both interfaces, never under the opening cursor (R3 is
 * the one-press stop). Videos have no favorite
 * until it can be kept per file and listed. */
static const int k_opt_music[] = {OPT_INFO, OPT_QUEUE, OPT_STOP, OPT_ADDPL, OPT_LIKE, OPT_SLEEP,
                                  OPT_VIZ, OPT_DISPLAY, OPT_EQ, OPT_XFADE, OPT_RGAIN, OPT_RESCAN};
static const int k_opt_video[] = {OPT_INFO, OPT_QUEUE, OPT_STOP, OPT_SUBS, OPT_AUDIO, OPT_SLEEP,
                                  OPT_REPEAT, OPT_SPEED, OPT_ASPECT, OPT_RESCAN};
#define N_OPT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define OPT_EVERYDAY 6   /* rows before "more options", both kinds */

int media_options_count(void) { return media_session_tab() == MEDIA_TAB_VIDEO ? N_OPT(k_opt_video) : N_OPT(k_opt_music); }

static int opt_id(int i) {
    int vid = (media_session_tab() == MEDIA_TAB_VIDEO);
    if (i < 0 || i >= media_options_count()) return OPT_STOP;
    return vid ? k_opt_video[i] : k_opt_music[i];
}

int media_options_more(void) { return OPT_EVERYDAY < media_options_count() ? OPT_EVERYDAY : media_options_count(); }

/* Sleep timer value: minutes left while it runs, else the setting. */
static void sleep_value(char *val, size_t cap) {
    int rem = media_sleep_remaining_sec();
    if (rem > 0) snprintf(val, cap, "%d min left", (rem + 59) / 60);
    else kb_sentence(val, cap, media_sleep_label(media_prefs_get()->sleep_timer));
}

const char *media_option_row(int i, char *val, size_t cap, int *kind) {
    const media_player_prefs_t *pr = media_prefs_get();
    static const double rates[5] = {0.5, 1.0, 1.5, 2.0, 2.5};
    *kind = 0;
    val[0] = '\0';
    switch (opt_id(i)) {
    case OPT_LIKE:    *kind = 3; snprintf(val, cap, "%s", media_liked_current() ? "On" : "Off"); return "Favorite";
    case OPT_DISPLAY: *kind = 1; kb_sentence(val, cap, media_display_mode_name(media_display_mode_get())); return "Display & visualiser";
    case OPT_SPEED:   snprintf(val, cap, "%.2f\xC3\x97", rates[media_speed_cur()]); return "Speed";
    case OPT_QUEUE: {
        int m = media_session_tab() == MEDIA_TAB_MUSIC;
        *kind = 1;
        snprintf(val, cap, "%d / %d", (m ? media_session_status()->index : media_vq_index()) + 1,
                 m ? media_session_status()->count : media_vq_count());
        return "Up next";
    }
    case OPT_REPEAT:  kb_sentence(val, cap, media_repeat_label(pr->repeat)); return "Repeat";
    case OPT_SLEEP:   *kind = 1; sleep_value(val, cap); return "Sleep timer";
    case OPT_EQ:      *kind = 1; snprintf(val, cap, "%s", media_eq_is_flat() ? "Flat" : "On"); return "Equaliser";
    case OPT_XFADE:   snprintf(val, cap, "%s", media_xfade_label()); return "Crossfade";
    case OPT_RGAIN:   snprintf(val, cap, "%s", media_rgain_label()); return "ReplayGain";
    case OPT_ADDPL:   *kind = 1; return "Add to playlist\xE2\x80\xA6";
    case OPT_SAVEQ:   *kind = 1; return "Save queue as playlist";
    case OPT_VIZ:     *kind = 1; return "Fullscreen visualiser";
    case OPT_INFO:    *kind = 1; return "Info";
    case OPT_SUBS:    *kind = 1; if (!media_video_stopped()) kb_sentence(val, cap, video_player_sub_label()); return "Subtitles";
    case OPT_AUDIO:   *kind = 1; if (!media_video_stopped()) kb_sentence(val, cap, video_player_audio_label()); return "Audio track";
    case OPT_ASPECT:  kb_sentence(val, cap, media_pic_label()); return "Aspect";
    case OPT_RESCAN:  return "Rescan library";
    default:          *kind = 2; return "Stop playback";
    }
}

int media_option_icon(int i) {
    switch (opt_id(i)) {
    case OPT_LIKE:    return ICON_STAR;
    case OPT_DISPLAY: return ICON_PHOTOS;
    case OPT_SPEED:   return ICON_SPEED;
    case OPT_QUEUE:   return ICON_LIST;
    case OPT_REPEAT:  return ICON_REPEAT;
    case OPT_SLEEP:   return ICON_MOON;
    case OPT_EQ:      return ICON_AUDIO;
    case OPT_XFADE:   return ICON_SHUFFLE;
    case OPT_RGAIN:   return ICON_VOL;
    case OPT_ADDPL:   return ICON_PLUS;
    case OPT_SAVEQ:   return ICON_LIST;
    case OPT_VIZ:     return ICON_BARS;
    case OPT_INFO:    return ICON_INFO;
    case OPT_SUBS:    return ICON_READER;
    case OPT_AUDIO:   return ICON_PHONES;
    case OPT_ASPECT:  return ICON_ASPECT;
    case OPT_RESCAN:  return ICON_REPEAT;
    default:          return ICON_POWER;
    }
}

static void options_on_action(media_sheet_state_t *st, app_ctx_t *ctx, input_action_t act) {
    int n = media_options_count();
    if (act == ACT_BACK || act == ACT_SEC) { st->kind = MEDIA_SHEET_NONE; return; }   /* Y opened it, Y closes it */
    if (ui_console() && !ui_dots()) {
        if (act == ACT_LEFT  && (st->opt_sel & 1)) st->opt_sel--;
        if (act == ACT_RIGHT && !(st->opt_sel & 1) && st->opt_sel + 1 < n) st->opt_sel++;
        if (act == ACT_UP    && st->opt_sel >= 2) st->opt_sel -= 2;
        if (act == ACT_DOWN  && st->opt_sel + 2 < n) st->opt_sel += 2;
        else if (act == ACT_DOWN && st->opt_sel + 1 < n) st->opt_sel = n - 1;
    } else {
        if (act == ACT_UP && st->opt_sel > 0)       st->opt_sel--;
        if (act == ACT_DOWN && st->opt_sel < n - 1) st->opt_sel++;
    }
    if (act != ACT_CONFIRM) return;
    switch (opt_id(st->opt_sel)) {
    case OPT_LIKE:    media_liked_toggle(); break;
    case OPT_DISPLAY: media_sheet_open(st, MEDIA_SHEET_DISPLAY); st->from_options = 1; break;
    case OPT_SPEED:   media_speed_cycle(); break;
    case OPT_QUEUE:   st->kind = MEDIA_SHEET_NONE; st->want_queue = 1; break;
    case OPT_REPEAT:  media_repeat_cycle(); break;
    case OPT_SLEEP:   media_sheet_open(st, MEDIA_SHEET_SLEEP); st->from_options = 1; break;
    case OPT_EQ:      media_sheet_open(st, MEDIA_SHEET_EQ); st->from_options = 1; break;
    case OPT_XFADE:   media_xfade_cycle(); break;
    case OPT_RGAIN:   media_rgain_cycle(); break;
    case OPT_ADDPL:   st->kind = MEDIA_SHEET_NONE; st->want_pl = 1; break;
    case OPT_SAVEQ:   st->kind = MEDIA_SHEET_NONE; st->want_pl = 2; break;
    case OPT_VIZ:     st->kind = MEDIA_SHEET_NONE; st->want_viz = 1; break;
    case OPT_INFO:    media_info_open(st); break;
    case OPT_ASPECT:  media_pic_cycle(); break;
    case OPT_RESCAN:  st->kind = MEDIA_SHEET_NONE; rescan_all(); shell_toast(ctx, "Rescanned media library", 0); break;
    case OPT_SUBS:
    case OPT_AUDIO:   /* the track sheets need a loaded file */
        if (media_video_stopped()) { shell_toast(ctx, "Play the video to choose tracks", 0); break; }
        st->kind = MEDIA_SHEET_NONE;
        st->want_vsheet = opt_id(st->opt_sel) == OPT_SUBS ? 1 : 2;
        break;
    default:          st->kind = MEDIA_SHEET_NONE; shell_set_fullscreen(ctx, 0); media_stop_active(); shell_toast(ctx, "Stopped", 0); break;
    }
}

void media_sheet_on_action(media_sheet_state_t *st, app_ctx_t *ctx, input_action_t act) {
    if (st->kind == MEDIA_SHEET_NONE) return;
    if (st->kind == MEDIA_SHEET_OPTIONS) {
        options_on_action(st, ctx, act);
    } else if (st->kind == MEDIA_SHEET_INFO) {   /* read-only: Up / Down scroll, B back to options, Y closes */
        if (act == ACT_BACK) close_sub(st);
        else if (act == ACT_SEC) { st->kind = MEDIA_SHEET_NONE; st->from_options = 0; }
        else if (act == ACT_UP || act == ACT_DOWN) media_info_scroll(st, act == ACT_DOWN ? +1 : -1);
    } else if (st->kind == MEDIA_SHEET_EQ) {
        eq_on_action(st, ctx, act);
    } else if (act == ACT_SEC) {   /* sleep timer, display: Y closes it all (B goes back to options) */
        st->kind = MEDIA_SHEET_NONE; st->from_options = 0;
    } else if (st->kind == MEDIA_SHEET_SLEEP) {
        if (act == ACT_BACK) { close_sub(st); return; }
        if (act == ACT_UP && st->sleep_sel > 0)               st->sleep_sel--;
        if (act == ACT_DOWN && st->sleep_sel < SLEEP_COUNT - 1) st->sleep_sel++;
        if (act == ACT_CONFIRM) {
            media_sleep_set((media_sleep_t)st->sleep_sel);
            toast_named(ctx, "Sleep timer: ", media_sleep_label((media_sleep_t)st->sleep_sel));
            close_sub(st);
        }
    } else if (st->kind == MEDIA_SHEET_DISPLAY) {
        if (act == ACT_BACK) { close_sub(st); return; }
        if (ui_dots()) { md_display_nav(st, act); if (act != ACT_CONFIRM) return; }
        else if (act == ACT_UP || act == ACT_DOWN) st->disp_zone = !st->disp_zone;
        if (st->disp_zone == 0) {
            if (act == ACT_LEFT && st->disp_sel > 0)               st->disp_sel--;
            if (act == ACT_RIGHT && st->disp_sel < DISP_COUNT - 1) st->disp_sel++;
            if (act == ACT_CONFIRM) media_display_mode_set((media_display_mode_t)st->disp_sel);
        } else {
            if (act == ACT_LEFT && st->viz_sel > 0)              st->viz_sel--;
            if (act == ACT_RIGHT && st->viz_sel < VIZ_COUNT - 1) st->viz_sel++;
            if (act == ACT_CONFIRM) {
                media_viz_style_set((media_viz_style_t)st->viz_sel);
                toast_named(ctx, "Visualiser: ", media_viz_style_name((media_viz_style_t)st->viz_sel));
            }
        }
    }
}

void media_sheet_render(const media_sheet_state_t *st, app_ctx_t *ctx, SDL_Renderer *r) {
    if (st->kind == MEDIA_SHEET_NONE) return;
    if (ui_dots()) {
        if (st->kind == MEDIA_SHEET_EQ) md_eq(st, ctx, r);
        else if (st->kind == MEDIA_SHEET_INFO) md_info(st, ctx, r);
        else if (st->kind == MEDIA_SHEET_DISPLAY) md_display(st, ctx, r);
        else if (st->kind == MEDIA_SHEET_SLEEP) md_sleep(st, ctx, r);
        else md_options(st, ctx, r);
        return;
    }
    if (st->kind == MEDIA_SHEET_EQ)           media_sheet_render_eq(st, ctx, r);
    else if (st->kind == MEDIA_SHEET_INFO)    media_info_render(st, ctx, r);
    else if (st->kind == MEDIA_SHEET_DISPLAY) media_sheet_render_display(st, ctx, r);
    else                                      media_sheet_render_list(st, ctx, r);
}

const char *media_sheet_hint(const media_sheet_state_t *st) {
    if (st->kind == MEDIA_SHEET_EQ) {
        if (st->eq_adjust) return "[Left/Right] Change  [A] Done  [B] Done";
        return st->eq_row < MEDIA_EQ_BANDS ? "[A] Adjust  [Up/Down] Move  [B] Close"
                                           : "[A] Reset  [Up/Down] Move  [B] Close";
    }
    if (st->kind == MEDIA_SHEET_DISPLAY)
        return ui_dots() ? "[Up/Down] Select  [A] Choose  [B] Close" : "[Up/Down] Section  [Left/Right] Choice  [A] Apply  [B] Close";
    if (st->kind == MEDIA_SHEET_SLEEP)
        return "[Up/Down] Duration  [A] Set Timer  [B] Close";
    if (st->kind == MEDIA_SHEET_OPTIONS)
        return "[Up/Down] Select  [A] Choose  [B] Close";
    if (st->kind == MEDIA_SHEET_INFO) return "[Up/Down] Scroll  [Y] Close  [B] Back";
    return NULL;
}
