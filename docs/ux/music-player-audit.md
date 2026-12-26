# Music Player UX Audit (December 2026)

**Scope:** the music half of `frontend/src/domains/media/` (library, now playing, queue, sheets, fullscreen, empty states), the `pocket-musicd` protocol it drives, and the music row of the in-game pause drawer (`domains/games/games_pause.c`, `games_menu_sub.c`).
**Audience assumed:** non-technical owners of a controller-only 3.95" handheld.
**File names:** bare `main.c` means `daemons/pocket-musicd/main.c`; the UI loop is written `frontend/src/main.c`. Other bare names are under `frontend/src/domains/media/` or `domains/games/`.
**Baseline:** `AGENTS.md` (Keybed kit, Nintendo ABXY, lowercase chrome, 16 px floor), `docs/ux/00-foundations-and-shell.md` §4–§6, `docs/ux/01-media-apps.md` §2, requirements v1.3 §6.7.1, §6.8, §7.
**Companion spec:** [`in-game-music.md`](./in-game-music.md) fixes the in-game findings (M-05, M-13, M-21).

## How this was checked

- **Snapshot** = rendered with `scripts/snapshot-ui.sh` on a private build, `POCKET_DEMO=1` (four demo tracks from `media_session.c:55`), no daemon (`POCKET_MUSIC_SOCK` pointed at a missing socket). Key sequences below start on Home with the music tile focused, so `a` opens the library and `select` opens now playing.
- **Code** = read from source; the behaviour follows directly from the cited lines.
- **Unverified** = inferred, needs a device or a running `pocket-musicd` to confirm. Nothing here was run on a Brick Pro, so every timing or frame-rate statement is unverified unless it says otherwise.
- **Line numbers** are from the working tree of 6 Dec 2026. `daemons/pocket-musicd/main.c` and `media_session.c` were being edited while this audit was written (the Files folder queue, `PLAYDIR` / `LIBSELECT`, landed mid-audit and is reflected below); treat lines in those two files as approximate.

**Fixed since (Dec 2026):** M-01 (library cap 5 000, scan depth 6, buffers grow on demand, `LIST`/`LIBLIST` unbounded, `showing N of M` when over the cap), M-02 (`QUEUE <start> <i,i,…>`: albums, artists and playlists play as their own queue; album order by the file name's track number), M-03 (real 3-band EQ in `pocket-musicd`: `EQ <bass> <mid> <treble>`, saved to `music.conf`; the 10-band mock and sound fx are gone), M-04 (likes stored by path in the daemon's `music_likes.txt`, `LIKE <index|-1> <0|1>`, Y likes in the library, `.m3u` playlists from `music/playlists/` via `PLAYLISTS`), M-05 (L1/R1 skip, the D-pad never skips; lite player per `in-game-music.md`). The folders tab now queues the whole folder (`PLAYDIR`), like Files. **Tags and cover art (Dec 2026):** M-19 (real art; Home still draws the seeded placeholder) and M-22 (durations from the scan) are fixed, and album order now uses tag disc / track numbers — see "Tags and cover art" at the end. The rest of this audit is unchanged. **Playback quality (Dec 2026):** gapless, crossfade, ReplayGain and the lyrics view (`PLAYBACK` / `XFADE` / `RGAIN` / `TIME` / `LYRICS`) are specified in `docs/ux/music-playback.md`.

Severity: **S1** broken promise, lost data or wrong result · **S2** major friction or a dead end · **S3** inconsistency or confusion · **S4** polish.

## Summary

The screens look finished and the Keybed styling is consistent. The problems are underneath: the library stops at 64 songs, "up next" is not a queue, the equaliser and sound effects change nothing you can hear, and favourites are not saved. Navigation has two real dead ends (SELECT from the library, the empty liked list) and breaks three of the input rules in chapter 0 (wrapping lists, Left/Right paging, held D-pad repeating commands).

| Rank | ID | Sev | Finding |
| :--- | :--- | :--- | :--- |
| 1 | M-01 | S1 | Library silently stops at 64 songs and 2 folder levels |
| 2 | M-02 | S1 | No real queue: an album, artist or playlist does not play in its own order |
| 3 | M-03 | S1 | Equaliser and sound fx have no effect on the audio |
| 4 | M-04 | S1 | Favourites are lost on restart and can point at the wrong song; no user playlists |
| 5 | M-05 | S1 | Holding Left/Right on the in-game music row fires next/prev about 11 times a second |
| 6 | M-06 | S2 | Empty "liked songs" tells the user to copy files |
| 7 | M-07 | S2 | SELECT from the library, then B, lands on Home; A on the playing row restarts the song |
| 8 | M-08 | S2 | Lists wrap, so a held D-pad overshoots back to the top |
| 9 | M-09 | S2 | Left/Right page the library by 8 rows; unhinted and unlike Settings |
| 10 | M-10 | S2 | Switching tabs throws away the cursor and the open album |
| 11 | M-11 | S2 | Folders tab: wrong B hint at the root, raw file names, playback leaves the folder |
| 12 | M-12 | S2 | The "visualiser" may show no visualiser, never goes fullscreen, and is not driven by the music |
| 13 | M-13 | S2 | Music volume is always 85 % of master and never returns to "follow master" |
| 14 | M-14 | S2 | Daemon down looks the same as "no music found" |
| 15 | M-15 | S2 | Shuffle and repeat are stored twice and can disagree after a UI restart |
| 16 | M-16 | S3 | Seek steps are −5 s / +10 s; a held seek sends a blocking command per repeat |
| 17 | M-17 | S3 | Hints disagree with the keys (queue, equaliser, fullscreen, now playing) |
| 18 | M-18 | S3 | Now playing: position shown three times, "options" key shows speed, 9-key row |
| 19 | M-19 | S3 | Invented cover art; Home and now playing draw different covers for the same song |
| 20 | M-20 | S3 | "random" replaces the current song with no way back |
| 21 | M-21 | S3 | Full player opened from a game: MENU opens the Control Center, START opens Settings |
| 22 | M-22 | S3 | Durations are blank until a song has been played once |
| 23 | M-23 | S3 | Performance risks: 15 fps full redraws for a 1 Hz clock, list rebuilt per key press |
| 24 | M-24 | S4 | Copy and labels: jargon, mixed spelling, breadcrumb does not name the open album |
| 25 | M-25 | S4 | Options sheet details: one-way speed cycle, stop, sleep without warning |

---

## S1 — broken promises

### M-01 · Library silently stops at 64 songs and 2 folder levels
- **Where:** `daemons/pocket-musicd/music_client.h:7` (`POCKET_MUSIC_MAX_TRACKS 64`), `daemons/pocket-musicd/main.c:208,221` (scan stops), `main.c:231` (`depth < 2`), `media_browse_draw.c:160-167` (count label).
- **Keys:** `a` (songs), then `l1` (folders), `a`.
- **Happens:** the repo test folder holds 101 MP3s; the folders tab lists all 101 (it reads the disk), while songs, albums and artists can show at most 64, chosen by directory order. Music stored deeper than `music/a/b/` never appears. Nothing on screen says songs are missing. (Code; the 101-item folder is a snapshot. The 64-song cut itself needs a running daemon: **unverified** on screen.)
- **Should:** every playable file under the music folder is listed, or the screen says how many were left out.
- **Fix:** make the daemon track table dynamic (target 5 000+; about 0.6 KB a track today, so shrink the strings or intern artist/album), page `LIST` (`LIST <offset> <count>`), scan to depth 6. Until then show `showing 64 of many songs` in the tab-row counter and lift `MAX_ITEMS` paths together. Note `LIST` / `LIBLIST` answer into a 16 KB buffer (`main.c:416`) and truncate silently when names are long. The new folder queue has the same 64-file cap (`main.c:278-280`).

### M-02 · No real queue
- **Where:** `media_browse.c:197-201` (`LIBSELECT <index>` only), `main.c:76,253` (library sorted by title), `main.c:320-328` (`NEXT` = index + 1), `media_screen.c:16-24` and `media_hud.c:73-105` ("up next" lists the active queue: the whole library, or one Files folder), `media_browse.c:171-178` (shuffle mix order is drawn, not played).
- **Keys:** `a, r1, a, a` (albums → open album → play track 1), wait for the song to end or press `r1` on now playing.
- **Happens:** the next song is the next title in the whole library A–Z, not the next track of the album. The same holds for artists, playlists and "shuffle mix" (its shuffled order exists only on screen). Album tracks are listed alphabetically because the daemon stores no track number (`main.c:22-29`). The "up next" panel shows every song with the cursor on the current one. The daemon now has a second queue for a folder opened from Files (`PLAYDIR`, `main.c:275-296,545-560`); nothing in the Music app uses it. (Code.)
- **Should:** pressing A on a track makes the list you were in the queue, starting at that track (ch. 1 §2.1: "loads parent list/album/folder as active queue").
- **Fix:** generalise the folder queue into one index queue: `QUEUE <start> <i,i,i…>` replaces it; `NEXT`/`PREV`/auto-advance/shuffle work inside it; `STATUS` gains `qpos`, `qlen` (it already carries `q=` and `gen=`). Read the track number tag and sort albums by it. The UI sends the visible list on A. Until that lands, title the panel `all songs` rather than `up next`.

### M-03 · Equaliser and sound fx change nothing
- **Where:** `media_session.c:234-257` (EQ only edits UI state), `media_session.c:280-281` (sound fx the same), daemon command list `main.c:457-602` (no EQ or FX command), toasts `media_sheets.c:42,156`.
- **Keys:** `select, right ×4, a` (equaliser), `l1`/`r1` or edit a band; `select, right ×6, a, down, a` (sound fx).
- **Happens:** ten sliders, six presets, seven effects, save/delete custom, toasts such as `sound fx: bass boost` — and the audio is untouched. Settings are also lost on restart (no keys in `core/prefs.c`). (Code.)
- **Should:** a control that does nothing is not shown (§6.7.1 states the same rule for the mixer: "MUST NOT present a non-functional slider").
- **Fix:** remove the `eq` key and the `sound fx` row until `audio_engine` has a DSP stage; then add `EQ <10 gains>` and persist it. If kept as a preview, label the panel `coming soon` and drop the toasts.

### M-04 · Favourites are not saved and are tied to list position; no user playlists
- **Where:** `media_session.h:101` (`liked_music[index]`), `media_session.c:327-335`, `media_browse.c:127-134` (the playlists tab is three fixed rows).
- **Keys:** `select, right ×6, a, a` (options → favourite), then restart the UI or add a file and rescan.
- **Happens:** the like lives in RAM only. It is stored against the song's index in the title-sorted list, so adding or removing any file moves every like after it onto a different song. The playlists tab offers `Liked Songs`, `All Tracks` and `Shuffle Mix`; there is no way to make or load a playlist, and liking takes seven presses from now playing and is impossible from the library. (Code.)
- **Should:** likes survive a reboot and follow the file; playlists exist.
- **Fix:** store likes by path in a small file next to prefs. Load `.m3u`/`.m3u8` from `music/playlists/` (made on a PC or the Web Companion). Give the library a like action on Y, and show the state in the row.

### M-05 · Held D-pad fires skip commands on the in-game music row
- **Where:** `games_pause.c:53-54`, `games_menu_sub.c:82-83`, repeat timing `main_repeat.c:4-7` (380 ms, then 90 ms, then 45 ms).
- **Keys:** in a game: `menu, down`, hold `right`.
- **Happens:** every repeat sends `NEXT`; the daemon opens a new file each time. After half a second the user is a dozen songs away and the audio stutters. The same row shows three glyphs (prev, play, next) that cannot be focused one by one. (Code; rate **unverified** on device.)
- **Should:** a held direction never repeats a destructive or expensive command.
- **Fix:** see `in-game-music.md` §3–§4: skip moves to L1/R1 (not repeated), the row opens the lite player on A.

---

## S2 — dead ends and major friction

### M-06 · Empty "liked songs" shows the wrong empty state
- **Where:** `media_browse_draw.c:176-179`, `media_browse.c:268-270`.
- **Keys:** `a, r1, r1, r1, a` (snapshot).
- **Happens:** `no music found · copy audio files to the music folder on sd1.` with an `open files` button, although four songs are in the library. A opens Files.
- **Should / fix:** `no liked songs yet` / `press y on a song to add it here.`; no button; hint `[L1 R1] tab  [B] back`.

### M-07 · Library ↔ now playing round trip is lossy
- **Where:** `shell/shell.c:98-104,165-168`, `media_browse.c:197-201,278`, `media_browse_draw.c:133-152,212`.
- **Keys:** `a, select, b` (snapshot: Home, not the library). `a, down, a` on the row with the play marker.
- **Happens:** (1) SELECT from the library opens now playing with "came from library" cleared, so B returns to Home and the library cursor is gone. (2) The only other way to reach now playing is A on a song, which restarts it from 0:00 even when it is the one already playing. (3) The mini display at the bottom looks like a control but cannot be focused, and SELECT is not in the hints.
- **Fix:** A on the already-playing row opens now playing without `SELECT`. When SELECT is pressed inside the media screen in browse mode, keep `from_browse = 1`. Add `[SEL] now playing` to the library hints while something is loaded.

### M-08 · Lists wrap
- **Where:** `media_browse.c:204-205` (library), `media_screen.c:41-42` (queue), `media_sheets.c:129-130,152-153,161-162` (sheets), `media_screen.c:76-77` (key row).
- **Keys:** `a`, hold `down`.
- **Happens:** the cursor passes the last row and continues from the top. Chapter 0 §5.4 says long lists clamp "so rapid holding never overshoots back to the top". Hold-to-repeat exists (`main_repeat.c`), so this now happens on every long hold. (Code.)
- **Fix:** clamp in `step_nav` and the queue. Short fixed sheets (≤ 7 rows) may keep wrapping.

### M-09 · Left/Right page the library by 8 rows
- **Where:** `media_browse.c:206-207`; Settings model `settings_screen.c:42,60`.
- **Keys:** `a, right`.
- **Happens:** Left/Right jump 8 rows, with no hint. A held Right covers 90 rows a second. In Settings, Left means "back to the sidebar" and Right/A means "enter"; here the same keys throw the cursor. Tabs can only be changed with L1/R1. (Code.)
- **Fix:** Left = up one level (album → album list, subfolder → parent, top level → no-op). Right = same as A on rows with a chevron. L2/R2 = page (letter on songs, as now). Up from row 0 focuses the tab strip, where Left/Right change tab and Down or A returns to the list; L1/R1 stay as the shortcut.

### M-10 · Tab switch resets everything
- **Where:** `media_browse.c:217-221`, shared cursor `media_browse.c:18-20`.
- **Keys:** `a, r1, a` (inside an album), `r1, l1`.
- **Happens:** back on albums the album is closed and the cursor is on row 1. A mistaken shoulder press loses the user's place. (Code.)
- **Fix:** keep `sel`, `scroll` and the open group per tab.

### M-11 · Folders tab
- **Where:** `media_browse_draw.c:99-108,210`, `media_browse.c:224-226,239-243`, `media_browse.c:241` (`media_music_play_file`), daemon `PLAYFILE` `main.c:522-544,570-575,609`.
- **Keys:** `a, l1` (snapshot), `a` on a folder, `a` on a file.
- **Happens:** (1) at the music root the hint says `[B] up`, but B leaves to Home. (2) Rows show raw names such as `001. Gwen Stefani - Hollaback Girl [Explicit].mp3` plus a second `mp3` column, no duration. (3) `parent folder` is a row with a right-pointing chevron, duplicating B. (4) A file plays through `PLAYFILE` as a one-off: next/prev jump to an unrelated library index, the counter reads `01 of 64`, the artist reads `Local Music`. The same file opened from the Files app now queues its folder (`media_music_play_in_folder`, `media_session.c:192-203`), so the two entry points behave differently. (5) Folders with more than 128 entries are cut without notice (`MAX_ITEMS`, `media_browse.c:85`). (1–3 snapshot; 4–5 code.)
- **Fix:** hint `[B] back` at the root. Strip the extension, drop the ext column, show duration when known. Remove the parent row (B and Left do it). Call `media_music_play_in_folder()` here too so the folder becomes the queue, as Files does; keep `PLAYFILE` as its fallback only.

### M-12 · The "visualiser"
- **Where:** `media_hud.c:16-34,46-70`, `media_viz.c:54-80`, `media_screen.c:136,149`, `media_sheets.c:168-183`.
- **Keys:** `select, x` (snapshot).
- **Happens:** (1) X is labelled `visualiser`, but with display mode `art` or `none` it shows a cover or two lines of text. (2) The control panel never hides for music (`media_hud.c:46` hides it for video only), so 156 px of chrome stay on a "fullscreen" view. (3) The bars are computed from a clock (a fixed 125 bpm kick/snare), not from the audio: they dance the same over silence, speech or a ballad. (4) The style cannot be changed here; it takes options → display & visualiser → two zones → A. (5) Y leaves fullscreen to open the queue, and B then lands on now playing, not back in the visualiser. (1, 2 snapshot; 3–5 code.)
- **Fix:** X always shows the visualiser (mode `viz` when the stored mode has none). Hide the panel after 3 s while playing, any key shows it. Left/Right change style with a toast; cut the list from 15 to about 5. Either feed real levels from the daemon (a 16-band peak block in `STATUS`) or call it `ambient` — do not present a fake meter as a spectrum. Open the queue over the visualiser.

### M-13 · Music volume is a hidden, permanent 85 %
- **Where:** `media_session.c:22` (`music_vol = 85`, `game_vol = 40`), `media_session.c:213-223`, daemon default `main.c:47`, game exit `game_overlay_screen.c:124` (no reset), now playing readout `media_now.c:52-57`.
- **Keys:** in a game: `menu, up ×3, a` (audio mix, snapshot shows `music volume 85%`).
- **Happens:** music always plays at master × 85 %. Now playing shows only the master number. The value can be changed only inside a game and then stays for normal listening. §6.7.1 requires the opposite: default `Follow Master`, cleared when the game ends, never leaking outside a game. Game volume defaults to 40 % where the spec says 100 %. (Code + snapshot.)
- **Fix:** `in-game-music.md` §6.

### M-14 · Daemon down looks like an empty library
- **Where:** `media_session.c:91-94` (stderr only), `media_browse_draw.c:176-179`; `music_client.c:28` connects with no timeout on send/receive.
- **Keys:** stop `pocket-musicd`, then `a`.
- **Happens:** `no music found · copy audio files…`. The user is sent to copy files that are already there. If the daemon is alive but stuck (opening a large file under its lock), every UI command blocks the render thread. (First part snapshot; the stall is **unverified**.)
- **Fix:** a separate state: `music is starting` / `one moment.` with a retry every 2 s, and `music could not start` + `restart music` after 10 s. Add 250 ms socket timeouts.

### M-15 · Shuffle and repeat live in two places
- **Where:** UI `media_session.c:43-47,336-342`; daemon `main.c:49-50,513-521`; `STATUS` (`main.c:604-613`) reports neither.
- **Happens:** the UI starts with both off and never asks the daemon. Launching a port exits the UI while the daemon keeps running; afterwards the keys show off while playback still shuffles. Neither survives a reboot. (Code; the port path is **unverified**.)
- **Fix:** add `shuffle=` and `repeat=` to `STATUS`, make the daemon the owner, persist them there.

---

## S3 — inconsistencies

### M-16 · Seeking
- **Where:** `media_screen.c:72,140,148`, `media_session.c:97-106,161-163`.
- **Happens:** Left = −5 s, Right = +10 s, unlabelled. A held direction sends `SEEK` then `STATUS` (two socket round trips, an audio seek under the daemon lock) on every repeat. (Code; cost **unverified**.)
- **Fix:** ±10 s both ways, hint `seek 10 s`. While held, add up the steps and send one `SEEK` every 150 ms; move the thumb locally at once.

### M-17 · Hints that disagree with the keys
| Screen | Hint shown | Actual keys | Where |
| :--- | :--- | :--- | :--- |
| Queue | `select · play · close` | also Left/Right/L2/R2 = ±5 rows, Y = close | `media_screen.c:38,43-44,186` |
| Equaliser | `navigate/adjust · preset · quick save · close` | Y = bypass (unhinted); A enters band edit (unhinted); `delete custom` is always a red key even with nothing to delete | `media_sheets.c:67-68,196`, `media_sheets_draw.c:56-57` |
| Fullscreen | bar text says `L2/R2 seek`, drawn panel says `◀▶ seek · L1 R1 skip` | both work | `media_screen.c:188` vs `media_hud.c:63-64` |
| Now playing | no skip hint | L1/R1 skip | `media_screen.c:199` |
| Options | `select · choose · close` | Y also closes | `media_sheets.c:128` |

**Fix:** one hint string per state, generated next to the handler; show every key that acts.

### M-18 · Now playing layout
- **Where:** `media_now.c:49-51,94-129`, `media_screen.c:228-239` (snapshot `select`).
- **Happens:** (1) track position appears three times: `playing · 01 of 04`, the queue key `01/04`, the hint meta `track 01 / 04`. (2) The `options` key shows `1.00×`, so it reads as a speed key. (3) Nine keys in one wrapping row: play → options is six presses; Up/Down only toggles between the row and the scrub bar. (4) `shuffle` and `repeat` legends sit 8 px lower than `prev`/`next` (`media_now.c:102`). (5) Repeat-all and repeat-off differ only by a small LED.
- **Fix:** keep the position once (status line). `options` shows `···` or nothing. Two rows: transport (5 keys) above, `queue · sleep · options` below, Up/Down between rows, no wrap. Align legends. Label repeat `repeat all` / `repeat one` / `repeat off`.

### M-19 · Cover art
- **Where:** `media_art.c:60-92` (generated shapes), Home card vs `media_now.c:43-44`.
- **Keys:** Home, then `select` (snapshots: mountains on Home, a disc on now playing, same song).
- **Happens:** every track gets invented art (ch. 1 §2.2: "never invent fake art"), and the two screens seed it differently. Embedded art is never read.
- **Fix:** one seed function shared by both screens now. Later: read embedded/folder art once per track change into a single 320 px texture, with a plain music tile as fallback.

### M-20 · "random"
- **Where:** `media_browse.c:256-267`, hint `media_browse_draw.c:212-214`.
- **Happens:** X instantly replaces the playing song with a random one (from the whole library unless an album is open) and jumps to now playing. There is no undo, and `random` is not the same thing as the `shuffle` key one screen away. (Code.)
- **Fix:** rename to `shuffle all` (or `shuffle album`): turn shuffle on and start the list. Do not act when nothing would change.

### M-21 · Full player opened from a game
- **Where:** `games_pause.c:55`, `shell/shell.c:160-175`.
- **Keys:** in a game: `menu, down, x`, then `menu` or `start` (snapshots).
- **Happens:** the full now playing screen opens (cover, waveform, visualiser one press away). MENU opens the Control Center, which offers sleep, restart and power off while an unsaved game sits in memory. START opens Settings. Chapter 2 §1.5 says "B or MENU returns straight to the game". B does return correctly.
- **Fix:** `in-game-music.md` replaces this entry; if the full player is kept as an option, MENU must return to the game and START/L3 must be ignored while a game is loaded.

### M-22 · Durations
- **Where:** `main.c:187` (`dur_sec = 0` at scan), `main.c:336` (filled when played), `media_browse_draw.c:77-78`.
- **Happens:** the duration column is empty for every song not yet played this boot. (Code; **unverified** on screen.)
- **Fix:** read the duration during the scan (header only), or drop the column.

### M-23 · Performance risks (all unverified on device)
1. **15 fps for a clock.** While music plays the loop redraws 1024×768 every 66 ms (`frontend/src/main.c:294-306`). Now playing changes once a second. It draws an 80-bar anti-aliased waveform, the scrub ruler and nine keys each time. → Redraw on input or when `pos_sec`/track/state changes; 2 fps is enough. Keep 30 fps for the visualiser only.
2. **List rebuilt on every key.** `media_browse_on_action` invalidates and rebuilds (`media_browse.c:212`); in folders that is `readdir` + one `stat` per entry, twice per press (`:229` and the render build), up to 22 times a second on a held key, on exFAT. → Cache the listing per folder; rebuild on enter, on the 2 s timer, or when the daemon count changes.
3. **Quadratic grouping.** `build_music_groups` compares every track with every group (`media_browse.c:136-141`) and `qsort`s on each rebuild. Harmless at 64; at 5 000 tracks (M-01) it must become sort-then-unique, built once.
4. **Preview under a veil.** The display & visualiser sheet animates a preview while a full-screen alpha veil is blended every frame (`kb.c:117-119`, `media_sheets_draw.c:152`). → Static thumbnail, or no preview.
5. **Blocking IPC on the render thread.** Every command is `connect` + write + read, then a second round trip for status (`media_session.c:104-105`); polled every 400 ms (`frontend/src/main.c:343-346`). → Timeouts (M-14), coalesced seeks (M-16), no status call after `VOL`.
6. **Cover cache** is two render-target textures up to 460 px (`media_art.c:95-97`), about 1.2 MB. Fine; do not add more slots.

---

## S4 — polish

### M-24 · Copy and labels
- Jargon for this audience: `art+viz`, `viz`, `none`, `eq`, `sound fx`, `sd1 / music · mp3 flac wav ogg`. Prefer `cover + visualiser`, `visualiser`, `text only`, `equaliser`, `sound effects`, `music folder on the sd card`.
- `up next` names a list of all songs (M-02). `0 of 0 · 16 : 9` is used as a caption for the empty video list (`media_browse_draw.c:184`).
- Spelling: `favourite`, `equaliser`, `visualiser` here, `customize` in the pause drawer (`games_pause.c:179`). Pick one.
- `favourite` (options) vs `Liked Songs` (playlists): one word for one thing; `liked` is shorter.
- Group and playlist names are drawn in Title Case (`Liked Songs`, `All Tracks`, `Shuffle Mix`); they are chrome, so lowercase.
- Hints and breadcrumbs are written in Title Case and lowercased at draw time. Works, but the source disagrees with the rule; write them lowercase.
- With an album open the breadcrumb still reads `music / albums`; the album name appears only at 16 px on the right of the tab row (`media_browse_draw.c:162,217-225`). Use `music / albums / <name>`.
- Songs rows are numbered 1…n in an A–Z list (the number carries no meaning) and omit the album.

### M-25 · Options sheet
- `speed` cycles one way through five values (`media_session.c:347-352`); getting back from 1.5× takes four presses. Use Left/Right. Question whether music needs speed at all.
- `stop playback` empties now playing; the breadcrumb still says `now playing` above `nothing playing`.
- The sleep timer pauses with no fade and no warning toast (`media_session.c:72-77`; ch. 0 §6.4 asks for a 15 s fade).
- `favourite` shows `off`/`on` text; a toggle (`kb_toggle`) would match Settings.

---

## What already works well

- Keybed styling, sizes and the accent jobs are followed throughout; text is clipped with ellipsis; overlays suppress focus underneath.
- Empty states for "no music" and "nothing playing" are clear and have one obvious action.
- The library list is cached between frames and the playing row is marked in every view.
- B from now playing returns to the library with the cursor kept when you came from there.
- The daemon starts silent and the music/video session rule holds in every path read.

## Suggested order of work

1. M-02 queue + M-01 cap (daemon protocol; everything else builds on it).
2. M-03 remove dead controls; M-04 persist likes by path.
3. M-05, M-08, M-09, M-07 input fixes (small, UI only).
4. M-13 + `in-game-music.md`.
5. M-23.1 redraw-on-change, then the S3/S4 list.

---

## Tags and cover art (implemented Dec 2026)

**Tags.** `pocket-musicd` reads tags during the library scan (`daemons/pocket-musicd/music_tags.c`, `music_tags_xiph.c`): ID3v2.2/2.3/2.4 (TIT2 TPE1 TPE2 TALB TRCK TPOS TYER/TDRC; ISO-8859-1, UTF-16 with or without BOM, UTF-16BE, UTF-8; whole-tag and per-frame unsynchronisation, extended headers, data-length indicators, v2.4 frames written with plain instead of syncsafe sizes), ID3v1/1.1 fallback, FLAC Vorbis comments, Ogg Vorbis / Opus comments and WAV LIST/INFO. At most 384 KB is read per file and picture frames are seeked over. Durations come from the same read: FLAC STREAMINFO, MP3 Xing/Info/VBRI (else a CBR estimate), the last Ogg granule, the WAV data size. A malformed tag gives empty fields, never a crash (desktop ASan + UBSan over generated edge cases and 400 000 mutated files).
Fallbacks: title → file name; artist → `Artist - Title` in the file name → empty; album → the folder name (not for files in the music root) → empty; track → the file name's number. Empty fields are worded `unknown artist` / `unknown album` by the UI.

**Tag cache.** `<conf dir>/music_tags.cache` (next to `music.conf`): a text line per file, `size mtime dur track disc year title artist album albumartist path` (tabs, path last), keyed by path + size + mtime. Loaded only for a scan, rewritten only when a file was parsed or the file set changed. Desktop, 5 000 generated MP3s on tmpfs: 72 ms without the cache, 30–32 ms with it (warm page cache both times; on the SD card the uncached case also pays one open + read per file). Daemon RSS with 5 000 tracks: 12 MB on desktop, of which about 5.9 MB is the track table and the rest shared libraries (libpulse is desktop only).

**Protocol.** `LIST` / `LIBLIST` lines are now `dur|title|artist|album|folder|liked|track|disc|year|albumartist`; artist, album and albumartist may be empty. New `PATH <gen> <l|q> <index>` → `OK <path>` for a library (`l`) or active-queue (`q`) row while the list generation is still `gen`, else `ERR`. The UI parser (`music_client.c`) and `pocket-webd` (`src/music.rs`) split fields by position and accept older, shorter lines.

**Library views.** Albums group by album + album artist and show a 48 px cover thumb, the album artist (else artist) and the track count; artists group by album artist, else artist; album tracks sort by disc, track, then title (artists: album first).

**Cover art.** `frontend/src/domains/media/media_artwork.c` (texture cache, one worker thread) and `media_artwork_load.c` (the job). Nothing is extracted during the scan: the first time a screen draws an album, its art is requested; the worker asks the daemon for the file (`PATH`), then tries the disk cache, the embedded picture (ID3 APIC/PIC type 3 preferred, else the first; FLAC PICTURE; Vorbis METADATA_BLOCK_PICTURE), then `cover` / `folder` / `front` / `album` `.jpg/.jpeg/.png` in the file's folder (any case). Images over ~6 MP or 4096 px a side are refused before decoding (the folder image is tried next). One decode is centre-cropped and box-downscaled to 320 px (now playing; fullscreen scales it to 400 / 460) and 48 px (album rows, lite player), and both go to `<prefs dir>/music-art/<key>-<size>.art` (16-byte header `PMA1`, w, h, signature of the file's size + mtime and its folder's mtime; then raw RGB24; w = h = 0 records "no art"). The key is album artist + album, so one decode serves a whole album (singles: artist + title). At most 64 of the 300 KB big files are kept (oldest removed); thumbs are 7 KB each. Textures: 4 big + 40 thumbs, least recently drawn evicted. A finished job wakes the main loop with one SDL user event; there is no polling and no extra redraw. Snapshot mode (`dev_snapshot_active()`) reads and writes no art cache.
Where art shows: now playing, the fullscreen art modes, the albums list, the lite player card (48 px thumb). Home and the web companion still show no real art.
