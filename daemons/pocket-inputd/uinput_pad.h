/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE. */
#pragma once

#include <linux/input.h>
#include <stddef.h>

#define UINPUT_PAD_EFFECTS 16   /* rumble effects at a time (rumble.c) */

typedef struct {
    int fd;
} uinput_pad_t;

int  uinput_pad_create(uinput_pad_t *pad, const unsigned short *keys, size_t key_count);
void uinput_pad_destroy(uinput_pad_t *pad);
void uinput_pad_emit(uinput_pad_t *pad, unsigned short type, unsigned short code, int val);
void uinput_pad_sync(uinput_pad_t *pad);
