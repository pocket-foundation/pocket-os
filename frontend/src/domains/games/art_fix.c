/* SPDX-License-Identifier: AGPL-3.0-only */
/* Fix one game (docs/ux/scraper.md §8, §9): use / search / rename / remove /
 * skip. Every change is a pocket-scraper command; the UI writes nothing. */
#define _POSIX_C_SOURCE 200809L
#include "domains/games/art_fix_priv.h"
#include "core/open_request.h"
#include "core/ui.h"
#include "core/sys_hw.h"
#include "domains/games/games_cover.h"
#include "core/launcher.h"
#include "core/osk.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

fix_t g_fx;

int fix_rows(int *ids) {
    int n = 0;
    if (!g_fx.g.has_list) {   /* opened before the status result landed: look again */
        const art_summary_t *s = art_job_summary();
        for (int i = 0; i < s->n; ++i) if (!strcmp(s->sys[i].folder, g_fx.g.folder) && s->sys[i].has_list) g_fx.g.has_list = 1;
    }
    if (g_fx.g.state == AST_CHECK) ids[n++] = R_USE;
    if (g_fx.g.has_list || art_job_fake()) ids[n++] = R_SEARCH;
    ids[n++] = R_NAME;
    ids[n++] = R_REGET;
    if (g_fx.g.state == AST_FOUND || g_fx.g.state == AST_MANUAL || g_fx.g.state == AST_CHECK) ids[n++] = R_REMOVE;
    ids[n++] = R_SKIP;
    return n;
}

const char *fix_row_text(int id) {
    switch (id) {
    case R_USE:    return "Use this cover";
    case R_SEARCH: return "Search for the right game";
    case R_NAME:   return "Change the name shown";
    case R_REGET:  return g_fx.g.image[0] ? "Get details again" : "Get cover and details";
    case R_REMOVE: return "Remove cover";
    default:       return "Don't look for this one";
    }
}

void art_fix_open(const art_game_t *g) {
    memset(&g_fx, 0, sizeof(g_fx));
    g_fx.g = *g;
    g_fx.open = 1;
    g_fx.pv_for = -1;
    int ids[R_ROWS], n = fix_rows(ids);
    for (int i = 0; i < n; ++i) if (ids[i] == (g->state == AST_CHECK ? R_USE : R_SEARCH)) { g_fx.sel = i; break; }
}

int  art_fix_is_open(void) { return g_fx.open; }
void art_fix_close(void) { osk_reset(); g_fx.open = 0; }

/* §9.1 cleaned title: tags dropped, `_` / `.` as spaces, ", The" to the front, no version words. */
void art_clean_title(const char *stem, char *out, size_t cap) {
    char t[192];
    size_t o = 0;
    int depth = 0;
    for (const char *p = stem; *p && o + 1 < sizeof(t); ++p) {
        if (*p == '(' || *p == '[') { ++depth; continue; }
        if ((*p == ')' || *p == ']') && depth) { --depth; continue; }
        if (!depth) t[o++] = (*p == '_') ? ' ' : *p;
    }
    t[o] = '\0';
    out[0] = '\0';
    size_t len = 0;
    for (char *w = strtok(t, " "); w && len + 1 < cap; w = strtok(NULL, " ")) {
        if ((w[0] == 'v' || w[0] == 'V') && w[1] >= '0' && w[1] <= '9') continue;
        if (!strcmp(w, "rev") || !strcmp(w, "Rev")) continue;
        for (char *c = w; *c; ++c) if (*c == '.' && (c[1] == '\0' || c[1] == ' ')) *c = ' ';
        len += (size_t)snprintf(out + len, cap - len, "%s%s", len ? " " : "", w);
    }
    if (len >= cap) len = cap - 1;   /* snprintf returns the untruncated length */
    while (len && out[len - 1] == ' ') out[--len] = '\0';
    char *the = strstr(out, ", The");
    if (the && (the[5] == '\0' || the[5] == ' ')) {
        char rest[192];
        snprintf(rest, sizeof(rest), "The %.*s%s", (int)(the - out), out, the + 5);
        size_t rl = strlen(rest);
        if (rl >= cap) rl = cap - 1;
        memcpy(out, rest, rl);
        out[rl] = '\0';
    }
}

const char *fix_no_result(const char **head) {
    switch (g_fx.rstate) {
    case RS_EMPTY: *head = "Nothing found"; return "Try fewer words, or the game's original name.";
    case RS_WAIT:  *head = "Not now"; return "The cover list is busy. Try again later.";
    case RS_CLOCK: *head = "Wrong date"; return "Set the date and time in Settings first.";
    default: *head = "No internet"; break;
    }
    return art_job_online() ? "Finding covers needs the internet. Wi-Fi is on, but the internet can't be reached. Try again later."
                            : "Finding covers needs the internet. Connect to Wi-Fi and try again.";
}

static void open_search_osk(const char *initial) {
    if (!art_job_online()) {   /* said before a name is typed, not after */
        if (initial != g_fx.query) snprintf(g_fx.query, sizeof(g_fx.query), "%s", initial);
        g_fx.ncand = 0;
        g_fx.rstate = RS_OFFLINE;
        g_fx.mode = FX_RESULTS;
        return;
    }
    char title[96], nm[48];
    art_sys_name(g_fx.g.folder, nm, sizeof(nm));
    snprintf(title, sizeof(title), "Search %s covers", nm);
    osk_cfg_t c = {.title = title, .placeholder = "The game's name", .submit = "Search", .maxlen = 60, .minlen = 1};
    osk_open_cfg(&c, initial, "", 0);
    g_fx.mode = FX_OSK_SEARCH;
}

void art_fix_search(const art_game_t *g) {
    char q[96];
    art_fix_open(g);
    g_fx.direct = 1;
    art_clean_title(g->stem, q, sizeof(q));
    open_search_osk(q);
}

static void run_search(void) {
    g_fx.ncand = g_fx.total = g_fx.rsel = g_fx.rtop = 0;
    g_fx.rstate = RS_LOADING;
    g_fx.pv_for = -1;
    g_fx.mode = FX_RESULTS;
    const char *a[] = {"search", "--system", g_fx.g.folder, "--query", g_fx.query, "--for", g_fx.g.rel, "--limit", "60", NULL};
    if (art_cmd_start(ART_CMD_SEARCH, 0, a) != 0) g_fx.rstate = RS_OFFLINE;
}

static void edit(app_ctx_t *ctx, int kind, const char *const *args) {
    if (art_cmd_start(ART_CMD_SET, 1, args) != 0) { shell_toast(ctx, "Covers are not part of this build", 1); return; }
    g_fx.wait_tag = ART_CMD_SET;
    g_fx.wait_kind = kind;
}

static void preview_request(void) {
    if (g_fx.rstate != RS_LIST || g_fx.rsel >= g_fx.ncand) return;
    const char *run = launcher_run_dir();
    char dir[400];
    snprintf(dir, sizeof(dir), "%s/scrape-preview", run ? run : "/tmp");
    mkdir(dir, 0755);
    snprintf(g_fx.pv_path, sizeof(g_fx.pv_path), "%s/pv%d", dir, g_fx.pv_seq++ % 24);
    games_cover_forget_file(g_fx.pv_path);   /* the file name is reused: drop its old picture */
    g_fx.pv_for = g_fx.rsel;
    g_fx.pv_state = 1;
    const char *a[] = {"preview", "--system", g_fx.g.folder, "--name", g_fx.cand[g_fx.rsel].name, "--out", g_fx.pv_path, NULL};
    if (art_cmd_start(ART_CMD_PREVIEW, 0, a) != 0) { g_fx.pv_state = 3; snprintf(g_fx.pv_note, sizeof(g_fx.pv_note), "Covers are not part of this build"); }
}

static int sheet_action(app_ctx_t *ctx, input_action_t act) {
    int ids[R_ROWS], n = fix_rows(ids);
    if (g_fx.sel >= n) g_fx.sel = n - 1;
    if (act == ACT_BACK) { art_fix_close(); return 0; }
    if (act == ACT_UP && g_fx.sel > 0) { --g_fx.sel; return 0; }
    if (act == ACT_DOWN && g_fx.sel < n - 1) { ++g_fx.sel; return 0; }
    if (act != ACT_CONFIRM) return 0;
    const art_game_t *g = &g_fx.g;
    switch (ids[g_fx.sel]) {
    case R_USE: {
        const char *a[] = {"set", "--system", g->folder, "--file", g->rel, "--accept", NULL};
        edit(ctx, R_USE, a);
        games_cover_forget_file(g->image);
        art_fix_close();
        return 1;
    }
    case R_SEARCH: {
        char q[96];
        art_clean_title(g->stem, q, sizeof(q));
        open_search_osk(q);
        return 0;
    }
    case R_NAME: {
        osk_cfg_t c = {.title = "Name shown for this game", .placeholder = "Empty: the automatic name", .submit = "Save", .maxlen = 80, .allow_empty = 1};
        osk_open_cfg(&c, g->title, "", 0);
        g_fx.mode = FX_OSK_NAME;
        return 0;
    }
    case R_REGET: {   /* its cover is kept; art only when it has none and "don't look" is off */
        char err[128], m[192];
        if (art_one_start(g->folder, g->rel, !g->image[0] && !(g->flags & ARF_SKIP), err, sizeof(err)) != 0) { shell_toast(ctx, err, 1); return 0; }
        snprintf(m, sizeof(m), "Looking up %.120s\xE2\x80\xA6", g->title);
        shell_toast(ctx, m, 0);
        art_fix_close();
        return 0;
    }
    case R_REMOVE: {
        const char *a[] = {"set", "--system", g->folder, "--file", g->rel, "--remove-art", NULL};
        edit(ctx, R_REMOVE, a);
        games_cover_forget_file(g->image);
        g_fx.g.state = AST_NEW;
        g_fx.g.flags |= ARF_SKIP;
        g_fx.g.image[0] = '\0';
        return 1;
    }
    case R_SKIP: {
        int on = !(g->flags & ARF_SKIP);
        const char *a[] = {"set", "--system", g->folder, "--file", g->rel, "--skip", on ? "on" : "off", NULL};
        edit(ctx, R_SKIP, a);
        g_fx.g.flags = on ? (g->flags | ARF_SKIP) : (g->flags & ~ARF_SKIP);
        return 1;
    }
    }
    return 0;
}

int art_fix_action(app_ctx_t *ctx, input_action_t act) {
    if (!g_fx.open) return 0;
    if (g_fx.mode == FX_OSK_SEARCH || g_fx.mode == FX_OSK_NAME) {
        osk_event_t ev = osk_action(act);
        if (ev == OSK_CANCEL) { g_fx.mode = g_fx.mode == FX_OSK_SEARCH && g_fx.ncand ? FX_RESULTS : FX_SHEET; osk_reset(); if (g_fx.direct && g_fx.mode == FX_SHEET) art_fix_close(); }
        if (ev != OSK_SUBMIT) return 0;
        if (g_fx.mode == FX_OSK_SEARCH) {
            snprintf(g_fx.query, sizeof(g_fx.query), "%s", osk_text());
            osk_reset();
            run_search();
            return 0;
        }
        char name[96];
        snprintf(name, sizeof(name), "%s", osk_text());
        osk_reset();
        g_fx.mode = FX_SHEET;
        const art_game_t *g = &g_fx.g;
        if (name[0]) {
            const char *a[] = {"set", "--system", g->folder, "--file", g->rel, "--title", name, NULL};
            edit(ctx, R_NAME, a);
            snprintf(g_fx.g.title, sizeof(g_fx.g.title), "%s", name);
        } else {
            const char *a[] = {"set", "--system", g->folder, "--file", g->rel, "--clear-title", NULL};
            edit(ctx, R_NAME + 10, a);
        }
        return 1;
    }
    if (g_fx.mode == FX_RESULTS) {
        if (act == ACT_BACK) { g_fx.mode = FX_SHEET; art_cmd_cancel(ART_CMD_SEARCH); if (g_fx.direct) art_fix_close(); return 0; }
        if (act == ACT_CTX) { open_search_osk(g_fx.query); return 0; }   /* X: search again */
        if (g_fx.rstate == RS_OFFLINE && act == ACT_CONFIRM) { open_request_set(DOMAIN_SETTINGS, "wifi", NULL); shell_push(ctx, DOMAIN_SETTINGS); return 0; }
        if (g_fx.rstate != RS_LIST) return 0;
        int was = g_fx.rsel;
        if (ui_list_nav(act, &g_fx.rsel, g_fx.ncand, 5)) { if (g_fx.rsel != was) g_fx.moved = SDL_GetTicks(); }
        else if (act == ACT_CONFIRM) {
            static char kinds[48];
            unsigned k = art_pref_kinds();
            snprintf(kinds, sizeof(kinds), "%s%s%s", (k & ART_K_COVER) ? "covers," : "", (k & ART_K_SNAP) ? "screenshots," : "", (k & ART_K_TITLE) ? "titlescreens," : "");
            const char *a[] = {"fetch", "--system", g_fx.g.folder, "--file", g_fx.g.rel, "--name", g_fx.cand[g_fx.rsel].name, "--kinds", kinds[0] ? kinds : "covers", NULL};
            if (art_cmd_start(ART_CMD_FETCH, 1, a) != 0) { shell_toast(ctx, "Covers are not part of this build", 1); return 0; }
            g_fx.wait_tag = ART_CMD_FETCH;
            g_fx.wait_kind = FX_RESULTS;
        }
        return 0;
    }
    return sheet_action(ctx, act);
}

static void parse_results(const char *out) {
    char buf[1024];
    const char *p = out;
    g_fx.ncand = 0;
    while (*p) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n >= sizeof(buf)) n = sizeof(buf) - 1;
        memcpy(buf, p, n);
        buf[n] = '\0';
        p = e ? e + 1 : p + n;
        char *f[8];
        int nf = art_split(buf, f, 8);
        if (!strcmp(f[0], "cand") && nf >= 6 && g_fx.ncand < FX_MAX_CAND) {
            cand_t *c = &g_fx.cand[g_fx.ncand++];
            snprintf(c->name, sizeof(c->name), "%s", f[2]);
            snprintf(c->regions, sizeof(c->regions), "%s", f[3]);
            snprintf(c->tags, sizeof(c->tags), "%s", f[4]);
            c->same = atoi(f[5]);
        } else if (!strcmp(f[0], "count") && nf >= 3) g_fx.total = atoi(f[2]);
    }
}

int art_fix_poll(app_ctx_t *ctx) {
    int code = 0, landed = 0;
    const char *out = NULL;
    size_t len = 0;
    if (art_cmd_take(ART_CMD_SEARCH, &code, &out, &len)) {
        if (code == 0) { parse_results(out); g_fx.rstate = g_fx.ncand ? RS_LIST : RS_EMPTY; g_fx.moved = SDL_GetTicks(); }
        else g_fx.rstate = code == 6 ? RS_WAIT : code == 4 ? RS_CLOCK : RS_OFFLINE;
    }
    if (art_cmd_take(ART_CMD_PREVIEW, &code, &out, &len)) {
        const char *pv = strstr(out, "preview\t");
        if (code == 0 && pv) {
            snprintf(g_fx.pv_path, sizeof(g_fx.pv_path), "%.*s", (int)strcspn(pv + 8, "\n"), pv + 8);
            g_fx.pv_path[strcspn(g_fx.pv_path, "\t")] = '\0';   /* "preview <path> <kind>" */
            games_cover_forget_file(g_fx.pv_path);
            g_fx.pv_state = 2;
        } else {
            /* Why there is no picture: the helper's `fatal <code> <keyword>` line. */
            const char *ft = strstr(out, "fatal\t");
            const char *why = ft ? strchr(ft + 6, '\t') : NULL;
            why = why ? why + 1 : "";
            const char *note = "Can't reach the cover server. Try again";
            if (!strncmp(why, "noart", 5) || code == 2) note = "No picture for this one";
            else if (!strncmp(why, "busy", 4) || code == 6) note = "The cover server is busy. Try again later";
            else if (!strncmp(why, "clock", 5) || code == 4) note = "Set the date and time first";
            else if (code == 8) note = "Busy getting covers. Try again in a moment";
            else if (code == 127) note = "Covers are not part of this build";
            else if (sys_hw_is_handheld() && sys_hw_wifi_state() != 1) note = "Connect to Wi-Fi to see the cover";
            snprintf(g_fx.pv_note, sizeof(g_fx.pv_note), "%s", note);
            g_fx.pv_state = 3;
        }
    }
    if (g_fx.open && g_fx.mode == FX_RESULTS && g_fx.rstate == RS_LIST && g_fx.pv_for != g_fx.rsel &&
        SDL_GetTicks() - g_fx.moved > 500u && !art_cmd_busy(ART_CMD_PREVIEW))
        preview_request();
    for (int tag = ART_CMD_SET; tag >= ART_CMD_FETCH; --tag) {
        if (!art_cmd_take(tag, &code, &out, &len)) continue;
        int mine = g_fx.wait_tag == tag;
        g_fx.wait_tag = 0;
        if (code != 0) { shell_toast(ctx, tag == ART_CMD_FETCH ? "Couldn't download. Try again" : "Couldn't save that. Try again", 1); art_data_reload(); continue; }
        landed = 1;
        games_cover_flush();
        if (!mine) continue;
        switch (g_fx.wait_kind) {
        case R_NAME:      shell_toast(ctx, "Name changed", 0); break;
        case R_NAME + 10: shell_toast(ctx, "Name reset", 0); break;
        case R_REMOVE:    shell_toast(ctx, "Cover removed", 0); break;
        case FX_RESULTS:  shell_toast(ctx, "Cover saved", 0); art_data_drop(g_fx.g.folder, g_fx.g.rel); art_fix_close(); break;
        default: break;
        }
    }
    if (landed) art_job_refresh_summary();
    return landed;
}

const char *art_fix_hint(void) {
    if (g_fx.mode == FX_OSK_SEARCH || g_fx.mode == FX_OSK_NAME) return osk_hint();
    if (g_fx.mode == FX_RESULTS) return g_fx.rstate == RS_LIST ? "[A] use this cover  [X] search again  [B] back" : g_fx.rstate == RS_OFFLINE ? "[A] Wi-Fi  [X] search again  [B] back" : "[X] search again  [B] back";
    return "[A] select  [B] close";
}

void art_fix_render(app_ctx_t *ctx, SDL_Renderer *r) {
    if (!g_fx.open) return;
    if (g_fx.mode == FX_OSK_SEARCH || g_fx.mode == FX_OSK_NAME) { osk_draw(ctx, r); return; }
    if (g_fx.mode == FX_RESULTS) fix_render_results(ctx, r);
    else fix_render_sheet(ctx, r);
}

const char *art_reason(int state, int flags) {
    switch (state) {
    case AST_FOUND:  return (flags & ARF_REGION) ? "Other region" : (flags & ARF_VERSION) ? "Other version" : "Same name";
    case AST_CHECK:  return "Name is similar";
    case AST_MISS:   return "Not found";
    case AST_MANUAL: return "Picked by you";
    case AST_OWN:    return "Your own picture";
    case AST_ERROR:  return "Couldn't download";
    default:         return "Not tried yet";
    }
}
