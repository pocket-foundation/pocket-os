/* SPDX-License-Identifier: AGPL-3.0-only */
/* Settings -> system -> reset (docs/system-maintenance.md §reset):
 *   reset settings          explains what goes and what stays, then needs A held
 *                           for 2 s on the red key (pocket-backup reset keeps a
 *                           copy in backups first), then restarts.
 * Settings -> system -> previous system (its own row, not repeated here): the
 * other A/B slot (pocket-update switch), explained, then restarts.
 * Erasing the whole card is not offered: the footer says how to do it from a
 * computer. Hold detection: core/hold.h (any release ends the hold). */
#define _POSIX_C_SOURCE 200809L
#include "domains/settings/settings_sys.h"
#include "domains/settings/settings_ctrl.h"
#include "core/ui.h"
#include "core/hold.h"
#include "core/kb.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HOLD_MS 2000u
enum { V_MENU = 0, V_RESET, V_PREV };

/* System slots are "a" and "b" inside, "A" and "B" on the screen. */
static char up(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

static int    g_view, g_ksel, g_direct;
static int    g_holding;
static Uint32 g_hold_t0;
static unsigned g_hold_rel;
static char   g_msg[160];

/* Running slot (/run/pocketos/slot) and next-boot slot (/boot/pocket-slot). */
static char read_slot(const char *env, const char *def_dir, const char *leaf) {
    const char *d = getenv(env);
    char p[512], s[8] = "";
    snprintf(p, sizeof(p), "%.480s/%s", (d && d[0]) ? d : def_dir, leaf);
    FILE *fp = fopen(p, "r");
    if (fp) { if (!fgets(s, sizeof(s), fp)) s[0] = '\0'; fclose(fp); }
    return s[0] == 'b' ? 'b' : 'a';
}
static char run_slot(void)  { return read_slot("POCKET_RUN", "/run/pocketos", "slot"); }
static char next_slot(void) { return read_slot("POCKET_BOOT", "/boot", "pocket-slot"); }

/* Does the other slot hold a system? 1 yes, 0 empty (a card that never took an
 * update), -1 cannot tell (desktop). Read once: only an install changes it, and
 * that ends in a restart. POCKET_UPDATE_FAKE=noprev shows the empty case. */
static int prev_exists(void) {
    static int known = -2;
    if (known != -2) return known;
    const char *fk = getenv("POCKET_UPDATE_FAKE"), *run = getenv("POCKET_RUN");
    char other = run_slot() == 'a' ? 'b' : 'a', dev[160] = "", disk[96] = DEV_SD_DISK, p[512];
    const char *e = getenv(other == 'a' ? "POCKET_SLOT_A" : "POCKET_SLOT_B");
    unsigned char m[4] = {0}, x[2] = {0};
    if (fk && strstr(fk, "noprev")) return known = 0;
    snprintf(p, sizeof(p), "%.480s/disk", (run && run[0]) ? run : "/run/pocketos");
    FILE *fp = fopen(p, "r");
    if (fp) { if (fgets(disk, sizeof(disk), fp)) disk[strcspn(disk, "\r\n")] = '\0'; fclose(fp); }
    if (e && e[0]) snprintf(dev, sizeof(dev), "%.150s", e);
    else snprintf(dev, sizeof(dev), "%.100sp%d", disk, other == 'a' ? 5 : 6);
    if (!(fp = fopen(dev, "rb"))) return known = -1;
    int ok = fread(m, 1, 4, fp) == 4 && fseek(fp, 1080, SEEK_SET) == 0 && fread(x, 1, 2, fp) == 2;
    fclose(fp);
    if (!ok) return known = 0;
    return known = (x[0] == 0x53 && x[1] == 0xEF) || !memcmp(m, "hsqs", 4);   /* ext4 or squashfs */
}

const char *rst_slot_summary(void) {
    static char buf[24];
    char a = run_slot(), b = next_slot();
    if (a == b && prev_exists() == 0) return "None yet";
    if (a == b) snprintf(buf, sizeof(buf), "Slot %c", up(a));
    else snprintf(buf, sizeof(buf), "%c \xE2\x86\x92 %c next start", up(a), up(b));
    return buf;
}

/* PocketOS version in a slot, "" when unknown. The running slot: this system.
 * The other: <card>/updates/.slots (a=<ver> b=<ver>, pocket-update apply), else
 * updates/.last for a handheld updated before .slots existed. Read once: only an
 * install changes it, and that ends in a restart. */
static const char *slot_version(char slot) {
    static char ver[2][32];
    static int loaded;
    if (slot == run_slot()) return sys_version();
    if (!loaded) {
        char p[700], t[512] = "", res[12], k[2] = {0, 0};
        loaded = 1;
        snprintf(p, sizeof(p), "%.600s/updates/.slots", sys_data_root());
        FILE *fp = fopen(p, "r");
        if (fp) { size_t n = fread(t, 1, sizeof(t) - 1, fp); t[n] = '\0'; fclose(fp); }
        for (int i = 0; i < 2; ++i) { k[0] = (char)('a' + i); sys_kv(t, k, ver[i], sizeof(ver[i])); }
        snprintf(p, sizeof(p), "%.600s/updates/.last", sys_data_root());
        t[0] = '\0';
        if ((fp = fopen(p, "r"))) { size_t n = fread(t, 1, sizeof(t) - 1, fp); t[n] = '\0'; fclose(fp); }
        int o = run_slot() == 'a' ? 1 : 0;   /* the other slot */
        if (!ver[o][0] && t[0])   /* ok: we came from "from"; failed: "version" did not start, it sits there */
            sys_kv(t, !strcmp(sys_kv(t, "result", res, sizeof(res)), "ok") ? "from" : "version", ver[o], sizeof(ver[o]));
    }
    return ver[slot == 'b'];
}

/* The "previous system" row: "1.4.0", "1.5.0 next start" after a switch or an
 * install, "none yet"; the slot letter only when the version is unknown. */
const char *rst_prev_summary(void) {
    static char buf[48];
    char a = run_slot(), b = next_slot(), o = a == 'a' ? 'b' : 'a';
    if (a == b && prev_exists() == 0) return "None yet";
    const char *v = slot_version(a == b ? o : b);
    if (a == b && v[0]) snprintf(buf, sizeof(buf), "%.30s", v);
    else if (a == b) snprintf(buf, sizeof(buf), "Slot %c", up(o));
    else if (v[0]) snprintf(buf, sizeof(buf), "%.30s next start", v);
    else snprintf(buf, sizeof(buf), "Slot %c next start", up(b));
    return buf;
}

void rst_open(int page) {
    g_direct = page == 1;
    g_view = g_direct ? V_PREV : V_MENU;
    g_ksel = g_holding = 0;
    g_msg[0] = '\0';
}

static int busy(void) {
    job_state_t j;
    job_get(&j);
    return j.running && (j.kind == JOB_RESET || j.kind == JOB_SWITCH);
}

static void start(int kind) {
    const char *b = sys_helper(kind == JOB_RESET ? "pocket-backup" : "pocket-update");
    const char *argv[] = {b, kind == JOB_RESET ? "reset" : "switch", NULL};
    g_msg[0] = '\0';
    if (!b) snprintf(g_msg, sizeof(g_msg), "This needs the handheld's system tools");
    else if (job_start(kind, argv) != 0)
        snprintf(g_msg, sizeof(g_msg), job_busy() ? "Another task is still running" : "Not available here");
}

void rst_tick(app_ctx_t *ctx) {
    if (g_holding) {
        if (hold_releases() != g_hold_rel) { g_holding = 0; snprintf(g_msg, sizeof(g_msg), "%s", ui_ab("Keep holding A for 2 seconds")); }
        else if (SDL_GetTicks() - g_hold_t0 >= HOLD_MS) { g_holding = 0; start(JOB_RESET); }
    }
    job_state_t j;
    job_get(&j);
    if (!j.finished || (j.kind != JOB_RESET && j.kind != JOB_SWITCH)) return;
    job_clear();
    if (j.exit_code == 0) {
        if (j.kind == JOB_RESET) prefs_let_go(1);
        shell_restart(ctx);
        return;
    }
    snprintf(g_msg, sizeof(g_msg), "%s", j.error[0] ? j.error : "That did not work: nothing was changed");
    shell_toast(ctx, j.kind == JOB_RESET ? "Reset failed" : "Switching failed", 1);
}

int rst_animating(void) { return g_holding; }

int rst_on_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    if (busy()) return 1;
    if (g_view == V_MENU) {
        if (act == ACT_BACK) return 0;
        if (act == ACT_CONFIRM) { g_view = V_RESET; g_ksel = 0; g_msg[0] = '\0'; }
        return 1;
    }
    if (act == ACT_BACK) {
        g_holding = 0;
        if (g_direct) return 0;
        g_view = V_MENU;
        g_msg[0] = '\0';
        return 1;
    }
    if (act == ACT_LEFT && g_ksel > 0) { --g_ksel; g_holding = 0; }
    else if (act == ACT_RIGHT && g_ksel < 1 && !(g_view == V_PREV && prev_exists() == 0)) ++g_ksel;
    else if (act == ACT_CONFIRM) {
        if (g_ksel == 0) { if (g_direct) return 0; g_view = V_MENU; g_msg[0] = '\0'; return 1; }
        if (g_view == V_PREV && prev_exists() == 0) return 1;   /* nothing to switch to */
        if (g_view == V_PREV) start(JOB_SWITCH);
        else if (!g_holding) {   /* the press starts the hold; letting go ends it */
            g_holding = 1;
            g_hold_t0 = SDL_GetTicks();
            g_hold_rel = hold_releases();
            g_msg[0] = '\0';
        }
    }
    return 1;
}

static void lines(app_ctx_t *ctx, SDL_Renderer *r, int x, int *y, const char *head, const char *const *items, int n) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), bp = pn_body_px();
    font_draw(f, r, head, x, kb_ty(*y, bp), bp, FONT_SEMIBOLD, th->text);
    *y += con ? bp + 14 : 32;
    for (int i = 0; i < n; ++i, *y += con ? bp + 10 : 28) {
        draw_disc(r, x + 6, *y + 1, con ? 8 : 6, th->muted);
        font_draw(f, r, items[i], x + (con ? 28 : 24), kb_ty(*y, bp), bp, FONT_MEDIUM, th->muted);
    }
    *y += 14;
}

void rst_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    int con = ui_console(), x = PNL_X + 32, w = PNL_W - 64, ky = PNL_Y + PNL_H - 32 - pn_key_h();
    int bp = pn_body_px(), tp = pn_big_px(), lh = con ? pn_line(bp) : 26;
    char line[200];
    if (busy()) {
        ctrl_panel(ctx, r, g_view == V_PREV ? "Go back to the version before" : "Reset settings", NULL);
        font_draw(f, r, g_view == V_PREV ? "Switching\xE2\x80\xA6" : "Resetting settings\xE2\x80\xA6", x, kb_ty(PNL_Y + (con ? 140 : 120), tp), tp,
                  FONT_SEMIBOLD, th->text);
        font_draw(f, r, "The handheld will restart automatically in a moment.", x, kb_ty(PNL_Y + (con ? 186 : 160), bp), bp, FONT_MEDIUM, th->muted);
        return;
    }
    if (g_view == V_MENU) {
        ctrl_panel(ctx, r, "Reset settings", NULL);
        ctrl_row_t r0 = {"Reset settings", "Back to factory settings \xC2\xB7 keeps games and saves", NULL, 2, 0, 1};
        ctrl_row(ctx, r, 0, &r0, 1);
        kb_section_label(r, f, th, x, PNL_LIST_Y + PNL_PITCH + (con ? 14 : 24), w, "Erase everything", NULL);
        font_draw_wrapped(f, r, "PocketOS never erases the whole card. To start completely fresh, put the card in a "
                          "computer, copy what you want to keep, then delete the folders you no longer want: roms, saves, "
                          "states, musics, videos, books, photos, screenshots and .pocketos (settings). PocketOS makes "
                          "new empty folders on the next start.",
                          x, PNL_LIST_Y + PNL_PITCH + 56, w, bp, lh, FONT_MEDIUM, th->muted);
        return;
    }
    int y = PNL_Y + (con ? 100 : 108);
    static const int st[2] = {KEY_ESC, KEY_DNG};
    if (g_view == V_RESET) {
        ctrl_panel(ctx, r, "Reset settings", NULL);
        static const char *const gone[] = {"Settings, theme and sounds", "Button mapping, stick calibration and shortcuts",
                                           "Time zone, Wi-Fi networks, paired browsers, SSH and USB debugging", "The welcome guide runs again"};
        static const char *const kept[] = {"Games, saves and save states", "Music, playlists, videos and photos",
                                           "Books and reading progress, screenshots and backups"};
        lines(ctx, r, x, &y, "These go back to how they were out of the box", gone, 4);
        lines(ctx, r, x, &y, "These stay as they are", kept, 3);
        font_draw(f, r, "A copy of your settings goes into backups first, without Wi-Fi and passwords.", x, kb_ty(y, bp), bp, FONT_MEDIUM, th->muted);
        const char *const lbl[2] = {"Cancel", ui_ab("Hold A to reset")};
        sys_keys(ctx, r, x, ky, lbl, st, 2, g_ksel);
        if (g_holding) {
            double fr = (double)(SDL_GetTicks() - g_hold_t0) / HOLD_MS;
            kb_progress(r, th, x + 480, ky + pn_key_h() / 2 - 5, w - 480, fr > 1.0 ? 1.0 : fr);
        } else if (g_msg[0]) {
            font_draw_ellipsis(f, r, g_msg, x + 480, kb_ty(ky + pn_key_h() / 2, bp), w - 480, bp, FONT_MEDIUM, th->danger_ink);
        }
        return;
    }
    ctrl_panel(ctx, r, "Go back to the version before", NULL);
    char a = run_slot(), b = next_slot(), other = a == 'a' ? 'b' : 'a';
    if (prev_exists() == 0) {   /* a card that never took an update: say so instead of offering a dead end */
        static const char *const one[1] = {"Close"};
        static const int st1[1] = {KEY_ESC};
        if (con) y += 30;
        font_draw(f, r, "There is no previous system yet", x, kb_ty(y + 6, tp), tp, FONT_SEMIBOLD, th->text);
        font_draw_wrapped(f, r, "PocketOS keeps the system you had before an update in a second slot, so you can go back "
                          "if something stops working. This handheld has not installed an update yet, so there is "
                          "nothing to go back to.", x, y + (con ? tp + 20 : 44), w, bp, lh, FONT_MEDIUM, th->muted);
        sys_keys(ctx, r, x, ky, one, st1, 1, 0);
        return;
    }
    y = font_draw_wrapped(f, r, "PocketOS keeps the system you had before the last update in a second slot. Switching "
                          "restarts the handheld into it. Games, saves and settings are not touched.\n"
                          "Use it when something stopped working after an update. You can switch back the same way.",
                          x, y - 18, w, con ? bp : 20, con ? lh : 30, FONT_MEDIUM, th->text);
    snprintf(line, sizeof(line), "Running now: PocketOS %s \xC2\xB7 slot %c", sys_version(), up(a));
    font_draw(f, r, line, x, kb_ty(y + (con ? bp + 12 : 30), bp), bp, FONT_MEDIUM, th->muted);
    const char *pv = slot_version(a != b ? b : other);
    if (a != b) snprintf(line, sizeof(line), "Next start: %s%.30s%sslot %c (already chosen). Switching picks slot %c again.",
                         pv[0] ? "PocketOS " : "", pv, pv[0] ? " \xC2\xB7 " : "", up(b), up(a));
    else if (pv[0]) snprintf(line, sizeof(line), "Previous system: PocketOS %.30s \xC2\xB7 slot %c", pv, up(other));
    else snprintf(line, sizeof(line), "Previous system: slot %c", up(other));
    font_draw(f, r, line, x, kb_ty(y + (con ? 2 * bp + 24 : 60), bp), bp, FONT_MEDIUM, th->muted);
    static const char *const lbl[2] = {"Cancel", "Switch and restart"};
    static const int st2[2] = {KEY_ESC, KEY_PRI};
    sys_keys(ctx, r, x, ky, lbl, st2, 2, g_ksel);
    if (g_msg[0]) font_draw_ellipsis(f, r, g_msg, x, kb_ty(ky - (con ? 30 : 28), bp), w, bp, FONT_MEDIUM, th->danger_ink);
}

const char *rst_hint(void) {
    if (busy()) return "Please wait";
    if (g_view == V_MENU) return "[A] Open  [B] Back";
    if (g_view == V_RESET && g_ksel == 1) return "[A] Hold 2 s to reset  [Left] Cancel  [B] Back";
    if (g_view == V_PREV && prev_exists() == 0) return "[A] Close  [B] Back";
    return "[Left/Right] Choose  [A] OK  [B] Cancel";
}
