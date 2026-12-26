/* SPDX-License-Identifier: AGPL-3.0-only */
/* The one stb_image implementation of the UI (PNG, JPEG, BMP, GIF). Every
 * other file includes "stb_image.h" for the declarations only. The limit here
 * is the largest any caller needs (long webtoon pages): a caller that wants
 * less checks stbi_info*() before it decodes. */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 32768
#include "stb_image.h"
