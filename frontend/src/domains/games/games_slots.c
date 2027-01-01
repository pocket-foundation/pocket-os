/* SPDX-License-Identifier: AGPL-3.0-only */
#include "domains/games/games_slots.h"
#include "domains/games/games_slots_priv.h"
#include "domains/games/games_state.h"
#include "domains/games/games_ui.h"
#include "domains/games/games_pause_priv.h"
#include "domains/games/cheat_store.h"
#include "domains/games/retroarch.h"
#include "core/ui.h"
#include "core/kb.h"

#include <stdio.h>
#include <stdlib.h>

/* Cells per look: modern 198 x 196 (thumb 176 x 132), console 226 x 190 (thumb
 * drawn at 160 x 120). Save: slots 1..5. Load: only what there is, the quick
 * saves first (newest first), then before reset, auto, the slots, before
 * cheats and the skipped save. */
typedef struct { int x, cw, ch, gap, top, pitch, tw, th, name_px, sub_px; } slot_lay_t;
static slot_lay_t lay(void) {
    if (!ui_console()) return (slot_lay_t){32, 198, 196, 12, 76, 204, 176, 132, 18, 16};
    return (slot_lay_t){28, 226, 190, 12, 96, 198, 160, 120, ui_m()->secondary_px, ui_m()->meta_px};
}
#define INS 10    /* thumbnail inset */

static int g_save, g_sel, g_arm, g_row0;
static motion_t g_scroll;

static int *g_ids, g_n, g_cap;   /* the cells' slots */

static void add(int slot) {
    if (g_n == g_cap) {
        int *v = realloc(g_ids, (size_t)(g_cap + 64) * sizeof(*v));
        if (!v) return;
        g_ids = v; g_cap += 64;
    }
    g_ids[g_n++] = slot;
}

/* Save mode has no "auto" cell: it is written on quit, never by hand (GM-20). */
static void list(void) {
    static const int rest[] = {GST_RESET, GST_AUTO, 1, 2, 3, 4, 5, GST_CHEATS, GST_FRESH};
    g_n = 0;
    if (g_save) { for (int i = 1; i < GST_SLOTS; ++i) add(i); return; }
    for (int i = 0; i < games_state_quicks(); ++i) add(games_state_quick(i));
    for (size_t i = 0; i < sizeof(rest) / sizeof(rest[0]); ++i) if (games_state_used(rest[i])) add(rest[i]);
}

static int cell_of(int s) { for (int i = 0; i < g_n; ++i) if (g_ids[i] == s) return i; return 0; }

void games_slots_open(int save_mode) {
    g_save = save_mode; g_arm = GS_ARM_NONE;
    games_state_refresh();
    list();
    gs_dots_list(g_ids, g_n, 1);
    g_sel = g_n ? g_ids[0] : 1; g_row0 = 0; g_scroll.init = 0;
    if (save_mode)   /* first empty slot */
        for (int i = 1; i < GST_SLOTS; ++i) if (!games_state_used(i)) { g_sel = i; break; }
}

void games_slots_close(void) { g_arm = GS_ARM_NONE; games_state_thumbs_free(); }

void gs_name(int s, char *out, size_t cap) {
    if (s == GST_AUTO) snprintf(out, cap, "Auto");
    else if (s == GST_CHEATS) snprintf(out, cap, "Before cheats");
    else if (s == GST_FRESH) snprintf(out, cap, "Skipped save");
    else if (s == GST_RESET) snprintf(out, cap, "Before reset");
    else if (s >= GST_QUICK) snprintf(out, cap, "Quick save");
    else snprintf(out, cap, "Slot %d", s);
}

int games_slots_on_action(app_ctx_t *ctx, input_action_t act) {
    if (games_state_busy()) return 0;          /* a load is being applied: wait for it */
    char m[64], nm[24];
    gs_name(g_sel, nm, sizeof(nm));
    int used = games_state_used(g_sel);
    if (act == ACT_BACK) {
        if (g_arm) { g_arm = GS_ARM_NONE; return 0; }
        games_slots_close();
        return 1;
    }
    int c = cell_of(g_sel), col = c % 2, row = c / 2, moved = 1, n = g_n;
    if (n <= 0) return 0;
    if (act == ACT_LEFT && col > 0) --c;
    else if (act == ACT_RIGHT && col < 1 && c + 1 < n) ++c;
    else if (act == ACT_UP && row > 0) c -= 2;
    else if (act == ACT_DOWN && (row + 1) * 2 < n) c = c + 2 < n ? c + 2 : n - 1;
    else moved = 0;
    g_sel = g_ids[c];
    if (moved) { g_arm = GS_ARM_NONE; return 0; }
    if (act == ACT_CTX) {                      /* X: delete (secondary action), twice */
        if (!used) return 0;
        if (g_arm != GS_ARM_DELETE) { g_arm = GS_ARM_DELETE; return 0; }
        g_arm = GS_ARM_NONE;
        int ok = games_state_delete(g_sel) == 0;
        if (ok && !g_save) {   /* that cell is gone: the next one takes its place */
            list();
            gs_dots_list(g_ids, g_n, 0);
            if (g_n) g_sel = g_ids[c < g_n ? c : g_n - 1];
        }
        snprintf(m, sizeof(m), ok ? "%s deleted" : "Could not delete %s", nm);
        shell_toast(ctx, m, !ok);
        return 0;
    }
    if (act != ACT_CONFIRM) return 0;
    if (!g_save) {
        if (!used) { snprintf(m, sizeof(m), "%s is empty", nm); shell_toast(ctx, m, 0); return 0; }
        if (games_state_load(g_sel) != 0) { shell_toast(ctx, "Load failed", 1); return 0; }
        if (g_sel == GST_CHEATS) { cheat_store_all_off(); retroarch_apply_cheats(); }   /* back to before cheats */
        return 0;                              /* game_overlay resumes when the load lands */
    }
    if (used && g_arm != GS_ARM_OVERWRITE) { g_arm = GS_ARM_OVERWRITE; return 0; }
    g_arm = GS_ARM_NONE;
    int rc = games_state_save(g_sel);
    if (rc != 0) { shell_toast(ctx, rc == -2 ? "This game can't save states" : "Save failed", 1); return 0; }
    games_slots_close();
    return 2;                                  /* written in the background; toast when done */
}

static void draw_cell(SDL_Renderer *r, font_ctx_t *f, const theme_t *th, const slot_lay_t *L, int s, int x, int y) {
    int foc = (s == g_sel), armed = foc && g_arm != GS_ARM_NONE, used = games_state_used(s);
    SDL_Color ink = th->text, sub = th->muted;
    if (foc) { kb_focus_cell(r, th, x, y, L->cw, L->ch); ink = kb_row_fg(th, 1); sub = kb_row_muted(th, 1); }
    else draw_rrect(r, x, y, L->cw, L->ch, KB_R_CELL, th->surface);

    int cheats, wait, tx = x + (L->cw - L->tw) / 2, ty = y + INS;
    SDL_Texture *t = games_state_thumb(r, s, &cheats, &wait);
    if (t) {
        SDL_Rect d = {tx, ty, L->tw, L->th};
        SDL_RenderCopy(r, t, NULL, &d);
        if (cheats) {   /* §5.2: the state was saved with cheats on */
            int cw = font_measure(f, "Cheats were on", L->sub_px, FONT_MEDIUM) + 16, ch = L->sub_px + 12;
            draw_rrect(r, tx + 6, ty + L->th - ch - 6, cw, ch, 8, th->display_bg);
            font_draw(f, r, "Cheats were on", tx + 14, kb_ty(ty + L->th - 6 - ch / 2, L->sub_px), L->sub_px, FONT_MEDIUM, th->display_ink);
        }
    } else {
        draw_rrect(r, tx, ty, L->tw, L->th, 10, used ? th->display_bg : th->track);
        if (!wait)
            font_draw_center(f, r, used ? "No picture" : "Empty", tx + L->tw / 2, kb_ty(ty + L->th / 2, L->sub_px), L->sub_px,
                             FONT_MEDIUM, used ? th->display_muted : th->muted);
    }
    char nm[24], when[32];
    gs_name(s, nm, sizeof(nm));
    int ny = ty + L->th + 6, wy = ny + L->name_px + 4;
    if (armed) {
        font_draw(f, r, "Press again", tx, ny, L->sub_px, FONT_SEMIBOLD, th->danger);
        font_draw(f, r, g_arm == GS_ARM_DELETE ? "X deletes it" : ui_ab("A overwrites it"), tx, wy, L->sub_px, FONT_REGULAR, sub);
        return;
    }
    font_draw_ellipsis(f, r, nm, tx, ny, L->cw - 2 * INS, L->name_px, FONT_SEMIBOLD, ink);
    if (games_state_busy() && games_state_busy_slot() == s)
        snprintf(when, sizeof(when), games_state_busy() == GST_EV_LOADED ? "Loading\xE2\x80\xA6" : "Saving\xE2\x80\xA6");
    else games_state_when(s, when, sizeof(when));
    font_draw_ellipsis(f, r, when, tx, wy, L->cw - 2 * INS, L->sub_px, FONT_REGULAR, sub);
}

void games_slots_render(app_ctx_t *ctx, SDL_Renderer *r, char *help, size_t hcap) {
    const theme_t *th = app_theme(ctx);
    font_ctx_t *f = app_font(ctx);
    if (ui_dots()) {
        char nm[24];
        gs_name(g_sel, nm, sizeof(nm));
        gs_dots_render(ctx, r, &(gs_view_t){g_save, g_sel, cell_of(g_sel), g_arm, g_n, g_ids, nm});
        return;
    }
    char badge[24];
    int ns = games_state_count();
    if (ns > 0) snprintf(badge, sizeof(badge), "%d saved", ns); else snprintf(badge, sizeof(badge), "None saved");
    gp_header(ctx, r, g_save ? "Save state" : "Load state", badge, th->muted);
    const slot_lay_t L = lay();
    int n = g_n, rows = (n + 1) / 2, vis = (gp_lay().bot - L.top + 8) / L.pitch, row = cell_of(g_sel) / 2;
    if (vis < 1) vis = 1;
    if (row < g_row0) g_row0 = row;
    if (row >= g_row0 + vis) g_row0 = row - vis + 1;
    if (g_row0 > rows - vis) g_row0 = rows - vis > 0 ? rows - vis : 0;
    int sy = motion_follow(&g_scroll, g_row0 * L.pitch, MO_SCROLL);
    SDL_Rect clip = {0, L.top - 7, L.x + 2 * L.cw + L.gap + 12, vis * L.pitch + 9};
    SDL_RenderSetClipRect(r, &clip);
    games_thumbs_begin();
    for (int c = sy / L.pitch * 2; c < n; ++c) {
        int y = L.top + (c / 2) * L.pitch - sy;
        if (y > L.top + vis * L.pitch) break;
        draw_cell(r, f, th, &L, g_ids[c], L.x + (c % 2) * (L.cw + L.gap), y);
    }
    games_thumbs_end();
    SDL_RenderSetClipRect(r, NULL);
    if (n <= 0) { snprintf(help, hcap, "Nothing saved yet. Menu + Y makes a quick save while you play."); return; }

    int used = games_state_used(g_sel);
    if (g_arm == GS_ARM_DELETE)         snprintf(help, hcap, "%s", ui_ab("X again deletes this save state. B keeps it."));
    else if (g_arm == GS_ARM_OVERWRITE) snprintf(help, hcap, "%s", ui_ab("A again replaces this save state with your spot now. B keeps it."));
    else if (g_sel == GST_CHEATS)    snprintf(help, hcap, "Saved just before the first cheat was turned on. Loading it turns cheats off.");
    else if (g_sel == GST_FRESH)     snprintf(help, hcap, "Your spot from before you started fresh.");
    else if (g_sel == GST_RESET)     snprintf(help, hcap, "Your spot from before the last reset.");
    else if (g_sel == GST_AUTO)      snprintf(help, hcap, "Saved when you last quit. States only load in the same emulator version.");
    else if (g_save)                 snprintf(help, hcap, "%s", ui_ab(used ? "A replaces this slot. X deletes it." : "A saves your spot here. While you play, menu + Y makes a quick save."));
    else                             snprintf(help, hcap, "%s", ui_ab("A loads it and goes back to the game. X deletes it."));
}

const char *games_slots_hint(void) {
    if (g_arm == GS_ARM_DELETE) return "[X] Delete  [B] Keep";
    if (g_arm == GS_ARM_OVERWRITE) return "[A] Overwrite  [B] Keep";
    int used = games_state_used(g_sel);
    if (g_save) return used ? "[A] Overwrite  [X] Delete  [D-Pad] Move  [B] Back" : "[A] Save  [D-Pad] Move  [B] Back";
    return used ? "[A] Load  [X] Delete  [D-Pad] Move  [B] Back" : "[D-Pad] Move  [B] Back";
}
