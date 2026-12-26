/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* pocket-musicd's persistent lists: liked songs (by path) and music.conf (EQ, crossfade, ReplayGain). Files live next to the UI's
 * settings.conf: $POCKET_MUSIC_CONF, else dirname($POCKETOS_PREFS), else
 * $POCKET_FILES_ROOT/.pocketos (default /mnt/SD1/.pocketos). Playlists:
 * music_playlists.h. */

#include <stddef.h>

/* Lexical clean-up so an .m3u line and a scanned path compare equal:
 * '\' -> '/', "//" -> "/", "/./" -> "/", "a/../" -> "". In place. */
void lists_path_norm(char *p);

/* <conf dir>/<leaf> (music.conf, music_likes.txt, music_tags.cache). */
void lists_conf_path(const char *leaf, char *out, size_t cap);

/* Liked songs: one absolute path per line in music_likes.txt. */
void lists_likes_load(void);
int  lists_is_liked(const char *path);
int  lists_like_set(const char *path, int on);   /* rewrites the file; 0 = ok */

/* music.conf: eq_bass / eq_mid / eq_treble (dB), crossfade (s: 0 = off),
 * replaygain (0 off, 1 track, 2 album), rg_preamp (dB), autoplay (1: random songs
 * follow a list a browser opened from the library). Missing keys keep
 * their defaults (EQ flat, crossfade off, replaygain track, pre-amp 0, autoplay on). */
typedef struct {
    int eq[3];
    int xfade;
    int rg_mode;
    int rg_preamp;
    int autoplay;
} music_conf_t;

void lists_conf_load(music_conf_t *c);
int  lists_conf_save(const music_conf_t *c);
