/* SPDX-License-Identifier: AGPL-3.0-only */
/* One game's art and details, asked for from that game's own menu
 * (docs/ux/scraper.md §8.1): `run --only-file` through the short command slot, so
 * it works on any screen and a running job steps aside and carries on afterwards.
 * Details are asked again and replaced where the database has them; a cover the
 * game has is never touched. A game without art gets a first pass that looks for
 * its art. The answer is one toast that says what happened, also when the database
 * has nothing ("no details exist for this game"). */
#define _POSIX_C_SOURCE 200809L
#include "core/art_priv.h"
#include "core/dev_mode.h"
#include "core/sys_hw.h"

#include <stdio.h>
#include <string.h>

static char g_file[440];          /* SYS/REL */
static int  g_step;               /* 0 idle, 1 art pass, 2 details pass */
static int  g_art;                /* art pass result: 0 none ran, 1 found, 2 to check, 3 not found, 4 couldn't ask */

static int start_step(int step) {
    const char *art[] = {"run", "--scope", "retry", "--kinds", "covers", "--size", "compact", "--only-file", g_file, NULL};
    const char *det[] = {"run", "--scope", "details-all", "--only-file", g_file, NULL};
    if (art_cmd_start(ART_CMD_ONE, 1, step == 1 ? art : det) != 0) return -1;
    g_step = step;
    return 0;
}

int art_one_busy(void) { return g_step != 0; }

int art_one_start(const char *folder, const char *rel, int get_art, char *err, size_t cap) {
    if (!art_job_available()) { snprintf(err, cap, "Covers are not part of this build"); return -1; }
    if (g_step) { snprintf(err, cap, "Still looking up the last game"); return -1; }
    if (!art_job_fake()) {
        if (dev_snapshot_active()) { snprintf(err, cap, "Downloads are off in snapshot mode"); return -1; }
        if (sys_hw_is_handheld() && sys_hw_wifi_state() != 1) { snprintf(err, cap, "Connect to Wi-Fi first"); return -1; }
    }
    snprintf(g_file, sizeof(g_file), "%s/%s", folder, rel);
    g_art = 0;
    if (start_step(get_art ? 1 : 2) != 0) { snprintf(err, cap, "Covers are not part of this build"); return -1; }
    return 0;
}

/* The state word of the first `result` line in the output, "" when none. */
static void result_word(const char *out, char *w, size_t cap) {
    w[0] = '\0';
    const char *p = out;
    while (p && *p) {
        if (!strncmp(p, "result\t", 7)) { snprintf(w, cap, "%.*s", (int)strcspn(p + 7, "\t\n"), p + 7); return; }
        p = strchr(p, '\n');
        if (p) ++p;
    }
}

void art_one_tick(void) {
    int code = 0;
    const char *out = NULL;
    size_t len = 0;
    if (!g_step) return;
    if (!art_cmd_take(ART_CMD_ONE, &code, &out, &len)) {
        if (!art_cmd_busy(ART_CMD_ONE)) { g_step = 0; art_toast("Couldn't look this game up. Try again"); }   /* pushed out of the slot */
        return;
    }
    char w[16];
    result_word(out, w, sizeof(w));
    /* the art list's request limit, or one failed request: details may still work */
    int art_later = g_step == 1 && (code == 6 || (code == 0 && !strcmp(w, "error")));
    if (code == 0 && g_step == 2 && !strcmp(w, "error")) code = 3;   /* no answer is not "none exist" */
    if (code == 3 && g_step == 2 && g_art == 1) { g_step = 0; art_toast("Cover added. Couldn't reach the server for details"); return; }
    if (code != 0 && !art_later) {
        g_step = 0;
        art_toast(code == 3 ? "Couldn't reach the server. Check Wi-Fi and try again"
                : code == 4 ? "Set the date and time first"
                : code == 127 ? "Covers are not part of this build" : "Couldn't look this game up. Try again");
        return;
    }
    if (g_step == 1) {
        g_art = art_later ? 4 : !strcmp(w, "found") || !strcmp(w, "manual") ? 1 : !strcmp(w, "check") ? 2 : 3;
        if (g_art == 1) ++g_art_st.art_gen;
        if (start_step(2) == 0) return;
        g_step = 0;
        return;
    }
    g_step = 0;
    int info = !strcmp(w, "info");
    ++g_art_st.fin_gen;   /* the library reads the game list again */
    const char *m;
    if (g_art == 1) m = info ? "Cover and details added" : "Cover added. No details exist for this game";
    else if (g_art == 2) m = info ? "Details added. A similar cover waits in Covers, under To fix" : "A similar cover waits in Covers, under To fix";
    else if (g_art == 3) m = info ? "Details added. No cover found for this game" : "Nothing found for this game";
    else if (g_art == 4) m = info ? "Details added. Couldn't look for a cover, try again later" : "Couldn't look for a cover. Try again later";
    else m = info ? "Details updated. Your cover is kept" : "No details exist for this game";
    art_toast(m);
}
