/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "Something is waiting for you" marks that one domain raises and another
 * shows (a dot on a home tile, a settings tile, a row). A flag per notice,
 * set on change by its owner; readers only read. No I/O, no timers. */

enum { SYS_NOTICE_UPDATE = 0,   /* a system update is available or ready (settings_update_auto.c) */
       SYS_NOTICE_COUNT };

void sys_notice_set(int id, int on);
int  sys_notice(int id);
