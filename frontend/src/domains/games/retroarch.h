/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <SDL.h>
#include <stddef.h>

#define RA_MAX_OPTS     48
#define RA_MAX_OPT_VALS 16

typedef enum {
    RA_NO_CORE = 0,
    RA_READY   = 1,
} retroarch_status_t;

typedef struct {
    char key[64];
    char label[80];
    char vals[RA_MAX_OPT_VALS][40];
    int  val_cnt;
    int  cur;
    int  def;
} ra_core_opt_t;

retroarch_status_t retroarch_status(const char *core_so);
/* system = roms folder name ("gba"): battery saves go to saves/<system>/<rom>.srm; an
 * old flat saves/<rom>.srm is read while that does not exist, and left alone. */
int                retroarch_start(const char *core_so, const char *con_tag, const char *system,
                                   const char *rom_path, char *err_out, size_t err_cap);
void               retroarch_stop(void);
/* Not playing (drawer, screen off, a screen over a paused game): 1 closes the
 * audio device (and gives a bluetooth sink back to music), 0 reopens it (retroarch_audio.c). */
void               retroarch_audio_hold(int hold);
/* Battery save to the card if the game changed it (also done by stop): called when
 * play pauses, so a crash or an empty battery later loses nothing. */
void               retroarch_save_sram(void);
void               retroarch_reset(void);
int                retroarch_active(void);
/* 1: the core stopped by itself (it could not start this game); the caller stops it. */
int                retroarch_gave_up(void);
/* Latest core frame (0xFFRRGGBB, w*h, tightly packed); consumes the dirty flag. NULL when idle. */
const uint32_t    *retroarch_frame(unsigned *w, unsigned *h, float *ar, int *dirty);
/* Fast path: scale the frame straight into a 32-bit ARGB framebuffer page (the hidden one).
 * full = the page is stale (clear borders too); force = draw even without a new frame (HUD).
 * 0 = no frame (use the normal path), 1 = nothing new (nothing written), 2 = frame written,
 * 3 = the same, and the picture moved: the other page's borders are stale now. */
int                retroarch_direct_draw(void *mem, int stride, int fw, int fh, int full, int force);
/* A gpu core's frame can go onto the screen without the cpu (retroarch_show.h), with the look
 * chosen now. aim, before the core runs: the page's offset (-1 = none), over = something is laid
 * over the picture, full = the page holds something else yet. draw: into that page, at mem. view: the page's size if that is not fw x fh, else 0. */
int                retroarch_direct_gpu(int fw, int fh);
int                retroarch_direct_later(void);   /* this turn's picture may be copied while the core goes on (retroarch_paint.h) */
void              *retroarch_direct_fence(void);
void               retroarch_direct_wait(void *fence);
void               retroarch_direct_aim(void *mem, long off, int stride, int fw, int fh, int over, int full);
void               retroarch_direct_view(int *w, int *h);
void               retroarch_direct_left(void);   /* the ui draws the pages again: the core's picture may be in one */
int                retroarch_direct_draw_gpu(void *mem, int stride, int fw, int fh, int full, int force);
/* HUD band (volume OSD, toasts) laid over each row as the fast path writes it, while the
 * row is still in cache (NULL = none): pixels with alpha >= 0x80 in rows
 * 0..rows-1, columns x0..x1-1 replace the game's. */
void               retroarch_direct_hud(const uint32_t *px, int pitch_px, int rows, int x0, int x1);
int                retroarch_duo_turn(void);   /* two screens (retroarch_duo.h): once a turn; 1 = what is ours looks different now */
/* The picture as the fast path draws it, bezel and all, into a fw x fh ARGB image (retroarch_view.c). 0 = no frame. */
int                retroarch_paint(uint32_t *px, int fw, int fh);
void               retroarch_tick(int paused);
void               retroarch_draw_cost(Uint64 us, Uint64 busy_us);   /* what drawing the last frame took (pacing, log); with what helpers did */
int                retroarch_heavy(void);   /* drawn by the cpu, and a frame with its copy needs most of a vblank */
void               retroarch_render(SDL_Renderer *r, int x, int y, int w, int h);
void               retroarch_mark_fx_dirty(void);

/* Save states (slots, paths and files: games_state.c). Serialize on the UI thread only;
 * the caller frees the buffer. */
void              *retroarch_serialize_alloc(size_t *n);
int                retroarch_unserialize(const void *buf, size_t n);
/* Rewind (games_rewind.c): state size now, serialize into a caller buffer of
 * that size. */
size_t             retroarch_state_size(void);
int    retroarch_has_states(void);   /* the running core can save this game at all */
int                retroarch_serialize_to(void *buf, size_t n);
/* The frame that is still on the gpu: its size, no pixels. 0 = there is none. ok: such a thing works here. */
int                retroarch_gpu_frame(unsigned *w, unsigned *h, float *ar, int *dirty);
int                retroarch_gpu_ok(void);
/* Latest core frame without touching the dirty flags (thumbnails). NULL when idle. */
const uint32_t    *retroarch_peek_frame(unsigned *w, unsigned *h, float *ar);
const char        *retroarch_files_base(void);   /* POCKET_FILES_ROOT (or /tmp/pocketos) */
const char        *retroarch_rom_stem(void);     /* ROM file name without extension */
void               retroarch_apply_cheats(void);

int                 retroarch_opt_count(void);
const ra_core_opt_t *retroarch_opt_get(int idx);
void                retroarch_opt_step(int idx, int delta);
void                retroarch_opt_reset_defaults(void);
