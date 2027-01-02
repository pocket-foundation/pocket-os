/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The dots of the new Console UI: letters, small pictures and meters made of round dots, where the handheld
 * itself speaks (clock, counts, system names, page titles). Everything to be read stays smooth (core/font.h).
 * Each is made once into a white texture and tinted per draw, so a frame costs one copy each. p = the pitch,
 * the distance from one dot to the next; x, y = the top left (y: the top of a capital). */
#include <SDL.h>

/* The flat palette, dark and light, is in core/theme_con.c (docs/console-ui-mock.html); these are the tones a theme has no name for. */
#define DOTS_LIVE   (SDL_Color){0xFF, 0x5A, 0x1F, 255}   /* the only orange: one small mark of where you are or what is live now (a dot, a colon, a short line), never a whole tile */
typedef enum { DOTS_TONE_ON, DOTS_TONE_ON_MUTED, DOTS_TONE_ON_OFF, DOTS_TONE_FOC_OFF } dots_tone_t;
SDL_Color dots_tone(dots_tone_t t);
#define DOTS_ON      dots_tone(DOTS_TONE_ON)         /* a tile that is playing or on */
#define DOTS_ON_MUT  dots_tone(DOTS_TONE_ON_MUTED)   /* its second line */
#define DOTS_ON_OFF  dots_tone(DOTS_TONE_ON_OFF)     /* a dot that is out, on it */
#define DOTS_FOC_OFF dots_tone(DOTS_TONE_FOC_OFF)    /* a dot that is out, on the chosen fill */

enum { DOTS_LEFT = 0, DOTS_CENTER, DOTS_RIGHT };

int  dots_text_w(const char *s, float p);
/* al: x is the left edge, the middle or the right edge. */
void dots_text(SDL_Renderer *r, const char *s, int x, int y, float p, SDL_Color c, int al);
/* `was` on its way to `s` (t 0..1): the dots both have stay, the others shrink, then grow. Not for a still picture. */
void dots_change(SDL_Renderer *r, const char *was, const char *s, int x, int y, float p, SDL_Color c, int al, float t);
/* Capitals and digits, 7 dots tall, for short tags ("SNES"). */
int  dots_caps_w(const char *s, float p);
void dots_caps(SDL_Renderer *r, const char *s, int x, int y, float p, SDL_Color c, int al);
/* A picture from core/dots_face.c ("pad", "note", ...), y = its middle. */
void dots_pic(SDL_Renderer *r, const char *name, int x, int cy, float p, SDL_Color c, int al);
/* The same while it comes or goes: size[row] = how large its dots are, 0..1. cx, cy = its middle. */
void dots_pic_rows(SDL_Renderer *r, const char *name, int cx, int cy, float p, SDL_Color c, const float *size, int n);
/* A meter of cols x rows dots, the first n lit, row by row; size = dot width in parts of p. */
void dots_field(SDL_Renderer *r, int x, int y, int cols, int rows, int n, float p, float size, SDL_Color on, SDL_Color off);

/* The same, its last lit dot orange: how far it has come. */
void dots_level(SDL_Renderer *r, int x, int y, int cols, int rows, int n, float p, float size, SDL_Color on, SDL_Color off);
/* A time ("11:34") with an orange colon; the name "PocketOS" with an orange OS. */
void dots_time(SDL_Renderer *r, const char *s, int x, int y, float p, SDL_Color c, int al);
void dots_brand(SDL_Renderer *r, int x, int y, float p, SDL_Color c);

/* Any other shape: if (!dots_have(key)) { dots_open(w, h); dots_put(x, y, d); ... dots_close(r, key); } dots_show(r, key, ...).
 * key: a name of its own that also holds what the shape depends on. */
int  dots_have(SDL_Renderer *r, const char *key);
int  dots_open(int w, int h);
void dots_put(float cx, float cy, float d);
void dots_close(SDL_Renderer *r, const char *key);
void dots_show(SDL_Renderer *r, const char *key, int x, int y, SDL_Color c);

/* Rounds the corners of what was drawn in q: they become c (the colour around it). */
void dots_round(SDL_Renderer *r, SDL_Rect q, int rad, SDL_Color c);
/* The thin dotted line between two rows. */
void dots_line(SDL_Renderer *r, int x, int y, int w, SDL_Color c);
void dots_shutdown(void);   /* before the renderer goes */
