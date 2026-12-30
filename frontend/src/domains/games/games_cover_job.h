/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Cover decode off the UI thread (games_cover.c, games_hero.c): one worker decodes
 * (stb_image PNG/JPEG) and box-scales art to COVER_W x COVER_H ARGB, newest request
 * first, and wakes the main loop (core/wake.h) when one lands. The UI thread turns
 * the pixels into a texture (cheap). When no cover waits it makes the one sharp
 * picture of the focused game. The worker sleeps on a condition variable.
 * A path may name a second file of the same folder after a newline: it is taken when the first can't be read. */
#include <SDL.h>
#include <stdint.h>

#define COVER_JOB_SLOTS 32   /* one pending job per cache slot */

typedef struct {
    uint32_t *px;     /* malloc'd COVER_W x COVER_H ARGB; NULL = no usable image */
    SDL_Rect  src;    /* the art's box inside it */
    int       iw, ih; /* the picture's own size */
    int       fam;    /* FAM_* (core/fun.h) nearest to its colours */
} cover_art_t;

/* Queue (or replace) the decode for cache slot `slot`, tagged `serial`.
 * -1 = no worker (decode on the calling thread instead). */
int  cover_job_post(int slot, unsigned serial, const char *path);
/* Next finished decode (the caller frees out->px); 0 = none waiting. */
int  cover_job_take(int *slot, unsigned *serial, cover_art_t *out);
/* Drops every queued request and every finished result not yet taken; a
 * decode in flight is freed when it lands. */
void cover_job_cancel_all(void);
/* Decode on the calling thread (snapshot mode: deterministic frames). */
void cover_job_decode(const char *path, cover_art_t *out);

/* The sharp picture, w x h ARGB: a new request replaces the one before it. */
int       cover_job_sharp_post(unsigned serial, const char *path, int w, int h);   /* -1 = no worker */
int       cover_job_fit_post(unsigned serial, const char *path, int w, int h);     /* the same, in its own shape inside w x h */
/* 1 = finished: *px (the caller frees it; NULL = it could not be read), tagged *serial. */
int       cover_job_sharp_take(unsigned *serial, int *w, int *h, uint32_t **px);
int       cover_job_sharp_busy(void);   /* queued, being made, or waiting to be taken */
uint32_t *cover_job_sharp_decode(const char *path, int w, int h);
uint32_t *cover_job_fit_decode(const char *path, int *w, int *h);   /* in: the box, out: the size it got */
void      cover_job_fit(int iw, int ih, int bw, int bh, int *w, int *h);   /* iw x ih whole in bw x bh */
