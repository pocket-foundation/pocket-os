# Chapter 2 — Games, Photos, Reader, Files, Search & Recent Activity

This chapter specifies all screens, sub-views, overlays, focus orders, button maps, and states for **Games** (including v1.3 Per-Console/Per-Game Emulator Selection, Beginner-Friendly Emulator Settings + Save-Scope Prompt, Hidden-by-Default Advanced & Native RetroArch Expert Settings, and In-Game Quick Settings & Three-Channel Audio Mixer), **Photos**, **Reader**, **File Explorer & LAN Web Companion**, **Universal Search + D-Pad OSK**, and **Unified Recent Activity & Cross-Media History**.

---

## 1. Games App (`‹ Games`)

### 1.1 Browsing the library (approved 2026-12-23, both interfaces)

**Code:** `games_browse.c` has the cursor, the buttons and the hints; `games_wall.c` the tabs and what each lists; `game_overlay_screen.c` only starts, runs and quits games. Console draws §1.1b, Modern draws §1.1c. Shared pieces: `games_rows.c` (rows), `games_cell.c` (picture boxes and marks), `games_facts.c` (what is known about a game), `games_hero.c` (the focused game's cover at panel size), `games_spot.c` (pictures of where the player stopped), `games_letters.c`, `games_fav.c`, `games_view.c`, `games_saves.c`.

**User decisions (2026-12-23):** covers are shown **whole on their mat**, not cropped; Modern's tab strip became a **systems rail**; **X = favorite** on a wall; a system without any picture opens as a **list**.

- **Recents (user decision 2026-12-26):** a tile of its own on Home, before Games, in both interfaces (`HOME_KEY_RECENTS`); on no shelf, chip row or rail. It opens the games played last on a page of their own (`games_browse_recents()`, tab number `WALL_TAB_ALONE`): `A` plays, quitting comes back to the list, `B` goes Home. `Y` on Home (Recent) stays the list of everything opened. Test: `scripts/test-recents.sh`.
- **Tabs:** favorites, one per system with games, ports. There is no "all" tab: `find a game` in Y opens Search. Opened from Home, Games always starts on its first tile, Favorites (user, 2026-12-28); coming back from a game, a system or an app of Games keeps the place. A rescan keeps the tab and the game under the cursor.
- **Buttons on a wall:** A plays; the hint says what will happen: `continue` (an auto save and resume games is on), `play`, or `why` (it cannot start). X favorite, Y options, L1 / R1 system (wraps), L2 / R2 letter, B back.
- **Letters:** L2 / R2 step through the letters that have games, wrap on a tap, and run on a hold (380 ms, then one per 110 ms, stopping at the ends). A strip `# a … z` takes the place of the chips / header while it is used and leaves 1.2 s after the last step. Not on recents; the keycap shows only above 12 games.
- **Covers or list:** a list when the system has no picture at all, else covers. Y `show as a list` / `show covers` picks for that system (or favorites) and is kept in `<prefs dir>/game-view.tsv`. Recents are a reel (below), in Modern rows.
- **Marks:** a yellow play disc = the game can be continued; a heart = favorite (top right; bottom right on a tile without art, clear of its title). A game without art names itself on its tile and then has no caption.
- **Recents reel (user decision 2026-12-27, `games_reel.c`):** almost the whole screen is the picture of where the game was left (784 × 588), the games before and after it peek in from the sides, darker. Under it the title, the system and `Saved 2 h ago`. A game without a saved spot shows its cover, else its system's picture, on the system's colour. `Left` / `Right` one game, `A` continue or play, `Y` options, `B` back; no `X`. The picture is the game's own pixels, kept with every auto save (`games_shot.h`).
- **Recents rows (Modern only):** the picture of the spot, the title, and `<system> · saved 2 h ago` or `· played 5 d ago`. The time is never cut; the system gives way.
- **Favorites:** `<SD1>/.pocketos/favorites.tsv`, `system folder<TAB>path inside it<TAB>1|0`. A line wins over `<favorite>` in `gamelist.xml`, which is never written. On the favorites tab a removed game keeps its place, without its heart, until the tab is left, so X undoes it.
- **Play Time screen and "finished" (2026-12-26):** third tile on the shelf (Modern: third rail entry), `docs/ux/games-dashboard.md`. `mark as finished` is in `Y` on a game, in Play Time and in the in-game menu's game options; finished games carry a green tick on their cover.
- **Emulation settings (2026-12-26, called Save states before):** tabs `Save states`, `BIOS files` and `Systems` (`L1` / `R1`). `Systems` (`games_sys_all.c`): every row of `games_systems.c` with its emulator (`Not installed` when the core is missing) and its folder; the bottom line names the file types. Nothing to press there but `B`. Third tile / rail entry (`WALL_TAB_SAVES`); it has no wall, A opens its own screen (`DOMAIN_SAVES`) and B comes back to the shelf. L1 / R1 pass it by in Console.
- **Covers (2026-12-26):** fifth tile / rail entry (`WALL_TAB_COVERS`), its own screen (`DOMAIN_COVERS`), same rules; `docs/ux/scraper.md`. The shelf opens on the first system.
- **Play time (2026-12-26):** `<SD1>/.pocketos/playtime.tsv`, `system folder<TAB>path inside it<TAB>seconds<TAB>plays<TAB>first<TAB>last played` (unix times, 0 = the clock was not set). Counted only while the game runs: not in the pause menu, not asleep, nothing in incognito; a start under 10 seconds is not a play. Written on pause (so also before screen off and sleep), save state and quit, never on a timer. A port's time is measured by `pocket-port-run` (`secs=` in `port-result`) and added when the UI is back: it includes the port's own menus, and is lost if the power goes while it runs. Shown in the details panel (`last played`, `play time`; beside a spot: `3 h 20 min played` under the title), in Modern's strip (`3 h 20 min · last played 12 dec`) and in `about this game` (also how often, and the first time). Settings › `clear history` forgets it; clearing in recent activity does not. A renamed game starts again at zero. Code: `games_time.c`, test `scripts/test-playtime.sh`.
- **The spot:** the auto save's own 176 × 132 picture (`<state>.thumb`), at exactly 2×, 1× or ½. Not shown when resume games is off or the game cannot start.
- **About this game** (Y): a read-only sheet with the full title, file, folder, size and emulator (`games_about.c`).
- **Reading from the card:** `games_saves.c` lists `states/<system>/` once per system and rescan. Slots, discs, port files and the big picture are read when the focus has rested 140 ms (`games_rest()`); until then the panel shows the bare mat.

### 1.1a ROM folders (ES-DE layout)

Games reads `SD1/roms/<system>/` using **ES-DE system names** (`gba`, `snes`, `psx`, `megadrive`, `arcade`, `mame`, `fbneo`, `neogeo`, `ports`, ...); a system gets a tab when it **has games**. Titles, genre, year, maker and players come from `gamelist.xml` when present. A system whose libretro core is missing says `no emulator`. Full system/core/extension table, gamelist and cover rules: `docs/rom-layout.md`.

### 1.1b Console UI games catalog (approved 2026-12-13, walls revised 2026-12-23)

**Status:** live in Console UI (`ui_console()`); Modern UI: §1.1c. **Code:** `domains/games/games_sysgrid.c` (shelf), `games_wall_big.c` + `games_wall_detail.c` (a system's wall, ports), `games_look.c` / `games_look_bake.c` (families, patterns, mats, stickers, tilts), `games_jump.c` (last game, recents), `games_ports_page.c` (getting PortMaster), `games_bios_sheet.c` (needs a bios). Approved mock screens: systems shelf (Frost and Onyx), wall, ports shelf, needs-a-bios sheet, cover shapes (1024 × 768 HTML, kept with the design hand-off).

User decisions (2026-12-13): the games app opens on a **cartridge shelf**; covers follow the **contain-on-mat** rule; the **needs-a-bios sheet lists only the files expected**; **X on the ports cartridge opens PortMaster**; **PortMaster is pinned first** on the ports shelf. Status stickers are yellow, never red. Nothing is invented.

**Systems shelf** (`games / shelf`, hint `A open · X resume · Y options · B back`, meta: the game X starts, `<title> · 2 h ago`, the title cut to 200 px, or `1 / 8` when there is none):

- **No jump back in card** (removed 2026-12-22, user decision: it repeated the Recents cartridge and cost a row). **X** on the shelf starts the newest game in Recent Activity that is in the library (PortMaster itself is skipped; hint `X resume` with an auto save state, else `X last game`); on the ports cartridge X opens PortMaster instead. This replaces the 2026-12-13 decision that X only opens PortMaster. The cartridges start at the top of the content area, two full rows in view.
- **Tiles**, four across (225 × 264, gap 20), no card behind them: the system's picture (`games_sysart.c`, 164 px box, 32 px from the tile top; the pixel badge when there is none) and **its name under it on every tile** (user decision 2026-12-22): one centred line in the theme's `text`, `secondary_px`, semibold (bold when focused), the full system name in its official case (`Game Boy Advance`; on every games screen); a name wider than 213 px uses the short form in `games_wall_label_short()`, then an ellipsis. Order: `Recents`, `Favorites`, then one per system with games and `Ports`. No game counts. A status is a yellow 20 px sticker at the tile's top right: `no emulator` first (a bios is no use without the emulator), then `needs a bios` (`games_bios` `BIOS_SYS_MISSING`, scanned once when the app opens), `bios doesn't match`, and on ports `get portmaster` / `no ports yet` / `needs gpu`. Console text in Games never goes under 20 px (D13).
- Focus: a `surface` box behind the tile (radius 24, no ring), lifted (`fun_lift`), and the system's name on the inverse plate (a pill, text `inv_fg`). Rows scroll by whole rows and glide (`MO_SCROLL`). L1 / R1 page by two rows.
- **X on the ports cartridge opens PortMaster** (hint `X portmaster`). Without PortMaster, X opens the `Get PortMaster` page (below); only A there starts the download, never X (GM-9). B on that page (when ports exist) hides it.

**A system's wall** (`games / gba`, hint `A continue · X favorite · Y options · B back`, meta `1 / 3`; on a game that cannot start A is `why` and opens the needs-a-bios sheet, or toasts `this system's emulator isn't installed`):

- **System chips** (L1 / R1 keycaps either side): every tab with its game count; the current one sits in its family tint with a 12 px dot; right, the `L2 R2` keycap with `letter` (§1.1). The strip edge-scrolls and stays 24 px clear of it.
- **Large in the panel, small on the wall** (user decision 2026-12-24, replaces "off the shelf"): the focused game's cover stands large in the details panel, and on the wall **its small cover stays, without a title** (the title is in the panel). The left column is full for every game.
- **Details panel** (x 32, y 158, always 352 × 524, radius 28): one card in the **colour family nearest to the cover** (worked out with the decode, kept with the cached cover; a game without a cover: its system's family), opaque and darkened until text and muted text reach 4.5 : 1 (`games_hero_card()`). From the top: the cover whole, centred in 312 × 272, corners 14 (no cover: the system's picture, 232 px; not decoded yet: empty, the last card colour stays); the title (28 px, up to three lines, two with a spot or a block); a yellow pill when it cannot start (`needs a bios`, `no emulator`); the system (recents, favorites, or when nothing else is known) and `genre · year`, as far as they fit. Standing on the bottom edge: **the spot** (where the player stopped, 176 × 132 as saved) with the play mark and `saved` / `2 h ago` beside it, or else the facts that fit: `last played` (`not yet`; `saved` when resume games is off), `made by`, `players`, `save states`, `discs`. The card never changes size. Emulator and file type are in `about this game`.
- **The cover's picture** (`games_hero.c`, both interfaces): the wall's cached cover enlarged, at once, with its corners cut; when the focus rests (`games_rest()`) the cover worker makes a sharp one after every waiting wall cover, and it takes the same rectangle. One texture (at most 312 × 272). While the focus moves nothing is looked up on the card for the panel. A result for another game, or for a cover decoded again since, is dropped.
- **Rows** (x 408, w 584): recents 96 px, pitch 104, picture 88 × 66; list 68 px, pitch 72. Left / Right move a page (`games_rows_page()`).
- **Covers** (x 408, w 584): cells in the system's box shape, every cell on a screen the same size, 14 px apart, no titles under them. Focus: the cover grows about 9 px a side over the gaps, on a 4 px lift, with a short bar under it; no title and never a frame (user decision 2026-12-24). A game without art is its name on the inverse plate. Continue mark and heart sit on the cover. Under a sheet it is a normal cell. Both interfaces: `games_cell_focus()`. The next row peeks in; rows glide; page and letter jumps land at once.

**Cover shapes: contain on a mat.** Art is fitted whole inside the cell, never cropped or stretched, on a mat in the system's colour family and pattern; art that already has the cell's shape (within 8 %) fills it. Favorites use square cells. On a system's own wall the cells take its usual box ratio (`games_look.c` table): wide 1.4 : 1 (snes, sfc, n64) → 3 across; square (gba, gb, gbc, psx, ngp, wonderswan, gamegear, lynx, sega cd, pc engine cd), 4 : 3 (ports) → 3 across, tall 0.7 : 1 (megadrive, genesis, nes, fds, master system, pc engine, 32x, atari, arcade, fbneo, mame, neogeo, cps*) and slim 0.57 : 1 (psp) → 4 across; unknown systems: square.

**Ports** (`games / ports`, user decision 2026-12-30, mock `docs/portmaster-mock.html`; replaces the slim leaning cells, the runtime and `new` stickers): the same wall as every other system. The tile on the shelf, the chip and the breadcrumb say **Ports**; PortMaster is the name of the app only. Cells 4 : 3 (185 × 139), three across, **the port's cover on the tile, its screenshot in the details** (user decision 2026-12-30; `port.json` `image.cover` / `image.screenshot`, else `cover.*` / `screenshot.*`; with only one of them, or one that can't be read, both places show the other). Nothing is cut: a picture that is not 4 : 3 stands on a plain card without a pattern. Favorites, Recents and Home show the cover too. The details go straight to the screenshot, never to the cover first (user decision 2026-12-31: that swap distracts); it is read before the wall's covers, about 15 ms, and the picture before it stays until then (`games_hero.c`, `port_wait()`); the `port.json` files are read in one pass, once per rescan (`games_cover_port.c`). The focused one grown in its own shape with the bar under it. **PortMaster is the first tile**, its picture on a plain one; its details say what it is for (hint `A open · Y options · B back`). Details of a port: a plain card, `Port`, and at the bottom `play time` (`none`) and `last played` (`not yet`). `X` is favorite, as everywhere; `X` on the shelf's Ports tile still opens PortMaster. A port in Favorites starts from there; after a port the cursor is on the same tile again (Recents: on the first one, it is the newest).

**Getting PortMaster** (`games_ports_page.c`; shown when there is neither PortMaster nor a port, while it downloads, after a failure, and with `X` on the shelf): the picture, a title, one sentence, one key. While it downloads: the bar right under the title, `10.3 of 24.6 MB`, `You can leave this page`, no key on the page; A asks once (`Stop the download?`), stopping is not a failure. When it is done the wall with the PortMaster tile is there automatically. A failure says which one, and what to do: `No Wi-Fi`, `No internet`, `Download failed`, `Broken download`, `Download interrupted` (all: try again, or copy PortMaster.zip to the updates folder on the card), `No room on the card` (under 100 MB free), `Can't write to the card`. B on a failure hides it for good; with ports on the card their wall is behind it. The words come from the installer's messages: `scripts/test-ports.sh` checks that they still match.

**BIOS files for all games** (since 2026-12-26 the second tab of **Emulation settings**, a full page and no longer a sheet; `Y` › `BIOS files` opens it, under `This system` with the files of that system on screen; before that a sheet called bios check; on every shelf and wall, user decision 2026-12-13): a bottom sheet listing **every system that uses bios files, whether or not it has games**, so the card can be prepared in one go. Title `bios check` with `<n> of <m> systems ready`; one row per system: its pixel badge, the system name, and on the right `ready` (green ink; also when only optional files are absent: the built-in bios runs), or a yellow chip `<n> missing` / `doesn't match`. Problems sort first (missing, then doesn't match), then ready. A opens that system's needs-a-bios sheet below (all its files, optional ones included); B there comes back to the list. Footnote `copy files to sd1/bios/ · names must match exactly`. Statuses are computed once when the list opens (stat + cached MD5; `games_bios_all.c`).

**Needs a bios** sheet (A on a game whose required bios is missing, Y › `bios files`, and A in bios check): veil + panel (800 wide, radius 32, 2 px control edge), the system's cartridge tilted −5° with a yellow `needs a bios` sticker, `<system> bios`, a subhead (opened by A on a game: `this game can't start without:` when a required file is missing, `found, but not a known copy:` when it doesn't match; from Y › bios files or bios check: `expected on the card:`), then a white list: the bios folder (`sd1/bios/`, `folder found` in green ink or a yellow `not there yet` chip) and each expected file (`found` in green ink, `not there yet` / `doesn't match` as a yellow chip). Groups where any one file will do say `any one of these:`; CD-only or `.fds`-only groups say so; Y › bios files also lists optional files under `optional: the built-in bios runs most games`; an absent optional file reads a muted `not added` (no yellow chip: nothing is wrong). Footnote: `names must match exactly · zip stays zipped` (zip part only when a zip is expected). **B closes** (back to the bios check list when opened from it); when the core can run without it (HLE) or the file is there but doesn't match, A = `start anyway` (hint `A start anyway · B close`). After `start anyway` on a file that doesn't match, later launches of that system skip the sheet for the rest of the session (until the next rescan, `games_bios_accept_bad()`); the stickers still warn. Modern UI's launch dialog says the problem once: title `bios file doesn't match` / `bios file missing`, body `<file> is not a known copy, so the game may not work. …` / `this game needs <files>. …`, `folder: SD1/bios`.

**Arcade samples** (FBNeo `fbneo` / `arcade`, MAME 2003-Plus `mame`): an optional folder row in bios check and Y › bios files, `optional: sound samples` with the folder the core reads (`<bios>/fbneo/samples/`, `<bios>/mame2003-plus/samples/`), `found` or a muted `not added`, footnote `For a few classic games · zip stays zipped`. It never blocks a launch and never makes a `needs a bios` sticker; those systems read `ready` in bios check. Neo Geo, CPS1 and CPS3 use no samples and CPS2 only for one fan-made mix (checked in FBNeo's drivers, 2026-12-27), so they get no row.

**Empty states:** no games at all → only the Ports tile, with `no games yet` and how to copy games beside it; recents and favorites: `docs/empty-states.md` §4.7.

**Performance:** labels, mats, stickers and tilts are baked once per size / colours / theme (`games_look*.c`, `games_cell.c`, LRU caches freed with the wall) and copied per frame, rounded corners in three parts so only the corner bands blend (`games_corner_copy()`); covers stay in `games_cover`'s 32-entry LRU (each now remembers its art box for the contain fit). Nothing polls: bios status is stat-ed when the app opens, the save index once per rescan.

### 1.1c Modern UI games screen (approved 2026-12-23)

One screen in three zones (`games_wall_mod.c`, `games_rail.c`), no shelf and no tab strip. Text floor 16 px, no patterns, focus = the inverse plate in the rail, a grown cover with a bar under it on the wall; a focused port grows over its neighbours with the focus bar under it (`kb_pic_rect`, `kb_focus_bar`).

- **Systems rail** (x 24, w 236, ten rows of 56, pitch 60, edge scrolling with chevrons): name, count, and a yellow marker on a system that cannot start its games. Left from the first column, or in a list, enters it; Up / Down changes the system and the games follow when the focus rests; A or Right goes back to the games. Hint `A games · Y options · B home`, meta `7 / 25`.
- **Header** (centre y 102): system name, `40 games`, a yellow chip with the reason when blocked, `L2 R2 letter`; the letter strip replaces it.
- **Games** (x 284, w 716, y 132 to 488, ports to 536): recents rows 84 / pitch 90, list rows 56 / 58, covers with 16 / 12 gaps and no captions: square 5 × 130 × 130, wide 4 × 167 × 119, tall 6 × 106 × 151, slim 6 × 106 × 186, ports 5 × 130 × 186 with PortMaster first. The focused cover grows with a bar under it, without a title (§1.1b); a normal cell while the rail has the focus.
- **Info strip** (y 498, h 200, neutral `surface`): the cover whole in 176 × 176 at the left (no cover: the system's picture); the title, `system · genre · year`, `by <maker>`, a line of facts and the yellow chip; the spot, 176 × 132, at the right. Ports keep their covers on the wall: words only, y 546, h 152.

### 1.2 Emulator Selection — Per-Console & Per-Game (Requirements §6.3.1)

Users select emulators without editing config files or command lines. PocketOS ALWAYS resolves and displays the **effective emulator** using strict precedence:

1. **Explicit Per-Game Emulator Override** (`Game override` badge)
2. **Per-Console / Platform Default Emulator** (`Console default` badge)
3. **Global Recommended Platform Policy** (`Recommended` badge)
4. **Validated System Fallback** (if available; if no valid emulator exists, render an actionable setup/error card — never silently launch an unrelated emulator).

#### Console Settings → Default Emulator (`‹ Games / <Console> / Emulator`)
- **Entry:** Focus `[Console Settings]` pill (or press `START`) on a console page → `Default Emulator`.
- **Header Banner (`56 px`):** Displays current effective default (e.g., `Current Default: mGBA (Recommended)`) and explicit override count (`2 games use a custom override`).
- **Emulator List (`72 px` rows, `12 px` gap):**
  - By default, shows **only installed, validated emulators/cores** declaring support for that platform.
  - Each row displays: Friendly Name (`20 px` Bold), Core Type & Version (`libretro · v0.10.3`, `16 px` `muted`), Install/Health & Compatibility status badge (`Valid`, `BIOS Missing` in `warn`), and plain-language description (`16 px` `muted`, e.g., `Best overall accuracy and save-state reliability`).
  - Exactly one validated option carries the **`Recommended`** badge with an evidence-backed reason (`Best compatibility`, `Best performance`, or `Default supported`).
- **Footer / Secondary Actions (`52 px` focusable pills):**
  - `[Use This Emulator]` (`A` on focused row) · `[Use Recommended]` · `[Manage Emulators]` · hidden/secondary toggle `[Show incompatible/experimental]` (Off by default; when toggled On, reveals experimental/incompatible options with explicit `warn` risk badge).
- **Non-Destructive Scope Rule:** Changing a console's default emulator updates all games on that console that inherit the console default and **MUST NOT** overwrite explicit per-game emulator selections or per-game configuration profiles.

#### Game Settings → Emulator Override (`‹ Games / <Game> / Game Settings`)
- Accessible via `X` on any game card (`72 px` rows):
  1. **Launch Game** (or **Resume Game** ONLY when a valid compatible save state exists) — `accent` primary row.
  2. **Emulator** — shows resolved emulator + source badge (`Game override` / `Console default` / `Recommended`) + BIOS health status. Pressing `A` opens the per-game Emulator picker with **`[Use Console Default]`** to clear an override.
  3. **Beginner-Friendly Game Settings** — opens the normalized settings page (§1.3).
  4. **Save States** — Save State Manager (`Slot 0–9` + `Auto`, thumbnail, timestamp, core version label, `[Load]` / `[Delete]`).
  5. **Background Music Policy** — `Global Policy` / `Mix` / `Duck` / `Pause`.
  6. **Advanced Emulator Settings** *(hidden unless globally enabled in `Settings → Gaming → Emulator Settings Visibility`)*.
  7. **Native RetroArch Settings (Expert)** *(hidden unless RetroArch core AND Expert toggle enabled globally)*.
  8. **Toggle Favorite · Game Info & Artwork · Hide Game** (never deletes ROM).
- **Safety & Compatibility Guards:**
  - Changing a game's emulator **NEVER** deletes saves, save states, BIOS files, controller mappings, or activity history.
  - If existing save states may be incompatible with the newly selected core, PocketOS displays a **Pre-Launch Compatibility Warning Modal** (`640 × 320 px`, original data preserved untouched) before launching.
  - Validates required BIOS and runtime dependencies before launch and reports actionable missing requirements (e.g., `Missing scph5501.bin in SD1/BIOS/`).
  - If changed while a game session is suspended, labels the change **`Restart required`** and applies on next launch.

### 1.3 Beginner-Friendly Emulator Settings & Save-Scope Prompt (Requirements §6.3.2, §6.3.3, §6.3.6)

Every supported emulator exposes a single concise, normalized, controller-first settings page generated from the emulator adapter's machine-readable **capability schema**. Unsupported options are omitted completely (never shown as broken or decorative controls).

- **Standard Entry Points:** **Console Settings**, **Game Settings**, and **In-Game Quick Settings** (§1.5).
- **Layout (`960 × 596 px`):**
  - **Category Pill Strip (`48 px`, `L1/R1`):** `Graphics` · `Performance` · `Controls` · `Audio` · `Gameplay`.
  - **One-Tap Picture Profiles Strip (`48 px`, shown in `Graphics` tab):** `Original` · `Crisp Pixels` · `Handheld LCD` · `CRT`. Selecting a profile previews the exact settings it will change and never overwrites unrelated user settings.
  - **Setting Rows (`72 px`, `12 px` gap):** Each row displays Friendly Label (`20 px` Bold), plain-language description (`16 px` `muted`), current value pill (`18 px` Bold), **Scope/Inheritance badge** (`Inherited from Console` or `Custom for This Game`, `16 px`), and **Apply-Timing badge** (`Applies immediately` or `Restart required`, `16 px`).

| Category | User-Facing Control | Friendly Options & Required Behavior |
| :--- | :--- | :--- |
| **Graphics** | `Rendering Resolution` | `Original / Native`, `2×`, `3×`, `4×` (when supported). Explicitly labeled as internal rendering scale — distinct from the Brick Pro's physical `1024×768` display. |
| **Graphics** | `Aspect Ratio` | `System Default`, `Platform Native`, `4:3`, `16:9`, `Stretch` (only meaningful supported options). |
| **Graphics** | `Screen Scaling` | `Fit`, `Integer Scaling`, `Crop`, `Stretch` — explains distortion/cropping trade-offs before applying. |
| **Graphics** | `Image Filter` | `Sharp (Nearest)`, `Smooth (Bilinear)` (or core-supported equivalents). |
| **Graphics** | `Shader Preset` | Curated visual names: `Off`, `Handheld LCD`, `CRT`, `Scanlines`, `Sharp` (never raw `.glslp` filenames). |
| **Graphics** | `Shader Preview` | Live split/full preview with `[Preview]`, `[Apply]`, `[Cancel]`, and one-action `[Restore Recommended]`, plus performance/battery impact badge where known. |
| **Performance** | `Performance Preset` | `Battery Saver`, `Balanced`, `Performance` — explains thermal/battery trade-offs without promising unvalidated FPS. |
| **Performance** | `Frame Rate / VSync` | Safe default + simple supported choices only; advanced timing options remain hidden by default. |
| **Controls** | `Controller Layout` | Standard platform layouts + per-game mapping profiles with live visual button preview. |
| **Controls** | `Rumble` | `Off` / `On` (or intensity levels where core + `gpio227` haptic motor support it). |
| **Audio** | `Game Audio Volume` | Adjusts the isolated game audio stream via OS Audio Service (see 3-Channel Mixer in §1.5). |
| **Gameplay** | `Rewind / Fast-Forward` | Simple toggles or speed multipliers (`2×` / `4×`) only when safe for the selected core. |
| **Gameplay** | `Save / Load Behavior` | Save states & autosave policy toggles without exposing raw file paths or core internals. |

- **Per-Setting Sparse Inheritance Precedence:**
  1. `Per-Game Override` (sparse overlay storing only explicitly changed keys) →
  2. `Per-Console Profile` →
  3. `Global Gaming Defaults` →
  4. `Validated Core Default` →
  5. `OS-Shipped Safe Fallback`.
  - If a chosen filter/resolution is unsupported by hardware/core, retain the previous valid value and show an explanatory toast.
- **Save-Scope Prompt Modal (`640 × 400 px` Centered Modal):**
  - Shown whenever saving changes from an ambiguous context (e.g., Game Settings or In-Game Quick Settings). Displays a concise summary of modified settings and **4 focusable choices**:
    1. **`This Game Only`** *(default focus from Game Settings)* — saves sparse overrides for the current game.
    2. **`All Games on This Console`** *(default focus from Console Settings)* — updates the console profile; explicit per-game overrides remain untouched.
    3. **`Only for This Session`** — temporary; discarded automatically when the game session ends.
    4. **`Cancel`** (`B` shortcut) — discards pending changes.
- **Reset & Schema Migration Actions:**
  - `Reset This Game to Console Defaults` (clears only this game's overrides), `Reset Console to Global Defaults` (clears only console profile), and `Restore Recommended` (preserves unrelated settings and **never** touches save states).
  - On emulator/core updates, unknown or deprecated options are saved in a recoverable migration backup, safely ignored at runtime, and surfaced via a non-blocking warning banner.

### 1.4 Advanced Emulator Settings & Native RetroArch Settings (Expert — Hidden by Default) (Requirements §5.6.1, §6.3.4, §6.3.5)

Both surfaces are **OFF and completely hidden by default** on fresh installations and after factory reset. Visibility is controlled solely by `Settings → Gaming → Emulator Settings Visibility` (Chapter 3 §1.2). Hiding either toggle **never** resets, deletes, or alters previously saved values.

1. **Advanced Emulator Settings (`Show Advanced Emulator Settings` = On):**
   - OS-curated advanced surface (separate from raw RetroArch) exposing supported controls only: custom internal scale, custom aspect/crop/overscan/viewport, integer/PAR overrides, VSync/frame pacing/frame delay/frame limit/permitted frame-skip, threaded video/renderer, shader chains & parameters, run-ahead/rewind buffer/latency, audio latency/buffer/sync, analog deadzone/sensitivity/turbo, and schema-declared core options.
   - Every option displays plain-language description, supported range, current effective value, inheritance source, restart requirement, and a `[Reset]` action.
   - **Hard Safety Guard:** Never exposes controls that can disable essential OS input, reserved hotkeys, thermal/filesystem protections, or recovery behavior.
2. **Native RetroArch Settings (Expert) (`Show Native RetroArch Settings (Expert)` = On — requires Advanced enabled first):**
   - Rendered **ONLY for RetroArch cores** (never for standalone/non-RetroArch emulators).
   - **First-Entry Risk Warning Modal (`680 × 420 px`, default focus on `[Cancel]`):** Plain-language warning that raw RetroArch changes can affect compatibility, performance, controller mappings, audio/video output, core behavior, and game launch reliability.
   - **Separate Config Layer & Recovery:** Native RetroArch config is stored as a separate layer from OS beginner/advanced profiles (the OS never silently overwrites native config on every launch). Always provides three explicit recovery actions:
     - **`Back Up RetroArch Configuration`**
     - **`Restore Previous Configuration`**
     - **`Reset RetroArch Settings to Recommended`** (safe-mode recovery without factory reset).
   - **OS Hotkey Ownership:** Reserved OS chords (`MENU`, `Power`, `Vol +/-`, `FN` switch, safety chords) remain permanently OS-owned and can **never** be stolen or duplicated by RetroArch.

### 1.5 In-Game Quick Settings & Three-Channel Audio Mixer (Requirements §6.7.1 & §6.8)

**Game code (2026-12-26):** under the title the menu shows the console and the maker's code of the game, `PlayStation · SLUS-00594` (`games_code.c`). A long console name gives way to its short tag, the code is never cut. Games without a code show only the console.

- **Launch effect (2026-12-27, `games_open.c`):** A: the cover moves from the panel to the middle while the page goes dark, its name under it; dots after 450 ms of waiting; the first picture fades in. Reduced motion fades only, motion off shows the cover at once. From Recents a game that continues has no cover step: its picture grows over the whole screen and becomes the game. The game and its sound stand still until the fade is over.
- **Leaving a game (user decision 2026-12-27, `games_open.c` "leaving"):** the launch effect backwards. From the library the game fades back into its cover (200 ms), it is saved and closed behind that, then the cover goes back to its place while the page comes up (240 ms). After Switch game the library stands on the game that is left, in favorites or its own system (`games_browse_follow()`); Recents and Play Time stay as they are. From Recents the game's screen steps back into its card, then the rest of the reel comes up. An old television switching off was built first and was too harsh. Reduced motion only fades, motion off closes at once. Not when a game is switched (its own opening) or the handheld powers off. `POCKETOS_LEAVE_AT=<ms>` holds a moment in snapshot mode, from 1000 on after the page is there.
- **Keeping the spot says nothing (user decision 2026-12-27):** no message when the auto save is written on leaving, nor when it is loaded at the start; only a save that fails, or can't be loaded, is reported.
- **Launch Handoff:** Saves exact Games library cursor + scroll offset, validates executable & required BIOS (actionable error modal if missing — never silent black screen), applies Music audio-focus policy (`Mix`/`Duck`/`Pause`), and hands display to emulator.
- **In-Game Overlay (`MENU` button while playing — `840 × 640 px` Centered Modal over Paused/Active Frame):**
  - Fast, 100% controller-first Quick Settings surface without exiting the game or opening the full Settings app. Uses friendly labels, numeric values, and `Applies immediately` / `Restart required` tags (no raw core jargon by default).
  - **Pause menu as built (redesigned 2026-12-26: a short list, one media card; same items in Console and Modern UI).** `games_pause.c` (actions, hints, partial frames), `games_pause_nav.c` (focus map), `games_pause_list.c` (rows), `games_pause_ui.c` (stage, card box), `domains/media/media_card.c` (the media card, shared with the Control Center), `media_quick.c` (the music list, in the drawer).
    - **Layout:** the drawer on the left (Modern 448 px panel, Console 518 px), header = the game title over the system's name. Right: the paused game, unframed, and under it the **media card**. Above the picture, at its right end: clock and battery (`status()` in `games_pause_ui.c`, on every page but the full-screen cheats; its own partial rect, drawn again only when the minute or the level changes). No help text beside the list: a row's name and value say it, the hint bar names the keys. Icons stand bare in one column.
    - **Page 1:** **`resume`** (the one primary key, first focus) · **`save state`** | **`load state`** · `change disc` (multi-disc games only) · **`fast forward`** (`3x`, `on · 3x`) · **`game options`** › · **`switch game`** › · on the drawer's floor **`reset game`** | **`quit game`** side by side (first focus: quit) (2026-12-26).
    - **Switch game (user decision 2026-12-27, `games_switch.c`):** PortMaster games are not in it, only in Recents (user decision 2026-12-29: nothing leads back from one). the reel of Recents over the paused game: it opens on the running game ("Playing now", `A` goes back to it; user decision 2026-12-27), the one played before it is next. **Every game keeps its place while you switch** (user decision 2026-12-27): after `Right`, `A` the reel opens on the second card with the first game on its left, so `Left`, `A` goes back. A game started from the library or Recents makes a new order, played last first. Opened with the side button, the game's own screen steps back and becomes the middle card (260 ms, bezel and look included; user decision 2026-12-27: no sliding in); from the in-game menu it just stands there. Other cards and the game's own save wait until it stands. `POCKETOS_BACK_AT=<percent>` holds a moment in snapshot mode. The spot is saved first and the game is only closed once the save is on the card: when that fails the game stays and a message says why. Without auto saves (switched off, or an emulator that has none) it asks once more. Not there in a run with one fixed core; "No other game to switch to" when there is none.
    - **Page 2, `game options`:** `game volume` · `display & sound` · `cheats` · `core options` (the core's name, or `2 changed`) · `mark as finished`. `B` goes back to page 1 on `game options`; a sub-view opened from here comes back here.
    - Quit and reset are red and take `A` twice: the first turns the row into `press a again to quit` / `… to reset`, hint `A save and quit · B keep playing` (`quit` when the auto save is off); `B` or a move disarms. Everything fits at 100, 115 and 130 % text; a multi-disc game at 130 % scrolls. MENU resumes from everywhere.
    - **Media card:** cover, title, artist, position bar, then **`L1` previous · `X` play / pause · `R1` next** as keys that carry their button, and a quiet line `L2 R2` music volume · `Y` music list. The same card, keys and states as in the Control Center (chapter 3 §2.1); never focused, one press acts at once from every row of both pages and inside the music list. Nothing loaded: `nothing playing` and `X pick music`. A current video counts as nothing loaded (a game and a video never play together). Its bar moves only with the status poll that already runs while music plays (2 a second); with music paused nothing redraws.
    - **One rule for the buttons:** where the card is on screen its buttons are media. Save / load slots, display & sound, core options and cheats have no card, and there `X`, `Y`, `L2` / `R2` belong to the page (delete, default, reset all, page). `MENU` + `R1` / `L2` / `R2` run the music there too.
    - **Moving:** Up / Down walk the page and wrap (`save state` | `load state` are one stop, the half last used), Left / Right step between those two or change the value of `change disc`, `fast forward` and `game volume`. The position is forgotten when the menu opens.
    - **Rows that lead nowhere** (`load state` with no saves, `cheats` and `core options` the emulator lacks): dim, no chevron, still focusable; `A` toasts why (`nothing saved yet`, `this emulator can't use cheats`, `this emulator has no options to change`). The save grid has no `auto` cell (the auto slot is written on quit); the load grid lists only what there is: quick saves (newest first), `before reset`, `auto`, slots 1 to 5, `before cheats`, `skipped save`. In both grids **X deletes** the focused save state, pressed twice (hint `X delete · B keep`); A loads or overwrites (overwrite also twice). Y is never a delete key (user decision D1, 2026-12-13).
    - **Quick saves (user decision 2026-12-26, "mimic knulli, unlimited"; `games_hotkeys.c`, `games_state.c`):** `MENU` + `Y` always writes a new file `<rom>.state<N>` (N from 6, one above the highest) and never writes over one; a second press within 2 s is the same save. `MENU` + `X` twice loads the newest, which is the highest number, never the clock. `MENU` + `Up` / `Down` do nothing. Slots 1 to 5 are written only from the menu. Toasts: `quick saved`, `card full · not saved`, `this game can't save states`.
    - **Reset keeps the spot:** from the menu or `MENU` + `A`, both twice. The game stands still while the spot is written to `before reset` (`<rom>.state.reset`), then it resets (`game reset · last spot kept`). If that can't be written nothing is reset; resetting again within 15 s goes on without it. A second reset within a minute of play keeps the first spot.
    - **Rewind (user decision 2026-12-26; `games_rewind.c`):** on by default, only NES, SNES, Mega Drive / Genesis (added the same day), GB, GBC and GBA. `MENU` + `Left` stops the game and shows the last three minutes or so: the chosen moment large, the others in a strip under it (the chosen one larger with a bar, how long ago above it), starting at now. `Left` / `Right` step, `L1` / `R1` five at a time, `A` plays on from there (what came after is dropped), `B` goes back to now and has changed nothing: the strip shows kept pictures, the game itself is only touched by `A`. In memory only, gone when the game is left. Test: `scripts/test-rewind.sh`.
    - **Save states** (since 2026-12-26 the first tab of **Emulation settings**; `X` changes biggest first / last played first, which were its tabs) (fourth tile on the games shelf, Modern: fourth rail entry; user decision 2026-12-26, before that a Home tile; `DOMAIN_SAVES`; `saves_app.c` buttons, `saves_scan.c` reads and deletes on a worker, `saves_draw.c`, `saves_sheet.c`; mock `docs/save-states-mock.html`): games by size or last played, the total and the room left (`the card is almost full` under 512 MB), one game's saves as pictures. `A` play from here (the automatic save is kept as `skipped save`), `X` twice deletes one, `Y` cleans up quick saves only. The card is read when the app opens, never in the background. Test: `scripts/test-saves.sh`.
    - **`continue where you left off?`** (settings › games & apps › carry on where you left off = ask me, when the game has an auto save): keys `continue` (default) and `start fresh`. **B cancels the launch**: the core is unloaded without writing the auto save and the wall comes back with the cursor kept (hint `A select · ◀▶ move · B cancel`, user decision D5, 2026-12-13).
    - **Start fresh** (user request 2026-12-23; Y on a game, or `start fresh` in the prompt above): starts without the auto save, toast `started fresh. your last spot is in load state`. Quitting then moves the old auto save (and its picture) to one extra slot, `skipped save` (`<rom>.state.fresh`, `GST_FRESH`), before writing the new one; the next fresh start replaces it. Loading `auto` during the session cancels that. An auto save that cannot be loaded at launch is kept the same way. Battery saves and the numbered slots are untouched.
    - **Display sub-view** (`display & sound`): rows `picture` (`sharp` / `lcd grid` / `scanlines` / `game boy green` / `soft` / `dot matrix` / `rgb lcd` / `fine lcd` / `gentle lcd`), `shape` (`original` / `fill the screen` / `whole pixels`), `bezel` (`on` / `off`, only for a system that has one), `sound filter` (`off` / `light` / `strong`; heard after resuming, the game is silent while paused), `reset` (back to the look and sound the system starts with). **The game boys start with their own screens** (user decision 2026-12-23): GB, GBC and GBA all `gentle lcd` (clean pixels under a faint grey grid, no colour stripes; it replaced `dot matrix` / `rgb lcd` / `fine lcd` as the start look because those were too harsh for the eyes, which stay as choices), GB in the first Game Boy's green (a coloured picture keeps its colours), each in its bezel; every other system starts `sharp`. A choice saved earlier wins. The looks are the shaders `dot`, `lcd-grid-v2` and `lcd3x` worked out on the CPU (`retroarch_lcd.c`); bezels are `frontend/assets/bezels/<folder>.png` (`retroarch_bezel.c`), replaceable with `<SD1>/.pocketos/bezels/<folder>.png` (1024 × 768 with a see-through opening). `fill the screen` leaves no room for the bezel. **Picture and shape are kept per system** (user decision D10, 2026-12-13): every change is written to `<prefs dir>/game-display.tsv` (`folder<TAB>shader<TAB>aspect<TAB>bezel<TAB>sound filter`, `games_fx_sys.c`) and the system's line is read when one of its games starts (none: sharp / original). Help lines in plain words (`square, sharp pixels, as the game drew them.`). Hints: one verb per action (`A open` on rows that open something, `A select` in sheets).
    - **`fast forward`** (user request 2026-12-23, replaces the older rule that it had no row; `games_ff.c`): Left / Right set the speed, **2x, 3x or 4x** (no wrap; **3x** unless changed; one speed for every game, kept in `settings.conf` `game_ff_speed`). Holding `MENU` + `Right` in the game runs at that speed until Right is let go. `A` on the row leaves it on and goes back to the game (toast `fast forward 3x · To stop fast forward, press MENU + Right`); the row then reads `on · 3x`, and `A` there or `MENU` + `Right` in the game switches it off (`fast forward off`). It also ends when the game is quit, and never carries over to the next one. The pause menu and rewind hold it, then it goes on; saving, loading and resetting leave it alone. The game's own sound is off while it runs, music plays on at its normal speed. **Mark** in the game, top right: two chevrons and the speed, `3x`; when a game is too heavy to reach it, the speed it does reach (measured each second, in half steps, `2.5x`).
    - **`core options`** (`games_core_opts.c`; user request 2026-12-23: every option can go back to its default): one row per option, its name over a stepper, `2 of 12` in the header. An option that is not at its default says **`changed`** beside its name (accent text). Under the game picture: the focused option's whole name and `default: off. x puts it back.` or `this is the default.` **Buttons:** Left / Right (or `A`) change, **`X` puts the focused option back to its default** (shown in the hint bar as `X default` only when it is changed), **`Y` reset all**, `L2` / `R2` page, `B` back. **`reset all`** `3 changed` is a row that stands under the list and never scrolls away (Up from the first option lands on it); `Y` goes straight to it. It always asks once more: the row turns into the red key `press a to reset 3 options`, `A` resets, `B` or a move keeps, and the focus returns to the option it came from. With nothing changed it is dim and `X` / `Y` do nothing. The music buttons do not work in this view. Options last until the game is quit; they are not saved.
    - **Speed (GM-15):** the drawer's focus plate is drawn in list space (`kb_focus_slide_dy` with the scroll offset), so it rides the scrolling list instead of chasing it; a move that lands while the plate or the scroll is still gliding (a held D-pad) or a wrap jumps instead of chaining springs (`gui_slide_hold`, also in the sub-views and the cheats lists); the stage right of the drawer (backdrop, frame, scaled game) is baked once per open into a texture and copied (the display sub-view draws it live); only the drawer's own area is filled; slot stats and the cheat match run after the first drawer frame. **Partial frames** (`games_pause_damage`): a press redraws the drawer (the focus lives only there), plus the media card when `media_card_sig()` changed, plus the hint bar when its text did.
    - **`change disc`** (multi-disc games only, on page 1; hidden when the core reports one disc): value `disc 1 of 3`, Left / Right pick (blue when another disc is picked), A swaps and resumes (`disc 2 is in`). Console icon: the swap arrows. Details: `docs/libretro-cores.md` "Multi-disc games".
    - **Values:** one right-aligned column; rows that open something end in a chevron; `change disc`, `fast forward` and `game volume` are steppers whose chevrons appear only while focused (Left / Right step 5 %). The title always wins over the value.
    - **Music list (`Y`; `GMENU_MUSIC`, drawn by `media_quick.c` in the drawer while the card stays on the right):** four lists, changed with Left / Right: **`up next`** (the queue, the playing item marked; opens here when a song is loaded), **`playlists`** (liked songs when it has any, then the saved playlists), **`albums`**, **`songs`**. Up / Down move; `A` on a song plays it from that list (in `up next` it jumps there; the song already playing just keeps playing, a paused one plays on), `A` on a playlist or an album opens it and `B` steps back to the lists; `B` on the lists or `Y` closes the list back to the game items; `MENU` resumes the game from anywhere. `X`, `L1` / `R1`, `L2` / `R2` keep their job inside the list. Video items of a mixed queue or playlist are dim (`videos play in the video app`). Empty states: `nothing is lined up`, `no playlists yet`, `no music on the card`, `music isn't available`. The lists are built on open, on a list change and when the daemon reports a change, never per frame; their memory is freed when the list closes, the menu reopens or the game quits. Hint bar: `[A] Play / Open  [</>] List  [B] Back  [SELECT] Music App`. **`SELECT` opens the full Music app** (`DOMAIN_MEDIA`, music tab) pushed on the shell back stack over the paused game, for everything the list does not do (folders, artists, playlist editing, options, equaliser): **Now Playing** when a song is loaded, otherwise the **music library**. The game stays loaded and paused (core not ticked, so game audio stays paused; the direct framebuffer path stays off). **`B` from the library (or `SELECT` on Now Playing) pops back to the pause drawer**, still on the music list; from there `B`, then `B` / `MENU` / `resume` go back into play. `MENU` inside the Music app opens the Control Center; `HOME` goes Home with the game still loaded (toast `game paused · open games to go back`), and the app switcher / Games key bring the drawer back. While a game is loaded, video items in a mixed queue are skipped (the music goes on).
    - **While the game runs (menu closed), 2026-12-23:** `MENU` + `R1` play / pause, `MENU` + `L2` previous song, `MENU` + `R2` next song. These are the system-wide music chords (`docs/ux/03-system-flows-and-states.md` §2a; `shell/shell_music.c`; chord table in `docs/brick-pro-hardware.md`), so they are the same on every other screen. Each shows a toast that names the song (`next · Lantern Light`, `paused · …`); `this is the last song`, `nothing playing. press menu, then x` and `the music service isn't answering` are the edge cases. `MENU` + `L1` stays screenshot, which is why previous / next are on the triggers there.
    - **Music volume** (`L2` / `R2`, shown on the card) — the Music channel of the mixer below (`100%` / `85%` / `muted`; there is no `follow master` value); without a song they do nothing. Remembered (user decision 2026-12-12): music and game volume both default to 100 % and keep whatever the user sets, across games and restarts (`settings.conf` `music_volume`, `game_volume`). **`game volume`** — a stepper only: Left / Right step the game channel, A does nothing (the `audio mix` sub-view with all three channels was removed, user decision D11, 2026-12-13; master volume stays on the hardware keys).
  - **Zone 1 — Three-Channel Audio Mixer (Always Visible, 3 × `68 px` Independent Slider Rows):**

| Channel | Controls | Default & Persistence Contract | Disabled / Edge Behavior |
| :--- | :--- | :--- | :--- |
| **Master Volume** | Overall handheld output ceiling (all local streams: game, music, system). | **Global & persistent.** Hardware `Vol +/-` buttons ALWAYS adjust Master Volume by default (never silently adjust Music or Game). | Scales Music and Game proportionally while preserving their relative gains; prevents clipping/gain stacking. |
| **Music Volume** | Active Music Player stream relative to Master (`0%` = mute music only, `100%` = full relative level). | **Temporary game-session override**, defaulting to **`Follow Master`** on every game launch. **Auto-cleared** back to `Follow Master` on normal exit, crash, forced kill, or shutdown — never leaks outside the game or into the next game. | When no music is playing, row **remains visible but disabled** with explicit subtitle **`Start music to adjust`** (never alters the next unrelated music session). |
| **Game Volume** | Isolated active emulator audio stream relative to Master (`0%` = mute game only, `100%` = full relative level). | Defaults to `100%` of Master (session-only unless explicitly saved). Press `X` (`[Save Scope]`) on this row to save to **`This Game Only`** or **`All Games on This Console`** via the **Save-Scope Prompt**. | If the emulator backend cannot isolate game audio, row shows visibly unavailable state with plain-language explanation (never a dead/fake slider). |

  - **Game Boy sound (user decision 2026-12-23):** `gb` and `gbc` games start with the `light` sound filter because their raw square waves are harsh; other systems start with it `off`. `retroarch_tone.c`, second-order low-pass: `light` 8 kHz (about -1 dB at 4 kHz, -4 dB at 8 kHz), `strong` 4 kHz (-4 and -14 dB; too dull as the start). Set per system in the display sub-view.
  - **Mixer Readability & Independence Rules:** Changing one slider NEVER writes to another slider. Every row shows both numeric `%` / mode text (`Follow Master`, `75%`, `Muted`) and a visual bar so state is readable without relying on color alone.
  - **Zone 2 — Quick Settings Menu (`64 px` scrollable rows):**
    - **`Resume Game`** *(default focus)*
    - **`Game Picture`** — quick access to `Rendering Resolution`, `Aspect Ratio`, `Screen Scaling`, and `Shader Preset` (with `Applies immediately` / `Restart required` tags & Save-Scope Prompt on save).
    - **`Performance`** — `Performance Preset` + safe game-specific quick options.
    - **`Controls`** — current controller profile & approved remapping shortcuts.
    - **`Save / Load`** — `Quick Save (Slot 0)`, `Quick Load (Slot 0)`, and `Save State Manager`.
    - **`Game Settings`** — opens Beginner-Friendly Emulator Settings (§1.3) for the current game.
    - **`Advanced Emulator Settings`** *(rendered ONLY when globally enabled)*.
    - **`Native RetroArch Settings (Expert)`** *(rendered ONLY for RetroArch cores AND when Expert toggle is globally enabled)*.
    - **`Screenshot`** · **`Restart Game`** *(confirm)* · **`Exit Game`** *(confirm)*.
  - **Game Exit & Audio Handoff:** Exiting (or crashing) tears down the game stream, **clears the Music Volume override back to `Follow Master`** before returning to the frontend, leaves the active music track/queue/shuffle/repeat/position untouched, and restores the exact Games library cursor.
  - **Hint Bar:** `[A] Select  [</>] Adjust Slider  [X] Save Scope  [B/MENU] Resume` | Right meta: `Mix · 3-Ch Audio`.

---

### 1.6 Turbo (user decision 2026-12-30, `docs/turbo-mock.html`)

- Hold **F1** and press a button (A, B, X, Y, L1, R1, also L2 / R2 where the console has them): it repeats automatically, without being held. Several buttons can repeat. The D-pad, Start and Select can't.
- **Speed** (user decision 2026-12-31): the first row of the Turbo page, Slow (6 presses a second), Normal (10, the usual one elsewhere too) or Fast (15). It is the one thing kept, for each game: `<SD1>/.pocketos/turbo.tsv`, a line only when it is not Normal. Which buttons repeat is never kept.
- **F1 alone** stops all of it; F1 + the same button stops that one. F1 alone never starts it. The press that goes with F1 is kept from the game.
- **Everything turbo says stands in the yellow mark at the top right, never in a note of its own** (user decision 2026-12-31): `TURBO  PRESS A BUTTON` while F1 is held, `TURBO A  TO STOP PRESS F1` for 3 seconds when it starts, then `TURBO A`; `TURBO OFF` for 1.5 seconds; `TURBO  HOLD F1 AND PRESS A BUTTON` after F1 alone with nothing on.
- Always visible: a yellow `TURBO A` mark at the top right (beside fast forward's), and the light of F1 blinks about 4 times a second in its own colour (not with lights off, a low battery or the screen off). When a repeating button is pressed all the same, the mark adds `TO STOP PRESS F1` for 3 seconds: a forgotten turbo must not look like a bug.
- In-game menu: "F1 Stop turbo" above the picture while it is on, and Game options › Turbo with the speed and a switch for each button. It waits in the menu and goes on after it, after rewind, a loaded state and the screen off; reset, quit and another game end it.
- Settings › Buttons › Shortcuts › Turbo key: F1, F2 or Off. A key that has another job there reads as Off.
- Not in PortMaster games and not in the user's own PICO-8. The hidden turbo of the emulators on X / Y (GB, GBC, GBA, NES, FDS) is off: those pads have two buttons.

## 2. Photos App (`‹ Photos`)

### 2.1 Photo Gallery Grid

- **Filter Pill Strip (`48 px`, `L1/R1`):** `All`, `Albums`, `Shots` (Screenshots), `Favorites` (count right-aligned, e.g., `148 photos`).
  - `Albums` opens Level 2 folder/album grid (`B` returns to Albums).
- **3×2 Thumbnail Grid (`306 × 254 px` cards):**
  - Art box (`282 × 158 px`): Aspect-cropped thumbnail + format badge (`JPG`, `PNG`, `SHOT`, `GIF`).
  - Title (`20 px` Bold, `font_draw_ellipsis`) + Date/Album subtitle (`16 px` `muted`).
- **Button Map:**
  - `A`: Open focused photo in **Fullscreen Photo Viewer**.
  - `X`: Start **Slideshow** from focused photo.
  - `Y`: Toggle Favorite.
  - `L1`/`R1`: Switch tab; `B`: Return to Home.
- **Hint Bar:** `[A] View  [X] Slideshow  [Y] Favorite  [B] Home` | Right meta: `SD1 / photos`.
- **Empty State:** `FULL` empty state: `PH_IMAGE` / `No photos found` / `Copy images to the Photos folder on SD1.` / `Open Files` pill.

- **As built (2026-12-23, library revamp; `photos_grid.c`, `photos_pump.c`, `photos_sheet.c`):** the library is a wall of pictures, not cards. No tabs and no file-name captions: each cell is the picture alone, cropped to the 4:3 cell (the screen's shape), Console UI 3 across at `308 × 231`, Modern UI 5 across at `180 × 135` (four rows). Thumbnails are made at the cell's own size and copied 1:1 (rounded corners are in the thumbnail, a picture with transparency is flattened on the viewer's canvas colour), so nothing is scaled per frame. One line above the wall names the focused item on the left and, on the right, its date and size (`23 dec 2026 · 66.9 kb`), `can't be shown · …` for a damaged file, or for an album what is inside (`2 albums · 9 photos`, `empty`). The path line (`sd1/photos`) and the `n photos · by name` line are gone; the hint bar's meta is the position (`3 / 31`, `· first 512` when the folder is cut). An album (a folder, or `screenshots`) is a cell with its first picture by name over a band with an icon and the name; an album with no picture shows the folder icon on the plate. The first picture and the counts come from one directory read per album tile in view (names only, capped at 4096 entries), on the decode worker, never for a network place. A file that can't be decoded is a plain tile that names itself. Rows glide (`MO_SCROLL`), the next row peeks in, focus is the kit's ring. **Keys are unchanged:** `A` view / open, `X` slideshow from the focused photo, `Y` options, `B` up / home / back.
- **Trash (user decision 2026-12-26; `photos_trash.c`, storage `core/trash.c` + `trash_age.c`, shared with Files):** `Y` › `Move to trash` on the wall and in the viewer, one press, `Moved to trash`; the viewer goes on with the next photo. `Y` › `Open trash` (or `Y` on an empty wall) shows the deleted pictures of both cards, newest first, with `Goes in 12 days`: `A` view, `X` put back, `Y` put back / delete for good / put all back / empty trash (for good always asks, cancel first; other deleted files stay). Albums are deleted in Files. **30 days:** checked when the UI starts, Photos opens and Files lists the cards; it needs two looks a day apart, so a wrong clock can't empty the trash; without a clock nothing goes, and something deleted without a date starts its 30 days when the date is known. Test: `scripts/test-trash.sh`.
- **`Y` on the wall (one sheet, named pairs):** `sort` `[by name] [by date]` and `slideshow` `[start slideshow] [every 5 s]` (`A` on the interval steps 3 / 5 / 10 / 30 s). While choosing a lock wallpaper it has only `sort`.

### 2.2 Fullscreen Photo Viewer (`1024 × 768` Edge-to-Edge)

- **Canvas:** `#0E0F11` (configurable Black / Neutral Gray / White matte) with EXIF auto-oriented image rendered via `SDL_Texture`.
- **Auto-Hiding HUD (`3.0 s` timeout, toggled by `A` or `START`):**
  - **Top Bar (`60 px`, dark scrim):** Filename (`20 px` Bold) · Counter (`23 / 148`, `18 px`) · Zoom level badge (`100%` / `200%`) · Favorite heart.
  - **Bottom Focusable Toolbar (`64 px`, dark scrim):**
    `[Prev]` · `[Next]` · `[Zoom In]` · `[Zoom Out]` · `[Fit/100%]` · `[Rotate 90°]` · `[Slideshow]` · `[Info]` · `[More]` (`Set Wallpaper`, `Delete` with confirm).
- **Direct Hardware Controls (Always Active; as built in `domains/photos/photos_viewer.c`):**
  - Zoom and step keys are the same in every viewer (user decision D2, 2026-12-13): `L2` / `R2` zoom out / in, `L1` / `R1` previous / next item.
  - `L1` / `R1`: Previous / Next photo, at any zoom (the next photo keeps the zoom level, centred; turn resets).
  - `L2` / `R2`: Zoom Out / Zoom In through the steps `Fit` → `150%` → `200%` → `300%` → `400%` of fit; `L2` at the first step returns to `Fit`.
  - D-pad: `Left` / `Right` always step to the previous / next photo, zoomed or not (user report 2026-12-13: with zoom carried over, panning first made them look dead). `Up` / `Down` **zoom in / out** (user decision, confirmed 2026-12-23), the same steps as `R2` / `L2`; they never pan. The left stick pans in any direction. Only while the `Y` sheet is open do they move between its keys.
  - `Left Hall Stick` (when zoomed `> Fit`): smooth, time-based pan clamped to the image bounds, speed proportional to deflection (20% dead zone). At `Fit` the stick does nothing, and frames run only while it is deflected (zero idle redraws once it is centred).
  - `X`: Turn 90° clockwise (the secondary action; view only, re-centres the pan; the file is never changed).
  - `A`: Toggle the **info panel** (name, counter, pixel size, file size, date taken or modified, zoom and turn; it lists the controls).
  - `Y`: **Photo options** panel over the foot of the picture (2026-12-13): `show info` / `hide info` and `lock wallpaper` (`info` focused; `Left`/`Right` choose, `A` OK, `B` or `Y` close; a running slideshow stops). `lock wallpaper` opens the crop editor (`shell/lock_wall.c`, the same one Files' `lock wallpaper` uses) for a picture on the card. A picture on a network place is only a temporary copy: the key is dimmed, the panel says `a picture on a server: copy it to the card to use it as the lock wallpaper.`, and `A` on it toasts `copy it to the card first`.
  - `B`: Stop a running slideshow first; otherwise exit the viewer.
  - `B`: Exit Fullscreen Viewer back to Gallery Grid (cursor synced to the last viewed photo).
- **Sources (as built):** the Photos library (`<SD1>/photos` and the screenshots folder), a picture opened in Files on the card (the viewer steps through that folder, `B` returns to Files), and a picture opened in Files on a network place (2026-12-12, `docs/network-places.md`). For a server the viewer opens at once on that folder's pictures in the order Files listed them (the counter matches); a picture still arriving shows `loading`, one that can't be fetched shows `can't load this photo` with the reason, and `Left`/`Right` step past it. The neighbours are fetched after the picture on screen. Server pictures are not added to Recent activity (their copy is temporary).
- **Slideshow Mode:** Auto-advances every `5 s` (configurable `3 s` / `5 s` / `10 s` / `30 s`), keeps background Music playing uninterrupted, hides HUD automatically, `A` pauses/resumes slideshow, `B` exits slideshow.
- **As built (2026-12-13, content audit):** the grid's next row peeks in under the last full one (its thumbnails are decoded too); a folder with more than 512 entries says `first 512 items` in the meta line. An empty folder has no options (`Y` does nothing, no `Y` hint). While choosing a lock wallpaper the options sheet has only `sort` (no slideshow keys). `B` reads `up` inside a folder, `home` at the top (`back` when another screen opened Photos). Viewer: `loading…`; a picture that can't be shown keeps a small `◂▸ photo · B back` panel; zoom and turn do nothing until a picture is on screen (no `0%` chip). A slideshow whose next picture is still decoding re-arms a 250 ms timer instead of waiting for an input that never comes.
- **As built (2026-12-23, library revamp):** `Y` in the viewer opens the same sheet form as the wall, at the foot of the picture with its own hint row: `slideshow` `[start slideshow] [every 5 s]` and `this photo` `[show info | hide info] [lock wallpaper]`. A slideshow can now be started (and its interval set) without going back to the wall. The focus starts on `start slideshow` (it was `show info`); the D-pad moves in both directions between the four keys. The server note and the dimmed `lock wallpaper` key are as before. The info panel writes sizes in lowercase (`66.9 kb`). The count chip, zoom chip, three-second hint panel, `loading…` and can't-be-shown states were reviewed and left as they were.

---

## 3. Reader App — Books, Manga & PDF (`‹ Reader`)

### 3.1 Reader Shelf Screen

**File type (2026-12-26):** every cover carries a small dark tag with the kind of file (EPUB, PDF, CBZ, CBR), lower right, in both looks; the rows of Reading now and the Modern strip say it in the text too (`ebook_wall.c` `tag()`).

- **Filter Pill Strip (`48 px`, `L1/R1`):** `Reading` (in-progress), `Books` (EPUB/TXT), `Manga` (CBZ/CBR), `PDF` (count right-aligned).
- **4-Column Portrait Bookshelf Grid (`225 × 378 px` cards, `20 px` gap, vertical scroll with Row 2 peeking; rows glide with `motion_follow` (`MO_SCROLL`), never snap):**
  - **2:3 Portrait Book/Manga Cover (`197 × 274 px`)** — never landscape video ratio! Includes subtle left spine crease (`14 px`), right page-edge trim (`4 px`), top-left progress or `RTL` badge, top-right format badge (`EPUB`/`CBZ`/`PDF`), and `6 px` bottom reading-progress bar.
  - Title (`20 px` Bold, `font_draw_ellipsis`) + `Chapter / Format · %` (`16 px` `muted`, e.g., `Ch. 14 · 64%`, `Manga · 42%`).
- **Button Map:** `A` Open / Resume reading; `X` Book Options (`Resume`, `Restart`, `Bookmarks`, `Remove from Reading`); `L1`/`R1` Switch shelf; `B` Home.
- **Empty States:** `E1` (`No books yet` + `Open Files`), `E2` (`Nothing in progress`), `E3` (`No book open`) per `docs/empty-states.md`.

- **As built (2026-12-13, content audit):** tabs `reading now | shelf` (the `catalogs` tab is gone until OPDS exists, user decision D9 2026-12-13). The shelf lists EPUB, PDF and comic archives (cbz/cbr/cb7/cbt) in `$POCKET_BOOKS_ROOT` and `<sd1>/Books` plus one level of subfolders, one entry per file (same `st_dev`/`st_ino`: on the exFAT card `books` and `Books` are one folder, and a root reachable by two names is scanned once), sorted by title in natural order. Titles and authors come from the disk cache; a book not in it yet is shelved at once under its file name (`epub` author line empty, `pdf document` for PDF) and a worker (`ebook_meta.c`) reads the uncached books one by one, waking the loop after each so the title fills in; when the last is in the shelf is sorted by title again with the same book focused (and an open book kept open). Covers were already one decode per frame; a frame whose cover budget is spent now asks for another frame, so covers keep filling in without input and stop once every visible one is cached. A rescan cancels the worker. The first 256 files by name are kept (~180 KB); past that the meta reads `5 / 256 · showing 256 of 300`. A file the reader can't open is never shelved (Files sends it to its unsupported-file sheet). Empty `reading now`: `A` (`open shelf`) jumps to the shelf tab. `B` reads `home` at the top, `back` when another screen opened the reader; while reading, `shelf`, or `back` for a book opened from Files / Search.

- **As built (2026-12-23, library revamp; `ebook_wall.c`, `ebook_now.c`, `ebook_about.c`, `ebook_cover.c`):**
  - **Covers are whole.** A cover is fitted inside a 2:3 box and cached once (`<key>.cv2`, at most `204 × 306`): a picture within 8 % of 2:3 fills the box, any other shape sits whole on a mat (`track`), never cropped. One exception: a first page more than twice as tall as the box's shape is a scroll strip (a webtoon), and its top fills the box. Textures are made at the size drawn (Console UI `204 × 306`, 1:1; Modern UI smaller, area-averaged once), so no cover is scaled per frame. The older cropped `160 × 240` covers (`.cov`) are still read: a card that has them shows them at once and each is replaced by the whole cover when it is in view; they are never deleted or rewritten.
  - **A book without a cover names itself:** a plain cover (`surface_2`) with a spine strip in blue, green or yellow (by title), the title on up to five lines and the author at the foot. No initials, no invented art. A cover still being read is a plain mat.
  - **No badge on the art.** The kind (`epub`, `pdf`, `comic`) is in the caption or the info strip. A book in progress has a yellow (`play`) bar along the foot of its cover.
  - **`shelf` tab, Console UI:** 4 across on plates; under each cover the title and the author (a book in progress: `16% read · Ada Brook`; a book with no author: its kind); the next row peeks in. **Modern UI:** 6 across, two rows, covers only; a strip under the wall shows the focused book's title, author, kind and `16% read` with a bar, or `not started` / `finished`.
  - **`reading now` tab:** a panel and rows, like an open album or the video library. Rows are the books in progress, the one read last first (the time comes from recent activity; books it does not know follow in title order): title, `author · 2 h ago`, percent. The panel shows the focused book: cover, the title on up to three lines, author, `16% read` with a bar, `read 2 h ago`. `Up`/`Down` move a book, `Left`/`Right` and `L2`/`R2` a page of rows. Coming back from a book leaves the cursor on it.
  - **`Y` = `about this book`** (both tabs): a read-only sheet with the whole title, author, kind (`book (epub)`, `comic (cbz)`, `document (pdf)`), progress, last read, bookmarks (when it has any), file, folder and size. The file is looked at once, when the sheet opens. `B`, `Y` or `A` closes it.
  - **Hints:** `[A] read` (`continue` for a book in progress) `[Y] about  [L1/R1] tab  [B] home`. The breadcrumb names the tab (`reader / shelf`); on the can't-open state it names the book.
  - **Keys on the shelf wall:** `Up`/`Down` a row, `Left`/`Right` a book, `L2`/`R2` two rows.

### 3.2 Active Reader Views (`1024 × 768` Fullscreen)

**Page turn (2026-12-12):** every page change in an EPUB (d-pad, A, L1/R1, L2/R2 chapter jumps; comics, PDF and text scroll, see below) slides both pages together, the old one out and the new one in from the reading direction, over 360 ms (ease-out), timed from the first frame actually shown (user feedback: 220 ms, partly eaten by a slow first frame, was too fast to read as a turn; `domains/ebook/ebook_turn.c`). The key hints stay put. Motion reduced: the old page fades out; off: an instant change. Scrolling or panning inside a page does not slide. The two page textures exist only during the turn.

1. **EPUB / TXT Reflowable Reader:**
   - Renders clean typography over user-selected paper theme (**Warm Paper** `#F7F5EE` / `#1C1B18`, **Sepia** `#EFE6D5` / `#2E2419`, **Dark** `#161513` / `#EBE6DC`, **Pure Black** `#000000` / `#E5E5E5`).
   - Subtle `28 px` bottom progress footer (toggleable): Chapter title left, `Page 118 / 280 (42%)` right.
   - Controls (as built, user decision D1 2026-12-13: `Y` = options, `X` = secondary action in every content app): `Right` / `R1` / `A` Next Page; `Left` / `L1` Prev Page; `L2` / `R2` previous / next chapter; `X` Add/Remove Bookmark on this page (toast `bookmark added` / `bookmark removed`); `Y` opens and closes the **Reader Quick Menu** (font size lives there only); `B` Save position & return to Shelf.
   - The fullscreen key hint row (`◂▸ page · L2/R2 chapter · X bookmark · Y menu · B back`) shows until the first key press and then stays hidden until the book is opened again (user decision D22, 2026-12-13), like the comic hint band.
2. **Comics (`cbz` / `cbr` / `cb7` / `cbt`), PDF and text: continuous scrolling (user decision 2026-12-22):**
   - Always one continuous vertical strip, no gaps, no page mode. Comics and PDF: `domains/ebook/ebook_strip*.c`; text files open in Files' viewer (`domains/files/files_text.c`), which scrolls the same way (`core/vscroll.h`).
   - **Keys:** `Up` / `Down` = zoom in / out, held = repeats. Left stick = scroll, speed by deflection (up to 2400 px/s). `R2` / `L2` tap = 320 px down / up, held = steady scroll 700 → 1800 px/s. `A` / `R1` / `Right` and `L1` / `Left` = next / previous 650 px. `X` bookmark, `Y` menu, `B` back.
   - **Zoom (comics, PDF):** 50–100 % of the screen width in 5 % steps, then 125, 150, 200, 300 %. Past 100 % the stick also moves sideways and `Left` / `Right` pan by a third of the screen. PDF pages are rendered again for each step, so text stays sharp (the old picture is shown scaled meanwhile). First use: 75 % for a comic whose first pages are mostly tall (height ≥ 2.2 × width), else 100 %. Place and zoom are kept per book.
   - **Zoom (text):** the text size, 16–42 px; the words at the top stay there; kept until the UI restarts. `X` = the end / the top.
   - **Feedback:** the chip `page 3 of 20 · 45%` (percent only on pages over two screens tall; `zoom 75%` after a zoom) shows while moving and 1.5 s after. A press at the end toasts `end of the comic` / `end of the document` / `end of the text`. Scrolling waits at a page still being decoded (`loading page 7…`); an unreadable page is a 360 px block `can't show page 7`. `.webp` pages are not supported.
   - **Cost:** only rows (sideways: columns) that came into view are composed; at most two screens behind and four ahead stay decoded.

### 3.3 Reader Quick Menu (`Y` — `620 × 560 px` Modal)

- **As built (2026-12-13, content audit):** rows `bookmark this page`, `contents` (`chapter 3 of 14`; PDF outline `section …`; `none` when the book has no table of contents; comics have no row and use `go to page`), `bookmarks`, `music player`, then per kind `search in book` / `warm paper` / `font size` (EPUB) or `go to page` / `zoom` (comic, PDF; a `Left`/`Right` stepper). `contents` opens the chapter list focused on the chapter being read (tagged `reading`), `A` jumps, `B` back to the menu; the table of contents is no longer appended under the menu rows. `font size` is a `Left`/`Right` stepper named `small` / `medium` / `large` / `extra large` (toast `font size: large`; `A` on the row cycles; there is no font key while reading). `Y` or `B` closes the menu (inside contents / bookmarks / search results `B` goes back to the menu, `Y` closes it); in the bookmarks list `X` removes the focused mark. Music row: `L1` / `X` / `R1` = previous / play-pause / next from any main row, `A` opens the Music app (like the games pause drawer). `warm paper` is kept across restarts (prefs `reader_paper`). `go to page` hint: `◂▸ page · L2/R2 ±10 · A go · B close`. Reading footers name one unit: EPUB shows the whole-book percent next to its bar; comic / PDF chip reads `page 3 of 20`.

- **As built (2026-12-23, library revamp):** Console UI draws the menu as a 2-column grid of cells on the kit's overlay panel in theme colours, titled `reader` with the book's title beside it. A cell's value (`chapter 3 of 14`, `‹ medium ›`, `‹ 3 / 20 ›`) sits under its label, so neither is cut, and the keys are the kit's hint row at the foot (the hand-written `Y / B close` line is gone). Rows, order and keys are unchanged in both interfaces. Console list panels (contents, bookmarks, search results) are as tall as the rows they hold. An empty bookmarks list or a search without matches says so in the middle of the panel (`no bookmarks yet` / `bookmark a page from this menu, or with x while reading`; `no matches in this book`). The EPUB page, the comic and PDF strip, the page chip, the first-key hint band, `go to page` and the search keyboard were reviewed and left as they were.

- **EPUB Options:** `Table of Contents`, `Bookmarks`, `Go to Page / %`, `Font Size` (`18 px` – `32 px`), `Paper Theme` (`Light` / `Sepia` / `Dark` / `Black`), `Margins` (`Compact` / `Normal` / `Wide`), `Line Spacing`, `Brightness Override`, `Close Book`.
- **Comic / PDF options:** `go to page`, `zoom`, `bookmarks`. No reading direction, fit or spread: pages are always one continuous strip (user decision 2026-12-22).

---

## 4. File Explorer & LAN Web Companion (`‹ Files / SD1`)

### 4.1 File Explorer Screen

- **Top Bar:** Breadcrumb `‹ Files / SD1 / musics` (`font_draw_ellipsis` from left if deep) + active LAN URL (`192.168.1.42:8080` in `warn` color when Web Companion is running) + Clock.
- **Storage Tab Pills (`48 px`, `L1/R1`):** `SD1`, `SD2`, `SMB / FTP`, `Web UI` (right-aligned free space, e.g., `41.2 GB free`, or `Not inserted` for absent SD2).
- **File List (`5` visible `72 px` rows, `12 px` gap):**
  - Inside any subfolder, Row 0 is ALWAYS `..` (`Parent Folder`).
  - Each row: `44×44 px` icon box (Folder, Music, Video, Game/ROM, Book, Image, Archive, Generic File; switches to `accent` checkbox icon in Multi-Select mode), Filename (`21 px` Bold), Metadata (`16 px` `muted`: `Folder · 124 audio files`, `FLAC Audio · 24-bit`), Right value (`›` for folders, file size `44.8 MB` for files).
  - At root of `SD1`: pinned bottom card for **Web Companion** (`warn_bg` + `2 px warn` border when active, showing status + `QR ›`).
- **Multi-Select Mode (`X`, user decision D1 2026-12-13):**
  - Pressing `X` on any file/folder toggles its checkbox and enters Multi-Select mode.
  - A `44 px` selection banner appears above the list: `3 items selected · [Y] File Ops · [X] Toggle · [B] Clear`.
  - Pressing `B` clears selection first before navigating up.
- **File Operations Action Sheet (`Y` — `560 × 560 px` Modal; `Y` or `B` closes it):**
  - `Open` (media-aware default app: Music/Video/Reader/Photos/Games)
  - `Open With...` (choose handler / add to Music queue)
  - `Copy to...` / `Move to...` (enters destination picker banner: navigate to target folder, press `START` or `A` on `[Paste Here]`, `B` cancels)
  - `Rename` (opens D-Pad OSK pre-filled with filename)
  - `New Folder` (opens D-Pad OSK)
  - `Delete` (opens **Destructive Confirmation Modal** — default focus on `Cancel`!)
  - `Properties` (path, size, modified date, permissions, SHA-256 hash on demand)
- **Destination Conflict Dialog (`640 × 380 px`):**
  - When Copy/Move hits an existing file: `File already exists: track01.flac`.
  - Focusable choices: `Skip` (default safe focus), `Keep Both (Auto-Rename)`, `Replace`, `Apply to All` toggle. Never silently overwrites.
- **As built (2026-12, `frontend/src/domains/files/`):** ops are a key grid (`play`, `copy`, `move`, `rename`, `new folder`, `select all`, `info`, `delete`, `paste here`, `transfer N%`). `Y` opens the ops, `X` marks the focused row; `B` clears marks first. Every delete (ops grid or the unsupported-file sheet) opens a named confirm dialog with `cancel` focused (user decision D4, 2026-12-13): `delete photos and everything in it?` for a folder, `delete 5 items?` for a selection, `delete name.ext?` for one file, `this can't be undone.`, keys `cancel` (green) / `delete` (red); `B` or `cancel` returns to the sheet it came from. Rename keeps the extension apart (`SELECT` edits the full name) and refuses exFAT-illegal names (`" * / : < > ? \ |`, control characters, trailing space or dot, Windows device names). Copy / move / delete run on one worker: progress panel (`keep browsing` / `cancel`), `B` hides it and the hint bar shows `copying 42%`; the conflict dialog (`skip` focused, `keep both`, red `replace`, `apply to all`) can appear while browsing; the end is a toast plus a list of failed files. Opening a file nothing handles shows `PocketOS can't open .xyz files` with `info` / `move` / `delete` (F-27). **Trash (R-04, 2026-12-13):** delete on a card moves the items to that card's trash, `<card>/.pocketos/trash/<id>/<name>` (one `rename(2)`, instant for any size; index `<trash>/index.tsv`: id, date, original folder, name); the dialog reads `move name.ext to trash?` / `move 5 items to trash?`, `you can restore it from trash.`, keys `cancel` / red `move to trash`; toast `moved to trash`. The trash itself, `.pocketos`, or anything off the open card still deletes on the worker with `delete name.ext for good?` / `this can't be undone.` (network places have no delete key). Files' drive list shows a `trash` row (`sd1 · 3 items`) under the cards only while a card's trash holds something; the count is read from the index when Files opens or returns to the drives (no scans). Inside (`files / trash`): rows newest first with the name, `deleted today · from sd1/roms`; `A` opens `put back` (focused) / red `delete forever`; `Y` opens `put back all` / red `empty trash`; both deletes ask first with `cancel` focused and run as a delete job. Put back restores to the original folder (made again if it was removed; a taken name becomes `name (2).ext`, toast `put back as …`). Items older than 30 days are deleted when the trash is opened (toast `removing 2 items older than 30 days`), never in the background. The trash lives under `.pocketos`, so photos, music, video, books and the games scans never list it; Search's files source skips `.pocketos` even with hidden files shown. Snapshot mode never moves or restores anything. **Text viewer (R-07, 2026-12-13):** `A` on `.txt .md .log .ini .cfg .conf .json .xml .csv .m3u .cue .nfo` opens a read-only view inside Files (`files / view`): header with name, size, line count (`latin-1` when the file is not valid UTF-8); the text in Inter Regular on a flat surface, word wrap with continuations indented 24 px, tabs expanded to 4 columns, CR LF folded. Keys: `Up`/`Down` a row, `Left`/`Right` and `L1`/`R1` a page (as the reader), `L2`/`R2` top / end, `Y` text size (`small` / `medium` / `large`: 18 / 20 / 24 px Modern, 20 / 24 / 28 px Console; kept for the session), `B` back to the folder; hint meta `line 12 / 85`. Reads the first 1 MB (banner `showing the first 1 mb of this file`, `15888+ lines`); a file with NUL bytes in its first 4 KB asks first (`this doesn't look like text.`, `A` view anyway, `B` close); an empty file says `this file is empty.` Lines longer than 2000 bytes are cut into pieces so wrapping a screen never measures more than that; nothing is cached per frame. Audio files now also include `.opus`, `.aac`, `.oga` (play in the music player like mp3/flac).
- **Empty States:** `F1` (`No storage found`), `F2` (`This folder is empty`), `F3` (`Shares are offline`), `F4` (`No network shares`) + degraded SD2 row (`Not inserted`) per `docs/empty-states.md`.
- **As built: tabs and network places (2026-12-12, `docs/network-places.md`).**
  - **Tabs:** the roots screen has three tabs, `local | network | companion`. `L1`/`R1` (or `Left`/`Right`) switch between them.
  - **`local`:** `sd1`, plus `sd2` only while a card is mounted on `/mnt/SD2`. This is checked on entering Files and on going back to the drives, with no polling.
  - **`network`:** the saved SMB and FTP servers, then `find on this network…` and `add server…`.
    - `A` connects and `X` edits. The form has protocol, name, address, folder (ftp only), user, password, `save`, `test connection` and `forget server`. SMB never asks for a share: it always opens at the server root, which lists the shares as folders.
    - `find on this network…` opens the `nearby` list (crumb `Files / nearby`). It searches for about 4 s, only when picked, and rows appear as hosts answer (`searching… 2 found`). `B` stops and returns with the cursor kept. A found server opens the add form filled in, or connects if it is already saved (marked `saved`). No result: `no servers found` with `search again` and `add by address`.
    - With Wi-Fi off, the tab shows an empty state with a `turn on wi-fi` key.
  - **Browsing a server:** the same rows, sorting and edge scrolling as the card, with a globe chip in the crumb.
    - File ops on a server are `open`, `copy`, `select all` and `upload here`. `download here` on the card copies what was held.
    - Transfers use the same progress panel, conflict dialog and results sheet as a copy on the card.
    - Videos stream. Pictures open in the viewer at once and arrive in the background (no transfer panel; `Left`/`Right` step through the folder's pictures). Songs and books are fetched quietly (an `opening <name>…` toast), then opened.
  - **Protocol work:** done by the Rust helper `pocket-netfs` (libsmb2 for SMB, its own FTP client). Passwords are stored encrypted with a key bound to the handheld.
  - **`companion`:** the web companion (§4.2), unchanged. Control Center → companion opens it.

### 4.2 LAN Web Companion Screen / Modal (`companion` Tab)

Per Requirements §15.4–15.6:
- **Left Column (`420 px`):**
  - Large crisp monochrome **QR Code (`240 × 240 px`)** encoding `http://192.168.1.42:8080/?pair=<one-time-token>` with a live `60 s` countdown ring/text (`Token refreshes in 48s`).
  - Manual URL pill: `http://192.168.1.42:8080` (`20 px` Bold).
  - Manual **6-digit PIN** display: `PIN: 482 915` (`24 px` ExtraBold `accent`).
- **Right Column (`500 px`):**
  - `Web Companion Server` toggle (`On` / `Off`, `LAN-Only`).
  - `Rotate PIN & QR Token` button (immediately invalidates old pairing credentials).
  - `Connected Sessions (1)` list (shows browser device label + last active time + `[Revoke]` / `[Revoke All]`).
  - `Active Transfers` progress card (shows filename, progress bar, speed, and `[Cancel]` when uploading/downloading).
  - `Auto-Stop Timeout` (`15 min` / `30 min` / `60 min` / `Manual`).
- **Offline / Incognito States:** If Wi-Fi is disconnected or Incognito Mode is active, replace QR code with a calm status box explaining why (`Connect to Wi-Fi to enable LAN Web Companion` or `Disabled in Incognito Mode`).

---

## 5. Universal Search & D-Pad On-Screen Keyboard (OSK)

### 5.1 Universal Search Screen (`‹ Search`)

- **Trigger:** `L3` from any non-modal screen, or Search tile.
- **Layout (`960 × 596 px`):**
  1. **Search Input Bar (`960 × 64 px`, `3 px focus_border` when editing):** Magnifier icon (`28 px`), query text (`24 px` Bold) + `accent` caret `|`, right-aligned live hit count (`4 results`).
  2. **When Query Is Empty (`S1` per `docs/empty-states.md`):**
     - If recent searches exist: horizontal **Recent Chips** strip (`dune`, `m83`, `chrono`) + D-Pad OSK open below.
     - If no recent searches: `empty_state_render_row()` (`Search your library — Music, videos, books, and games.`) + D-Pad OSK open below.
  3. **When Results Are Active:**
     - **Category Filter Pills (`48 px`, `L1/R1`):** `All (4)`, `Music (1)`, `Videos (1)`, `Games (0)`, `Books (2)`, `Photos (0)`, `Files (0)` (tabs with `0` may be muted or hidden).
     - **Result List (`5` visible `72 px` rows):** Per-type icon box, Title (`21 px` Bold), `Category · Metadata` (`16 px` `muted`, e.g., `Video · 2:46:13`, `Book · 64% read`), Right action verb (`Resume ›`, `Play ›`, `Launch ›`, `Read ›`, `Open ›`). Unavailable SD/network items show `Unavailable` muted badge instead of being deleted.
- **Button Map (Results Mode):** `A` Open/Launch/Play focused result; `Y` the hit's options (as built: `open`, `show in files`); `X` Re-open D-Pad OSK to edit query (preserving text); `L1`/`R1` Filter category; `B` Return to previous screen.
- **Empty State:** `S2` (`No matches found` + `Edit Search` pill) per `docs/empty-states.md`.
- **As built (2026-12):** the query is typed on the shared keyboard panel (`core/osk.h`); its feedback line shows the live count and best match, and the results behind it update 250 ms after typing stops. Sources: games (ES-DE `gamelist.xml` names + ROM file names, hidden folders and `<hidden>` games skipped), music (pocket-musicd list: title, artist, album), videos, books, photos, files (SD1, system folders such as `bios`, `saves`, `states` left out), settings (2026-12-24: every row by name, everyday word or help text, from `core/set_index.h`; `A` opens the row, no `Y` options). Tabs `all · games · music · videos · books · photos · files · settings` (`core/tabbar.c` shrinks the labels, not below 16 px, when they would not fit); `all` shows the best 3 per source plus `show all N`. Ranking: prefix > word start > substring, recent items boosted, shorter names first; case- and accent-insensitive. Results: `A` open in the app, `Y` options for the focused hit (a small sheet: `open`, `show in files`; `Y` or `B` closes it), `X` edit the query, `L1`/`R1` source, `B` back. No query + keyboard closed: recent searches (not stored while incognito; cleared with the history). Opening Search (Home, `START`, the switcher) always starts empty with the keyboard open; coming back from a hit you opened keeps the query, results, tab and focus (user decision D21, 2026-12-13).
- **Index (2026-12):** built on demand, never resident: when Search opens, one short worker checks each source's stamp (root paths, mtimes of the top two folder levels, `gamelist.xml`) and rewrites only stale files in `<SD1>/.pocketos/search/<source>.idx` (`#psi1 <source> <stamp> <count>` header, then `folded key \t name \t sub \t path` lines). A query streams the files and keeps the best 40 per source (bounded RAM). Snapshot runs use `/tmp/pocketos-search-snap` (or `POCKETOS_SEARCH_DIR`).

### 5.2 Global D-Pad On-Screen Keyboard (OSK) Specification

Shared component used by **Universal Search**, **Wi-Fi Password**, **File Rename / New Folder**, **Playlist Name**, and **SMB/FTP Credentials**:

- **Geometry:** Bottom-docked `960 × 316 px` panel (`surface` fill, `2 px border`, `radius 16`), leaving the input field visible directly above (`64 px` tall, supports masked `••••••` password mode with a focusable `[Show]` toggle).
- **Key Grid (10 columns × 4 rows, key size `86 × 56 px`, `8 px` gap, `20 px` Bold labels):**
  - **Layer 1 (Lowercase / Uppercase QWERTY):**
    - Row 0: `q w e r t y u i o p`
    - Row 1: `a s d f g h j k l -`
    - Row 2: `[Shift]` `z x c v b n m .` `[⌫]`
    - Row 3: `[123/#@]` `[Clear]` `[   Space   ]` `[Done]`
  - **Layer 2 (Numbers & Symbols — toggled via `[123/#@]`):**
    - Row 0: `1 2 3 4 5 6 7 8 9 0`
    - Row 1: `! @ # $ % ^ & * ( )`
    - Row 2: `[ABC]` `_ + = / : ; ' "` `[⌫]`
    - Row 3: `[ABC]` `[Clear]` `[   Space   ]` `[Done]`
- **OSK Traversal & Controller Shortcuts:**
  - **Predictable Horizontal Wrap:** Pressing `Right` on col 9 wraps to col 0 of the same row (essential for fast controller typing!). Vertical edges clamp.
  - **`A`:** Insert focused character (or activate `[Shift]` / `[123]` / `[⌫]` / `[Done]`); brief `80 ms` `accent` flash on key press.
  - **`B`:** Backspace 1 character (when input is empty, pressing `B` cancels OSK and restores originating focus).
  - **`X`:** Insert Space immediately from any key.
  - **`Y`:** Toggle Shift (one-shot) → Double-tap `Y` Caps Lock → Off.
  - **`L1` / `R1`:** Move text caret Left / Right inside the input box.
  - **`START`:** Submit / Confirm immediately from any key (mirrors `[Done]`).
- **OSK Hint Bar:** `[A] Type  [B] Delete  [X] Space  [Y] Shift  [START] Done`.

---

## 6. Unified Recent Activity & Cross-Media History (`‹ Recent Activity`) — Requirements §13.5

One canonical, local-first, offline-capable chronological history spanning **Games**, **Music** (tracks & albums), **Videos** (movies/episodes), **Books** (EPUB/PDF), **Manga/Comics**, and **Audio** (Audiobooks & Podcasts). Photos and ordinary file opens are excluded by default so they do not crowd out core entertainment history.

### 6.1 Screen Layout & Geometry (`960 × 596 px` Content Box)

- **Entry Points:** Home Zone 2 **`[Recent Activity]`** quick-action pill (`Y` shortcut on Home), or switching from any app's `Recent` tab (preserves sort/filter context).
- **Zone 0 — Filter Pill Strip (`48 px`, `L1/R1`, horizontal scroll-into-view):**
  - Pills: `All` · `Games` · `Music` · `Videos` · `Books` · `Manga` · `Audio` (Audiobooks & Podcasts).
  - Right-aligned metadata: Item count (`28 items`), or calm status pill **`Incognito — Paused`** / **`History Off`** when recording is disabled.
- **Conditional Banner — Stable Non-Jumping Refresh (`44 px`, shown only when new activity arrives while viewing):**
  - If a background playback event or LAN dashboard action updates history while the user is navigating, PocketOS **MUST NOT** reorder rows or steal focus under the user's cursor.
  - Instead, displays a calm top banner: **`New activity available — Press START to refresh`** (or refreshes automatically when leaving and returning to the view).
- **Zone 1 — Chronological Activity List (`5` visible `72 px` rows, `12 px` gap):**
  - Sorted descending by **latest meaningful activity timestamp** (with a stable tie-breaker).
  - **Meaningful Activity & Deduplication Rules:**
    - Created ONLY on successful game launch, playback start, or rendered book/manga page — never on highlighting, browsing metadata, failed launches, periodic heartbeats, autosaves, or UI redraws.
    - Repeated activity updates the item's single canonical summary row (zero duplicate rows) while retaining individual session details for inspection.
  - **Row Anatomy (`960 × 72 px`, `radius 14`, `2 px border` / `3 px focus_border`):**
    - Left: `48 × 48 px` artwork/cover (`SDL_Texture`) or crisp media-type icon box (`PH_GAME_CONTROLLER`, `PH_MUSIC`, `PH_FILM`, `PH_BOOK`, `PH_HEADPHONES`).
    - Center:
      - Row 1: Title (`20 px` Bold `text`, `font_draw_ellipsis`) + optional `Unavailable` muted badge (`warn_bg` / `warn` text) when source storage/share is disconnected.
      - Row 2: Platform / Context + Relative Timestamp (`16 px` `muted`, timezone-consistent, e.g., `GBA · 14m ago · 42m played`, `Video · Ch 4 · 2h ago`, `EPUB · Ch 12 · 64% · Yesterday`), plus a subtle `6 px` inline progress bar (`border` / `accent`) for progress-bearing media.
    - Right: Primary Action verb pill (`16 px` Bold, `accent` when row focused):

| Media Type | Required Row Info | Primary Action (`A`) |
| :--- | :--- | :--- |
| **Game** | Box art, title, platform, last played time, last session duration | **`Resume`** *(ONLY if a valid compatible save state exists)*; otherwise **`Launch`** |
| **Music Track / Album** | Album art, title, artist/album, track count, last listened time | **`Play`** / **`Play Album`** |
| **Video** | Thumbnail, title, show/season/episode context, progress & last watched | **`Resume`** *(if incomplete)* / **`Restart`** |
| **Ebook / PDF** | Cover, title, author, chapter/page or `%`, last read time | **`Continue Reading`** / **`Open`** |
| **Comic / Manga** | Cover, series/volume, current page & reading direction, last read time | **`Continue Reading`** / **`Open`** |
| **Audiobook / Podcast** | Cover/art, title, author/show, chapter & position, last listened time | **`Continue Listening`** / **`Resume Episode`** |

### 6.2 Unavailable Sources, Continue vs. Recent & Management

- **Unavailable vs. Deleted Items:** When an SD card (`SD2`) is ejected or an SMB/FTP share is offline, its Recent Activity entries **remain visible** with an **`Unavailable`** badge. Pressing `A` or opening actions disables source-dependent actions with a clear explanation (`SD2 not inserted` / `Share offline`) rather than deleting history.
- **Continue vs. Recent Rule:** Finished, paused, skipped, and non-resumable items stay in Recent Activity even after leaving a `Continue` shelf.
- **Activity Item Action Sheet (`X` — `580 × 480 px` Centered Modal):**
  1. Primary Action (`Launch` / `Resume` / `Play` / `Continue Reading`).
  2. `Restart from Beginning` *(for Video / Book / Podcast — preserves earlier session details)*.
  3. `Session Details` *(read-only modal listing earlier timestamps & session durations for this item)*.
  4. `Open in App / Details` *(jumps to item's library/detail screen)*.
  5. `Remove from History` *(opens Non-Destructive Confirmation Modal)*.
  6. `Clear <Current Filter> History` / `Clear All History` *(opens Non-Destructive Confirmation Modal)*.
- **Non-Destructive Confirmation Modal (MANDATORY — `640 × 320 px`):**
  - Default focus **ALWAYS** on **`[Cancel]`**.
  - Explicit body copy: **`Removes entries from Recent Activity only. Your media files, game saves, save states, playlists, bookmarks, and reading progress will not be deleted.`**
  - Confirm button uses explicit verb (`Remove Entry` / `Clear Games History` / `Clear All History`).
- **Incognito & History-Off Behavior:** While `Incognito Mode` is On or `Record Recent Activity` is Off (configured in `Settings → Privacy & History`), zero new records or summary updates are created. Re-enabling recording resumes future tracking without retroactively fabricating missed entries.
- **Button Map:**
  - `D-Pad / Left Stick`: Navigate list (`L2`/`R2` page jump).
  - `A`: Execute Primary Action (`Launch` / `Resume` / `Play` / `Continue Reading`).
  - `X`: Open Activity Item Action Sheet.
  - `Y`: Cycle Sort Mode (`Most Recent` [default] · `Title A–Z` · `Most Played`).
  - `L1`/`R1`: Switch media-type filter pill.
  - `START`: Refresh list when new-activity banner is shown.
  - `B`: Return to previous screen (Home or calling app).
- **Hint Bar:** `[A] Open  [X] Options  [L1/R1] Filter  [Y] Sort  [B] Back` | Right meta: `Local History`. *(As built: `[L1/R1] Filter  [A] Open  [Y] Options  [B] Back`.)*
- **Empty States:** `FULL` preset — `PH_CLOCK` / `No recent activity yet` / `Games, music, videos, and books you open will appear here.` (or `No <Filter> activity yet` on filtered tabs; zero fake rows).
- **As built (2026-12, `domains/home/home_recent*.c`, `core/recents.h`):** filters `all · games · music · videos · books · photos` (photos and comics are recorded; photos stay out of `all`). `continue` lists the music queue and up to 3 items with a real resume point (a game with an auto save while `resume games` is on, a video stopped part way while `video resume` is on, a book or comic with a reading position), with a progress bar; `recent` lists the rest of the history, newest first, so nothing shows twice. Rows keep missing files with an `unavailable` verb. `Y` options (user decision D1 2026-12-13; was `X`): remove from history, clear this filter's history, show in files. Removing one entry is immediate with the toast `removed from recent activity` (no dialog, D4); clearing goes through the shared cancel-first confirmation (docs/ux/03 §4.3). The music queue row is the player's live queue, not a history entry: remove on it, or clearing all / music history, hides it from Recent activity until another song is current; playback and the queue itself are untouched (user decision 2026-12-13). Progress snapshots (`recents_progress`) never reorder rows. Settings → lock & privacy: `incognito` (nothing recorded, search history not kept) and `clear history`. Home now-playing card (Console UI, user design 2026-12): while a song or video is loaded, the big card is the now-playing card (art, "now playing · music" / "paused · music", title, artist and time, progress bar) with five keys: prev, play/pause (wide, yellow), next, stop, open (opens the player). Left/Right move between the keys, A presses, Down goes to the app tiles; for a video prev/next seek -10 s / +10 s. There is no separate strip; the thing to continue is not shown while media is loaded (it stays in Y › recent activity) and comes back as the big card after stop. Modern UI keeps its display window as the player and says "nothing else to continue" when only media is left. Songs and videos are recorded only when they come from the music / video library folders (`POCKET_MUSIC_DIR` / `POCKET_VIDEO_DIR`; `recents_in_library()` in `core/recents.c`, user decisions 2026-12-12 / 2026-12-13): media opened from Files, a network server or anywhere else is never recorded, so it shows neither as Home's continue item nor in Recent activity. Entries recorded before the rule are dropped when the history loads. Not yet: audiobooks/podcasts, retention, export, session details, sort modes.

**Details panel facts (2026-12-23):** which facts exist (the panel's layout and order are in §1.1b): the genre and year under the title; `made by` (gamelist `<developer>`, else `<publisher>`) and `released` (the year; the lists have no reliable day), then last played, save states, discs, files and `players` (`<players>`, 1-4 shown as 1–4). Maker, year, genre and players are written by game art from libretro-database (`docs/ux/scraper.md` §13); a fact nobody knows has no row. Rows that don't fit above the hint bar are dropped; a long studio name is cut, the label stays. Code: `games_wall_detail.c`, fields read in `games_gamelist.c` / `games_rules.c`.
