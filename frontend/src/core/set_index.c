/* SPDX-License-Identifier: AGPL-3.0-only */
/* Finds settings by name, everyday word, category or help text (core/set_index.h). */
#include "core/set_index.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

static const set_index_row_t *g_ix;
static int g_n;

void set_index_publish(const set_index_row_t *rows, int n) { g_ix = rows; g_n = n; }
const set_index_row_t *set_index_at(int i) { return i >= 0 && i < g_n ? &g_ix[i] : NULL; }

/* w (len letters, lower case) in s: 3 = s starts with it, 2 = a word does, 1 = inside, 0 = no. */
static int hit(const char *s, const char *w, size_t len) {
    int best = 0;
    for (size_t i = 0; s && s[i]; ++i) {
        size_t k = 0;
        while (k < len && s[i + k] && tolower((unsigned char)s[i + k]) == w[k]) ++k;
        if (k < len) continue;
        if (i == 0) return 3;
        if (!isalnum((unsigned char)s[i - 1])) best = 2;
        else if (!best) best = 1;
    }
    return best;
}

static int score(const set_index_row_t *r, const char *w, size_t len) {
    int h = hit(r->name, w, len), best = h == 3 ? 12 : h == 2 ? 9 : (h == 1 && len >= 3) ? 6 : 0;
    if (best < 5 && hit(r->words, w, len) >= 2) best = 5;
    if (best < 3 && hit(r->cat, w, len) >= 2) best = 3;
    if (best < 1 && len >= 3 && hit(r->help, w, len) >= 2) best = 1;
    return best;
}

int set_index_find(const char *text, int *out, int *scores, int max) {
    char q[64];
    size_t n = 0;
    for (const char *p = text ? text : ""; *p && n + 1 < sizeof(q); ++p) q[n++] = (char)tolower((unsigned char)*p);
    q[n] = '\0';
    int pts[128], cnt = 0;
    if (max > 128) max = 128;
    for (int i = 0; i < g_n; ++i) {
        int total = 0, words = 0;
        for (const char *p = q; *p;) {
            while (*p == ' ') ++p;
            size_t len = strcspn(p, " ");
            if (!len) break;
            int s = score(&g_ix[i], p, len);
            if (!s) { total = 0; words = 0; break; }
            total += s; ++words; p += len;
        }
        if (!words) continue;
        if (words > 1 && hit(g_ix[i].name, q, n) == 3) total += 12;   /* the name as typed */
        int at = cnt < max ? cnt : max;
        while (at > 0 && pts[at - 1] < total) --at;   /* equal ones keep the order shown */
        if (at >= max) continue;
        if (cnt < max) ++cnt;
        for (int k = cnt - 1; k > at; --k) { out[k] = out[k - 1]; pts[k] = pts[k - 1]; }
        out[at] = i; pts[at] = total;
    }
    for (int i = 0; scores && i < cnt; ++i) scores[i] = pts[i];
    return cnt;
}
