/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* Facts about installed PortMaster ports for the console ports shelf: the
 * runtime a port needs (from its port.json "runtime": löve, godot, mono, ...,
 * else from its folder: .love, .pck, .apk, a native .aarch64 binary) and
 * whether it was installed in the last 7 days (its folder's time). One
 * pass over <ports>/<dir>/port.json the first time the shelf asks, dropped on
 * rescan. Unknown stays unknown: no runtime label, no "new". */

/* Short runtime label for a port script ("löve", "godot", ...), NULL if unknown. */
const char *games_port_runtime(const char *sh_path);
/* 1 when the port was installed in the last 7 days. */
int         games_port_is_new(const char *sh_path);
void        games_port_meta_invalidate(void);
