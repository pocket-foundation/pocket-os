/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Private helpers shared by core/sys_hw.c and core/sys_power.c only. */

int  sys_hw_read_int(const char *path);
/* Reads the first line (newline stripped). Returns 0 on success. */
int  sys_hw_read_line(const char *path, char *out, int cap);
/* write(2)-based, so sysfs errors (EBUSY, EINVAL) are reported. 0 on success. */
int  sys_hw_write_file(const char *path, const char *val);
/* Runs argv[0] from PATH without a shell, waits, returns its exit status or -1. */
int  sys_hw_run(const char *const argv[]);
/* Raw panel level 0..255 through the backlight fallback chain (0 = off). */
void sys_hw_set_lcd_raw(int raw);
/* Re-applies the cached UI volume / brightness (after resume). */
void sys_hw_reapply_audio(void);
int  sys_hw_cached_volume(void);
