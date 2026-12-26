/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The one open page-image document (comic archive or PDF). It is always read as
 * one continuous strip (user decision 2026-12-22; ebook_strip.h scrolls and
 * draws it). Pages are decoded / rendered on the page worker (core/job1.h). */
#include "domains/ebook/ebook_pdf.h"

#include <SDL.h>

typedef enum { PD_NONE = 0, PD_COMIC, PD_PDF } pd_kind_t;

pd_kind_t pd_kind_of(const char *path);   /* by extension; PD_NONE otherwise */
int       pd_open(const char *path);      /* 0 ok; resumes place and zoom */
void      pd_close(void);                 /* saves the position, stops the worker */
int       pd_is_open(void);
pd_kind_t pd_kind(void);

int  pd_pages(void);
int  pd_page(void);                       /* at the screen centre */
void pd_goto(int page);
void pd_goto_off(int page, int off);      /* off: 0..9999 of the page height at the screen top */
int  pd_permille(void);
void pd_save(void);
void pd_set_zoom(int idx);                /* sv_zoom_pct() step; kept per book */

/* Main thread, every render: viewport height, finished pages, next job. */
void pd_pump(int vh);

const pf_toc_t *pd_toc(int *n);           /* PDF outline, NULL for comics */
