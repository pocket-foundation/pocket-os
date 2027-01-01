/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* Files -> network: the saved-server list, connecting, remote listings (in the
 * same rows as the card), opening a remote file (video streams through the
 * pocket-netfs bridge; songs, books and pictures are fetched quietly into a
 * cache folder, files_rpics.c) and the Wi-Fi gate. Everything starts from a key press:
 * no background listing; "find on this network" (files_rnet_disc.c) searches
 * only when picked. Drawing: files_rnet_draw.c. */
#include "domains/files/files_dots.h"
#include "domains/files/files_netfs.h"
#include "domains/media/media_session.h"
#include "core/open_request.h"
#include "core/prefs.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int  fs_remote;
char fs_remote_id[16];
int  fs_clip_remote;
char fs_clip_srv[16];

nf_server_t fs_rn_list[NF_MAX_SERVERS];
int fs_rn_n, fs_rn_sel;
static int  g_job;                              /* 0 none, 1 listing, 2 stream start */
static unsigned g_ticket;                       /* nf_job ticket of g_job */
static int  g_loading;
static char g_err[128], g_keep[FS_NAME], g_ls_path[MAX_P];

int fs_rn_wifi_ok(void) {
    if (sys_hw_is_handheld()) return sys_hw_wifi_state() == 1;
    const char *f = getenv("POCKET_NET_FAKE");   /* desktop preview, like the top bar glyph */
    return !(f && (!strcmp(f, "off") || !strcmp(f, "nohw")));
}

void fs_rnet_enter(void) {
    fs_rn_n = nf_load(fs_rn_list, NF_MAX_SERVERS);
    if (fs_rn_sel > fs_rn_n + 1) fs_rn_sel = fs_rn_n + 1;
}

int fs_rnet_at_shares(void) {
    if (!fs_remote || strcmp(fs_cwd, "/") != 0) return 0;
    const nf_server_t *s = nf_find(fs_remote_id);
    return s && !strcmp(s->proto, "smb") && !s->share[0];
}

void fs_form_wifi(app_ctx_t *ctx) {
    open_request_set(DOMAIN_SETTINGS, "wifi", NULL);   /* settings on_enter opens network -> wi-fi */
    shell_push(ctx, DOMAIN_SETTINGS);
}

void fs_rnet_connect(int i) {
    const nf_server_t *s = &fs_rn_list[i];
    fs_remote = 1;
    str_copy(fs_remote_id, sizeof(fs_remote_id), s->id);
    str_copy(fs_drive_root, sizeof(fs_drive_root), "/");
    str_copy(fs_drive_name, sizeof(fs_drive_name), s->name);
    str_copy(fs_cwd, sizeof(fs_cwd), "/");
    fs_lvl = LVL_BROWSE; fs_sel = 0; fs_sheet = SHEET_NONE;
    fs_clear_sel(); fs_count = 0;
    fs_rnet_list("/", NULL);
}

int fs_rnet_action(app_ctx_t *ctx, input_action_t act) {
    if (!nf_bin()) return act == ACT_CONFIRM;
    if (!fs_rn_wifi_ok()) {
        if (act == ACT_CONFIRM) { fs_form_wifi(ctx); return 1; }
        return act == ACT_UP || act == ACT_DOWN;
    }
    int n = fs_rn_n + 2;   /* + "find on this network", "add server" */
    if (act == ACT_UP)   { fs_rn_sel = (fs_rn_sel + n - 1) % n; return 1; }
    if (act == ACT_DOWN) { fs_rn_sel = (fs_rn_sel + 1) % n; return 1; }
    if (ui_dots() && fs_rn_n == 0) {   /* no list yet: one page, A looks for servers, X adds one by its address */
        if (act == ACT_CTX) { fs_form_open(NULL); return 1; }
        fs_rn_sel = 0;
    }
    if (act == ACT_CTX && fs_rn_sel < fs_rn_n) { fs_form_open(fs_rn_list[fs_rn_sel].id); return 1; }
    if (act != ACT_CONFIRM) return 0;
    if (fs_rn_sel == fs_rn_n) fs_disc_start();
    else if (fs_rn_sel > fs_rn_n) {
        if (fs_rn_n >= NF_MAX_SERVERS) { shell_toast(ctx, "The list is full: forget a server first", 1); return 1; }
        fs_form_open(NULL);
    } else fs_rnet_connect(fs_rn_sel);
    return 1;
}

const char *fs_rnet_hint(void) {
    if (!nf_bin()) return "[L1/R1] Tab   [B] Back";
    if (!fs_rn_wifi_ok()) return "[L1/R1] Tab   [A] Wi-Fi Settings   [B] Back";
    if (fs_disc_on()) return fs_disc_hint();
    if (fs_rn_sel == fs_rn_n) return "[L1/R1] Tab   [A] Search   [B] Back";
    if (fs_rn_sel > fs_rn_n) return "[L1/R1] Tab   [A] Add Server   [B] Back";
    return "[L1/R1] Tab   [A] Connect   [X] Edit   [B] Back";
}

void fs_rnet_list(const char *path, const char *keep) {
    str_copy(g_ls_path, sizeof(g_ls_path), path);
    str_copy(g_keep, sizeof(g_keep), keep ? keep : "");
    g_err[0] = '\0';
    g_loading = 1;
    const char *args[] = {"ls", fs_remote_id, g_ls_path, NULL};
    g_ticket = nf_job_start(args, NF_JOB_PLAIN, NULL);
    g_job = 1;
}

int fs_rnet_loading(void) { return fs_remote && g_loading; }
const char *fs_rnet_error(void) { return fs_remote && g_err[0] ? g_err : NULL; }

void fs_rnet_leave(void) {
    if (g_job == 1) { nf_job_drop(); g_job = 0; }
    fs_rpics_stop();   /* a picture session or a song / book still arriving */
    g_loading = 0; g_err[0] = '\0';
    fs_remote = 0;
    fs_count = 0;
    fs_rnet_enter();
}

static int split(char *line, char **f, int max) {
    int n = 0;
    for (char *p = line; n < max;) {
        f[n++] = p;
        char *t = strchr(p, '\t');
        if (!t) break;
        *t = '\0'; p = t + 1;
    }
    return n;
}

static void apply_listing(const char *text, int code) {
    g_loading = 0;
    if (!fs_remote || strcmp(g_ls_path, fs_cwd) != 0) return;   /* left that folder meanwhile */
    fs_list_reset(g_ls_path);
    int hidden = prefs_get()->show_hidden, ok = 0;
    const char *p = text;
    while (p && *p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[FS_NAME + 96];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len); line[len] = '\0';
        p = nl ? nl + 1 : NULL;
        char *f[6];
        int n = split(line, f, 6);
        if (!strcmp(f[0], "ok")) ok = 1;
        else if (!strcmp(f[0], "err") && n >= 2) str_copy(g_err, sizeof(g_err), nf_why(f[1]));
        else if (!strcmp(f[0], "e") && n >= 5) {
            const char *name = f[4];
            if (!name[0] || !strncmp(name, ".pocketos-part-", 15) || (!hidden && name[0] == '.')) continue;
            f_entry_t *e = fs_push_entry();
            if (!e) break;
            str_copy(e->name, sizeof(e->name), name);
            e->is_dir = f[1][0] == 'd';
            e->kind = fs_classify(e->name, e->is_dir);
            e->size = (off_t)strtoll(f[2], NULL, 10);
            e->mtime = (time_t)strtoll(f[3], NULL, 10);
            e->writable = 1; e->statd = 1;
        }
    }
    if (!ok && !g_err[0]) str_copy(g_err, sizeof(g_err), nf_why(code == 0 ? NULL : "lost"));
    if (g_err[0]) { fs_count = 0; return; }
    fs_list_finish(g_keep);
}

void fs_rnet_tick(app_ctx_t *ctx) {
    const char *text = NULL;
    int code = 0;
    fs_disc_tick(ctx);
    fs_ntest_tick();
    fs_rpics_tick(ctx);
    if (g_job && nf_job_ticket() != g_ticket) { g_job = 0; g_loading = 0; }   /* replaced by another job */
    if (!g_job || !nf_job_result(&text, &code)) return;
    int job = g_job;
    g_job = 0;
    if (job == 1) { apply_listing(text, code); nf_job_drop(); return; }
    char line[1024];
    str_copy(line, sizeof(line), text);
    line[strcspn(line, "\n")] = '\0';
    char *f[4];
    int n = split(line, f, 4);
    if (!strcmp(f[0], "url") && n >= 2) {
        char url[1400];   /* percent-encoded: the player's URL parsers refuse raw spaces */
        str_copy(url, sizeof(url), f[1]);
        nf_job_take_bridge();
        nf_job_drop();
        media_video_play_file(url);
        media_session_set_from_browse(0);
        media_session_set_browse(0);
        shell_push(ctx, DOMAIN_MEDIA);
        return;
    }
    nf_job_drop();
    shell_toast(ctx, n >= 2 && !strcmp(f[0], "err") ? nf_why(f[1]) : nf_why(NULL), 1);
}

int fs_rnet_browse_action(app_ctx_t *ctx, input_action_t act) {
    (void)ctx;
    if (act == ACT_CONFIRM && !g_loading && g_err[0]) { fs_rnet_list(fs_cwd, NULL); return 1; }
    return 0;
}

void fs_rnet_open(app_ctx_t *ctx) {
    if (fs_count <= 0) return;
    const f_entry_t *e = &fs_entries[fs_sel];
    char rp[MAX_P];
    fs_jpath(rp, sizeof(rp), fs_cwd, e->name);
    if (!rp[0]) return;
    if (e->kind == KIND_VIDEO) {
        const char *args[] = {"serve", fs_remote_id, rp, NULL};
        nf_bridge_stop();   /* one stream at a time */
        g_ticket = nf_job_start(args, NF_JOB_SERVE, NULL);
        g_job = 2;
        shell_toast(ctx, "Opening the video\xE2\x80\xA6", 0);
        return;
    }
    int photo = e->kind == KIND_IMAGE && open_is_photo(e->name);
    if (e->kind == KIND_TEXT || (e->kind == KIND_BOOK && !fs_reader_opens(e->name))) {
        char m[96];
        snprintf(m, sizeof(m), "PocketOS can't open .%.40s files", fs_fext(e->name));
        shell_toast(ctx, m, 1);
        return;
    }
    if (e->kind != KIND_AUDIO && e->kind != KIND_BOOK && !photo) {
        shell_toast(ctx, e->kind == KIND_ROM ? "Copy games to the card to play them" : "Copy it to the card to open it", 1);
        return;
    }
    fs_rnet_open_file(ctx, e);   /* files_rpics.c: no transfer panel */
}
