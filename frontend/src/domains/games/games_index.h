/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once
/* The games library for the web companion: <SD1>/.pocketos/games.tsv, written
 * after a scan, in the background and only when something changed. pocket-webd
 * reads it and never scans the card itself.
 *   v<TAB>1<TAB>checksum
 *   r<TAB>n<TAB>rom folder                                   (where paths start)
 *   s<TAB>folder<TAB>tag<TAB>full name
 *   g<TAB>folder<TAB>path inside it<TAB>r<TAB>folder's name on the card<TAB>title<TAB>genre<TAB>year<TAB>maker<TAB>players<TAB>favorite<TAB>picture
 * favorite is gamelist.xml's; favorites.tsv wins over it. */
void games_index_write(void);      /* before games_fav_apply() */
void games_index_shutdown(void);
