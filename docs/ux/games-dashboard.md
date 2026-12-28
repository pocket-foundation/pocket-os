# Games dashboard: Play Time

**Status:** approved and built 2026-12-26 (`games_dash.c` lists and buttons, `games_dash_draw.c`, `games_dash_sheet.c`; the shelf picture comes from `scripts/gen-playtime-icon.py`). **Mock:** [`docs/games-dashboard-mock.html`](../games-dashboard-mock.html) (opens by double click, no server; every screen at 1024 × 768, both interfaces, dark only: Console as it is, Modern in Onyx; the first frame is walkable by keyboard).
**Belongs to:** `docs/ux/02-content-and-utility-apps.md` §1.1 (games), `docs/backlog.md` §1 item 2 (mark as finished).

One sentence: Play Time shows one number first (how long you played in the last 7 days, with the seven days under it), then your games, and nothing else.

Minimal by rule: one large number, one small chart, one list. Four text sizes per interface. Colour appears in exactly two places with a meaning: the green tick (finished) and the yellow incognito chip. No patterns, no stickers, no card inside a card, no bars inside rows.

## 1. Name, way in

- **Name:** `Play Time` (tile and rail label), breadcrumb `games / play time`. It is the word the details panel and `about this game` already use.
- **Console UI:** a tile on the games shelf, second: `Favorites`, `Play Time`, then the systems. Same tile as the others (`games_sysgrid.c`: 225 × 264, picture 164, name on the focus pill). Picture: `system-icons/playtime.png` (white rounded tile, three rising bars, the last one yellow; to be drawn in the set's style, the mock has a stand-in). Without the file: a new `GICON_TIME` vector glyph (three bars) in `games_icons.c`, like the heart of favorites. No sticker, no count. Always shown, also with nothing played. `X` on this tile keeps its shelf meaning (resume).
- **Modern UI:** the third entry of the systems rail (`games_rail.c`), no count. While the rail has the focus the pane already shows the dashboard, unfocused, like any system. `A` or `Right` enters it.
- **Tab id:** `WALL_TAB_TIME (-4)` next to `WALL_TAB_REC` / `WALL_TAB_FAV`. In Console it is not in the wall's system chips (`L1` / `R1` on a wall skip it); in Modern `L1` / `R1` on the rail pass through it as through any entry.
- **Other doors:** none for the dashboard. One game's record is reachable from every wall: it is the first part of `about this game` (§4).

## 2. Data used

From `games_time.h` and its coming extension: per game `secs`, `plays`, `first`, `last`, seconds per local day, `finished` (date, 0 = no date) ; over all games: seconds per local day, total. The dashboard needs one more fact: **the first local day that has a record** (`day0`). Days before `day0` are "not counted" and are never drawn as zero.

`span` = days from `day0` to today, both counted, capped at 7. Worked out when the screen opens, not later.

| Case | Label | Large number | Rows under the chart |
| :--- | :--- | :--- | :--- |
| clock set, `span` = 7 | `last 7 days` | sum of the 7 days | `today`, `total` |
| `span` 2 to 6 | `last 3 days` (the number) | sum of those days | `today`, `total` |
| `span` = 1 | `today` | today | `total` |
| no day recorded yet | `total` | total | none; line `your days are counted from today` in place of the chart |
| clock not set | `total` | total | none; line `set the date to see your days` |

Times use `games_time_text()` (`3 h 20 min`, `20 min`); zero is `0 min`. Dates use `games_day_text()`.

## 3. The dashboard

Three lists of the same games, switched with `L1` / `R1` (wraps): `most played` (by time), `last played` (newest first, games without a date last), `finished <n>` (by finished date, newest first; the count is omitted at 0). A game is listed once it has one minute. The summary never changes with the list. The focus is always in the list: nothing else can take it.

**Fourth list, `Achievements` (user, 2026-12-28; `games_dash_achv.c`):** everything unlocked, of all games together, newest first (no day known: last). Row: the achievement's picture, its name, the game under it, the day at the right. `A` opens the list of that game with the cursor on it, `B` comes back; no `Y`. It comes from what the card keeps of each game started with the account (`achv_data.h`), so it works without Wi-Fi; an unlock earned elsewhere shows once its game was started here. Without an account it says where to sign in. No points total, no percent.

Row content, all lists: cover, title, one muted line, one value at the right.

| List | Muted line | Value |
| :--- | :--- | :--- |
| most played | system | play time |
| last played | `<time> · <system>` | last played (`today`, `25 dec`) |
| finished | `<time> · <system>` | finished date (empty when it has none) |

Console writes the system's full name, Modern its short tag (`gba`). A finished game has the tick on its cover in every list.

### 3.1 Console UI (`games / play time`, own screen pushed from the shelf)

Content box y 76 to 696. All text sizes through `ui_px()`.

- **List chips**, y 92, h 48: `L1` keycap (44 px disc) at x 32, chips from x 86 (20 px, padding 20, radius 24, gap 4), `R1` keycap after the last. Same drawing as the wall's system chips (`games_wall_big.c`), but the current chip is plain `surface_2` with `text` bold; the others `muted`, no fill, no dot. Incognito on: chip `incognito · not counting` at the right end (x 742, y 97, 250 × 38, radius 12, `play` fill, `play_fg`, 20 px bold, not tilted).
- **Summary panel**, x 32, y 158, 352 × 524, radius 28, `surface` (the neutral glass, no family colour, no pattern). Padding 24.
  - Label: 20 px medium `muted`, y + 22.
  - Number: 44 px bold `text`, tabular (`font_draw_tnum`), y + 50.
  - Chart: from y + 116 to 16 px above the rows, at most 260 high. Seven columns 34 wide, gap 11 (304 px), today at the right. Bar radius 10, height proportional to the longest day, at least 8. Today `text`; other days `muted` blended at 62 % over the panel (the panel); a counted day with 0: an 8 px stub in `control`; a day not counted: an 8 px disc in `control` on the baseline. Under each column its day, two letters (`su mo tu we th fr sa`), 20 px, `muted`, today `text` bold. No values on bars, no axis, no grid.
  - Rows, standing on the bottom edge (pitch 44, 20 px from the bottom): label 20 px `muted` left, value 24 px semibold `text` right, tabular.
- **Game rows**, x 408, w 584, from y 158: `kb_row`, height 96, pitch 104, radius 26; five in view at standard text (`ui_rows_fit`). Cover 72 × 72 at x + 12, radius 14, through `games_cell_draw` (whole on its mat; no art: the system's pixel badge), not scaled by text size. Title 28 px semibold, `font_draw_ellipsis`; muted line 20 px; value 24 px bold tabular, right edge at x + w − 24, capped at 28 px with large text. Tick: 26 px, on the cover's bottom-right corner, 4 px outside it.
- Focus: `kb_focus_slide_dy` plate; text `kb_row_fg` / `kb_row_muted`. `ui_scroll_follow`; scroll glides (`MO_SCROLL`); held D-pad jumps (`gui_slide_hold`).
- **Large text:** rows grow (96 → 110 / 125, so 4 in view), the number goes to 51 / 57 px, the chart takes what is left (never under 120 high; below that the two rows move to one line).

### 3.2 Modern UI (in the pane of the games screen, `games_wall_mod.c`)

- **Tabs** in the header's place: `kb_tabs` at x 284, y 80 (44 high, 20 px, active inverse). Incognito chip at the right (x 796, y 86, 204 × 32, 16 px bold).
- **Summary strip**, x 284, y 136, 716 × 172, radius 14, `surface`. Left: label 16 px `muted` (y + 22), number 30 px bold (y + 48), then on one line at y + 122 `today <value>` and `total <value>` (label 16 px `muted`, value 18 px semibold). Right: the chart, 298 wide, columns 34, gap 10, bars up to 104 high, day letters 16 px; today `text`, other days `control`, stub and disc `track`.
- **Rows**, x 284, w 716, from y 320: height 56, pitch 58, six in view and the seventh peeks (clip at y 698). Cover 40 × 40 radius 8; title 20 px; muted text 16 px right-aligned ending at x + w − 170; value 20 px bold tabular, right edge x + w − 20. Tick 18 px.
- Focus zones as on every Modern games screen: rail ↔ pane. Rail focus: plate on `Play Time`, pane without focus. Pane focus: `kb_selected_row` on the rail entry.

### 3.3 Buttons

| Button | Dashboard list | Hint |
| :--- | :--- | :--- |
| `Up` / `Down` | previous / next game; stops at the ends | |
| `Left` / `Right` | Console: a page up / down (`games_rows_page`). Modern: `Left` goes to the rail, `Right` a page down | |
| `L1` / `R1` | previous / next list, wraps; the cursor goes to the first row | Modern: `L1 R1 list` (Console shows the keycaps on the chips) |
| `A` | the game's details (§4) | `details` |
| `Y` | options (§5) | `options` |
| `X`, `L2`, `R2` | nothing | |
| `B` | Console: back to the shelf, cursor on `Play Time`. Modern: back to the rail | `back` |
| `MENU` | Control Center | |

Hint bar, through `shell_draw_hints()`: Console `[A] details  [Y] options  [B] back`, meta `2 / 12`. Modern pane `[A] details  [Y] options  [L1 R1] list  [B] back`, meta `2 / 12`; Modern rail on Play Time `[A] open  [Y] options  [B] home`. An empty list: only `[B] back` (Modern: also `[L1 R1] list`).

The screen remembers its list and row while Games stays open (B and back in, a game played and quit). After a game the lists are sorted again and the cursor follows the same game.

## 4. One game's record: the first part of `about this game`

The present sheet (`games_about.c`) is kept and extended, not replaced: one sheet, one name, opened by `A` on the dashboard and by `Y` › `about this game` on any wall. The play rows that are in its table today move to the top.

- Panel as today (`kb_panel`; Console x 56, y 112, w 912, radius 34; Modern x 112, y 100, w 800, radius 22), 2 px `control` edge, veil.
- **Head** (padding 32 / 28): cover 168 (Modern 132) at the left, whole on its mat, tick 38 (30) on its corner when finished. Right of it: title 32 px bold (26), up to two lines; at the cover's lower half the label `play time` 20 px `muted` (16) and the time 44 px bold (30). Under a minute: `under a minute`. Never played: label `play time`, value `not played yet`.
- **Rows**, same label / value table as today (pitch 40 / 34), in this order, each only when known: `finished` (date, or `yes` without a date) · `played` (`once`, `14 times`) · `last 7 days` (only with a clock and at least one counted day; uses the same span label as §2) · `last played` · `first played` (only with 2 plays or more) · `system` · `made by` · `genre` · `released` · `players` · `save states` · `discs` · `files` · `file` · `folder` · `size` · `emulator`.
- No chart in the sheet: one number per line is enough for one game.
- Buttons: `A` starts the game exactly as on a wall (hint `continue` / `play` / `why`), `Up` / `Down` scroll the rows as today, `B` closes. Hints `[A] play  [B] close`.
- A game that is gone from the card: mat with the system badge, label `not on the card any more` over its time, rows `finished`, `played`, `last played`, `first played`, `system`; no `A`. Hint `[B] close`.

## 5. Finished

- **Mark:** a 24-unit disc in `esc` with a `kb_check` in `esc_fg` (new `games_mark_done()` beside `games_mark_heart()` in `games_cell.c`). On a wall cover: bottom right, 8 px in from the corner, 32 px (Modern 24); the continue disc stays bottom left, the heart top right. In the Console details panel one fact row `finished` / `26 dec` above `play time`; in Modern's strip the facts line reads `finished 26 dec · 14 h 10 min played`.
- **From `Y` on the dashboard:** a one-column sheet `this game` with the title under it (rows as in `games_opts.c`): `mark as finished` (sub-line `14 h 10 min played`) or, on a finished game, `mark as not finished` (sub-line `finished 21 dec`); `add to favorites` / `remove from favorites`; only while the clock is not set: `set the date and time` (sub-line `your days need the date`, opens Settings › date & time). A game that is gone has one row: `forget this game` (sub-line `removes its play time`; second press confirms with `kb_armed_row`, `press a again`). Hints `[A] select  [B] close`.
- **From `Y` on a wall:** the same first row, second in the `this game` column after the favorites row. As the backlog says, `get details again` moves into `fix art or name`, so the column keeps four rows.
- **From the in-game menu:** `menu` › `game options`, a row `mark as finished` above `reset the game`. Marked, the row reads `finished` with the date and the tick at the right. Hints `[A] mark as finished  [B] back` / `[A] not finished  [B] back`.
- **What happens:** no question, because it is undone the same way. The sheet closes, the tick appears, toast `finished! 14 h 10 min` (`finished!` without a time). Undo: toast `marked as not finished`. On the `finished` list an unmarked game keeps its row, without its tick, until the list is left (like favorites), so one more press brings it back.
- Works in incognito and with the clock not set (then the mark has no date).

## 6. States

| State | What is shown |
| :--- | :--- |
| nothing played | no chips, no panel: `no play time yet` / `play any game. its time is counted here by itself.` centred (32 / 24 px; Modern 24 / 18). Hint `[B] back` |
| a total, no days | §2 row 4. The lists work as usual |
| one day, a few days | §2; days before `day0` are discs |
| clock not set | §2 row 5. `last played` and `finished` show no dates; games without a date sort last, by time. The `Y` sheet offers `set the date and time` |
| incognito | everything as usual plus the yellow chip. Nothing is counted while it is on |
| one game | one row; `1 / 1` |
| hundreds of games | the list scrolls; meta `87 / 312`; `Left` / `Right` page. Totals of 100 h and more drop the minutes |
| long, Japanese titles | one line, `font_draw_ellipsis` (the CJK fallback font is already there); the value is never cut, the title gives way; two lines in the sheet |
| no cover | the system's pixel badge on the mat (`gcell_t.name_px = 0`) |
| gone from the card | title from the file name in `muted`, line `not on the card`, time kept and counted in the totals. `A` opens the reduced record, `Y` offers `forget this game` |
| nothing finished | in the list's place: `nothing finished yet` / `press y on a game, then mark as finished.` |
| under a sheet | `kb_focus_suppress(1)` around the dashboard |

**Clear history** (Settings › lock & privacy): forgets time, plays, days, first and last played, so Play Time is empty again. It keeps favorites and finished marks: those are things the user said, not things the handheld watched. The dialog's body gains: `finished games and favorites stay.` `forget this game` removes one record and its finished mark.

## 7. Sound and motion (only what exists)

- `SFX_NAVIGATE` on a move and on `L1` / `R1`; `SFX_CONFIRM` on `A`; `SFX_BACK` on `B`; the finished toast plays `SFX_NOTIFY`. Nothing at a list end.
- Console: staggered entry on open (`fun_enter_start`, from a still: the frame is static), sliding plate, `MO_SCROLL`, sheet rise (`kb_sheet_dy`), confirm pop on `A`. A list change redraws at once (`MO_TAB` fade, no slide). The bars do not grow and the tick does not bounce.
- Modern: as its other lists. `motion` reduced / off: every tween jumps.

## 8. Drawing cost

- **On open, once:** one pass over the play-time table (sum of 7 days, total, `day0`), three index arrays sorted with `qsort` (n = games played). No file is read: the table is in memory (`games_time_load()`), finished marks likewise. Recomputed when `games_time_rev()` changes or the screen is entered again; never on a timer, so a day change while the screen is open shows on the next entry.
- **Per frame while something moves:** panel = 1 rounded rect, 7 bars, at most 12 short texts (Console: bake it with `fun_baked()` keyed by `games_time_rev()` and theme, then 1 copy); rows = 5 (Modern 7) × 1 rounded rect, 1 cover copy, 3 texts, at most 1 tick. All text from the glyph cache.
- **Covers:** the wall's 32-entry cache and worker; a cover not decoded yet shows the bare mat; decoding starts when `games_rest()` says the focus stands still.
- **At rest:** no redraw, no timer, no card access.
- New code: about one file for the model (`games_dash.c`: sums, sorting, words) and one for the drawing (`games_dash_draw.c`), both under 400 lines; `games_about.c` gets the head. Add them to `SRCS`.

## 9. Words to settle with the web version

- `last 7 days` instead of "this week": the number is a rolling seven days, not Monday to Sunday, and the same pattern gives `last 3 days` while the count is young.
- Order: **last 7 days (with the days), today, total**, instead of today, this week, total. The seven days are the picture, so their sum leads; on the first day `today` leads by itself.
- `total`, `today`, `most played`, `last played`, `finished`, `mark as finished`, `mark as not finished`, `finished! <time>`, `not on the card`, `no play time yet`.
- The name `Play Time` for the page.

## 10. Checked, and not

Checked in headless Chrome at 1024 × 768: all 25 states in Console and in Modern (Onyx), the keyboard walk in both, the frames shrunk to 302 px (80 mm at arm's length). Contrast: text on every surface ≥ 9 : 1, muted text ≥ 4.9 : 1 (Console over a white wallpaper, calculated: 6.3 : 1), chart bars ≥ 3.3 : 1, the tick's check on its disc 5.7 : 1.
Not checked: on the handheld; in the real renderer (the mock's text widths are the browser's); Frost and Smoke (the design is dark only by user decision, 2026-12-26; every colour here is a theme token, so the other themes still draw); Console over the lightest wallpapers with real pixels; frame times.

## 11. Open choices (at most three)

1. **The name.** `Play Time` (recommended: it is what the number is, and the word already used in the details) or `Stats` (the user's own word, shorter, but promises more than three numbers).
2. **What `A` does on a game in Play Time.** Opens its details, where `A` again plays (recommended: the page is for looking; two presses to play) or plays at once, with the details in `Y`.
3. **Suggestion outside this screen:** make the current chip on the system walls plain like here (no green fill, no dot), so both chip rows match. Recommended, but it changes an approved screen, so only with a yes.
