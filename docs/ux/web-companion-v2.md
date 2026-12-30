# Web companion v2: design spec

**Status:** approved by the user and built 2026-12-26; not yet on the handheld. **Preview:** [`docs/web-companion-v2-mock.html`](../web-companion-v2-mock.html): open by double click; the yellow bar walks through every screen and state at phone, tablet and computer width. The bar is not part of the product.
**Replaces:** the look and structure of `docs/web-companion-mock.html`. **Server facts:** `docs/web-companion.md`. **Play time on the handheld:** `docs/ux/games-dashboard.md` (same numbers, words and order).
**Fixes by construction:** every finding of the 2026-12-26 audit (§13).

## 1. The idea

The handheld is the server and the player; a browser is a window onto it. Three rules carry the whole app:

1. **One player.** Queue, song, position, shuffle and repeat live on PocketOS. Every screen on every device shows the same player and says **where the sound comes out**.
2. **Content carries the page.** Covers, names and times; no card around everything, no box in a box, four type sizes, two inks, colour only with a meaning.
3. **One place for the rest.** A screen shows its one main action. Everything else is in `⋯`: one at the page title for the page, one at the end of a row for that item. Nothing is behind an "advanced" door, and nothing the present app can do is gone (§12).

## 2. Information architecture

| Route | Screen | Main thing | Main action |
| :--- | :--- | :--- | :--- |
| `#/pair` | Connect | six PIN cells | type the PIN (submits itself) |
| `#/home` | Home | Continue (3), New on the card, Play time (one line) | open an item |
| `#/recent` | Recent | recent activity, filter chips | open an item |
| `#/playing` | Player | the cover, or the picture of a video in the queue, and the playlist panel (§6.5); the controls are in the dock (§6.1) | play / pause |
| `#/music/{songs,albums,artists,playlists,folders}` | Music | the list | play a song / open |
| `#/music/album/:id`, `artist/:id`, `playlist/:id` | Album, artist, playlist | track list | Play |
| `#/videos`, `#/videos/:id` | Videos, video | grid; the picture, with `Subtitles and sound` in its bar, and the playlist panel (§6.5) | play |
| `#/books`, `#/books/:id` | Books, reader | shelf; the page | read |
| `#/games`, `#/games/:id` | Play time, one game | last 7 days; the game's time | open a game; Mark as finished |
| `#/files/:card/*path` | Files | the folder; a song or video opens as a queue of the folder | Upload |
| `#/files/:card/*path?view` | Text file | the text, read only | Download |
| `#/uploads` | | an old address: opens the uploads list over the page before | |
| `#/search?q=` | Search | results by kind | open |
| `#/settings` | Settings | rows | |

Navigation: **Home, Music, Videos, Books, Games, Files**; `Settings` and the device line (`PocketOS 76 %`, a green / grey / red dot) are pinned at the bottom of the rail and never scroll away. Playlists are not in the rail. Search is one field in the top bar. The top bar holds nothing else.

Search typing uses `history.replaceState` (one history step per search, not per letter). Opening the output picker, a menu or a dialog never changes the route.

## 3. Layout per width

| | Phone, under 700 px | Tablet, 700 to 1099 px | Computer, 1100 px and up |
| :--- | :--- | :--- | :--- |
| Navigation | bottom tab bar, 5 tabs: Home, Music, Videos, Games, More (Books, Files, Settings) | icon rail 84 px, icon over a 14 px label | rail 216 px, icon beside the label |
| Top bar | 56 px: logo, search button | 72 px: search field | 72 px: search field (max 440 px) |
| Content | padding 16 px | padding 24 px | padding 32 px, column max 1160 px, centred |
| Player | mini player 64 px above the tabs: cover, title, status line, one key, output button; progress as a 3 px line (not a control) | dock 76 px: cover + title, previous / play / next, output pill; seek on the dock's top edge | the same, plus the time, like, volume, shuffle and repeat (the one full set of controls, §6.1) |
| Player page | fills the screen: cover, title, seek, keys, output; tabs and mini player hidden, `⌄` closes; the last row `Playlist · 16 of 32` opens the list as a tall sheet | the cover or video as large as the room allows, one row under it (like, volume, shuffle, repeat, time); the dock stays; the list opens over the page from the dock's list key | the cover or video as large as the height allows; a slim playlist panel at the right edge (24 % of the window, 264 to 360 px) that can be hidden; the dock stays and has every control; the content column is not capped at 1160 px here |
| Overlays | bottom sheets, full width, over the tab bar, never taller than the screen less 72 px, scrolling inside when long | centred dialogs; picker and menus anchored | the same |
| Lists | two lines per row, `⋯` at the right; album, length and file size / date move under the name or go | album and length columns | the same |
| Grids | albums 2 across, books 3, videos 1 | `auto-fill`, min 160 / 132 / 240 px | the same |

Rules that make the audit's layout bugs impossible:

- Every grid track that holds text is `minmax(0, 1fr)`; no table layout anywhere. A row is a grid with fixed-width action cells and one flexible name cell.
- A row's columns never depend on a hidden cell. A different set of cells is a different class with its own template (`.files` / `.files.nosel`), never `[hidden]` on a grid child.
- Names are one line with an ellipsis in rows, two lines (`line-clamp`) on cards and in the Continue list; titles on detail pages wrap (`overflow-wrap: anywhere`).
- The page never scrolls sideways: `body` does not scroll; `.main` scrolls vertically; strips scroll inside themselves.
- Check in CI (headless, 390 / 820 / 1440, every route of the preview's scene list): `scrollWidth <= clientWidth` on `.main`, and every `.t` in a row at least 80 px wide.

## 4. Tokens (CSS variables)

```css
:root{
  --font:"Inter",system-ui,-apple-system,"Segoe UI",Roboto,"Noto Sans","Hiragino Sans","Noto Sans CJK JP",sans-serif;
  --serif:"Iowan Old Style","Charter","Georgia","Hiragino Mincho ProN","Noto Serif CJK JP",serif; /* reader only */
  --s1:4px; --s2:8px; --s3:12px; --s4:16px; --s5:24px; --s6:32px; --s7:48px;
  --r-s:8px;   /* pictures, small keys */
  --r-m:12px;  /* keys, rows, fields, notices */
  --r-l:22px;  /* overlay panels */
  --t-meta:14px; --t-body:16px; --t-h2:20px; --t-h1:28px;   /* phone: --t-h1 24px */
  --hit:44px;
}
:root{   /* colours, from Onyx; the companion is dark only */
  color-scheme:dark;
  --bg:#18181A; --fill:#2D2D2F; --fill-2:#39393B; --sel:#454547; --control:#7C7C7E;
  --text:#D8D8D4; --muted:#A3A3A0;
  --plate:#D2D2CE; --plate-fg:#111213; --plate-muted:#3A3A3C;
  --accent:#2F5EC0; --accent-fg:#E6E6E2; --accent-ink:#8AA8EA;
  --play:#E0B400; --play-fg:#111213; --play-ink:#E0B400;
  --ok-ink:#5BB354; --danger:#B8302A; --danger-fg:#E6E6E2; --danger-ink:#E8857B;
  --note:#332C10; --note-bad:#3A1F1C; --veil:rgba(6,6,7,.74);
  --display:#060607; --display-2:#1E1E20; --display-3:#303032; --display-ink:#CDCDC9; --display-muted:#8F8F8C;
  --paper:#161513; --paper-ink:#CFCBC2;
}
```

- **Type:** four sizes only (14 meta, 16 body and row titles, 20 section titles, 28 page titles), weights 500 / 600 / 700, plus two exceptions: the Play time number (40, phone 32) and the reader's serif (19, phone 18). Numbers that change or line up use `font-variant-numeric: tabular-nums`. Nothing under 14 px.
- **Inks:** `--text` and `--muted` only. There is no third, fainter grey.
- **Fills:** `--bg` (page, overlays), `--fill` (keys, fields, hover, the chosen row), `--fill-2` (hover on a key, tracks). `--control` is for marks that must reach 3:1 (empty checkbox, chart bars, the overlay edge).
- **Colour has four jobs:** yellow `--play` = playback (Play keys, the playhead, the active output, the playing row's title and bars); blue `--accent` = the one main action of a screen that is not playback (Upload, Continue, Move here), checked boxes, the bar of the chosen nav item, today's bar; green `--ok-ink` = connected, watched / read, finished; red `--danger` = cannot be undone, and errors. Coral exists only in the logo's "OS". No orange, no pure white.
- **The dock is the handheld's display window:** a shade darker than the page (`--display*`). It is the one surface that is the same everywhere, so the eye learns where "what plays, and where" lives.
- **Borders:** only a 2 px `--control` edge on overlay panels (dialogs, sheets, menus, picker, toasts) and on the video frame. No dividers; space separates.
- **Dark only** (user decision 2026-12-26): one set of colours, `color-scheme: dark` on `:root` and `<meta name="color-scheme" content="dark">`. There is no theme setting and nothing follows `prefers-color-scheme`. The current app's light theme, its switch in the top bar, its stored choice and the light logo file are to be removed.
- **Icons:** one inline SVG sprite, 24 px grid, 2 px round strokes with small filled details (note heads, play triangles, d-pad dot); `currentColor`. Drawn in the preview's `I` table. No icon font.
- **Font:** see open choice 3.

Computed contrast (WCAG): text on bg 12.4; muted on bg 7.0, on `--fill` 5.4, on `--fill-2` 4.6, on a notice 5.5; legend on blue 4.8, on yellow 9.6, on red 4.8; blue, green and red text on bg at least 4.9; secondary text on the plate 7.5; dock secondary text 5.1 or more; the plate against the key beside it 9.1; chart bars and the empty checkbox (`--control`) on bg 4.3 (non-text, 3 needed).

## 5. Components and their states

All interactive things are real `<a>` or `<button>` (or `<input>`), at least 44 × 44 px. Nothing has a click handler without being focusable.

**Focus (keyboard):** `:focus-visible` turns the element into the **inverse plate**: background `--plate`, text and icon `--plate-fg`, secondary text `--plate-muted`. No ring, outline or stroke. A focused coloured key (blue, yellow, red) becomes the plate with a 5 px bar of its colour at the left edge, so focus never looks like "primary". A focused card (picture with caption) is the plate around both. A focused field keeps its fill and shows a 4 px `--accent-ink` bar at its left edge plus the caret. A focused slider's track grows from 4 to 12 px and its thumb to 24 px. Inside the dock the plate uses `--display-ink` / `--display`. Only under `@media (forced-colors: active)` is there a system outline.

| Component | Rest | Hover | Chosen / on | Disabled |
| :--- | :--- | :--- | :--- | :--- |
| Key `.btn` (44 px, radius 12) | `--fill` | `--fill-2` | toggles: `aria-pressed`, icon and text in the meaning colour (`favorite` blue, `finished` green) | 45 % opacity, not focusable |
| Main key `.pri` / `.play` / `.danger` | blue / yellow / red, one per screen | same | | |
| Quiet key, icon key | no fill; icon keys are 44 px circles with an `aria-label` | `--fill` | | |
| Segmented control `.seg` (choose one view or one order) | container `--fill`, items `--muted`; when it is wider than the screen it scrolls sideways, the chosen item is scrolled into view and the cut edge fades out (a 44 px mask) to show there is more | | `--sel` fill, `--text` | |
| Chip `.chip` (filters that can add up) | `--fill` | | `--text` fill, `--bg` text | |
| Field | `--fill`, placeholder `--muted` | | focus: left bar | error: message under it in `--danger-ink`, `aria-invalid`, the main key disabled |
| Row | no fill, 56 px (phone 60) | `--fill` | chosen `--fill`; playing: `--fill`, title `--play-ink`, three small bars before it | |
| Card | picture, title (2 lines), one muted line | `--fill` | | |
| Picture | radius 8; no picture: `--fill` tile with the kind's icon; a book or game without art names itself on the tile; game covers are shown whole on a mat, never cropped | | | |
| Progress `.bar` | 4 px, `--fill-2` track, `--text` fill (uploads: `--accent-ink`) | | | |
| Checkbox | 20 px, `--control` | | `--accent` with a check | |
| Notice / banner | `--note` (yellow tint) or `--note-bad`, text `--text`, radius 12, at most one line of text and two keys | | | |
| Toast | bottom centre, above the dock, one at a time, 5 s, `role=status`; with `Undo` it stays 8 s and pauses on hover / focus | | | |
| Dialog | centred (phone: sheet), 2 px edge, title, body, keys right-aligned with the main key last. Focus is trapped; `Esc` and a click on the veil close; focus returns to the opener. A destructive dialog opens with focus on `Cancel` | | | |
| Menu (`⋯`) | anchored to its button and kept inside the window (phone: a bottom sheet over a veil, as every overlay there); `role=menu`, arrow keys, type-ahead, `Esc` | `--fill` | current sort has a check | |
| Empty state | 40 px icon, a 20 px line, one muted line, at most one key | | | |

**Row menus (`⋯`), complete:**

- Song: Play next · Add to playlist · Like / Unlike · Go to album · Go to artist · Download (in a playlist also: Remove from this playlist; in the Playlist the menu is instead: Play next · Move up · Move down · Remove).
- Album / artist / folder of music: Shuffle · Play next · Add to playlist.
- Playlist: Shuffle · Rename · Delete.
- Music page: Shuffle all · Sort by title / artist / newest first (per tab).
- Video: Download · Show in files. Book: Download · Show in files.
- Game: Show in files. A game that is gone from the card: Forget this game (red; asks first: `Forget this game?` / `Its play time and finished mark are removed.` / `Cancel` · `Forget`).
- File or folder: Download · Rename · Move · Copy · Delete.
- Folder page: Upload a folder (hidden where the browser cannot, e.g. iPhone) · New folder · Sort by name / size / newest first.

## 6. The player

### 6.1 What every screen shows

The dock is **the one place for the controls**. It is on every screen except Connect; on the phone it is the mini player and is hidden only on the player page, which has its own keys there.

- **Left:** cover, title, artist (a folder queue: `From <folder>`). A link to the player page.
- **Middle:** previous, play / pause, next; on the computer the time after them, `1:42 / 4:05`.
- **Right, computer only:** like, the volume of the current output (icon and an 88 px slider), shuffle, repeat.
- **Right, always: the output pill**, two lines: a caption (`Playing on`, `Paused on`, `Moving to`, `Ready on`, `Stopped on`, `Will play on`, `Video on`, `Asleep`, `Not connected`) and the output's name (`PocketOS`, `This browser`, or the other browser's name). Three small yellow bars move in it while sound is coming out. It opens the picker.
- **Right end, on the player page and a video's page (tablet and computer):** the list key. Computer: hides and shows the playlist panel (`Hide the playlist` / `Show the playlist`, `aria-pressed`, remembered per browser). Tablet: opens the playlist over the page.
- **Top edge:** the seek line with the yellow playhead (a real range input, 24 px tall hit area; on the phone it is a 3 px picture and seeking is on the player page). While a video plays in this browser the line is hidden: the picture's own bar has the place.

While a state needs an answer (`Tap to play`, `Can't play here`, …) its message and keys take the middle and the computer's extra keys step aside.

**Nothing is there twice.** The player page on tablet and computer has no second transport and no second seek line. On the tablet, where the dock has no room for them, like, volume, shuffle, repeat and the time are one quiet row under the cover. On the phone the mini player's second line is the status (`Playing on PocketOS`), because the pill is only an icon there.

**A video's two bars.** The bar on the picture has what only a picture needs: the place (seek line, time, length), `Subtitles and sound`, full screen. The dock has play / pause, previous / next, volume, shuffle, repeat, the output and the list key. In full screen, where the dock is not seen, play / pause, previous and next join the picture's bar.

### 6.2 The picker: "Where the sound comes out"

A radio list, in this order: **PocketOS**, **This browser**, then every other paired browser **that has the app open right now** (by name). The current output has the yellow tile and the moving bars (paused: a check), and **its volume slider sits under its name**, so it is always plain whose volume moves. An output that cannot be chosen is dimmed with the reason as its second line: `A game is using the sound`, `Asleep`, `Not reachable`, `Can't play this file`, `Playing a video`.

**Volume:** PocketOS's volume and each browser's volume are separate numbers. A slider only ever changes the output it sits under. The dock (computer), the row under the cover (tablet) and the player page (phone) show the current output's slider. Keyboard volume changes the current output's. The browser's volume is `audio.volume`, stored per browser. If PocketOS's volume is above 100 (boost), the slider shows full and the number shows the real value; boost can only be set on the handheld.

### 6.3 Moving, step by step

Choosing an output that is not the current one:

1. The picker closes. Caption `Moving to`, a spinner, `Moving to this browser…` with `Cancel`; transport keys are disabled.
2. The server pauses the old output and records the position.
3. **To a browser:** that browser loads the song at that position. When it can play, it starts, tells the server, and the server makes it the output. If the browser refuses to start without a tap: state **needs a tap** (below). **To PocketOS:** the handheld seeks and plays; if it was paused before the move, it stays paused.
4. Everyone gets the new state within a second: caption `Playing on`, bars moving.
5. If nothing is confirmed within 8 s, or `Cancel` is pressed: the old output resumes where it was, toast `Couldn't move the sound. Still playing on PocketOS.`

Starting something new (a song, an album, Play): it plays on the current output. If nothing is loaded, it plays on **this browser** (Settings › `Start music on`, open choice 1), and the pill already says `Will play on This browser` before anything is pressed.

A song ends on a browser: the browser asks for the next one (the queue is the handheld's); it preloads the next song's first seconds while the last 20 s play. The browser reports its position every 5 s and on pause, seek, song change and page hide, so PocketOS always knows the place.

### 6.4 States and exact wording

| State | Caption · name | Dock, middle (computer / tablet) | Phone status line · key | Player page |
| :--- | :--- | :--- | :--- | :--- |
| Playing on PocketOS | `Playing on` · `PocketOS` | transport | `Playing on PocketOS` · pause | |
| Playing here | `Playing on` · `This browser` | transport | `Playing on This browser` · pause | |
| Playing on another browser | `Playing on` · `Kitchen laptop` | transport (works from here too) | `Playing on Kitchen laptop` · pause | |
| Paused | `Paused on` · name | transport, play | `Paused on PocketOS` · play | |
| Moving over | `Moving to` · `This browser` | spinner · `Moving to this browser…` · `Cancel` | `Moving to this browser…` · `Cancel` | notice, same words |
| Buffering | `Playing on` · `This browser` | play key shows a spinner; artist line reads `Buffering…` | `Buffering…` | time reads `Buffering…` |
| Needs one tap | `Ready on` · `This browser` | `Ready to play here` / `Browsers need one tap first.` · yellow `Tap to play` | `Ready to play here` · `Tap to play` | notice, same |
| This browser can't play the file | `Stopped on` · `This browser` | `This browser can't play this file` / the format, e.g. `Monkey's Audio (.ape)` · `Play on PocketOS` · `Skip` | `Can't play here` · `On PocketOS` (short on the phone so that the title stays readable; its label for screen readers is `Play on PocketOS`) | red notice, same; the picker marks This browser `Can't play this file` |
| The output browser went away | `Paused on` · `PocketOS` | `Kitchen laptop went away` / `Paused at 1:42.` · yellow `Play here` · `Play on PocketOS` | `Kitchen laptop left` · `Play here` | notice, same |
| PocketOS asleep | `Asleep` · `PocketOS` | `PocketOS is asleep` / `Press its power button to wake it.` | `PocketOS is asleep` | notice; all controls disabled |
| PocketOS unreachable | `Not connected` · `PocketOS` | `Can't reach PocketOS` / `Trying again in 8 s.` · `Try now` | `Can't reach PocketOS` · `Try now` | red notice |
| A game holds the sound | `Paused on` · `PocketOS` | `A game is using the handheld's sound` · yellow `Play here` | `A game has the sound` · `Play here` | notice; the picker dims PocketOS |
| A video plays on PocketOS | `Video on` · `PocketOS` | `A video is playing on PocketOS` / `41:07 of 1:28:40` · `Watch here` | `Video on PocketOS` · `Watch here` | |
| Nothing playing | `Will play on` · `This browser` | transport disabled, title `Nothing playing` | `Nothing playing` | `Nothing playing` / `Music you start will play on this browser.` · `Go to music` |

On the tablet the dock shows a state's first key only (`Play here`, `Play on PocketOS`, `Tap to play`); the second key (`Play on PocketOS`, `Skip`) stays in the picker and on the player page, so the title never shrinks to a few letters.

Rules behind the states:

- **A browser that goes away never makes the handheld play aloud.** The server marks the output browser gone when its event stream closes and no report came for 10 s (a closed lid, a lost Wi-Fi, a closed tab; a page reload reconnects inside that time and plays on). The player pauses at the last reported position, the output becomes PocketOS, paused. It stays paused until a person presses a key.
- **Autoplay:** when `audio.play()` is refused, the browser never retries by itself; it shows `Tap to play`. One tap unlocks it for that tab.
- **Can't play:** decided from `canPlayType` before loading where possible, else from the `error` event. Nothing is skipped or moved by itself; the two keys are the two ways on. If the same thing happens for the next song after `Skip`, the notice stays (no skip storm).
- **Asleep and unreachable** also show one banner at the top of the page (`PocketOS is asleep.` `Press its power button to wake it.` / `Can't reach PocketOS.` `Is it on, and on the same Wi-Fi? Trying again in 8 s.` · `Try now`). The page keeps what it last showed; keys that need the handheld are disabled. While this browser is the output and the handheld sleeps, the song in the buffer plays to its end and then stops with the asleep notice. On return: toast `PocketOS is back`.
- **A game holds the sound:** only the handheld's speaker is busy. `Play here` moves the player to this browser. When the game ends nothing starts by itself.
- **Video on PocketOS** is shown, with its place. `Watch here` opens the video page at that place in this browser; it does not stop the handheld (moving a video is not promised).
- **Two tabs of one browser:** the newest tab is the one that plays; the older one keeps showing the shared state and says nothing.
- Music and video share one session: starting a video in a browser pauses music that is playing in that same browser; music on PocketOS or another browser plays on.
- Media Session: this browser sets title, artist, cover and the play / pause / next / previous / seek handlers whenever it is the output.

### 6.5 The player page and its playlist

The player page (music) and the page of a video (from Videos or from Files) show the cover or the picture as the main thing, and **the whole list that is playing** in a slim panel. The panel replaces `Up next` and `Next in <folder>`.

**Sizes** (measured in the preview; before = the two-column version it replaces):

| Window | Cover: before → now | Playlist: before → now | Video: before → now |
| :--- | :--- | :--- | :--- |
| 820 × 1100 (tablet upright) | 320 → 688 px | 300 px beside → over the page, 340 px, from the list key | 432 → 688 px wide |
| 1180 × 820 (tablet on its side) | 320 → 593 px | 426 → 283 px | 536 → 593 px |
| 1440 × 900 | 320 → 680 px | 524 → 346 px | 732 → 790 px (panel hidden: 988 px, as tall as the room allows) |
| 1920 × 1080 | 320 → 860 px | 524 → 360 px | 732 → 1256 px |

- **Cover:** a square as large as the height between the top bar and the dock allows, centred in the area left of the panel. A video: 16:9 in its 2 px frame, as wide as that area, never taller than the room. Nothing else on the page (tablet: the one row of §6.1).
- **Panel width:** `clamp(264px, 24vw, 360px)`, so never more than about 30 % of the content. It has its own scroll; the cover never moves.
- **Hide and show:** the list key at the right end of the dock; the choice is remembered per browser. Hidden, the cover or the video takes the whole width. Shortcut `Q`.
- **Heading:** one small line, no title: `Playing from` + the name as a link (the album, playlist, artist or folder; `Songs` for a single song), and at the right the place, `16 of 32`. A long name is cut with an ellipsis; the place never wraps.
- **Rows, 48 px:** 36 px cover (a video: 56 px, 16:9), title in 14 px semibold, artist in 14 px muted, the length at the right in small tabular figures. In a list of videos the title may take two lines so that `Part 3 of 6` can be told from `Part 4 of 6` (row 52 px or more). In a mixed folder a video's second line is the small video icon and `Video`. The playing row has the playing fill, the yellow title and the three bars. Rows that already played stay above.
- **`⋯`** appears in the place of the length when the row is hovered or has keyboard focus; on touch screens it is always there beside the length (44 px). Menu: `Play next` · `Move up` · `Move down` · `Remove`.
- **A click on a row only moves the mark.** The list, its order and its length stay exactly as they were, and the list does not scroll. Next, Previous and the end of a song do the same; when the place changes by itself the playing row is brought into view. **Shuffle changes the order of playing, never the order shown.**
- **The only things that change the list:** the person's own `⋯` (and `Alt ↑` / `Alt ↓`), `Play next` / `Add` from another page, starting something else, and Autoplay.
- **Autoplay.** Where the list's own songs end there is one small row: `Autoplay` / `Adds random songs from your library` and a switch, on by default, remembered. On: when the last song begins, 5 random songs are added under that row, and 5 more when the last of those begins; they are ordinary rows and stay. Off: no more are added and random songs that have not played yet leave; the list ends. The row is the quiet heading of the random part. It is shown only for music started from the library (album, artist, playlist, one song from Songs or Search): not for Files, not for videos, not while repeat is on.
- **Songs added by hand among random ones.** Every row knows whether it was added automatically. After `Play next` the list can read: own songs, the Autoplay row, random songs that played, the chosen songs, random songs again. A run of chosen rows after random ones starts with the small heading `Added by you`, a later run of random rows with `Random songs from your library` (14 px, `--muted`, no line, no box).
- **At most 500 rows** in a list with random songs: the oldest played rows leave at the top; the visible part must not move (the scroll offset is corrected by the removed height) and the place reads within what is left.
- **A missing item:** the row stays, greyed, `Not on the card`, not a target, skipped by Next; `⋯` › `Remove` takes it out.
- **Short lists** (two videos, one song with Autoplay off) keep the panel; its place does not jump between items.

**Tablet, 700 to 1099 px (upright):** no panel beside the picture. The dock's list key opens the same list over the page as a panel from the right (340 px, full height, the 2 px edge, a close key, `Esc`, a click outside). A tablet on its side is 1100 px or wider and gets the computer layout with a 264 to 283 px panel.

**Phone:** the player fills the screen as before. Its last row is a key, `Playlist` and the place (`16 of 32`), which opens the list as a tall sheet over the player (to 56 px under the top), with a small player line on top (cover, title, artist, play / pause) and a close key; a swipe down, the key or `Esc` closes it. A video's page has the same row under the title. The list is no longer below the player.

## 7. Screens

**Connect.** Logo, `Connect to PocketOS`, six cells, one message line, `On the handheld: Files › companion`. One real `<input inputmode="numeric" autocomplete="one-time-code" maxlength="6">` lies invisibly over six drawn cells, so digits cannot be off-centre and the box can never be wider than the screen (the box is `max-width: 348px` inside a one-column `minmax(0,1fr)` grid, centred both ways at every size). The cell to be typed is the plate with a blinking caret. Six digits submit by themselves.

| State | Message |
| :--- | :--- |
| empty, typing | `Type the PIN shown on the handheld.` |
| checking | `Checking…` |
| wrong | cells tinted red, cleared · `That PIN is not right.` |
| locked | cells dimmed, input disabled · `Too many tries. Try again in 0:28.` (counts down) |
| signed out or session ended | `This browser was signed out. Type the PIN again.` |
| QR link opened | `Connecting…`, then the next step |
| server not answering | `Can't reach PocketOS` / `Turn the companion on: Files › companion on the handheld.` · `Try again` |
| after success, first time | `Name this browser` · field filled with a guess (`Chrome on Mac`) · `Continue` |

**Home.** No title, no greeting, no device facts. `Continue` (up to three: the last game, video, book or album that is not finished; a game shows `Played today · 14 h 20 min`, the others their place and a bar) with `Recent` at the right; `New on the card` (the newest albums, a strip) ; `Play time` (one line: `6 h 40 min` `last 7 days`, link to Games). While a game runs: one banner on top, `Playing now on PocketOS` + the game + minutes. Empty card: `Nothing on the card yet` / `Add music, videos, books and games from this browser.` · `Upload files`.

**Recent.** The recent activity list with chips `All, Games, Music, Videos, Books, Photos` (photos only under their own chip). Opening: music plays, video and book open here, a game opens its Play time page.

**Music.** Title, `⋯`, the five tabs in the handheld's order. Songs: a `Find in 5,214 songs` field and a virtual list (only rows in view exist in the DOM; row height fixed 56 / 60 px). Albums: cards. Artists: plain rows (there are no artist pictures, so none are drawn). Playlists: rows, `Liked songs` first, `New playlist` as the last row. Folders: breadcrumbs and rows. Album page: cover, title (wraps), artist and year, yellow `Play`, `⋯`; tracks numbered, without repeating the cover or album. Empty: `No music yet` / `Add songs to the musics folder.` · `Upload music`. Removing or unliking shows a toast with `Undo`.

**Videos.** Tabs `All, Not finished, Folders`. Cards 16:9: the handheld's picture or a tile, title (2 lines), folder, a bar when started, green `Watched`. Video page: the picture in its 2 px frame with one bar of our own inside it (below), title, `⋯`, and the Playlist of its folder beside it (§6.5; it replaces `Next in <folder>`). Opening one that was started: `Continue from 41:07` (yellow) · `Start over`, and when the place came from the handheld `You stopped there on PocketOS.` Can't play: `This browser can't play this video` / the format + `It plays on PocketOS.` · `Download`. The browser reports the place every 10 s and on pause, so the handheld continues there.

**The video bar and "Subtitles and sound".** The frame holds a `<video>` without the browser's controls and one bar at its bottom edge: the place · the seek line · the length · **Subtitles and sound** (one icon key) · Full screen. The bar shows on any movement, tap or key and hides after 3 s of playing; it stays while paused, while a panel is open and while it has focus. Full screen is the frame itself (`requestFullscreen` on the frame, not on the `<video>`), so the bar, the panel and messages are inside it. Where a browser can only make the `<video>` full screen (iPhone), its own full screen is used and tracks are chosen before entering it.

The key opens a panel built like the output picker (anchored above the dock on tablet and computer, a bottom sheet on the phone, scrolling inside when long), titled `Subtitles and sound`, with two small headings:

| Group | Rows | Sub-line (only what is known) |
| :--- | :--- | :--- |
| `Subtitles` | `Off`, then one row per subtitle: the language in its own name (`English`, `日本語`); no language: `Track 3` | the track's title (`For the hard of hearing`); `File beside the film` for an external file; both joined with ` · ` |
| `Size` (one row under the subtitles, only when there are any) | `Small` · `Normal` · `Large`, stored per browser | |
| `Sound` | one row per sound track: the language | title, then `Stereo` / `5.1` / `Mono`; `Original` when the file marks it |

The chosen row has the `--fill` fill and a check (fill and text, never a ring). A long name wraps to two lines in the sub-line; the title line is cut with an ellipsis.

| Case | What is shown |
| :--- | :--- |
| No subtitles | under `Subtitles`: `This film has no subtitles.` (no rows, no size) |
| Only one sound track | under `Sound`: `English · Stereo. The only sound track.` (text, not a choice) |
| Picture subtitles (PGS, VobSub, DVB) | the row stays, greyed and not selectable, sub-line `Picture subtitles. Only on PocketOS.` |
| After choosing subtitles | at once; the panel stays open |
| After choosing sound | the panel closes; the picture stays on its last frame, the place is kept, a quiet mark in the frame's top left corner: a spinner and `Changing the sound…` (`role="status"`); play is off until the new stream runs, then it goes on from the same place, playing or paused as before |
| The change did not work (8 s without picture, or the server says no) | back to the old track at the same place; toast `Couldn't change the sound. Still English.` · `Try again`. For subtitles: `Couldn't load these subtitles. Still off.` |
| The film ends or another starts | the choice is kept for this film (per browser), not carried to other films |

Shortcuts on computers, while a video plays here: `C` subtitles on / off (the last one used, else the first), `A` the next sound track, `F` full screen; each shows its result for 2 s in the same quiet mark (`Subtitles: English`, `Sound: 日本語 · 5.1`). The handheld's own choice of tracks is not changed by the browser, and the other way round.

**Books.** Chips `All, Books, Comics, PDF, Text`; 2:3 covers, a bar when started, green `Read`. Reader: a bar with back, the book's name, `Contents`, `Text size and paper`; the page on `--paper`, serif, at most 680 px wide; `‹` `Chapter 3 of 21` `›`. Comics fit the window's height. If the handheld is at another place: notice `PocketOS is at chapter 5.` · `Go there` · `Stay here`. The place is sent back on every chapter or page turn. Arrow keys and swipe turn; shortcuts of the player are off while the reader has focus.

**Games: Play time.** The handheld's dashboard, same order and words (sentence case): a label and the large number for the **last 7 days**, the seven days as bars beside it (under it on the phone), then `Today` and `Total`; then one list in three orders: `Most played`, `Last played`, `Finished <n>`.

| Counting for | Label | Rows under it | Chart |
| :--- | :--- | :--- | :--- |
| 7 days or more | `Last 7 days` | `Today`, `Total` | 7 bars |
| 2 to 6 days | `Last 3 days` (the number) | `Today`, `Total` | bars for counted days, a small dot for days before counting began (never a zero bar) |
| 1 day | `Today` | `Total` | today's bar, dots |
| no day recorded yet | `Total` | none | none; line `Your days are counted from today.` |
| clock not set | `Total` | none | none; line `Set the date on PocketOS to see your days.` |

Bars: `--control`, today `--accent-ink`, the value above each bar (`1 h 20`; phone `1:20`), the day below. No axis, no grid, no goal line. The chart is one `role="img"` whose label reads every day's value.
Rows: cover (whole, on its mat; no art: the system's short tag), title, one muted line, one value. `Most played`: system · play time, strictly by time, games that are gone included. `Last played`: time · system · when. `Finished`: time · system · the date. A finished game has the small green tick on its cover in every list. A game that is gone: `Not on the card` in the list and on its page; its time stays in the totals; its `⋯` has only `Forget this game`. A system is a short text tag (`SNES`), never a logo.
States: nothing played `No play time yet` / `Play any game. Its time is counted here by itself.`; nothing finished `Nothing finished yet` / `Open a game, then Mark as finished.`; incognito: banner `Incognito is on.` `Nothing is counted.`; a game running: banner `Playing now` + game + minutes. Hundreds of games: the list is virtual.
**One game:** cover (tick when finished), title, `system · genre · year` (only what is known), the key `Mark as finished` (becomes `Not finished after all`), a heart key, `⋯`. Then `Play time` large and the rows, each only when known: `Finished`, `Played` (`once`, `14 times`), `Last 7 days`, `Last played`, `First played`. Not played: `Not played yet`. Marking shows the toast `Finished! 14 h 10 min`; undoing, `Not finished after all`. No ratings, percentages, streaks, goals or reminders, and no word that compares one week with another.

**Files.** The folder's breadcrumbs are the title; blue `Upload`; `⋯`. Below: how much is free (see **Storage**). Rows: checkbox (always there from 700 px, on a phone after `Select` or a long press), icon, name, size and date as one muted text, `⋯`. Photos open in the viewer. Dropping files anywhere on the page shows `Drop to upload to <folder>` over a veil (no dashed box; nothing on touch devices). Ticking one (or shift-click for a range, `Ctrl A` for all) shows `Select all`, `Done` and a plate bar at the bottom: `2 selected` · Download · Move · Copy · Delete; `Done` leaves. **Move / Copy:** a dialog titled `Move 2 items`, the card switch (only the two real cards), breadcrumbs, the folders of that place (one-column rows of their own; a tap opens), `+` new folder here, `Cancel`, blue `Move here` (disabled where the items already are). A taken name: nothing is moved, `m2 is already in roms. Nothing was moved.` Toast `Moved 2 items to roms` · `Undo` (moves back). Delete: `Delete 2 items?` / `This cannot be undone.` · `Cancel` (focused) · red `Delete`. Rename and New folder: a field; errors under it: `A name can't contain /`, `That name is taken.` Empty: `This folder is empty` / `Drop files anywhere on this page.` Could not load: `Couldn't open this folder` · `Try again`.

**Storage** (approved and built 2026-12-30, mock [`docs/web-storage-mock.html`](../web-storage-mock.html)). The cards are called `SD1` and `SD2` everywhere, as on the handheld. One line under the folder's name, in every folder: a bar and `41 GB free of 119 GB`. At the top of a card, with two cards in, the switch carries both numbers instead.

- **Uploading:** `41 GB free · 35 GB after uploads`; blue in the bar is what is still on its way.
- **Almost full** (red, with a sign): less than 2 GB free, or less than 10 % on cards under 20 GB. **Full:** nothing left beside the 64 MB PocketOS keeps free: `Full · Delete something to make room`.
- **Does it fit** is asked right after picking or dropping, before a byte is sent. What still waits for that card counts, and a file that replaces one counts whole. `Not enough room on SD1` offers one way: `Upload to SD2` when all of it fits there (the same folder, made if it is missing), else `Upload 8 that fit` (in the order they were picked), else `Close`. PocketOS checks each file again.
- **Read only:** `Read only · Files can't be added or changed`; Upload is off, Rename, Move and Delete are gone. **SD2 taken out while open:** `SD2 is not inserted` · `Open SD1`. **Size not known:** no line, nothing is refused for it.
- The numbers come with each folder listing. Nothing polls or scans; free space is rounded down, needed space up.

**Files opens things as the handheld does.** A tap on a row opens it by kind:

| Kind | Opens as |
| :--- | :--- |
| Folder | the folder |
| Song or video | **a queue of this folder**: every song and video in it, in the order the list shows, songs and videos mixed, starting at the one opened (the ones before it are reachable with Previous). Other files and sub-folders are left out. It replaces the queue, like playing an album. A song starts and the folder stays on screen; a video starts and the player page opens |
| Photo | the photo viewer, with the folder's other photos left and right |
| Book (EPUB, PDF, CBZ, TXT in `books`) | the reader |
| Text (`.txt .md .log .ini .cfg .conf .json .xml .csv .srt .cue .m3u`, up to 512 KB) | a read only view: back link with the folder's name, the file's name, `Download`, then the text in the device's monospace face, 14 px, wrapped, at most 80 characters wide. Larger files show the first 512 KB and the line `This is the beginning. Download the file to read all of it.` No editing |
| Anything else | a small dialog `Can't open this here` / the name and size / `Cancel` · blue `Download` |

How the queue shows: the row that plays has the playing fill, the yellow title and the three bars, as in Songs. The dock's second line reads `From <folder>`, and the playlist's heading reads `Playing from <folder>` with the name as a link back to it (the phone's player page keeps `From <folder>` under the title; a song with an artist tag reads `<artist> · From <folder>`). On the phone the mini player keeps its one line for where the sound comes out; the folder is on the player page. The Playlist (§6.5) holds the folder's songs and videos, all of them, in the folder's order; a video has its 16:9 picture and `Video · 4:18` with the small video icon, a song its cover and length. A folder's list ends at its last item: no random songs are added.

**A video inside the queue** plays in the same video player (same bar, same `Subtitles and sound`) in the place of the cover on the player page; the dock's seek line is hidden because the picture's bar has it; everything else stays in the dock (§6.1) and the playlist panel stays. Step by step:

1. A song ends and the next item is a video. If the output is this browser: the cover's place becomes the picture and it plays. If the player page is not open, a small picture of the video (280 px, 16:9, the 2 px frame) appears above the right end of the dock and the dock's cover becomes a 16:9 thumbnail (phone: only the wider thumbnail); a click opens the player page. Nothing navigates by itself.
2. The video ends: the next item follows by itself. If it is a song, the picture and the small picture go away, the cover and the song seek line come back, and the dock is as for any song.
3. If the output is PocketOS, the video plays on the handheld's screen as it does when the folder is opened there; the browser shows the existing state `A video is playing on PocketOS` with `Watch here`. If the output is another browser, the video plays there.
4. A video this browser can't play: the can't-play notice with `Play on PocketOS` · `Skip`; after 10 s without a choice it skips to the next item (a queue must not get stuck).

Opening a single video from Files while the output is PocketOS plays it in this browser (the person asked for it here) and the output moves to this browser.

**Uploads** (user decision 2026-12-27: a floating key, not a page). `#upkey` at the bottom right of every page (full-screen player on a phone: top right, the playlist is at the bottom), only while there is something to show: `2 of 5` blue, `Paused` grey, `4 need you` red, `Moving` / `Copying`, `5 uploaded` until `Clear finished`. It opens the list as a dialog over the page; `U` too. In the list: `Try all again` (failed ones only), `Replace all` (taken names only, asks once), `Clear finished`, `Cancel all` (asks). More than 200 files: the first 200, what needs you and what runs first, then `And 1,300 more`. Signed out or asleep: paused, goes on afterwards; signing out by hand empties the list. One honest summary line, e.g. `1 of 5 done · 2 need you · about 1 min left`, and one bar that counts only bytes really sent. Rows: name, status, a key only where one is needed.

| Status | Line | Keys |
| :--- | :--- | :--- |
| uploading | `5.1 of 8 MB` + bar | cancel `×` |
| waiting | `Waiting` | cancel `×` |
| done | `Done` | |
| failed | the reason in red: `No room on SD1`, `The connection was lost`, `Too large (over 8 GB)` | `Try again`, `×` |
| name taken | `Already there` | `Replace`, `×` |
| paused by sleep | `Paused. PocketOS is asleep.` | |

When all are over: `5 uploaded` or `4 uploaded, 1 failed`. A finished upload refreshes the folder it went into.

**Search.** Results from the lists the page already has (songs, albums, artists, videos, books, games), grouped, three per group with `All 14`. Files are not searched (it would mean walking the card). Nothing: `Nothing found for "zzz"` / `Search looks at music, videos, books and games.`

**Settings.** Plain rows, no boxes, no theme row: Start music on (`This browser, PocketOS`; `When nothing is playing.`) · Name of this browser · Game pictures (`Box art, Screenshots`) · Keyboard shortcuts (`Show`; the row and the list are left out where there is no keyboard: under 700 px, or `(hover: none) and (pointer: coarse)`). `Paired browsers`: name, one line (`This browser`, `Open now`, `Last used 21 Dec`), `Sign out` / `Remove`. `PocketOS`: Battery, SD1, SD2, Address (`Local network only, not encrypted.`), Version. If the lists fail to load, sign out still works (it needs no server answer to draw).

## 8. Keyboard

Shortcuts are off while a field, the reader, the photo viewer or a dialog has focus, and never fire with Ctrl / Cmd / Alt. `Space` is left to the focused control.

| Key | Does |
| :--- | :--- |
| `K` | play or pause |
| `Shift →` / `Shift ←` | next / previous |
| `L` / `J` | forward / back 10 s |
| `Shift ↑` / `Shift ↓` | volume of the current output, 5 at a time |
| `O` | open the output picker |
| `Q` | hide / show the playlist (tablet, phone: open / close it) |
| `C` | video: subtitles on / off |
| `A` | video: the next sound track |
| `F` | video: full screen, and back |
| `P` | open the player |
| `/` | focus search |
| `G` then `H M V B G F` | home, music, videos, books, games, files |
| `U` | the uploads list |
| `Ctrl A`, `Delete` in Files | select all, delete the selection |
| `?` | the shortcut list |
| `Esc` | close the overlay; leave selection |
| `Tab`, `Shift Tab` | every control in reading order: skip link, rail, search, page, dock |
| arrows | inside a menu, a segmented control, the picker, a slider |
| `Enter` | open the focused row; in Files `F2` renames, `Delete` asks to delete |
| `Alt ↑` / `Alt ↓` | move the focused Playlist row (also in its `⋯`) |

A `Skip to content` link is the first focus stop. After a route change focus goes to the page's `<h1>` (or the view) and the title is announced.

## 9. Screen readers

- Landmarks: `nav[aria-label="PocketOS"]`, `main`, `footer[aria-label="Player"]`. `document.title` = page name + `· PocketOS`.
- Output pill: `aria-label="Playing on PocketOS. Choose where the sound comes out"`, `aria-haspopup="dialog"`. Picker: `role="radiogroup"`, each output `role="radio"` with its reason as description; each slider `aria-label="PocketOS volume"` / `"This browser's volume"` / `"Kitchen laptop volume"`.
- Transport: `Previous`, `Play` / `Pause`, `Next`, `Shuffle, on`, `Repeat, off` / `Repeat all` / `Repeat one song` (`aria-pressed`). Seek: `aria-label="Position in the song"`, `aria-valuetext="1:42 of 4:05"`.
- One polite live region announces player changes, at most once a second: `Playing on this browser`, `Paused. Kitchen laptop went away`, `PocketOS is asleep`. Position is never announced. Errors that need action (`Can't reach PocketOS`) are `role="alert"`.
- Rows: the name is the link or button, labelled `Play <title> by <artist>` / the file name and size; `⋯` is `More for <name>`; checkboxes `Select <name>`. The playing row has `aria-current="true"`.
- Video: the key is `Subtitles and sound` (`aria-haspopup="dialog"`); each group is a `radiogroup` labelled by its heading, each track a `radio` whose description is its sub-line; a track that can't be shown is `aria-disabled` with its reason; `Changing the sound…` is a `status`, the failure an `alert`. Playlist: `aside` labelled `Playlist`, an ordered list; the playing row has `aria-current="true"`; a video row's label in a mixed list starts with `Video`; a missing row is disabled and reads `Not on the card`; the small headings are read as group labels. The text view is one focusable region labelled `<name>, read only`.
- Player page: the list key is `Hide the playlist` / `Show the playlist` (`aria-pressed`) or, where the list opens over the page, `Playlist, 16 of 32` (`aria-haspopup="dialog"`). Autoplay is a `switch` labelled by its two lines. The row's `⋯` is reachable by Tab after the row itself.
- Chart: one image with all values in its label. Bars are not focus stops. Tick: `Finished`.
- Dialogs: `role="dialog"` (delete: `alertdialog`), `aria-modal`, labelled by their title. PIN: `aria-label="6-digit PIN"`, described by the message line (`role="status"`).
- Icon-only keys always have a label; decorative SVG is `aria-hidden`.

## 10. Motion

Little, and only from a press: overlays fade and rise 8 px in 140 ms; the picker and menus the same; toasts fade. The three "playing" bars move while sound comes out (the one ambient motion; it says "sound"). Spinners turn while something is awaited. No page transitions, no skeleton shimmer, no hover growth, no progress animation other than the real value. `prefers-reduced-motion`: everything jumps, the bars stand still, spinners become `…`.

## 11. What each screen needs from the server

New things are marked **new**. Everything must work without polling.

| Need | For | Shape |
| :--- | :--- | :--- |
| **new** one event stream (`GET /api/events`, SSE; a long poll like `/api/power/wait` as fallback) | every screen | events: `player`, `power`, `library` (gen changed), `playlists`, `uploads`, `sessions`, `playtime` (rev changed), `files` (a folder changed by an upload). A heartbeat no more often than every 25 s. Replaces the 2 s status poll |
| **new** player state | dock, player, picker | `{rev, state: playing\|paused\|stopped, track:{idx,title,artist,album,dur,format,liked}, pos, pos_at, queue_rev, shuffle, repeat, output:{kind: handheld\|browser, session, label}, moving:{to, since}\|null, hold: none\|game\|video, hold_title, video:{title,pos,dur}\|null, vol}`; position is drawn locally from `pos` + clock |
| **new** outputs | picker | paired browsers with an open stream: `{session, label, can_play:[mime…]}`; rename a session (`label`) |
| **new** move, report | moving, gone | `POST /api/player/output {to}`; from the output browser `POST /api/player/report {pos, state, vol}` every 5 s; the server's 10 s "gone" rule (§6.4); relay of play / pause / seek / volume to the output browser |
| queue | Playlist | the whole active list with stable ids, played rows included, the place in it, where it came from (`album` / `playlist` / `folder` / `songs` + name), per row `auto: true` when it was added as a random song and `missing` when the file is gone; **new** move, remove, play next. Playing a row is `POST …/queue/jump {id}` and changes only the place. A list with random songs is kept to 500 rows: the oldest played rows leave at the top |
| library, playlists, like, stream, art | Music | exist. **new**: `added` (file time) per track for `New on the card` and `Newest first`; the track's `format` |
| videos, thumb, stream | Videos | exist. **new**: `POST` the place from the browser so the handheld continues there; `dur` when the handheld knows it |
| **new** tracks of a video | Subtitles and sound | per video `{subs:[{id, lang, title, external, kind: text\|picture}], audio:[{id, lang, title, channels, default}]}`, read when the video is opened (not for lists). A text subtitle as WebVTT (`GET …/subs/<id>.vtt`, converted from SRT / ASS / the track inside the file; styling dropped). A stream with another sound track, starting at a given place: the picture is copied, never re-encoded; the sound is copied when the browser can play it, else turned into AAC stereo. One such stream at a time; it stops when the browser leaves. If the handheld cannot do it, the answer says so at once (the failure state) |
| **new** open from Files | Files, queue | `POST /api/player/open {path}`: the handheld builds the folder queue with its own rule (so both sides always agree) and answers with the queue; queue items carry `kind: song\|video`, `from: <folder>` and a thumbnail for videos. A text file is read with a size limit (`Range`) |
| books, cover, stream | Books | exist. **new**: `POST` the reading place back |
| **new** play time | Games, Home | per game `{system, path, title, secs, plays, first, last, finished, favorite, genre, year, on_card}`, seconds per local day (all games and per game), `day0`, clock set or not, incognito on or not, the game running now and since when; `POST` finished on / off, favorite on / off; a cover per game (the handheld's cached picture) |
| recents | Home, Recent | exists |
| files, mkdir, rename, delete, download, upload, uploads | Files, Uploads | exist. **new**: move and copy (also across cards, with progress as an upload-like job), an undo token for move; a reason code per failed upload |
| device, sessions, logout | Settings, rail | exist (battery, cards, address, version) |
| pairing | Connect | exists; the lockout answer carries `retry_after` |

Low power: the page loads each list once and again only on its `gen` / `rev` event; pictures lazily, four at a time; no request while the tab is hidden except the event stream; no timers other than the local position clock (stopped when hidden). App size budget: 150 KB of script and style before compression, no framework, no build step, no inline script or style.

## 12. Where every present function went

Every row is built (2026-12-26). The last column names the test that does it by hand in Chrome: `webui` = `scripts/test-webui.sh` (made-up answers), the others are parts of `scripts/test-companion.sh` (the real daemons). None of it was tried in Safari, Firefox or on a phone.

| Today | Now | Done, checked by |
| :--- | :--- | :--- |
| Home: now playing card | the dock (every screen) | yes: page3, page4, webui |
| Home: battery, SD card, library counts, connection tiles | Settings › PocketOS; the rail's device line; counts are gone (the Songs field says `Find in 5,214 songs`) | built; the battery row needs a look on the handheld (the test container has no battery) |
| Home: continue, recent activity with filters | Home › Continue; `Recent` page with the same filters | yes: page4 |
| Home: Shuffle liked, Upload files, New playlist keys | Music `⋯` › Shuffle all, Liked songs › `⋯` › Shuffle; Files › Upload; Playlists › New playlist | yes: page4 |
| Sidebar: Playing, playlists, device card, search field | the dock opens the player; Music › Playlists; the device line and Settings; search in the top bar | yes: page, page4 |
| Top bar: theme key | **removed**: the companion is dark only (user decision 2026-12-26) | yes: removed |
| Top bar: connection chip | the device line, and a banner only when something is wrong | yes: webui, page2 |
| Player bar: like, add to playlist, shuffle, repeat, handheld / here switch, time | the dock on the computer (like, shuffle, repeat, time); the row under the cover on the tablet; the player page on the phone; song `⋯` (add to playlist); the output pill and picker | yes: page, page2, page4, webui |
| Volume | under the output's name in the picker; in the dock on the computer, under the cover on the tablet, on the player page on the phone | yes: page, page3 |
| Music tabs, album / artist pages, playlists (new, rename, delete, add, remove), likes, folders, sort, list / grid switch | the same tabs and pages; actions in `⋯`; the list / grid switch is gone (albums are a grid, the rest lists) | yes: page4 |
| Videos: all, folders, not finished; resume; download hint | the same three tabs; Continue / Start over; the can't-play message with Download; **added:** subtitles and sound track in the video's bar | yes: page3, page4, webui |
| Books: keep reading, filters, reader (contents, text size, swipe, arrows), PDF in the browser, CBR download | Home › Continue and the bars on the shelf; chips; the reader bar; unchanged for PDF and CBR | yes: page4 |
| Files: card switch, breadcrumbs, `..` row, upload files / folder, drag and drop, new folder, rename, delete, select several, download, photo viewer | the same; `..` is replaced by breadcrumbs and the browser's Back; the rest in `⋯`, the checkboxes and the selection bar; **added:** move, copy; a song or video opens as a queue of its folder; text files open read only; other files offer Download | yes: page4, several |
| Uploads panel: totals, per-file state, cancel all, retry, replace, clear finished, pause around sleep | the uploads key and its list | yes: page4, upload |
| Settings: sign out, connected browsers, game art source | Settings (the theme choice is removed with the light theme) | yes: page4, page2 |
| Keyboard help `?` | `?` and Settings › Keyboard shortcuts (not on touch-only phones) | yes: page4 |
| Sleep / screen-off / disconnected notices | one banner + the dock state; the `screen off · power saving` note is gone (it asked nothing of the user) | yes: webui, page2 |
| Games: started on the handheld from recent activity | a game opens its Play time page (open choice 2) | yes: page4 |

## 13. The audit's findings, and why they cannot come back

| Finding | Made impossible by |
| :--- | :--- |
| File names missing; folder names missing in the picker (hidden grid cell) | rows never hide a grid child; the picker has its own one-column row; the CI width check on `.t` |
| PIN box wider than the phone, off-centre, digits shifted, focus ring | six drawn cells in a `minmax(0,1fr)` grid under one invisible input; centred both ways; no letter-spacing; the caret cell is a plate |
| A1 wrong folder on Move | the picker lists exactly the cards (`card`, `sd2`), shows breadcrumbs, and the key names the target |
| A2 broken Playing page, A8 phone bar | one player markup rendered by one function for dock, mini player and page; state table §6.4 drives all three |
| A3 upload does not appear, dead shortcuts, stale sidebar | modules export through one object (no `window.` lookups); refresh comes from the `files` / `library` events; shortcut guard §8 |
| A4, A5, A7 sideways scroll, cut reader, no room for names | §3 layout rules and the CI check |
| A6 unreadable Undo, C4 low contrast | two inks only; toast keys are normal keys; contrast table §4 |
| B1 shuffle not sent | shuffle is a field of the one player state, set by one command |
| B2 "finished" with failures | the summary line counts done, failed and needing you separately; bytes only when sent |
| B3, B13 blank settings, empty drop box on error | every list has a written error state with `Try again`; Settings draws without the server |
| B4 settings below the fold | Settings and the device line are pinned; the rail has no growing list |
| B5 chip off the screen | no chip; a banner that wraps |
| B6, D4 mixed controls | one segmented control, one chip, one key; no view switches |
| B7 search history spam | `replaceState`; one field |
| B8, B9 PIN copy | wording table §7 |
| B10 comic does not fit | comic pages are sized to the window height |
| B11 second tab | the newest tab plays |
| B12 toast over upload keys | toasts sit above the uploads key on a phone; one toast at a time above the dock |
| C1 to C3, C5 keyboard, dialogs, small targets | §5 (real links and buttons, 44 px, focus trap, Cancel focused), §8 |
| D1, D2, D3, D5 rings, glow, borders, tall Files header, PIN | the plate; border budget; Files header is one line; PIN submits itself |
| E unused CSS, missing font | one stylesheet written from this spec's component list; open choice 3 |

## 14. Not in this design

Lyrics, internet covers or metadata, accounts, casting to other speakers, starting a single video on the handheld from the Videos page (a folder queue that plays on PocketOS does reach its videos there), subtitle styling and picture subtitles in a browser, searching files, changing handheld settings (brightness, Wi-Fi), HTTPS. Rejected and left out on purpose: streaks, goals, reminders, star ratings, percent complete, "how long to beat", backlog states.

## 15. Choices

**Decided by the user, 2026-12-26** (this wins over the wording below): with nothing playing, music starts in the browser in use; a browser may mark a game finished or favorite but never starts one on the handheld; the Inter font ships with the page; the rail says "Games", the page "Play time"; dark only. The player page of §6.5 (large cover or video, controls only in the bottom bar, slim playlist that can be hidden, Autoplay switch) was approved the same day, with two corrections to the mock: the output's name stays readable at 1180 px, and the Autoplay switch stays in reach while it is off.

1. **Where music starts when nothing is playing.** `This browser` (recommended: you are sitting at it, and the handheld never makes a sound nobody at it asked for) or `PocketOS`. Either way it is a setting and the pill shows it before you press play.
2. **May the browser start a game on the handheld?** No: a game's row opens its Play time page (recommended: somebody may be holding the handheld, and a game cannot be controlled from a browser anyway). Or yes, as `Start on PocketOS` in the game's `⋯`, only while no game runs.
3. **Font.** Ship Inter (latin subset, one variable file, about 110 KB inside the server) so the app looks the same everywhere and like the handheld (recommended), or use each device's own font and ship nothing. Japanese and other scripts use the device's font in both cases.
4. **Marking finished and favorite from the browser.** Allowed (recommended: one tap, undone the same way, same files the handheld writes) or view only, so that only the handheld changes game records.
5. **The navigation word for the dashboard.** The rail says `Games` and the page is titled `Play time` (recommended: Games is where people look; the page can later grow a library) or the rail itself says `Play time`.
