/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* cheat_store.c <-> cheat_store_io.c only. */
#include "domains/games/cheat_store.h"

enum { CS_SRC_AUTO = 0, CS_SRC_PICK, CS_SRC_NONE };

typedef struct {
    int  active, loaded, supported, has_db, db_card, matched, dirty;
    char base[224], tag[16], sys[24], stem[160];
    char path[512];              /* the game file, for the disc id (psp) */
    int  src;                    /* CS_SRC_*: auto, an explicit built-in pick, or none */
    char picked[CDB_NAME];       /* source=builtin:<name> */
    char file[CDB_NAME];         /* built-in file in use ("" none) */
    int  user;                   /* the list came from an SD-card .cht */
    int  start, ask;             /* per game, both 1 unless switched off */
    int  trying;                 /* frames until a start with cheats counts as survived, 0 = not watched */
    int  warn, codes;            /* global (cheats.conf) */
    cs_entry_t *e;
    int  n, cap, total, file_entries;
    cdb_row_t cand[CS_CANDS];
    int  ncand;
    char *pending_on;            /* on= lines from the state file until the list exists */
    char start_msg[64];
} cs_session_t;

extern cs_session_t g_cheat_session;
#define S g_cheat_session

int  cs_parse(const char *buf, int from);
void cs_apply_on_line(const char *v);
int  cs_read_user_file(void);    /* 1 = an SD-card .cht was parsed */
void cs_read_mine(void);
void cs_write_mine(void);
void cs_read_state(void);
void cs_begin_on(void);          /* game start with cheats remembered as on */
void cs_try_end(void);
void cs_read_conf(void);
void cs_write_conf(void);
