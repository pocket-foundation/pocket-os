# Files App UX Audit and Feature Plan (December 2026)

**Scope:** `frontend/src/domains/files/` as built on 6 Dec 2026, measured against a full-featured phone file manager (ES File Explorer, iOS listing `id1441621965`) and against what a retro handheld owner needs.
**Audience assumed:** non-technical owners of a controller-only 3.95" handheld, plus an opt-in advanced tier.
**Baseline:** `AGENTS.md` (Keybed kit, Nintendo ABXY, lowercase chrome, 16 px floor), `docs/ux/00-foundations-and-shell.md`, `docs/ux/02-content-and-utility-apps.md` §4, requirements v1.3 §12, `docs/gap-analysis-2026-12.md` (reader / photos / files rows).
**Bare file names** are under `frontend/src/domains/files/`.

## How this was checked

- **ES File Explorer feature list:** read from the App Store page on 6 Dec 2026. Its groups: file management (new folder, rename, move, delete, sort by name / date / size), Wi-Fi transfer to a computer or another phone, ZIP / RAR / 7Z compress and extract (with passwords), audio and video player, cloud drives, SMB / FTP / WebDAV, PDF annotation, TXT / EPUB reader, code editor (47 formats), backup to cloud or NAS, recycle bin, web browser, app lock. Items in the matrix that the page does not list (hashes, hex, dual pane, bookmarks) come from the Android ES File Explorer, Solid Explorer, FX, Total Commander and handheld firmware file managers, and are marked "other".
- **Snapshot** = rendered with `scripts/snapshot-ui.sh` (existing binary, `SNAPSHOT_NO_BUILD=1`, test tree `file_explorer/`). From Home: `right,right,down,a` opens Files.
- **Code** = read from source. **Unverified** = inferred, needs a run or a device. Nothing here was run on a Brick Pro; every speed and memory number is an estimate.

## Summary

The basics are solid: lazy listing, copy / move / delete on a worker with progress and a conflict dialog, rename and new folder on the keyboard, multi-select, folder size on demand. What is missing is everything around the basics. Files can't open a ROM, a comic or a zip, although the Games app, the Reader and libarchive are all in the same binary. Delete is permanent. Sort and hidden files are two apps away in Settings. The roots screen is two rows and an empty page.

The plan below adds eight cheap things first (P1), then seven that need more work (P2), and names what to leave out. Nothing in P1 or P2 scans in the background.

## 1. Findings in the app as built

Severity: **S2** dead end or major friction, **S3** inconsistency, **S4** polish.

| ID | Sev | Finding | Evidence |
| :--- | :--- | :--- | :--- |
| FA-01 | S2 | A ROM opens a dead-end sheet ("games start from the games app") although Games already takes open requests and launches the ROM. | Code: `files_ops.c` `fs_open_entry()`; `domains/games/game_overlay_screen.c` `take_open_request()` |
| FA-02 | S2 | `.zip`, `.7z`, `.rar` are "other": "PocketOS can't open .zip files". libarchive is linked into `pocketos-ui`. | Code: `files_list.c` `classify()`; `frontend/Makefile` `HAVE_LIBARCHIVE` |
| FA-03 | S2 | Comics (`.cbz`, `.cbr`, `.cb7`, `.cbt`) are "other" in Files although the Reader opens them. | Code: `classify()`; `domains/ebook/ebook_arc.h` |
| FA-04 | S2 | `.md` is classified as text, so a Mega Drive ROM (`roms/megadrive/*.md`) goes to the Reader. ROM detection is a fixed list of 10 extensions; `.bin`, `.cue`, `.pce`, `.z64`, `.md`, zipped ROMs are missed. | Code: `classify()`. Unverified by run |
| FA-05 | S3 | `.cfg`, `.ini`, `.json`, `.log` open in the Reader, which adds the file to the shelf and to recent activity as a book. | Code: `fs_open_entry()`; `domains/ebook/ebook_screen.c` `on_enter()` (`find_or_add`, `recents_add(REC_BOOK…)`). Unverified by run |
| FA-06 | S3 | The file ops sheet opens with focus on a dimmed `play` key for every folder and every file that is not audio or video. | Snapshot: `…,a,down,down,down,a,down,x` |
| FA-07 | S3 | Sort order and hidden folders can only be changed in settings › games & apps. | Code: `settings_prefs.c`, `files_screen.c` `render()` |
| FA-08 | S3 | Delete is permanent (a named confirm dialog, cancel focused, since D4 2026-12-13; it was press twice). No trash, no undo (REQ §12.3). | Code: `files_ops.c` `fs_del_action()` |
| FA-09 | S3 | The roots screen shows two drive rows and about 400 px of empty space. No way to jump to `roms/`, `music/` or `saves/`. | Snapshot: `right,right,down,a` |
| FA-10 | S3 | `L1`, `R1` do nothing while browsing; `Left` / `Right` duplicate `L2` / `R2`. | Code: `files_screen.c` `on_action()` |
| FA-11 | S4 | Sizes are upper case (`5.8 KB`) in the list while the drive rows use lower case (`801.2 gb free`). Chrome copy is lower case. | Snapshot |
| FA-12 | S4 | The drive rows show the mount path (`/mnt/SD1`) as the subtitle. It means nothing to a non-technical owner. | Snapshot |
| FA-13 | S4 | File info has name, kind, size, access, date, folder. No image size, no duration, no checksum (REQ §12.3, §12.6). | Code: `files_sheets.c` `render_info()` |
| FA-14 | S4 | The `..` row uses one of nine rows; `B` does the same thing. Keep it only at the top of a folder, or drop it once `B up` has been on the hint bar for a release. | Snapshot |

**Fixed 2026-12-13 (content audit CT-9, CT-10, CT-11, CT-25, CT-27):** FA-05 / FA-06 / FA-12 as follows. Text files, `.mobi` and other files the reader can't open get the unsupported-file sheet instead of the Reader (a book is never shelved unless the reader opens it). File ops show `play` only for a song or video on the card (`open` for a file on a server) and open focused on the first key that works, or on `paste here` while items are held. A held copy is dropped once its paste starts, like a move, and `drop held items` sits next to `paste here`. Drive rows have no mount path; the info sheet's folder reads `sd1/roms`, and a folder row has no `folder` sub-label. The selection header and count use text ink, not the accent. `B` reads `home` (or `back` when a screen opened Files) on the tabs, `back` at a drive's top, `up` inside folders.

## 2. Feature matrix

**ES** = on the iOS listing (yes / no / other = common in comparable explorers). **Today** = PocketOS as built. **Rel.** = relevance on this device. **Effort:** S under 2 days, M under a week, L more.

### 2.1 Browse and find

| Feature | ES | Today | Rel. | Effort | Controller notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| List view | yes | done (9 rows of 60 px, lazy stat) | high | - | Keep as the only layout |
| Grid / thumbnail view | yes | missing | low | M | Photos already has the thumbnail grid and its cache. Offer "open folder in photos" from open with instead of a second grid |
| Details view (date column) | other | partial (kind + size) | med | S | When sorted by newest, swap the right column to the date. No separate mode |
| Sort name / date / size | yes | partial (only in settings) | high | S | `R1` view sheet. Add kind, and a-z / z-a |
| Filter by kind | other | missing | med | S | Chips in the view sheet: all, games, music, video, pictures, books, archives |
| Find in this folder | yes | missing | high | S | Keyboard filter over names already in memory |
| Search in subfolders | yes | partial (global Search has a files source, not scoped) | med | M | "search from here" hands the folder to Search. P3 |
| Hidden files toggle | other | partial (only in settings) | med | S | Toggle in the view sheet, advanced tier |
| Quick access / bookmarks | other | missing | high | S | Places on the roots screen, `L1` jump sheet, pin a folder |
| Recent files | yes | partial (Home recent activity; Files has none) | low | S | Sort by newest covers it. A "received" place for Web Companion uploads is P3 |
| Storage overview | other | partial (free / total bar per card) | med | S-M | "what's using space" per top folder, on demand, on the size worker |
| Breadcrumb / path | yes | done (drive chip + path) | high | - | |
| Back / forward history, tabs | other | missing | low | - | Not needed: `B` goes up and keeps the cursor; places cover jumps |
| Dual pane | other | missing | n/a | - | See §6 |

### 2.2 File operations

| Feature | ES | Today | Rel. | Effort | Controller notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Copy / move / paste across folders | yes | done (hold, browse, paste here) | high | - | |
| Rename, new folder | yes | done | high | - | |
| Multi-select, select all | yes | done | high | - | Add invert and "select same kind" (S) |
| Delete | yes | done (permanent) | high | - | |
| Trash / recycle bin | yes | missing | high | M | Rename into `.pocketos/trash/`, put back from a trash place |
| Duplicate | other | missing | med | S | One key: copy into the same folder with "keep both" naming |
| Batch rename | other | missing | low | M | Typing patterns on a D-pad keyboard is slow. Do it from the Web Companion |
| Conflict dialog | yes | done (skip / keep both / replace, apply to all) | high | - | "replace if newer" is P3 |
| Transfer progress, cancel, background | yes | done (one job) | high | - | Queue of several jobs is P3 |
| Folder size | other | done (on demand) | med | - | |
| Properties: media details | other | missing | med | S-M | Image size, duration, tags; read on open of the sheet only |
| Properties: checksums (CRC32 / MD5 / SHA-1) | other | missing | med (high for ROM collectors) | S-M | Advanced tier; on demand, cancellable |
| Permissions / ownership | other | n/a | n/a | - | exFAT has none. Keep the "read only" line |
| Symlinks, shortcuts | other | n/a | n/a | - | exFAT has none. Pins replace shortcuts |
| Copy path | other | missing | low | - | Nothing to paste it into. Info shows the full path |
| Compare / sync two folders | other | missing | low | L | Save backup lives in system maintenance. Not in Files |

### 2.3 Open, view, edit

| Feature | ES | Today | Rel. | Effort | Controller notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Open in the right app | yes | partial (music, video, books, photos; not ROMs, comics, archives) | high | S | `A` always opens the default, no sheet |
| Open with… | other | missing | high | M | First key of the file ops sheet |
| Audio / video player | yes | done (media app, shared session) | high | - | |
| Image preview | yes | done (Photos viewer) | high | - | Thumbnail inside the info sheet is P3 |
| TXT / EPUB reader | yes | done (Reader) | high | - | |
| Text viewer (cfg, ini, txt, log, m3u, cue, json, xml) | yes ("code editor") | missing (goes to the Reader, FA-05) | high | S-M | Read only, inside Files |
| Text / config editor | yes | missing | med | M | Advanced. Edit one value at a time on the keyboard |
| Hex viewer | other | missing | low | S | Advanced. Shares the text viewer screen |
| PDF annotate, sign | yes | n/a | n/a | - | No pointer |
| Web browser | yes | n/a | n/a | - | Out of scope for the product |
| App lock | yes | n/a | n/a | - | The device lock screen covers it |

### 2.4 Archives

| Feature | ES | Today | Rel. | Effort | Controller notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Look inside zip / 7z / rar | yes | missing | high | M | `A` on an archive lists it like a folder (read only) |
| Extract zip / 7z / rar | yes | missing | high | M | A job on the transfer worker; safe default target |
| Compress to zip | yes | missing | med | M | Zip only (store or deflate) |
| Compress to 7z / rar | yes | missing | n/a | - | LZMA compression is slow and hot on an A53; rar can't be written |
| Password archives | yes | missing | low | S | Ask on the keyboard when libarchive reports encryption. P3 |
| CHD conversion | no | missing | n/a | - | See §6 |

### 2.5 Network and devices

| Feature | ES | Today | Rel. | Effort | Controller notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Wi-Fi transfer from a computer / phone | yes | done (Web Companion: browse, upload, download, mkdir, rename, delete) | high | - | This is the server mode. Do not add a second one |
| Send a file to a phone (QR) | yes ("face to face") | missing | med | M | One-time download link as a QR |
| FTP / HTTP server mode | other | done as Web Companion; SSH can be turned on | n/a | - | A plain FTP server has no login worth trusting on a LAN |
| SMB / FTP / WebDAV client | yes | missing | low-med | L | P3, advanced. See §4 |
| Cloud drives | yes | missing | n/a | - | See §6 |
| Backup to NAS / cloud | yes | missing | low | L | Web Companion download of `saves/` covers the need |
| USB storage (OTG) | other | missing | unknown | M | The board has a USB device controller; host mode is not verified (`docs/brick-pro-reference-audit.md`, gpio107). Open question |
| App manager, root explorer | other | n/a | n/a | - | No user apps; system folders stay protected (REQ §12.7) |

### 2.6 ROM and retro specific

| Feature | ES | Today | Rel. | Effort | Controller notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Play a ROM from Files | no | missing (FA-01) | high | S | `A` hands the path to Games |
| Show which system a ROM belongs to | no | missing | med | S | Info row from the `roms/<system>/` folder name |
| Add to games (file is outside `roms/`) | no | missing | med | S-M | "move to games…" with a system picker |
| Make a disc list (`.m3u`) for multi-disc games | no | missing (Games already reads `.m3u`) | med | S | Mark the discs, one key |
| cue / bin as one item | no | missing (Games hides bin tracks; Files does not) | med | M | Moving or deleting a `.cue` offers to take its tracks along |
| Open a ROM with a chosen core | no | missing (Games has one core per system, gap analysis row "per-console / per-game emulator choice") | med | - | Belongs to Games. Files only hands the ROM over |
| ROM checksum | no | missing | med | S-M | Same as checksums above |
| BIOS check | no | done in Games (`games_bios.c`) | med | - | Files info can show the hash; the verdict stays in Games |

## 3. Recommendations

### P1: high value, cheap

| ID | What | Why | Effort |
| :--- | :--- | :--- | :--- |
| R-01 | Fix what `A` opens: ROMs go to Games, comics to the Reader, text to a viewer, archives to "look inside". Kind comes from the folder first (`roms/<system>/`), then the extension. The first key of file ops fits the file. | Removes four dead ends (FA-01 to FA-06) with almost no new UI. | S |
| R-02 | Places: quick access rows on the roots screen, an `L1` jump sheet while browsing, pin a folder. | The card layout is fixed and known. Zero I/O. Fills FA-09. | S |
| R-03 | Archives: look inside and extract zip / 7z / rar. | ROM sets, ports and themes arrive zipped. libarchive is already linked. | M |
| R-04 | Trash: delete moves to `.pocketos/trash/` on the same card; "put back" from a trash place. | The only undo for the most destructive action. A rename is also faster than a recursive delete. | M |
| R-05 | View sheet on `R1`: sort, kind filter, find in this folder, hidden files. | Brings two Settings rows to where they are used and adds the missing search. | S-M |
| R-06 | Open with… sheet. | One place for the non-default ways to open a file; it is where every later viewer plugs in. | M |
| R-07 | Text viewer, read only. | Config files, logs, playlists and cue sheets are what techy users open Files for. Stops FA-05. | S-M |
| R-08 | Info sheet: image size, duration, system, and checksums (advanced). | Cheap, on demand, and the checksum is the retro user's verification tool. | S-M |

### P2: worth doing, more work

| ID | What | Why | Effort |
| :--- | :--- | :--- | :--- |
| R-09 | Send to phone: a QR for a one-time download link through `pocket-webd`. | Screenshots and saves leave the device in ten seconds. Needs a new daemon route. | M |
| R-10 | Disc tools: make a `.m3u` from marked discs; cue + bin move together. | Multi-disc PlayStation sets are the most common "why is my game listed three times" case. | S-M |
| R-11 | Compress to zip. | Bundle a save folder or screenshots before sending. | M |
| R-12 | Config editor: change one value of a `key = value` line on the keyboard. | Fixes a broken setting without a computer. Advanced only. | M |
| R-13 | Duplicate, invert selection, select same kind. | Small keys that complete the ops sheet. | S |
| R-14 | What's using space: sizes of the top folders of a card, on demand. | Answers "why is my card full". Reuses the size worker. | S-M |
| R-15 | Move to games…: put a ROM found elsewhere into `roms/<system>/`. | Uploads and extracted archives often land in the wrong folder. | S-M |

### P3: later, or only if asked for

Hex viewer (advanced, S, shares R-07). Network shares: WebDAV first, then SMB (advanced, L). Search from this folder (M). Password archives (S). A "received" place listing recent Web Companion uploads (S, the daemon already tracks uploads). Thumbnail in the info sheet (S). Transfer queue, retry failed, "replace if newer" (M). Batch rename (M).

## 4. Interaction design for P1 and P2

### 4.0 Button map while browsing (after the change)

| Button | Today | Proposed |
| :--- | :--- | :--- |
| `A` | open | open with the default app, never a sheet. Archive: look inside |
| `B` | up (clears marks first) | same. In a filtered list: clears the filter first |
| `Y` | file ops (was `X` until D1, 2026-12-13) | file ops; the first key is `open with…` |
| `X` | mark (was `Y` until D1, 2026-12-13) | same |
| `L1` | nothing | places (jump sheet) |
| `R1` | nothing | view (sort, filter, find) |
| `L2` / `R2`, `Left` / `Right` | page | same |
| `SELECT`, `START`, `MENU`, `L3` | global (now playing, settings, control center, search) | unchanged |

Hint bar while browsing: `A open · X mark · Y file ops · L1 R1 places, view · B up` (user decision D1, 2026-12-13: `Y` = options, `X` = secondary action in every content app). Five chips fit at 18 px; if the transfer percent is showing on the right, drop the `L1 R1` chip first.

**Advanced tier.** One switch: settings › storage › `advanced file tools` (off). Off hides: checksums, hex view, edit, hidden files toggle, "delete forever" outside the trash, network shares, compress options. It never hides copy, move, rename, extract, trash, places or open with. The same switch should be reachable from the view sheet's last row so techy users find it in Files.

### 4.1 R-01 Open the right thing

- **Kind rule.** Inside `roms/<system>/` every file that is not a cover image or a text file is a game, whatever its extension. Elsewhere use the extension list, with `.md` removed from text and `cbz cbr cb7 cbt` added to books, `zip 7z rar tar gz` as a new archive kind, `m3u cue` added to text.
- **`A` on a ROM:** `open_request_set(DOMAIN_GAMES, path)` and push Games. Games already answers "that game isn't in the library" and "quit the running game first" as toasts.
- **`A` on a zipped ROM inside `roms/`:** play, not look inside. "look inside" and "extract" stay in open with.
- **File ops first key:** `open with…`. It replaces `play`, which is dim for most files. For a folder the first key is `open`; for a marked set it is dim and focus starts on `copy`.
- **Rule for all sheets:** initial focus is the first key that is not dim.
- **Unsupported sheet** keeps its copy but gains a fourth key, `view as text`, so nothing is a dead end.
- **Tiering:** all basic. **Cost:** none.

### 4.2 R-02 Places

- **Roots screen** (wireframe W1): under the two cards, a `places` heading and 60 px rows: `games` (roms), `music`, `videos`, `books`, `photos`, `screenshots`, `saves`, then pinned folders, then `trash`. A row is shown only if the folder exists (one `access()` each, with the same 2 s throttle as the drive stats). Focus order: sd1, sd2, places top to bottom. The list scrolls; the cards scroll away with it.
- **Advanced adds:** `bios`, `states`, `system (.pocketos)`.
- **`L1` while browsing** opens the same list as a sheet (panel 560 × up to 540, 60 px rows, title `go to`). `A` jumps, `B` closes. First row: `top of sd1`.
- **Pin:** file ops on a folder › `pin to places` / `unpin`. Up to 8 pins, stored in prefs as paths relative to the card. A pin whose folder is gone is drawn muted with `missing`; `A` offers `unpin`.
- **Paste target:** while something is held, the `go to` sheet title reads `paste where?` so places double as the destination picker.
- **Empty state:** if no place folder exists (blank card): `no folders yet` / `PocketOS makes them when you add games or music.`
- **Copy:** `places`, `go to`, `pin to places`, `unpin`, `pinned`, `can't pin more than 8 folders`.
- **Cost:** a handful of `access()` calls every 2 s on the roots screen only.

### 4.3 R-03 Archives

- **Look inside:** `A` on an archive opens it as a read-only list. The crumb shows the archive name with an `archive` chip in place of the drive chip. Rows show name and unpacked size. `A` on a folder inside goes deeper; `A` on a file offers `extract this file`. `X` marks entries. `Y` shows two keys: `extract marked` / `extract all`. `B` goes up and out.
- **Extract** (wireframe W3): file ops on an archive › `extract`. A sheet shows what is inside and where it will go:
  - Default target `here`. One file inside: it lands beside the archive. Several top-level items: a new folder named after the archive, so an archive can never spray files into `roms/`.
  - Second choice `choose a folder…`: closes the sheet with the archive held, like copy; `paste here` becomes `extract here`.
  - Inside `roms/` a muted line reads `games can play this zip as it is.` It saves the space without blocking the action.
  - Keys: `extract` (primary, focused), `cancel`.
- **Progress:** the existing transfer panel with the verb `extracting`. Same `keep browsing` / `cancel`, same hint-bar percent, same conflict dialog, same end toast: `extracted 14 files` or `extracted 12 of 14 · 2 failed`.
- **After:** the list reloads with the new folder or file focused. Never delete the archive; offer nothing, the user can trash it.
- **Errors (lower case, calm):** `this archive is damaged`, `this archive has a password` (P3: ask for it), `not enough space: needs 1.4 gb, 600 mb free`, `this archive needs more memory than the device has`, `can't open .rar archives in this build`.
- **Safety (REQ §12.7):** reject absolute paths and any `..` part; skip links and device entries; replace exFAT-illegal characters with `_` using the existing name check; treat names as case-insensitive for conflicts; stop when the bytes written pass the declared total or free space drops under the low-space mark; write to a `.pocketos-part-` name and rename at the end.
- **Tiering:** look inside and extract are basic. Formats shown as "archive"; no codec talk.
- **Cost:** deflate (zip) unpacks faster than the card writes, so zip is I/O bound. LZMA (7z) is roughly 15 to 30 MB/s on one A53 core and holds its dictionary in RAM (commonly 16 to 64 MB; refuse above 128 MB). One worker thread, sleep held off as for copies, no extract while another transfer runs. Listing an archive reads headers only: instant for zip (central directory), a full pass for solid 7z / tar.gz (show `reading…`).

### 4.4 R-04 Trash

> **Built 2026-12-13**, storage and the 30-day rule shared with Photos since 2026-12-26 (`core/trash.c`, `core/trash_age.c`, `files_trash_ui.c`; see `02-content-and-utility-apps.md` Files as built). Differences from this design: the trash rows sit under the cards in the local tab (no places sheet yet); no advanced `delete forever` key or `use trash` setting; a taken name on put back becomes `name (2)` instead of the conflict dialog; no `empty trash` key on the low-space error yet; 30-day rule: `docs/ux/02-content-and-utility-apps.md` §2.1.

- **Delete becomes `move to trash`**: a neutral key with the trash icon, one press, no arming. Toast: `moved to trash`. The item is renamed into `<card>/.pocketos/trash/<id>/<name>`, so it is instant for any size and never crosses cards.
- **Trash place:** listed last in places with the item count. Inside, rows show the name, the original folder and the day it was deleted. `A` opens a sheet: `put back` (focused), `delete forever` (red, asks in a confirm dialog with cancel focused). `Y`: `put back all`, `empty trash` (red, the same confirm dialog; runs as a delete job with progress).
- **Put back** restores to the original folder; if it is gone, it is recreated; if the name is taken, the normal conflict dialog appears.
- **Space:** the trash is never emptied behind the user's back. The low-space error for copy and extract gains a key: `empty trash (2.1 gb)`. The trash row shows its size only after the user opens it (size worker).
- **Read-only card or rename fails:** fall back to today's flow with honest copy: `can't use the trash here. delete forever?` (confirm dialog, cancel focused).
- **Advanced:** file ops gains `delete forever` next to `move to trash`; settings › storage › `use trash` (on).
- **Empty state:** `trash is empty` / `deleted files wait here until you empty it.`
- **Cost:** one `rename(2)` and one appended index line per item. No scans.

### 4.5 R-05 View sheet

- **`R1`** opens `view` (panel 620 × 470, rows 60 px), focus on the current sort:
  1. `sort` : `name` / `newest` / `largest` / `kind` (Left / Right changes it; applies when the sheet closes).
  2. `order` : `a to z` / `z to a` (labels follow the sort: `newest first` / `oldest first`).
  3. `show` : `everything` / `games` / `music` / `video` / `pictures` / `books` / `archives`.
  4. `find in this folder…` : opens the keyboard (`title: find in roms/gba`, submit `find`). The message line under the field shows `12 matches` live via `osk_set_msg()`.
  5. `hidden files` toggle (advanced).
- **Filtered list:** a 36 px banner (same slot as the mark banner) reads `showing 12 of 2,304 · "mario"`; the item count turns accent. `B` clears the filter before it goes up. No matches: `nothing here matches "mario"` / `B clears the search.`
- **Sort and order are saved** (the same pref Settings edits); `show` and `find` reset when leaving the folder.
- **With newest sort** the right column shows the date (`3 dec`, `2025`) and the size moves to info.
- **Cost:** name sort and find use names already in memory (16,384 cap). `newest` and `largest` need one `stat()` per entry; a 5,000-file folder is roughly a second on exFAT (unverified). Show `sorting…` in the count slot if it takes over 300 ms.

### 4.6 R-06 Open with…

- **Entry:** file ops › `open with…`, on one file (wireframe W2). Panel 620 wide, 60 px rows, the default first and tagged `default`. `A` opens once. No "always use" question: defaults are fixed by kind, which keeps the model simple.
- **Rows by kind:**

| Kind | Rows (default first) |
| :--- | :--- |
| game | `play` · `show in games` · `look inside` (zip) |
| music | `play` · `play this folder from here` · `add to up next` |
| video | `play` |
| picture | `view` · `slideshow from here` |
| book, comic | `read` |
| text, config, playlist | `view as text` · `play playlist` (`.m3u` under music) · `edit` (advanced) |
| archive | `look inside` · `extract` · `play` (inside `roms/`) |
| folder | `open` · `play folder` (has music) · `open in photos` (has pictures) |
| anything | `view as text` · `view as hex` (advanced) · `info` |

- **Choosing a core** is not here. `play` hands the ROM to Games; the per-game emulator choice (requirements §6.3.1) is a Games feature and will appear in its launch flow for every entry point.
- **Errors:** a row whose app can't take the file now is dim with a reason on the right (`a game is running`, `too large`).
- **Cost:** none. "has music / has pictures" comes from the kinds of the already listed folder, checked when the sheet opens for a folder the user is in; for a focused folder row, show both rows only after one `readdir` capped at 200 names.

### 4.7 R-07 Text viewer

> **Built 2026-12-13** (`files_text.c`, `files_text_draw.c`). Differences: it scrolls continuously with the reader's keys (user decision 2026-12-22, `02-content-and-utility-apps.md` §3.2): `Up`/`Down` zoom (text size), left stick and `L2`/`R2` scroll, `L1`/`R1`/`A` and `Left`/`Right` a screen, `X` top / end; no options sheet (no wrap toggle, find, edit or hex); continuation pieces of lines over 2000 bytes are indented like wrapped rows.

- **Screen** (wireframe W4), full content area, inside Files (sheet state, not a new domain). Top bar crumb `files / view`. Header line: file name, size, line count.
- **Text:** 20 px regular, 30 px line step, about 18 lines. Wrap is on by default; a wrapped continuation is indented 24 px. Line numbers (16 px muted, tabular) only in advanced.
- **Keys:** `Up / Down` line, `L2 / R2` page, `L1 / R1` top / end, `Y` options, `B` close. Options sheet: `text size` (18 / 20 / 24), `wrap` toggle, `find…` (keyboard; `A` next match, the match line gets `focus_fill`), `edit` and `view as hex` (advanced).
- **Limits:** reads the first 1 MB; above that a banner says `showing the first 1 mb`. A file with NUL bytes in its first 4 KB is not text: `this doesn't look like text.` with keys `view anyway`, `close` (advanced adds `view as hex`).
- **Encoding:** UTF-8; invalid bytes fall back to Latin-1 for that file. CR LF shown as one break.
- **Hex (P3):** 16 px minimum would give 16 bytes a row; draw each byte in a fixed-width cell so Inter needs no monospace face.
- **Cost:** one read of at most 1 MB, line index built once. Glyphs come from the shared cache; do not cache rendered lines. No redraw while idle.

### 4.8 R-08 Info sheet

- **Rows by kind, read when the sheet opens:** picture `size 1920 × 1080` (header only); music `length 3:42 · flac · 44.1 khz` and `artist / album` (ask the music daemon, which already reads tags); video `length 24:10 · 1280 × 720` (only if it can be read without starting playback; otherwise leave it out); game `system game boy advance` (from the folder); archive `14 files · 1.4 gb unpacked`.
- **Replace** `access: read & write` with nothing when writable; show `read only` only when it is.
- **Checksums (advanced):** a `checksums` key at the bottom. Press: rows `crc32`, `md5`, `sha-1` fill in together from one read pass, with `calculating… 42%`. `B` cancels. Values in tabular 18 px, lower case hex. Files over 1 GB ask first: `this file is 4.2 gb. it takes about 3 minutes.` `calculate` / `cancel`.
- **Cost:** one sequential read at card speed (roughly 20 to 40 MB/s, unverified); the three hashes together cost less than the read. Never computed without the key press, never while browsing.

### 4.9 P2 items in brief

- **R-09 Send to phone.** File ops › `send to phone`. If the Web Companion is off: `turn on the web companion to send?` (`turn on` / `cancel`). Then a sheet with a QR (reuse the cached QR texture path in `files_net.c`), the file name and `link works once, for 10 minutes`. Scanning downloads the file; the sheet then shows `sent` and closes on `A`. No Wi-Fi: `connect to wi-fi to send files.` Several marked files: one link to a page listing them. Cost: daemon idle until scanned.
- **R-10 Disc tools.** Mark two or more disc images (`.cue`, `.chd`, `.iso`, `.pbp`) › file ops › `make disc list`. Keyboard pre-filled with the common name stem (`final fantasy vii`), writes `<name>.m3u` in natural order, toast `disc list made · games shows one entry`. cue / bin: when a `.cue` is moved, copied or trashed, read it (it is text) and add its track files to the job; the confirm line reads `with 3 track files`.
- **R-11 Compress.** File ops › `compress` on a file, folder or marked set. Keyboard for the name, zip only. Already-compressed kinds (video, flac, jpg, chd, zip) are stored, not deflated. Runs on the transfer worker as `compressing`.
- **R-12 Config editor (advanced).** In the text viewer, `edit` turns rows focusable. `A` on `key = value` opens the keyboard titled with the key and filled with the value; other lines edit whole. The keyboard cap is 80 characters, so longer lines are read only (`this line is too long to edit here`). `START` saves: writes a temp file, keeps one `.bak`, renames. `B` with changes: `save changes?` `save` / `discard` / `keep editing` (focus on `keep editing`). Refuse files over 256 KB.
- **R-13 Small ops.** `duplicate` (copy in place, "keep both" name), `invert`, `select same kind` in file ops when marking.
- **R-14 What's using space.** On a drive row, `Y` › `what's using space`: a sheet listing top folders with sizes filling in one by one and a bar each; `B` stops the worker. Nothing is cached to disk.
- **R-15 Move to games.** Open with on a ROM-looking file outside `roms/` › `move to games…`: a system list (the folders that exist under `roms/`, the guess from the extension focused), then a normal move job.

## 5. Wireframes

Scale: 1 column is about 10 px, 1 row about 24 px. Top bar 70 px, hint bar 62 px, rows 60 px, keys 60 px. `(A)` marks a keycap chip drawn by `shell_draw_hints()`. `[[ … ]]` is the focused element (inverse plate).

### W1 Roots with places

```
+----------------------------------------------------------------------------------------------------+
| 06  files                                                                     09:03   [====] 86%  |
+----------------------------------------------------------------------------------------------------+
|  [ local ]   network                                                                               |
|                                                                                                    |
| [[ [sd]  sd1  primary card                                              801.2 gb free of 996 gb ]] |
| [[       [##########------------------------------------------------------------------------]   ]] |
|                                                                                                    |
|    [sd]  sd2  media card                                                           not inserted    |
|                                                                                                    |
|   places                                                                                           |
|    [pad]   games                                                                   sd1 / roms   >  |
|    [note]  music                                                                   sd1 / music  >  |
|    [play]  videos                                                                  sd1 / videos >  |
|    [book]  books                                                                   sd1 / books  >  |
|    [img]   photos                                                                  sd1 / photos >  |
|    [img]   screenshots                                                             sd1 / screen… > |
|    [dir]   saves                                                                   sd1 / saves  >  |
|    [pin]   romhacks                                             pinned · sd1 / roms / snes / hacks |
|    [bin]   trash                                                                        3 items >  |
|                                                                             (list scrolls)         |
+----------------------------------------------------------------------------------------------------+
|  (L1 R1) tab    (A) open    (Y) options    (B) back                                                |
+----------------------------------------------------------------------------------------------------+
```

Drive rows shrink from 100 px to 84 px (name line + bar; the mount path goes to info). `places` is a 22 px heading; rows are 60 px with a 24 px icon, 21 px name, 16 px muted path on the right.

### W2 Open with… (over the dimmed list)

```
+----------------------------------------------------------------------------------------------------+
| 06  files / sd1                                                               09:03   [====] 86%  |
+----------------------------------------------------------------------------------------------------+
|  [sd1]  /roms/psx                                                                       42 items   |
|     ..                                                                                             |
|                  +--------------------------------------------------------------+                  |
|                  |  open with                                                   |                  |
|                  |  Final Fantasy VII (Disc 1).zip                    412.8 mb  |                  |
|                  |                                                              |                  |
|                  | [[ [pad]  play                                    default ]] |                  |
|                  |    [pad]  show in games                                      |                  |
|                  |    [arc]  look inside                                        |                  |
|                  |    [arc]  extract                                            |                  |
|                  |    [txt]  view as text                                       |                  |
|                  |    [i]    info                                               |                  |
|                  |                                                              |                  |
|                  +--------------------------------------------------------------+                  |
|     Final Fantasy VII (Disc 3).zip                                    zip           398.1 mb       |
|                                                                                                    |
+----------------------------------------------------------------------------------------------------+
|  (dpad) move    (A) open    (B) close                                                              |
+----------------------------------------------------------------------------------------------------+
```

Panel 620 × (140 + 60 × rows), `kb_panel` with the 2 px `control` edge. Title 24 px, file name 18 px muted with ellipsis, size right-aligned tabular. Rows use `kb_focus_row`; `default` is 16 px muted. At most 7 rows; no scrolling needed.

### W3 Extract sheet, then progress

```
+----------------------------------------------------------------------------------------------------+
| 06  files / sd1                                                               09:03   [====] 86%  |
+----------------------------------------------------------------------------------------------------+
|              +----------------------------------------------------------------------+              |
|              |  extract                                                             |              |
|              |  Chrono Trigger Pack.7z                                              |              |
|              |                                                                      |              |
|              |  inside     14 files · 3 folders · 1.4 gb unpacked                   |              |
|              |  space      801.2 gb free on sd1                                     |              |
|              |                                                                      |              |
|              | [[ to    here, in a new folder "Chrono Trigger Pack"            <> ]] |             |
|              |                                                                      |              |
|              |  games can play this zip as it is.            (only inside roms/)    |              |
|              |                                                                      |              |
|              |  [[      extract      ]]            [       cancel       ]           |              |
|              +----------------------------------------------------------------------+              |
+----------------------------------------------------------------------------------------------------+
|  (dpad) move    (A) choose    (B) close                                                            |
+----------------------------------------------------------------------------------------------------+

              +----------------------------------------------------------------------+
              |  extracting                                               6 of 14    |
              |  Chrono Trigger Pack / music / 03 - wind scene.flac                  |
              |                                                                      |
              |  [##########################----------------------------------]  42% |
              |  588 mb of 1.4 gb · 18 mb/s · about 45 s left                        |
              |                                                                      |
              |  [[   keep browsing   ]]             [       cancel       ]           |
              +----------------------------------------------------------------------+
```

Panel 720 × 400. The `to` row is a 60 px focus row; Left / Right switches `here` and `choose a folder…`. Keys are 60 px `kb_key`; `extract` is `KEY_PRI`. The progress panel is the existing transfer panel with a new verb; nothing else changes.

### W4 Text viewer

```
+----------------------------------------------------------------------------------------------------+
| 06  files / view                                                              09:03   [====] 86%  |
+----------------------------------------------------------------------------------------------------+
|  retroarch.cfg                                                             14.2 kb · 412 lines     |
|                                                                                                    |
|   1   # pocketos managed file                                                                      |
|   2   video_driver = "sdl2"                                                                        |
|   3   video_scale_integer = "true"                                                                 |
|   4   audio_latency = "64"                                                                         |
|   5   input_player1_analog_dpad_mode = "1"                                                         |
|   6   savefile_directory = "/mnt/SD1/saves"                                                        |
|   7   savestate_directory = "/mnt/SD1/states"                                                      |
|   8   system_directory = "/mnt/SD1/bios"                                                           |
|   9   menu_driver = "rgui"                                                                         |
|  10   rewind_enable = "false"                                                                      |
|  11   fastforward_ratio = "3.0"                                                                    |
|  12   video_shader_enable = "false"                                                                |
|  13   input_overlay_enable = "false"                                                               |
|  14   # long lines wrap and the rest is indented so the line number column stays clean and         |
|          readable on a small screen                                                                |
|  15   cheevos_enable = "false"                                                                     |
|                                                                                      1–15 of 412   |
+----------------------------------------------------------------------------------------------------+
|  (dpad) scroll    (L2 R2) page    (L1 R1) top, end    (Y) options    (B) close                     |
+----------------------------------------------------------------------------------------------------+
```

Header 44 px (name 21 px semibold, meta 16 px tabular muted). Body 20 px regular at a 30 px step. Line numbers (advanced only) 16 px muted, right-aligned in a 56 px column. No focus ring while reading; in edit mode (R-12) the focused line gets `kb_focus_row`.

### W5 Info with checksums (advanced)

```
              +----------------------------------------------------------------------+
              |  file info                                                           |
              |                                                                      |
              |  name        Pokemon Emerald (USA).gba                               |
              |  kind / size gba · 16.0 mb                                           |
              |  system      game boy advance                                        |
              |  modified    2026-11-28 21:14                                        |
              |  folder      sd1 / roms / gba                                        |
              |                                                                      |
              |  crc32       1f1c08fb                                                |
              |  md5         605b89b67018abcea91e693a4dd25be3                        |
              |  sha-1       calculating… 62%                                        |
              |                                                                      |
              |  [[     checksums     ]]             [        close        ]          |
              +----------------------------------------------------------------------+
```

Panel 760 × 520. Labels 16 px muted, values 20 px semibold; hash values 18 px tabular so 40 hex characters of SHA-1 fit in 540 px (check with `font_measure`; fall back to ellipsis in the middle and never below 16 px).

## 6. What not to build

| Feature | Why not |
| :--- | :--- |
| Cloud drives (Drive, Dropbox, OneDrive) | Sign-in needs a browser and typed passwords, tokens must be stored on a removable card, sync costs battery and heat. The Web Companion already moves files to and from the device that holds those accounts. |
| Dual pane | Two 490 px panes show about 22 characters of a name at 21 px and halve the size column. Hold, go to (places), paste here does the same job with full-width rows. |
| Grid / thumbnail view in Files | Photos owns the thumbnail grid and its on-disk cache. A second grid means a second cache and decode work in a tool meant to be light. |
| FTP server, second HTTP server | The Web Companion is the server mode, with pairing, CSRF and path checks. A plain FTP server would be an unauthenticated hole on the LAN. Techy users have SSH. |
| CHD conversion, 7z / rar compression | Minutes of full CPU per disc on a hot A53 with 1 GB RAM. This is a computer job. |
| Folder compare / sync, cloud backup | Rarely used, hard to explain on a small screen, risky. Save backup already has its own flow (`docs/system-maintenance.md`). |
| Permissions, ownership, symlinks | exFAT stores none. |
| App manager, root explorer, web browser, PDF annotation, app lock | Phone features with no counterpart here. System folders stay protected; the lock screen is a shell feature. |
| Batch rename on device | Pattern typing on a D-pad keyboard is slower than doing it once from the Web Companion. Display names of games are handled by the scraper's name override. |
| "Always open with" defaults | One fixed default per kind keeps `A` predictable. Emulator choice per system or game is a Games setting. |
| Background indexing of any kind | Thermal and battery budget. Everything in this plan runs on a key press and can be cancelled. |

**Network shares (P3, not "no").** Requirements §12.1 lists SMB, FTP, SFTP, WebDAV and NFS as P0. For this device that is too high: the common need (get files on and off) is met by the Web Companion. If it is built, do WebDAV first (libcurl is on the image), SMB second (a userspace SMB2 library; the vendor 4.9 kernel is a binary and CIFS support is unknown), behind the advanced switch, as extra rows on the network tab. Suggest lowering §12.1 network sources to P2 in the requirements.

## 7. Engineering notes

**Module map** (each file stays under 400 lines; add every new `.c` to `SRCS` in `frontend/Makefile`):

| New file | Holds | Reuses |
| :--- | :--- | :--- |
| `files_kind.c` | kind rule (folder first, then extension), labels, default app | moves `classify()` and `fs_ktag()` out of `files_list.c` |
| `files_places.c` | places rows, `go to` sheet, pins | `prefs` (pins), `empty_state` |
| `files_openwith.c` | open with rows and dispatch | `core/open_request`, `media_session.h` |
| `files_view_opts.c` | view sheet, filter, find | `core/osk` (`osk_set_msg` for live counts), `prefs` sort |
| `files_arc.c` | libarchive wrapper: list, entry stream, safety checks | `POCKET_HAVE_LIBARCHIVE` (already in the Makefile and the Buildroot package) |
| `files_arc_ui.c` | archive list state, extract sheet | transfer panel |
| `files_trash.c` | move to trash, index, put back, empty | `rename(2)`, `xf_start(XF_DELETE…)` for empty |
| `files_text.c` | text viewer (later edit and hex) | `font_draw*`, `core/osk` for find |
| `files_hash.c` | checksum job | pattern of `xf_size_*` (second read-only worker) |

**Transfer worker.** Add `XF_EXTRACT` and (P2) `XF_COMPRESS` to `xf_op_t`. `files_xfer.c` (305 lines) and `files_xfer_ops.c` (252) are near the cap, so the archive step goes in its own file (`files_xfer_arc.c`) behind the same plan / run / ask states. The conflict dialog, low-space check, `.pocketos-part-` naming, single `sync()` and sleep hold are reused unchanged. Keep "one job at a time": an extract request while a copy runs gets the existing `wait for the transfer to finish` toast.

**Domain boundaries.** Files may include only `core/*`, its own files and `domains/media/media_session.h`. Three things it needs live in other domains today:

- **MD5** is in `domains/games/games_md5.c`. Move it to `core/` (for example `core/hash.c` with MD5, a small SHA-1, and CRC32 from zlib) and let Games include it from there.
- **Zip reading** is in `domains/ebook/ebook_zip.c`. Files does not need it: use libarchive for every format, and without libarchive (desktop builds lacking it) show `can't open archives in this build`.
- **System names** (`gba` → `game boy advance`) are in `domains/games/games_systems.c`. For R-08 either show the folder name as it is, or move the short-name table to `core/`. Launching needs neither: Games resolves the path.

**Open requests.** `open_request_set(DOMAIN_GAMES, path, NULL)` already works for ROMs in the library. One slot, newest wins; nothing to add. For `show in games` a second verb is needed (focus without launch): add an optional mode argument or a second request kind in `core/open_request`.

**Prefs.** New keys: `sort_dir`, `files_advanced`, `use_trash`, `pin1` … `pin8`. Filter and find are session state, not prefs.

**libarchive facts to verify on the target:** zip, 7z and rar (v4 and v5) reading are built in; 7z needs liblzma (xz is pulled in by `BR2_PACKAGE_PYTHON3_XZ`; confirm libarchive was configured with it). Encrypted rar is not supported. Zip writing needs only zlib. Listing must use `archive_read_data_skip()`; never read data to list.

**Trash layout.** `<card>/.pocketos/trash/<id>/<name>` plus `<card>/.pocketos/trash/index.tsv` (`id`, original relative path, unix time). `.pocketos` is already hidden by `prefs_hide_entry()`. The Web Companion's `/api/delete` should use the same trash so the two fronts agree (open question below).

**Snapshot mode.** Every new write (trash, extract, compress, pin, save) must check `dev_snapshot_active()` and simulate, as the transfer worker does.

**Rendering.** Build sheets from `kb_panel`, `kb_key`, `kb_focus_row`; wrap the list under any sheet in `kb_focus_suppress()`. All hints through `shell_draw_hints()`; all dynamic text through `font_draw_ellipsis()`. Lower-case the size units in `fs_fsize()` (FA-11). No per-frame work in the viewer: redraw on input only.

**Web Companion (R-09).** Needs a control command to mint a one-time download token for `(root, relative path)` and report when it was used, plus a public `GET` route that serves exactly that file. Keep the path rules of `docs/web-companion.md` (no `..`, root ids). The QR drawing code in `files_net.c` (228 lines) can be shared by moving the texture builder into a small helper.

**Test data.** Add small fixtures under `file_explorer/` that are safe to commit as text only (`.cfg`, `.m3u`, `.cue`); archives and ROMs stay gitignored, so generate test zips in the snapshot script's scratch area.

**Docs to update when built:** `docs/ux/02-content-and-utility-apps.md` §4.1 (button map, ops sheet), `docs/empty-states.md` (trash, filter, places, archive errors), `docs/gap-analysis-2026-12.md` files rows, `docs/web-companion.md` (send to phone, trash).

## 8. Open questions

1. **Trash on by default?** It changes `delete` from "gone" to "hidden until emptied", which uses card space the user can't see without opening the trash. Recommended: on, with the `empty trash` key in the low-space error.
2. **Should Web Companion deletes go to the same trash?** Recommended: yes.
3. **Send to phone without pairing:** is a one-time, single-file, 10-minute link acceptable on the LAN, or must the phone pair first?
4. **USB host / OTG:** does the Brick Pro's USB-C port power and enumerate a drive? Not verified; it decides whether "usb" ever appears as a root.
5. **Network shares:** agree to lower requirements §12.1 SMB / FTP / SFTP / WebDAV / NFS from P0 to P2 or P3?
6. **Checksums for everyone or advanced only?** Recommended: advanced only; BIOS matching is already automatic in Games.
7. **Keep the `..` row?** Recommended: remove it once `B up` and places exist.
8. **SFTP:** dropbear is on the image; is an `sftp-server` binary shipped? Without it, SSH users only have `scp`.
9. **Per-game core choice** is still missing in Games. Files hands ROMs over and waits for it; confirm that it should not grow its own core picker.
