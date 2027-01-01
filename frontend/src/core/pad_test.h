/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The pipe from pocket-inputd to "Check the controls" (daemons/pocket-inputd/pad_test.h has the lines it writes). While it
 * is open no button reaches the rest of the UI; closed, or with this process gone, everything works as always. */

typedef struct { char kind; char name[12]; int v[4]; } pad_test_ev_t;   /* kind: d u h w s; tests also @ (v[0] ms go by) */

int  pad_test_open(void);      /* 0 = there is none (desktop): buttons arrive as actions */
void pad_test_close(void);
int  pad_test_active(void);
int  pad_test_fd(void);        /* for the idle wait; -1 = not open */
int  pad_test_next(pad_test_ev_t *e);   /* 1 = got one; never waits */
