/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
const screen_vtable_t *ebook_screen_vtable(void);
void                   ebook_save(void);      /* reading position to the card (sleep, exit) */
int                    ebook_reading(void);   /* a readable book is open (main.c screen-timeout class) */
