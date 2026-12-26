/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Video sheets over Video Controls: subtitles (track list, size, delay,
 * position) and audio track picker. media_vsheet.c = state + input,
 * media_vsheet_draw.c = Keybed panels. */

#include <SDL.h>
#include "core/screen.h"
#include "core/ui.h"
#include "domains/media/video_player.h"

typedef enum { VSHEET_NONE = 0, VSHEET_SUBS, VSHEET_AUDIO } media_vsheet_kind_t;

void        media_vsheet_open(media_vsheet_kind_t kind);
void        media_vsheet_close(void);   /* writes changed choices */
int         media_vsheet_active(void);
void        media_vsheet_on_action(app_ctx_t *ctx, input_action_t act);
void        media_vsheet_render(app_ctx_t *ctx, SDL_Renderer *r);
const char *media_vsheet_hint(void);

/* Shared with the renderer. Subtitle rows: 0 = off, 1..n = tracks, then
 * VS_ROW_SIZE / DELAY / POS after the tracks. */
enum { VS_ROW_SIZE = 0, VS_ROW_DELAY, VS_ROW_POS, VS_VALUE_ROWS };
#define VS_SUB_VISIBLE   (ui_console() ? 2 : 3)   /* track rows shown at once (incl. "off"); the sheet fits between the bands */
#define VS_AUDIO_VISIBLE (ui_console() ? 5 : 6)
typedef struct {
    media_vsheet_kind_t kind;
    int                 sel;   /* row */
    int                 top;   /* first visible track row */
    int                 n;     /* tracks of this kind */
    video_track_t       t[VIDEO_TRACK_MAX];
} media_vsheet_t;
const media_vsheet_t *media_vsheet_state(void);
void media_vsheet_refresh(void);   /* re-read tracks (selection marks) */
