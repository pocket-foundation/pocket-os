/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system -> updates: the panel (docs/ux/03-system-flows-and-states.md
 * §updates). Top to bottom: one headline, one or two calm sentences, at most
 * one note card (what blocks the next step, or how the last update ended), a
 * scrolling card (what's new / before you install) or a progress bar, the keys. */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_upd_priv.h"
#include "domains/settings/settings_ctrl.h"
#include "core/icon_data.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/sprite.h"

#include <stdio.h>
#include <string.h>

#define CX (PNL_X + 32)
#define CW (PNL_W - 64)
#define KEY_Y (PNL_Y + PNL_H - 32 - pn_key_h())

static const char *const BEFORE[] = {
    "Takes a few minutes. The handheld will restart automatically",
    "Screen stays black? Hold power 10 seconds, turn it on, then do both again: this version comes back",
    "If the new version can't start, this one is restored automatically",
    "Games, saves, music and settings are not touched",
};

/* Installing: one bar over all five steps of pocket-update apply. */
static double install_frac(const job_state_t *j, const char **what) {
    static const char *const stage[] = {"unpacking", "verifying", "writing", "checking", "cores"};
    static const char *const label[] = {"Unpacking the update", "Checking the files", "Writing the new system",
                                        "Checking the new system", "Installing emulator cores"};
    static const double from[] = {0.0, 0.12, 0.22, 0.88, 0.97}, span[] = {0.12, 0.10, 0.66, 0.09, 0.03};
    *what = "Starting";
    for (int i = 0; i < 5; ++i) {
        if (strcmp(j->stage, stage[i]) != 0) continue;
        *what = label[i];
        double in = j->total > 0 ? (double)j->done / (double)j->total : 0.0;
        return from[i] + span[i] * (in > 1.0 ? 1.0 : in);
    }
    return 0.0;
}

static const char *auto_line(void) {
    switch (prefs_get()->auto_update) {
    case 1:  return "PocketOS also checks automatically about once a day, while Wi-Fi is already on.";
    case 2:  return "PocketOS also checks automatically about once a day and downloads on the charger. Installing always waits for you.";
    default: return "Automatic updates are off: PocketOS only looks when you ask.";
    }
}

/* Headline and sentence of the current state. */
static void words(const job_state_t *j, char *head, size_t hc, char *sub, size_t sc) {
    const upd_t *u = &g_upd;
    char a[24], when[48];
    const char *leaf = strrchr(u->pkg, '/');
    sys_fmt_bytes(u->size, a, sizeof(a));
    sub[0] = '\0';
    if (u->later) {
        snprintf(head, hc, "When should PocketOS remind you?");
        snprintf(sub, sc, "Version %s stays here in updates. You can install it whenever you like.", u->latest);
        return;
    }
    switch (u->state) {
    case U_CHECKING:
        snprintf(head, hc, "Checking for updates\xE2\x80\xA6");
        snprintf(sub, sc, "This takes a few seconds.");
        break;
    case U_UPTODATE:
        upd_checked_text(when, sizeof(when));
        snprintf(head, hc, "PocketOS %s is up to date", sys_version());
        snprintf(sub, sc, "%s%s%s", when, when[0] ? ". " : "", auto_line());
        break;
    case U_FLASH:
        snprintf(head, hc, "PocketOS %s needs a full install", u->latest);
        snprintf(sub, sc, "It changes a part that can't be updated from here. Put the card in a computer and flash the full image. "
                 "Make a backup first: Settings \xE2\x80\xBA System \xE2\x80\xBA Backup.");
        break;
    case U_AVAILABLE:
        snprintf(head, hc, "PocketOS %s is available", u->latest);
        if (!strcmp(u->skipped, u->latest)) snprintf(sub, sc, "You skipped this version. It stays here in case you change your mind.");
        else snprintf(sub, sc, "%s download \xC2\xB7 games, saves and settings stay as they are.", a);
        break;
    case U_DOWNLOADING:
        snprintf(head, hc, strcmp(j->stage, "verifying") ? "Downloading PocketOS %s" : "Checking the download\xE2\x80\xA6", u->latest);
        if (u->auto_job) snprintf(sub, sc, "Downloading automatically while charging. It pauses when you unplug it or start a game.");
        else snprintf(sub, sc, "You can leave this screen and keep playing: the download goes on.");
        break;
    case U_PAUSED:
        snprintf(head, hc, "PocketOS %s \xC2\xB7 download paused", u->latest);
        snprintf(sub, sc, "The part you have is kept on the card. Resume goes on from there.");
        break;
    case U_READY:
        snprintf(head, hc, "PocketOS %s is ready to install", u->latest);
        snprintf(sub, sc, "Downloaded and checked. Nothing changes until you install it.");
        break;
    case U_LOCAL:
        snprintf(head, hc, "PocketOS %s is on the card", u->latest);
        snprintf(sub, sc, "%.80s \xC2\xB7 %s. It is checked before anything changes.%s", leaf ? leaf + 1 : u->pkg, a,
                 upd_ver_newer(u->latest, sys_version()) ? "" : " it is not newer than the installed system.");
        break;
    case U_INSTALLING:
        snprintf(head, hc, "Installing PocketOS %s", u->latest);
        snprintf(sub, sc, "Don't turn the handheld off. It will restart automatically when the update is done.");
        break;
    case U_INSTALLED:
        snprintf(head, hc, "PocketOS %s is installed", u->latest);
        snprintf(sub, sc, "It starts the next time the handheld restarts.");
        break;
    case U_ERROR:
        snprintf(head, hc, "%s", u->err_retry == JOB_DOWNLOAD ? "The download didn't finish"
                 : u->err_retry == JOB_APPLY ? "The update wasn't installed" : "Couldn't check for updates");
        snprintf(sub, sc, "%s.%s", u->err, u->err_retry == JOB_APPLY ? " The system you are using was not touched."
                 : u->err_retry == JOB_DOWNLOAD ? " Try again picks up where it stopped when it can." : "");
        break;
    case U_NOWIFI:
        snprintf(head, hc, "Wi-Fi is not connected");
        snprintf(sub, sc, "Checking and downloading need Wi-Fi. Without it, copy an update file to the updates folder "
                 "on the card (from a computer or the web companion) and open this screen again.");
        break;
    default:
        snprintf(head, hc, "PocketOS %s", sys_version());
        snprintf(sub, sc, "PocketOS has not looked for a newer version yet. %s", auto_line());
        break;
    }
}

/* The one note card: what blocks the next step, else how the last update ended. */
static int note_card(char *out, size_t cap, int *icon, int *warn) {
    const upd_t *u = &g_upd;
    int s = u->state;
    const char *why = (s == U_AVAILABLE || s == U_PAUSED) ? upd_guard(1) : (s == U_READY || s == U_LOCAL) ? upd_guard(0) : NULL;
    *warn = 1;
    if (u->later) return 0;
    if (why) {
        *icon = strstr(why, "Wi-Fi") ? ICON_WIFI : strstr(why, "space") ? ICON_SD : ICON_BATT;
        snprintf(out, cap, "%s.", why);
        return 1;
    }
    if (s != U_IDLE && s != U_UPTODATE && s != U_AVAILABLE && s != U_PAUSED && s != U_READY) return 0;
    if (!strcmp(u->last_result, "failed")) {
        *icon = ICON_INFO;
        snprintf(out, cap, "The update to %s didn't start, so PocketOS went back to %s automatically. Nothing was lost.",
                 u->last_ver, sys_version());
        return 1;
    }
    if (!strcmp(u->last_result, "ok") && (s == U_IDLE || s == U_UPTODATE) && u->last_from[0]) {
        *icon = ICON_RESTART;
        *warn = 0;
        snprintf(out, cap, "Updated from %s to %s. The system you had before stays in System \xE2\x80\xBA Previous system.",
                 u->last_from, u->last_ver);
        return 1;
    }
    return 0;
}

static int section(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, const char *title, const char *const *it, int n) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int np = pn_sub_px(), ip = pn_body_px(), lh = pn_line(ip);
    font_draw(f, r, title, x, y, np, FONT_SEMIBOLD, th->muted);
    y += np + 16;
    for (int i = 0; i < n; ++i) {
        draw_disc(r, x + 6, y + ip * 6 / 10, 6, th->text);
        y = font_draw_wrapped(f, r, it[i], x + 24, y, w - 24, ip, lh, FONT_MEDIUM, th->text) + 8;
    }
    return y + 12;
}

/* Scrolling card: "before you install" (ready / on the card) and "what's new". */
static void scroll_card(app_ctx_t *ctx, SDL_Renderer *r, int y, int h, int before) {
    const theme_t *th = app_theme(ctx);
    upd_t *u = &g_upd;
    const char *notes[UPD_NOTES];
    for (int i = 0; i < u->nnotes; ++i) notes[i] = u->notes[i];
    draw_rrect(r, CX, y, CW, h, ui_console() ? ui_m()->row_r : KB_R_ROW, th->surface);
    SDL_Rect clip = {CX, y + 16, CW, h - 32}, old;
    int had = SDL_RenderIsClipEnabled(r);
    SDL_RenderGetClipRect(r, &old);
    SDL_RenderSetClipRect(r, &clip);
    int top = y + 22, cy = top - u->scroll, tw = CW - 24 - 44;
    if (before) cy = section(ctx, r, CX + 24, cy, tw, "Before you install", BEFORE, 4);
    if (u->nnotes > 0) cy = section(ctx, r, CX + 24, cy, tw, "What's new", notes, u->nnotes);
    SDL_RenderSetClipRect(r, had ? &old : NULL);
    int content = cy + u->scroll - top - 12, view = h - 44;
    u->scroll_max = content > view ? content - view : 0;
    if (u->scroll > u->scroll_max) u->scroll = u->scroll_max;
    if (u->scroll_max > 0) {   /* position: a thin track inside the card's right edge */
        int th_h = (h - 32) * view / content, ty = y + 16 + (h - 32 - th_h) * u->scroll / u->scroll_max;
        draw_rrect(r, CX + CW - 18, y + 16, 6, h - 32, 3, th->track);
        draw_rrect(r, CX + CW - 18, ty, 6, th_h, 3, th->muted);
    }
}

static Uint32 g_drawn;
int upd_visible(void) { return g_upd.open && g_drawn && SDL_GetTicks() - g_drawn < 2500u; }

void upd_render(app_ctx_t *ctx, SDL_Renderer *r) {
    g_drawn = SDL_GetTicks();
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    upd_t *u = &g_upd;
    char note[64], head[96], sub[320], card[240];
    job_state_t j;
    upd_job(&j);
    snprintf(note, sizeof(note), "Installed %s", sys_version());
    ctrl_panel(ctx, r, "Updates", note);
    words(&j, head, sizeof(head), sub, sizeof(sub));
    int con = ui_console(), y = PNL_Y + (con ? 124 : 108), tp = con ? pn_title_px() : 28, bp = pn_body_px();
    int lh = con ? pn_line(bp) : 26, s = u->state;
    font_draw_ellipsis(f, r, head, CX, kb_ty(y, tp), CW, tp, FONT_SEMIBOLD, th->text);
    y += con ? tp + 12 : 40;
    if (sub[0]) y = font_draw_wrapped(f, r, sub, CX, y, CW, bp, lh, FONT_MEDIUM,
                                       s == U_ERROR || s == U_INSTALLING ? th->danger_ink : th->muted);
    y += con ? 18 : 22;
    int icon = ICON_INFO, warn = 0;
    if (note_card(card, sizeof(card), &icon, &warn)) {
        int tw = CW - 76 - 20, tile = con ? 48 : 40;
        int lines = (font_draw_wrapped(f, NULL, card, 0, 0, tw, bp, lh, FONT_MEDIUM, th->text)) / lh;
        int ch = (lines < 2 ? 2 : lines) * lh + 28;
        draw_rrect(r, CX, y, CW, ch, con ? ui_m()->row_r : KB_R_ROW, th->surface);
        draw_rrect(r, CX + 16, y + (ch - tile) / 2, tile, tile, 12, th->surface_2);
        sprite_icon(r, icon, con ? 30 : 24, CX + 16 + tile / 2, y + ch / 2, warn ? th->danger_ink : th->text);
        font_draw_wrapped(f, r, card, CX + 76, y + (ch - lines * lh) / 2 + 2, tw, bp, lh, FONT_MEDIUM, th->text);
        y += ch + (con ? 14 : 16);
    }
    int bottom = KEY_Y - (u->msg[0] ? (con ? 62 : 52) : (con ? 34 : 24));
    if (s == U_DOWNLOADING) {
        sys_progress(ctx, r, CX, y + 16, CW, j.done, j.total > 0 ? j.total : u->size, 1);
    } else if (s == U_INSTALLING) {
        const char *what;
        double fr = install_frac(&j, &what);
        int ly = y + (con ? 60 : 56);
        char pc[16];
        kb_progress(r, th, CX, y + 16, CW, fr);
        font_draw(f, r, what, CX, kb_ty(ly, bp), bp, FONT_MEDIUM, th->muted);
        snprintf(pc, sizeof(pc), "%d %%", (int)(fr * 100.0));
        font_draw_tnum_right(f, r, pc, CX + CW, kb_ty(ly, bp), bp, FONT_SEMIBOLD, th->text);
    } else {
        if (s == U_PAUSED && !u->later) {
            sys_progress(ctx, r, CX, y + 8, CW, u->partial, u->size, 1);
            y += con ? 84 : 76;
        }
        int before = s == U_READY || s == U_LOCAL;
        int show = before || ((s == U_AVAILABLE || s == U_PAUSED || s == U_FLASH) && u->nnotes > 0);
        if (u->later) show = 0;
        if (show && bottom - y >= 110) scroll_card(ctx, r, y, bottom - y, before);
        else u->scroll = u->scroll_max = 0;
    }
    if (s == U_DOWNLOADING || s == U_INSTALLING) u->scroll = u->scroll_max = 0;
    if (u->msg[0]) font_draw_ellipsis(f, r, u->msg, CX, kb_ty(KEY_Y - (con ? 30 : 28), bp), CW, bp, FONT_MEDIUM, th->danger_ink);
    const char *lbl[UPD_KEYS];
    int st[UPD_KEYS], ua[UPD_KEYS], n = upd_keys(lbl, st, ua);
    if (u->sel >= n) u->sel = n > 0 ? n - 1 : 0;
    sys_keys(ctx, r, CX, KEY_Y, lbl, st, n, u->sel);
}

const char *upd_hint(void) {
    const char *lbl[UPD_KEYS];
    int st[UPD_KEYS], ua[UPD_KEYS], n = upd_keys(lbl, st, ua), s = g_upd.state;
    if (s == U_INSTALLING) return "Installing \xC2\xB7 please wait";
    if (n == 0) return "[B] Back";
    if (s == U_DOWNLOADING) return "[A] Pause  [B] Back";
    if (g_upd.scroll_max > 0) return n > 1 ? "[Up/Down] Read  [Left/Right] Choose  [A] OK  [B] Back" : "[Up/Down] Read  [A] OK  [B] Back";
    return n > 1 ? "[Left/Right] Choose  [A] OK  [B] Back" : "[A] OK  [B] Back";
}

/* Value on the settings row. */
const char *upd_summary(void) {
    static char buf[48];
    const upd_t *u = &g_upd;
    job_state_t j;
    upd_job(&j);
    if (j.running && j.kind == JOB_DOWNLOAD && j.total > 0) snprintf(buf, sizeof(buf), "Downloading %d %%", (int)(j.done * 100 / j.total));
    else if (j.running && j.kind == JOB_DOWNLOAD) snprintf(buf, sizeof(buf), "Downloading\xE2\x80\xA6");
    else if (j.running && j.kind == JOB_APPLY) snprintf(buf, sizeof(buf), "Installing\xE2\x80\xA6");
    else if (j.running && j.kind == JOB_CHECK) snprintf(buf, sizeof(buf), "Checking\xE2\x80\xA6");
    else if (u->state == U_READY) snprintf(buf, sizeof(buf), "%.20s ready to install", u->latest);
    else if (u->state == U_LOCAL) snprintf(buf, sizeof(buf), "%.20s on the card", u->latest);
    else if (u->state == U_PAUSED) snprintf(buf, sizeof(buf), "%.20s paused", u->latest);
    else if (u->state == U_FLASH) snprintf(buf, sizeof(buf), "%.20s needs a full install", u->latest);
    else if (u->state == U_INSTALLED) snprintf(buf, sizeof(buf), "Restart to finish");
    else if (u->state == U_AVAILABLE) snprintf(buf, sizeof(buf), "%.20s %s", u->latest, strcmp(u->skipped, u->latest) ? "Available" : "Skipped");
    else if (u->state == U_UPTODATE) snprintf(buf, sizeof(buf), "Up to date");
    else snprintf(buf, sizeof(buf), "%s", sys_version());
    return buf;
}
