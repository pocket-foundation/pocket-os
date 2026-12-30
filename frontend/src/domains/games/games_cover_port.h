/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stddef.h>

/* Art for a PortMaster launcher "<ports>/<Name>.sh" from the port's own folder (port.json image.cover /
 * image.screenshot, else cover.* / screenshot.*). 1 and `out` set on success. */

/* The one picture that stands for the port: its cover, else its screenshot. With both, the screenshot's file name
 * follows after a newline: what is shown when the cover can't be read (games_cover_job.h). */
int  games_cover_port(const char *sh_path, char *out, size_t cap);
/* Its screenshot alone. */
int  games_cover_port_shot(const char *sh_path, char *out, size_t cap);
void games_cover_port_flush(void);   /* the files may have changed */
