/* SPDX-License-Identifier: AGPL-3.0-only */
/* The first start in the new look: six steps along the top, and each step a page of tiles. State and keys: settings_setup.c. */
#include "domains/settings/settings_setup.h"
#include "domains/settings/settings_net.h"
#include "core/clock.h"
#include "core/dkit.h"
#include "core/kb.h"
#include "core/prefs.h"
#include "core/ui.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define PAGE (SDL_Rect){6, 70, 1012, 628}

/* Where we are: the step is chosen, those behind us have full ink. */
static void steps(const dk_t *k, int at) {
    static const char *const name[ST_COUNT] = {"Welcome", "Look", "Wi-Fi", "Time", "Buttons", "Done"};
    const theme_t *th = k->th;
    for (int i = 0; i < ST_COUNT; ++i) {
        int x = 6 + i * 1016 / ST_COUNT, px = ui_px(20);
        draw_rrect(k->r, x, 6, 164, 52, 16, i == at ? th->inv_fill : th->surface);
        font_draw_center(k->f, k->r, name[i], x + 82, kb_ty(32, px), px, FONT_SEMIBOLD, i == at ? th->inv_fg : i > at ? th->muted : th->text);
    }
}

static void hello(const dk_t *k) {
    static const char *const pic[5] = {"pad", "note", "tv", "hill", "book"};
    const theme_t *th = k->th;
    dk_tile(k, PAGE);
    dots_text(k->r, "Hello", 60, 140, 17, th->text, DOTS_LEFT);
    dk_text(k, "This is PocketOS: games, music, films, photos and books on one handheld.", 64, 340, 860, 32, 3, FONT_SEMIBOLD, th->text);
    dk_text(k, "Four short steps, then you are in. In English for now, more languages later.", 64, 500, 880, 22, 2, FONT_MEDIUM, th->muted);
    for (int i = 0; i < 5; ++i) dots_pic(k->r, pic[i], 96 + i * 96, 636, 4.4f, i ? th->muted : th->text, DOTS_CENTER);
}

static void wifi(const dk_t *k, const setup_state_t *s) {
    static const char *const word[4] = {"Off", "Weak", "Good", "Strong"};
    const theme_t *th = k->th;
    int ok = setup_wifi_ok(), lv = settings_net_bar_level(), on = ok && lv >= 1, h = ui_px(78);
    int y = 84 + dk_title(k, on ? "You are on Wi-Fi" : "Choose your Wi-Fi", 28, 84, 600, 40, 28, 2, th->text) + 12;
    y += dk_text(k, "Wi-Fi sets the clock automatically and lets you check for updates.", 28, y, 596, 21, 3, FONT_MEDIUM, th->muted) + 22;
    if (ok) {
        dk_row(k, (SDL_Rect){12, y, 616, h}, &(dk_row_t){.label = on ? "Change network" : "Connect to Wi-Fi", .sub = settings_net_wifi_summary(), .pic = "wifi", .go = 1}, s->sel == 0, 0);
        y += h + 4;
    }
    dk_row(k, (SDL_Rect){12, y, 616, h}, &(dk_row_t){.label = on || !ok ? "Next" : "Skip for now", .sub = on ? "The time" : "You can do this later in Settings", .pic = "play", .go = 1}, !ok || s->sel == 1, 1);
    dk_tile(k, (SDL_Rect){646, 70, 372, 628});
    if (lv > 3) lv = 3;
    dots_pic(k->r, "wifi", 832, 290, 21, on ? th->text : th->track, DOTS_CENTER);
    const char *w = !ok ? "None" : on ? word[lv] : word[0];
    if (ok && !on && lv == 0) w = "Not yet";
    dots_text(k->r, w, 832, 470, 5, th->text, DOTS_CENTER);
    if (!ok || strcmp(settings_net_wifi_summary(), w)) dk_text(k, ok ? settings_net_wifi_summary() : "Wi-Fi is not available right now", 676, 566, 312, 20, 3, FONT_MEDIUM, th->muted);
}

static void when(const dk_t *k, const setup_state_t *s) {
    const theme_t *th = k->th;
    const sys_prefs_t *p = prefs_get();
    int ok = clock_valid();
    char day[48] = "Not set", hm[16] = "--:--", big[16];
    if (ok) {
        struct tm t;
        clock_local(&t);
        strftime(day, sizeof(day), "%A %d %B %Y", &t);
        char *z = strstr(day, " 0");
        if (z) memmove(z + 1, z + 2, strlen(z + 2) + 1);
        clock_hm(hm, sizeof(hm), p->time_24h);
    }
    snprintf(big, sizeof(big), "%s", hm);
    char *half = strchr(big, ' ');
    if (half) *half = '\0';
    dk_tile(k, (SDL_Rect){6, 70, 1012, 250});
    dots_text(k->r, big, 36, 106, 19, th->text, DOTS_LEFT);
    int x = 36 + dots_text_w(big, 19) + 24;
    if (half) { dots_text(k->r, half + 1, x, 106 + 9 * 13, 6, th->text, DOTS_LEFT); x += dots_text_w("pm", 6) + 20; }
    if (x < 560) x = 560;
    int y = 104 + dk_text(k, ok ? day : "The clock isn't set yet", x, 104, 1000 - x, 27, 3, FONT_SEMIBOLD, th->text) + 10;
    dk_text(k, !ok ? "Set the date and time, or connect to Wi-Fi and it sets itself automatically." : clock_source() == CLOCK_SRC_NTP ? "Set automatically over Wi-Fi. Is the time zone right?" : "Check the date, the time and your time zone.",
            x, y, 1000 - x, 20, 4, FONT_MEDIUM, th->muted);
    char zone[96];
    const char *zn = clock_tz_name(p->time_zone), *zo = clock_tz_offset(p->time_zone);
    snprintf(zone, sizeof(zone), strcmp(zn, zo) ? "%s, %s" : "%s", zn, zo);
    const dk_row_t row[SU_TIME_ROWS + 1] = {{.label = "Time zone", .value = zone, .go = 1}, {.label = "Date", .value = day, .go = 1}, {.label = "Time", .value = ok ? hm : "Not set", .go = 1},
                                            {.label = "24-hour clock", .value = p->time_24h ? "On" : "Off"}, {.label = "That's right, next", .go = 1}};
    for (int i = 0; i <= SU_TIME_ROWS; ++i) dk_row(k, (SDL_Rect){12, 334 + i * 73, 1000, 69}, &row[i], s->sel == i, i == SU_TIME_ROWS);
}

/* The four buttons as they lie on the handheld; the one that confirms is filled. */
static void pad(const dk_t *k, int cx, int cy, int i, int foc) {
    static const int dx[4] = {0, -1, 1, 0}, dy[4] = {-1, 0, 0, 1};
    const theme_t *th = k->th;
    for (int j = 0; j < 4; ++j) {
        int x = cx + dx[j] * 78, y = cy + dy[j] * 78, yes = j == (i ? 3 : 2);
        draw_disc(k->r, x, y, yes ? 84 : 66, yes ? (foc ? th->inv_fg : th->inv_fill) : foc ? DOTS_FOC_OFF : th->surface_2);
        if (yes) dots_text(k->r, i ? "B" : "A", x, y - 18, 4, foc ? th->inv_fill : th->inv_fg, DOTS_CENTER);
    }
}

static void buttons(const dk_t *k, const setup_state_t *s) {
    static const char *const name[2] = {"Right button", "Lower button"}, *const what[2] = {"A confirms, B goes back", "B confirms, A goes back"};
    const theme_t *th = k->th;
    int y = 78 + dk_title(k, "Which one means yes?", 28, 78, 960, 42, 30, 1, th->text) + 8;
    dk_text(k, "Pick the button that confirms in PocketOS. Games keep their own buttons.", 28, y, 968, 21, 2, FONT_MEDIUM, th->muted);
    for (int i = 0; i < 2; ++i) {
        int x = 6 + i * 512, foc = i == s->sel, tp = ui_px(30), sp = ui_px(21);
        dk_tile(k, (SDL_Rect){x, 206, 500, 492});
        if (kb_row_focused(foc)) draw_rrect(k->r, x, 206, 500, 492, DK_R, th->inv_fill);
        pad(k, x + 250, 354, i, kb_row_focused(foc));
        font_draw_center(k->f, k->r, name[i], x + 250, kb_ty(538, tp), tp, FONT_SEMIBOLD, kb_row_fg(th, foc));
        font_draw_center(k->f, k->r, what[i], x + 250, kb_ty(590, sp), sp, FONT_MEDIUM, kb_row_muted(th, foc));
    }
}

static void look(app_ctx_t *ctx, const dk_t *k, const setup_state_t *s) {
    int y = 78 + dk_title(k, "Which look do you like?", 28, 78, 960, 42, 30, 1, k->th->text) + 8;
    y += dk_text(k, "You can change it at any time in Settings, Look.", 28, y, 968, 21, 2, FONT_MEDIUM, k->th->muted) + 18;
    setup_look_draw(ctx, k->r, s, y, 698, 6);
}

static void ready(const dk_t *k, const setup_state_t *s) {
    const theme_t *th = k->th;
    char line[160];
    dk_tile(k, PAGE);
    dots_text(k->r, "Ready", 60, 120, 17, th->text, DOTS_LEFT);
    snprintf(line, sizeof(line), "The D-pad chooses, %s opens, %s goes back. That is all you need to know.", s->swap ? "B" : "A", s->swap ? "A" : "B");
    dk_text(k, line, 64, 344, 880, 32, 3, FONT_SEMIBOLD, th->text);
    dk_text(k, "Menu opens the Control Center, Start opens Settings, L3 searches", 64, 486, 880, 22, 2, FONT_MEDIUM, th->muted);
    dk_fact(k, 64, 600, 260, "Wi-Fi", setup_wifi_ok() ? settings_net_wifi_summary() : "Not available");
    dk_fact(k, 384, 600, 260, "Time zone", clock_tz_name(prefs_get()->time_zone));
    dk_fact(k, 704, 600, 260, "Buttons", s->swap ? "B confirms" : "A confirms");
}

void setup_draw_dots(app_ctx_t *ctx, SDL_Renderer *r, const setup_state_t *s) {
    dk_t k = {r, app_font(ctx), app_theme(ctx)};
    draw_rect(r, 0, 0, SCREEN_W, DK_BOT, k.th->bg);
    steps(&k, s->step);
    switch (s->step) {
    case ST_WELCOME:  hello(&k); break;
    case ST_LOOK:     look(ctx, &k, s); break;
    case ST_WIFI:     wifi(&k, s); break;
    case ST_TIME:     when(&k, s); break;
    case ST_CONTROLS: buttons(&k, s); break;
    default:          ready(&k, s); break;
    }
}
