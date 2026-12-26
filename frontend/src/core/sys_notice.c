/* SPDX-License-Identifier: AGPL-3.0-only */
#include "core/sys_notice.h"

static int g_on[SYS_NOTICE_COUNT];

void sys_notice_set(int id, int on) { if (id >= 0 && id < SYS_NOTICE_COUNT) g_on[id] = on != 0; }
int  sys_notice(int id) { return id >= 0 && id < SYS_NOTICE_COUNT && g_on[id]; }
