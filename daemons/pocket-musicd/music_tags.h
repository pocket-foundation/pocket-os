/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Audio tag reader shared by pocket-musicd (text tags during the library scan)
 * and pocketos-ui (embedded cover art, read lazily). Formats: ID3v2.2/2.3/2.4
 * (+ ID3v1 fallback) in MP3, FLAC metadata blocks, Ogg Vorbis / Opus comments,
 * WAV LIST/INFO. Only the header region is read (a bounded byte budget);
 * picture payloads are seeked over while reading text. Every length is
 * bounds-checked: a malformed file yields empty fields, never a crash.
 * Reentrant: no static state, safe on a worker thread. */

#include <stddef.h>

#define MTAG_STR 128

typedef struct {
    char title[MTAG_STR];
    char artist[MTAG_STR];
    char album[MTAG_STR];
    char albumartist[MTAG_STR];
    int  track;     /* 0 = unknown */
    int  disc;      /* 0 = unknown */
    int  year;      /* 0 = unknown */
    int  dur_sec;   /* 0 = unknown: FLAC STREAMINFO, MP3 Xing/VBRI/CBR, Ogg last granule, WAV */
    /* ReplayGain: REPLAYGAIN_{TRACK,ALBUM}_{GAIN,PEAK} (Vorbis comments, ID3v2
     * TXXX) and Opus R128_{TRACK,ALBUM}_GAIN (re-referenced to -18 LUFS). */
    int  rg_flags;      /* MTAG_RG_* bits: which of the four values below are set */
    int  rg_track_cdb;  /* track gain, 1/100 dB */
    int  rg_album_cdb;  /* album gain, 1/100 dB */
    int  rg_track_pk;   /* track peak, 1/100000 of full scale */
    int  rg_album_pk;   /* album peak, 1/100000 of full scale */
    /* Stream facts, filled by mtag_read() from headers it reads anyway (the
     * info sheet; not kept in the tag cache): codec "mp3" / "flac" / "vorbis" /
     * "opus" / "pcm"; 0 = unknown. kbps: the stream's own figure (CBR MP3 frame,
     * Vorbis nominal), 0 = work it out from size and duration. */
    char genre[64];
    char codec[8];
    int  rate;      /* Hz (Opus: the encoder's input rate) */
    int  channels;
    int  bits;      /* FLAC / WAV sample depth */
    int  kbps;
} mtag_t;

#define MTAG_RG_TRACK 1
#define MTAG_RG_ALBUM 2
#define MTAG_RG_TPEAK 4
#define MTAG_RG_APEAK 8

/* Fills *out (zeroed first; fields left empty when absent). Strings are UTF-8,
 * control characters folded to spaces, trimmed. 0 = file read, -1 = can't open. */
int mtag_read(const char *path, mtag_t *out);

/* Embedded picture: ID3 APIC/PIC (type 3 "front cover" preferred, else the
 * first), FLAC PICTURE, Vorbis METADATA_BLOCK_PICTURE. Returns malloc'd image
 * bytes (caller frees) and *out_len, or NULL when none fits in max_bytes. */
unsigned char *mtag_picture(const char *path, size_t max_bytes, size_t *out_len);
