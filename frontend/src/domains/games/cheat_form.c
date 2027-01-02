/* SPDX-License-Identifier: AGPL-3.0-only */
/* Own-code form (docs/ux/cheats.md §4.6, §6): name, code with a per-system
 * format hint and a soft shape check (warns, never blocks), "turn it on now",
 * save. B with changes asks "discard this code?". */
#include "domains/games/games_apps_dots.h"
#include "domains/games/games_cheats_priv.h"
#include "core/icons.h"
#include "core/osk.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

enum { FR_NAME = 0, FR_CODE, FR_ON, FR_SAVE };

#define CODE_KEYS 95   /* the longest code the keyboard takes */

static struct {
    int  entry, sel, on_now, warn_shape, discard, discard_sel, osk, changed, whole;   /* whole: too long for the keyboard, only the name changes */
    char name[CS_DESC], code[CS_TYPED];
} F;

/* §6.1: H hex digit, W letter or digit, G nes game genie letter, anything else literal. */
static const struct { const char *sys, *label, *hint, *shapes[6]; } FMT[] = {
    {"nes", "NES", "Game Genie (6 or 8 letters) or Pro Action Replay (8 hex)", {"GGGGGG", "GGGGGGGG", "HHHHHHHH"}},
    {"fds", "NES", "Game Genie (6 or 8 letters) or Pro Action Replay (8 hex)", {"GGGGGG", "GGGGGGGG", "HHHHHHHH"}},
    {"snes", "SNES", "Pro Action Replay (8 hex) or Game Genie (xxxx-xxxx)", {"HHHHHHHH", "HHHH-HHHH"}},
    {"megadrive", "Mega Drive", "Game Genie (xxxx-xxxx) or Action Replay (xxxxxx:xxxx)", {"WWWW-WWWW", "HHHHHH:HHHH"}},
    {"segacd", "Sega CD", "Game Genie (xxxx-xxxx) or Action Replay (xxxxxx:xxxx)", {"WWWW-WWWW", "HHHHHH:HHHH"}},
    {"mastersystem", "Master System", "Game Genie (xxx-xxx-xxx) or Action Replay (xxxxxx:xxxx)", {"WWW-WWW", "WWW-WWW-WWW", "HHHHHH:HHHH", "WWWW-WWWW"}},
    {"gamegear", "Game Gear", "Game Genie (xxx-xxx-xxx) or Action Replay (xxxxxx:xxxx)", {"WWW-WWW", "WWW-WWW-WWW", "HHHHHH:HHHH", "WWWW-WWWW"}},
    {"gb", "Game Boy", "Game Genie (xxx-xxx-xxx) or GameShark (8 hex)", {"WWW-WWW", "WWW-WWW-WWW", "HHHHHHHH"}},
    {"gbc", "Game Boy Color", "Game Genie (xxx-xxx-xxx) or GameShark (8 hex)", {"WWW-WWW", "WWW-WWW-WWW", "HHHHHHHH"}},
    {"gba", "GBA", "GameShark, Action Replay or CodeBreaker (xxxxxxxx yyyyyyyy)", {"HHHHHHHH HHHHHHHH", "HHHHHHHHHHHHHHHH", "HHHHHHHH HHHH"}},
    {"psx", "PlayStation", "GameShark (xxxxxxxx yyyy)", {"HHHHHHHH HHHH"}},
    {"dreamcast", "Dreamcast", "GameShark or CodeBreaker (xxxxxxxx yyyyyyyy)", {"HHHHHHHH HHHHHHHH", "HHHHHHHHHHHHHHHH"}},
    {"nds", "Nintendo DS", "Action Replay (xxxxxxxx yyyyyyyy)", {"HHHHHHHH HHHHHHHH", "HHHHHHHHHHHHHHHH"}},
    {"saturn", "Saturn", "Action Replay (xxxxxxxx yyyy)", {"HHHHHHHH HHHH", "HHHHHHHHHHHH"}},
    {"psp", "PSP", "CWCheat (0xXXXXXXXX 0xYYYYYYYY)", {"0XHHHHHHHH 0XHHHHHHHH", "HHHHHHHH HHHHHHHH", "_L 0XHHHHHHHH 0XHHHHHHHH"}},
};

static int fmt_at(void) {
    for (size_t i = 0; i < sizeof(FMT) / sizeof(FMT[0]); ++i) if (strcmp(FMT[i].sys, cheat_store_sys()) == 0) return (int)i;
    return -1;
}

static int shape_ok(const char *part, size_t n, const char *shape) {
    if (strlen(shape) != n) return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)toupper((unsigned char)part[i]);
        char s = shape[i];
        if (s == 'H' ? !isxdigit(c) : s == 'W' ? !isalnum(c) : s == 'G' ? !strchr("APZLGITYEOXUKSVN", c) : c != (unsigned char)s) return 0;
    }
    return 1;
}

/* 1 = every +-joined part has a known shape (or the system has no check). */
static int code_looks_ok(const char *code) {
    int f = fmt_at();
    if (f < 0) return 1;
    for (const char *p = code; *p; ) {
        while (*p == ' ' || *p == '+') ++p;
        const char *e = strchr(p, '+');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        while (n > 0 && p[n - 1] == ' ') --n;
        int ok = 0;
        for (int s = 0; s < 6 && FMT[f].shapes[s]; ++s) ok |= shape_ok(p, n, FMT[f].shapes[s]);
        if (!ok && n) return 0;
        p += n;
        while (*p && *p != '+') ++p;
    }
    return 1;
}

static int rows(void) { return F.entry < 0 ? 4 : 3; }
static int row_id(int i) { return (F.entry >= 0 && i >= FR_ON) ? i + 1 : i; }

void gc_form_open(int entry) {
    memset(&F, 0, sizeof(F));
    F.entry = entry;
    const cs_entry_t *e = cheat_store_get(entry);
    if (e && e->from == CS_FROM_MINE) {
        snprintf(F.name, sizeof(F.name), "%s", e->desc);
        snprintf(F.code, sizeof(F.code), "%s", e->code);
        F.whole = strlen(e->code) > CODE_KEYS;
    } else F.entry = -1;
    F.on_now = 1;
    g_gc.mode = CM_FORM;
}

static void open_osk(int field) {
    char title[48], ph[24];
    snprintf(title, sizeof(title), "%s code", fmt_at() >= 0 ? FMT[fmt_at()].label : cheat_store_sys());
    snprintf(ph, sizeof(ph), "My code %d", cheat_store_mine_count() + 1);
    osk_cfg_t c = {.title = field == FR_NAME ? "Name this code" : title, .placeholder = field == FR_NAME ? ph : "",
                   .submit = "Next", .maxlen = field == FR_NAME ? 60 : CODE_KEYS, .allow_empty = field == FR_NAME};
    osk_open_cfg(&c, field == FR_NAME ? F.name : F.code, "", 0);
    F.osk = field + 1;
}

static void close_form(int entry) {
    osk_reset();
    g_gc.mode = CM_LIST;
    if (entry >= 0) { g_gc.tab = CT_MINE; g_gc.filter[0] = '\0'; g_gc.filter_on = 0; gc_focus_entry(entry); }
    else gc_rebuild();
}

static void save(app_ctx_t *ctx) {
    if (!F.code[0]) { shell_toast(ctx, "Type a code first", 1); F.sel = FR_CODE; return; }
    if (!F.whole && !code_looks_ok(F.code) && !F.warn_shape) { F.warn_shape = 1; return; }   /* second save = save anyway */
    int i = F.entry >= 0 ? cheat_store_edit_mine(F.entry, F.name, F.whole ? NULL : F.code) : cheat_store_add_mine(F.name, F.code, 0);
    if (i < 0) { shell_toast(ctx, "Could not save the code", 1); return; }
    shell_toast(ctx, "Code saved", 0);
    close_form(i);
    if (F.entry < 0 && F.on_now) gc_toggle(ctx, i, 1);   /* may show the first-enable warning */
}

int gc_form_action(app_ctx_t *ctx, input_action_t act) {
    if (F.osk) {
        osk_event_t ev = osk_action(act);
        if (ev == OSK_NONE) return 0;
        if (ev == OSK_SUBMIT) {
            char *dst = F.osk == FR_NAME + 1 ? F.name : F.code;
            size_t cap = F.osk == FR_NAME + 1 ? sizeof(F.name) : sizeof(F.code);
            if (strcmp(dst, osk_text()) != 0) F.changed = 1;
            snprintf(dst, cap, "%s", osk_text());
            if (F.osk == FR_CODE + 1) { F.warn_shape = !code_looks_ok(F.code); F.sel = rows() - 1; }
            else F.sel = FR_CODE;
        }
        osk_reset();
        F.osk = 0;
        return 0;
    }
    if (F.discard) {
        if (act == ACT_LEFT || act == ACT_RIGHT) F.discard_sel = !F.discard_sel;
        else if (act == ACT_BACK) F.discard = 0;
        else if (act == ACT_CONFIRM) { F.discard = 0; if (F.discard_sel == 0) { close_form(-1); return 1; } }
        return 0;
    }
    int id = row_id(F.sel);
    switch (act) {
    case ACT_UP:   if (F.sel > 0) F.sel--; break;
    case ACT_DOWN: if (F.sel < rows() - 1) F.sel++; break;
    case ACT_START: save(ctx); break;
    case ACT_LEFT: case ACT_RIGHT: if (id == FR_ON) F.on_now = act == ACT_RIGHT; break;
    case ACT_BACK:
        if (F.changed) { F.discard = 1; F.discard_sel = 1; }
        else { close_form(-1); return 1; }
        break;
    case ACT_CONFIRM:
        if (id == FR_CODE && F.whole) shell_toast(ctx, "This code is too long to edit here", 1);
        else if (id == FR_NAME || id == FR_CODE) open_osk(id);
        else if (id == FR_ON) F.on_now = !F.on_now;
        else save(ctx);
        break;
    default: break;
    }
    return 0;
}

const char *gc_form_hint(void) {
    if (F.osk) return osk_hint();
    if (F.discard) return "[A] Choose  [B] Keep Editing";
    return "[A] Change  [START] Save  [B] Cancel";
}

static void hint_text(char *s, size_t cap) {
    int fi = fmt_at();
    if (F.warn_shape) snprintf(s, cap, "This doesn't look like a %s code. Save anyway?", fi >= 0 ? FMT[fi].label : cheat_store_sys());
    else if (fi >= 0) snprintf(s, cap, "%s: %s. Join several with +", FMT[fi].label, FMT[fi].hint);
    else snprintf(s, cap, "Raw code (address:value). Join several with +");
}

static void form_dots(app_ctx_t *ctx, SDL_Renderer *r) {   /* the new look */
    static const char *const lbl[] = {"Name", "Code", "Turn it on now", "Save"};
    dk_t k = gd_kit(ctx, r);
    char hint[200], ph[24];
    int over = F.osk || F.discard, y = 80, rh = ui_px(66);
    if (over) kb_focus_suppress(1);
    gd_page(&k);
    dk_head(&k, F.entry >= 0 ? "Edit code" : "Add a code", NULL);
    snprintf(ph, sizeof(ph), "My code %d", cheat_store_mine_count() + 1);
    for (int i = 0; i < rows(); ++i) {
        int id = row_id(i);
        SDL_Rect q = {12, y, 1000, rh - 6};
        const char *v = id == FR_NAME ? (F.name[0] ? F.name : ph) : id == FR_CODE ? (F.code[0] ? F.code : "Not typed yet") : NULL;
        dk_row(&k, q, &(dk_row_t){.label = lbl[id], .value = v, .go = v != NULL, .pic = id == FR_SAVE ? "save" : NULL}, i == F.sel, i == rows() - 1);
        if (id == FR_ON) gd_switch(&k, F.on_now, q.x + q.w - 18, y + q.h / 2, i == F.sel);
        y += rh;
        if (id != FR_CODE) continue;
        hint_text(hint, sizeof(hint));
        y += 6 + dk_text(&k, hint, 30, y + 6, 960, 19, 2, FONT_MEDIUM, F.warn_shape ? k.th->danger_ink : k.th->muted) + 20;
    }
    if (over) kb_focus_suppress(0);
    gd_hints(ctx, r, gc_form_hint(), NULL);
    if (F.osk) osk_draw(ctx, r);
    else if (F.discard) dk_ask(&k, "Discard this code?", "What you typed is gone then.", "Keep editing", "Discard", !F.discard_sel, 1);
}

void gc_form_draw(app_ctx_t *ctx, SDL_Renderer *r) {
    if (ui_dots()) { form_dots(ctx, r); return; }
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    const ui_metrics_t *m = ui_m();
    const gc_lay_t L = gc_lay();
    int over = F.osk || F.discard;
    if (over) kb_focus_suppress(1);
    draw_rect(r, 0, TOPBAR_H, SCREEN_W, SCREEN_H - TOPBAR_H, th->bg);
    char crumb[200], hint[200], ph[24];
    snprintf(crumb, sizeof(crumb), "\xE2\x80\xBA %s \xC2\xB7 paused \xC2\xB7 %.140s", F.entry >= 0 ? "Edit code" : "Add a code", g_gc.title);
    gc_band(ctx, r, "Cheats", crumb, NULL, 0);
    snprintf(ph, sizeof(ph), "My code %d", cheat_store_mine_count() + 1);
    int y = KB_TABS_Y + 6, lw = m->console ? 150 : 110;
    hint_text(hint, sizeof(hint));
    for (int i = 0; i < rows(); ++i) {
        int id = row_id(i), foc = i == F.sel && !over, h = id == FR_SAVE ? m->key_h : L.row_h, cy = y + h / 2;
        if (id == FR_SAVE) {
            int kw = m->console ? 320 : 240;
            SDL_Color lg = kb_key(r, th, L.x + L.pad, y + 6, kw, h, KEY_PRI, foc);
            font_draw_center(f, r, "Save", L.x + L.pad + kw / 2, kb_ty(y + 6 + h / 2, m->key_px), m->key_px, FONT_SEMIBOLD, lg);
            break;
        }
        kb_row(r, th, L.x, y, L.w, h, foc);
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        int x = L.x + L.pad, right = L.x + L.w - L.pad;
        if (id == FR_ON) {
            int tw = kb_toggle_w();
            kb_toggle(r, th, right - tw, y + (h - kb_toggle_h()) / 2, F.on_now);
            font_draw_right(f, r, F.on_now ? "On" : "Off", right - tw - 12, kb_ty(cy, L.word_px), L.word_px, FONT_MEDIUM, fg);
            font_draw(f, r, "Turn it on now", x, kb_ty(cy, L.title_px), L.title_px, FONT_MEDIUM, fg);
        } else {
            const char *v = id == FR_NAME ? F.name : F.code;
            font_draw(f, r, id == FR_NAME ? "Name" : "Code", x, kb_ty(cy, L.sub_px), L.sub_px, FONT_MEDIUM, mu);
            icon_chevron_right(r, right - 6, cy, m->console ? 14 : 10, mu);
            font_draw_ellipsis(f, r, v[0] ? v : (id == FR_NAME ? ph : "Type the code"), x + lw, kb_ty(cy, L.title_px),
                               right - 28 - x - lw, L.title_px, FONT_MEDIUM, v[0] ? fg : mu);
        }
        y += h + L.gap;
        if (id == FR_CODE) {   /* format hint or the soft warning under the code */
            y = font_draw_wrapped(f, r, hint, L.x + L.pad + lw, y + 4, L.w - 2 * L.pad - lw, L.sub_px, L.sub_px + 8,
                                  FONT_REGULAR, F.warn_shape ? th->danger_ink : th->muted) + 14;
        }
    }
    if (over) kb_focus_suppress(0);
    gc_hintbar(ctx, r, gc_form_hint(), NULL);
    if (F.osk) { osk_draw(ctx, r); return; }
    if (!F.discard) return;
    int w = m->console ? 800 : 640, kh = m->console ? ui_px(80) : 56, pad = m->console ? 40 : 32, tp = m->console ? ui_px(32) : 24;
    int dh = pad + tp + 28 + kh + pad, x = (SCREEN_W - w) / 2, dy = (SCREEN_H - HINTBAR_H - dh) / 2, kw = (w - 2 * pad - 20) / 2;
    kb_veil(r, th, 0, 0, SCREEN_W, SCREEN_H - HINTBAR_H);
    draw_rrect_bordered(r, x, dy, w, dh, m->panel_r, KB_PANEL_EDGE, th->bg, th->control);
    font_draw(f, r, "Discard this code?", x + pad, dy + pad, tp, FONT_SEMIBOLD, th->text);
    for (int i = 0; i < 2; ++i) {
        int kx = x + pad + i * (kw + 20), ky = dy + pad + tp + 28;
        SDL_Color lg = kb_key(r, th, kx, ky, kw, kh, i == 0 ? KEY_DNG : KEY_ALPHA, F.discard_sel == i);
        font_draw_center(f, r, i == 0 ? "Discard" : "Keep editing", kx + kw / 2, kb_ty(ky + kh / 2, m->key_px), m->key_px, FONT_SEMIBOLD, lg);
    }
}
