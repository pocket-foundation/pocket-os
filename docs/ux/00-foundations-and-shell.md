# Chapter 0 — Foundations, Visual System & Global Shell

This chapter defines the non-negotiable visual, spatial, typographic, color, input, and shell-navigation contracts for **PocketOS** on the **TrimUI Brick Pro** (3.95" 1024×768 4:3 IPS, ~324 PPI, 100% non-touch).

---

## 1. Physical Display & SDL2 Geometry Contract

### 1.1 Viewport & Banding (`core/types.h`)

The framebuffer is fixed at `1024 × 768` px (landscape 4:3, orientation `0`, 60 Hz). All standard screens share an exact three-band vertical layout:

| Band | Y Origin | Height | Rect (`x, y, w, h`) | Purpose |
| :--- | :---: | :---: | :--- | :--- |
| **Top Bar** | `0` | `70 px` (`TOPBAR_H`) | `{0, 0, 1024, 70}` | Back chevron + breadcrumb title (left), status indicators + clock + battery (right), `2 px` bottom rule |
| **Content Pane** | `70` | `636 px` (`CONTENT_H`) | `{0, 70, 1024, 636}` | Domain screen body; inner safe padding `20 px` top/bottom, `32 px` left/right → **`960 × 596 px`** live layout box |
| **Bottom Hint Bar** | `706` | `62 px` (`HINTBAR_H`) | `{0, 706, 1024, 62}` | `2 px` top rule, keycap hints via `shell_draw_hints()` (left), context metadata tag (right) |
| **Fullscreen Pane** | `0` | `768 px` | `{0, 0, 1024, 768}` | Edge-to-edge mode for Fullscreen Video, Fullscreen Visualizer, Fullscreen Photo, Active Reader, and Boot Splash |

### 1.2 Standard Content Layout Grids (Inside `960 × 596 px` Live Box)

| Pattern | Geometry | Max Visible Items | Used By |
| :--- | :--- | :---: | :--- |
| **Home 3×2 Launcher** | 3 cols × `308 px` wide, 2 rows × `166 px` tall, `18 px` gap (`308×3 + 18×2 = 960`) | 6 tiles + 152 px hero + 58 px settings bar | Home |

*As built (user decision 2026-12-13, D6):* Home has seven app keys (save states is in Games, user decision 2026-12-26) in one order in both interfaces, games first: `games`, `music`, `video`, `photos`, `reader`, `files`, `settings` (`domains/home/home_priv.h` `HOME_KEY_*`). No `recent` or `search` tile: `Y` opens recent activity and `X` search, and the hint bar says so. Modern UI: two rows of three `152 px` keys beside the display window, then one wide `settings` key (`480 × 152`); `Up`/`Down` wrap and keep the column, `Left`/`Right` walk the order and wrap (`Left` on games → settings, `Right` on settings → games), `Left` from photos / settings goes to the display window / continue row. Console UI: one tile row (docs/ux/console-ui.md), wrapping the same way.

| **Poster / Artwork 3×2 Grid** | 3 cols × `306 px` wide, 2 rows × `254 px` tall, `20 px` gap (`306×3 + 20×2 = 960`); art area `282 × 158 px` | 6 cards per page (below 48 px filter pills + 18 px gap) | Videos, Games, Photos, Reader |
| **Standard List Stack** | Full-width `960 px`, row height `72 px` (`60–72 px` allowed), `12 px` gap | 6 rows (full pane) or 5 rows (below 48 px filter pills) | Music Library, Files, Search Results, Sub-lists |
| **Two-Pane Split (Settings)** | Left rail `280 px` (`64 px` tall items, `10 px` gap) + `20 px` gutter + Right pane `660 px` (`72 px` rows, `12 px` gap) | 7 rail categories; 6 visible setting rows per page | Settings |
| **4-Column Action Dock** | 4 cols × `228 px` wide × `80 px` tall, `16 px` gap (`228×4 + 16×3 = 960`) | 4 primary dock actions | Music Player, Video Controls |
| **Control Center** | Two columns: 2 sliders, 2 × 2 switches, settings; the media card on the right (console 448, modern 404 wide) | 7 items, nothing scrolls | Control Center Overlay (`03-system-flows-and-states.md` §2.1) |
| **Filter Pill Strip** | Height `48 px`, pill padding `0 20 px`, `12 px` gap, radius `12 px`, right-aligned item count (`18 px`) | 4–5 tabs (`L1/R1` switch) | Music, Videos, Games, Photos, Reader, Files, Search |

### 1.3 SDL2 Flat-Primitive Rules ("Keybed", flat by default)

Every UI element maps to the anti-aliased primitives in `core/draw.h` (`draw_rrect`, `draw_ring`, `draw_disc`, `draw_tri`, implemented in `core/draw.c`) and the component kit in `core/kb.h` (`core/kb.c`, `core/kb_media.c`):
- **Allowed:** one solid rounded fill per surface (keys `12 px` radius, rows `14`, cells and display `18`, panels `22`, hint chips `10`, pills fully round), tonal fill steps for depth (case `bg` → key `surface` → `band`), the blended `veil` behind overlays, `SDL_Texture` art/video blits, sprite icons (`core/sprite.h`) and FreeType text.
- **Strokes only from the border budget (§3.2).** No outlines on keys, cards, rows, tabs, chips or bars; no rule lines; no tactile lips.
- **Forbidden:** drop shadows, blurs, gradients, hairline rules, hover-only states.

---

## 2. Typography, Iconography & Sizing Rules

At 324 PPI on a 3.95" screen held 25–35 cm from the eyes, `16 px` equals ~1.25 mm physical height. **No rendered text anywhere in the OS may drop below `16 px`** (exception: none in production UI; legacy `12–14 px` labels in `media_screen.c` are flagged in the Chapter 3 UX Gap Audit).

### 2.1 Type Scale (`Inter` / FreeType Font Context)

| Role | Size | Weight | Line Height | Usage |
| :--- | :---: | :---: | :---: | :--- |
| **Lock Clock Display** | `80 px` | ExtraBold (800) | `1.0` | Lock screen `HH:MM` clock only |
| **Screen Title / Hero Track** | `26–30 px` (std `28 px`) | ExtraBold (800) | `1.15` | Top bar title, Music Now Playing title, Empty State `FULL` title (`30 px`) |
| **Section / Card Heading** | `22–24 px` | Bold (700) | `1.2` | Home tile labels (`22 px`), Modal headers (`24 px`), Search input (`24 px`) |
| **Primary Row / Control Text** | `20–22 px` | Bold (700) | `1.25` | List row titles (`21 px`), Poster titles (`20 px`), Filter pills (`20 px`), Rail items (`20 px`) |
| **Secondary / Hint / Sub-label** | `18 px` | SemiBold/Bold (600–700) | `1.3` | Top bar clock/battery, Hint bar labels, Action dock labels, Transport timecodes, Row values |
| **Metadata / Kicker / Keycap** | **`16 px` (HARD FLOOR)** | SemiBold/Bold (600–700) | `1.35` | Row subtitles, Poster subtitles & duration badges, Keycap glyphs, Hint bar meta tag, Empty state `ROW` body |

### 2.2 Text Truncation & Wrapping Rules

1. **Single-line dynamic strings** (track titles, filenames, folder paths, artist names, breadcrumbs, search hits) MUST be clipped with `font_draw_ellipsis()` — never overflow, never shrink font size, never wrap into neighboring rows.
2. **Multi-line copy** (empty states, modal confirmations, game synopses, reader body) uses explicit line wrapping with `>= 1.35×` line height (e.g., `28 px` line height for `20 px` body).
3. **Numeric alignment:** Timecodes (`02:14 / 04:03`), percentages (`86%`), indices (`01`) and battery/volume counters use `font_draw_tnum*()`, which renders Inter's real tabular figures (`zero.tf` … `nine.tf`), so scrub bars and top-bar icons never jitter frame-to-frame and `01` never reads `0 1`.
4. **Rendering cost:** all text goes through the glyph cache in `core/font_cache.c` (one white-alpha texture per style/size/codepoint, tinted per draw, flushed on renderer change). It is bounded by count (2600 glyphs) and texture pixels (4 MB); when either is reached the least recently used half is evicted, so a CJK book or library never grows it and the glyphs on screen stay. `font_draw_ellipsis()` is a single UTF-8-aware pass and never cuts inside a code point.
5. **CJK fallback:** a code point the style's face (Inter, Literata, or the pixel face) lacks is drawn from **Noto Sans CJK SC Regular** (`core/font_fallback.c`; SIL OFL 1.1; Simplified + Traditional Chinese, Japanese kana/kanji, Korean Hangul) at the same px and baseline, so file names, tags, video titles and reader text in Chinese, Japanese or Korean render in every screen with no call-site change. One Regular weight serves all styles: SemiBold/Medium/Bold are emboldened outlines, italics reuse the slot's shear; Han characters use the Simplified-Chinese glyph forms. The face is opened on the first glyph that needs it (Latin-only use pays nothing). The 16 MB OTF ships in the system image (user decision 2026-12-12, with the 1 GiB A/B slots): `/usr/share/pocketos/fonts/NotoSansCJKsc-Regular.otf` with its licence (`os/package/pocketos-font-cjk`), so OTA carries it. A copy in `/mnt/SD1/.pocketos/fonts/` (`<POCKET_FILES_ROOT>/.pocketos/fonts/`) is also used, for cards still on the old 256 MB slots (`scripts/fetch-cjk-font.sh` downloads it, hash-checked). Without it CJK draws nothing, as before. Desktop: `frontend/assets/fonts/` (the same script), or a system Noto CJK / Hiragino; `POCKETOS_FONT_CJK=<file>` overrides. Wrapping (`font_draw_wrapped()`, the reader layout) breaks between Han/kana characters without spaces (`font_can_break()`: no closing mark at a line start, no opening bracket at a line end); Hangul wraps by word. Sorting compares UTF-8 bytes (code point order), so CJK names follow Latin ones; music songs sort A–Z then `#` (digits, symbols, CJK) and the letter rail puts `#` last. The on-screen keyboard types Latin only, so search can't be given CJK text (CJK names still match a Latin query word they contain).

### 2.3 Iconography & Target Heights

| Element | Minimum | Standard Spec |
| :--- | :---: | :--- |
| **Primary Tile / Transport Hero Icon** | `28 px` | `36 px` (Home tiles, Play/Pause hero, Prev/Next) |
| **Secondary / Dock / Row Icon** | `24 px` | `24 px` (List rows, top bar Wi-Fi/BT), `28 px` (Action dock, Settings bar, Search icon) |
| **Empty State Icon Glyph** | `26 px` | `46 px` (`FULL`), `32 px` (`COMPACT`), `26 px` (`ROW`) |
| **Buttons / Pills / Keycaps** | `48 px` (buttons), `34 px` (hint keycaps) | `48 px` filter pills, `56–58 px` bar buttons, `64–76 px` circular transport buttons, `80 px` dock buttons |
| **List Rows** | `60 px` | `72 px` standard list row, `64 px` settings left-rail item |

---

## 3. Three-Theme Color & Contrast System (`core/theme.h`)

PocketOS ships **3 "Keybed" themes** (source of truth: `docs/pocketos-v3-te-mock.html`). Every token maps 1:1 to an `SDL_Color` field in `core/theme.h`; `THEMES[0]` is the default.

### 3.1 Official Theme Token Table

| `core/theme.h` field | **0 · Frost (default)** | **1 · Onyx** | **2 · Smoke** | Role |
| :--- | :---: | :---: | :---: | :--- |
| `bg` | `#E8EAE9` | `#18181A` | `#353535` | Case: canvas, hint bar, panel fill, toggle-off knob |
| `band` | `#FFFFFF` | `#2D2D2F` | `#474747` | Top band (no rule) |
| `surface` | `#FFFFFF` | `#2D2D2F` | `#474747` | Alpha key face, cards, `X` / `Y` chips |
| `surface_2` | `#C4CCC8` | `#414143` | `#595959` | Modifier key face, `L1 R1` / `MENU` / arrow chips |
| `track` | `#D3D7D5` | `#3E3E40` | `#575757` | Decorative tracks and wells |
| `control` | `#7C8381` | `#7C7C7E` | `#989898` | Toggle-off pill, unlit knob ticks, overlay panel edge, video frame (≥ 3:1) |
| `focus_fill` (`focus`) | `#FFFFFF` | `#2D2D2F` | `#474747` | Tonal fill of the chosen-but-not-focused item (rail row) and of mats |
| `inv_fill` / `inv_fg` / `inv_muted` | `#1C201F` / `#F4F5F4` / `#B4BAB7` | `#C4C4C0` / `#101011` / `#3A3A3C` | `#C8C8C4` / `#1E1E1E` / `#424242` | The focus plate and the text / secondary text on it. Achromatic, never an accent. Console UI: `#F6F6FA` plate, `#1A1E2A` / `#545A6C` inks (`core/theme_con.c`) |
| `text` | `#1C201F` | `#D2D2CE` | `#D4D4D0` | Ink: text, progress fill, slider thumb, inverse chip |
| `muted` | `#4A504E` | `#9A9A97` | `#B8B8B5` | Secondary ink, labels, index numbers |
| `accent` | `#2F62D0` | `#2F5EC0` | `#2F5EC0` | Blue: `A` chip, the primary key, toggle-on pill |
| `accent_fg` | `#FFFFFF` | `#E6E6E2` | `#E6E6E2` | Legend on blue; toggle-on knob |
| `accent_ink` | `#2857BE` | `#7C9DE6` | `#8AA8EA` | Blue as text / selected-rail bar |
| `esc` / `esc_fg` | `#4CAC45` / `#1C201F` | `#46A040` / `#111213` | `#46A040` / `#111213` | Green: `B` chip and its legend |
| `esc_ink` (`ok`) | `#1F7322` | `#5BB354` | `#68BE60` | Green as text (ok status) |
| `play` / `play_fg` | `#F5C400` / `#1C201F` | `#E0B400` / `#111213` | `#E0B400` / `#111213` | Yellow: Play / Pause key, playhead, playing chip |
| `danger` / `danger_fg` | `#D23227` / `#FFFFFF` | `#B8302A` / `#E6E6E2` | `#B8302A` / `#E6E6E2` | Red: volume knob, destructive key |
| `danger_ink` | `#BC2A20` | `#E8857B` | `#EE958B` | Red as text (errors, volume boost) |
| `display_bg` | `#161718` | `#060607` | `#232323` | Display window |
| `display_ink` / `display_muted` | `#F2F4F3` / `#A3A9A7` | `#CDCDC9` / `#8F8F8C` | `#CFCFCB` / `#9C9C99` | Display text; played / unplayed waveform |
| `display_line` | `#343637` | `#252527` | `#343434` | Display tracks |
| `display_yellow` / `display_red` | `#F8C800` / `#F0554A` | `#E0B400` / `#E0564C` | `#E0B400` / `#E0564C` | Play state / playhead, volume mark in the display |
| `veil` | `rgba(255,255,255,.86)` | `rgba(6,6,7,.88)` | `rgba(28,28,28,.88)` | Blended veil behind overlay panels (stops at the hint bar) |
| `icon_line` / `icon_body` / `icon_ink` / `icon_esc` | `#1C201F` / `#FFFFFF` / `#1C201F` / `#1F7322` | `#B4B4B0` / `#B4B4B0` / `#18181A` / `#1E6E22` | `#C2C2BE` / `#C2C2BE` / `#2A2A2A` / `#1E6E22` | App icons: outline + bare strokes, body fill, details on the body (always dark), green clock hand |
| `ebook_bg` / `ebook_text` / `ebook_muted` | `#F7F5EE` / `#1C1B18` / `#6E695F` | `#161513` / `#CFCBC2` / `#8E8A82` | `#2B2A28` / `#D4D0C6` / `#A09A8E` | Reader paper |

Legacy aliases kept for existing call sites: `focus` = `focus_fill`, `border` = `track`, `border_strong` = `control`, `ok` = `esc_ink`.

### 3.2 Focus, Border Budget & Contrast Rules

1. **Four accents, one job each.** Blue `accent` = confirm / `A` / primary / on; green `esc` = back / `B`; yellow `play` = playback; red `danger` = the volume knob and anything you cannot undo (never default focus). Per screen: one blue key, at most one yellow key. Legends: light on blue and red, dark ink on yellow and green. Yellow never carries meaning alone on a light surface (scrub progress is an ink fill with the yellow playhead at its end).
2. **Focus is a fill, never a border** (user decision 2026-12-23: "we shouldn't use border for highlighting ui"). Focus, selection and pressed states are shown with fill and text / icon colour, plus the plate's motion in Console UI; never with a ring, outline, inset or outset stroke. One idiom in both interfaces and all three themes, **the inverse plate**:

   | State | Treatment | Kit helper |
   | :--- | :--- | :--- |
   | **Focused row, tile, card, key** | the face becomes the plate (`inv_fill`); text and icons flip to `inv_fg`, secondary text to `inv_muted`. No stroke, no halo | `kb_focus_row()`, `kb_focus_cell()`, `kb_focus_slide()`, `kb_key()`; inks from `kb_row_fg()` / `kb_row_muted()`, the return value of `kb_key()` and `kb_key_muted()`; `kb_row_theme()` for row code that takes one theme |
   | **Focused coloured key** (primary, back, play, destructive) | the plate, with a bar of the key's colour at its left edge: focus never looks like "on" or "primary", and the key's job stays visible | `kb_key()` |
   | **Focused picture with a caption** (album, book in Console UI, wallpaper, save slot, setup card) | the whole card is the plate, the caption reads in the plate's inks | `kb_focus_cell()` |
   | **Focused bare picture** (game cover, photo, Modern book cover) | never framed and never matted evenly. It is drawn last, about 10 % larger (10 px a side, Console 14) and lifted, over its neighbours, with the inverse **focus bar** (half the cell wide, 6 px, Console 8) under it. Console game covers lean 1.5° and put their title on a plate instead of the bar; the Console games shelf puts the system's name on a plate | `kb_pic_rect()`, `kb_focus_bar()` |
   | **Focused display window** (Modern Home's player) | its caption block becomes a `display_ink` plate with `display_bg` text | `home_main.c` |
   | **Chosen, not focused** (settings / games rail, current tab, sort key, the letter in view) | tonal fill (`focus_fill` or `surface_2`) + text in `text`; rails and keys add an `accent_ink` bar at the left edge. Never the plate | `kb_selected_row()`, `kb_tabs()`, `KEY_INV` |
   | **On** | toggle pill `accent` with the knob at the right (state = knob position); an "on" tile is the `accent` key | `kb_toggle()`, `kb_led()`, `KEY_PRI` |

   Things drawn on the plate pick its inks themselves: `kb_progress()`, `kb_slider()` and `kb_toggle()` ask `kb_on_plate()`. Coloured inks (`accent_ink`, `danger_ink`) are not used on the plate; the text there is `inv_fg` / `inv_muted`.

   **One focus at a time.** While an overlay (Control Center, sheet, modal, OSK) is open, the screen underneath keeps drawing but shows no focus plate: draw it between `kb_focus_suppress(1)` and `kb_focus_suppress(0)` (`core/kb.h`; a balanced nesting counter that every focus helper above  honours). The shell does this for the Control Center; domains do it for their own sheets.

3. **Border budget** — the only strokes in the UI:

   | Where | Stroke | Helper |
   | :--- | :--- | :--- |
   | Overlay panels: Control Center, dialogs, sheets, toasts, OSD | 2 px `control`, radius 22, over the `veil` | `kb_panel()`, `kb_panel_box()` |
   | Video preview frame | 2 px `control` | `draw_rrect_bordered()` |

   Keys, cards, rows, tabs, hint chips and both bars are borderless tonal fills.
4. **Contrast:** text pairs ≥ 4.5:1, state indicators ≥ 3:1; the focus plate against the row or key face beside it ≥ 3:1 (computed live in the mock's contrast table). No pure white in Onyx or Smoke. Text floor 16 px.
5. **Icons** are white-mask sprites tinted with the legend colour of the surface they sit on (`sprite_icon()`); app icons are layered sprites (`sprite_appicon()`). **App icons keep one figure/ground in every theme** (light body, dark details, identical accents): Frost draws an ink outline around a white body; Onyx and Smoke tint the outline like the body, so each icon is one solid soft-grey shape with dark details on a tonal key. Never invert the line art to light-on-dark (it reads as a photographic negative). Colours come from `sprite_appicon_theme()`; layers are fill → accent → ink (outline) → detail, generated by `scripts/gen-icons.py` from the mock's `.fk` / `.sd` classes.
6. **Brand logo** (the user's own art, kept as given; the palette rules above are for the UI, not the logo): a navy pocket badge with a smiling yellow star, teal band, coral tab and two sparkles, plus the lettering "Pocket" (navy) + "OS" (coral). Source `docs/brand/pocketos-badge-logo.png`; `scripts/make-logo-assets.py` cuts it from its off-white background (edge flood with an anti-aliased alpha ramp; the letter counters go transparent, the stitch dashes stay opaque) into `frontend/assets/logo/` (installed to `/usr/share/pocketos/logo`, found like fonts and sounds, `POCKETOS_LOGO=<dir>` overrides):

   | Asset | Size | Use |
   | :--- | :--- | :--- |
   | `logo-mark.png` / `-dark` | 262 × 256 | Home top bar (44 px), boot plate (172 px), the boot hand-over flight |
   | `logo-wordmark.png` / `-dark` | 545 × 96 | Home top bar, next to the mark (`band_title_px × 6/7` tall), boot plate (62 px) |
   | `logo-lockup.png` / `-dark` | 1024 × 296 | first-boot welcome (168 px), restart / power-off screen (150 px, always dark) |

   The plain files are for Frost; the `-dark` files are for Onyx and Smoke (picked by the theme's bg luminance, `logo_is_dark()`): the badge and star sit on a light sticker rim (`#D2D2CE`, Onyx `text`) so the navy body reads on charcoal, and "Pocket" is recoloured to that ink. Draw it only through `core/logo.h` (`pocket_logo_draw()`, `pocket_wordmark_draw()`, `logo_draw()`): each part, variant and height is area-scaled once into a cached texture (freed in `shell_destroy()`), so never ask for a new height every frame; animations use `logo_draw_scaled()`. The boot plate `bootlogo.bmp` is built from the same PNGs by `scripts/make-bootlogo.py` (run it after `make-logo-assets.py`).

---

## 4. Hardware Input & Controller Grammar (100% Non-Touch)

### 4.1 Complete TrimUI Brick Pro Control Map

TrimUI Brick Pro uses **Nintendo ABXY** physical layout (`A` = East, `B` = South, `X` = North, `Y` = West).

| Physical Control | Linux Code | `input_action_t` | Global / Standard Role |
| :--- | :--- | :--- | :--- |
| **D-Pad** | `ABS_HAT0X/Y` | `ACT_UP/DOWN/LEFT/RIGHT` | Spatial focus navigation; slider adjustment; media scrub; Photos viewer: `Up`/`Down` zoom, `Left`/`Right` photo |
| **Left Hall Stick** | `ABS_X/Y` (raw axes 0/1) | analog, `core/stick.h` (`main_input_axis()`) | Smooth time-based pan in the zoomed Photos viewer; no action elsewhere yet. Frames run only while a screen reads it and it is past the 20% dead zone |
| **Right Hall Stick** | `ABS_RX/RY` | Pan / Scroll | Planned: smooth pan in Manga, PDF; fast list scroll (not wired) |
| **`A` (East)** | `BTN_EAST` | `ACT_CONFIRM` | Primary confirm / Open / Launch / Play-Pause (when Play focused or fullscreen) |
| **`B` (South)** | `BTN_SOUTH` | `ACT_BACK` | Step back 1 level (`shell_back()`), close modal/sheet, exit fullscreen, folder Up |
| **`X` (North)** | `BTN_NORTH` | `ACT_CTX` | Secondary primary action: **Fullscreen toggle** (Music/Video), **Options/Ops** (Games/Files), **Slideshow/Rotate** (Photos), **Reader Menu** (Reader), **Space** (OSK) |
| **`Y` (West)** | `BTN_WEST` | `ACT_SEC` | Tertiary action: **Queue/Quick Drawer** (Media), **Multi-Select** (Files), **Edit Query** (Search), **Zoom/Info** (Photos), **Shift/Caps** (OSK) |
| **`L1` / `R1`** | `BTN_TL` / `BTN_TR` | `ACT_L1` / `ACT_R1` | Switch filter tabs / Settings categories; Prev/Next track (Player); Zoom Out/In (Photos); Page Turn (Reader); OSK cursor Left/Right |
| **`L2` / `R2`** | `BTN_TL2` / `BTN_TR2` | `ACT_L2` / `ACT_R2` | Page Up/Down in long lists (5 rows); Prev/Next Chapter (Video); Hold `L1+R1` 1.0s to Unlock Lock Screen |
| **`SELECT`** | `BTN_SELECT` | `ACT_SELECT` | Global jump to active Media Player (Now Playing / Video Controls); if idle, opens Music Library |
| **`START`** | `BTN_START` | `ACT_START` | Global jump to Settings (from Home/Libraries); Submit/Done (in OSK); Pause/Menu (in Reader/Game) |
| **`MENU`** | `BTN_MODE` | `ACT_QUICK` | Global toggle **Control Center Overlay** (or In-Game OS Overlay while emulator is running). With `modifier + volume: brightness` on (default) it acts on release |
| **`HOME`** | `KEY_HOMEPAGE` | `ACT_HOME` | Press: Recents (in a game: Switch game), again: back (user decision 2026-12-27). Hold 0.6 s: app switcher. Configurable, see 03 §2b |
| **`L3` (Left Stick Click)** | `BTN_THUMBL` | `ACT_SEARCH` | Global open **Universal Search** from any non-modal screen |
| **`R3` (Right Stick Click)** | `BTN_THUMBR` | Context Reset | Reset zoom/pan to Fit (Photos/Manga/PDF); toggle visualizer info (Music Fullscreen) |
| **`FN1` / `FN2`** | `KEY_F1` / `KEY_F2` | `ACT_F1` / `ACT_F2` | Free screen keys (2026-12-09; were brightness). Video Controls: speed / aspect (`01-media-apps.md` §3.2.2); other screens ignore them. Settings → buttons → shortcuts can bind them (brightness, screenshot, …): `pocket-inputd` then consumes the key. Brightness stays on MENU + volume, the Control Center and Settings. |
| **Side (`FN`) switch** | `/run/pocketos/side-switch` | Hardware Switch | Configurable: **silent** (default), lock buttons, do not disturb, performance, lights, silent + lights off, off (03 §2b) |
| **`Vol +` / `Vol −`** | `KEY_VOLUMEUP/DOWN` | `ACT_VOL_UP/DOWN` | Short press: Handheld volume ±5%; Long press (600 ms, optional in Settings): Next/Prev track even while display is off |
| **`Power` Button** | `KEY_POWER` | `ACT_SLEEP` / `ACT_POWER_LONG` | **Short press (released before 1.2 s):** lock screen, then **sleep** (default: one lock frame on the panel, backlight off, suspend; wakes to the lock screen) or **display off** (settings › power key). **Hold (1.2 s, fires while held):** power dialog `power off` (red) / `restart` / `cancel` (focus on cancel), over any screen, a game (paused first) or the lock screen. A press while the dialog is open closes it. As built: Chapter 3 §2c. **Hard hold (>= 8s):** Hardware emergency power-off (cannot be remapped) |

### 4.2 Analog Deadzone & Key-Repeat Timing

- **Hall Stick Deadzone:** Inner deadzone `28%` (`±9175` of `±32767`), hysteresis release at `20%` (`±6553`) so stick springback never causes double-steps. Stick deflection acts as digital D-pad in menus and smooth velocity pan in Photo/Manga/PDF viewers.
- **Key Repeat:** Initial delay `340 ms`, repeat interval `95 ms` (accelerated to `55 ms` after `1.2 s` continuous hold in long lists and timeline scrubbing). Configurable in Settings → Controls.
- **Chord Priority & Precedence** (highest to lowest, per Requirements §17.4):
  1. Hardware safety (8s Power hard-off)
  2. Global OS hotkeys (`Vol +/-`, `FN1/FN2`, `FN` slide switch, `Power`, `MENU` overlay)
  3. Lock-screen approved inputs (`Vol +/-`, `B` unlock, `A` play / pause, `Power` screen toggle)
  4. Active Modal / Control Center / OSK
  5. Active Foreground App (Music/Video/Photos/Reader/Files/Settings)
  6. Emulator / Game controls (when game is running and overlay is closed)

---

## 5. Global Shell Chrome & Navigation Model

### 5.1 Top Band (`70 px` Height, `shell/shell_chrome.c`)

- `band` fill, no rule line.
- **Left (`x = 28`):** on Home, the brand (§3.2 item 6): the badge mark 44 px tall, centred on the band, then 10 px later the "PocketOS" lettering art, `band_title_px × 6/7` tall, also centred (`shell_brand_geom()`; the brand keeps its case, the only exception to lower-case chrome). Elsewhere `NN title / crumb` derived from `screen_vtable_t.breadcrumb` ("Head / rest"): index 18 px muted tabular (01 music, 02 video, 03 games, 04 reader, 05 photos, 06 files, 07 recent, 08 search, 09 settings), lower-case title 28 px SemiBold with −0.9 px tracking (`font_draw_spaced()`), crumb 18 px muted (Files keeps folder-name case).
- **Right (to `x = 992`, 14 px gaps):** optional muted badge (`screen_vtable_t.badge`), clock `HH:MM` (18 px tabular), Wi-Fi fan glyph 26×20 (`kb_wifi()`: dot + three arcs lit from the inside out for the signal level, `text` lit / `control` unlit; slashed when Wi-Fi is off; nothing without an adapter; see `network-settings.md` §2), battery (`kb_battery()`: 36×18 shell with a 2 px `text` ring, radius 5, and a 3×8 terminal; inner fill proportional to charge, 28×10 max; a bolt over the shell while charging), then the percentage 8 px to its right (`86%`, 18 px tabular). **Low battery (≤ 15 %, not charging):** the fill turns `danger_ink`, the same red-as-warning token as the low-battery toast in §7; the shell and the number stay `text`, and the short fill carries the state without colour. Status glyphs never use `accent`, `esc` or `play`.

### 5.2 Bottom Hint Bar (`62 px` Height)

- Rendered exclusively via `shell_draw_hints()` from `"[Key] Label"` strings; the bar is plain `bg` (no band, no rule).
- Chips: 36 px tall, radius 10, 16 px bold legend (`kb_keychip()`): `A` = `accent`, `B` = `esc`, `X` / `Y` = `surface`, everything else (`L1 R1`, `L2 R2`, `MENU`, `SEL`, arrow glyphs) = `surface_2`. Legacy keys are normalised (`F` → `MENU`, `L1/R1` → `L1 R1`, `</>` → ◀▶ glyph, `Up/Dn` → ▲▼, `D-Pad` → 4-way).
- Labels: 18 px Medium, `text`, capital first letter, 9 px after the chip, 22 px between hints.
- **Right meta (`x = 992`):** 16 px muted from `screen_vtable_t.hint_meta` (e.g. `214 / 412`), only when it says something about the screen: Home, Recent activity and Settings show none (no theme name, no device name). A screen without its own hints falls back to `[A] open  [B] back  [MENU] control center`.
- **One hint per action:** a button is named once (no `[↕] category` next to `[L1 R1] category`, no `[A] done [B] done`). `B` reads `back` in lists and panels and `cancel` only in confirms.

### 5.3 8-Deep Back Stack & Cursor Preservation

- `shell_push(ctx, domain)` pushes the current screen + cursor index + scroll offset + active tab onto an **8-deep navigation stack**.
- `B` (`ACT_BACK`) ALWAYS steps back exactly **one** logical level:
  1. Close active confirmation dialog / OSK / action sheet / modal (if open).
  2. Exit fullscreen mode back to player controls (if in Fullscreen Video / Visualizer / Photo / Reader).
  3. Step up one directory or library sub-level (e.g., Album Tracks → Albums; Subfolder → Parent Folder).
  4. Pop the `shell_back()` stack to the previous screen, restoring its exact cursor focus and scroll position.
  5. Pressing `B` on Home is a no-op (never exits the OS).

### 5.4 Deterministic Focus Traversal Rules

1. **Grids (Home 3×2, Poster 3×2):**
   - `Left`/`Right` moves horizontally within the row; at row edge, **clamps** (does not accidentally jump rows unless explicitly documented, e.g., OSK wraps).
   - `Up`/`Down` moves vertically keeping the same column index; when moving from a 3-column row into a single-column element (like Home Hero Card or Settings Bar), remember the last column index so returning restores it.
2. **Lists (Music, Files, Search, Settings Right Pane):**
   - `Up`/`Down` moves 1 row; `L2`/`R2` jumps 5 rows (1 page).
   - **Edge scrolling, everywhere (lists, grids by row, sheets, panels, tab strips):** the cursor moves freely inside the visible rows; the list scrolls only when the cursor would leave the window, and by the least amount (one row per step). With the cursor on the bottom row, `Up` moves the cursor and the list stays put; only `Up` from the top visible row scrolls the list down one row (and the mirror for `Down`). Never pin the cursor to the bottom row or keep it centred. Code: keep a persistent first-row offset (a static or a screen-state field) and call `ui_scroll_follow(&first, sel, visible, count)` (`core/ui.h`) each frame, which also clamps the offset to `[0, max(0, count − visible)]`; reset the offset when the list's content changes (another folder, tab or category, or a newly opened list). Scroll animations (`motion_follow` on the offset) and peek rows stay as they are; a list may open with its current item centred (Up Next, time zone), after which edge scrolling applies. A wrapping list jumps to show the cursor when it wraps.
   - **No wrap on long lists** (clamps at index `0` and `count - 1`, with subtle haptic tick if rumble is enabled) so rapid holding never overshoots back to the top.
3. **Two-Pane Rail ↔ Content Handoff (Settings):**
   - `Right` (or `A`) from Left Rail moves focus to Right Pane row 0; Left Rail item stays highlighted as *selected* (tonal fill + accent bar, not the focus plate) while Right Pane row gets the `3 px` `focus_border`.
   - `Left` (or `B`) from Right Pane returns focus to the active Left Rail category.
   - `L1`/`R1` switches Left Rail categories directly from either pane (hinted only in the right pane: on the rail `Up`/`Down` already say `category`). Console UI's category tiles: `L1`/`R1` move the tile focus like the D-pad, and `Down` from the last full row reaches a lone tile under it (`date & time` → `system`).

### 5.5 Global Overlays, OSDs & Toasts

All OSDs and toasts render above the active screen (including Fullscreen Video/Visualizer) without stealing controller focus. Each is an overlay panel per the border budget (`kb_panel_box()`: `bg` fill + 2 px `control` edge). Currently implemented (`core/osd.c`): the volume / brightness OSD sits just **under** the top band so the brand, title and breadcrumb stay readable (modern `{292, 78, 440, 60}`; console `{232, 84, 560, 64}`, back on the band at `y = 6` while a console toast holds the spot under it); the toast is top-centre (modern on the band at `y = 14`, console under the band) with an `accent` (info) or `danger` (error) marker. Both stay inside the in-game HUD band (`SHELL_HUD_H`). Media failures (`can't play this video`, `the music service isn't running`) use the error style. Control Center tiles that show their own state (sleep timer, incognito) post no toast:

| Overlay / Toast | Trigger | Position & Size | Auto-Dismiss | Contents |
| :--- | :--- | :--- | :---: | :--- |
| **Volume OSD** | `Vol +` / `Vol −` | Top-center `{312, 84, 400, 56}` (`y=20` in fullscreen) | `1.8 s` | Output icon (Speaker / Wired / BT) + progress bar + `72%` (or `Muted`) |
| **Brightness OSD** | `FN1` / `FN2` | Top-center `{312, 84, 400, 56}` | `1.8 s` | Sun icon + progress bar + `80%` |
| **Standard Toast** | Action confirmation / status | Bottom-center `{262, 628, 500, 56}` (above Hint Bar) | `2.5 s` | `24 px` icon + single-line `18 px` message (`Added to Queue`, `Aspect: Fill`, `Saved`) |
| **Warning / Error Toast** | Battery `<= 15%`, BT drop, read-only error | Bottom-center `{212, 628, 600, 56}`, panel box + `danger` marker + `danger_ink` text | `4.0 s` | Warning icon + actionable message (`Battery 15% — Connect charger`) |
| **Critical Battery Modal** | Battery `<= 5%` | Centered modal `{212, 244, 600, 280}` | Until plugged or 30s auto-suspend | Saves session state; offers `Suspend Now` or `Dismiss (30s)` |
| **Sleep Timer Toast** | Timer set / 1 min remaining | Bottom-center `{262, 628, 500, 56}` | `3.0 s` | Moon icon + `Sleep in 1 min — Press any key to extend` |
| **Audio Route Toast** | 3.5 mm plug/unplug or BT connect/disconnect | Top-center `{262, 84, 500, 56}` | `2.5 s` | Route icon + `Output: WH-1000XM5` or `Headphones unplugged — Paused` |

---

## 6. Unified Media Session & Audio Focus Policy

Per `frontend/src/domains/media/media_session.c` and Requirements §7.3.5 & §16:

1. **Single Canonical Session (Music ↔ Video Mutual Exclusion):**
   - Starting or resuming **Video** **stops Music**: the song is unloaded and does not come back on Home, in the Control Center or on the lock screen when the video ends (user decision 2026-12-24; it stays in recent activity). In a mixed queue (songs and videos of one folder or playlist) the queue keeps its place.
   - Starting or resuming **Music** automatically stops/pauses **Video** and saves Video's resume timestamp.
   - `pocket-musicd` boots **silent** (`playing = 0`) and never auto-plays until explicit Play/Select.
2. **Music While Gaming (RetroArch / Emulators):**
   - Music runs in a separate OS session (`pocket-musicd`).
   - Per-game / global audio policy in Settings → Audio: **Mix** (default, independent Music & Game volume sliders in In-Game Overlay), **Duck** (lowers music −12 dB during game audio), or **Pause** (pauses music while game is active).
3. **Display Off / Audio-Only Mode:**
   - Powers off the IPS panel completely via `/sys/class/disp` / framebuffer blanking while keeping `pocket-musicd` and `pocket-inputd` alive.
   - Stops all SDL2 rendering and visualizers immediately to minimize battery drain.
   - Video behavior on Display Off follows Settings → Power & Sleep (`Pause` default, or `Keep Audio-Only`).
4. **Sleep Timer Fade-Out:**
   - Owned by the media session (survives app switches, Lock Screen, and Display Off).
   - During the final `15 seconds` before expiry, linearly fades audio volume to `0%`, pauses playback, restores the pre-fade volume value for the next session, and optionally triggers **Suspend** if `Then Suspend` is enabled.
5. **Headphone Disconnect Privacy Fallback:**
   - Unplugging wired headphones or losing Bluetooth connection **always pauses playback by default** (never blasts audio out of the internal speaker unexpectedly). Configurable in Settings → Audio.
