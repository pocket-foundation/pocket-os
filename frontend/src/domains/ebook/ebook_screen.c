/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_screen.h"
#include "core/recents.h"
#include "core/prefs.h"
#include "core/open_request.h"

#include <ctype.h>
#include <dirent.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "domains/ebook/ebook_dots.h"
#include "domains/ebook/ebook_cover.h"
#include "domains/ebook/ebook_doc.h"
#include "domains/ebook/ebook_store.h"
#include "domains/ebook/ebook_arc.h"
#include "domains/ebook/ebook_find.h"
#include "domains/ebook/ebook_marks.h"
#include "domains/ebook/ebook_pages.h"
#include "domains/ebook/ebook_turn.h"
#include "core/rescan.h"

eb_lvl_t eb_lvl = EB_LVL_SHELF;
eb_tab_t eb_tab = EB_TAB_READING;
int      eb_sel = 0;
int      eb_open_idx = 0;
int      eb_warm_paper = 0;
int      eb_open_failed = 0;
static int eb_opened_direct = 0;

int eb_demo_mode(void) {
    const char *e = getenv("POCKET_DEMO");
    return e && e[0] && (e[0] != '0' || e[1] != '\0');
}

int eb_readable(const book_t *b) { return b->kind != BK_OTHER || eb_demo_mode() || !b->path[0]; }

static const char *g_reason = "";
const char *eb_open_reason(void) { return g_reason; }

static void set_reason(const book_t *b) {
    if (b->kind == BK_PDF)
        g_reason = pf_available() ? "This PDF is damaged, password-protected or has no pages."
                                  : "PDF support isn't part of this build.";
    else if (b->kind == BK_COMIC)
        g_reason = ca_supported(b->path) ? "This comic is damaged or has no JPEG, PNG, GIF or BMP pages."
                                         : "This archive type isn't supported in this build.";
    else g_reason = "This EPUB is damaged or uses a layout the reader can't open.";
}

const char *eb_size_name(int size_idx) {
    static const char *const n[4] = {"Small", "Medium", "Large", "Extra large"};
    return n[(size_idx >= 0 && size_idx < 4) ? size_idx : 1];
}

/* Reader font size pref (settings > games & apps > book text size): d = +1
 * cycles from the reading view, the menu steps -1 / +1 without wrapping. */
void eb_step_font(app_ctx_t *ctx, int d, int wrap) {
    sys_prefs_t p = *prefs_get();
    int v = p.reader_size + d;
    if (wrap) v = (v + 4) % 4;
    else if (v < 0 || v > 3) return;
    p.reader_size = v;
    sys_hw_prefs_save(&p);
    char msg[40]; snprintf(msg, sizeof(msg), "Font size: %s", eb_size_name(v));
    shell_toast(ctx, msg, 0);
}

void eb_cycle_font(app_ctx_t *ctx) { eb_step_font(ctx, +1, 1); }

void eb_toggle_paper(app_ctx_t *ctx) {   /* kept across restarts (prefs reader_paper) */
    eb_warm_paper = !eb_warm_paper;
    sys_prefs_t p = *prefs_get();
    p.reader_paper = eb_warm_paper;
    sys_hw_prefs_save(&p);
    shell_toast(ctx, eb_warm_paper ? "Warm paper on" : "Warm paper off", 0);
}

/* Enters the reading level for eb_open_idx; EPUBs open their package now. */
static void open_current(app_ctx_t *ctx) {
    book_t *b = &eb_books[eb_open_idx];
    if (b->cur_page <= 0) b->cur_page = 1;
    eb_open_failed = 0;
    eb_menu_close();
    if (b->is_epub) { eb_open_failed = ed_open(b->path) != 0; eb_read_opened(); }
    else if (b->kind == BK_COMIC || b->kind == BK_PDF) { eb_open_failed = pd_open(b->path) != 0; eb_pages_opened(); }
    if (b->kind != BK_OTHER && !eb_open_failed) bm_open(b->path);
    if (eb_open_failed) set_reason(b);
    eb_lvl = EB_LVL_READ;
    shell_set_fullscreen(ctx, eb_readable(b) && !eb_open_failed);
}

/* Place in the open book to the card (sleep, exit); the book stays open. */
void ebook_save(void) {
    int valid = eb_open_idx >= 0 && eb_open_idx < eb_book_cnt;
    if (valid && (ed_is_open() || pd_is_open())) {
        int pm = ed_is_open() ? ed_permille() : pd_permille();
        eb_books[eb_open_idx].cur_page = pm > 0 ? pm : 1;
        eb_now_dirty();   /* reading now: this book is the newest */
        recents_progress(REC_BOOK, eb_books[eb_open_idx].path, pm >= 995 ? RECENTS_PROG_DONE : pm);   /* continue reading */
    }
    ed_save();
    pd_save();
}

static void close_current(void) {
    sr_cancel(); eb_turn_cancel();   /* the search worker reads the open EPUB; a held page turn */
    ebook_save();
    ed_close();
    pd_close();
    bm_close();
    eb_menu_close();
}

/* music › options › rescan; while a book is open, on the next entry (eb_books indices must not move). */
static int eb_rescan_pending;
static void eb_rescan(void) {
    if (eb_lvl == EB_LVL_READ) { eb_rescan_pending = 1; return; }
    eb_rescan_pending = eb_sel = 0;
    eb_shelf_reset();
    eb_ensure_loaded();
}

static void on_enter(app_ctx_t *ctx, domain_id_t from) {
    (void)from;
    /* a book read from outside the book folders leaves the list (and gives back the
     * slot it took on a full shelf) the next time the reader is entered */
    if (eb_rescan_pending || (eb_lvl != EB_LVL_READ && eb_has_outside())) eb_rescan();
    eb_ensure_loaded();
    char rp[MAX_BP], rt[96];
    if (open_request_take(DOMAIN_EBOOK, rp, sizeof(rp), rt, sizeof(rt))) {
        if (eb_lvl == EB_LVL_READ) { close_current(); eb_lvl = EB_LVL_SHELF; }   /* before a slot is reused */
        int i = eb_find_or_add(rp, rt);
        if (i >= 0) {
            eb_opened_direct = 1;
            eb_open_idx = i;
            if (rt[0]) recents_add(REC_BOOK, eb_books[i].title, eb_books[i].author, eb_books[i].path);   /* Files posts no title: not history */
            open_current(ctx);
        } else {
            eb_opened_direct = 0;
            shell_toast(ctx, eb_kind_of(rp) == BK_OTHER ? "The reader can't open this file" : "That book isn't on the shelf", 1);
        }
    } else {
        eb_opened_direct = 0;
    }
    if (eb_lvl == EB_LVL_SHELF && eb_tab == EB_TAB_READING) {
        if (eb_shelf_count(1) == 0 && eb_shelf_count(0) > 0) { eb_tab = EB_TAB_SHELF; eb_sel = 0; }
    }
    if (eb_lvl == EB_LVL_READ && eb_book_cnt > 0)
        shell_set_fullscreen(ctx, eb_readable(&eb_books[eb_open_idx]) && !eb_open_failed);
}

static void on_action(app_ctx_t *ctx, input_action_t act) {
    eb_ensure_loaded();
    if (eb_lvl == EB_LVL_READ) {
        if (eb_book_cnt <= 0 || eb_open_idx < 0 || eb_open_idx >= eb_book_cnt) {
            if (act == ACT_CONFIRM || act == ACT_BACK) { eb_lvl = EB_LVL_SHELF; shell_set_fullscreen(ctx, 0); }
            return;
        }
        book_t *b = &eb_books[eb_open_idx];
        if (eb_menu_is_open()) { eb_menu_action(ctx, act); return; }
        if (act == ACT_BACK) {
            close_current();
            shell_set_fullscreen(ctx, 0);
            eb_lvl = EB_LVL_SHELF;
            int ix[MAX_BOOKS], n = eb_tab_book_indices(ix, MAX_BOOKS);   /* the cursor stays on the book just read */
            for (int k = 0; k < n; ++k) if (ix[k] == eb_open_idx) { eb_sel = k; break; }
            if (eb_opened_direct && shell_has_return(ctx)) {
                eb_opened_direct = 0;
                shell_back(ctx);
                return;
            }
        } else if (pd_is_open() || !eb_turn_defer(act)) {   /* EPUB turn keys run on the next frame, with a slide */
            eb_read_action(ctx, b, act);
        }
        return;
    }

    if (eb_about_is_open()) { eb_about_action(act); return; }
    int idxs[MAX_BOOKS];
    int vis_cnt = eb_tab_book_indices(idxs, MAX_BOOKS);
    if (act == ACT_BACK) {
        if (shell_has_return(ctx)) shell_back(ctx); else shell_goto(ctx, DOMAIN_HOME);
        return;
    }
    if (act == ACT_L1) { eb_tab = (eb_tab_t)((eb_tab + EB_TAB_COUNT - 1) % EB_TAB_COUNT); eb_sel = 0; return; }
    if (act == ACT_R1) { eb_tab = (eb_tab_t)((eb_tab + 1) % EB_TAB_COUNT); eb_sel = 0; return; }

    if (vis_cnt == 0) {   /* empty tab: reading now -> the shelf, empty shelf -> Files */
        if (act == ACT_CONFIRM && eb_tab == EB_TAB_READING) { eb_tab = EB_TAB_SHELF; eb_sel = 0; }
        else if (act == ACT_CONFIRM) shell_push(ctx, DOMAIN_FILES);
        return;
    }
    if (eb_sel >= vis_cnt) eb_sel = vis_cnt - 1;
    int cols = eb_cols(), page = 2 * cols;
    if (eb_tab == EB_TAB_READING) {   /* rows: Up/Down a book, Left/Right and L2/R2 a page */
        page = ui_dots() ? EBD_STRIP : eb_now_rows();
        if (ui_dots()) act = act == ACT_UP ? ACT_LEFT : act == ACT_DOWN ? ACT_RIGHT : act;   /* one row of books */
        else if (act == ACT_UP) act = ACT_LEFT; else if (act == ACT_DOWN) act = ACT_RIGHT;
        else if (act == ACT_LEFT) act = ACT_L2; else if (act == ACT_RIGHT) act = ACT_R2;
    }
    /* the shelf is a wall: Up/Down move a row, Left/Right a book, L2/R2 two rows */
    if (act == ACT_UP)        { if (eb_sel >= cols) eb_sel -= cols; }
    else if (act == ACT_DOWN) { if (eb_sel + cols < vis_cnt) eb_sel += cols;
                                else if (eb_sel / cols < (vis_cnt - 1) / cols) eb_sel = vis_cnt - 1; }
    else if (act == ACT_LEFT)  { if (eb_sel > 0) eb_sel--; }
    else if (act == ACT_RIGHT) { if (eb_sel < vis_cnt - 1) eb_sel++; }
    else if (act == ACT_L2)  { eb_sel -= page; if (eb_sel < 0) eb_sel = 0; }
    else if (act == ACT_R2)  { eb_sel += page; if (eb_sel >= vis_cnt) eb_sel = vis_cnt - 1; }
    else if (act == ACT_SEC) eb_about_open(&eb_books[idxs[eb_sel]], idxs[eb_sel]);
    else if (act == ACT_CONFIRM) {
        eb_open_idx = idxs[eb_sel];
        recents_add(REC_BOOK, eb_books[eb_open_idx].title, eb_books[eb_open_idx].author, eb_books[eb_open_idx].path);
        open_current(ctx);
    }
}

static void render(app_ctx_t *ctx, SDL_Renderer *r) {
    eb_ensure_loaded();
    ebook_render(ctx, r);
}

static const char *hint_text(const app_ctx_t *ctx) {
    if (eb_lvl == EB_LVL_READ) {
        /* B: back to where the book was opened from (Files, Search), else the shelf */
        int back = eb_opened_direct && shell_has_return(ctx);
        if (eb_open_idx >= 0 && eb_open_idx < eb_book_cnt && (!eb_readable(&eb_books[eb_open_idx]) || eb_open_failed))
            return back ? "[B] Back" : "[B] Shelf";
        if (eb_menu_is_open()) return "[Up/Down] Move   [A] Select   [B] Close";
        bk_kind_t k = (eb_open_idx >= 0 && eb_open_idx < eb_book_cnt) ? eb_books[eb_open_idx].kind : BK_OTHER;
        if (k == BK_EPUB)
            return back ? "[Left/Right] Page   [L2/R2] Chapter   [X] Bookmark   [Y] Menu   [B] Back"
                        : "[Left/Right] Page   [L2/R2] Chapter   [X] Bookmark   [Y] Menu   [B] Shelf";
        if (k == BK_COMIC || k == BK_PDF)
            return back ? "[Up/Down] Zoom   [L2/R2] Scroll   [X] Bookmark   [Y] Menu   [B] Back"
                        : "[Up/Down] Zoom   [L2/R2] Scroll   [X] Bookmark   [Y] Menu   [B] Shelf";
        return "[Left/Right] Page   [Y] Font Size   [X] Warm Paper   [B] Shelf";
    }
    /* top level: B is "back" when a parent screen exists, else "home" */
    int ret = shell_has_return(ctx), idxs[MAX_BOOKS];
    int n = eb_tab_book_indices(idxs, MAX_BOOKS);
    if (eb_about_is_open()) return ui_dots() ? "[B] Back" : "[B] Close";
    if (n == 0) {
        if (eb_tab == EB_TAB_READING) return ret ? "[A] Shelf   [L1/R1] Tab   [B] Back" : "[A] Shelf   [L1/R1] Tab   [B] Home";
        return ret ? "[A] Open Files   [L1/R1] Tab   [B] Back" : "[A] Open Files   [L1/R1] Tab   [B] Home";
    }
    /* A says what will happen: a book in progress opens where it was left */
    int going = eb_books[idxs[eb_sel < n ? eb_sel : n - 1]].cur_page > 0;
    if (ui_dots()) {   /* the tabs carry L1 and R1 */
        static char h[80];
        snprintf(h, sizeof(h), "[A] %s   %s[Y] About   [B] %s", going ? "Continue" : "Read", eb_tab == EB_TAB_READING ? "[Left/Right] Book   " : "", ret ? "Back" : "Home");
        return h;
    }
    if (going) return ret ? "[A] Continue   [Y] About   [L1/R1] Tab   [B] Back" : "[A] Continue   [Y] About   [L1/R1] Tab   [B] Home";
    return ret ? "[A] Read   [Y] About   [L1/R1] Tab   [B] Back" : "[A] Read   [Y] About   [L1/R1] Tab   [B] Home";
}

/* The reading level is full screen; its crumb shows only with a book that can't be opened, so it names the book. */
static const char *breadcrumb(const app_ctx_t *ctx) {
    (void)ctx; static char bc[128];
    if (eb_lvl != EB_LVL_READ) return eb_tab == EB_TAB_READING ? "Ebook / Reading now" : "Ebook / Shelf";
    if (eb_open_idx < 0 || eb_open_idx >= eb_book_cnt) return "Ebook";
    snprintf(bc, sizeof(bc), "Ebook / %.100s", eb_books[eb_open_idx].title);
    return bc;
}

static const char *hint_meta(const app_ctx_t *ctx) {
    (void)ctx; static char m[48];
    int idxs[MAX_BOOKS];
    int n = eb_tab_book_indices(idxs, MAX_BOOKS);
    if (eb_lvl != EB_LVL_SHELF || n <= 0 || (ui_dots() && eb_about_is_open())) return NULL;
    if (eb_tab == EB_TAB_SHELF && eb_book_total > eb_book_cnt)   /* the shelf is capped at MAX_BOOKS */
        snprintf(m, sizeof(m), ui_dots() ? "%d of %d, showing %d of %d" : "%d / %d \xC2\xB7 showing %d of %d", eb_sel + 1, n, eb_book_cnt, eb_book_total);
    else snprintf(m, sizeof(m), ui_dots() ? "%d of %d" : "%d / %d", eb_sel + 1, n);
    return m;
}

static int modal_open(const app_ctx_t *ctx) {
    (void)ctx;
    return eb_lvl == EB_LVL_READ ? eb_menu_is_open() : eb_about_is_open();
}

static int bare(const app_ctx_t *ctx) { (void)ctx; return ui_dots(); }

static const screen_vtable_t g_vtable = {
    .id = DOMAIN_EBOOK, .name = "Ebook", .on_enter = on_enter, .on_return = eb_menu_on_return,
    .on_action = on_action, .render = render, .hint_text = hint_text,
    .breadcrumb = breadcrumb, .hint_meta = hint_meta, .modal_open = modal_open, .bare = bare,
};

const screen_vtable_t *ebook_screen_vtable(void) {
    rescan_register(eb_rescan);   /* music › options › rescan */
    recents_set_art(REC_BOOK, eb_recent_art); recents_set_art(REC_COMIC, eb_recent_art);   /* home's continue card */
    return &g_vtable;
}

int ebook_reading(void) {
    return eb_lvl == EB_LVL_READ && eb_open_idx >= 0 && eb_open_idx < eb_book_cnt && eb_readable(&eb_books[eb_open_idx])
           && !eb_open_failed;
}
