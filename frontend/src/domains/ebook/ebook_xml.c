/* SPDX-License-Identifier: AGPL-3.0-only */
#define _POSIX_C_SOURCE 200809L
#include "domains/ebook/ebook_xml.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *find(const char *p, const char *end, const char *s) {
    size_t n = strlen(s);
    for (; p + n <= end; ++p)
        if (*p == s[0] && memcmp(p, s, n) == 0) return p;
    return NULL;
}

static int name_ch(char c) {
    return isalnum((unsigned char)c) || c == '_' || c == ':' || c == '-' || c == '.' || (unsigned char)c >= 0x80;
}

void ex_init(ex_t *x, const char *buf, size_t len) {
    memset(x, 0, sizeof(*x));
    x->p = buf;
    x->end = buf + len;
}

ex_kind_t ex_next(ex_t *x) {
    for (;;) {
        x->raw = 0;
        const char *p = x->p, *end = x->end;
        if (p >= end) return x->kind = EX_EOF;
        if (*p != '<' || p + 1 >= end) {
            const char *q = memchr(p + 1, '<', (size_t)(end - p - 1));
            if (!q) q = end;
            x->text = p; x->text_len = (int)(q - p); x->p = q;
            return x->kind = EX_TEXT;
        }
        if (end - p >= 4 && memcmp(p, "<!--", 4) == 0) {
            const char *q = find(p + 4, end, "-->");
            x->p = q ? q + 3 : end;
            continue;
        }
        if (end - p >= 9 && memcmp(p, "<![CDATA[", 9) == 0) {
            const char *q = find(p + 9, end, "]]>");
            const char *te = q ? q : end;
            x->text = p + 9; x->text_len = (int)(te - (p + 9)); x->raw = 1;
            x->p = q ? q + 3 : end;
            return x->kind = EX_TEXT;
        }
        if (p[1] == '?' || p[1] == '!') {
            const char *q = find(p + 2, end, p[1] == '?' ? "?>" : ">");
            x->p = q ? q + (p[1] == '?' ? 2 : 1) : end;
            continue;
        }
        int closing = p[1] == '/';
        const char *n = p + 1 + closing;
        if (n >= end || !(isalpha((unsigned char)*n) || *n == '_' || (unsigned char)*n >= 0x80)) {
            x->text = p; x->text_len = 1; x->p = p + 1;   /* stray '<' is text */
            return x->kind = EX_TEXT;
        }
        const char *ne = n;
        while (ne < end && name_ch(*ne)) ++ne;
        const char *q = ne;
        char quote = 0;
        while (q < end && (quote || *q != '>')) {
            if (quote) { if (*q == quote) quote = 0; }
            else if (*q == '"' || *q == '\'') quote = *q;
            ++q;
        }
        if (q >= end) { x->p = end; return x->kind = EX_EOF; }
        x->name = n; x->name_len = (int)(ne - n);
        x->attrs = ne; x->attrs_len = (int)(q - ne);
        x->p = q + 1;
        if (closing) return x->kind = EX_CLOSE;
        return x->kind = (q > ne && q[-1] == '/') ? EX_SELF : EX_OPEN;
    }
}

static int local_eq(const char *s, int n, const char *local) {
    const char *c = memchr(s, ':', (size_t)n);
    if (c) { n -= (int)(c + 1 - s); s = c + 1; }
    size_t ln = strlen(local);
    return (size_t)n == ln && strncasecmp(s, local, ln) == 0;
}

int ex_is(const ex_t *x, const char *local) {
    return (x->kind == EX_OPEN || x->kind == EX_CLOSE || x->kind == EX_SELF) && local_eq(x->name, x->name_len, local);
}

int ex_attr(const ex_t *x, const char *local, char *out, size_t cap) {
    if (cap) out[0] = '\0';
    if (x->kind != EX_OPEN && x->kind != EX_SELF) return 0;
    const char *p = x->attrs, *end = x->attrs + x->attrs_len;
    while (p < end) {
        while (p < end && (isspace((unsigned char)*p) || *p == '/')) ++p;
        const char *an = p;
        while (p < end && !isspace((unsigned char)*p) && *p != '=' && *p != '/') ++p;
        int alen = (int)(p - an);
        while (p < end && isspace((unsigned char)*p)) ++p;
        const char *v = NULL; int vlen = 0;
        if (p < end && *p == '=') {
            ++p;
            while (p < end && isspace((unsigned char)*p)) ++p;
            if (p < end && (*p == '"' || *p == '\'')) {
                char qc = *p++;
                v = p;
                while (p < end && *p != qc) ++p;
                vlen = (int)(p - v);
                if (p < end) ++p;
            } else {
                v = p;
                while (p < end && !isspace((unsigned char)*p)) ++p;
                vlen = (int)(p - v);
            }
        }
        if (alen > 0 && local_eq(an, alen, local)) {
            if (v) ex_decode(v, (size_t)vlen, out, cap);
            return 1;
        }
        if (alen == 0 && !v) ++p;   /* stray byte */
    }
    return 0;
}

void ex_skip_element(ex_t *x, const char *local) {
    int depth = 1;
    while (depth > 0) {
        ex_kind_t k = ex_next(x);
        if (k == EX_EOF) return;
        if (k == EX_OPEN && ex_is(x, local)) depth++;
        else if (k == EX_CLOSE && ex_is(x, local)) depth--;
    }
}

int ex_utf8(unsigned cp, char *o) {
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | (cp >> 6)); o[1] = (char)(0x80 | (cp & 0x3F)); return 2; }
    if (cp < 0x10000) {
        o[0] = (char)(0xE0 | (cp >> 12)); o[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        o[2] = (char)(0x80 | (cp & 0x3F)); return 3;
    }
    o[0] = (char)(0xF0 | (cp >> 18)); o[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    o[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); o[3] = (char)(0x80 | (cp & 0x3F)); return 4;
}

static const struct { const char *n; unsigned short cp; } ENT[] = {
    {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0},
    {"shy", 0xAD}, {"mdash", 0x2014}, {"ndash", 0x2013}, {"hellip", 0x2026}, {"lsquo", 0x2018},
    {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"sbquo", 0x201A}, {"bdquo", 0x201E},
    {"laquo", 0xAB}, {"raquo", 0xBB}, {"lsaquo", 0x2039}, {"rsaquo", 0x203A}, {"copy", 0xA9},
    {"reg", 0xAE}, {"trade", 0x2122}, {"deg", 0xB0}, {"middot", 0xB7}, {"bull", 0x2022},
    {"times", 0xD7}, {"divide", 0xF7}, {"euro", 0x20AC}, {"pound", 0xA3}, {"yen", 0xA5},
    {"cent", 0xA2}, {"sect", 0xA7}, {"para", 0xB6}, {"dagger", 0x2020}, {"Dagger", 0x2021},
    {"ensp", 0x2002}, {"emsp", 0x2003}, {"thinsp", 0x2009}, {"zwnj", 0x200C}, {"zwj", 0x200D},
    {"iexcl", 0xA1}, {"iquest", 0xBF}, {"prime", 0x2032}, {"Prime", 0x2033}, {"frac12", 0xBD},
    {"frac14", 0xBC}, {"frac34", 0xBE}, {"plusmn", 0xB1}, {"minus", 0x2212}, {"larr", 0x2190},
    {"rarr", 0x2192}, {"agrave", 0xE0}, {"aacute", 0xE1}, {"acirc", 0xE2}, {"atilde", 0xE3},
    {"auml", 0xE4}, {"aring", 0xE5}, {"aelig", 0xE6}, {"ccedil", 0xE7}, {"egrave", 0xE8},
    {"eacute", 0xE9}, {"ecirc", 0xEA}, {"euml", 0xEB}, {"igrave", 0xEC}, {"iacute", 0xED},
    {"icirc", 0xEE}, {"iuml", 0xEF}, {"ntilde", 0xF1}, {"ograve", 0xF2}, {"oacute", 0xF3},
    {"ocirc", 0xF4}, {"otilde", 0xF5}, {"ouml", 0xF6}, {"oslash", 0xF8}, {"ugrave", 0xF9},
    {"uacute", 0xFA}, {"ucirc", 0xFB}, {"uuml", 0xFC}, {"yacute", 0xFD}, {"yuml", 0xFF},
    {"szlig", 0xDF}, {"Agrave", 0xC0}, {"Aacute", 0xC1}, {"Auml", 0xC4}, {"Ccedil", 0xC7},
    {"Egrave", 0xC8}, {"Eacute", 0xC9}, {"Ntilde", 0xD1}, {"Ouml", 0xD6}, {"Uuml", 0xDC},
    {"oelig", 0x153}, {"OElig", 0x152},
};

/* Decodes the entity starting at s ('&'); returns bytes consumed (0 = not an entity). */
static int entity(const char *s, const char *end, unsigned *cp) {
    const char *semi = NULL;
    for (const char *q = s + 1; q < end && q < s + 12; ++q) if (*q == ';') { semi = q; break; }
    if (!semi || semi == s + 1) return 0;
    if (s[1] == '#') {
        int hex = (s + 2 < semi) && (s[2] == 'x' || s[2] == 'X');
        const char *d = s + 2 + hex;
        if (d >= semi) return 0;
        unsigned long v = 0;
        for (const char *q = d; q < semi; ++q) {
            int c = (unsigned char)*q, dv;
            if (c >= '0' && c <= '9') dv = c - '0';
            else if (hex && c >= 'a' && c <= 'f') dv = c - 'a' + 10;
            else if (hex && c >= 'A' && c <= 'F') dv = c - 'A' + 10;
            else return 0;
            v = v * (hex ? 16 : 10) + (unsigned long)dv;
            if (v > 0x10FFFF) return 0;
        }
        if (v == 0 || (v >= 0xD800 && v <= 0xDFFF)) v = 0xFFFD;
        *cp = (unsigned)v;
        return (int)(semi + 1 - s);
    }
    size_t n = (size_t)(semi - s - 1);
    for (size_t i = 0; i < sizeof(ENT) / sizeof(ENT[0]); ++i)
        if (strlen(ENT[i].n) == n && memcmp(ENT[i].n, s + 1, n) == 0) { *cp = ENT[i].cp; return (int)(semi + 1 - s); }
    return 0;
}

size_t ex_decode(const char *s, size_t n, char *out, size_t cap) {
    if (!cap) return 0;
    size_t o = 0;
    const char *end = s + n;
    while (s < end && o + 5 <= cap) {
        unsigned cp;
        int used = (*s == '&') ? entity(s, end, &cp) : 0;
        if (used) { o += (size_t)ex_utf8(cp, out + o); s += used; }
        else out[o++] = *s++;
    }
    out[o] = '\0';
    return o;
}
