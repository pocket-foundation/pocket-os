/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Reader text model: one chapter = one UTF-8 byte string. Blocks end with
 * '\n'; a block may start with a kind byte; inline control bytes switch
 * emphasis. Every block opens with emphasis off and closes it again, so a
 * line can be laid out from its block start alone. Offsets into this string
 * are the stable resume positions (independent of font size). */
#include <stddef.h>
#include <stdint.h>

enum {
    ET_BOLD_ON = 0x01, ET_BOLD_OFF = 0x02, ET_IT_ON = 0x03, ET_IT_OFF = 0x04,
    ET_BR = 0x0B,                         /* forced line break inside a block */
    ET_H1 = 0x11, ET_H2 = 0x12, ET_H3 = 0x13,
    ET_RULE = 0x14,                       /* <hr>: drawn as a short centred rule */
    ET_IMAGE = 0x15,                      /* image placeholder line */
};

/* Block kinds as used by the layout. */
enum { EK_P = 0, EK_H1, EK_H2, EK_H3, EK_RULE, EK_IMAGE };

typedef struct { char *text; size_t len; } et_chapter_t;

/* XHTML -> text model (ebook_html.c). Returns 0 and a malloc'd text (free it
 * with free()); the result is never larger than 2 * n + 64 bytes. */
int et_from_xhtml(const char *xhtml, size_t n, et_chapter_t *out);
/* A one-block chapter holding a muted notice (e.g. a refused chapter). */
int et_notice(const char *msg, et_chapter_t *out);
