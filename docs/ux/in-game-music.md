# In-Game Music — the Lite Player

**Status:** superseded (Dec 2026). The lite player (`games_music.c`, `games_music_draw.c`) and the drawer's `playlist` row are gone: the drawer now has `music` (A = play / pause), **`music player`** (A opens the full Music app over the paused game; B from its library returns to the drawer) and **`music volume`** (the session-only channel). Canonical behaviour: `docs/ux/02-content-and-utility-apps.md` §1.5 Zone 0. The rest of this file is kept as history.
**Request:** "I want the user to be able to get to a lite music player when in game, to select a song on a playlist etc, but of course it's not minimal, no visualizer."
**Baseline:** requirements v1.3 §6.7, §6.7.1, §6.8 · `docs/ux/00-foundations-and-shell.md` §4–§6 · Keybed kit (`core/kb.h`) · current pause drawer (`frontend/src/domains/games/games_pause.c`, `games_menu_sub.c`, `games_ui.h`).
**Fixes audit findings:** M-05, M-13, M-21 in [`music-player-audit.md`](./music-player-audit.md). **Depends on:** M-02 (daemon queue) and M-04 (likes by path, playlists) — see §10.
**Supersedes:** the `[Open Music App]` button and mixer wording in `02-content-and-utility-apps.md` §1.5 where they differ.

---

## 1. What it is

A fifth sub-view of the pause drawer, called **music**. It sits in the same 448 px left panel as `audio mix` and `cheats`; the paused game stays visible on the right. It lets the player:

- see what is playing and how far in it is;
- play, pause, skip, seek, shuffle, repeat;
- pick a song from **up next**, **playlists**, **albums**, **artists** or **songs**;
- like a song;
- set how loud the music is against the game (the Music channel of the §6.7.1 mixer).

It is built from text rows and five keys. It has no pictures and nothing that moves.

### Decisions

| Question | Decision | Why |
| :--- | :--- | :--- |
| How is it reached? | **A on the drawer's music row.** Optional later: keep MENU held for 0.5 s to land there directly (§2.2). | One obvious path for a non-technical user. The game owns every button except MENU, so no chord is taken from it. |
| Does the game keep running? | **No, it is paused**, as for every drawer view. | The core runs in the UI process on one A53 core; browsing a list while emulating would cost frames in both. |
| Seek? | **Yes: L2/R2, 10 s a press**, on the player level only. No focusable scrub bar. | Saves a focus stop; shoulder keys are not auto-repeated, so one press is one command. |
| Queue? | **View and jump only** (`up next`). No reorder, remove or "play next". | Keeps it lite; editing stays in the full app. |
| Browse depth? | **Two levels**: a list of groups, then its songs. Artists open straight to their songs. No folders. | Folders need disk reads on the UI thread. |
| Search? | **None.** Hold Up/Down (accelerates), L2/R2 jump a letter or a page. | No on-screen keyboard over a game. |
| Volume? | One row: **music volume**, the session-only Music channel. Game and master stay in `audio mix`. | §6.7.1. Hardware Vol± remains master. |
| Full player? | **Removed from the drawer's X key.** Kept only as the last row, `full player`, and only if the guards in §8.3 are built; otherwise drop the row. | Audit M-21: from the full player MENU and START lead away from the game. §6.7 asks for the entry, so it is kept behind a guard. |

### What it leaves out

Visualiser · large cover art (the card shows a 48 px thumb only) · waveform · large clock · equaliser · sound effects · playback speed · sleep-timer controls (a running timer still fires) · folders · search · playlist editing · queue editing · tabs and the letter rail · veils, sheets and toasts · any animation, marquee or blinking marker.

---

## 2. Getting there and back

### 2.1 From the pause drawer (required)

`MENU` in a game opens the drawer with the cursor on `resume`, as today. The second row is the music row.

```
MENU ──▶ drawer (resume) ──Down──▶ music row ──A──▶ music view
                                                     │  B / Left : back one level
                                                     └─ MENU      : straight back to the game
```

Three presses reach the player (`MENU, Down, A`); one press returns (`MENU`).

Changes to the music row (`games_pause.c` row 1):

| Key | Today | New |
| :--- | :--- | :--- |
| A | play / pause | **open the music view** (like every other chevron row) |
| X | open the full player | **play / pause** |
| Left / Right | prev / next (auto-repeats, M-05) | nothing |
| L1 / R1 | nothing | **prev / next** — on any row of the main drawer, while a track is loaded |

The row shows the state label, the title, one play/pause glyph and a chevron. The prev/next glyphs go (they could never be focused).

### 2.2 Direct shortcut (optional, phase 2)

**Keep MENU held.** The drawer opens on press as it does now (no delay is added to a tap). If MENU is still down 500 ms later, the drawer switches to the music view. Nothing is taken from the game and there is no chord to learn.

- Needs a "MENU is held" query from `main.c` (key-down and key-up are already seen there for hold-to-repeat). The long-press of Power, which also sends `ACT_QUICK`, never triggers it.
- Advertised once, in the helper card of the music row: `tip: keep menu held in a game to jump here.`
- Rejected: MENU + shoulder chords (the drawer has already opened on the MENU press), SELECT (games use it), a double tap (delays every single tap).

The fast path for the commonest need — skip this song — needs no shortcut: `MENU, R1, MENU`.

### 2.3 Returning to the game

- **MENU** from any level of the music view resumes the game at once.
- **B** (or **Left** in a list) steps back one level: songs → group list → player → main drawer with the cursor on the music row → `resume`.
- Music keeps playing through all of it. Resuming never pauses, restarts or re-seeks the track.
- The music view remembers its level and cursor until the game is quit, so the next visit continues where the player left off. `games_pause_reset_cursor()` does not clear it; quitting or launching a game does.

---

## 3. Layout

All positions are absolute screen pixels. The drawer panel is `kb_panel_box(12, 8, 448, 692)`; content runs from `x = 28`, width `404` (`PX`, `PW` in the existing code). The game stage, the frozen frame `(476, 114, 532, 476)`, the helper card `(472, 608, 540, 82)` and the hint bar are untouched.

Only four type sizes are used, all already cached by the drawer: 16, 18, 20 and 24 px.

### 3.1 Player level

```
 x=28                                   432
┌──────────────────────────────────────────┐ ┌──────────────────────────────┐
│ ‹ music                                  │ │ Advance Wars    mGBA · paused│
│┌────────────────────────────────────────┐│ │┌────────────────────────────┐│
││ now playing                 1:42 / 4:05││ ││                            ││
││ Midnight City Drive                    ││ ││                            ││
││ Lo-Fi Synthwave                        ││ ││      paused game frame     ││
││ ━━━━━━━━━━━━━━━━━───────────────────── ││ ││                            ││
│└────────────────────────────────────────┘│ ││                            ││
│ ┌─────┐┌─────┐┌────────┐┌─────┐┌─────┐   │ ││                            ││
│ │shuf ││ ◀◀  ││   ❙❙   ││ ▶▶  ││ rep │   │ │└────────────────────────────┘│
│ └─────┘└─────┘└────────┘└─────┘└─────┘   │ │┌────────────────────────────┐│
│  up next                      3 of 24  › │ ││ helper text for the focused││
│  playlists                          4  › │ ││ control, two lines.        ││
│  albums                            12  › │ │└────────────────────────────┘│
│  artists                            9  › │ └──────────────────────────────┘
│  songs                             48  › │
│  music volume          ‹ follow master › │
│  full player                           › │
└──────────────────────────────────────────┘
 [A] pause  [L1 R1] skip  [L2 R2] seek  [Y] like  [B] back  [MENU] game
```

| Element | Rect (x, y, w, h) | Drawing |
| :--- | :--- | :--- |
| Header | 28, 24, 404, 28 | `gui_header()` with back chevron, `music`, 24 px SemiBold |
| Now-playing card | 28, 64, 404, 116 | `surface` rrect, radius 14, never focused |
| · state label | 44, 74 | 16 px Medium `muted`: `now playing` / `paused` / `nothing playing` |
| · time | right edge 416, 74 | 16 px tabular `muted`: `1:42 / 4:05` (`1:42` alone when the length is unknown) |
| · title | 44, 96, w 372 | 20 px SemiBold `text`, `font_draw_ellipsis`; keeps its case |
| · artist | 44, 124, w 372 | 16 px Regular `muted`, ellipsis |
| · progress | 44, 156, 372, 10 | `kb_progress()`; display only |
| Transport keys | y 192, h 56; x 28 / 106 / 184 / 284 / 362; w 70 / 70 / 92 / 70 / 70 | `kb_key()`: shuffle, prev, repeat `KEY_ALPHA`; play/pause `KEY_PLAY`; 24 px glyph, no label; `kb_led()` on shuffle and repeat |
| List rows ×7 | x 28, w 404, h 56; y 264, 324, 384, 444, 504, 564, 624 | `gui_row()`; label 18 px Medium at x 44; value 16 px tabular `muted` right-aligned at 398; chevron at 420 |
| `music volume` row | same row grid | label + `gui_stepper()` (176 × 32) in place of value and chevron |

Play/pause is the only yellow element (playback accent). A focused key is the inverse plate (no ring, user decision 2026-12-23); nothing is outlined.

### 3.2 List level (groups or songs)

```
┌──────────────────────────────────────────┐
│ ‹ albums                          3 / 12 │
│┌────────────────────────────────────────┐│
││ ▶ Midnight City Drive             1:42 ││   mini line, never focused
│└────────────────────────────────────────┘│
│  Discovery                         14  › │
│  Handheld Sessions                  2  › │   ten rows, 56 px each
│  Night Drive EP                     2  › │
│  …                                       │
└──────────────────────────────────────────┘
```

| Element | Rect | Drawing |
| :--- | :--- | :--- |
| Header | 28, 24, 404, 28 | back chevron + list name (24 px SemiBold, ellipsis 250 px); right: `3 / 12` 16 px tabular `muted` (cursor / total) |
| Mini line | 28, 64, 404, 44 | `surface` rrect; `kb_marker` 14 px (`play` yellow when playing, `muted` when paused); title 16 px SemiBold ellipsis 290 px; elapsed time 16 px tabular right. Hidden when nothing is loaded (rows then start at y 64, eleven fit) |
| Rows ×10 | x 28, w 404, h 56, y 116 + 56·n | `kb_focus_row()` on the cursor |
| · group row | | name 18 px SemiBold at x 44 (ellipsis 290 px); song count 16 px tabular `muted`; chevron |
| · song row | | 14 px `kb_marker` at x 44 on the current song (static, never animated); title 18 px SemiBold at x 68 (ellipsis 290 px); duration 16 px tabular `muted` right, blank when unknown |

The **helper card** on the right carries what does not fit in a 404 px row. It is redrawn only when the cursor moves:

- song row: `<title> · <artist> · <album>` (ellipsis at two lines), plus ` · liked` when liked;
- group row: `<name> · 14 songs`;
- current song row: `playing now. a pauses.`

### 3.3 Empty states (text only, centred in the list area, no icon tile)

| When | Title (20 px SemiBold) | Body (16 px Regular `muted`, wraps at 372 px) |
| :--- | :--- | :--- |
| Library has no songs | `no music found` | `copy songs to the music folder on the sd card.` |
| Daemon not answering | `music is starting` | `one moment.` |
| No playlists and no likes | `no playlists yet` | `like a song with y, or add playlists with the web companion.` |
| `liked songs` is empty | `no liked songs yet` | `press y on a song to add it here.` |
| Nothing loaded (player level) | card reads `nothing playing` / `pick something below.` | transport keys are drawn with `muted` glyphs and skipped by focus; the cursor starts on `playlists` |

With no songs at all the player level shows only the header and the first empty state; the hint is `[B] back  [MENU] game`.

---

## 4. Button map and hints

Keys that mean the same on every level of the music view:

| Key | Action |
| :--- | :--- |
| **MENU** | back to the game |
| **B** | back one level |
| **X** | play / pause |
| **L1 / R1** | previous / next song |
| **Vol − / +** | master volume (existing OSD) |

SELECT, START and L3 do nothing while a game is loaded (already true: the games screen reports a modal).

### 4.1 Per state

Hints (shown with a capital first letter since 2026-12-26, via `shell_draw_hints()`); each fits the 960 px bar.

| State | Keys | Hint bar |
| :--- | :--- | :--- |
| **Drawer, music row** (track loaded) | A open · X play/pause · L1/R1 skip · Up/Down move · B resume | `[A] open  [X] pause  [L1 R1] skip  [▲▼] move  [B] resume` |
| Drawer, music row (nothing loaded) | A open · Up/Down · B | `[A] open  [▲▼] move  [B] resume` |
| **Player, a transport key** | A press the key · Left/Right next key (stops at the ends) · Down to the list · L2/R2 seek −10 s / +10 s · Y like the current song | `[A] <key action>  [L1 R1] skip  [L2 R2] seek  [Y] like  [B] back  [MENU] game` |
| **Player, a browse row** | A or Right open · Up/Down move (Up from the first row returns to the last-used key) · L2/R2 seek · Y like | `[A] open  [L1 R1] skip  [L2 R2] seek  [Y] like  [B] back  [MENU] game` |
| **Player, music volume row** | Left/Right change by 5 · A nothing | `[◀▶] quieter / louder  [L1 R1] skip  [B] back  [MENU] game` |
| **Group list** | A or Right open · B or Left back · Up/Down move · L2/R2 jump | `[A] open  [X] pause  [L1 R1] skip  [L2 R2] jump  [B] back  [MENU] game` |
| **Song list** | A play from here · Y like · B or Left back · Up/Down move · L2/R2 jump | `[A] play  [Y] like  [X] pause  [L2 R2] jump  [B] back  [MENU] game` |
| Song list, cursor on the current song | A play / pause | `[A] pause  [Y] like  [L2 R2] jump  [B] back  [MENU] game` |
| Empty list | B back | `[B] back  [MENU] game` |

`<key action>` is the result of pressing A: `shuffle on` / `shuffle off`, `previous`, `pause` / `play`, `next`, `repeat all` / `repeat one` / `repeat off` (the state A will switch **to**). `[X] pause` reads `[X] play` while paused; `[Y] like` reads `[Y] unlike` on a liked song.

### 4.2 Rules

- **A on a song** makes the visible list the queue, starting at that song, and starts it. The view stays on the list; the marker and the mini line move. The helper card then reads `playing. press menu to go back to the game.`
- **A on the current song** toggles play/pause; it never restarts the song (audit M-07).
- **L2/R2 "jump"**: in A–Z lists (`songs`, `albums`, `artists`) to the first row of the previous / next initial letter; in all other lists by ten rows. The header counter (`37 / 212`) shows the result.
- **Up/Down** auto-repeat and accelerate (existing `main_repeat.c`) and **stop at the ends** — no wrap.
- **Left/Right never send a transport command.** They move focus, go back, open, or step the volume. The volume row sends at most one `VOL` per 100 ms while held and one on release.
- **Previous** restarts the song when more than 3 s in, otherwise goes to the previous one (daemon change; today it always goes back one).
- **Seek** is ±10 s in both directions.
- No toast is shown in the music view. State changes appear in the key (LED, glyph), the card and the helper text.

### 4.3 Focus order

Player level, top to bottom: transport keys (one row; default **play/pause**) → `up next` → `playlists` → `albums` → `artists` → `songs` → `music volume` → `full player`.

- First entry: play/pause. With nothing loaded: `playlists`.
- Keys → list: Down goes to the row last used (first time `up next`). List → keys: Up from `up next` goes to the key last used.
- Disabled rows are skipped: `up next` when nothing is loaded; `music volume` is focusable but inert when no music is playing (it must explain itself, §6).
- Entering a list puts the cursor on the current song or its group when it is in that list, otherwise on row 1. Coming back restores the parent cursor.

---

## 5. Content of each list

| Row | Opens | Order | Notes |
| :--- | :--- | :--- | :--- |
| `up next` | the queue | queue order | cursor starts on the current song; A jumps to a song. Value `3 of 24`. View only. |
| `playlists` | `liked songs` first, then playlists A–Z | — | each opens its songs in playlist order. `liked songs` always exists. Value = number of playlists. |
| `albums` | albums A–Z → songs in track order | A–Z | value = album count |
| `artists` | artists A–Z → that artist's songs, grouped by album, track order | A–Z | no album level |
| `songs` | every song A–Z | A–Z | value = song count |

Missing tags read `unknown artist` / `unknown album`. Names from files keep their case; every label above is lowercase chrome.

---

## 6. Music volume (the mixer's Music channel)

One row on the player level; the same value and wording must be used by the `music volume` row of `audio mix`.

| Aspect | Rule |
| :--- | :--- |
| Meaning | Loudness of music relative to master, for this game session only. It changes neither game volume nor master. |
| Values | `follow master` (= 100 %, the default), then `95%` … `5%` in steps of 5, then `muted` (0 %). Right from `95%` returns to `follow master`. |
| Shown as | stepper text: `follow master`, `85%`, `muted` — a word or number, never colour alone. |
| Default | `follow master` at the start of **every** game session. |
| Reset | to `follow master` when the game is quit from the drawer, when the core stops for any reason (`retroarch_stop()`), when a new game starts, and at UI start. Never written to prefs. |
| No music playing | the stepper is replaced by `start music to adjust` (16 px `muted`); Left/Right do nothing; the stored value is not touched. |
| Helper text | `only changes music while this game is open. game and master volume are in audio mix.` |
| Hardware Vol± | always master. |

Changes needed to today's code (audit M-13): default `music_vol` 100 instead of 85; the daemon's own default 85 is overwritten by a `VOL` at UI start; add `media_mixer_music_follow()` to the media seam and call it on the four reset paths; outside a game the music gain is always 100 %.

---

## 7. Exact copy

Shown in sentence case since 2026-12-26. `<…>` is user content and keeps its case.

| Place | Text |
| :--- | :--- |
| Drawer row label | `now playing` · `paused` · `music` (nothing loaded) |
| Drawer row title | `<title>` · `nothing playing` |
| Drawer row helper | `pick a song, playlist or album. x pauses, l1 and r1 skip.` |
| Drawer row helper, nothing loaded | `pick something to listen to while you play.` |
| View header | `music` · `up next` · `playlists` · `albums` · `artists` · `songs` · `<group name>` |
| Card state | `now playing` · `paused` · `nothing playing` |
| Card, nothing loaded | `pick something below.` |
| Rows | `up next` · `playlists` · `albums` · `artists` · `songs` · `music volume` · `full player` |
| Row values | `3 of 24` · `4` · `12` · `9` · `48` |
| Fixed playlist | `liked songs` |
| Helper, shuffle key | `shuffle is off. songs play in order.` / `shuffle is on. songs play in a random order.` |
| Helper, prev key | `back to the start of this song, or the one before.` |
| Helper, play key | `music keeps playing when you go back to the game.` |
| Helper, next key | `skip to the next song.` |
| Helper, repeat key | `repeat is off.` / `repeat all: the list starts again at the end.` / `repeat one: this song plays again.` |
| Helper, browse rows | `the songs coming up. pick one to jump to it.` · `your playlists and liked songs.` · `browse by album.` · `browse by artist.` · `every song, a to z.` |
| Helper, full player | `opens the music app. your game stays paused.` |
| Helper, after choosing a song | `playing. press menu to go back to the game.` |
| Helper, like | `added to liked songs.` / `removed from liked songs.` |
| Helper, background music off (§8.1) | `background music is off in settings, so it was paused for this game. play turns it on until you quit.` |
| Volume values | `follow master` · `85%` · `muted` · `start music to adjust` |

---

## 8. Interactions with the rest of the system

### 8.1 Background-music setting (`settings › sound › music keeps playing in games`)

- **On (default):** music keeps playing when a game starts. The lite player controls it.
- **Off:** music is paused at launch (`game_overlay_screen.c:62-64`). The lite player is still reachable. Pressing play there is an explicit choice: music plays for this session only. The setting is not changed, and the next launch pauses again. While the setting is off and music is paused, the play key's helper shows the "background music is off" line from §7.

### 8.2 Game audio and the media session

- The drawer pauses the core, so game audio is silent while browsing; music stays audible so a choice is heard at once. On resume, game audio returns at its `audio mix` level and music at master × music volume.
- Music and game audio are separate streams (`pocket-musicd` and the core's SDL device). The lite player never touches game volume.
- Only music is offered. If a video was the active session, it stays stopped; starting a song follows the usual one-session rule. The drawer row and card read from the music status, never the video title.
- Queue, shuffle, repeat and position are untouched by entering, leaving or quitting the game (§6.7.1 "Game exit and handoff").
- A sleep timer set earlier still pauses the music; the card then reads `paused`.
- Screen timeout: unchanged. The screen goes off, music continues, the drawer and the music view are as left on wake.
- **Ports (PortMaster):** not covered. The UI exits and the daemon releases the audio device for the port, so there is no drawer and no music.

### 8.3 `full player` row (guarded)

Opens the Music app with the game still paused (`shell_push_music`). It may ship only if, while a game is loaded:

1. MENU in the Music app returns to the game instead of opening the Control Center;
2. START and L3 are ignored;
3. the visualiser display mode is forced to cover-only (no 30 fps path with a core in memory).

If these are not built, remove the row; the lite player covers §6.8 on its own, and §6.7's "open full Music application" needs a recorded waiver.

---

## 9. Render and memory budget

The drawer view is a static list. Everything below is a requirement, not a guess; the measured numbers are **unverified** until run on a Brick Pro.

| Item | Budget |
| :--- | :--- |
| **Redraws** | Only on (a) a button press, (b) a change in the music status: second tick, track, play state. Idle with music playing: **≤ 2 frames/s**. Idle with music paused: **0** (wait for input). |
| **Main-loop change** | Today any loaded game counts as "busy" and keeps the loop at full rate even in the drawer (`frontend/src/main.c:299-300`). While paused, only `display & sound` (live preview) needs that. Other drawer views, the music view included, must fall through to `SDL_WaitEventTimeout` with a 500 ms tick when music plays, 1000 ms otherwise. |
| **Per frame** | No alpha blending (no veil; the drawer is opaque). No anti-aliased shape larger than a 24 px glyph. At most 10 list rows + 1 focus row + 5 keys: under 70 fills and 35 text runs. The frozen game frame is one cached blit. |
| **Textures** | **None new.** No cover cache, no render targets. Glyphs come from the existing cache in sizes the drawer already uses (16, 18, 20, 24). |
| **Memory** | One index array per open list (`int16_t[track cap]`) and one group table, both static; the same buffers serve every list. No heap allocation while the view is open. |
| **List building** | Once, on entering a list or when the daemon's track count changes. Never per frame or per key. Grouping is sort-then-unique, not pairwise compare. |
| **File I/O** | None from the UI. No `readdir`, no `stat`, no tag reading, no art decoding. Playlists and likes are read by the daemon. |
| **IPC** | One command per press. L1/R1/X/A are not auto-repeated. Seek is one `SEEK` per L2/R2 press. Volume: at most one `VOL` per 100 ms. Status poll stays at the existing 400 ms. Socket timeouts 250 ms so a stuck daemon cannot freeze the drawer. |
| **Animation** | None. The play marker is static, long titles are cut with an ellipsis (no marquee), the progress bar steps once a second. |
| **Input to screen** | One frame after the press (target < 50 ms, unverified). |

---

## 10. Implementation notes

**Files (each ≤ 400 lines, added to `SRCS` in `frontend/Makefile`):**
`domains/games/games_music.c` (state, input, list building) and `domains/games/games_music_draw.c` (render, hints, helper text). They include only `core/*`, their own domain and `domains/media/media_session.h`, which is an allowed seam. Add `GMENU_MUSIC` to `gmenu_view_t`; `games_pause.c` routes row 1 to it and passes MENU through as "resume".

**Additions to the media seam (`media_session.h`):**

| Need | Call |
| :--- | :--- |
| Play a list from a position | `media_session_play_list(const int *idx, int n, int start)` |
| Read the queue | `media_session_queue()` exists (active queue: library or Files folder); it must return the index queue once the daemon has one |
| Like by track | `media_liked_get(int idx)` / `media_liked_toggle_idx(int idx)` |
| Playlists | `media_playlist_count()`, `media_playlist_name(i)`, `media_playlist_tracks(i, out, cap)` |
| Mixer reset | `media_mixer_music_follow()` |
| Shuffle / repeat state | read from daemon `STATUS` (audit M-15) |

**Daemon (`pocket-musicd`) work this spec waits on:**

1. `QUEUE <start> <i,i,…>`, `QLIST`, and `qpos=`/`qlen=`/`shuffle=`/`repeat=` in `STATUS` (audit M-02, M-15). The daemon already switches between the library and a Files folder queue (`PLAYDIR`, `LIBSELECT`, `q=`, `gen=`); this generalises that to any list of library indices.
2. Track number tag; `PREV` restarts after 3 s.
3. Likes stored by path; `.m3u` playlists from `music/playlists/` (audit M-04).

**If the daemon work is late**, the view can ship in a reduced form: `up next` is labelled `all songs` and opens the songs list at the current one; `playlists` shows `liked songs` only; A on a song sends `LIBSELECT`. State this in the release notes — albums will not play in order (audit M-02).

**Phasing:** (1) music row rework + player level + songs/albums/artists with `LIBSELECT`, music-volume reset, main-loop throttle; (2) daemon queue, `up next`, playlists, likes; (3) hold-MENU shortcut, guarded `full player`.

## 11. Test checklist

Snapshot sequences start on Home with the music tile focused; `right,right,a,a,wait,wait,wait` launches the first game (`POCKET_DEMO=1` supplies four songs).

| # | Keys after launch | Expect |
| :--- | :--- | :--- |
| 1 | `menu,down` | music row: label, title, one play glyph, chevron; hint `open · pause · skip · move · resume` |
| 2 | `menu,down,a` | music view, focus on play/pause; game frame still visible on the right |
| 3 | `menu,down,a,menu` | game running fullscreen; music state unchanged |
| 4 | `menu,down,a,b,b` | game running (two steps back, then resume) |
| 5 | `menu,down,a,down,down,down,a` | `albums` list, counter `1 / n`, mini line present |
| 6 | `…,a,a` | album opened, first song playing, marker on row 1, view still on the list |
| 7 | `…,a` again on the same row | paused, position kept |
| 8 | hold `down` in `songs` | stops on the last row |
| 9 | `menu,down`, hold `right` | nothing happens |
| 10 | `menu,r1,menu` | next song, game resumed |
| 11 | music volume: `left ×3` | `85%`; quit the game, start another: `follow master` |
| 12 | stop music, open the view | `start music to adjust`, transport keys muted, cursor on `playlists` |
| 13 | background music off, launch, `menu,down,a,a` | music plays; relaunch: paused again |
| 14 | all three themes | no text under 16 px, one focus plate, yellow only on play/pause |
| 15 | on device, music playing, view idle 10 s | ≤ 2 redraws/s (counter in a debug build) |
