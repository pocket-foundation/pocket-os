/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* FFmpeg decoding backend for miniaudio (libavformat + libavcodec, already in
 * the image for mpv). miniaudio decodes MP3, FLAC and WAV itself; this backend
 * covers what it cannot: Opus (.opus), AAC and ALAC (.m4a), raw ADTS AAC
 * (.aac) and Ogg Vorbis (.ogg / .oga). Output is float32 at the file's own
 * rate and channel count; ma_decoder converts channels, the player the rate. */
#include "miniaudio.h"

/* 1 when the file's extension is one this backend decodes (and miniaudio not). */
int ffdec_wants(const char *path);
/* The backend, for ma_decoder_config.ppCustomBackendVTables. */
ma_decoding_backend_vtable *ffdec_vtable(void);
