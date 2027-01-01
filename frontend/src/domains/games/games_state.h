/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stddef.h>
#include <time.h>
#include "domains/games/games_thumbs.h"

/* Save-state slots of the running game (RetroArch naming, so states stay usable in
 * RetroArch with the same core version):
 *   <POCKET_FILES_ROOT>/states/<system>/<rom>.state<N>   slots 1..5, written only from the menu; 6 and up:
 *                        quick saves, a new number each time, never written over (user decision 2026-12-26)
 *   <POCKET_FILES_ROOT>/states/<system>/<rom>.state.auto auto slot (written on quit)
 *   <POCKET_FILES_ROOT>/states/<system>/<rom>.state.cheats "before cheats" (docs/ux/cheats.md §5.2)
 *   <POCKET_FILES_ROOT>/states/<system>/<rom>.state.fresh "skipped save": the auto save a fresh start replaced
 *   <POCKET_FILES_ROOT>/states/<system>/<rom>.state.reset "before reset": the spot the last reset left
 *   <state file>.thumb   176x132 RGB565 picture of the whole screen, look and bezel too, 16-byte "PSTH" header, read raw;
 *                        header byte 8 = 'C' when cheats were on at save time
 * Old flat states/<rom>.state<N> files are still found (read / delete).
 * Serialising runs on the UI thread (a memcpy inside the core); file I/O runs on one
 * worker thread, so the UI never waits on the SD card. Snapshot runs never write
 * (POCKETOS_SNAPSHOT_STATES=1 allows it for tests against a scratch files root). */

#define GST_SLOTS   6     /* 0 = auto, 1..5 manual */
#define GST_AUTO    0
#define GST_CHEATS  6     /* "before cheats": written once per session before the first cheat */
#define GST_FRESH   7     /* "skipped save": one per game, moved here when the auto slot is written over */
#define GST_RESET   8     /* "before reset": one per game */
#define GST_ALL     9
#define GST_QUICK   1000  /* slot GST_QUICK + N = the quick save <rom>.state<N>, N >= GST_SLOTS */
#define GST_THUMB_W GTHUMB_W
#define GST_THUMB_H GTHUMB_H

enum { GST_EV_NONE = 0, GST_EV_SAVED, GST_EV_LOADED };
typedef struct { int kind, slot, ok, full; } gst_event_t;   /* full: not saved, the card has no room */

void   games_state_bind(const char *system);   /* after retroarch_start */
void   games_state_unbind(void);               /* before retroarch_stop: frees thumbnails */
void   games_state_refresh(void);              /* stat the slots (on menu open / after changes) */
int    games_state_used(int slot);
int    games_state_count(void);                /* everything saved: slots, auto, quick saves */
int    games_state_quicks(void);               /* quick saves; [0] = the newest (the highest number, never the clock) */
int    games_state_quick(int i);               /* its slot, -1 out of range */
/* "today 14:05", "5 dec 14:05", "date not set" (clock was unset when saved), "empty". */
time_t games_state_time(int slot);              /* when it was saved, 0 = empty */
void   games_state_when(int slot, char *out, size_t cap);
int    games_state_time_text(time_t t, char *out, size_t cap);   /* the same for any time; 0 = the clock was not set */
/* This session started without its auto save: quitting keeps that one as GST_FRESH (loading it cancels). */
void   games_state_fresh(void);

int    games_state_save(int slot);             /* 0 = started; result arrives via poll; -2 = this game has no states */
int    games_state_save_quick(void);           /* the same into a new quick save */
int    games_state_load(int slot);             /* 0 = started; applied by poll on the UI thread */
int    games_state_delete(int slot);
int    games_state_writes(const char *thumb);   /* that picture is being written now */
int    games_state_busy(void);                 /* GST_EV_SAVED / GST_EV_LOADED while running, else 0 */
int    games_state_busy_slot(void);
/* UI thread, every frame: 1 when a job finished (load already applied to the core). */
int    games_state_poll(gst_event_t *ev);
/* The toast for a finished job. */
void   games_state_event_text(const gst_event_t *ev, char *out, size_t cap);
/* hdr (may be NULL) + buf through a temp file, fsync and rename: 0 = safely on the card. */
int    games_write_atomic(const char *path, const void *hdr, size_t hn, const void *buf, size_t n);
void   games_state_wait(void);                 /* join the worker (quit / shutdown) */

/* Thumbnail texture of a slot (games_thumbs.h). *mark: it was saved with cheats on; *wait: not read yet. Both may be NULL. */
SDL_Texture *games_state_thumb(SDL_Renderer *r, int slot, int *mark, int *wait);
void   games_state_thumbs_free(void);
/* "<stem>.state12" -> 12 (and the stem's length), anything else -1. */
int    games_state_number(const char *name, size_t *stem_len);
