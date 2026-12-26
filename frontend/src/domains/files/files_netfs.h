/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Files -> network: the pocket-netfs helper (daemons/pocket-netfs, Rust).
 * The UI never speaks SMB or FTP itself: it starts one pocket-netfs
 * subcommand per user action and reads tab-separated lines from its stdout.
 * Nothing runs unless the user asked: no polling, and discovery of servers on
 * the network (files_rnet_disc.c) only runs when the user starts a search.
 *
 * Saved places live in <card>/.pocketos/netfs.conf ($POCKET_NETFS_CONF), which
 * the UI only reads; pocket-netfs writes it and keeps the passwords encrypted
 * (the UI passes a typed password once, on stdin, and never stores it). */
#include "core/screen.h"
#include <stddef.h>
#include <sys/types.h>

#define NF_MAX_SERVERS 16

typedef struct {
    char id[16], proto[8], name[64], host[128], share[160], user[64];
    int  has_pw;
} nf_server_t;

const char *nf_bin(void);                     /* NULL: not part of this build */
void nf_conf_path(char *out, size_t cap);     /* also exported as POCKET_NETFS_CONF */
int  nf_load(nf_server_t *out, int max);      /* reads the saved list */
const nf_server_t *nf_find(const char *id);   /* from the last nf_load(); NULL if gone */

/* Spawns pocket-netfs with stdin / stdout pipes (parent ends close-on-exec,
 * stderr to the log). -1 on failure. */
pid_t nf_spawn(const char *const *args, int *to_child, int *from_child);
/* Runs to the end: writes `input` to stdin, collects stdout (NUL-terminated,
 * truncated to cap). Returns the exit code (-1 = could not start). */
int  nf_run(const char *const *args, const char *input, char *out, size_t cap);

/* One background job at a time (listing a folder, starting a stream, a share
 * list, a discovery). The worker wakes the main loop when it is done.
 *   NF_JOB_PLAIN  run to the end (stdin closed at once)
 *   NF_JOB_SERVE  done at the first line, the process keeps running (nf_job_take_bridge)
 *   NF_JOB_INPUT  like PLAIN, `input` written to stdin first (passwords: never argv)
 *   NF_JOB_LINES  like INPUT, and the main loop is woken at every new line (nf_job_read)
 * Returns a ticket (non-zero); a later start replaces the job, so owners
 * compare their ticket with nf_job_ticket() before taking a result. */
enum { NF_JOB_PLAIN = 0, NF_JOB_SERVE = 1, NF_JOB_INPUT = 2, NF_JOB_LINES = 3 };
unsigned nf_job_start(const char *const *args, int mode, const char *input);
unsigned nf_job_ticket(void);                 /* current job's ticket, 0 = none */
/* Copies the whole lines from byte `off` of the current job's stdout so far
 * (NUL-terminated, at most cap - 1 bytes); returns the bytes copied. */
size_t nf_job_read(size_t off, char *out, size_t cap);
void nf_job_drop(void);                       /* kills a running job */
int  nf_job_busy(void);
/* 1 when the current job finished: *text = its stdout (valid until the next
 * start / drop), *code = exit code (serve: -1, still running). */
int  nf_job_result(const char **text, int *code);
/* serve: keep the running bridge (its stdin is held open; closing it stops it). */
void nf_job_take_bridge(void);
void nf_bridge_stop(void);

/* "auth" -> "Wrong user name or password", .... */
const char *nf_why(const char *code);

/* files_rnet.c state, read by files_rnet_draw.c / files_rnet_form.c. */
extern nf_server_t fs_rn_list[NF_MAX_SERVERS];
extern int fs_rn_n, fs_rn_sel;          /* fs_rn_sel == fs_rn_n: "find on this network", + 1: "add server" */
int  fs_rn_wifi_ok(void);

/* files_rnet_disc.c: the nearby list (one row per host and protocol). */
#define NF_MAX_FOUND 32
enum { DISC_OFF = 0, DISC_SEARCH, DISC_DONE, DISC_FAIL };
typedef struct { char proto[8], ip[16], name[64], kind[12]; int port; } nf_found_t;
extern nf_found_t fs_dc_list[NF_MAX_FOUND];
extern int  fs_dc_n, fs_dc_sel, fs_dc_state, fs_dc_key;   /* key: empty result, 0 search again / 1 add by address */
extern char fs_dc_why[128];
/* Rows: one per host (by address); a host that answers smb and ftp is one row
 * whose A asks which (fs_dc_ask = that row, fs_dc_ask_key 0 smb / 1 ftp). */
extern int  fs_dc_nrows, fs_dc_ask, fs_dc_ask_key;
int  fs_disc_row(int row, int *ftp);           /* entry index for the row (smb first); *ftp: its ftp entry or -1 */
int  fs_disc_rows(void);                       /* host rows, + "search again" when done */
int  fs_disc_saved(const nf_found_t *f);      /* index in fs_rn_list, -1 = not saved */


/* files_rnet_test.c: "test connection" in the add form (pocket-netfs test,
 * the typed values on stdin, nothing saved). One status line for the form. */
enum { NT_IDLE = 0, NT_RUN, NT_OK, NT_FAIL };
void fs_ntest_start(const char *id, int smb, const char *host, const char *share, const char *user,
                    const char *pass, int keep);
void fs_ntest_reset(void);                    /* stops a running test (SIGTERM), clears the line */
int  fs_ntest_state(void);                    /* NT_* */
const char *fs_ntest_text(void);              /* "testing connection...", "connected . 12 items in media", ... */
void fs_ntest_tick(void);
