/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include "core/screen.h"
const screen_vtable_t *home_screen_vtable(void);
int home_recent_active(void);   /* Home is showing its recent activity list */
