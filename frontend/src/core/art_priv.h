/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

/* Private to core/art_*.c: the pocket-scraper child process helper, the short
 * command slot and the shared state of the art job. */

#include "core/art_job.h"
#include "core/art_cmd.h"

#include <SDL.h>
#include <sys/types.h>

typedef struct {
    pid_t  pid;
    int    fd;
    char   line[1024];
    size_t len;
    int    exit;          /* exit code once reaped (130 = by a signal) */
    Uint32 term_at;       /* SIGTERM / SIGINT sent (SIGKILL after 8 s) */
} art_proc_t;

typedef void (*art_line_fn)(char *line, void *user);

const char *art_proc_bin(void);
/* argv[0] is replaced by the binary; --progress-fd 3 and the roots are appended. */
int  art_proc_spawn(art_proc_t *p, const char *const *args, char *err, size_t cap);
/* Drains at most 16 reads; returns 1 when the child has exited (p->exit set). */
int  art_proc_poll(art_proc_t *p, art_line_fn fn, void *user);
int  art_proc_alive(const art_proc_t *p);
void art_proc_signal(art_proc_t *p, int sig);
/* Signal, wait up to `ms`, then SIGKILL; reaps. */
void art_proc_stop_wait(art_proc_t *p, int sig, int ms);


/* Shared state (art_job.c) and the parsers that fill it (art_job_parse.c). */
extern art_status_t  g_art_st;
extern art_summary_t g_art_sum;
void art_parse_job_line(char *line);        /* run progress lines -> g_art_st */
void art_parse_status_line(char *line);     /* status lines -> g_art_sum (staging) */
void art_status_begin(void);
void art_status_commit(void);
void art_summary_load_file(void);           /* summary.tsv -> g_art_sum */
int  art_card_path(char *out, size_t cap, const char *file);   /* <root0>/../ES-DE/.pocket-scraper/<file> */
void art_toast(const char *msg);            /* queue one toast */
/* art_job.c: called by the parser on `start` / `result` lines. */
void art_job_note_result(int found);
/* art_cmd.c, driven by art_job_tick: 1 = the slot needs the batch stopped first. */
int  art_cmd_tick(int job_alive);
int  art_cmd_status_running(void);
/* art_job_text.c: finish / stop toasts for the kind of job that ran. */
void art_text_done(char *out, size_t cap);
void art_text_stopped(char *out, size_t cap);
/* art_one.c, driven by art_job_tick. */
void art_one_tick(void);
/* art_fake.c */
void art_fake_init(void);
void art_fake_cmd(int tag, const char *const *args, char **out, size_t *len, int *code);
