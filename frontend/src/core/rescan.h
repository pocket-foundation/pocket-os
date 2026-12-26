/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* "rescan" in the music app's options: every library that scans its folders
 * (music, videos, games, books) registers one function at start-up, and
 * rescan_all() runs them in order on the UI thread. Only on that explicit
 * action: nothing here polls. Photos list their folder on every open. */
void rescan_register(void (*fn)(void));
void rescan_all(void);
