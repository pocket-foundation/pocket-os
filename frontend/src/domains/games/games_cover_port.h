/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
#include <stddef.h>

/* Art for a PortMaster launcher "<ports>/<Name>.sh": the picture in the port's own
 * folder (port.json image.cover / image.screenshot, else cover.* / screenshot.*).
 * 1 and `out` set on success. */
int games_cover_port(const char *sh_path, char *out, size_t cap);
