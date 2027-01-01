/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files screen: state, input routing and the vtable. Listing lives in
 * files_list.c, the ops sheet in files_ops.c, rename / new folder in
 * files_name.c, transfers in files_xfer*.c, drawing in files_view.c. */
#include "domains/files/files_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "domains/files/files_dots.h"
#include "domains/files/files_netfs.h"
#include "core/kb.h"
#include "core/open_request.h"
#include "core/prefs.h"

files_lvl_t fs_lvl = LVL_ROOTS;
roots_tab_t fs_tab = TAB_LOCAL;
int fs_root_sel = 0, fs_count = 0, fs_sel = 0, fs_ops_sel = 0, fs_del_sel = 0, fs_select_mode = 0;
sheet_t fs_sheet = SHEET_NONE;
clip_mode_t fs_clip_mode = CLIP_NONE;
char fs_drive_root[MAX_P], fs_drive_name[32], fs_cwd[MAX_P];
char fs_clip_dir[MAX_P];
char (*fs_clip_names)[FS_NAME];
int  fs_clip_n;

static void enter_drive(int idx) {
    char sd1[MAX_P]; fs_sd1_root(sd1, sizeof(sd1));
    if (fs_remote) fs_rnet_leave();
    if (idx == 0) {
        str_copy(fs_drive_root, sizeof(fs_drive_root), sd1); str_copy(fs_drive_name, sizeof(fs_drive_name), "SD1");
    } else {
        if (!fs_sd2_present()) return;
        str_copy(fs_drive_root, sizeof(fs_drive_root), fs_sd2_root()); str_copy(fs_drive_name, sizeof(fs_drive_name), "SD2");
    }
    str_copy(fs_cwd, sizeof(fs_cwd), fs_drive_root); fs_lvl = LVL_BROWSE; fs_sel = 0; fs_sheet = SHEET_NONE; fs_load_dir(fs_cwd);
}

/* "show in folder" (Home recents, Search): open the file's folder with it focused. */
static int take_open_request(void) {
    char path[MAX_P], sd1[MAX_P];
    if (!open_request_take(DOMAIN_FILES, path, sizeof(path), NULL, 0) || path[0] != '/') return 0;
    fs_sd2_refresh();
    const char *sd2 = fs_sd2_present() ? fs_sd2_root() : "\001";   /* an absent card matches nothing */
    fs_sd1_root(sd1, sizeof(sd1));
    size_t l1 = strlen(sd1), l2 = strlen(sd2);
    int idx = (!strncmp(path, sd1, l1) && path[l1] == '/') ? 0 : (!strncmp(path, sd2, l2) && path[l2] == '/') ? 1 : -1;
    char *sl = strrchr(path, '/');
    if (idx < 0 || !sl) return 0;
    enter_drive(idx);
    if (fs_lvl != LVL_BROWSE) return 0;
    *sl = '\0';
    struct stat st;
    if (strlen(path) >= strlen(fs_drive_root) && stat(path, &st) == 0 && S_ISDIR(st.st_mode)) str_copy(fs_cwd, sizeof(fs_cwd), path);
    fs_sel = 0; fs_reload_select(sl + 1);
    return 1;
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx; (void)from;
    fs_sd2_refresh();   /* a card inserted or pulled since the last visit */
    if (fs_root_sel > fs_sd2_present() + fs_trash_rows()) fs_root_sel = 0;
    fs_disc_close();   /* nearby results are not kept between visits */
    if (fs_tab == TAB_NET) fs_rnet_enter();
    if (take_open_request()) return;
    if (fs_lvl == LVL_BROWSE && fs_remote) return;   /* the listing stays; A on an error retries */
    if (fs_lvl == LVL_TRASH) { fs_trash_enter(ctx, fs_trash_card_open()); return; }   /* read again (and the 30-day rule) */
    if (fs_lvl == LVL_BROWSE) fs_reload_select(fs_count > 0 ? fs_entries[fs_sel].name : NULL);
}

/* Back from the photo or video opened here: it may have been moved to the trash there. */
static void on_return(app_ctx_t *ctx, domain_id_t from) {
    (void)ctx; (void)from;
    if (fs_lvl == LVL_BROWSE && !fs_remote) fs_reload_select(fs_count > 0 && fs_sel < fs_count ? fs_entries[fs_sel].name : NULL);
}

static void set_tab(int t) {
    t = (t + TAB_COUNT) % TAB_COUNT;
    if (t == (int)fs_tab) return;
    fs_tab = (roots_tab_t)t;
    fs_root_sel = 0;
    if (fs_tab == TAB_NET) fs_rnet_enter();
    if (fs_tab == TAB_COMP) fs_net_enter();
}

static void roots_action(app_ctx_t *ctx, input_action_t act) {
    int nc = 1 + fs_sd2_present(), n = (fs_tab == TAB_LOCAL) ? nc + fs_trash_rows() : 0;   /* sd2 only while a card is in; trash rows below */
    int tabkey = act == ACT_BACK || act == ACT_L1 || act == ACT_R1;
    if (fs_tab == TAB_NET && fs_disc_on()) {   /* the nearby list: B returns to the servers, L1 / R1 still switch tabs */
        if (act != ACT_L1 && act != ACT_R1) { fs_disc_action(ctx, act); return; }
        fs_disc_close();
    }
    if (fs_tab == TAB_COMP && !tabkey && fs_net_action(ctx, act)) return;
    if (fs_tab == TAB_NET && !tabkey && fs_rnet_action(ctx, act)) return;
    if (act == ACT_BACK) { if (shell_has_return(ctx)) shell_back(ctx); else shell_goto(ctx, DOMAIN_HOME); return; }
    if (act == ACT_L1 || act == ACT_LEFT) set_tab((int)fs_tab - 1);
    else if (act == ACT_R1 || act == ACT_RIGHT) set_tab((int)fs_tab + 1);
    else if (act == ACT_UP && n > 0)   { fs_root_sel = (fs_root_sel + n - 1) % n; }
    else if (act == ACT_DOWN && n > 0) { fs_root_sel = (fs_root_sel + 1) % n; }
    else if (act == ACT_CONFIRM && fs_tab == TAB_LOCAL && fs_root_sel >= nc) fs_trash_enter(ctx, fs_trash_row_card(fs_root_sel - nc));
    else if (act == ACT_CONFIRM && fs_tab == TAB_LOCAL) {
        if (fs_root_sel == 1 && access(fs_sd2_root(), R_OK) != 0) { shell_toast(ctx, "SD2 is not inserted", 1); fs_sd2_refresh(); return; }
        enter_drive(fs_root_sel);
    }
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    fs_rnet_tick(ctx);
    if (fs_sheet == SHEET_NETFORM) { fs_form_action(ctx, act); return; }
    if (fs_xfer_modal() || fs_sheet == SHEET_XFER || fs_sheet == SHEET_RESULT) { fs_xfer_action(ctx, act); return; }
    if (fs_sheet == SHEET_NAME)  { fs_name_action(ctx, act); return; }
    if (fs_sheet == SHEET_TEXT)  { fs_text_action(ctx, act); return; }
    if (fs_sheet == SHEET_INFO)  { if (act == ACT_BACK || act == ACT_CONFIRM || act == ACT_CTX) fs_info_close(); return; }
    if (fs_sheet == SHEET_UNSUP) { fs_unsup_action(ctx, act); return; }
    if (fs_sheet == SHEET_OPS)   { fs_ops_action(ctx, act); return; }
    if (fs_sheet == SHEET_DEL)   { fs_del_action(ctx, act); return; }
    if (fs_lvl == LVL_ROOTS) { roots_action(ctx, act); return; }
    if (fs_lvl == LVL_TRASH) { fs_trash_action(ctx, act); return; }
    int marking = fs_select_mode || fs_sel_count() > 0;
    if (fs_remote && fs_count == 0 && act != ACT_BACK && fs_rnet_browse_action(ctx, act)) return;
    if (act == ACT_BACK && fs_rpics_opening()) { fs_rpics_cancel_open(); shell_toast(ctx, "Stopped opening", 0); return; }
    if (act == ACT_BACK) {
        if (marking) { fs_select_mode = 0; fs_clear_sel(); return; }
        fs_go_up();
    } else if (act == ACT_UP && fs_count > 0)   { fs_sel = (fs_sel + fs_count - 1) % fs_count; }
    else if (act == ACT_DOWN && fs_count > 0) { fs_sel = (fs_sel + 1) % fs_count; }
    else if ((act == ACT_LEFT || act == ACT_L2) && fs_count > 0)  { fs_sel -= fs_page_rows(); if (fs_sel < 0) fs_sel = 0; }
    else if ((act == ACT_RIGHT || act == ACT_R2) && fs_count > 0) { fs_sel += fs_page_rows(); if (fs_sel >= fs_count) fs_sel = fs_count - 1; }
    else if (act == ACT_CTX && fs_count > 0) {   /* X marks the focused row and enters multi-select */
        f_entry_t *e = &fs_entries[fs_sel];
        if (strcmp(e->name, "..") != 0) { e->selected = !e->selected; fs_select_mode = 1; }
        if (fs_sel_count() == 0) fs_select_mode = 0;
    }
    else if (act == ACT_SEC) fs_ops_open();   /* Y: file ops (the options of every content app) */
    else if (act == ACT_CONFIRM && fs_count > 0) {
        f_entry_t *e = &fs_entries[fs_sel];
        if (strcmp(e->name, "..") == 0) { fs_go_up(); return; }
        if (marking) { e->selected = !e->selected; if (fs_sel_count() == 0) fs_select_mode = 0; return; }
        fs_open_entry(ctx);
    }
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    fs_rnet_tick(ctx);
    const sys_prefs_t *p = prefs_get();   /* changed in settings while this folder was open */
    if (fs_lvl == LVL_BROWSE && fs_sheet == SHEET_NONE && (p->sort_order != fs_list_sort() || p->show_hidden != fs_list_hidden()))
        fs_reload_select(fs_count > 0 ? fs_entries[fs_sel].name : NULL);
    files_render(ctx, r);
}

/* B at the top level (the drive / server / companion tabs) leaves Files: "home",
 * or "back" when a screen opened Files; inside a drive it is "up", and "back"
 * at the drive's top (to the drive list). */
static const char *top_b(const app_ctx_t *ctx, const char *h) {
    static char buf[160];
    size_t n = strlen(h);
    if (shell_has_return(ctx) || (fs_tab == TAB_NET && fs_disc_on()) || n < 8 || strcmp(h + n - 8, "[B] Back") != 0) return h;
    snprintf(buf, sizeof(buf), "%.*s[B] Home", (int)(n - 8), h);
    return buf;
}

static const char *hint_words(const app_ctx_t *ctx) {
    const char *xh = fs_xfer_hint();
    if (xh) return xh;
    if (fs_sheet == SHEET_NAME)  return fs_name_hint();
    if (fs_sheet == SHEET_TEXT)  return fs_text_hint();
    if (fs_lvl == LVL_TRASH && fs_sheet == SHEET_NONE) return fs_trash_hint();
    if (fs_sheet == SHEET_NETFORM) return fs_form_hint();
    if (fs_sheet == SHEET_OPS)   return "[Arrows] Move   [A] Confirm   [B] Close";
    if (fs_sheet == SHEET_DEL)   return "[Left/Right] Choose   [A] OK   [B] Cancel";
    if (fs_sheet == SHEET_INFO)  return "[A / B] Close Info";
    if (fs_sheet == SHEET_UNSUP) return "[Left/Right] Move   [A] Choose   [B] Close";
    if (fs_lvl == LVL_ROOTS)     return top_b(ctx, fs_tab == TAB_COMP ? fs_net_hint() : fs_tab == TAB_NET ? fs_rnet_hint()
                                                   : fs_root_sel > fs_sd2_present() ? "[L1/R1] Tab   [A] Open Trash   [B] Back"
                                                   : "[L1/R1] Tab   [A] Open Drive   [B] Back");
    if (fs_rpics_opening()) return "[B] Stop Opening";
    if (fs_remote && fs_count == 0) return fs_rnet_error() ? "[A] Retry   [B] Back" : "[B] Back";
    if (fs_select_mode || fs_sel_count() > 0) return "[A / X] Mark   [Y] File Ops   [B] Clear";
    return fs_at_top() ? "[A] Open   [X] Mark   [Y] File Ops   [B] Back" : "[A] Open   [X] Mark   [Y] File Ops   [B] Up";
}

static const char *hint_text(const app_ctx_t *ctx) { const char *h = hint_words(ctx); return ui_dots() ? fs_dots_hint(h) : h; }

static const char *meta_words(const app_ctx_t *ctx) {
    (void)ctx; static char m[48];
    const char *xm = fs_xfer_meta();
    if (xm && fs_sheet == SHEET_NONE) return xm;
    if (fs_sheet == SHEET_TEXT) return fs_text_meta();
    if (fs_lvl == LVL_TRASH) return fs_sheet == SHEET_NONE ? fs_trash_meta() : NULL;
    if (fs_lvl == LVL_ROOTS && fs_tab == TAB_NET && fs_disc_on() && fs_sheet == SHEET_NONE && fs_disc_rows() > 0) {
        snprintf(m, sizeof(m), "%d / %d", fs_dc_sel + 1, fs_disc_rows());   /* the nearby list */
        return m;
    }
    if (fs_lvl != LVL_BROWSE || fs_count <= 0 || fs_sheet != SHEET_NONE) return NULL;
    int base = fs_has_parent();
    if (base && fs_sel == 0) return NULL;
    snprintf(m, sizeof(m), "%d / %d", fs_sel + 1 - base, fs_count - base); return m;
}
static const char *hint_meta(const app_ctx_t *ctx) {
    static char b[64];
    const char *m = meta_words(ctx), *s = m && ui_dots() ? strstr(m, " / ") : NULL;
    if (!s) return m;
    snprintf(b, sizeof(b), "%.*s of %s", (int)(s - m), m, s + 3);
    return b;
}
static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }
static int modal_open(const app_ctx_t *ctx) {
    (void)ctx;
    if (fs_sheet == SHEET_TEXT && !fs_xfer_modal()) return fs_text_modal();   /* a viewer: global keys still work */
    return fs_sheet != SHEET_NONE || fs_xfer_modal() || fs_dc_ask >= 0 || (fs_lvl == LVL_TRASH && fs_trash_sheet());
}
static const char *breadcrumb(const app_ctx_t *ctx) {
    (void)ctx; static char bc[64];
    if (fs_sheet == SHEET_TEXT) return "Files / View";
    if (fs_lvl == LVL_TRASH) return "Files / Trash";
    if (fs_lvl == LVL_ROOTS) return fs_tab == TAB_NET && fs_disc_on() ? "Files / Nearby" : "Files";
    if (fs_remote) { snprintf(bc, sizeof(bc), "Files / %s", fs_drive_name); return bc; }   /* the user's name keeps its case */
    char dn[32]; kb_copy(dn, sizeof(dn), fs_drive_name);
    snprintf(bc, sizeof(bc), "Files / %s", dn); return bc;
}
static const screen_vtable_t g_vtable = {
    .id = DOMAIN_FILES, .name = "Files", .on_enter = on_enter, .on_return = on_return,
    .on_action = on_action, .render = render, .hint_text = hint_text,
    .breadcrumb = breadcrumb, .modal_open = modal_open, .hint_meta = hint_meta, .bare = bare,
};

const screen_vtable_t *files_screen_vtable(void) { return &g_vtable; }

void files_open_network(void) {   /* Control Center -> companion */
    if (fs_remote) fs_rnet_leave();
    fs_disc_close();
    fs_lvl = LVL_ROOTS; fs_tab = TAB_COMP; fs_sheet = SHEET_NONE; fs_net_enter();
}
int  files_pairing_visible(void) { return fs_lvl == LVL_ROOTS && fs_tab == TAB_COMP; }
int  files_transfer_busy(void) { return xf_active(); }
void files_transfer_tick(app_ctx_t *ctx, int files_on_top) { fs_xfer_tick(ctx, files_on_top); }
