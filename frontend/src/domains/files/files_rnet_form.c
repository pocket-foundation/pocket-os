/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files -> network -> add / edit server (SHEET_NETFORM): protocol (smb / ftp),
 * name, address (host or host:port), folder (ftp only: smb always opens at
 * the server root, which lists its shares), user, password; save; test connection
 * (files_rnet_test.c, nothing saved); forget (edit only, press twice). Save
 * and test never open a keyboard: missing fields are marked `required` in
 * the row and focus moves to the first one (A on a row opens its keyboard).
 * Text goes in with the shared keyboard (core/osk). The typed password stays
 * in this buffer until the sheet closes, goes to pocket-netfs on stdin (save, test) and is
 * never shown back; the helper stores it encrypted. */
#include "domains/files/files_dots.h"
#include "domains/files/files_netfs.h"
#include "core/dev_mode.h"
#include "core/kb.h"
#include "core/osk.h"
#include "core/ui.h"
#include "core/kb_form.h"

#include <stdio.h>
#include <string.h>

enum { F_PROTO = 0, F_NAME, F_HOST, F_SHARE, F_USER, F_PASS, F_SAVE, F_TEST, F_FORGET };

static struct {
    char id[16], name[64], host[128], share[160], user[64], pass[81];
    int  smb, had_pw, pw_typed, sel, osk, forget_arm, miss;   /* miss: 1 << F_* marked required */
} g;

static int nfields(void) { return g.id[0] ? 9 : 8; }
/* The folder row is ftp only (user decision: smb always connects at the root). */
static int hidden(int f) { return f == F_SHARE && g.smb; }
static int step(int sel, int d) { int n = nfields(); do sel = (sel + d + n) % n; while (hidden(sel)); return sel; }

static void wipe(void) { volatile char *p = g.pass; for (size_t i = 0; i < sizeof(g.pass); ++i) p[i] = 0; }

void fs_form_open(const char *id) {
    fs_ntest_reset();
    wipe();
    memset(&g, 0, sizeof(g));
    g.smb = 1;
    const nf_server_t *s = id ? nf_find(id) : NULL;
    if (s) {
        str_copy(g.id, sizeof(g.id), s->id);
        str_copy(g.name, sizeof(g.name), s->name);
        str_copy(g.host, sizeof(g.host), s->host);
        if (strcmp(s->proto, "ftp") == 0) str_copy(g.share, sizeof(g.share), s->share);
        str_copy(g.user, sizeof(g.user), s->user);
        g.smb = strcmp(s->proto, "ftp") != 0;
        g.had_pw = s->has_pw;
    }
    g.sel = s ? F_SAVE : F_NAME;
    fs_sheet = SHEET_NETFORM;
}

void fs_form_open_found(int smb, const char *name, const char *host) {   /* from the nearby list */
    fs_form_open(NULL);
    g.smb = smb;
    str_copy(g.name, sizeof(g.name), name && name[0] ? name : host);   /* a host found without a name: its address */
    str_copy(g.host, sizeof(g.host), host);
    g.sel = F_USER;
}

static void close_form(void) { fs_ntest_reset(); osk_reset(); wipe(); g.osk = 0; fs_sheet = SHEET_NONE; }

static char *buf_of(int fld, size_t *cap) {
    switch (fld) {
    case F_NAME:  *cap = sizeof(g.name);  return g.name;
    case F_HOST:  *cap = sizeof(g.host);  return g.host;
    case F_SHARE: *cap = sizeof(g.share); return g.share;
    case F_USER:  *cap = sizeof(g.user);  return g.user;
    case F_PASS:  *cap = sizeof(g.pass);  return g.pass;
    default:      *cap = 0;               return NULL;
    }
}

static void open_osk(int fld, const char *msg, int err) {
    static const char *title[] = {"", "Name shown in the list", "Server address", "Folder", "User name", "Password"};
    const char *ph = fld == F_HOST ? "192.168.1.10 or nas.local (:port optional)"
                   : fld == F_SHARE ? "Folder, empty = the login folder"
                   : fld == F_USER ? (g.smb ? "User, or domain\\user" : "Empty = anonymous") : "";
    osk_cfg_t c = {title[fld], ph, "Done", fld == F_PASS, 80, 0, 1, ""};
    size_t cap;
    const char *b = buf_of(fld, &cap);
    osk_open_cfg(&c, fld == F_PASS ? "" : b, msg ? msg : fld == F_PASS && g.had_pw ? "Empty keeps the saved password" : NULL, err);
    g.osk = fld;
}

static void put_kv(char *o, size_t cap, const char *k, const char *v) {
    size_t l = strlen(o);
    snprintf(o + l, cap - l, "%s=%s\n", k, v);
}

/* Required fields still empty (1 << F_*); the name only matters for save.
 * The ftp folder is optional: empty = the login folder. */
static int missing(int for_save) {
    return (for_save && !g.name[0] ? 1 << F_NAME : 0) | (!g.host[0] ? 1 << F_HOST : 0);
}

/* Marks what is missing, moves to the first one and says so once; never opens a keyboard. */
static int validate(app_ctx_t *ctx, int for_save) {
    int m = missing(for_save);
    g.miss = m;
    if (!m) return 1;
    g.sel = m & (1 << F_NAME) ? F_NAME : F_HOST;
    char t[96];
    snprintf(t, sizeof(t), "Fill in %s to %s", m == ((1 << F_NAME) | (1 << F_HOST)) ? "Name and address"
             : m & (1 << F_NAME) ? "Name" : "Address", for_save ? "Save" : "Test");
    shell_toast(ctx, t, 1);
    return 0;
}

/* After a value changes: the old test result no longer applies; a marked
 * field that got filled loses its mark. */
static void changed(void) { fs_ntest_reset(); g.miss &= missing(1); }

static void test(app_ctx_t *ctx) {
    if (!validate(ctx, 0)) return;
    fs_ntest_start(g.id, g.smb, g.host, g.smb ? "" : g.share, g.user, g.pass, g.id[0] && !g.pw_typed && g.had_pw);
}

static void save(app_ctx_t *ctx) {
    if (!validate(ctx, 1)) return;
    if (dev_snapshot_active()) { shell_toast(ctx, "Snapshot mode: not saved", 0); close_form(); return; }
    char in[1024] = "", out[256];
    put_kv(in, sizeof(in), "id", g.id);
    put_kv(in, sizeof(in), "proto", g.smb ? "smb" : "ftp");
    put_kv(in, sizeof(in), "name", g.name);
    put_kv(in, sizeof(in), "host", g.host);
    put_kv(in, sizeof(in), "share", g.smb ? "" : g.share);   /* smb: always the root */
    put_kv(in, sizeof(in), "user", g.user);
    if (g.id[0] && !g.pw_typed) put_kv(in, sizeof(in), "keep_password", "1");
    else put_kv(in, sizeof(in), "password", g.pass);
    const char *args[] = {"save", NULL};
    int rc = nf_run(args, in, out, sizeof(out));
    volatile char *w = in;
    for (size_t i = 0; i < sizeof(in); ++i) w[i] = 0;
    if (rc != 0 || strncmp(out, "ok\t", 3) != 0) { shell_toast(ctx, rc < 0 ? nf_why("nobin") : "Couldn't save the server", 1); return; }
    char id[16];
    str_copy(id, sizeof(id), out + 3);
    id[strcspn(id, "\r\n")] = '\0';
    shell_toast(ctx, "Server saved", 0);
    close_form();
    fs_disc_close();   /* added from the nearby list: back to the saved servers */
    fs_rnet_enter();
    for (int i = 0; i < fs_rn_n; ++i) if (!strcmp(fs_rn_list[i].id, id)) fs_rn_sel = i;
}

static void forget(app_ctx_t *ctx) {
    if (!g.forget_arm) { g.forget_arm = 1; return; }
    if (dev_snapshot_active()) { shell_toast(ctx, "Snapshot mode: not changed", 0); close_form(); return; }
    const char *args[] = {"forget", g.id, NULL};
    char out[64];
    int rc = nf_run(args, NULL, out, sizeof(out));
    shell_toast(ctx, rc == 0 ? "Server forgotten" : "Couldn't forget the server", rc != 0);
    close_form();
    fs_rnet_enter();
}

void fs_form_action(app_ctx_t *ctx, input_action_t act) {
    if (fs_ntest_state() == NT_RUN) { if (act == ACT_BACK) fs_ntest_reset(); return; }   /* B stops the test */
    if (g.osk) {
        osk_event_t ev = osk_action(act);
        if (ev == OSK_NONE) return;
        if (ev == OSK_SUBMIT) {
            size_t cap;
            char *b = buf_of(g.osk, &cap);
            if (g.osk == F_PASS) {
                if (osk_text()[0] || !g.had_pw) { str_copy(g.pass, sizeof(g.pass), osk_text()); g.pw_typed = 1; }
            } else if (b) str_copy(b, cap, osk_text());
            changed();
            int left = g.miss & ~(1 << g.sel);
            if (left) g.sel = left & (1 << F_NAME) ? F_NAME : F_HOST;   /* the other marked field */
            else if (g.miss & (1 << g.sel)) {}   /* still empty: stay */
            else if (g.sel < F_PASS && g.sel != F_PROTO && !g.id[0]) g.sel = step(g.sel, 1);   /* adding: walk through the fields */
            else if (g.sel == F_PASS) g.sel = F_SAVE;
        }
        osk_reset();
        g.osk = 0;
        return;
    }
    int n = nfields();
    if (act == ACT_BACK) { close_form(); return; }
    if (act == ACT_UP)   { g.sel = step(g.sel, -1); g.forget_arm = 0; return; }
    if (act == ACT_DOWN) { g.sel = step(g.sel, 1); g.forget_arm = 0; return; }
    if ((act == ACT_LEFT || act == ACT_RIGHT) && g.sel == F_PROTO) { g.smb = !g.smb; changed(); return; }
    if ((act == ACT_LEFT || act == ACT_RIGHT) && g.sel >= F_SAVE) {   /* the key row: save | test | forget */
        int k = n - F_SAVE;
        g.sel = F_SAVE + (g.sel - F_SAVE + (act == ACT_RIGHT ? 1 : k - 1)) % k;
        g.forget_arm = 0;
        return;
    }
    if (act != ACT_CONFIRM) return;
    if (g.sel == F_PROTO) { g.smb = !g.smb; changed(); }
    else if (g.sel == F_SAVE) save(ctx);
    else if (g.sel == F_TEST) test(ctx);
    else if (g.sel == F_FORGET) forget(ctx);
    else open_osk(g.sel, NULL, 0);
}

const char *fs_form_hint(void) {
    if (g.osk) return osk_hint();
    if (fs_ntest_state() == NT_RUN) return "[B] Stop Test";
    if (g.sel == F_PROTO) return "[Left/Right] Change   [B] Cancel";
    if (g.sel == F_SAVE) return "[A] Save   [B] Cancel";
    if (g.sel == F_TEST) return fs_ntest_state() == NT_FAIL ? "[A] Retry   [B] Cancel"
                              : fs_ntest_state() == NT_OK ? "[A] Test Again   [B] Cancel" : "[A] Test   [B] Cancel";
    if (g.sel == F_FORGET) return g.forget_arm ? "[A] Forget Now   [B] Cancel" : "[A] Forget   [B] Cancel";
    return "[A] Edit   [B] Cancel";
}

static const char *const LABEL[] = {"Protocol", "Name", "Address", "Folder", "User", "Password"};

/* The form as words, for the new look (files_dots_net.c). */
int fs_form_view(fs_form_view_t *o) {
    memset(o, 0, sizeof(*o));
    for (int i = F_PROTO; i <= F_PASS; ++i) {
        if (hidden(i)) continue;
        fs_form_row_t *w = &o->row[o->n++];
        size_t cap;
        const char *b = i != F_PROTO && i != F_PASS ? buf_of(i, &cap) : NULL;
        w->label = LABEL[i];
        w->foc = g.sel == i;
        w->need = b && !b[0] && (g.miss & (1 << i));
        w->quiet = b && !b[0] && !w->need;
        str_copy(w->v, sizeof(w->v), i == F_PROTO ? (g.smb ? "SMB: Windows, Mac, NAS" : "FTP: plain, local network only")
                 : i == F_PASS ? (g.pw_typed ? (g.pass[0] ? "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2" : "None") : g.had_pw ? "Saved, encrypted" : "None")
                 : b[0] ? b : i == F_NAME || i == F_HOST ? "Required" : i == F_SHARE ? "Login folder" : "Guest, anonymous");
    }
    o->key = g.sel >= F_SAVE ? g.sel - F_SAVE : -1;
    o->nkeys = nfields() - F_SAVE;
    o->arm = g.forget_arm;
    o->edit = g.id[0] != 0;
    return g.osk != 0;
}

void fs_form_render(app_ctx_t *ctx, SDL_Renderer *r) {
    const theme_t *th = app_theme(ctx); font_ctx_t *f = app_font(ctx);
    pm_t P = fs_pm();
    const ui_metrics_t *m = ui_m();
    int hdr = P.c ? 84 : 80, kh = P.kh, pw = P.pw, px = (SCREEN_W - pw) / 2;
    int room = KB_CONTENT_H - TOPBAR_H - 16 - hdr - 16 - kh - P.pad;   /* keep the panel between the bands */
    int rh = P.c ? m->row_h_sm : 52;
    int nrows = g.smb ? 5 : 6;
    if (nrows * rh > room) rh = room / nrows;
    int ph = hdr + nrows * rh + 16 + kh + P.pad;
    int py = TOPBAR_H + (KB_CONTENT_H - TOPBAR_H - ph) / 2;
    kb_panel(r, th, px, py, pw, ph);
    int x = px + P.pad, iw = pw - 2 * P.pad;
    const char *title = g.id[0] ? "Edit server" : "Add server";
    font_draw(f, r, title, x, kb_ty(py + hdr / 2, P.t), P.t, FONT_SEMIBOLD, th->text);
    int ts = fs_ntest_state();
    if (ts != NT_IDLE) {   /* the test's status, right of the title */
        int tw = font_measure(f, title, P.t, FONT_SEMIBOLD) + 32, sw = iw - tw;
        const char *st = fs_ntest_text();
        int w = font_measure(f, st, P.s, FONT_SEMIBOLD);
        SDL_Color c = ts == NT_OK ? th->esc_ink : ts == NT_FAIL ? th->danger_ink : th->muted;
        font_draw_ellipsis(f, r, st, x + tw + (w < sw ? sw - w : 0), kb_ty(py + hdr / 2, P.s), sw, P.s, FONT_SEMIBOLD, c);
    }
    static const char *lbl[] = {"Protocol", "Name", "Address", "Folder", "User", "Password"};
    int y = py + hdr - rh, lw = P.c ? 230 : 170;
    for (int i = F_PROTO; i <= F_PASS; ++i) {
        if (hidden(i)) continue;
        y += rh;
        int foc = (g.sel == i) && !g.osk, cy = y + rh / 2;
        kb_list_row(r, th, px + 16, y, pw - 32, rh - 6, foc);
        SDL_Color fg = kb_row_fg(th, foc), mu = kb_row_muted(th, foc);
        int ty = kb_ty(cy - 3, P.p);
        font_draw(f, r, lbl[i], x, ty, P.p, FONT_MEDIUM, mu);
        char v[200];
        if (i == F_PROTO) snprintf(v, sizeof(v), g.smb ? "SMB  \xC2\xB7  Windows, Mac, NAS" : "FTP  \xC2\xB7  plain, local network only");
        else if (i == F_PASS) snprintf(v, sizeof(v), "%s", g.pw_typed ? (g.pass[0] ? "\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2" : "None")
                                                     : g.had_pw ? "Saved \xC2\xB7 encrypted" : "None");
        else {
            size_t cap;
            const char *b = buf_of(i, &cap);
            snprintf(v, sizeof(v), "%s", b && b[0] ? b : g.miss & (1 << i) ? "Required"
                                       : i == F_NAME || i == F_HOST ? "Required"
                                       : i == F_SHARE ? "Login folder" : "Guest / anonymous");
        }
        int empty = i != F_PROTO && i != F_PASS && !buf_of(i, &(size_t){0})[0];
        int need = (g.miss & (1 << i)) && !buf_of(i, &(size_t){0})[0];   /* marked by save / test */
        font_draw_ellipsis(f, r, v, x + lw, ty, iw - lw, P.p, FONT_SEMIBOLD, need && !(P.c && foc) ? th->danger_ink : empty ? mu : fg);
    }
    int ky = py + ph - P.pad - kh, kw = P.c ? 200 : 170, tw = P.c ? 280 : 240, kp = P.p;
    SDL_Color lg = kb_key(r, th, x, ky, kw, kh, KEY_PRI, g.sel == F_SAVE && !g.osk);
    font_draw_center(f, r, "Save", x + kw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    int tx = x + kw + 16;
    lg = kb_key(r, th, tx, ky, tw, kh, KEY_ALPHA, g.sel == F_TEST && !g.osk);
    font_draw_center(f, r, fs_ntest_state() == NT_RUN ? "Testing\xE2\x80\xA6" : "Test connection", tx + tw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    if (g.id[0]) {
        int fx = tx + tw + 16, fw = x + iw - fx;
        lg = kb_key(r, th, fx, ky, fw, kh, KEY_DNG, g.sel == F_FORGET && !g.osk);
        font_draw_center(f, r, g.forget_arm ? "Press again to forget" : "Forget server", fx + fw / 2, kb_ty(ky + kh / 2, kp), kp, FONT_SEMIBOLD, lg);
    }
    if (g.osk) osk_draw(ctx, r);
}
