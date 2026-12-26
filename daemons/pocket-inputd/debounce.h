/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd contact debounce: a press counts at once, a release only once
 * the contact has stayed open for DB_RELEASE_MS. A contact that flickers open
 * for a few ms while held would otherwise be a new press for the game each time
 * (user report 2026-12-23: the d-pad felt like turbo on GB / GBC). It also
 * keeps a very short tap down long enough for a 60 Hz game to see it. */
#ifndef POCKET_INPUTD_DEBOUNCE_H
#define POCKET_INPUTD_DEBOUNCE_H

#define DB_RELEASE_MS 20   /* just over one 60 Hz frame */

typedef struct { long open_at; int waiting; } debounce_t;   /* zeroed = idle */

/* The contact was read: down (1) or open (0); edge = it closed since the last read.
 * held = what the pad reports now. Returns what the pad should report. */
int  db_level(debounce_t *d, int held, int down, int edge, long now);
/* ms until a waiting release is due (read the contact again then), -1 = none. */
long db_wait(const debounce_t *d, long now);
#endif
