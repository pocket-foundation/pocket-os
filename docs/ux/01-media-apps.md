# Chapter 1 — Home, Music & Video Applications

This chapter specifies every screen, sub-screen, sheet, focus order, button mapping, and state for **Home**, **Music**, and **Video**.

---

## 1. Home Screen

### 1.1 Layout & Geometry (`960 × 596 px` Content Box)

Home is divided into three vertical focus zones:

1. **Zone 0 — Now Playing Hero Card (`960 × 152 px`, `y = 90`, `radius 20`, `margin-bottom 18`):**
   - **Active State (Music or Video loaded):**
     - Fill `hero_bg`, `2 px hero_border` (or `3 px focus_border` when focused).
     - Left: `116 × 116 px` cover art (`SDL_Texture` or flat neutral fallback tile if missing).
     - Center (`flex: 1`):
       - Kicker (`16 px` Bold `accent`): `▶ Now Playing · Speaker · Sleep 30m` (or `❚❚ Paused · WH-1000XM5`). Shows active output route + sleep timer when active.
       - Title (`26 px` ExtraBold `hero_ink`, `font_draw_ellipsis`).
       - Subtitle (`18 px` Medium `hero_muted`): Artist name (Music) or `Ch 4/12 · MKV` (Video).
       - Scrub row: `02:14 / 04:03` (`16 px` Bold `hero_muted`) + `10 px` progress bar (`hero_track` / `accent` fill + `20 px` thumb).
     - Right: `64 × 64 px` circular status ring (`3 px hero_ink` border) displaying Pause/Play glyph (`28 px`).
     - **Actions when Hero Card is focused:** `A` opens the active Player (Music Now Playing or Video Controls); `X` toggles Play/Pause in place without leaving Home; `L1/R1` skips Prev/Next track.
   - **Idle State (`media_session_now_title()[0] == '\0'` — per `docs/empty-states.md` H1):**
     - Replaces the dark active hero with a neutral card (`surface` fill, `2 px border`, `3 px focus_border` when focused) rendering the `empty_state_render_row()` contract:
       - Icon `PH_PLAY` (`26 px` outline `muted`), Title `Nothing playing yet` (`19 px` Bold `text`), Body `Play something and it will appear here.` (`16 px` Regular `muted`).
       - Zero fake `0:00 / 0:00`, zero fake `40%` progress bar, zero `RESUME` badge.
       - Pressing `A` opens Music Library.

2. **Zone 1 — 3×2 App Launcher Grid (`960 × 350 px`, `y = 260`, `margin-bottom 18`):**
   - 3 columns × `308 px` wide, 2 rows × `166 px` tall, `18 px` gap (`radius 18`).
   - Row 0: `Music`, `Video`, `Games`.
   - Row 1: `Photos`, `Reader`, `Files`.
   - Resting tile: `surface` fill, `2 px border`, `36 px` icon + `22 px` Bold label (`text`).
   - Focused tile: `accent` fill, `3 px focus_border`, `accent_fg` icon + label.
   - Optional subtle item-count subtitle (`16 px`, hidden when count is `0`, never fake numbers).

3. **Zone 2 — Bottom Quick-Action Strip (`960 × 58 px`, `y = 628`, 2 × `471 px` pills, `18 px` gap, `radius 16`):**
   - Left pill: `28 px` Clock/History icon + **`Recent Activity`** (`22 px` Bold) — opens the canonical cross-media **Recent Activity** screen (Chapter 2 §6). Shows a subtle `accent` dot only when new activity exists since last visit (never fake counts).
   - Right pill: `28 px` Gear icon + **`Settings`** (`22 px` Bold) — opens Settings.
   - Resting state: `surface` fill, `2 px border`, `text` ink.
   - Focused state: `accent` fill, `3 px focus_border`, `accent_fg` icon + label.

### 1.2 Home Focus Traversal & Button Map

- **Default Focus on Boot:** `Music` tile (Row 0, Col 0).
- **Vertical Traversal:** Hero Card ↔ Row 0 (remembers last column `0..2`) ↔ Row 1 ↔ Zone 2 Quick-Action Strip (`Col 0` maps to `Recent Activity`, `Col 2` maps to `Settings`, `Col 1` maps to last-visited Zone 2 pill; `Left`/`Right` moves between `Recent Activity` and `Settings`).
- **Button Map:**
  - `D-Pad / Left Stick`: Move focus across zones, grid, and bottom quick-action strip.
  - `A`: Open focused app / Recent Activity / Settings / Active Player (on Hero Card).
  - `X`: Toggle Play/Pause when Hero Card is focused (no-op when idle).
  - `Y`: Jump directly to **Recent Activity** from any Home zone (mirrors the visible `[Recent Activity]` quick-action pill).
  - `SELECT`: Jump directly to active Media Player (or Music Library if idle).
  - `START`: Jump directly to Settings (mirrors the visible `[Settings]` quick-action pill).
  - `MENU`: Open Control Center Overlay.
  - `L3`: Open Universal Search.
  - `B`: No-op on Home.
- **Hint Bar:** `[A] Open  [Y] Recent  [SEL] Player  [MENU] Quick  [L3] Search` | Right meta: Active Theme Name (e.g., `Light Lime`).

### 1.3 Continue vs. Recent Rules (Requirements §13.5.5)

Home and per-app shelves strictly separate **Continue** (resume-ready in-progress items) from **Recent** (chronological usage history):

- **Recent Activity** is a canonical history of what the user recently launched, played, watched, or read; it MUST include items that are finished, paused, skipped, or no longer resumable. Completing an item MUST NOT remove it from Recent Activity.
- **Continue Watching** (Video) and **Continue Reading** (Books/Manga/PDF) include ONLY items with meaningful incomplete progress and a supported resume action. Completing an item MAY remove it from a Continue view without affecting Recent Activity.
- **Continue Listening** distinguishes an active Music queue (shown in the Home Hero Card) from a resumable Audiobook or Podcast position.
- **Continue Playing (Games)** MUST NOT imply that every emulator or game can resume from an arbitrary point: show **`Resume`** ONLY when a valid, compatible save state or session-restoration mechanism exists; otherwise show **`Launch`**.
- **Restarting** an item updates activity and progress according to media-specific rules without deleting earlier session history.

---

## 2. Music App

The Music App has two primary levels — **Music Library** and **Music Now Playing** — plus **Fullscreen Visualizer Mode** and **3 Modal Sheets** (Equalizer, Queue/Playlists, More).

### 2.1 Music Library Browse (`‹ Music / Library`)

- **Filter Pill Strip (`48 px`, `L1/R1` switches tabs):**
  - Primary tabs: `Songs`, `Albums`, `Artists`, `Playlists`, `Folders`, `Favorites`, `Recent` (horizontal scroll-into-view keeps active pill visible; count right-aligned, e.g., `124 tracks`).
- **Two-Level Drill-Down:**
  - `Songs` / `Favorites` / `Recent`: 5 visible `72 px` rows (`12 px` gap). Each row shows `44×44 px` album thumb or `PH_MUSIC` icon box, Title (`21 px` Bold), `Artist · Album` (`16 px` `muted`), Duration (`18 px` right-aligned). Currently playing track displays animated accent bars or `PLAYING` badge (`ok`).
  - `Albums` / `Artists`: 3×2 Poster Grid (`306×254 px`) for Albums, or `72 px` List Stack for Artists. Pressing `A` pushes Level 2 (Album Tracklist / Artist Albums) with updated breadcrumb (`‹ Music / Albums / Hurry Up...`) and `B` returns to Level 1 preserving cursor.
  - `Playlists`: Lists user playlists + `Liked Songs` + `All Tracks`. Pressing `X` opens Playlist Options (`Play`, `Shuffle`, `Rename` via OSK, `Delete` with confirmation — never deletes source files). As built: `new playlist…`, `liked songs`, then the playlists by name (no `All Tracks` row: that is the Songs tab); see §2.5.
  - `Folders`: Starts at `SD1 / Music`. Subfolders show `..` as row 0 (`Parent Folder`), folder rows with item count, and audio files.
- **Library Button Map:**
  - `A`: Play selected track (loads parent list/album/folder as active queue and opens Now Playing) or drill into Album/Artist/Playlist/Folder.
  - `Y`: Quick Action Sheet on focused item (`Play Next`, `Add to Queue`, `Add to Playlist`, `Toggle Favorite`, `Track Info`). As built (§2.5): on a song `play next`, `add to queue`, `add to playlist…` and `favourite` (in a playlist also `move` and `remove from playlist`); on an album, artist, playlist or folder entry Y opens the add-to-playlist picker directly. `Track Info` is not built (Now Playing options › `info`).
  - `X`: Sort / Filter Sheet (`Title A–Z`, `Artist`, `Recently Added`, `Duration`, `Shuffle All`).
  - `L1/R1`: Switch Library tab. `L2/R2`: Page Up/Down (5 rows).
  - `SELECT`: Jump to Now Playing without changing track; `B` there returns to the library. The mini bar shows a `SEL` chip.
  - `X` on a song list: a random row plays (`[X] Random`); on an album / artist row: that group plays shuffled (shuffle turns on, `[X] Shuffle`).
  - `L1` / `R1` switch tabs; each tab keeps its cursor, scroll and open album / artist / playlist.
  - `B`: Step up 1 library level, or return to Home.
- **Empty States:** `M1` (`No music found` + `Open Files` pill) and `M2` (`This folder is empty`) per `docs/empty-states.md`.

#### 2.1.1 Music library as built (2026-12-23): wall and panel

The list above is the first design. What the code draws (`media_browse_draw.c` picks one of three layouts per view, `mb_mode()`):

| view | layout | module |
|---|---|---|
| `songs`, `artists`, `playlists`, `folders` | full-width rows (letter rail on `songs`) | `media_browse_rows.c` |
| `albums` | **cover wall**: 4 across in Console UI, 5 in Modern UI; album and artist under each cover | `media_wall.c` |
| an open album, artist, playlist or `liked songs` | **panel + rows**: details panel left (Console `352 px`, Modern `236 px`), the songs right | `media_page.c` |

- **Wall.** `Left` / `Right` move one album, `Up` / `Down` one row, `L2` / `R2` a page (in row lists `Left` / `Right` still page). The next row peeks in; on the last row the row before it stays in view. Focus is `kb_focus_cell`; the album that plays carries the play marker. An album without art shows the flat stand-in tile with the music icon: no art is invented.
- **Panel.** Cover (a playlist or artist with songs from 4 or more albums gets a 2 × 2 mosaic of the first four), the name on up to 2 lines, what it is (album artist, `various artists`, `artist`, `playlist`, `your favourites`), `n songs · n min`, then the year (album) or the album count (artist). It is the place where a long name can be read whole. The facts are worked out once per opened group, not per frame.
- **Rows in an open album** show the track number, not the cover again, and name the artist only when it differs from the album's. Rows of an artist or playlist keep their own cover thumb.
- **Modern rows** carry a `44 px` cover thumb on `songs`, `artists` and `playlists` (they showed a running number before).
- **Crumb:** `music / albums / <album>` (the open group is named; it was only the count before). The counter top right reads `n songs` inside a group.
- **Covers** come in three sizes from one decode (`media_artwork_load.c`): `320` (players, Console panel), `208` (wall, Modern panel) and `48` (rows); only cells in view ask for one, the decode runs on the art worker, the disk cache keeps the newest 256 mid and 64 big files.
- Buttons are unchanged (`A` open / play, `Y` actions or add to playlist, `X` random / shuffle / playlist options, `L1` / `R1` tab, `SELECT` player, `B` up).

### 2.2 Music Now Playing Screen (`‹ Music`)

- **Top Bar Right:** Codec/bit-depth badge (e.g., `FLAC 24-bit`, `MP3 320k`) + Clock + Battery.
- **Content Layout (`960 × 596 px`, vertically distributed):**
  1. **Stage Row (`220 px` tall):**
     - Center: `220 × 220 px` Album Art (`radius 20`, `2 px border`). If no embedded/folder art exists, render clean neutral `surface` tile with `PH_MUSIC` outline icon + track index (`01`) — never invent fake art.
     - Left & Right flanks: Flat **Dotted Equalizer** (`4 cols × 5 dots`, `7×7 px` rounded dots, `6 px` gap, `accent` active / `border` dim) driven by live audio levels (frozen dim when paused).
  2. **Track Metadata (centered):**
     - Track Title (`28 px` ExtraBold `text`, `font_draw_ellipsis`, max `880 px`).
     - `Artist · Album` (`20 px` Medium `muted`, `font_draw_ellipsis`, max `880 px`).
  3. **Zone 0 — Scrub Bar (`820 px` wide, centered):**
     - `10 px` track (`border` fill, `accent` progress, `20 px` thumb).
     - Time row (`18 px` Bold `muted`): Elapsed (`02:14`) left, Remaining (`-01:49`) center (optional), Duration (`04:03`) right.
     - When focused (`3 px focus_border` card wrapper): `Left`/`Right` seeks `±5 s`; holding accelerates to `±15 s/step`.
  4. **Zone 1 — Transport Row (`76 px` tall, centered, `44 px` gap):**
     - 5 focusable controls: `Shuffle` (`28 px` icon, `accent` when On) · `Prev` (`36 px`) · **Play/Pause Hero** (`76×76 px` circle, `accent` fill, `3 px focus_border` when focused) · `Next` (`36 px`) · `Repeat` (`Off` / `All` / `One` badge).
  5. **Zone 2 — 4-Button Action Dock (`960 × 80 px`, 4 × `228 px`, `16 px` gap):**
     - `[Equalizer]` · `[Visualizer]` · `[Playlist / Queue]` · `[More]`
     - Each button is `80 px` tall (`radius 16`, `28 px` icon + `18 px` Bold label). Active/focused button uses `accent_soft` fill + `3 px focus_border`.
- **Buttons and layout as built:** §2.2.0 (2026-12-23) and §2.2.1. The zone and dock sketch above is the first design; the built screen has no focus and one button per action.
- **Hint Bar:** `[X] Fullscreen  [Y] Options  [R3] Stop  [B] Library`: only what the key deck does not show (§2.2.0). No right meta.
- **Empty State:** `P1` (`Nothing playing` + `Open Library` pill) when no track is loaded.

#### 2.2.0 One player screen for songs and videos: stage + key deck (as built 2026-12-23)

User request: "player easy to use … intuitive. 1 rule: no navigate around button, hotkeys only." Both players read top to bottom the same way, in both interfaces: **what plays** (the stage), **what the buttons do** (the key deck), and a hint bar with the four things the deck does not show. Nothing takes focus. Code: `media_now.c` (song stage), `media_vctl.c` (video stage), `media_deck.c` (the deck, shared).

- **Stage, song.** Modern: one display window `960 × 392` with the cover (`344 px`; no art = the neutral tile), the state line (`playing · 03 of 10`) and the music volume, the title (`36 px`, up to two lines), artist (`22 px`), album (`18 px`), the elapsed time (`64 px`) with left / total; the scrub ruler under it (display only). Console: a glass card with the cover (up to `368 px`), a state pill, title (title size, one or two lines), artist, album, a progress bar and the time at display size.
- **Stage, video.** Modern: the preview `696 × 392` with the `X fullscreen` pill, beside it a display window with state, queue position, title (up to five lines), time, left and total; the scrub ruler under both. Console: a centred preview (up to `704 × 396`) with a state pill and the `X fullscreen` pill, title and time under it, then the progress bar. Stopped (§3.2.1): the preview is the stopped card.
- **Key deck** (same place, same order on both kinds).
  - Row 1, transport, in time order: `L2` back 30 / 60 s · `←` −10 s · `L1` prev · **`A` play / pause** · `R1` next · `→` +10 s · `R2` forward 30 / 60 s. Modern: seven Keybed keys (the play key wide and yellow); a key that does nothing now (stopped video, single item) is muted and loses its chip. Console: one line of chips and labels (`A pause`, `L1 R1 skip`, `◀▶ seek 10 s`, `L2 R2 seek 30 s`).
  - Row 2, the item's four switches with their value: `↑` · `↓` · `F1` · `F2`. Song: `favourite on/off` · `up next 03 / 10` · `shuffle` · `repeat`. Video: `subtitles` · `up next` · `speed` · `aspect`. A value that does not fit (Console text at 130 %) is left out whole, never cut.
- **Hint bar (Modern):** `[X] Fullscreen  [Y] Options  [R3] Stop  [B] Back`.
- **Console, since 2026-12-31: the keys stand where they are on the handheld** (user: "can you make it like controller layout, so i dont get confused"; approved mock `docs/player-keys-mock.html`; `media_pad.c`). It replaces the dock and the hint bar on both players and in fullscreen, always at the same place (y 520 to 768):
  - Outer corners `L1` and `R1`, inside them `L2` and `R2`, the time and its bar between. Left the arrows as one cross, middle `F1` and `F2`, right `A B X Y` as a diamond, `R3` below. Each says what it does **now**; switches show their value under their name. With A and B swapped the jobs change places, not the letters.
  - A key that does nothing now is dark with grey words (one film: `L1` / `R1`; nothing playing: all but `A` Library and `B`). A pressed key lights up for 160 ms.
  - Stage, song: the cover 424 px (kept at that size since then, `MEDIA_ART_BIG`), title up to three lines, artist, album; "Paused" only when paused. Stage, film: the picture 754 × 424, "Paused" on it only when paused; the title is in the top bar. Fullscreen: the same keys as the overlay, the title in the lower left corner.
  - Sheets and the Control Center still have the hint bar: `hint_text()` returns `""` only while the keys are on screen (`shell_has_hintbar()`).
  - The zone is drawn into a texture when something in it changes and copied otherwise.
- **Shared meaning.** `A`, `Left` / `Right`, `L1` / `R1`, `L2` / `R2`, `Down`, `X`, `Y`, `R3`, `B` do the same on a song, a video and in both fullscreen views. Only `Up`, `F1`, `F2` belong to the kind, and the deck names them. In a game the same jobs are on other buttons because the game owns the D-pad and `A`; the pause menu's music card shows them (chapter 2 §1.5).

#### 2.2.1 Music Now Playing — direct buttons, no focus (2026-12-09)

User decision ("the music player should use hotkeys instead of navigating around buttons"): Now Playing works like Video Controls (§3.2.2). Nothing takes focus and no key shows a focus ring; every action has its own button, and each on-screen key is a **legend** that shows that button as a `kb_keychip` (`kb_keychip_on()`, so the chip never shares the key's tone). Why: the old map (scrub ruler, then a row of 9 keys) took up to 8 presses to reach the options key and hid seek behind a zone change; one button per action is one press and the same in Console and Modern UI.

| button | action | key that shows it |
|---|---|---|
| `A` | play / pause | `play` / `pause` (`A` chip + glyph) |
| `Left` / `Right` | −10 s / +10 s | hint bar |
| `Up` | favourite on / off, toast `added to liked songs` / `removed from liked songs` (2026-12-23; was nothing) | deck row 2 `favourite` (↑ chip, `on` / `off`) |
| `R3` | stop playback (toast `stopped`; also in the fullscreen visualiser, which it leaves). Elsewhere R3 does nothing; L3 stays global search | – |
| `Y` | options sheet (user decision 2026-12-11: `Y` is the menu on music and video, the same sheet; `Y` closes it again) | `options` (`Y` chip) |
| `Down` | Up Next (queue; the same on a video since 2026-12-23) | deck row 2 `up next` (↓ chip, `07 / 12` position) |
| `X` | fullscreen visualiser (as video's `X` = fullscreen) | hint bar |
| `F1` | shuffle on / off, toast `shuffle on` | `shuffle` (`F1` chip, LED) |
| `F2` | repeat: cycle off → all → one, toast `repeat all` | `repeat` / `repeat 1` (`F2` chip, LED) |
| `L1` / `R1` | previous / next track | `prev` / `next` (glyph) |
| `L2` / `R2` | seek −30 s / +30 s (2026-12-12) | hint bar only |
| `B` | back (library / `shell_back()`) | hint bar |

**The music plays in a browser (2026-12-26, `media_remote.c`):** Now Playing, the media card (Control Center, in-game menu), Home and the lock screen say `playing on chrome on mac` (or `paused on …`, `tap play on …`, `can't play on …`). All keys keep their job and control the browser; `L2` / `R2` set the browser's volume. **`R3` = play here**: the sound comes back at the same place (toast `the sound is back here`); it is not stop while a browser plays. Toasts: `… went away, music paused`, `tap play on … to hear it`, `… can't play this song`. A game mutes only this device. Starting a video here stops the music in the browser too.

- **Keys on screen:** the key deck of §2.2.0 replaced the 2026-12-09 key row (`shuffle F1` · `prev L1` · `play A` · `next R1` · `repeat F2` | `queue ↓` · `options Y`).
- The **equaliser** and **sleep timer** keys left the row; both are rows in the options sheet. The two playlist rows open the picker for the current song and the keyboard for the queue (§2.5). `B` in the equaliser, sleep timer, display or info sheet returns to options with the cursor kept.
- **Options rows (2026-12-12, user request "rearrange the Y menu, add info").** Music and video use one order: `info`, `up next`, `stop playback` (third: on the first screen in Console, never under the opening cursor; media audit 2026-12-13), the kind's own everyday rows; then a plain `more options` label and the compact rows (the pause drawer's pattern, chapter 2 §1.5: a complete menu, no door, the d-pad keeps scrolling). The cursor opens on `info`.

  | | everyday rows | more options (compact) |
  |---|---|---|
  | song | `info` · `up next` · `stop playback` · `add to playlist…` · `favourite` · `sleep timer` | `fullscreen visualiser` · `display & visualiser` · `equaliser` · `crossfade` · `replaygain` · `save queue as playlist` |
  | video | `info` · `up next` · `stop playback` · `subtitles` · `audio track` · `sleep timer` | `repeat` · `speed` · `aspect` |

  - **Why stop closes the everyday group** (both kinds; video had it first, "Y, A = stop"): a red, destructive row under the opening cursor stops playback on a habitual `Y`, `A`; `R3` is now the one-press stop on both kinds (Video Controls' stop key shows the `R3` chip), so the menu row only has to be easy to find. Last in the group keeps it on the first screen in both UIs, apart from the rows above it, and in the same place on a song and a video.
  - Video `subtitles` / `audio track` (value: the track in use) open the same sheets as `Up` / `Down` (§3.4); closing them (`B`, or `A` on an audio track) returns to options with the cursor kept, `Y` closes everything. Stopped (§3.2.1): toast `play the video to choose tracks`. `aspect` cycles like `F2`; `speed` like `F1`.
  - No `lyrics` row (lyrics were removed, D14) and no `speed` row: playback speed is video only (user decision 2026-12-13, D18). Shuffle / repeat on a song stay on `F1` / `F2`.
- **Options sheet look (2026-12, shared by music and video `Y`, `media_sheets_draw.c`):** one row per setting = icon tile · label · value · chevron slot (kept on every row so values and chevrons share one column); `stop` is a red tile with a red label (inverse when focused in Console); on/off settings (`favourite`) show a toggle; Modern 640 px wide with 64 px everyday rows and 56 px compact rows (18 px labels), Console 760 px with 84 px / `ui_px(72)` rows (`secondary_px` labels) and 8 px gaps; the `more options` label (`kb_section_label`) sits above the first compact row; centred between the top bar and the hint bar with ≥ 24 px clear, scrolling by pixels (the focus slides, `kb_focus_slide`) with an `n / m` counter. Sleep timer, display & visualiser, subtitles and audio sheets follow the same placement; the subtitles / audio sheets draw only the tracks that exist.
- `F1` / `F2` also work in the fullscreen visualiser (as on Video, where they are speed / aspect). Left / Right in fullscreen seek ±10 s like everywhere else.
- The scrub ruler is display only.

#### 2.2.2 Stop is a clean stop (user decision 2026-12-23)

"Music already stopped, but in the in-game menu the music is still there. We need a clean stop." Stop (`R3`, options › `stop playback`, Home's stop key, the web companion) unloads the song; this replaces the stopped state of 2026-12-11 (song kept as `stopped`). Pause is the way to keep the spot.

- **Daemon:** `STOP` closes the decoder and the PCM and leaves no current item: `STATUS` has an empty title (`stop=0` stays in the line for older readers). The queue and its position are kept, so a hardware play key starts that item from `0:00`. A song stopped while the output is released is not brought back by `ACQUIRE`. A video item of a mixed queue is unloaded the same way.
- **Everywhere:** Home, the Control Center, the lock screen, the library and the in-game menu show nothing playing, because nothing is.
- **The player does not close** (2026-12-11, kept): Now Playing stays open and shows its empty state, `[A] Open Library  [B] Back`.

**Play always does something** (2026-12-11): on a song it plays; on a video item it asks the UI to start it; when the item's file is gone it goes on to the next one that is there (toast `file unavailable, skipped`); when pocket-musicd is released (Bluetooth: a video or game had the stream) and nothing holds the output any more, the UI sends `ACQUIRE` and plays; with the daemon not running it says `the music service isn't running`. After a UI restart a queue that sits on a video shows that video stopped on Video Controls. Root cause of "play does nothing" (2026-12-11): the engine's "a sound is loaded" check stayed true after a stop or a video item had closed the track, so a resume reported playing with no sound; it now tracks whether a track is on the stream.

#### 2.2.3 Info sheet (options › `info`, 2026-12-12)

Read-only facts of the current item; the same sheet for a song and a video (§3.2.3). Built in `media_info.c` (rows) and `media_info_draw.c`.

- **Look:** the options panel's frame and placement (Modern 640 px, Console 760 px), title `info`, right of the title `song` / `video`, or `1–10 / 16` when the list scrolls. No focus: a two-column table, label in `muted` (16 px Modern, `meta_px` Console), value in `text` (18 px semibold Modern, `secondary_px` Console), rows 46 px / `ui_px(60)`. Labels are chrome (lowercase); values keep their case (tags, file names, paths). A long value ends in `…`; the path keeps its head and its file name with `…` in the middle. A field that is not known is left out, never `unknown`.
- **Keys:** `Up` / `Down` scroll one row; `B` back to options (cursor kept on `info`); `Y` closes everything; `A` does nothing. Hint `[Up/Down] Scroll  [B] Back`.
- **Song rows** (pocket-musicd `INFO`, read once when the sheet opens; tags and stream headers of the current file, `daemons/pocket-musicd/music_info.c`): `title` (tag, else the player's title), `artist`, `album`, `album artist`, `track` (`3 · disc 1`), `year`, `genre` (ID3 numbers such as `(17)` read `Rock`), `duration`, `format` (`mp3`, `flac`, `ogg vorbis`, `opus`, `wav (pcm)`), `sample rate` (`44.1 khz`), `bit depth` (FLAC / WAV: `16-bit`), `channels` (`mono`, `stereo`, `5.1`), `bitrate` (CBR MP3 frame or Vorbis nominal, else `… kbps average` from file size and duration), `replaygain track` / `replaygain album` (`-6.21 db · peak 0.988`), `file size`, `path`.
- **Daemon:** `INFO` → `INFO\n` then `key=value` lines for the current item (`path`, `size`, `title`, `artist`, `album`, `albumartist`, `genre`, `track`, `disc`, `year`, `dur`, `codec`, `rate`, `bits`, `ch`, `kbps`, `kbps_avg`, `rg_track`, `rg_album` (1/100 dB), `rg_tpeak`, `rg_apeak` (1/100000)); only known fields are sent. The stream facts come from headers `mtag_read` already reads (MP3 frame, FLAC STREAMINFO, Vorbis / Opus id header, WAV `fmt `); they are not stored in the tag cache.

### 2.3 Fullscreen Visualizer Mode (`1024 × 768` Edge-to-Edge)

Built in `frontend/src/domains/media/media_fs.c` (2026-12-09 redesign: no boxed display window, no light panel).

- **Entry / exit:** `X` from Now Playing, or options › `fullscreen visualiser` (§2.2.1). `X` or `B` returns to Now Playing without stopping playback; `Y` leaves it and opens the options sheet, `Down` leaves it and opens Up Next. No top bar, no hint bar.
- **Canvas:** the whole screen in `display_bg` (dark in all 3 themes); text in `display_ink` / `display_muted`, playback state and progress in `display_yellow`. Flat: no scrim, glow, shadow or gradient.
- **Layout** (Console px / Modern px):

```
 y 40  +--------------------------------------------------------------+
       |                                                              |
       |      hero: visualiser (Art+Viz, Viz), the cover at 320 px    |
       |      (Art) or a big elapsed clock (None), x 40..984          |
       |                                                              |
 ~460  +--------------------------------------------------------------+
       [cover]   ■ playing · 2 of 4                 caption 20 / 16
       [184 /    Midnight City Drive                title 40 / 32
       [ 168 ]   Kavinsky & Neon · Night Drive OST  artist 24 / 20
       [     ]   01:12 ━━━━━━━━━━●─────────── 04:05  times 20 / 16, line 10 / 6
 overlay only:
       (A) pause  (◀▶) seek  (L1 R1) skip  (Y) queue  (B) back
```

  - The cover sits in the lower third only in `Art+Viz`; in `Viz`, `Art` and `None` the text starts at the margin (x 56). The real cover is scaled once into a cached texture (never per frame); without one the generated placeholder is used.
  - Caption marker: `display_yellow` while playing, `display_muted` when paused (same words as Now Playing: `playing` / `paused · n of m`).
  - Progress line: elapsed (`display_ink`), a `display_line` track with a `display_yellow` fill (display only), total (`display_muted`), tabular figures.
- **Overlay (key legend):** shows on entry and on any key, hides `2.8 s` after the last key, playing or paused (seeking with `Left` / `Right` / `L2` / `R2` while it is hidden shows it only while seeking: it hides ~0.5 s after the last seek step; play / pause and prev / next show it normally); `B` while it is up hides it at once (legend `B hide`), `B` again leaves fullscreen. It is only the legend row (keycaps in the display palette: `A` blue, `B` green, neutral chips on `display_line`, labels `display_muted`), so nothing else moves when it hides; the progress line and title stay.
- **Keys:** the same as Now Playing, except `Up` = visualiser style (the next of the five; the favourite switch is on Now Playing and in options). `Down` Up Next and `Y` options leave fullscreen; `X` back to Now Playing; `B` hides the overlay first, then back. **Legend (2026-12-23):** two lines in the deck's order (§2.2.0): `A pause · L1 R1 skip · ◀▶ 10 s · L2 R2 30 s`, then `↑ style <name> · ↓ up next · F1 shuffle <v> · F2 repeat <v> · Y options · X exit`; values are dropped before anything is cut.
- **Styles (user decision 2026-12-13, D16):** five, chosen in options › `display & visualiser`: `peaks` (spectrum bars with falling peak caps, the default), `horizon` (layered skyline over a beat-pulsing sun), `grid` (3D terrain mesh scrolling towards you), `lanterns` (swinging paper lanterns glowing with their band), `sleepy moon` (a moon that wakes when it gets loud, drifting clouds). Ribbon, mirror bars, faders, starfield, strings, helix, sparks, bouncy keys, rocket and dance line were removed with their code (`media_viz.c`, `media_viz_fun.c`).
- **Power:** one full-screen frame per redraw, capped at 30 fps (`media_viz_frame_ms()` → 33 ms in `main_wait_frame_ms()`, like the live stick view); the visualiser runs at that rate only while visible and playing (`media_screen_viz_visible`); otherwise the idle tick applies (`media_screen_wait_ms`: 4 Hz on Now Playing / Video Controls while the time moves, 1 Hz elsewhere).

### 2.4 Music Modal Sheets

1. **Equalizer Sheet (`840 × 560 px` centered modal):**
   - Top row: `EQ Enabled` toggle + Preset selector (`Flat`, `Warm`, `Bass Boost`, `Vocal`, `Acoustic`, `Electronic`, `Custom`) + `Preamp` (`-12 dB` to `+12 dB`).
   - Main body: **10 vertical band sliders** (`31 Hz`, `62 Hz`, `125 Hz`, `250 Hz`, `500 Hz`, `1 kHz`, `2 kHz`, `4 kHz`, `8 kHz`, `16 kHz`, `-12 dB` to `+12 dB`, `1 dB` steps).
   - `Left`/`Right` selects band, `Up`/`Down` adjusts gain, `Y` resets to `Flat`, `X` saves as Custom Preset, `B` closes and persists per-output profile.
2. **Queue & Playlist Management Sheet (`760 × 520 px`):**
   - Header: `Up Next · 14 tracks` + `Clear Queue` / `Save as Playlist` actions.
   - 5 visible `72 px` rows; focused track supports `A` (Jump to track), `Y` (Reorder mode — `Up`/`Down` moves track, `A` drops), `X` (Remove from queue — never deletes playlist or file).
   - As built (2026-12-09, `media_queue.c`): title `up next`, position `n / m`, and `clear` + `save as playlist` keys in the header, focused with `Up` from the first row (`Left` / `Right` between them; the list clamps at both ends, no wrap). `A` jumps; `Y` picks the song up (`moving` on its row, `Up`/`Down` carry it, `A` put here, `B` put back); `X` removes it from the queue (toast `removed from up next`; the last song stays). Removing the playing song goes on to the next one (paused stays paused; none after it: stop). The first edit turns the library queue into a list queue, so the library's own order never changes. `clear` asks first (`clear up next?`, cancel first) and keeps only the playing item (daemon `QCLEAR`). Video keeps the old sheet (`A` jump, `B` / `Y` close).
3. **More Sheet (`600 × 520 px` action list):**
   - `Sleep Timer` (`Off`, `15m`, `30m`, `45m`, `60m`, `End of Track`, `End of Album`, plus `Then Suspend` toggle), `Repeat Mode` (`Off` / `All` / `One`), `Shuffle` (`On` / `Off`), `A-B Repeat` (Set A → Set B → Clear), `Audio Output` (Speaker / Wired / BT device picker), `Track Info` (codec, sample rate, bitrate, path; built as options › `info`, §2.2.3), `Display Off (Audio-Only)`.

### 2.5 Playlists (as built 2026-12-09)

Built in `daemons/pocket-musicd/music_playlists.c` (storage) and `frontend/src/domains/media/media_playlists.c` (client), `media_pl.c` / `media_pl_draw.c` (sheets, picker, keyboard, confirmation), `media_browse*.c` (Playlists tab, rows, move mode), `media_queue.c` (Up Next). Same screens and keys in Console UI and Modern UI; every action shows its key chip in the hint bar.

**Storage.** One `.m3u8` per playlist in `<music>/playlists/` (the folder pocket-musicd already scanned; on the device `/mnt/SD1/musics/playlists`, on the SD card). UTF-8, `#EXTM3U`, then per item `#EXTINF:<seconds>,<artist> - <title>` and the path relative to the playlists folder when the song is inside the music folder (`../Night Drive/01 Midnight City Drive.mp3`), else absolute. `.m3u` files are read too and keep their name when edited. Only pocket-musicd writes: each edit rewrites the file as `<file>.tmp` and renames it over the old one, rescans the folder and bumps the list generation, so the UI refetches `PLAYLISTS` once (no polling). A video file that is there lists as a `video` row and plays in the mixed queue (§4, 2026-12-11). Any other item whose file is not in the library is kept: it lists as an unavailable row (its `#EXTINF` text or file name, `unavailable · file not found`, muted), is skipped when the playlist plays, and can be moved or removed. Names: 1–40 characters, no `" * / : < > ? \ |`, no leading or trailing space or dot, unique ignoring case. Up to 200 playlists, 2,000 items each (an add past that adds what fits).

Daemon commands (tab-separated, each answers `OK …` or `ERR <name|exists|none|io|full|range|empty>`): `PLNEW <name>[\t<src>]`, `PLADD <name>\t<src>` (answer `OK <added> <items>`), `PLRM <name>\t<pos>`, `PLMOVE <name>\t<from>\t<to>`, `PLREN <name>\t<new>`, `PLDEL <name>`; `src` is `q` (the queue), `c` (the current song), `i:<i,i,…>` (library songs) or `p:<path>` (a file, or the audio and video files directly in a folder, in Files' name order). `PLAYLISTS` lists `name|i,i,-1,-2,…` per playlist (`-2` = a video, §4) plus `?<pos>|<label>` per unavailable item. Up Next edits: `QMOVE <from> <to>`, `QRM <pos>`, `QADD <pos> <library index>` (pos `-1` = right after the item the daemon plays now; answers `OK <pos>`), `QCLEAR`. An edit (or a shuffle / repeat / crossfade change) in the last moment before a track change, when the player already decodes the next track, makes that track the current one first and applies to it.

**Playlists tab.** Rows: `new playlist…` (plus tile, `name it, then add songs with y`), `liked songs` (star tile), then the playlists by name with their song count; header `n playlists`.

| key | on `new playlist…` | on `liked songs` / a playlist |
|---|---|---|
| `A` | keyboard: new empty playlist, then it opens | open |
| `Y` | – | add the whole list to a playlist (picker) |
| `X` | – | options: `play`, `shuffle`, `rename`, `delete playlist` (liked songs: `play`, `shuffle`) |

**Inside a playlist.** Header `<name> · n`. `A` plays from that row (unavailable rows: toast `this song is unavailable`), `Y` song sheet, `X` the playlist's options (also on an empty playlist, whose empty state reads `<name> is empty` / `press y on a song, album, artist or folder, then add to playlist.`), `B` back to the list with the cursor kept. Edits are keyed by name, so a rename or delete never leaves the view on the wrong playlist.

**Song sheet** (`Y` on a song, titled with the song): `play next` / `add to queue` (daemon `QADD -1 <lib>` / `QADD <count> <lib>`; a song added right after the current one plays next even with shuffle on (one shot); nothing loaded: the song plays; toasts `plays next` / `added to up next`), `add to playlist…` (opens the picker; `B` there returns to the sheet), `favourite` (toggle), and inside a playlist `move` and `remove from playlist` (red; toast `removed from <name>`). An unavailable row offers only `move` and `remove from playlist`.

**Move mode** (song sheet › `move`): the row shows `moving`, the header `moving · 3 of 12`; `Up`/`Down` carry it, `A` puts it here (one `PLMOVE`, toast `moved`), `B` puts it back. Nothing is written until `A`.

**Picker** (`add to playlist`, `n playlists`): `new playlist…` first, then the playlists with their song count; one that already has the song reads `added` (blue) and adding it again says `added again to <name>`. Toasts: `added to <name>`, `added 3 songs to <name>`. Opened from `Y` on a song (via the sheet), album, artist, liked songs, a playlist or a Folders-tab file / folder, and from Now Playing options › `add to playlist…` (the current song).

**Keyboard** (`core/osk`): `new playlist` (submit `create`, default `playlist n`, the first unused number), `save queue as playlist` (submit `save`; from Up Next's header key or Now Playing options), `rename playlist` (submit `rename`, pre-filled, line `was <name>`). A bad or taken name reopens the keyboard with the reason (`names can't contain /`, `a playlist with that name already exists`). Toasts: `created <name>`, `saved as <name>`, `renamed to <name>`; `B` returns to the panel it came from.

**Delete** (options › `delete playlist`): `delete <name>?`, `removes the playlist only. its songs stay on the card and in your library.`, keys `cancel` (green, focused first) and `delete playlist` (red); `Left`/`Right` choose, `A` confirms, `B` cancels. Toast `deleted <name>`.

Not built yet: `play next` / `add to queue`, select mode (several songs at once), remove duplicates / missing, an "add again?" question, following a rename or move made in Files, playlists on SD2.

---

## 3. Video App

> **Critical Design Requirement (P0):** Opening a video ALWAYS lands on **Video Controls** with the embedded `libmpv` preview first. Video Controls MUST include an **explicit, visible `Fullscreen` key that shows its button (`X`)** directly in the UI (not focusable: nothing in the players takes focus, §2.2.0) **in addition to** the `X` hardware shortcut. Never rely on a hidden shortcut alone.

### 3.1 Video Library Browse (`‹ Video`)

- **Filter Pill Strip (`48 px`, `L1/R1`):** `All`, `Movies`, `Series`, `Continue`, `Folders` (count right-aligned).
- **3×2 Poster Grid (`306 × 254 px` cards, `20 px` gap):**
  - Art box (`282 × 158 px`): Video thumbnail (`SDL_Texture`), bottom-right duration badge (`2:46:13`, `16 px` Bold on `#1C1D20`), and a `6 px` `accent` **resume progress bar** along the bottom edge of the thumbnail when `0 < pos < 95%`.
  - Title (`20 px` Bold, `font_draw_ellipsis`).
  - Subtitle (`16 px` `muted`): `Resume 1:24:16` (in `accent` or bold when resumable), `Dual Audio`, `ASS Subtitles`, or `Movies · MKV`.
- **Series & Folders Drill-Down:**
  - `Series`: Poster grid of Shows → Level 2 Season/Episode list (`72 px` rows with episode number, title, duration, watched checkmark).
  - `Folders`: Starts at `SD1 / Videos` with `..` parent row and folder/video rows.
- **Resume Prompt Behavior:**
  - When selecting a video with a saved timestamp (`pos > 15 s` and `remaining > 30 s`), either resume directly (if Settings → Video → Auto-Resume is On) or open a compact **Resume Modal (`520 × 240 px`)**:
    - Title: `Resume DUNE Part Two?`
    - Options: `[Resume from 1:24:16]` (default focus, `accent`) · `[Start from Beginning]` (`surface_2`).
    - `B` cancels back to Library.
- **Empty States:** `M3` (`No videos found` + `Open Files` pill) and `M4` (`Nothing to resume`) per `docs/empty-states.md`.

#### 3.1.1 Video library as built (2026-12-23): panel and rows

The poster grid, `movies` / `series` tabs and resume modal above are not built. As built: tabs `all`, `folders`, `not finished`; `all` and `not finished` use the same **panel + rows** layout as an open album (§2.1.1), `folders` stays a file list.

- **Row:** a 16:9 picture, the title, `folder · ext`. **Panel** (the focused video): the picture large, the whole title on up to 3 lines, `folder · ext`, then `playing now` / `paused` / `watched n%` / `not started`, and the length (once the video has been played) and file size. The size is one `stat` per cursor move, never per frame.
- **Pictures** (`media_vthumb.c`, `video_thumb.c`): an image next to the file (`<name>.jpg` / `.png`, shown whole) or the frame saved when the video was last left; otherwise a flat tile with the video icon. Nothing is decoded from a video that was never played, and nothing is scanned: only rows in view ask, one background job loads them (newest request first), 14 textures are kept.
- **Progress:** a yellow (`play`) bar along the bottom edge of the picture for a video stopped part way.
- **`Y` = add to playlist** (new; the video library had no `Y`): the same picker as for songs, since playlists and queues are mixed (§4). With the music service down it toasts `the music service isn't running`. On `folders` it works on video rows.
- **Hints:** `[A] Watch  [Y] Add to Playlist  [L1/R1] Tab  [B] Home`.
- `A` resumes from the saved spot, as before.

### 3.2 Video Controls Screen (`‹ <Video Title>`) — Embedded `libmpv` Preview

- **Top Bar Right:** Active `CC` badge (highlighted `accent` when subtitles are On) + Clock + Battery.
- **Content Layout (`960 × 596 px`):**
  1. **Zone 0 — Live `libmpv` Preview Stage (`960 × 316 px`, `radius 18`, `margin-bottom 14`):**
     - Renders live in-process `libmpv` software texture (`MPV_RENDER_API_TYPE_SW` → `SDL_Texture`) centered with correct aspect ratio on `#0E0F11` letterbox matte.
     - **Top-right focusable Fullscreen Button (`48 px` tall, `padding 0 16 px`, `radius 12`):**
       - Displays `PH_CORNERS_OUT` expand icon (`24 px`) + **`Fullscreen`** (`18 px` Bold) + subtle `X` keycap badge.
       - Resting: `#1A1B1E` fill, `2 px #4A4D55` border, `#FFFFFF` ink.
       - Focused (when Zone 0 is active): `accent` fill, `3 px focus_border`, `accent_fg` ink. Pressing `A` enters **Fullscreen Video Playback** immediately.
     - Bottom-center subtitle preview rendered by `libmpv` directly onto the video frame.
  2. **Zone 1 — Scrub Bar (`960 × 52 px`, `margin-bottom 12`):**
     - `10 px` track (`border` / `accent` fill + `20 px` thumb); `18 px` Bold timecodes: `1:24:16 / 2:46:13` left, `-1:21:57 left` right.
     - When focused (`3 px focus_border` card wrapper): `Left`/`Right` seeks `±10 s` (hold accelerates to `±30 s`).
  3. **Zone 2 — Transport Row (`72 px` tall, centered, `28 px` gap, `margin-bottom 14`):**
     - **6 focusable buttons:**
       `[-10s]` · `[Prev]` (previous video in the queue/folder) · **[Play / Pause]** (default focus) · `[Stop]` (ends playback and stays on Video Controls in the stopped state, see §3.2.1) · `[Next]` (next video) · `[+10s]` (2026-12-07: prev/next step videos, not chapters; `L2`/`R2` still step chapters or 1/6 jumps) · **`[Fullscreen]`** (`168×54 px` pill with expand icon + `Fullscreen` label, `accent` when focused).
     - Having `[Fullscreen]` explicitly in the Transport Row (and mirrored in Zone 0 preview header) guarantees that a D-pad user sees and reaches Fullscreen within 1–3 clicks without ever needing to guess a hotkey.
  4. **Zone 3 — 5-Button Action Dock (`960 × 76 px`, 5 × `180 px`, `15 px` gap):**
     - `[Audio: EN]` · `[Subs: EN]` · `[Aspect: Fit]` · `[More]`
     - Each button is `76 px` tall (`radius 14`, `24 px` icon + `16–18 px` Bold label).
     - `[More]` opens the Video More Sheet: `Playback Speed` (`0.5×–2.0×`), `A-B Loop`, `Sleep Timer`, `Screen Brightness`, `Audio-Only on Screen Off`, `Stream Info` (resolution, codec, FPS, decoder).

- **Video Controls Button Map:** superseded by §3.2.2 (2026-12-09: no focus, A = play/pause).
- **Leaving the player pauses (user decision 2026-12-13, D15).** `B` from Video Controls (to the library or back) and Home / another app while a video plays pause it; opening the player again (the same video from the library, Home's card, the app switcher) plays on from the same spot. `B` in fullscreen only returns to Video Controls (no pause). Screen off keeps its own setting (Settings → games & apps → `video when the screen goes off`: pause / keep audio). Built in `media_screen.c` (`left_player`: at once for `B`; for Home / another app at the next status sync, ≤ 0.4 s, or the next idle wait) and `media_video.c` (`media_video_pause_on_leave` / `_resume_on_return`).
- **Empty State:** `P2` (`No video loaded` + `Open Library` pill).

#### 3.2.1 Video Controls — stopped state (2026-12-07)

Geometry below is the built Keybed layout (`media_vctl.c`), not the older zone sketch above. Stop never leaves the screen; it unloads the file and shows what Play will do.

- **Meaning.** Stopped ≠ paused. Stop calls `video_player_stop()` (saves the resume point, unloads the file, frees the preview texture; nothing polls or redraws while stopped). The video stays the **current item**: title, meta, queue and queue index, and the last known duration are kept. The session remembers the file path, whether the title is a custom (Files) one, and the stop position, so Play can start the same file again even when it came from Files without a folder playlist. `has_current()` for video becomes `video_player_active() || stopped`.
- **Start point (`start_at`).** Settings → games & apps → `videos start` decides: `Resume` → the stop position, but `0` if it was `< 5 s` or within the last `10 s` (the same rule `save_position()` uses to delete the watch-later entry); `Restart` → `0`. Everything on screen shows `start_at`, never a position Play will not use.
- **Preview (`32,86` `768×432`, black matte, frame unchanged).** No live frame. Centered stack, center x `416`:
  - `ICON_VIDEO` `36 px`, `display_muted`, centered at y `236`.
  - Title `26 px` `FONT_SEMIBOLD` `display_ink`, max `640 px` (`font_draw_ellipsis`, centered by its measured width), text center y `286`.
  - Status `18 px` `FONT_MEDIUM` `display_muted`, `font_draw_tnum`, center y `324`: `stopped · play resumes at 0:42:10` when `start_at > 0`, else `stopped · play starts from the beginning`.
  - Chip copy: `stopped` (`playing` / `paused` while loaded; same chip geometry and colours).
- **Scrub ruler (`32,538` `768` wide).** Drawn at `start_at / dur` (`0` when the length is unknown), labels as today. **Not focusable** while stopped (seeking needs a loaded file).
- **Timecode display (`816,530` `176×132`).** Label `stopped` (`16 px`, `display_muted`) instead of `timecode`; big clock = `start_at` (`28 px`, `display_ink`); line 3 = `−` remaining from `start_at` (or `−--:--:--`); line 4 = queue position `video 03 / 12` (`16 px` tnum, `display_muted`) or `single video` when the queue has one item. Playing or stopped the line is the same: chapters are not shown (user decision 2026-12-13, D14).
- **Transport row (`y 594`, `h 68`, geometry unchanged).**
  | key | stopped | does |
  |---|---|---|
  | `−10 s` | disabled | — |
  | `prev` | enabled if queue `> 1`, else disabled | starts the previous video playing (leaves stopped) |
  | `play` | enabled, `KEY_PLAY`, `GLYPH_PLAY`, label `play` | starts this file at `start_at` |
  | `stop` | disabled | — |
  | `next` | enabled if queue `> 1`, else disabled | starts the next video playing |
  | `+10 s` | disabled | — |
  - **Disabled key** (no new token): same `kb_key` style and fill, label drawn in `muted`, its key chip hidden (§3.2.2); its button does nothing.
- **Right column.** `fullscreen` (plain `KEY_ALPHA` key) stays enabled: `X` = start playback at `start_at` **and** enter fullscreen. `subtitles` / `audio` are disabled (track lists need a loaded file): value `not loaded` in `muted`; Up / Down do nothing. `speed` / `aspect` stay enabled: values from prefs, applied when playback starts. Never show the placeholder labels (`English`, `JPN 2.0`) — `media_sub_label()` / `media_audio_label()` must not be called while stopped.
- **Buttons** (§3.2.2, no focus). `A` = play from `start_at`. `X` = play in fullscreen. Hardware play/pause = play. `L1`/`R1` = prev/next (only with queue `> 1`). `F1` speed / `F2` aspect still cycle (applied when playback starts). Left/Right, Up/Down, `L2`/`R2` do nothing. `Y` opens the options sheet. `B` behaves as when playing: back to the library if opened from it, else `shell_back()`; no extra step, no toast.
- **Hint bar:** `[A] Play  [X] Fullscreen  [L1/R1] Prev/Next  [Y] Options  [B] Library` — drop `[L1/R1] Prev/Next` with a queue of 1; `[B]` uses `back_label()`. No hint meta.
- **Leaving and coming back.** The stopped video stays current until another video starts, a crash/restart of the UI, or the file is found missing. Coming back to Video shows the stopped state, not `P2`. Top-bar pill and Home hero card treat a stopped video as not loaded (they show music if any, else `Nothing playing`): stopped is not "now playing".
- **Edge cases.**
  - Stop within the last `10 s` (or at EOF in the paused end state): `start_at = 0`; status reads `stopped · play starts from the beginning`.
  - Queue of 1: prev / next disabled, `L1`/`R1` no-op, timecode line 4 `single video`.
  - File gone (SD removed, deleted from Files or the web companion): checked only when Play / fullscreen / prev / next is pressed (no polling). Toast `video not found`, clear the stopped state, show `P2`. For prev/next, skip to the next existing file is not required; the toast + `P2` is enough.
  - Options sheet `stop playback` while playing lands here too (toast `stopped` stays).
  - Stopped in fullscreen (hardware path, if any): leave fullscreen first, then show the stopped state.

#### 3.2.2 Video Controls — direct buttons, no focus (2026-12-09)

> **R3 = stop** (2026-12-10, user decision): on Video Controls and in fullscreen, R3 (right stick click) stops the video (fullscreen closes; Video Controls shows the stopped state, §3.2.1). L3 stays global search.

User decision: on Video Controls **A is always play/pause**, wherever the eye is. The screen has no focus and no focus ring; every action has its own button, and each on-screen key is a **legend** that shows that button as a `kb_keychip` (drawn with `kb_keychip_on()` so the chip never shares the key's tone). Why: a 12-target spatial map (column beside the preview, ruler, row under both) cost 3–5 presses to reach subtitles or audio from the transport row and sent Up to the wrong place in one of the two layouts; one button per action is one press, the same in Console and Modern UI, and matches the fullscreen HUD and music habits (A play, L1/R1 skip). Nothing is lost for D-pad + A users: the D-pad itself carries seek and the track sheets.

| button | playing / paused | stopped (§3.2.1) | key that shows it |
|---|---|---|---|
| `A` | play / pause | play from `start_at` | transport `play`/`pause` (`A` chip + glyph) |
| `Left` / `Right` | −10 s / +10 s | — | transport `−10 s` / `+10 s` (← / → chips) |
| `Up` | subtitles sheet | — (not loaded) | deck row 2 `subtitles` (↑ chip, value) |
| `Down` | Up Next (2026-12-23; was the audio sheet, which is now only options › `audio track`) | Up Next | deck row 2 `up next` (↓ chip, position) |
| `F1` | speed: cycle 0.5×…2.5×, toast `speed 1.50×` | same (applied on play) | column `speed` (`F1` chip) |
| `F2` | aspect: cycle, toast `aspect fill` | same | column `aspect` (`F2` chip) |
| `X` | fullscreen | play in fullscreen | column `fullscreen` (`X` chip) |
| `Y` | options sheet (§2.2.1: `info` first, `stop playback` closes the everyday rows) | options sheet | hint bar |
| `R3` | stop (unloads the file) | — | transport `stop` (`R3` chip, 2026-12-12; was `Y` while stop was the sheet's first row) |
| `L1` / `R1` | previous / next video | same, queue `> 1` only | transport `prev` / `next` |
| `L2` / `R2` | seek −60 s / +60 s (2026-12-12; was chapter / jump) | — | hint bar only |
| `B` | back (library / `shell_back()`) | same | hint bar |

- Up / Down / F1 / F2 behave the same in fullscreen. A sheet opened from fullscreen (subtitles, Up Next, options) leaves fullscreen first, so it is drawn over Video Controls with its own hint bar; Left / Right in fullscreen seek `±10 s`.
- Layout per key: Modern column — chip where the old `01..04` index was, label and value after it; Console column — label and value left, chip right; fullscreen key — chip top-right (Modern) or right of the label (Console). Transport keys: chip + label (play also keeps its play / pause glyph); a disabled key hides its chip.
- **Console UI since 2026-12-31: §2.2.0, `media_pad.c`.** Before (2026-12-23): a centred `704 × 396` preview with the state pill and the `X fullscreen` pill on it, and a dock under it: title and time, the progress bar, then two rows of key chips at the Console text size. Row 1: `A` pause / play, `← →` seek 10 s, `L1 R1` prev / next, `R3` stop. Row 2: `↑` subs, `↓` audio, `F1` speed, `F2` aspect, each with its current value. A button that does nothing now (stopped, single video) is drawn muted. This replaces one line of small text (`A pause · L/R ±10s · Up sub:off …`).
- **Fullscreen key, as built:** nothing on Video Controls takes focus, so the fullscreen control is a visible pill on the preview that shows its button (`X fullscreen`), not a focusable one. `AGENTS.md` says the same since 2026-12-23.
- **Hint bar** (playing): `[X] Fullscreen  [Y] Options  [R3] Stop  [B] Library`; stopped: `[A] Play  [X] Fullscreen  [Y] Options  [B] Library`. Everything else is on the key deck (§2.2.0).
- **F1 / F2** ship unbound since 2026-12-09 (they were brightness − / +): screens get `ACT_F1` / `ACT_F2`; only Video Controls uses them today. Brightness stays on MENU + volume, the Control Center and Settings; Settings → buttons → shortcuts can still bind F1 / F2 to brightness (or anything else), and `pocket-inputd` then consumes the key.

#### 3.2.3 Video info sheet (options › `info`, 2026-12-12)

The info sheet of §2.2.3 for a video. Values come from libmpv, asked for once when the sheet opens with `mpv_get_property_async` (`video_info.c`): a synchronous read waits for mpv's core lock (5–20 ms a call during playback), so the ~18 reads are queued together and the replies arrive with the events drained on the UI thread; the rows fill in over the next frames (rebuilt when a reply lands, never polled). A property this mpv does not know (e.g. `codec-profile` on an older build) leaves its row out.

- **Rows:** `title` (`media-title`), `file` (only when it differs from the title), `container` (`file-format` + extension: `mp4`, `matroska (mkv)`, `webm`, `avi`), `duration`, `resolution` (`1280 × 720`), `frame rate` (`23.976 fps`), `video codec` + profile (`h.264 high`, `h.265 main 10`), `bit depth` (from `video-params/pixelformat`), `decoder` (`hardware (cedar)` when `decoder-desc` is `h264_cedar` / `hevc_cedar`, else `software`), `video bitrate` (`video-bitrate`; while mpv has not measured it yet: `bitrate` · `… kbps average` from file size and duration), `audio codec`, `audio channels`, `sample rate`, `audio track` (the track in use, `english (2 tracks)`), `subtitles` (`english`, `off`, `none`), `file size`, `path`.
- **Stopped** (§3.2.1, nothing loaded): `title`, `file`, `container`, `file size` (one `stat`), `streams` · `shown while the video plays`, `path`.

### 3.3 Fullscreen Video Playback Screen (`1024 × 768` Edge-to-Edge)

- **Canvas:** Edge-to-edge `1024 × 768` `#000000` matte with `libmpv` video rendered full viewport (`Fit` letterbox/pillarbox, `Fill` panscan crop, or `Stretch`).
- **Entry & Exit:**
  - **Entry:** Press `A` on either `Fullscreen` UI button in Video Controls, or press `X` hardware shortcut. Playback continues seamlessly without reloading `libmpv`.
  - **Exit:** Press `B`, press `X`, or select `[Exit Fullscreen]` in the HUD. Returns cleanly to Video Controls **without stopping playback**.
- **Auto-Hiding HUD Behavior:**
  - Hidden by default during uninterrupted playback for a pure cinema view.
  - Appears immediately on **any** D-pad, face button, or shoulder press (except `Vol +/-` and `FN1/FN2`, which show only the compact top Volume/Brightness OSD so they don't obstruct the movie).
  - Auto-hides after **`3.0 s`** of inactivity while playing.
  - **Stays visible indefinitely** while paused, while actively scrubbing, or while the `Y` Quick-Settings Drawer is open.
- **Console since 2026-12-31:** the overlay is the controller of §2.2.0 (`media_pad.c`). **Modern (`media_fs.c`, legend 2026-12-23):** the overlay is one flat `display_bg` band at the bottom (alpha 236, Console `240 px` / Modern `206 px`): state marker + title (no chapter text: removed 2026-12-13, D14), the same progress line as music (§2.3) and the two-line legend in the deck's order (§2.2.0): `A pause · L1 R1 skip · ◀▶ 10 s · L2 R2 60 s`, then `↑ subtitles <v> · ↓ up next · F1 speed <v> · F2 aspect <v> · Y options · X exit · B hide`. Shown on entry and any key, hidden `2.8 s` after the last key while playing, kept while paused. The spec below (top bar, quick-control bar) is not built.
- **Fullscreen HUD Layout (Flat Dark Scrim `rgba(12, 13, 16, 224)`, zero blur):**
  1. **HUD Top Bar (`y = 0..64`, `height 64 px`, `1 px #2A2E35` bottom rule):**
     - Left: Video Title (`22 px` Bold `#F4F3EF`, `font_draw_ellipsis`).
     - Right: Clock (`18 px`), Battery (`18 px`), and `[B/X] Controls` badge.
  2. **HUD Bottom Bar (`y = 608..768`, `height 160 px`, `1 px #2A2E35` top rule):**
     - **Row 1 (Scrub Bar, `y = 622`):** Elapsed (`1:24:16`, `18 px` Bold) · Full-width `10 px` scrub bar (`#2A2E35` / `accent` fill + `20 px` thumb) · Remaining (`-1:21:57`, `18 px` Bold).
     - **Row 2 (Focusable Quick-Control Bar, `y = 666`, height `48 px`, `12 px` gap):**
       `[Play/Pause]` · `[-10s]` · `[+10s]` · `[Subs: EN]` · `[Audio: EN]` · `[Aspect: Fit]` · **`[Exit Fullscreen]`**
       - Active focus uses `accent` fill + `accent_fg` ink + `3 px focus_border`.
     - **Row 3 (Hint Strip, `y = 724`):** `[A] Pause  [</>] ±10s  [L2/R2] 60 s  [Y] Options  [B/X] Exit`
- **Direct Fullscreen Shortcuts (Work Immediately Even When HUD Is Hidden):**
  - `A`: Play / Pause (when HUD is hidden or Play/Pause is focused) — or activate focused HUD control when HUD quick bar is navigated with `Up`/`Down`.
  - `Left` / `Right`: Seek `-10 s` / `+10 s` immediately (displays HUD scrub bar with live delta badge e.g., `+10s`, `+20s`; continuous hold scrubs smoothly with timestamp preview).
  - `Up` / `Down`: When HUD is hidden, adjusts Handheld Volume `±5%` (or enters HUD quick-control bar on first `Down` press — configurable; default: `Down` reveals & focuses HUD quick-control bar, `Vol +/-` hardware keys adjust volume).
  - `L2` / `R2`: seek −60 / +60 s (user decision 2026-12-12; chapters are no longer on a key).
  - `L1` / `R1`: Quick-cycle Subtitle track (`L1`) and Aspect Ratio (`R1`) with live feedback toast (`Subtitles: English [SRT]`, `Aspect: Fill`).
  - `Y`: Opens the **Fullscreen Quick-Settings Drawer** (`360 × 640 px` right-docked dark panel) containing: `Subtitles`, `Audio Track`, `Aspect Ratio`, `Playback Speed`, `Sleep Timer`, `Brightness`, `Exit Fullscreen`. Video remains playing behind it; `B` closes drawer.
  - `B` / `X`: Exit Fullscreen back to Video Controls.

### 3.4 Video Picker Sheets & End-of-File (EOF) Behavior

- **Chapters:** none (user decision 2026-12-13, D14: no chapter sheet, line or key).
- **Audio Track Sheet (`640 px` wide, `64 px` rows; built: `media_vsheet*.c`):** Lists every audio stream with language, title, codec, and channels (e.g., `english` / `Main · aac · stereo`); `A` switches and closes with a toast (`audio: japanese`). Selection persists per video. *(Not built yet: `Audio Delay` row.)*
- **Subtitle Track Sheet (`680 px` wide; built):** Lists `off`, embedded tracks, and sidecar files in the video's folder whose name starts with the video's base name (`movie.srt`, `movie.en.srt`; mpv `sub-auto=fuzzy`, no other folders) with language, codec and file name, plus a `style & sync` group: `size` (small / medium / large = `sub-scale` 0.8 / 1.0 / 1.3), `delay` (±5 s in 0.1 s steps, `Left`/`Right`, held = repeat, `A` resets) and `position` (bottom / raised / higher). Track, delay, size and position persist per video (`<prefs>/video_tracks.tsv`, beside the resume positions); size and position also become the default for new videos. Opened from the `subtitles` / `audio` keys on Video Controls, or `Up` / `Down` in fullscreen (which returns to Video Controls under the sheet).
- **Aspect Ratio Feedback:** Cycling `Fit` (preserve aspect, letterbox) → `Fill` (crop to fill 4:3) → `Stretch` (fill 1024×768) applies immediately via `video_player_set_picture()` and triggers a `2.0 s` toast (`Aspect: Fit`).
- **End-of-File (EOF) Behavior:**
  - If `Repeat One` is active: restarts seamlessly from `0:00`.
  - If in a Series or Folder with a next video: shows a `5 s` **Up Next Countdown Overlay** (`Next: Episode 05 — Starts in 5s`, focusable `[Play Now]` and `[Cancel]`, `B` returns to Video Controls).
  - If last item in list: clears resume marker (marks as watched), exits fullscreen to Video Controls in paused state at `0:00` with `[Replay]` ready.

---

## 4. One player for songs and videos: mixed queues (as built 2026-12-11)

User decision: music and video are one player. A queue built from a Files folder, a playlist or Up Next can hold songs and videos; the next item after a song can be a video and the other way round. The kind of the **current item** picks the screen and the keys: a song shows Now Playing (§2.2.1) with the music keys, a video shows Video Controls (§3.2.2) with the video keys. The music and video library tabs keep their own single-kind queues (library songs, albums, artists; the video library).

**Where queues mix**

| built from | queue |
|---|---|
| Files: `A` on an audio or a video file | the audio **and** video files directly in that folder, in the Files sort order with its hidden rule, starting at that file |
| Music › Folders tab: a file | the same (that folder's songs and videos) |
| a playlist (`.m3u` / `.m3u8`) | its songs and its videos; a video line whose file is there is a `video` row (video tile, sub `video`), else `unavailable` |
| Up Next | whatever the queue holds; move, remove, jump and `save as playlist` work on both kinds |
| music library (songs, albums, artists, liked) / video library | unchanged: songs only / videos only |

**How it runs** (`daemons/pocket-musicd/main.c`, `frontend/src/domains/media/media_mixed.c`). pocket-musicd owns the one queue: order, shuffle, repeat, edits, and gapless / crossfade inside each run of songs. A video item is never played by the daemon: when it becomes current (end of a song, `NEXT`, `PREV`, `SELECT`, `PLAYDIR`, `QUEUE`, play) the daemon stops its audio, keeps the song before it un-armed (no gapless into a video) and bumps a counter. The UI sees `kind=1` and the new counter on its normal status sync (every 400 ms while the loop runs; no extra polling), fetches the path (`PATH <gen> q <idx>`; `PATH <gen> c 0` is the current item, a `PLAYFILE` song included, used for Recent Activity and the "same song" check) and plays it in libmpv. At the video's end the UI sends `NEXT`; the daemon answers with the next item (a song plays at once, a video starts the same way). When the daemon's current item stops being a video (a song, a stop, the web companion) the UI unloads the queued video and shows Now Playing.

- **Next / prev / L1 / R1 / R2 / Up Next** cross kinds. Repeat all wraps the whole mixed queue; repeat one loops the item (the daemon for a song, mpv `loop-file` for a video); shuffle picks among all items. The `last song` / `last video` toast follows the current item.
- **End of the queue** (repeat off, no shuffle): a song parks at 00:00 paused; a video parks in the stopped state at 00:00 (§3.2.1).
- **Missing file:** an item whose file is gone is skipped (forward); toast `file unavailable, skipped`. With nothing after it the queue stops.
- **Stop (R3):** the same for both kinds: the engine stops and no item is current any more (§2.2.2).
- **Home card, Control Center tile, recent activity** follow the current item: a mixed queue parked on a video shows it as `video`, and A / play starts it; each item that starts is recorded under its own kind (incognito: nothing).
- **Bluetooth:** the video takes the single stream (`audio_out_take`, the daemon is released). Every queue command from a video item first unloads it (the daemon gets the stream back), then sends the command.
- **During a game** no video starts: a video item is skipped and the music goes on (`media_session_set_hold`).
- **Sleep timer** pauses whichever item plays.

**Daemon protocol additions:** `STATUS` gains `kind=<0|1>|vseq=<n>|miss=<n>` before `title` (a video item's artist reads `video`); `LIST` lines gain an 11th field `video` (0 / 1); `PLAYDIR` takes an optional 5th field `mixed` (1 = videos too); `QUEUE` accepts `v<playlist>:<pos>` for a playlist's video item; `PLAYLISTS` lists such an item as `-2` (with its `?pos|label` line); `p:` playlist sources and `q` include videos; `QRM` of an item that is not current also works while the daemon is released.

**Keys by item kind**

| button | song (Now Playing) | video (Video Controls) |
|---|---|---|
| `A` | play / pause | play / pause (stopped: play) |
| `Left` / `Right` | −10 / +10 s | −10 / +10 s |
| `Up` | favourite (fullscreen: visualiser style) | subtitles |
| `Down` | Up Next | Up Next (2026-12-23) |
| `X` | fullscreen visualiser | fullscreen |
| `Y` | **options** (`info`, `up next`, …; §2.2.1) | options (`info`, `up next`, `subtitles`, `audio track`, …) |
| `L1` / `R1` | previous / next item | previous / next item |
| `L2` / `R2` | seek −30 / +30 s | seek −60 / +60 s |
| `F1` / `F2` | shuffle / repeat | speed / aspect |
| `R3` | stop | stop |
| `B` | back | back |

Open key questions for the user: `F1` / `F2` change meaning with the kind (shuffle / repeat against speed / aspect), so on a video shuffle has no key (repeat is an options row); `Up` is favourite on a song, subtitles on a video and the visualiser style in the music fullscreen. Closed 2026-12-23: `Down` is Up Next on both kinds (audio track is an options row).

Not built yet: a "videos are skipped during a game" toast; songs outside the music library in a saved playlist still list as unavailable (playlists know library songs and video files only).

## Library revamp notes (2026-12-23)

- Layouts: §2.1.1 (music) and §3.1.1 (video). Shared pieces: `mb_mode()`, `mb_page_geo()`, `mb_video_pic()`, `mb_glass()` in `media_browse_rows.c`; the folder explorer moved to `media_browse_files.c`; text wrapping is `kb_wrap()` in `core/kb_form.h` (Games' `gui_wrap` calls it).
- Console `up next` sheet stays under the top bar (5 rows; it used to cover the title and clock).

## Media audit fixes (2026-12-13)

- Recent activity keeps a song's file (`PATH`), so `A` on a recent song plays it; recent / continue songs and videos open with their folder as the queue (`media_*_play_in_folder`), as from Files and Video › Folders. The queue row counts in the header and reads `open` while playing.
- A video that cannot load toasts `can't play this video` (once per run of failures), goes to the stopped state and, in a mixed queue, moves on (`NEXT`) until every item of the queue failed once in a row (repeat / shuffle never reload broken files in a loop); a file that loads, a song or the user's own pick starts the count again. An end or error still queued from the file being replaced never counts for the next one.
- Videos have no `favourite` row until it can be kept per file and listed.
- The video library is grown on demand (up to 2000 videos, 6 folder levels; past that `showing n of m`). `not finished` lists videos stopped part way (recent activity, newest first); rows on `all` show ` · 42%`. Video names drop the extension on both tabs; separators are ` · `.
- `pocket-musicd` down: the library and the idle player say `the music service isn't running` instead of an empty library.
- Playback speed is video only (D18, 2026-12-13); music always plays at 1×. Hardware play / pause on a stopped video starts it.
- Now Playing: a plain progress line in the display window (no synthesised waveform); a stopped song is gone (§2.2.2).
- Every media list clamps at both ends (Up Next, options, sleep timer, display, track sheets, playlist sheets). Sheets opened from options show `[Y] Close  [B] Back`; `Y` closes all of them.
- Console Video Controls hint: `[A] Pause  [X] Fullscreen  [Y] Options  [B] Library` (the keys on screen show the rest). The stopped video's crumb uses its title.
- Idle loop: 250 ms on a player screen while music plays, 1 s elsewhere; a paused video wakes only for the auto-hiding fullscreen controls; screen off with nothing playing syncs with the daemon every 1.5 s.
