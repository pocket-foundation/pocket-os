/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Tolerant pull tokenizer for EPUB XML / XHTML (container, OPF, NCX, nav,
 * chapters). Never allocates; malformed markup degrades to text or EOF.
 * Comments, PIs and DOCTYPEs are skipped; CDATA is returned as raw text. */
#include <stddef.h>

typedef enum { EX_EOF = 0, EX_TEXT, EX_OPEN, EX_CLOSE, EX_SELF } ex_kind_t;

typedef struct {
    const char *p, *end;
    ex_kind_t   kind;
    const char *name;  int name_len;   /* tag name (with any prefix) */
    const char *attrs; int attrs_len;  /* raw attribute text of a tag */
    const char *text;  int text_len;   /* raw (undecoded) text */
    int         raw;                   /* text came from CDATA: no entities */
} ex_t;

void      ex_init(ex_t *x, const char *buf, size_t len);
ex_kind_t ex_next(ex_t *x);
/* Case-insensitive match of the tag's local name (prefix "dc:" etc. ignored). */
int       ex_is(const ex_t *x, const char *local);
/* Decoded attribute value by local name (prefix ignored); 1 when found. */
int       ex_attr(const ex_t *x, const char *local, char *out, size_t cap);
/* Skips everything up to and including the close tag of `local`. */
void      ex_skip_element(ex_t *x, const char *local);
/* Decodes entities of s[0..n) into out (always NUL-terminated); returns the
 * output length. Unknown entities are kept literally. */
size_t    ex_decode(const char *s, size_t n, char *out, size_t cap);
/* UTF-8 encodes cp into out (4 bytes room); returns bytes written. */
int       ex_utf8(unsigned cp, char *out);
