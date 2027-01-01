/* SPDX-License-Identifier: AGPL-3.0-only */
/* The one page Ports shows instead of its wall (games_ports.h): PortMaster is not there yet, is on its way, or could
 * not be fetched, and then why, in words, with what to do about it (docs/portmaster-mock.html). */
#include "domains/games/games_ports.h"
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_pm_install.h"
#include "domains/games/games_sysart.h"
#include "core/dev_mode.h"
#include "core/draw.h"
#include "core/kb.h"
#include "core/launcher.h"
#include "core/sys_hw.h"
#include "core/ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>

#define ZIP_BYTES 24642993LL   /* until the installer says the size */
#define ROOM_MB   100          /* the zip and what comes out of it, with room for the card's large blocks */
#define ICON_BOX  128          /* the picture stands in the middle of this */
#define ICON      88
#define TEXT_W    720
#define BAR_W     560
#define BAR_H     16

#define OR_COPY " Or copy PortMaster.zip to the updates folder on the card."

typedef struct { const char *title, *body, *key; } page_t;

/* ---- why it failed ---- */

static int wifi_up(void) {
    const char *fake = dev_snapshot_active() ? getenv("POCKET_NET_FAKE") : NULL;
    if (dev_snapshot_active()) return fake && !strcmp(fake, "connected");
    return sys_hw_wifi_state() == 1;
}

/* Asked at most every 2 s: the page is drawn again and again. */
static int card_full(void) {
    static Uint32 at;
    static int full;
    const char *fake = dev_snapshot_active() ? getenv("POCKETOS_SNAPSHOT_FREE_MB") : NULL;
    if (fake) return atoi(fake) < ROOM_MB;
    Uint32 now = SDL_GetTicks();
    if (at && now - at < 2000) return full;
    at = now ? now : 1;
    struct statvfs v;
    full = statvfs(games_ports_dir(), &v) == 0 && (unsigned long long)v.f_bavail * v.f_frsize < ROOM_MB * 1000000ull;
    return full;
}

static int says(const char *msg, const char *what) { return strstr(msg, what) != NULL; }

/* The installer's line (pocket-portmaster-install, fail()) as a page. */
static page_t why(const char *m) {
    static char other[240];
    int writing = says(m, "unpack failed") || says(m, "(curl 23)");
    if (writing && card_full()) return (page_t){"No room on the card", "PortMaster needs about 100 MB. Delete something on the card, then try again.", "Try again"};
    if (writing || says(m, "cannot create") || says(m, "cannot write") || says(m, "cannot replace") || says(m, "moving files"))
        return (page_t){"Can't write to the card", "Nothing was installed. Check that the card is in and not locked, then try again.", "Try again"};
    if (says(m, "checksum")) return (page_t){"Broken download", "The file did not arrive whole and was deleted. Try again." OR_COPY, "Try again"};
    if (says(m, "no network") || says(m, "download failed")) {
        if (!wifi_up()) return (page_t){"No Wi-Fi", "Connect in Settings and try again." OR_COPY, "Try again"};
        if (says(m, "no network")) return (page_t){"No internet", "The download can't be reached. Try again later." OR_COPY, "Try again"};
        return (page_t){"Download failed", "The connection broke off. Try again." OR_COPY, "Try again"};
    }
    if (says(m, "server error")) return (page_t){"Download failed", "The server has a problem. Try again later." OR_COPY, "Try again"};
    if (says(m, "interrupted")) return (page_t){"Download interrupted", "It did not finish. Try again." OR_COPY, "Try again"};
    char s[160];
    kb_sentence(s, sizeof(s), m[0] ? m : "the reason is not known");
    snprintf(other, sizeof(other), "%s. Try again.", s);
    return (page_t){"PortMaster was not installed", other, "Try again"};
}

/* ---- pieces ---- */

/* Centred lines, broken at spaces; y = the first line's top. Returns the y after them. */
static int centred(SDL_Renderer *r, font_ctx_t *f, const char *text, int cx, int y, int px, int lh, int st, SDL_Color c) {
    char line[256] = "";
    for (const char *p = text; *p;) {
        size_t n = strcspn(p, " "), l = strlen(line);
        if (l + n + 2 >= sizeof(line)) break;
        snprintf(line + l, sizeof(line) - l, "%s%.*s", l ? " " : "", (int)n, p);
        if (l && font_measure(f, line, px, st) > TEXT_W) {   /* one word too many: it starts the next line */
            line[l] = '\0';
            font_draw_center(f, r, line, cx, kb_ty(y + lh / 2, px), px, st, c);
            y += lh;
            line[0] = '\0';
            continue;
        }
        p += n;
        while (*p == ' ') ++p;
    }
    if (line[0]) { font_draw_center(f, r, line, cx, kb_ty(y + lh / 2, px), px, st, c); y += lh; }
    return y;
}

static void key(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const char *label, int cx, int y) {
    int px = ui_px(24), h = ui_px(72), w = font_measure(f, label, px, FONT_BOLD) + 64, foc = !kb_focus_suppressed();
    if (w < 200) w = 200;
    draw_rrect(r, cx - w / 2, y, w, h, 22, foc ? th->inv_fill : th->surface);
    font_draw_center(f, r, label, cx, kb_ty(y + h / 2, px), px, FONT_BOLD, foc ? th->inv_fg : th->text);
}

static const char *phase_text(const pmi_status_t *st, char *out, size_t cap) {
    if (!strcmp(st->phase, "downloading")) {
        long long b = st->bytes > 0 ? st->bytes : 0, t = st->total > 0 ? st->total : ZIP_BYTES;
        snprintf(out, cap, "%lld.%lld of %lld.%lld MB", b / 1000000, b % 1000000 / 100000, t / 1000000, t % 1000000 / 100000);
        return out;
    }
    return !strcmp(st->phase, "verifying") ? "Checking the file" : !strcmp(st->phase, "extracting") ? "Unpacking"
         : !strcmp(st->phase, "installing") ? "Installing" : "Connecting";
}

/* ---- the page ---- */

/* The new look: how far it is as a hundred dots, the state as a word in dots. Fills the page. */
static void dots(const dk_t *k, const page_t *p, const pmi_status_t *st, int running) {
    const theme_t *th = k->th;
    const int x = 40, w = 566;
    char t[64];
    int down = !strcmp(st->phase, "downloading"), pct = !running ? (games_ports_failed() ? st->pct : 0) : down ? st->pct : !st->phase[0] || !strcmp(st->phase, "connecting") ? 0 : 100;
    gd_page(k);
    dk_tile(k, (SDL_Rect){6, 6, 628, 692});
    dk_tile(k, (SDL_Rect){646, 6, 372, 692});
    int y = 56 + dk_say(k, p->title, x - 2, 56, w, 6.4f, 4.6f, 2, th->text) + 30;
    const char *body = p->body ? p->body : games_ports_asks() ? "What is here so far will be deleted." : "Free games made for handhelds. You can leave this page, it goes on.";
    y += dk_text(k, body, x, y, w, 22, 5, FONT_SEMIBOLD, th->muted) + 20;
    if (running) {
        snprintf(t, sizeof(t), "%d%%", pct);
        dots_text(k->r, t, x - 2, 360, 13, th->text, DOTS_LEFT);
        dk_text(k, phase_text(st, t, sizeof(t)), x, 540, w, 22, 1, FONT_SEMIBOLD, th->muted);
    } else {
        if (!launcher_port_display_ready()) dk_text(k, "This build has no graphics driver for ports, so they can't start.", x, y, w, 20, 3, FONT_MEDIUM, th->muted);
        gd_choice(k, (SDL_Rect){24, 680 - ui_px(76), 592, ui_px(76)}, p->key, 1);
    }
    gd_dots(k, 660, 40, 10, 10, 0, 100, 34.4f, 0.72f, th->track);
    if (pct > 0) gd_dots(k, 660, 40, 10, 10, 0, pct, 34.4f, 0.76f, running ? th->text : th->muted);
    if (running && down && pct < 100) gd_dots(k, 660, 40, 10, 10, pct, pct + 1, 34.4f, 0.84f, DOTS_LIVE);
    dk_art(k, "parcel", 832, 546, 7.6f);
}

void games_ports_render_panel(app_ctx_t *ctx, SDL_Renderer *r, int x, int y, int w, int h) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const pmi_status_t *st = pm_install_status();
    int cx = x + w / 2, lh = ui_px(32), running = pm_install_running();
    y += h > 480 ? 52 : 8;
    if (!ui_dots()) games_sysart_draw(r, games_ports_con(), (SDL_Rect){cx - ICON / 2, y + (ICON_BOX - ICON) / 2, ICON, ICON});
    y += ICON_BOX + 24;
    page_t p = {"Get PortMaster", "Free games made for handhelds. 25 MB, needs Wi-Fi.", "Get PortMaster"};
    if (running) p = (page_t){games_ports_asks() ? "Stop the download?" : "Getting PortMaster", NULL, NULL};
    else if (games_ports_failed()) p = why(st->msg);
    else if (games_ports_pm_installed()) p = (page_t){"No ports yet", "Open PortMaster to get free games. Needs Wi-Fi.", "Open PortMaster"};
    static const char *said;
    if (p.title != said) fprintf(stderr, "[ports] page: %s\n", said = p.title);   /* the log, and scripts/test-ports.sh */
    if (ui_dots()) { dk_t k = {r, f, th}; dots(&k, &p, st, running); return; }
    y = centred(r, f, p.title, cx, y, ui_px(32), ui_px(40), FONT_BOLD, th->text);
    if (running) {
        char t[64];
        int down = !strcmp(st->phase, "downloading"), start = !st->phase[0] || !strcmp(st->phase, "connecting");
        int fw = down ? BAR_W * st->pct / 100 : start ? 0 : BAR_W;
        y += 22;
        draw_rrect(r, cx - BAR_W / 2, y, BAR_W, BAR_H, BAR_H / 2, th->track);
        if (fw > 0) draw_rrect(r, cx - BAR_W / 2, y, fw < BAR_H ? BAR_H : fw, BAR_H, BAR_H / 2, th->text);
        y = centred(r, f, phase_text(st, t, sizeof(t)), cx, y + BAR_H + 16, ui_px(22), lh, FONT_SEMIBOLD, th->text) + 8;
        centred(r, f, games_ports_asks() ? "What is here so far will be deleted" : "You can leave this page", cx, y, ui_px(22), lh, FONT_MEDIUM, th->muted);
        return;
    }
    y = centred(r, f, p.body, cx, y + 8, ui_px(24), lh, FONT_MEDIUM, th->muted) + 34;
    key(r, f, th, p.key, cx, y);
    if (!launcher_port_display_ready())
        centred(r, f, "This build has no graphics driver for ports, so they can't start.", cx, y + ui_px(72) + 14, ui_px(20), ui_px(28), FONT_MEDIUM, th->muted);
}
