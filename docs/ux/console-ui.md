# Console UI and Modern UI

**Status:** live (Dec 2026). **Visual source:** Console UI = [`docs/pocketos-v5-fun-mock.html`](../pocketos-v5-fun-mock.html) ("fun edition", section 00 lists the deltas) over the base [`docs/pocketos-v4-large-mock.html`](../pocketos-v4-large-mock.html) ("Roomy"); Modern UI = [`docs/pocketos-v3-te-mock.html`](../pocketos-v3-te-mock.html) ("Keybed", unchanged).
**Code:** `frontend/src/core/ui.h` (mode + metrics), `core/kb.h` (kit, interface-aware), `core/motion.h` (transitions), `core/fun.h` (the v5 layer), `shell/shell_chrome.c` (bands), `domains/settings/settings_setup*.c` (first-boot picker).

**A new look is being tried (2026-12-31):** Settings › Look › Interface: Classic UI (this document) or Console UI (`ui_dots()`, Home and Settings only so far; rules in [`docs/console-ui-mock.html`](../console-ui-mock.html)).

PocketOS has two interfaces over the same screens:

| | Console UI (default) | Modern UI |
| :--- | :--- | :--- |
| Feel | big type, big targets, 4–5 choices per screen | denser, 6–8 choices per screen |
| Primary / secondary / meta text | 28 / 24 / 20 px (floor 20) | 20 / 18 / 16 px (floor 16) |
| Title / band title | 40 / 32 px | 26–30 / 28 px |
| Row / compact row | 100 / 84 px, gap 10, radius 26 (cells / cards ≥ 110 px: 30, sheets 34) | 64 / 56 px, gap 8, radius 14 |
| Keys | 84 px high, radius 26; keycaps 44 px squircles (radius 15) | 48–56 px, radius 12 |
| Top band / hint bar | 76 / 72 px, keycaps 44 px | 70 / 62 px, keycaps 36 px |
| Row, cell, key and slider focus | inverse plate (`inv_fill`, text `inv_fg` / `inv_muted`), no ring and no halo; a coloured key keeps a bar of its colour at the left edge | the same plate in the theme's `inv_*` tokens |
| Picture focus | grows 14 px a side and lifts; port covers lean 1.5° with the title on a plate, a focused game grows 9 px with a bar under it and no title, the large cover and the title are in the details panel (docs/ux/02 §1.1b), photos get the focus bar (`kb_pic_rect`, `kb_focus_bar`); never a frame | grows 10 px a side + focus bar |
| Toggle | 88 × 50, knob + check mark | 56 × 30 |
| Text size | standard / large / extra large (×1.00 / 1.15 / 1.30 on type and rows) | fixed |

**Rules for both:**

- **Every menu exists in both.** Console UI never hides a row behind an "advanced" door: everyday rows come first, the rest follow further down the same list (or lower in the same `Y` sheet), under a plain section label when it helps.
- First boot asks (`choose your interface`, Console UI pre-selected, applies as the focus moves). Settings › look › `interface` switches at any time; `text size` (Console UI) and `animations` sit next to it. In Modern UI `text size` stays listed but dimmed and read-only, with the value `console only`.
- **Accent (2026-12-12):** Console UI's accent is the logo's brand coral (`core/theme_con.c` via `app_theme()`): Frost `#EE5236` (ink `#C93E24`), dark themes `#C4432D` (darker on request, 2026-12-12) (ink `#FF8670`). Destructive red is deepened to stay apart (Frost `#A8221B`, dark `#8A1F1A`), and the blue colour family (tiles, stickers) keeps the theme's blue (`theme_t.fam_blue`). The focus plate (inverse fill) stays ink, not coral (user decision 2026-12-12): soft black `#2F3433` in Frost (not pitch black), the theme's grey plate in the dark themes; toggles on it keep the normal coral pill (`core/kb.c` only inverts a toggle on a plate that has the accent colour) (`kb_plate_reset()` / `on_plate()` in `core/kb.c`). Modern UI keeps the blue accent and the achromatic focus ring.
- Same controller grammar, border budget, sentence-case chrome and hint vocabulary as AGENTS.md. Hints only through `shell_draw_hints()`; the bar sizes follow the interface by themselves. Use `HINTS_Y` for a full-width bottom hint bar.

## How a screen supports both

1. Read sizes from `ui_m()` (`row_h`, `primary_px`, `secondary_px`, `meta_px`, `title_px`, `key_h`, `margin`, `tabs_h`, …) instead of literals. `TOPBAR_H`, `HINTBAR_H`, `KB_TABS_Y` and `KB_CONTENT_H` are runtime values now (never in static initialisers).
2. Rows: `kb_row(r, th, x, y, w, h, focused)` draws the background; draw the row's text with `kb_row_fg(th, focused)` / `kb_row_muted(th, focused)` (inverse colours in Console UI, `text` / `muted` in Modern UI). Icon tiles on a focused Console row use `inv_fg` as the tile fill and `inv_fill` as the glyph colour.
3. Rows per page: `ui_rows_fit(list_h, row_h, row_gap)`; never a hard-coded count.
4. Where a structure differs (e.g. the games cartridge shelf instead of the wall's tab strip), branch on `ui_console()` inside the screen's draw / layout routine; keep input logic shared where possible.
5. Motion (`core/motion.h`): the focus fill follows with `motion_follow(&mo, target_y, MO_FOCUS)`; list scroll offsets with `MO_SCROLL`; tab content with `MO_TAB`; sheets with `MO_SHEET`. The shell already slides and fades screens on push / pop. `motion` off = every tween jumps. Redraw only while a tween runs.

## Core helpers for both looks (`core/kb.h`, `core/kb_slide.c`)

- `kb_focus_slide(r, th, &slide, x, y, w, h)` — the console focus plate that slides (position and size, `MO_FOCUS`) between rows, cells and cards. Per frame: draw every background unfocused (`kb_row(..., 0)`), then the plate, then the contents with `kb_row_fg/muted(th, i == sel)`. Modern UI draws a plain `kb_focus_row`. `kb_slide_jump()` lands without a tween. For a scrolling row, draw the plate in the row's own coordinates (see `domains/home/home_console.c`). For a scrolling list, tween the plate in list space and pass the scroll as the offset: `kb_focus_slide_dy(r, th, &slide, x, top + row_y, w, h, -scroll)` (games pause drawer, cheats). **Held keys:** a move that lands while the plate or the scroll is still gliding (a held D-pad repeats faster than the spring settles), or a wrap, jumps the plate and the scroll instead of chaining springs; single taps keep the spring (`gui_slide_hold()`, `domains/games/games_ui.c`).
- `kb_sheet_dy(&sheet, open)` / `kb_sheet_veil(&sheet)` — a sheet or dialog rises 40 px as it opens (`MO_SHEET`); add the result to the panel y every frame.
- `kb_check(r, cx, cy, size, c)` — check mark (toggles, "on" tiles, toasts). `kb_bar(r, x, y, w, h, frac, bg, fg)` — the console 18 px track + fill.
- Already console-aware: toasts (under the band, status tile, fade + drop; with the dots they take the place of the hint bar for a moment, and stay at the top where there is none: in a game, full screen, the lock screen; `toast_render(..., on_bar)`), volume / brightness OSD, `empty_state_render`, `tabbar_render`, `osk_draw` (full-width panel, 70 px keys), Control Center (`shell/cc_draw.c`, opens and closes with a slide), lock screen, app switcher, notifications, clock prompt.
- Utility icons (`sprite_icon`) are rasterised at 24 / 28 / 32 px only; larger sizes scale up and look soft. Use app icons (`sprite_appicon`, up to 64 px) for big pictures.

## The v5 "fun" layer (`core/fun.h`, Console UI only)

Decoration uses pale tints of an accent, never the solid fill; the inverse plate stays the one focus. Every animation starts from a press, is ≤ 250 ms, ends in a complete pose and follows prefs `motion` (on / reduced = end pose or v4 fade / off).

| Piece | Where | How |
| :--- | :--- | :--- |
| Springy focus | every `motion_follow(..., MO_FOCUS)` in Console UI | back-out, `MO_SPRING` 160 ms, ~6 % overshoot (`core/motion.c`); reduced / off jump |
| Sticker cut + confirm pop | `kb_focus_row` / `kb_focus_slide` (`fun_plate`), focused `kb_key*` (`fun_key_pop`) | A on the plate or key that had focus: dips to 95 % and springs back (new look: the same few px on all sides, or the words of a wide row stood outside it) (`MO_POP` 200 ms; the ring that grew around it is gone with the no-border rule). Cancelled on screen change; a plate that is not the one pressed never pops |
| Lift | home tiles, settings tiles, games cartridges and covers | `fun_lift()` → −4 px on a 220 ms spring; draw the plate with `kb_focus_slide_dy()` so the lift never restarts the slide. **Tilt dropped** (see below) |
| Staggered entry | screen push (shell), music / video tab switch | six bands (row pitch) fade from `bg` 18 ms apart while the body rises 10 px, done by 250 ms; replaces the push slide with motion on |
| Toggle bounce | `kb_toggle` (console) | knob on a back-out curve, pill swells up to 4 px; only right after A / ← / → |
| Toast pop | `toast_render` (console) | drops 12 px, 92 → 100 % on a spring |
| Colour families | `fun_fam(th, FAM_*)` | `tint` / `deep` / `pat` derived from the theme like the mock's `resolve()`, pushed until text and muted reach 4.5:1 on the tint (text 4.5:1 on deep); cached per theme |
| Family cards + patterns | home tiles, continue card | `fun_card()`: tint + a 32 px-period alpha pattern (grid, dots, stripes, rings), baked once per size / family / theme into an opaque texture (corners in `bg`) and copied per frame |
| Stickers | home continue card (when, what), games shelf and wall (game count, status, saved, new: `games_look_bake.c`) | `fun_sticker()`: deep tint, 20 px bold, ±3°, baked once (rotation included) into a texture, a plain blit per frame; never blue |
| Greeting | home | "good morning / afternoon / evening / night" + sun / moon blob; hour read on entering home, never ticks |
| Battery pill + bold clock | top band | `fun_battery()`: 76 × 38 pill, green deep fill (red under 20 %), number inside |
| Continue cover | home | `fun_cover()`: real cover leaning −3°, focused −5° at 103 %; both poses baked once, no tween between them |
| Illustrations | `empty_state_render` (music, games, photos, wi-fi icons) and the music library empty state | `fun_ill()`: flat shapes in theme tints, no characters |

Performance rule (measured on the A133P): nothing is rotated, patterned or rasterised per frame; a per-frame `SDL_RenderCopyEx` or pattern pass cost 10–70 ms a frame. Profile with `touch /tmp/pocketos-prof` or `POCKETOS_FRAME_LOG=1` (per-transition frame stats with a per-section breakdown from `prof_mark()`, `core/prof.h`; `=2` logs every frame) and `touch /tmp/pocketos-bench` / `POCKETOS_BENCH=1` on Home (scripted home transitions), `shell/shell_prof.c`. Home keeps transitions cheap two ways: a focus move inside the tile row is a *partial frame* (the screen's `damage()` hook, `shell/shell_partial.c`: only the row band is cleared and redrawn on the retained software frame; the rest is at most 300 ms old), and the staggered entry is composed from a still of the first frame (`fun_enter_static()` / `fun_enter_compose()` in `core/fun_motion.c`) instead of re-rendering every frame, and the veil itself is computed in `fade_row()` (SDL's exact blend arithmetic, vectorised) instead of `SDL_BlendFillRect` over the whole body. Resting home tiles are baked whole (card, blob, icon, text: `fun_baked()`); only the focused tile and tiles under the moving plate are drawn in layers. `POCKETOS_FULL_FRAMES=1` turns off the partial frames and the entry still for comparisons.

**Order and Refresh (2027-01-01):** the systems stand by kind (handhelds, consoles, arcade) and company, and `Refresh` is a tile of its own: docs/ux/02 §1.1b.

Games catalog (approved 2026-12-13, docs/ux/02 §1.1b): the games app opens on a **cartridge shelf** (favorites first; recents moved to Home 2026-12-26, then systems as notched cartridges with a patterned label in the system's colour family, one caption under it (the full system name), yellow status stickers such as `needs a bios`; X resumes the last game (2026-12-22), on the ports cartridge it opens PortMaster, or without it the ports wall's `get portmaster` panel); a system's wall has L1 / R1 chips, a details panel and covers in the system's box shape with the art whole on its mat (user decision 2026-12-23; a game without art names itself); the ports shelf pins **PortMaster first**; the **needs-a-bios sheet lists only the expected files** with found / not there yet. Every pattern, sticker and tilt is baked once (`domains/games/games_look*.c`), as the performance rule below asks. Recents and systems without pictures are rows. Modern UI has a systems rail instead (docs/ux/02 §1.1c).

Home tiles (user decision 2026-12-13, D6; capitalised 2026-12-22): `Games`, `Music`, `Video`, `Photos`, `Reader`, `Files`, `Settings`, the same order as Modern UI's keypad (`home_priv.h` `HOME_KEY_*`); recent activity and search have no tile (`Y` and `X` open them, the hint bar names them). `Left` on the first tile wraps to the last and `Right` on the last wraps to the first. A tile has no plate or shadow unless it is focused (user decision 2026-12-22), like the games shelf.

Home tile row scroll cue: the row is clipped to the screen edges, not the margins, so the next tile peeks past the edge where more tiles wait (64 px at either end of the row; in between the four in view are centred and about 40 px peeks past both edges). No arrow chip: on a controller-only device the content itself says "more this way", costs nothing to draw, and stays inside the Home damage band (full width at row height).

Not built: the cover lean spring (two baked poses instead), tilt of focused tiles (a per-frame rotated blit of a whole tile needs a render-to-texture of every focused tile on the software renderer; the lift carries the idea, the mock allows dropping it; the one exception is the ports wall's focused cover, which leans 1.5° with motion on, rotated once per focus move into a cached texture: `games_wall_big.c`), duotone app icons (needs regenerated icon masks), stagger inside sheets (sheets keep their rise).

## Moves of the new look (`ui_dots()` only, 2027-01-01)

Ten small moves, each an answer to a press. Start at `core/moves.h` (the rules, tiles, meters, clock digits), `core/page_move.h` (a page out of its tile) and `shell/shell_page.c`. Pages only say what is chosen; what changed since the frame before is found there.

| Move | ms | Where |
| :--- | :--- | :--- |
| The fill flows from tile to tile, in the direction pressed | 110 | `mv_flow_tile()`: Home, shelf of Games, Settings, Control Center |
| A page grows out of its tile, and goes back into it | 190 / 160 | `page_move()`: Home, shelf of Games, Settings |
| A message and the hint bar change places; a new message nods | 200 in and out, nod 120 | `core/osd.c` `toast_bar_dy()`, `shell_bar()` |
| The chosen cover grows from its mat, its bar from the middle | 100 | `games_dots_wall.c`, `gd_cover_grow()` |
| Meters fill column by column; a switch its three dots | 100 a column, at most 210; 70 a dot, at most 150 | `mv_meter()`: Control Center, volume and brightness, Settings |
| `L1` / `R1`: the next picture on Home; the next system | 200; 150 | `home_dots_draw.c`; `dk_tags()` and `games_dots_wall.c` |
| The `Y` menu rises from behind the hint bar and sinks | 160 / 110 | `core/moves_sheet.c`, used by `dk_menu()` and `gd_menu()` |
| The heart fills from its tip, or shrinks | 210 / 110 | `games_dots.c` |
| At the end of a page the tile leans 5 px | 120 | `mv_flow_tile()` |
| The minute: only the dots that differ go and come | 260 | `mv_digits()`: Home, Control Center, lock screen |

- Ease-out cubic. The next press ends what runs in its end state (levels, messages, clock and heart finish on their own); a direction held down jumps. Reduced: pages and messages fade in 80 ms, the rest jumps. Off: everything jumps. Nothing is drawn once a move is over.
- Home, the shelf and the Settings tiles draw only the tiles that move (`damage()`), a growing page only its window.
- Memory: two pictures of the screen while a page moves (6 MB, 0.2 s), the panel while a menu sinks (up to 2.8 MB, 0.11 s). The next press frees them, and none is held while a game runs.
- Test: `scripts/test-motion.sh` (`POCKETOS_MOTION_STEP=16` in snapshot mode: each frame is 16 ms after the last, so the middle of a move can be looked at; `~right` in the keys = still held).

## Testing

- Private build: `make -s -j4 -C frontend OBJDIR=build/obj-<name> TARGET=$PWD/frontend/build/ui-<name> CFLAGS="-O2 -Wall -Wextra -Werror -std=c11"`.
- Snapshot: `POCKETOS_UI_MODE=console POCKETOS_UI_OBJDIR=build/obj-<name> POCKETOS_UI_BIN=$PWD/frontend/build/ui-<name> scripts/snapshot-ui.sh out.png "right,a" 0` (themes 0 frost, 1 onyx, 2 smoke; `POCKETOS_UI_MODE=modern` for the other look).
- Check: text ≥ 20 px in Console UI, nothing clipped or overlapping, focus visible in all three themes, Modern UI unchanged.
