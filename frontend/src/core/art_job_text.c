/* SPDX-License-Identifier: AGPL-3.0-only */
/* Words for the covers job outside its app (docs/ux/scraper.md §6.2, §6.3): the
 * one-line state for the Control Center and settings, the waiting reason, and the
 * finish / stop toasts. A details-only job never says "covers", and says how many
 * games the database has nothing on, so nobody keeps pressing the key. */
#define _POSIX_C_SOURCE 200809L
#include "core/art_priv.h"

#include <stdio.h>
#include <time.h>

const char *art_job_why_text(void) {
    static char buf[96];
    const art_status_t *st = &g_art_st;
    if (st->state == ART_ERROR) return st->msg;
    if (st->state != ART_PAUSED) return "";
    switch (st->why) {
    case ART_WHY_WIFI: case ART_WHY_SLEEP: return "Waiting for Wi-Fi";
    case ART_WHY_POWER: return "Waiting for power";
    case ART_WHY_HEAT:  return "Paused to cool down";
    case ART_WHY_PLAY:  return "Paused while you play";
    case ART_WHY_BUSY:  return "The cover server is busy. Try again later";
    case ART_WHY_UI: case ART_WHY_CMD: return "Getting ready\xE2\x80\xA6";
    case ART_WHY_LIST: {
        time_t t = (time_t)st->wait_until;
        struct tm tmv;
        char hm[16] = "--:--";
        if (localtime_r(&t, &tmv)) strftime(hm, sizeof(hm), "%H:%M", &tmv);
        snprintf(buf, sizeof(buf), "Waiting for the cover list \xC2\xB7 ready at %s", hm);
        return buf;
    }
    default: return "Press resume to carry on";
    }
}

/* "412 / 2,312", "paused · 412 / 2,312"; a details-only job names itself, since
 * the label beside this line says "Covers". */
void art_job_line(char *out, size_t cap) {
    char d[24], t[24];
    const char *what = art_job_details_only() ? "Details " : "";
    art_fmt_count(d, sizeof(d), g_art_st.done);
    art_fmt_count(t, sizeof(t), g_art_st.total);
    if (art_job_running()) snprintf(out, cap, "%s%s%s / %s", what, what[0] ? "\xC2\xB7 " : "", d, t);
    else if (art_job_exists()) snprintf(out, cap, "%sPaused \xC2\xB7 %s / %s", what, d, t);
    else out[0] = '\0';
}

/* "1,180 details added" / "no new details". */
static void details_words(char *out, size_t cap, const char *verb) {
    char a[24];
    art_fmt_count(a, sizeof(a), g_art_st.info);
    if (g_art_st.info > 0) snprintf(out, cap, "%s detail%s %s", a, g_art_st.info == 1 ? "" : "s", verb);
    else snprintf(out, cap, "No new details");
}

void art_text_done(char *out, size_t cap) {
    const art_status_t *st = &g_art_st;
    char d[64], n[24], f[24];
    const char *verb = st->scope == ART_SCOPE_DETAILS_ALL ? "updated" : "added";
    details_words(d, sizeof(d), verb);
    art_fmt_count(n, sizeof(n), st->noinfo);
    art_fmt_count(f, sizeof(f), st->found);
    if (art_job_details_only()) {
        if (st->info == 0 && st->noinfo > 0) snprintf(out, cap, "No details exist for these games");
        else if (st->noinfo > 0) snprintf(out, cap, "Details done: %s, none exist for %s", d, n);
        else snprintf(out, cap, "Details done: %s", d);
    } else if (st->info > 0) {   /* art, and details for games that had art */
        snprintf(out, cap, "Done: %s new covers, %s", f, d);
    } else if (st->found + st->check == 0) {
        snprintf(out, cap, st->noinfo > 0 ? "No covers or details found for these games" : "No covers found for these games");
    } else if (st->check) {
        snprintf(out, cap, "Covers done: %d new, %d to check", st->found, st->check);
    } else {
        snprintf(out, cap, "Covers done: %d new, %d not found", st->found, st->miss);
    }
}

void art_text_stopped(char *out, size_t cap) {
    const art_status_t *st = &g_art_st;
    char d[64];
    details_words(d, sizeof(d), st->scope == ART_SCOPE_DETAILS_ALL ? "updated" : "added");
    if (art_job_details_only()) snprintf(out, cap, "Stopped \xC2\xB7 %s", d);
    else if (st->info > 0) snprintf(out, cap, "Stopped \xC2\xB7 %d new cover%s, %s", st->found, st->found == 1 ? "" : "s", d);
    else snprintf(out, cap, "Stopped \xC2\xB7 %d new cover%s kept", st->found, st->found == 1 ? "" : "s");
}
