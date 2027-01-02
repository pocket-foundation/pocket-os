/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* How many core frames one shown picture gets (retroarch_tick; pure, no clock or device).
 *
 * Every turn shows exactly one frame; the frames before it are "hidden": the core runs
 * them without drawing (retroarch.c, GET_AUDIO_VIDEO_ENABLE), which is cheaper.
 *
 * Normal speed: a missed vblank is not made up for by itself. Running two frames in the
 * next turn is a visible jump and, with a heavy game, makes that turn late as well, so
 * one late frame used to turn into a run of skipped ones. The game just goes on one
 * vblank later. Hidden frames run only when the sound needs them: the audio queue is
 * getting short and they fit (one that makes its own turn late gains nothing), or the
 * game is too heavy for one vblank turn after turn (30 even pictures a second then).
 * Fast forward: as many hidden frames as fit in 1, 2 or 3 vblanks (60, 30 or 20 even
 * pictures a second), the shortest that is about as fast; one longer when that one only just holds its speed. */

#define RA_PLAN_AT 4
typedef struct {
    double shown_us, hidden_us, draw_us, busy_us, load_us;   int heavy;   /* running cost: a drawn frame, a hidden one, the copy to the panel */
    double mean_us;                        /* plain average of a drawn frame: is the game too heavy? */
    double each_us;   /* gpu cores: average of all frames, hidden or not (they draw both); 0 = another core */
    int    late;                           /* turns in a row that missed a vblank */
    /* A hidden frame, by how many frames before the shown one it is; the last: that many or more; 0: the only one. */
    double at_us[RA_PLAN_AT];
    double seen_us;                        /* fast forward: plain average of the shown frame */
    int    queued;                         /* pictures are copied by a helper and wait in the queue of pages */
    int    turns;                          /* of fast forward so far, up to WARM_UP */
    int    span;                           /* fast forward: vblanks per picture now */
} ra_plan_t;

void ra_plan_reset(ra_plan_t *p);
/* Hidden frames to run before the shown one. due: frames due by the clock (1 = on time),
 * ff: speed 1..4, period_us: one vblank, audio_low: the sound queue needs filling (-1 = no sound). */
int  ra_plan_hidden(ra_plan_t *p, int due, int ff, double period_us, int audio_low);
int  ra_plan_pair(const ra_plan_t *p, int due, double period_us);   /* gpu cores at normal speed: 1 = run the empty frame with the next one */
/* Costs of the turn just run (hidden_us: all n hidden frames together). */
void ra_plan_cost(ra_plan_t *p, int n, double hidden_us, double shown_us, int even);
void ra_plan_hid(ra_plan_t *p, int n, int until, double us);   /* each of the n hidden frames, before ra_plan_cost() */
void ra_plan_draw(ra_plan_t *p, double draw_us);
/* A frame and its copy to the panel need most of a vblank. busy_us: the copy wherever it was made. */
void ra_plan_load(ra_plan_t *p, double frame_us, int drawn, double period_us);
