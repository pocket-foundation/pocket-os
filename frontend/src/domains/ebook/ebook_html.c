/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
/* XHTML chapter -> reader text model (ebook_text.h). No CSS: block tags make
 * paragraphs, h1-h6 headings, b/strong and i/em/cite emphasis, br line
 * breaks, li bullets, hr a rule. Images become one muted placeholder line.
 * script / style / head / svg / math content is skipped. */
#include "domains/ebook/ebook_text.h"
#include "domains/ebook/ebook_xml.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    char  *b; size_t len, cap;
    int    has;          /* current block has visible text */
    int    kind;         /* ET_H1.. or 0 for a paragraph */
    int    space;        /* collapsed whitespace pending */
    int    bold, it;     /* nesting depth */
    int    eb, ei;       /* emitted state inside the current block */
    int    pre, bullet, last_img;
} hb_t;

static void put(hb_t *h, char c) { if (h->len + 1 < h->cap) h->b[h->len++] = c; }

static void put_s(hb_t *h, const char *s) { while (*s) put(h, *s++); }

static void block_end(hb_t *h) {
    if (h->has) {
        if (h->eb) put(h, ET_BOLD_OFF);
        if (h->ei) put(h, ET_IT_OFF);
        put(h, '\n');
        h->last_img = 0;
    }
    h->has = h->space = h->eb = h->ei = 0;
}

static void block_begin(hb_t *h) {
    if (h->has) return;
    h->has = 1;
    if (h->kind) put(h, (char)h->kind);
    if (h->bullet) { put_s(h, "\xE2\x80\xA2 "); h->bullet = 0; }
    if (h->bold) { put(h, ET_BOLD_ON); h->eb = 1; }
    if (h->it) { put(h, ET_IT_ON); h->ei = 1; }
}

static void style(hb_t *h) {   /* sync emitted emphasis with the nesting depth */
    if (!h->has) return;
    if (h->space && ((h->bold > 0) != h->eb || (h->it > 0) != h->ei)) { put(h, ' '); h->space = 0; }
    if ((h->bold > 0) != h->eb) { h->eb = h->bold > 0; put(h, h->eb ? ET_BOLD_ON : ET_BOLD_OFF); }
    if ((h->it > 0) != h->ei) { h->ei = h->it > 0; put(h, h->ei ? ET_IT_ON : ET_IT_OFF); }
}

static void text(hb_t *h, const char *s, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        if (h->pre && c == '\n') { if (h->has) put(h, ET_BR); continue; }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f') {
            if (h->pre) { block_begin(h); put(h, ' '); } else h->space = 1;
            continue;
        }
        if (c < 0x20 || c == 0x7F) continue;
        if (c == 0xC2 && i + 1 < n && (unsigned char)s[i + 1] == 0xAD) { ++i; continue; }   /* soft hyphen */
        int fresh = !h->has;
        block_begin(h);
        if (h->space && !fresh) put(h, ' ');
        h->space = 0;
        put(h, (char)c);
    }
}

static void text_token(hb_t *h, const ex_t *x) {
    if (x->raw) { text(h, x->text, (size_t)x->text_len); return; }
    char tmp[1100];
    const char *p = x->text, *end = x->text + x->text_len;
    while (p < end) {
        const char *ce = (end - p > 1024) ? p + 1024 : end;
        if (ce < end) {   /* never split an entity across chunks */
            const char *amp = NULL;
            for (const char *q = ce - 1; q >= p && q > ce - 14; --q) {
                if (*q == ';') break;
                if (*q == '&') { amp = q; break; }
            }
            if (amp && amp > p) ce = amp;
        }
        size_t o = ex_decode(p, (size_t)(ce - p), tmp, sizeof(tmp));
        text(h, tmp, o);
        p = ce;
    }
}

static int is_any(const ex_t *x, const char *const *names) {
    for (; *names; ++names) if (ex_is(x, *names)) return 1;
    return 0;
}

static const char *const BLOCKS[] = {"p", "div", "li", "blockquote", "section", "article", "header",
    "footer", "aside", "nav", "figure", "figcaption", "table", "tr", "dt", "dd", "ul", "ol", "dl",
    "center", "address", "body", "main", "caption", NULL};
static const char *const SKIP[] = {"head", "script", "style", "title", "noscript", "math", "template",
    "iframe", "object", "audio", "video", NULL};
static const char *const BOLD[] = {"b", "strong", "th", NULL};
static const char *const ITAL[] = {"i", "em", "cite", "dfn", "var", NULL};

static void image(hb_t *h) {
    if (h->last_img) return;
    block_end(h);
    int k = h->kind; h->kind = ET_IMAGE;
    block_begin(h);
    put_s(h, "image");
    block_end(h);
    h->kind = k;
    h->last_img = 1;
}

static void tag(hb_t *h, ex_t *x) {
    ex_kind_t k = x->kind;
    int open = (k == EX_OPEN), close = (k == EX_CLOSE);
    if (open && is_any(x, SKIP)) {
        char nm[24];
        const char *c = memchr(x->name, ':', (size_t)x->name_len);
        const char *ln = c ? c + 1 : x->name;
        size_t l = (size_t)(x->name + x->name_len - ln);
        if (l >= sizeof(nm)) l = sizeof(nm) - 1;
        memcpy(nm, ln, l); nm[l] = '\0';
        ex_skip_element(x, nm);
        return;
    }
    if (x->name_len == 2 && (x->name[0] == 'h' || x->name[0] == 'H') && x->name[1] >= '1' && x->name[1] <= '6') {
        block_end(h);
        int lvl = x->name[1] - '0';
        h->kind = open ? (lvl <= 2 ? (lvl == 1 ? ET_H1 : ET_H2) : ET_H3) : 0;
        return;
    }
    if (ex_is(x, "br")) { if (h->has) { put(h, ET_BR); h->space = 0; } return; }
    if (ex_is(x, "hr")) {
        block_end(h);
        int kk = h->kind; h->kind = ET_RULE;
        block_begin(h); put(h, '-'); block_end(h);
        h->kind = kk;
        return;
    }
    if (ex_is(x, "img") || ex_is(x, "image")) { image(h); return; }
    if (open && ex_is(x, "svg")) { image(h); ex_skip_element(x, "svg"); return; }
    if (ex_is(x, "pre")) { block_end(h); h->pre += open ? 1 : (close && h->pre > 0) ? -1 : 0; return; }
    if (ex_is(x, "td")) { if (open && h->has) h->space = 1; return; }
    if (is_any(x, BLOCKS)) {
        block_end(h);
        if (open && ex_is(x, "li")) h->bullet = 1;
        return;
    }
    if (k == EX_SELF) return;
    if (is_any(x, BOLD)) { h->bold += open ? 1 : (h->bold > 0 ? -1 : 0); style(h); }
    else if (is_any(x, ITAL)) { h->it += open ? 1 : (h->it > 0 ? -1 : 0); style(h); }
}

int et_from_xhtml(const char *xhtml, size_t n, et_chapter_t *out) {
    out->text = NULL; out->len = 0;
    hb_t h; memset(&h, 0, sizeof(h));
    h.cap = 2 * n + 64;
    h.b = malloc(h.cap);
    if (!h.b) return -1;
    ex_t x; ex_init(&x, xhtml, n);
    /* only the body is content; files without <body> are read whole */
    const char *body = NULL;
    for (const char *p = xhtml; p + 5 <= xhtml + n && !body; ++p)
        if (p[0] == '<' && (p[1] | 0x20) == 'b' && (p[2] | 0x20) == 'o' && (p[3] | 0x20) == 'd' && (p[4] | 0x20) == 'y') body = p;
    if (body) ex_init(&x, body, (size_t)(xhtml + n - body));
    for (ex_kind_t k; (k = ex_next(&x)) != EX_EOF;) {
        if (k == EX_TEXT) text_token(&h, &x);
        else tag(&h, &x);
    }
    block_end(&h);
    h.b[h.len] = '\0';
    char *t = realloc(h.b, h.len + 1);
    out->text = t ? t : h.b;
    out->len = h.len;
    return 0;
}

int et_notice(const char *msg, et_chapter_t *out) {
    size_t n = strlen(msg);
    out->text = malloc(n + 3);
    if (!out->text) { out->len = 0; return -1; }
    out->text[0] = ET_IMAGE;
    memcpy(out->text + 1, msg, n);
    out->text[n + 1] = '\n';
    out->text[n + 2] = '\0';
    out->len = n + 2;
    return 0;
}
