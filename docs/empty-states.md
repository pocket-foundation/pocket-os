# Empty States

Status: design spec, v1 (static)
Applies to: `frontend/src/core/empty_state.{h,c}` (new) and every domain screen that can hold zero items.
Target: TrimUI Brick Pro — 1024x768, 4:3 IPS, 100% controller, no touch.

This document is complete enough to implement without further design decisions. Where a value is
given, use it exactly. Where a string is given, copy it verbatim from the copy deck in §6.

---

## 1. Design principles

1. **Calm, never scolding.** An empty state reports a fact and offers a way forward. It never uses
   "Oops", "Sorry", "Uh oh", "!", emoji, or red. Red (`#e1534a`-class tones) is reserved for errors
   in toasts; an empty library is not an error.
2. **Exactly one next action, or none.** A state either has one primary pill or zero actions. Never
   two competing buttons. If the only sensible action is Back (already on `B`), ship zero actions and
   let the hint bar carry it.
3. **Controller-first.** Every state is fully usable with the D-pad and face buttons. The primary
   action is reachable by `A` without moving focus first. The hint bar always shows the real keycap
   tokens via `shell_draw_hints()`; never print raw `[A]` brackets in the body copy.
4. **No fake data, ever.** Zero items means zero items. A screen may not substitute sample tracks,
   sample books, sample ROMs, sample shares, or invented disk sizes to "look full". Demo fixtures are
   deleted, not hidden behind a flag.
5. **One geometry, reused.** Every empty state is the same centred column (icon disc → title → body →
   pill) at one of two sizes. This is what makes a dozen screens read as one product instead of a
   dozen patches.
6. **Accent appears once.** If the state has a pill, `accent` is used for the pill fill only. No pill
   means the state is entirely neutral (`surface` / `border` / `text` / `muted`). This keeps the eye
   on the escape hatch.
7. **Works on all three themes.** Graphite, Paper Light, and Pure Black. No state may rely on a
   shadow, a gradient, or a colour that only exists in one theme. Contrast is checked in §8.
8. **Legible at a glance from ~2 m.** Titles ≥ 19 px, bodies ≥ 16 px, and never a paragraph. Two
   lines maximum, ≤ 56 characters per line.

---

## 2. Screen model and shared tokens

From `frontend/src/core/types.h`:

```
SCREEN_W = 1024
SCREEN_H = 768
TOPBAR_H = 70
HINTBAR_H = 62
```

> Note: `docs/ui-preview.html` still shows 68 / 56 px bars. The C constants are authoritative; use
> 70 / 62. (This is the only discrepancy between the preview file and the running UI.)

Default content pane (between the two bars):

```
empty_state_pane() = { 0, 70, 1024, 636 }      /* x, y, w, h */
```

Full-screen pane (no bars, e.g. the ebook reader):

```
empty_state_fullscreen() = { 0, 0, 1024, 768 }
```

Colour tokens used by empty states (from `core/theme.h`, all three themes):

| Token | Used for |
|---|---|
| `surface` | icon disc fill, pill-free card wells |
| `border` | icon disc 1 px ring, idle Now Playing pill ring |
| `text` | title |
| `muted` | body, icon glyph, secondary text |
| `accent` | action pill fill only |
| `accent_fg` | action pill label |
| `bg` | never painted by the component; the host screen already owns the backdrop |

The component never clears the screen and never draws the top bar or hint bar.

---

## 3. The `empty_state_t` component

### 3.1 Placement

`frontend/src/core/empty_state.h` and `frontend/src/core/empty_state.c` already exist (landed ahead
of this spec). `core/*` is importable from every domain under the boundary rules in `AGENTS.md`, so
no domain needs a new exception. Verify `empty_state.c` is in the explicit `SRCS` list in
`frontend/Makefile` (it is not a wildcard). Current file: 99 lines, well under the 400-line cap.

### 3.2 Struct and API (as shipped, plus 3 additions)

```c
/* frontend/src/core/empty_state.h — existing, unchanged */
typedef struct {
    uint32_t    icon;    /* Phosphor codepoint, e.g. PH_MUSIC */
    const char *title;   /* short headline, title case */
    const char *body;    /* supporting copy, '\n' separated */
    const char *action;  /* optional pill label, e.g. "Open Settings" */
    const char *hint;    /* optional keycap hint, e.g. "[A] Open  [B] Back" */
} empty_state_t;

void empty_state_render(SDL_Renderer *r, font_ctx_t *f, const theme_t *th,
                        int x, int y, int w, int h, const empty_state_t *es);
```

Optional helpers proposed for later (the shipped screens call `empty_state_render` directly and do
not use these yet; no signature changes to the call above):

```c
#define ES_TITLE_MAX 34     /* characters, excluding the NUL */
#define ES_BODY_MAX  90     /* characters, excluding the NUL */

/* Canonical panes, so screens stop hardcoding rects. */
SDL_Rect empty_state_pane(void);        /* {0, TOPBAR_H, SCREEN_W, SCREEN_H-TOPBAR_H-HINTBAR_H} */
SDL_Rect empty_state_fullscreen(void);  /* {0, 0, SCREEN_W, SCREEN_H} */

/* Single-row variant for cards and carousels. See §3.3 ROW. */
void empty_state_render_row(SDL_Renderer *r, font_ctx_t *f, const theme_t *th,
                            int x, int y, int w, const empty_state_t *es);

/* es->hint, or "[B] Back" when NULL. Returned from the screen's hint_text(). */
const char *empty_state_hint(const empty_state_t *es);
```

Contract:

- Pure render — no allocation, no cached state, no timers, safe to call every frame.
- `title == NULL` draws nothing (`assert` in debug). `body`, `action`, `hint` are independent and
  optional: an action may exist without a body, a body without an action.
- **`hint` is drawn by the component** as one muted 16 px line (15 px compact) under the pill, so
  the key for the single action is visible in place. The bottom bar should carry the same tokens via
  `hint_text()`. Keep the line to one short token pair; longer hint sets belong in the bottom bar.
- The component does **not** consume input. The host screen implements the `A` handler for the pill.

### 3.3 Presets

`compact = (h < 320 || w < 420)` — keep the shipped rule. Two stacked presets plus one row variant.
Numbers marked **(D#)** are deltas from the current implementation; everything else is as shipped.

| Value | FULL (h ≥ 320 and w ≥ 420) | COMPACT (h < 320 or w < 420) | ROW (cards, carousels) |
|---|---|---|---|
| Icon disc diameter | 104 | 68 | none |
| Disc corner radius | 52 — circle **(D1)** | 34 — circle **(D1)** | — |
| Disc rings | one 1 px `border` ring **(D2)** | one 1 px `border` ring **(D2)** | — |
| Disc fill | `surface` | `surface` | — |
| Icon glyph size | 46 | 32 | 26 |
| Icon glyph style / colour | `filled = 0`, `muted` **(D3)** | `filled = 0`, `muted` **(D3)** | `filled = 0`, `muted` |
| Gap disc → title | 14 | 10 | n/a |
| Title size / style | 30 px / 0 (Inter Bold) | 23 px / 0 | 19 px / 0 |
| Title max width | `w − 48` (560 typ. at 1024) | `w − 48` | `w − 56` |
| Gap title → body | 14 | 10 | 4 |
| Body size / style | 20 px / 2 (Inter Regular) | 17 px / 2 | 16 px / 2 |
| Body line height | 28 | 24 | 21 |
| Body max width | `min(560, w − 64)` | `w − 48` | `w − 56` |
| Body lines | ≤ 3 by code, **≤ 2 by copy rule** | ≤ 3 by code, **≤ 2** | 1 |
| Gap body → pill | 14 | 10 | — |
| Pill height | 46 | 44 **(D4)** | — |
| Pill corner radius | 23 (fully rounded) | 22 | — |
| Pill min width | 160 | 160 | — |
| Pill label size / style | 20 px / 0 | 19 px / 0 **(D4)** | — |
| Pill fill / label | `accent` / `accent_fg` **(D5)** | `accent` / `accent_fg` **(D5)** | — |

Deltas, each a one-line change:

- **D1 — circle, not squircle.** `disc/4` gives a 26 px-radius rounded square. Use `disc/2`. A
  circle is the empty-state idiom and it distinguishes this surface from the product's rectangular
  cards at a glance.
- **D2 — delete the double ring.** The current inset second `draw_rrect_bordered` reads as a
  bevel/shadow and adds noise. One 1 px `border` ring on `surface`.
- **D3 — outline glyph in `muted`, not filled `accent`.** Filled Phosphor glyphs mean "live status"
  elsewhere in the product (playing, liked, active chip). Accent is spent on the pill; with no pill,
  the whole state is neutral by design (principle 6).
- **D4 — compact pill 19 px label / 44 px height.** The shipped 18 px Bold label on Graphite fails
  AA (see §8.2). 19 px Bold clears the large-text threshold at 3.45:1.
- **D5 — filled pill.** The shipped pill is `focus`-filled with an accent border and accent label:
  grey with an outline, which reads as a focusable list chip, not a primary action, and the label is
  4.39:1 on `focus`. Filled `accent` + `accent_fg` reads as the single action on the pane.

19 px Bold is the **minimum** pill label size anywhere in an empty state.

### 3.4 Layout algorithm

As shipped (keep it; it is correct):

```
total = disc
      + (title  ? gap + title_sz            : 0)
      + (lines  ? gap + nlines * line_h     : 0)
      + (action ? gap + action_h            : 0)

cx = x + w / 2
cy = y + (h - total) / 2
if (cy < y + 8) cy = y + 8
```

Note the shipped code adds `gap` twice around the title (`gap + title_sz` for entry, then
`title_sz + gap` on exit). That is 28 px between disc and title on FULL, not 14. Keep it — the extra
breathing room above the title is correct — and treat it as the specification: **title occupies two
gaps of vertical space.**

Draw order and anchors, top to bottom:

1. **Icon disc** — `draw_rrect_bordered(r, cx - disc/2, cy, disc, disc, disc/2, 1, surface, border)`.
   Glyph centred at `(cx, cy + disc/2)`, `font_draw_icon(..., size, 0, muted)`.
2. **Title** — one line, always. If `font_measure(title, title_sz, 0) <= w - 48`, use
   `font_draw_center`; otherwise `font_draw_ellipsis(title, x + 24, ty, w - 48, title_sz, 0, text)`.
3. **Body** — `body` is `\n`-split by the component (max 3 lines, 128 chars each) and each line is
   drawn with `font_draw_center(..., body_sz, 2, muted)` advancing `line_h`. Copy authors supply the
   `\n` at a natural phrase boundary and never exceed 2 lines.
4. **Action pill** — `aw = max(160, font_measure(action, label_sz, 0) + (compact ? 48 : 64))`,
   clamped to `w - 32`; `ax = cx - aw/2`. `draw_rrect(r, ax, ty, aw, pill_h, pill_h/2, accent)`,
   then `font_draw_center(action, cx, ty + (pill_h - label_sz)/2, label_sz, 0, accent_fg)`.

**ROW** (`empty_state_render_row`, new — title + body, no disc, no pill, height 56):

```
icon_cx  = x + 28
title_x  = x + 56
title_y  = y + (body ? 4 : (56 - 24) / 2)
body_y   = title_y + 24
```
Icon 26 px outline `muted` centred at `(icon_cx, title_y + 12)`. Title `font_draw_ellipsis` at
19 px / 0 / `text`, one line. Body at 16 px / 2 / `muted`, one line, ellipsised. The row paints no
background — the host card or carousel already owns it. ROW never renders an action; the card's own
`A` handler performs it and the hint bar shows the keycap.

### 3.5 Content rules

- Title: Title Case, no trailing punctuation, no query interpolation (keep strings static so they
  translate and so `font_measure` widths are predictable). Maximum 34 characters.
- Body: sentence case, one sentence, ends with a period. Maximum 90 characters, and no line may
  exceed 56 characters at 20 px / 560 px. **ROW bodies are capped at 42 characters** (the row body
  column is `w − 56`, i.e. ~380 px at 16 px); anything longer ellipsises mid-sentence, which reads
  as a bug.
- Action label: sentence case verb phrase, 2–3 words ("Open Files", "Open Library", "Edit Search",
  "Retry"), maximum 24 characters. Never "OK", never "Learn more", never "Click".
- Keycap tokens: exactly the `shell_draw_hints()` grammar, two spaces between tokens,
  e.g. `"[A] Open Files  [B] Back"`. `A` renders as the accent keycap automatically.
- Never mention implementation ("No results in database", "Index empty"). Speak about the user's
  media: "No music found".
- No exclamation marks. No emoji (the icon carries the affect). No "Sorry".

### 3.6 Loading is not empty

An empty state must never flash during a scan.

- A screen shows its empty state only after a scan **completed and returned zero**.
- While the first scan is in flight, draw the normal chrome and nothing in the list area (a calm
  blank pane is correct for < 250 ms). No spinner is required for v1.
- Directory scans are synchronous today, so in practice: compute the count first, then branch. Never
  branch on "count not yet initialised" (`0` from calloc) before the first scan.

---

## 4. Per-screen empty states

Geometry column: `pane` = `empty_state_pane()` (0,70,1024,636); explicit rects are absolute pixels.
`FULL` / `COMPACT` / `ROW` refer to §3.3 presets. A pane whose height is ≥ 320 and width ≥ 420
renders FULL; anything smaller renders COMPACT; `ROW` is only via `empty_state_render_row()`.

### 4.1 Home

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| H1 | Nothing ever played (Continue card) | `media_session_now_title()[0] == '\0'` — no track or video has ever been selected since boot | ROW, centred in the Continue card: `{548, 163, 416, 56}` | `PH_PLAY` | Nothing playing yet | Play something and it will appear here. | none · `[A] Open Music` |
| H2 | No recent activity (Recent card) | `recent_store_count() == 0` after a completed load (today the fixture is always 100 — see §10) | ROW, inside Recent card: `{538, 448, 436, 56}` | `PH_LIST` | No recent activity | Opened games, media, and books appear here. | none · screen default hint unchanged |
| H3 | Filter matched nothing (All Recent view) | `collect_filtered(g_rec_filter) == 0` | FULL, `{36, 190, 952, 490}` | `PH_LIST` | No recent activity | Nothing in this filter yet. Try another one. | none · `[L1/R1] Filter  [B] Back` |

Notes:

- H1 replaces the `CONTINUE — MUSIC` header block and the `RESUME` chip. Do not draw the header,
  the fake `0:00 / 0:00`, or the progress bar when `now_title[0] == '\0'`.
- H2 replaces the three fake rows *and* the `100 saved` counter and `See all 100 recent` link. When
  the count is 0, the Recent card shows its `RECENT` label and nothing else besides this state.
- **Interaction:** if both H1 and H2 are active, the right column has no focusable item. Clamp
  `g_pane` to 0 and make `ACT_RIGHT` a no-op so the D-pad never lands on a dead pane. `A` on the
  focused Continue card still opens the Music library.

### 4.2 Media — library (`media_browse.c`)

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| M1 | Music library empty | `media_session_tracks(&n)`, `n == 0` — applies to **Albums, Artists, Playlists, Folders** | FULL, `{0, 158, 1024, 548}` | `PH_MUSIC` | No music found | Copy audio files to the Music folder on SD1. | Open Files · `[A] Open Files  [B] Back` |
| M2 | Music folder empty at root | Folders tab, explorer active, `scan_folder()` returns 0 entries at `root` | FULL, `{0, 158, 1024, 548}` | `PH_FOLDER` | This folder is empty | No audio files here. Copy some, then reopen. | none · `[D-Pad] Browse  [B] Back` |
| M3 | Video library empty | `media_video_count() == 0` — applies to **All, Folders** | FULL, `{0, 158, 1024, 548}` | `PH_VIDEO` | No videos found | Copy videos to the Videos folder on SD1. | Open Files · `[A] Open Files  [B] Back` |
| M4 | Nothing to resume | Not finished tab, and no video has `0 < pos_sec < dur_sec` | FULL, `{0, 158, 1024, 548}` | `PH_PLAY` | Nothing to resume | Videos you start watching will be listed here. | none · `[L1/R1] Tab  [B] Back` |

Notes:

- Keep the tab strip and the breadcrumb path line visible above every one of these states; only the
  list region is replaced. The tabs must stay switchable (`L1`/`R1`) so the user can leave an empty
  tab without pressing Back.
- M1 also covers Playlists: with zero tracks the three generated playlists ("Liked Songs",
  "All Tracks", "Shuffle Mix") are not drawn at all. Do not show counts of 0 as rows.
- Empty *nested* folders (not at root) use M2 with `[B] Up` in place of `[B] Back`.
- `Open Files` does `shell_push(ctx, DOMAIN_FILES)` so `B` returns to Media.

### 4.3 Media — players and queue (`media_screen.c`)

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| P1 | Music player, nothing loaded | `ms->count == 0 && ms->title[0] == '\0'` | FULL, `{0, 114, 1024, 592}` (replaces stage + scrubber + deck) | `PH_MUSIC` | Nothing playing | Choose a track from your library to start listening. | Open Library · `[A] Open Library  [B] Back` |
| P2 | Video player, nothing loaded | `!video_player_active() && media_video_title(cur)[0] == '\0'` | FULL, `{0, 114, 1024, 592}` | `PH_VIDEO` | No video loaded | Pick something to watch from your video library. | Open Library · `[A] Open Library  [B] Back` |
| P3 | Queue empty | music: `media_session_tracks(&n)`, `n == 0`; video: `media_video_count() == 0` | FULL, inside queue dialog content area `{162, 178, 700, 420}` | `PH_LIST` | The queue is empty | Pick a track or video and it will queue up here. | none · `[B] Close` |

Notes:

- P1/P2 keep the `SD1 / Music` path line and the breadcrumb. Everything below the path line is
  replaced: no album tile, no transport keys, no scrubber, no chips, no "NEXT" row. A deck of dead
  controls is worse than no deck.
- `Open Library` sets `media_session_set_browse(1)` and stays on the Media screen.
- P3 replaces the list inside the existing 740x500 dialog at `(142,118)`; the dialog stays (so `B`
  closes it) and its title/`0 of 0` counter are replaced by the state. Keep the dialog's 2 px accent
  border.
- `ACT_PLAY_PAUSE` from the shell must be a no-op while P1/P2 are showing (nothing to toggle).

### 4.4 Files (`files_screen.c`)

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| F1 | No storage mounted / unreadable | Roots view, `TAB_LOCAL`, and neither `opendir(sd1_root())` nor `opendir(sd2_root())` succeeds (or `statvfs` fails for both) | FULL, `{0, 138, 1024, 568}` | `PH_HARD_DRIVE` | No storage found | Insert an SD card, then reopen Files. | Retry · `[A] Retry  [B] Home` |
| F2 | Folder is empty | Browse view, entries excluding `..` == 0 | FULL, `{0, 188, 1024, 518}` | `PH_FOLDER` | This folder is empty | Copy files here from a computer, or go back. | none · `[B] Up` |
| F3 | Network shares offline | `TAB_NET` and configured share count ≥ 1 and none reachable | FULL, `{0, 138, 1024, 568}` | `PH_WIFI` | Shares are offline | Check Wi-Fi and that the server is awake, then retry. | Retry · `[A] Retry  [B] Home` |
| F4 | No network shares configured | `TAB_NET` and share count == 0 | FULL, `{0, 138, 1024, 568}` | `PH_WIFI` | No network shares | Add an SMB or FTPS share in Settings. | Open Settings · `[A] Open Settings  [B] Home` |

Notes:

- F1 must also delete the hardcoded `42.4 GB free`, `24.5 / 64.0 GB`, and the fake SD2 row
  ("Nearly full (<10% free)", "0.8 GB free / 32 GB (2%)").
- **Per-drive degraded row** (one drive missing, the other fine — not a pane state): draw the normal
  126 px row with `PH_HARD_DRIVE` in `muted`, the title unchanged, the subtitle `Not inserted`, the
  right-hand size text `—` in `muted`, and **no** capacity bar. Selecting it and pressing `A` does
  nothing except a toast: `SD2 is not inserted`.
- F2 keeps the `Files > SD1 / ...` header strip and the `0 items` counter; only the list is replaced.
  If `..` exists it stays as the first row so the list is never completely empty in a subfolder —
  in that case F2 renders **below** the `..` row, or not at all if the pane is under 150 px.
- F3/F4 keep the Local/Network tab header so `L1`/`R1` still switches back to Local.
- `Retry` re-runs the mount probe and `load_dir()`; if it fails again, show no new toast (the state
  itself is the message).

### 4.5 Search (`search_screen.c`)

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| S1 | Idle, nothing typed | `g_mode == 0 && g_query_len == 0` | ROW, `{48, 166, 928, 56}` — the strip above the keyboard | `PH_SEARCH` | Search your library | Music, videos, books, and games. | none · `[A] Type  [B] Back` |
| S2 | No results | `g_mode == 1 && build_hits(g_res_tab, ...) == 0` | FULL, `{36, 222, 952, 484}` | `PH_SEARCH` | No matches found | Try a shorter or different search. | Edit Search · `[A] Edit Search  [B] Back` |

Notes:

- S1 never replaces the on-screen keyboard — the keyboard *is* the content. S1 occupies the strip
  where the `RECENT:` chips go; when the recent-query list is empty, hide the `RECENT:` label
  entirely and show S1 instead.
- S2 replaces the previous 120 px grey box with the two hardcoded sentences. Keep the four filter
  tabs above it visible and switchable; the state covers only the results area.
- The query itself is not interpolated into S2 (keeps the string static and width-safe); the query
  remains visible in the query bar directly above, so context is never lost.
- `Edit Search` returns to the OSK with the query preserved (`g_mode = 0`, `g_osk_row = 1`). `Y`
  stays a shortcut for the same thing.

### 4.6 Ebook (`ebook_screen.c`)

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| E1 | No books on device | `g_book_cnt == 0` after `ensure_books_loaded()` | FULL, `{0, 118, 1024, 588}` | `PH_BOOK` | No books yet | Copy EPUB or PDF files to Books on SD1. | Open Files · `[A] Open Files  [B] Home` |
| E2 | Nothing in progress (Reading tab) | `g_tab == EB_TAB_READING && tab_book_indices() == 0 && g_book_cnt > 0` | FULL, `{0, 118, 1024, 588}` | `PH_BOOK` | Nothing in progress | Open a book from your shelf to start reading. | none · `[L1/R1] Tab  [B] Home` |
| E3 | No book open (reader guard) | `g_lvl == EB_LVL_READ && (g_book_cnt == 0 \|\| g_open_idx` outside `0..g_book_cnt-1)` | FULL, `empty_state_fullscreen()` over `ebook_bg` | `PH_BOOK` | No book open | Choose a book from your shelf to start reading. | Open Shelf · `[A] Open Shelf  [B] Back` |

Notes:

- E1/E2 suppress the right-hand 364 px cover/preview card entirely. A preview of nothing is noise.
- As built 2026-12-23: E1/E2 copy is unchanged; their hint rows put the action first
  (`[A] Shelf  [L1/R1] Tab  [B] Home`). Inside the reader menu, an empty bookmarks list and a search
  without matches are a centred line in the list panel, not this component: `no bookmarks yet` /
  `bookmark a page from this menu, or with x while reading`, and `no matches in this book`
  (`ebook_menu_list.c`). Photos' empty states are unchanged.
- E3 is defensive: it should be unreachable once `on_enter` validates `g_open_idx`, but it guards
  against a book being deleted while open. It is the only state that draws over `ebook_bg`; use the
  theme's `text`/`muted` (contrast holds on all three themes, see §8), not `ebook_text`.
- Catalogs tab (not a listed requirement, same component): if OPDS is unreachable, show
  `PH_WIFI` / `Catalogs are offline` / `Connect to Wi-Fi to browse public-domain libraries.` /
  `Retry · [A] Retry  [B] Home`. Do not ship the three hardcoded catalogs with fake item counts.

### 4.7 Games (`games_wall.c`)

| # | State | Trigger (exact) | Icon | Title | Body | Hint |
|---|---|---|---|---|---|---|
| G1 | No games at all | no system has a game | none (text beside the PortMaster tile; Modern: above its panel) | no games yet | copy games to sd1/roms, one folder for each system: roms/gba, roms/snes, roms/psx. then press y and pick rescan rom folders. | that of the PortMaster tile |
| G2 | Nothing played | recents tab, no library game in recent activity | `PH_GAMEPAD` | nothing played yet | games you play show up here, newest first. | `[Y] Options  [B] Back` |
| G3 | No favorites | favorites tab, none marked | heart tile | no favorites yet | press x on a game to keep it here. | `[Y] Options  [B] Back` |

Systems without games have no tab, so there is no empty system. A does nothing on G2 and G3.

### 4.8 Settings — OTA updater unavailable

| # | State | Trigger (exact) | Renders | Icon | Title | Body | Action · hint |
|---|---|---|---|---|---|---|---|
| T1 | Updater missing | `ota_bin() == NULL` (`pocket-update` not installed) | **Not a pane.** Degraded row: value column reads `Not available` in `muted`; when the row is focused, one 19 px line under the row title reads the body | `PH_FILE` | Update unavailable | The updater is not installed on this build. | none · row-level `A` still toasts |

Decision: this does **not** deserve a full empty state. The Settings list is dense and navigable;
blanking a pane for one missing optional binary would be louder than the problem. Keep the existing
toast `OTA updater not installed` and add the degraded value plus the inline explanatory line. If a
future build ships without OTA entirely, hide the item instead.

The same rule applies to Boot Slot (A/B) — degraded value, no empty state.

### 4.9 Global top-bar Now Playing pill

Covered in detail in §5.

---

## 5. Now Playing pill — idle detail

Current geometry in `shell.c::render_topbar()`:

```
pill      x=376, y=14, w=326, h=42, radius 10, fill surface
equaliser x=390..408 (three 4 px bars, y=22..42)
keycap    x=418, y=22, w=46, h=26, radius 6, fill bg, label "SEL" (14 px Bold, muted)
title     x=474, y=22, w=216, 19 px Regular
```

Three states. Only the visuals change; geometry is fixed, so the top bar never reflows.

| State | Condition | Equaliser slot (390..408) | Title text | Title colour |
|---|---|---|---|---|
| Idle / never loaded | `media_session_now_title()[0] == '\0'` | single `PH_MUSIC` glyph, 16 px, centred at (399, 35), `muted` | `Nothing playing` | `muted` |
| Paused | title non-empty, `media_session_now_playing() == 0` | three static 4x5 bars, radius 2, fill **`muted`** (they currently use `accent` regardless — change this) | track or video title | `text` |
| Playing | title non-empty, `media_session_now_playing() != 0` | three animated bars, fill `accent` (unchanged) | track or video title | `text` |

Additional rules:

- **Idle pill outline.** In the idle state only, draw the pill with `draw_rrect_bordered(..., 1,
  surface, border)` instead of a flat `draw_rrect`. On Paper Light the surface fill (233,231,224) is
  only 1.12:1 against the `bg` (244,243,239), so without the ring the idle pill disappears. Active
  and paused states keep the flat fill.
- **Idle is short.** The idle label is exactly `Nothing playing` (15 characters, ~104 px at 19 px).
  Never `No media selected`, never `—`, never a blank pill. An empty pill reads as a rendering bug.
- **Never interpolate.** Idle never shows `0:00 / 0:00`, the artist name, or the word `Paused`.
- **`SEL` chip stays.** It is a control affordance (opens the player), not decoration, and it must
  remain identical in all three states so muscle memory holds.
- **Paused ≠ idle.** A paused track must look paused (muted static bars + its title), never idle.
  A stopped song **is** idle: stop unloads it (`docs/ux/01-media-apps.md` §2.2.2, 2026-12-23).
- **Video wins.** When a video is loaded (`media_session_video_active()`), the pill shows the video
  title; `media_session_now_title()` already resolves this. No extra branching in the shell.
- **Fullscreen.** The top bar is not drawn in fullscreen (`shell_render`), so no idle handling is
  needed there.
- **SEL with nothing loaded** navigates to the Media player, which then shows P1/P2. That is the
  consistent outcome — the pill never lies about having content.

Text clipping: `font_draw_ellipsis(..., 216, 19, 2, ...)` stays; long titles ellipsise, they never
wrap or shrink.

---

## 6. Copy deck

Paste verbatim. US English (repo uses "Music", "Videos", "Ebook", "Favorite"). Headings Title Case,
bodies sentence case with a final period.

### Home
```
Nothing playing yet
Play something and it will appear here.
Open Music

No recent activity
Opened games, media, and books appear here.

No recent activity
Nothing in this filter yet. Try another one.
```

### Media — library
```
No music found
Copy audio files to the Music folder on SD1.
Open Files

This folder is empty
No audio files here. Copy some, then reopen.

No videos found
Copy videos to the Videos folder on SD1.
Open Files

Nothing to resume
Videos you start watching will be listed here.
```

### Media — players and queue
```
Nothing playing
Choose a track from your library to start listening.
Open Library

No video loaded
Pick something to watch from your video library.
Open Library

The queue is empty
Pick a track or video and it will queue up here.
```

### Files
```
No storage found
Insert an SD card, then reopen Files.
Retry

This folder is empty
Copy files here from a computer, or go back.

Shares are offline
Check Wi-Fi and that the server is awake, then retry.
Retry

No network shares
Add an SMB or FTPS share in Settings.
Open Settings

Not inserted
SD2 is not inserted
```

### Search
```
Search your library
Music, videos, books, and games.

No matches found
Try a shorter or different search.
Edit Search
```

### Ebook
```
No books yet
Copy EPUB or PDF files to Books on SD1.
Open Files

Nothing in progress
Open a book from your shelf to start reading.

No book open
Choose a book from your shelf to start reading.
Open Shelf

Catalogs are offline
Connect to Wi-Fi to browse public-domain libraries.
```

### Games
```
no games yet
copy games to sd1/roms, one folder for each system: roms/gba, roms/snes, roms/psx. then press y and pick rescan rom folders.

nothing played yet
games you play show up here, newest first.

no favorites yet
press x on a game to keep it here.
```

### Settings — OTA
```
Update unavailable
The updater is not installed on this build.
Not available
```

### Global pill
```
Nothing playing
```

### Hint strings (exact `shell_draw_hints` tokens)
```
[A] Open Music
[L1/R1] Filter  [B] Back
[A] Open Files  [B] Back
[D-Pad] Browse  [B] Back
[L1/R1] Tab  [B] Back
[A] Open Library  [B] Back
[B] Close
[B] Up
[A] Retry  [B] Home
[A] Open Settings  [B] Home
[A] Type  [B] Back
[A] Edit Search  [B] Back
[L1/R1] Tab  [B] Home
[A] Open Shelf  [B] Back
[A] Open Files  [B] Home
[</>] System  [B] Home
```

Do **not** introduce: "Oops", "Sorry", "Uh oh", "Nothing here!", "No data", "Empty", "Error",
"Learn more", "OK", "Click", "Tap", "Swipe", or any exclamation mark anywhere in an empty state.

---

## 7. Motion and interaction

**Static for v1.** No fades, no pulses, no breathing icons, no skeleton shimmer, no auto-dismiss.
An empty state is a steady surface; movement on a handheld screen at arm's length reads as activity
and implies something is loading.

- No animation on appearance. The state is painted in the same frame the count becomes zero.
- No focus ring on the pill in v1: the pill is the only accent and the only `A` target, so a ring
  would add nothing. `A` anywhere in the pane activates it.
- No press animation. The screen transition (or the OSK sheet) is the feedback.
- Re-entering a screen re-renders; there is no "already seen" state to reset.
- Icons are never filled (`filled = 0`). Filled Phosphor glyphs are used by the product for live
  status (playing, liked, active chip); an empty state is not a status.

Deferred (do not build now, listed so it is not reinvented ad hoc): a 140 ms `ease-out` opacity
0→100 % fade on the icon disc only, on first appearance per pane entry. If added, it must be
skipped when the user has reduced motion enabled and must never animate the text.

Loading indicator: none. See §3.6.

---

## 8. Accessibility

### 8.1 Minimum sizes

| Element | Minimum | Spec |
|---|---|---|
| Title | 19 px | 30 px FULL / 23 px COMPACT / 19 px ROW |
| Body | 16 px | 20 px FULL / 17 px COMPACT / 16 px ROW |
| Action label | 19 px Bold | 20 px FULL / 19 px COMPACT |
| Icon glyph | 26 px | 46 px FULL / 32 px COMPACT / 26 px ROW |

Nothing inside an empty state is smaller than 16 px. No text is drawn with `font_draw` at a size
below 16 in this component.

### 8.2 Contrast (measured)

Computed with sRGB relative luminance. Body text is normal-size (16–20 px), so it needs ≥ 4.5:1.
Pill labels are ≥ 19 px **Bold**, which qualifies as large text (≥ 14 pt bold), so ≥ 3:1.

| Pair | Ratio | Verdict |
|---|---|---|
| Graphite `text` on `bg` (242,243,245 / 18,19,22) | 16.8:1 | pass |
| Graphite `muted` on `bg` (139,144,156 / 18,19,22) | 5.8:1 | pass |
| Graphite `muted` on `surface` (139,144,156 / 27,29,34) | 5.2:1 | pass |
| Pure Black `muted` on `bg` (134,134,143 / 0,0,0) | 5.8:1 | pass |
| Pure Black `muted` on `surface` (134,134,143 / 18,18,20) | 5.2:1 | pass |
| Paper Light `text` on `bg` (21,22,25 / 244,243,239) | 16.4:1 | pass |
| Paper Light `muted` on `bg` (104,107,115 / 244,243,239) | 4.9:1 | pass |
| Paper Light `muted` on `surface` (104,107,115 / 233,231,224) | **4.36:1** | **fails AA by 0.14** |
| `accent_fg` on Graphite accent (255,255,255 / 232,93,74) | 3.45:1 | pass only at ≥ 19 px Bold |
| `accent_fg` on Paper Light accent (255,255,255 / 217,78,59) | 4.12:1 | pass |
| `accent_fg` on Pure Black accent (255,255,255 / 59,130,246) | 3.68:1 | pass only at ≥ 19 px Bold |

Two consequences, both normative:

1. **Paper Light fix.** Raise Paper Light `muted` from `{104,107,115}` to `{96,99,107}` in
   `core/theme.h`. That measures 4.86:1 on `surface` and 5.4:1 on `bg`, clearing AA everywhere.
   Until that lands, empty states that sit on a `surface` card under Paper Light (H1, H2, P3) are the
   only sub-4.5:1 text in the product. This is a one-line theme change, not a layout change.
2. **Pill label floor.** Never render a pill label below 19 px Bold, and never use `text` on
   `accent`: Graphite `text` on `accent` measures 3.3:1 and reads muddy next to a clean white label.
   Only `accent_fg` on `accent`.

### 8.3 Legibility and line length

- Body lines ≤ 56 characters (560 px at 20 px ≈ 56 avg glyphs). Never justify, never hyphenate.
- Body block ≤ 2 lines, ≤ 90 characters total. A third line is a copy bug, not a layout problem.
- Title ≤ 34 characters, single line, ellipsised at `w − 48` px.
- Line height is 1.4x the body size (28/20, 24/17, 21/16). Never tighter.
- No text over the icon, no text over the pill, no background patterns behind text.
- Icon + title + body together carry the meaning; colour alone never distinguishes states (idle vs
  paused differs by glyph + text, not just tint).
- All strings are static (no interpolated items), so they cannot overflow after a localization
  change or a long filename. Filenames and queries appear elsewhere in the chrome, not here.

### 8.4 Interaction targets

- The pill is the only hit target: 46 px tall (FULL) / 44 px (COMPACT), ≥ 160 px wide. At or above
  the comfortable minimum for a controller focus ring.
- `A` activates the pill from anywhere in the pane; the user never has to move focus onto it.
- `B` always reaches the parent screen via the normal `shell_back()` stack, independent of the
  empty state. No empty state may trap the user or intercept `B`.

---

## 9. Engineering notes

- **Render order.** Call the empty state after the screen has drawn its own chrome (tabs, path,
  header strip) and instead of the list. It must not paint over the top bar, the hint bar, a toast,
  or the quick sheet.
- **Signature.** The shipped `empty_state_render()` takes `(r, f, th, x, y, w, h, es)` rather than
  `app_ctx_t`. Keep it: it keeps the component free of shell dependencies and is trivial to call
  (`empty_state_render(r, app_font(ctx), app_theme(ctx), ...)`). The consequence is that the
  component cannot draw keycaps, which is exactly why `hint` is metadata for `hint_text()` (§3.2).
- **Clip region.** Do not set an SDL clip rect; the rects above already sit inside their panes. If a
  caller passes a pane that overlaps the bars, the component still respects `x/y/w/h` only.
- **No allocations.** The shipped `split_lines()` already wraps into a fixed
  `char lines[3][128]` on the stack. Keep it.
- **Theme changes.** Pass `app_theme(ctx)` per call, as the shipped callers do; nothing is cached, so
  cycling the theme via the quick sheet updates an empty state instantly.
- **Build hygiene.** `empty_state.c` must be in `SRCS` in `frontend/Makefile` (explicit list).
  `./scripts/check-architecture.sh` enforces the 400-line cap, the `-Werror` build, and that
  `docs/INDEX.md` links resolve — add this file to `docs/INDEX.md` under the UI section.
- **Do not** put state in the component (no "last drawn", no animation clock).

---

## 10. Demo data that must be removed

Every one of these currently renders invented content. Replace with the state in the right column;
do not gate behind a debug flag, do not keep as a "fallback".

| File | Fake content | Replace with |
|---|---|---|
| `domains/home/home_screen.c` | `init_recent()` fills 100 items ("Midnight City Drive", "Akira (1988)", "Dune", …), `when` strings, `100 saved`, `See all 100 recent` | H2 (count 0) / real recent store |
| `domains/home/home_screen.c` | `subs[]`: "5 Consoles - Resume Chrono Trigger", "Internal & SD Card - 42.4 GB free", "Unified Media App - Akira (34:12)", "Dune - Page 118 (42%)" | derived counts: `"%d Consoles"`, `"%s free"` from `statvfs`, music status, media counts; hide the subtitle when its count is 0 |
| `domains/home/home_screen.c` | Continue card header `CONTINUE — MUSIC`, `RESUME` chip, `40%` fallback progress (`pct = 40`) | H1 |
| `domains/media/media_screen.c` | `pct fallback 40`, `"NEXT"` row reading `ms->title` when `cnt == 0` | P1 / P2 |
| `domains/media/media_browse.c` | `"No tracks found"` / `"No videos found"` bare strings; `0 of 0` | M1–M4 |
| `domains/files/files_screen.c` | `42.4 GB free`, `24.5 / 64.0 GB`, SD2 "Nearly full (<10% free)", `0.8 GB free / 32 GB (2%)`, three hardcoded NAS shares, `"This folder is empty"` bare string | F1–F4, degraded row |
| `domains/search/search_screen.c` | `builtin[]` (14 fake videos/books/games), default recents `{"dune","chrono","midnight","akira"}`, `"No matching items found."` box | S1 / S2, empty recent list |
| `domains/ebook/ebook_screen.c` | 6 fallback books ("Pocket Field Guide", "Dune", …), `"No books in this view yet"`, 3 hardcoded OPDS catalogs | E1–E3, Catalogs offline state |
| `domains/games/game_overlay_screen.c` | `CONSOLES[]` with 5 systems, 40 games, `rom_count` 42/36/24/18/48, synopses, playtimes | G1 / G2, real ROM scan |
| `domains/settings/settings_screen.c` | none (OTA already degrades to a toast) | T1 degraded row |
| `shell/shell.c` | idle pill showing `""` / stale title; accent bars while paused | §5 |

---

## 11. Acceptance checklist

- [ ] `empty_state.c` builds clean under `-O2 -Wall -Wextra -Werror -std=c11`, ≤ 400 lines, in `SRCS`.
- [ ] Deltas D1–D5 from §3.3 applied (circle disc, single ring, outline muted glyph, 19 px compact
      pill label, filled accent pill); inline `hint` drawing removed; `empty_state_render_row()` added.
- [ ] All 22 states in §4 render on Graphite, Paper Light, and Pure Black without overflow.
- [ ] No empty state appears before its first scan completes (§3.6).
- [ ] Every listed fake string is gone from the tree (grep for "42.4", "Akira", "Midnight City",
      "Dune - Page 118", "100 saved", "See all 100", "No matching items found").
- [ ] `A` on every pill performs the stated action; `B` always escapes.
- [ ] Hint bar tokens match §6 exactly, rendered through `shell_draw_hints()`.
- [ ] Pill label ≥ 19 px Bold; idle pill has its 1 px ring; paused bars are `muted`.
- [ ] Title ≤ 34 chars, body ≤ 90 chars and ≤ 2 lines for every string in §6.
- [ ] `docs/INDEX.md` links to this file and `./scripts/check-architecture.sh` passes.
