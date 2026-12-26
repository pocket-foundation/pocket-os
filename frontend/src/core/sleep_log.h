/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* One log line per suspend: how long the device really slept and what it cost.
 * The kernel keeps no such record (no suspend_stats). core/sys_power.c only. */
void sleep_log_begin(void);            /* right before "mem" is written */
void sleep_log_end(int ok, int err);   /* right after: ok = the write succeeded, err = its errno */
