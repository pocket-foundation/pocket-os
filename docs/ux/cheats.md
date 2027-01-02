# Cheats — In-Game Cheat Menu

**Status:** implemented in both looks (Dec 2026), see **§12 As built** for what differs from this spec and what is still open (hardcore, restart table, library entry).
**Baseline:** `docs/ux/00-foundations-and-shell.md` · `02-content-and-utility-apps.md` §1.5 (in-game overlay) · [`in-game-music.md`](./in-game-music.md) (pause drawer) · [`scraper.md`](./scraper.md) §9 (search and pick) · Modern UI = `docs/pocketos-v3-te-mock.html` (Keybed) · Console UI = `docs/pocketos-v4-large-mock.html` (Roomy).
**Code:** `domains/games/cheat_db.c` (packed database: index lookup, ranking, inflate), `cheat_store.c` / `cheat_store_io.c` (list, precedence, state, own codes), `games_cheats.c` (input), `games_cheats_draw.c` (list, both looks), `games_cheats_pop.c` (options sheet, warning), `games_cheats_pick.c` (match picker), `cheat_form.c` (own-code form), `retroarch.c` (`cheat_store_begin/end`, `retroarch_apply_cheats()`), `games_pause.c` (drawer row), `scripts/pack-cheats.py`, `os/package/pocketos-cheats`; PSP: `cheat_psp_id.c` (disc id), `scripts/pack-psp-cheats.py`.
**Supersedes:** the `cheats` sub-view of the pause drawer as built.

---

## 0. As built (Dec 2026) and what changes

| Today | Problem | This spec |
| :--- | :--- | :--- |
| One `.cht` per game from `<base>/cheats/<system>/<stem>.cht` (then `<SYSTEM>`, `<base>/cheats/`, `/mnt/SD1/cheats/<TAG>/`). Exact ROM stem only. | No cheats unless the user copies files with exact names. | Built-in libretro database in the image, matched by title, user files still win (§8.1–8.2). |
| 9 rows of 56 px in the 404 px drawer, 18 px text. | Long descriptions cut off; no codes, no search. | Full-width cheats screen (§3). |
| `Y` (`ACT_SEC`) turns all off; hint reads `[Y] Disable All  [</>] Page`. | Instant, no undo; `[</>]` is not a key name. | `Y` opens a sheet; `turn all off` is a row in it (§4.3). |
| `N on` drawn in `esc_ink` (green). | Green means back/B. | `accent_ink` (blue = on). |
| Cheats forgotten at quit; entries without a code dropped. | Section headers in `.cht` files are lost. | Per-game state file (§8.1); code-less entries become section labels (§3.2). |
| No warning, no relation to saves. | Cheats can break saves. | First-enable warning + automatic `before cheats` save state (§5). |

## 1. Decisions

| Question | Decision | Why |
| :--- | :--- | :--- |
| Where is the menu? | **Pause drawer row `cheats`** (MENU in a game), and the game's **options sheet in the library** (`Y` on a game → `cheats`). | In-game is where people want them; the library entry lets you pick cheats that start with the game. |
| How wide? | **Full screen** over the paused game (veil + panel), not the 448 px drawer. | Descriptions are long (`[Multi] Infinite Health P1`) and the code must be readable. The game picture adds nothing here. |
| Applied when? | **At once** (`retro_cheat_reset` + set all), visible when you resume. Cores on the restart list (§7) say so per row and offer `restart now`. | One rule for the user: "it's on when you go back to the game". |
| Search? | **Yes, `X` opens the on-screen keyboard** (`core/osk.h`) and filters live. | Database files often have 50–300 entries. |
| Groups? | **Only groups the file already has** (section entries). Plus three tabs: `all · on · mine`. No invented categories. | Guessing "lives / items / money" from free text is wrong too often. |
| Remember after quit? | **Remembered and applied at the next start** (since 1.0.6; `start with these on` is **on** by default). With it off, the list shows them as off. | What the list shows as on must be on. A cheat that crashes at boot is caught by the crash guard (§5.3). |
| Built-in vs SD card? | **A user `.cht` on the SD card replaces the built-in file**; the user's own codes are always added on top. | User files are deliberate; own codes must survive any file swap. |
| Advanced doors? | **None** in either look. Every action is a row in the list or in the `Y` sheet. | Console UI rule: nothing hidden behind `advanced`. |

## 2. Entry points

### 2.1 Pause drawer row (both looks)

Row `cheats` in the `customize` group (Modern) / after `music` (Console). Chevron row, `A` opens the cheats screen. The value on the right:

| State | Value | Colour |
| :--- | :--- | :--- |
| some on | `3 on` | `accent_ink` |
| file found, none on | `48 available` | `muted` |
| several candidate files, none picked | `pick a match` | `muted` |
| nothing found, no own codes | `none` | `muted` |
| only own codes | `2 of mine` | `muted` |
| hardcore mode active | `off in hardcore` | `muted` |
| core can't use cheats | `not supported` | `muted`, row still opens (shows the reason) |

Help line (drawer bottom): `turn cheats on or off. they apply when you go back to the game.`

The value is computed once per drawer open (with the slot stats), never per frame.

### 2.2 Library options sheet (`Y` on a game)

Row `cheats`, value as above but without `on` counts unless `start with these on` is set: then `2 at start`. `A` opens the same screen with the top band `games › Super Mario World › cheats`. Toggles here only edit the start list (no core is running), so the screen turns `start with these on` on automatically when the first cheat is picked here and says so in the help line: `these turn on when the game starts.`

### 2.3 After resume

When the player leaves the drawer with at least one cheat on and the set changed, a toast: `3 cheats on`. At game start with `start with these on`: toast `2 cheats on from last time` (2 s).

## 3. Cheats screen

### 3.1 Structure (top to bottom)

1. Top band: title `cheats`, crumb `paused · <Game Title>` (user case), right meta `3 on`.
2. Tabs at `KB_TABS_Y`: `all 48` · `on 3` · `mine 2` (counts as tabular figures). `L1`/`R1` switch.
3. Optional filter chip under the tabs while a search is active: `“lives” · 4 found`.
4. List of cheat rows, with section labels where the file has them.
5. Help line under the list: a note about the focused cheat (§3.4).
6. Hint bar.

### 3.2 Rows

| Part | Content |
| :--- | :--- |
| Title | Description as in the file, user case kept. A leading `[tag]` (e.g. `[Multi]`, `[P1]`) is drawn as a muted chip before the title, so lists line up on the words. |
| Sub-label | Origin and notes, one line: `built-in` · `from sd card` · `mine`, plus `needs a restart` (§7) or `on after restart` (pending). |
| Right side | Toggle **position + check + word**: `kb_toggle` knob, a check glyph inside the knob when on, and the word `on` / `off` left of it. |
| Section label | `kb_section_label`, file text made a sentence only if it is all caps; otherwise as written. Not focusable. |

Rows keep file order. The `on` tab lists on-cheats in file order. The `mine` tab ends with an `add a code` row (plus glyph), always last.

### 3.3 Buttons

| Key | Action |
| :--- | :--- |
| Up / Down | move (auto-repeat, accelerates) |
| Left / Right | set the focused cheat `off` / `on` (no change if already so) |
| A | toggle the focused cheat; on `add a code` opens the form (§6) |
| X | search (keyboard). Second `X` while a filter is active clears it |
| Y | options sheet for the screen (§4.3) |
| L1 / R1 | previous / next tab |
| L2 / R2 | page up / down |
| B | back to the drawer (or the library sheet); clears a filter first if one is set |
| MENU | straight back to the game (in-game only) |

Hint bar: `A turn on` (or `turn off` when focused cheat is on) · `X search` · `Y options` · `B back`; right meta: position `12 / 48`. In the `mine` tab on `add a code`: `A add` · `B back`.

### 3.4 Help line copy

Never the code itself (user, 2026-12-26: "0x000" is not friendly). Who wants the codes turns on `Y` › `show codes in the list`.

- a name that is cut in its row: the whole name
- own code: `your own cheat. Y edits or deletes it.`
- every other cheat: `cheats that are on work when you go back to the game.`

## 4. States and wireframes

Sizes for both looks are in §9. Wireframes use the Modern grid; Console shows fewer rows, same order.

### 4.1 List

```
+------------------------------------------------------------------+
| cheats   paused · Super Mario World                        0 on  |  top band 70
|  [ all 48 ]  on 0   mine 0                                       |  tabs y 84
|  ITEMS ............................................. (label)     |
| +--------------------------------------------------------------+ |
| | Infinite Lives                             off  ( o   )      | |  focused row
| | built-in                                                     | |
| +--------------------------------------------------------------+ |
| | Have All Items                             off  ( o   )      | |
| | [Multi] Invincibility                      off  ( o   )      | |
| | Start on World 8                           off  ( o   )      | |
| |   needs a restart                                            | |
|  ...                                                             |
|  Cheats that are on work when you go back to the game.           |  help line
+------------------------------------------------------------------+
| (A) turn on  (X) search  (Y) options  (B) back           1 / 48  |  hint bar
+------------------------------------------------------------------+
```

### 4.2 List with some on

```
| cheats   paused · Super Mario World                        3 on  |
|  all 48   [ on 3 ]  mine 1                                       |
| | Infinite Lives                              on  (   v o)     | |  knob right, check
| | Have All Items                              on  (   v o)     | |
| | Moon Jump  (mine)                           on  (   v o)     | |
|  Cheats that are on work when you go back to the game.           |
| (A) turn off (X) search  (Y) options  (B) back            1 / 3  |
```

Top-band meta `3 on` and the `on 3` tab count use `accent_ink`. Empty `on` tab: `none on yet. turn one on in all.`

### 4.3 Options sheet (`Y`)

Bottom sheet, 2 px `control` edge. Rows (all visible, no doors):

| Row | Value / behaviour |
| :--- | :--- |
| `turn all off` | `3 on`. A turns all off at once; toast `all cheats off` (undo: `Y` again shows `turn back on (3)` for this screen visit). |
| `add a code` | opens the form (§6) |
| `edit this code` / `delete this code` | only when the focused row is `mine`; delete is red icon + verb, needs a second `A` (`press a again to delete`) |
| `start with these on` | toggle, default on. Sub: `cheats turn on when the game starts.` |
| `cheat file` | value `Super Mario World (USA)` / `sd card` / `none`. A opens the match picker (§4.5) |
| `show codes in the list` | toggle, default off; adds the code as the sub-label |
| `warn before the first cheat` | toggle, default on (§5.1) |

### 4.4 First-enable warning dialog

Shown when the first cheat is turned on in a game session, unless switched off (per game, §8.1, or the global toggle).

```
          +--------------------------------------------+
          |  turn on cheats?                           |  title
          |                                            |
          |  cheats can crash a game or break its      |
          |  in-game save. pocketos keeps a save state |
          |  from just before, called "before cheats". |
          |                                            |
          |  [ turn on ]   [ cancel ]                  |  focus on turn on
          |  [ turn on, don't ask again ]              |
          +--------------------------------------------+
```

`A` choose, `B` = cancel. On `turn on` the `before cheats` state is written first (§5.2), then the cheat is applied.

### 4.5 Match picker

Shown when the drawer value is `pick a match`, or from `Y › cheat file`.

```
| cheats › pick a cheat file    paused · Super Mario World (U) [!] |
|  we found more than one cheat list for this game.                |
| | Super Mario World (USA)                         48 cheats  >  | |  focused
| | Super Mario World (Europe)                      31 cheats  >  | |
| | Super Mario World (Japan)                       12 cheats  >  | |
| | Super Mario World 2 - Yoshi's Island (USA)      60 cheats  >  | |
| | search by name                                             > | |
| | no cheat file                                                | |
| (A) use this  (X) search  (B) back                       1 / 6   |
```

- Candidates: user case, file name without `.cht`; sub-label `close match` for fuzzy results.
- `A` picks, remembers in the state file, returns to the list with toast `using Super Mario World (USA)`.
- `search by name` / `X`: keyboard (title `search snes cheat lists`, submit `search`), live count via `osk_set_msg` (`12 found`), results in the same list.
- `no cheat file`: remembers "none"; the drawer then shows `none` (or `2 of mine`).
- No candidates at all: body text `no close matches. search by name, or add your own code.`

### 4.6 Own code form

```
| cheats › add a code                       paused · Super Mario World |
| | name          Moon Jump                                   >  | |
| | code          7E0DBE09+7E0DBF09                           >  | |
| |               snes: pro action replay (8 hex) or game genie  | |
| |               (xxxx-xxxx). join several with +               | |
| | turn it on now                              on  (   v o)     | |
| |              [ save ]                                        | |
| (A) change   (START) save   (B) cancel                          |
```

- `name` → keyboard, title `name this code`, placeholder `my code 1`, may stay empty (defaults to `my code N`).
- `code` → keyboard, title `snes code`, submit `next`, `maxlen` 120. On submit the code is checked against §6.1: unknown shape shows `this doesn't look like a snes code. save anyway?` under the field (warning, not a block).
- `save` writes the file (§8.1) and returns to the `mine` tab with focus on the new row; toast `code saved`.
- `B` with changes: `discard this code?` dialog (`discard` red / `keep editing`).

### 4.7 Empty

Shown in the list area (`empty_state` `COMPACT`), keys are focusable:

- no file, built-in database has this system: title `no cheats for this game`, body `pick a cheat list by name, or add your own code.`, keys `[ pick a list ]` `[ add a code ]`.
- no database for this system: body `add your own code, or copy a .cht file to sd1/cheats/<system>/.`, key `[ add a code ]`.
- core can't use cheats: title `this emulator can't use cheats`, body `the <core> core doesn't support codes.` (no keys). The drawer row then reads `not supported` with no chevron and A does nothing (help `this emulator can't use cheats.`).

### 4.8 Hardcore blocked

```
| cheats   paused · Super Mario World                 off in hardcore |
|                                                                  |
|            cheats are off in hardcore mode                       |
|   retroachievements hardcore doesn't allow cheats. switch to     |
|   softcore to use them. you keep this session's achievements.    |
|                                                                  |
|              [ switch to softcore ]                              |
| (A) switch   (B) back                                            |
```

`switch to softcore` asks once (`switch to softcore for this game? hardcore can only come back after a restart.` · `switch` / `cancel`). Turning hardcore on at game start skips remembered cheats and toasts `cheats off: hardcore mode`. (Applies once RetroAchievements lands, requirements §6.9.)

## 5. Safety

### 5.1 Warnings

- **First enable per game session:** dialog §4.4. `don't ask again` writes `ask=0` to the game's state file; the global toggle `warn before the first cheat` in the `Y` sheet and in `settings › games & apps` covers all games.
- **Per cheat:** sub-label `needs a restart` when the running core is on the restart list (§7). Never a second dialog per toggle.
- **Several on:** no extra warning; the top-band count is enough.

### 5.2 Saves

- **`before cheats` state:** an extra save-state slot written automatically (serialise is already in `retroarch.c`) the first time a cheat is turned on in a session, never overwritten while cheats are on. Shown in `load state` as its own picture with the label `before cheats` and the time. It does not use one of the five slots.
- **States saved while cheats are on** (slots and the auto slot) carry a mark: the load picker shows `cheats were on` under the slot time. Loading such a state does not turn cheats back on.
- **In-game (battery) saves:** not separated; the warning text says so. Undo is the `before cheats` state.
- **Quit with cheats on:** the auto slot is written as usual (marked). The quit row help line becomes `saves to the auto slot (cheats on) and returns to the library.`

### 5.3 Persistence

- Always remembered per game: the picked file, the on-list, `ask`, `start`.
- Applied at launch unless `start with these on` is off; then they are also shown as off. **Crash guard:** `<stem>.try` is written before the game gets its cheats and removed after ten seconds of play or when the game is left. Still there at the next start: the cheats are turned off for good and a message says `Cheats are off: the game stopped at its last start`.
- `turn all off` clears the on-list; `start` stays as set.

## 6. Own codes

### 6.1 Format hints per system

The help text under `code` and the soft shape check. Several codes join with `+` (RetroArch convention).

| System (tag) | Core | Hint copy | Accepted shapes |
| :--- | :--- | :--- | :--- |
| nes / fc | nestopia | `game genie (6 or 8 letters) or pro action replay (8 hex)` | `[APZLGITYEOXUKSVN]{6,8}`, `[0-9A-F]{8}` |
| snes | snes9x | `pro action replay (8 hex) or game genie (xxxx-xxxx)` | `[0-9A-F]{8}`, `[0-9A-F]{4}-[0-9A-F]{4}` |
| md / gen, sms, gg | genesis plus gx, picodrive | `game genie (xxxx-xxxx) or action replay (xxxxxx:xxxx)` | `\w{4}-\w{4}`, `[0-9A-F]{6}:[0-9A-F]{4}`, `\w{3}-\w{3}(-\w{3})?` (sms/gg) |
| gb / gbc | gambatte | `game genie (xxx-xxx-xxx) or gameshark (8 hex)` | `\w{3}-\w{3}(-\w{3})?`, `[0-9A-F]{8}` |
| gba | mgba | `gameshark, action replay or codebreaker (xxxxxxxx yyyyyyyy)` | `[0-9A-F]{8} ?[0-9A-F]{8}`, `[0-9A-F]{8} [0-9A-F]{4}` |
| ps / psx | pcsx rearmed | `gameshark (xxxxxxxx yyyy)` | `[0-9A-F]{8} [0-9A-F]{4}` |
| pce, ngp, ws, a26, a78, lynx | beetle / stella / prosystem / handy | `raw code (address:value)` | anything (no check) |
| arcade | fbneo, mame2003+ | not offered: `arcade cores use their own cheat files.` | — |

The checks only warn. Case is folded to upper, spaces around `+` trimmed.

### 6.2 Edit and delete

`Y › edit this code` reopens the form filled in. `Y › delete this code` (red, two presses). Database and SD-card cheats cannot be edited or deleted; the sheet hides those rows for them.

## 7. Applying and restarts

- Every toggle calls `retroarch_apply_cheats()` while paused; nothing waits for resume.
- Some cores apply certain codes only at load (ROM patches, e.g. Game Genie on some systems). The firmware carries a small table `restart_on_cheat` (core name → `always` / `game-genie codes` / `never`), verified per shipped core on the device. When a toggled cheat falls under it:
  - the row's sub-label becomes `on after restart`;
  - a banner row appears at the top of the list: `2 changes need a restart` · `A restart now` → the existing reset confirm (`press a again to reset`). After reset the codes are applied before the first frame.
- Turning a cheat off in a core that patched at load: same banner (`turning it off needs a restart`).

## 8. Engineering notes

### 8.1 Files and precedence

| Source | Path | Writable | Role |
| :--- | :--- | :--- | :--- |
| User file | existing chain: `<base>/cheats/<system>/<stem>.cht` … `/mnt/SD1/cheats/<TAG>/<stem>.cht` | user | If found, **replaces** the built-in file. |
| Built-in | `/usr/share/pocketos/cheats/<system>/<No-Intro name>.cht` + `index.tsv` | read-only | Only systems with a shipped core that implements `retro_cheat_set`. |
| Own codes | `/mnt/SD1/.pocketos/cheats/<system>/<stem>.mine.cht` (RetroArch `.cht` format) | UI | **Always appended** after the file above; tagged `mine`. |
| State | `/mnt/SD1/.pocketos/cheats/<system>/<stem>.state` | UI | Choices (below). |

State file (key=value, written on leaving the cheats screen and on quit, never per toggle; `dev_snapshot_active()` skips writes):

```
source=builtin:Super Mario World (USA)   # or: user | none | auto
atstart=1
ask=1
on=7E0DBE09|Infinite Lives
on=mine:Moon Jump
```

Cheats are re-identified by **code, then description**, not by index, so a changed or replaced file keeps the on-list where codes still exist; unknown entries are dropped silently.

### 8.2 Matching the built-in file

Run once per game session, lazily (§8.5):

1. User file found → done (`source=user`).
2. State file has `source=builtin:<name>` and that file exists → use it. `source=none` → no built-in.
3. Exact: `<stem>.cht` exists in the system folder.
4. Normalised key: lower-case; drop `(...)` and `[...]` groups; `&` → `and`; move a trailing `, the` to the front then drop leading `the `; non-alphanumerics → space; collapse spaces. Look up in `index.tsv` (`key \t file \t count`, built at image build time and sorted, so lookup is a binary search over one small file).
   - One file → use it (`source=auto`, not written until the user changes something).
   - Several → if the ROM name has a region tag that equals one candidate's, use it; else prefer `USA`, `World`, `Europe`, `Japan` only if exactly one carries it; else drawer shows `pick a match`.
5. No key hit → candidates for the picker by word overlap (Jaccard on key words, ≥ 0.5), top 8, labelled `close match`. Never auto-applied.

### 8.3 Limits and memory

- Replace the fixed `g_cheats[128]` (≈ 29 KB) by a growable array, cap **1024** entries; database files over the cap load the first 1024 with a list footer `showing 1024 of 1310`. Raise `desc` to 128 bytes; keep `code` at 128 for database codes, own codes ≤ 120 chars.
- Keep code-less `cheatN_desc` entries as section labels (`kind=section`) instead of dropping them.
- Search filters the in-memory list (case-folded substring on desc); no disk access while typing.

### 8.4 Image size

Ship only systems whose core applies cheats (expected: nes, snes, md/sms/gg, gb/gbc, gba, psx; verify pce, ngp, ws, a26, a78, lynx on device; arcade cores use their own formats and get none). Measure the folder against the 256 MB rootfs before enabling; if too large, pack each system as one read-only archive and extract only the matched file to `/tmp` on demand. Licence and attribution for the libretro cheat database go in `docs/libretro-cores.md`.

### 8.5 Performance and power

- No scanning at idle or at library browse. Nothing is read at game start unless the state file has cheats that are on (then: state file + one `.cht`).
- First drawer open per session: read the state file, try the user file, read one `index.tsv` (match) — result cached for the session; the drawer value comes from the cache.
- Opening the cheats screen parses the chosen `.cht` once. Static screen: redraw on input only.
- `retroarch_apply_cheats()` only on toggle, `turn all off`, reset and game start.

### 8.6 Module split (400-line cap)

`games_cheats.c` (list logic + input), `games_cheats_draw.c` (both looks), `cheat_store.c` (files, state, matching), `cheat_form.c` (own-code form + format table). Add each to `frontend/Makefile` `SRCS`. `games_menu_sub.c` drops `GMENU_CHEATS`.

## 9. Sizes per look

All text through `font_draw_ellipsis`; hints only via `shell_draw_hints()`; no raw `[A]` in bodies.

| Element | Modern UI (Keybed, v3) | Console UI (Roomy, v4) |
| :--- | :--- | :--- |
| Top band | 70 px, title 28 px semibold (−0.9 tracking), crumb 18 px | 76 px, title 32 px, crumb 24 px |
| Tabs | at y 84, 44 px high, 20 px label | at y 88, 56 px high, 24 px label |
| Filter chip | 36 px high, 16 px text | 44 px high, 20 px text |
| Section label | 16 px medium, muted | 20 px, muted |
| Cheat row | **64 px**, 8 px gap, x 32 w 960, radius 14 | **100 px**, 10 px gap, x 32 w 960, radius 22 |
| Row title | 20 px medium | 28 px semibold |
| Row sub-label | 16 px muted | 22 px muted |
| `[tag]` chip | 28 px high, 16 px text | 36 px high, 20 px text |
| Toggle | `kb_toggle` 56 × 30 + word 18 px | 72 × 40 knob + check + word 26 px |
| Focus | inverse plate (`inv_fill` / `inv_fg`), no ring | inverse plate (`inv_fill` / `inv_fg`) |
| Rows visible | 7 (list y 144–648) | 4 (list y 160–590) |
| Help line | 18 px muted, y 664 | 22 px muted, y 610 |
| Hint bar | 62 px, keycap chips 36 px, labels 18 px, meta 18 px | 72 px, keycaps 44 px (22 px letter), labels 24 px, meta 20 px |
| Sheet rows | 60 px, 20 px title, 16 px sub | 84 px, 28 px title, 22 px sub |
| Dialog | 640 px wide, 2 px `control` edge, title 24 px, body 20 px, keys 56 px high | 800 px wide, 2 px edge, title 32 px, body 26 px, keys 80 px high |
| Keyboard | `osk` panel `{112, 96, 800, 556}` | same panel, keys and text scaled by the text-size step |

Floors: Modern ≥ 16 px, Console ≥ 20 px everywhere.

## 10. Copy (all strings)

| Where | String |
| :--- | :--- |
| drawer row / values | `cheats` · `3 on` · `48 available` · `pick a match` · `none` · `2 of mine` · `off in hardcore` · `not supported` |
| drawer help | `turn cheats on or off. they apply when you go back to the game.` |
| library sheet | `cheats` · `2 at start` · help `these turn on when the game starts.` |
| tabs | `all` · `on` · `mine` |
| row subs | `built-in` · `from sd card` · `mine` · `needs a restart` · `on after restart` · `close match` |
| toggle words | `on` · `off` |
| hints | `turn on` · `turn off` · `search` · `options` · `back` · `add` · `use this` · `change` · `save` · `cancel` · `switch` · `choose` |
| help line | `code <code> · from the libretro cheat list.` · `code <code> · from your sd card.` · `code <code> · yours. y edits or deletes it.` · `… this game needs a restart for it to take effect.` |
| on tab empty | `none on yet. turn one on in all.` |
| search | keyboard title `search cheats`, placeholder `lives, items, …`, chip `“<text>” · <n> found`, no result `nothing matches “<text>”.` |
| sheet | `turn all off` · `turn back on (3)` · `add a code` · `edit this code` · `delete this code` · `press a again to delete` · `start with these on` · `cheats turn on when the game starts.` · `cheat file` · `show codes in the list` · `warn before the first cheat` |
| warning | `turn on cheats?` · `cheats can crash a game or break its in-game save. pocketos keeps a save state from just before, called "before cheats".` · `turn on` · `turn on, don't ask again` · `cancel` |
| picker | `pick a cheat file` · `we found more than one cheat list for this game.` · `<n> cheats` · `search by name` · `no cheat file` · `search snes cheat lists` · `<n> found` · `no close matches. search by name, or add your own code.` |
| form | `add a code` · `edit code` · `name` · `code` · `name this code` · `my code 1` · `snes code` · `next` · `turn it on now` · `save` · `this doesn't look like a snes code. save anyway?` · `discard this code?` · `discard` · `keep editing` |
| empty | `no cheats for this game` · `pick a cheat list by name, or add your own code.` · `add your own code, or copy a .cht file to sd1/cheats/<system>/.` · `pick a list` · `add a code` · `this emulator can't use cheats` · `the <core> core doesn't support codes.` · `arcade cores use their own cheat files.` |
| hardcore | `cheats are off in hardcore mode` · `retroachievements hardcore doesn't allow cheats. switch to softcore to use them. you keep this session's achievements.` · `switch to softcore` · `switch to softcore for this game? hardcore can only come back after a restart.` · `cheats off: hardcore mode` |
| restart | `2 changes need a restart` · `turning it off needs a restart` · `restart now` |
| saves | `before cheats` · `cheats were on` · `saves to the auto slot (cheats on) and returns to the library.` |
| toasts | `3 cheats on` · `2 cheats on from last time` · `all cheats off` · `code saved` · `code deleted` · `using <File Name>` · `cheats were turned off because the game stopped at start.` |

## 11. Test checklist

- [ ] Every state in §4 reachable with D-pad + ABXY only; `B` always steps back one level; `MENU` returns to the game from any level.
- [ ] ROM `Super Mario World (U) [!].sfc` auto-matches `Super Mario World (USA).cht`; a ROM with two equal candidates shows `pick a match`.
- [ ] SD-card `.cht` replaces the built-in list; own codes still appear in `mine`.
- [ ] Toggle → resume → effect visible; restart-list core shows the banner and applies after reset.
- [ ] First enable writes `before cheats` once; it loads back with cheats off.
- [ ] Quit and relaunch: cheats off, on-list remembered; with `start with these on` they apply and toast.
- [ ] No disk reads at idle or library browse (`strace`); drawer open reads ≤ 3 small files once per session.
- [ ] Snapshot both looks, three themes: text ≥ 16 px (Modern) / ≥ 20 px (Console), no raw brackets, chrome in sentence case.

## 12. As built (Dec 2026)

**Data.** libretro-database `cht/` at commit `493bd57d76085920649f3e2e07fb14c766fc638b` (CC BY-SA 4.0), only systems with a shipped core, packed by `scripts/pack-cheats.py` into `/usr/share/pocketos/cheats/<sys>.pak` (one zlib stream per unchanged `.cht`) + `<sys>.idx` (sorted `key \t name \t offset \t packed \t raw \t cheats`), ~8.9 MB, plus `LICENSE` and `SOURCE` (Buildroot package `pocketos-cheats`; attribution in `docs/libretro-cores.md`). This replaces the `index.tsv` + one-file-per-game layout of §8.1 / §8.4. `POCKETOS_CHEATS_DIR` points the UI at another folder (desktop tests). System names are the ES-DE folder names; console tags map in `cheat_sys_for_tag()` (gen / md → megadrive, sms → mastersystem, gg → gamegear, …). Arcade, MAME, FBNeo, Neo Geo and ports get no list.

**Matching (§8.2).** `cheat_norm_key()` in C is identical to `norm_key()` in the packer (checked on all 15 080 index entries). Lookup binary-searches the `.idx` on disk (about 18 small reads), then inflates one stream. Among the files with the ROM's key: exact stem first; then files **without** a code-format tag (`(Game Genie)`, `(Action Replay)`, `(GameShark)`, `(Code Breaker)`, `(Rumbles)`, …); then the ROM's region (GoodTools `(U)`/`(E)`/`(J)`/`(W)` count); then USA > World > Europe > Japan; ties → most cheats. The best one is **always auto-picked** (`source=auto`), so `pick a match` only appears when there is no key hit but close matches exist (word Jaccard ≥ 0.5, top 8, never auto-applied). Real data: `Super Mario World (U) [!]` → `Super Mario World (USA)` (over `(Rumbles)`, `(USA) (Game Genie)`, `(World) (Action Replay)`); `Legend of Zelda, The - A Link to the Past (U) [!]` → `… (USA)`; `Chrono Trigger (U) [!]` → `Chrono Trigger (USA)`; `Super Mario Wrld` → picker with `Super Mario World (USA)` first.

**Precedence.** An explicit pick in the picker (`source=builtin:<name>`) wins over everything, including an SD-card `.cht`; otherwise the SD-card file (same path chain as before, plus `cheats/<es-de system>/`) replaces the built-in list; `source=none` drops the built-in list but still uses an SD-card file. Own codes always follow. Code-less entries are section labels (not focusable, hidden while searching and in the `on` / `mine` tabs).

**PSP (2026-12-25).** The built-in list for `psp` is the CWCheat database below (in the image since 2026-12-26). Also read: the user's `cheats/psp/<file name of the game without its ending>.cht`, and own codes. A code is CwCheat text in RetroArch's form, `_L 0x20123456 0x00000001`, several joined with `+`. Codes are kept whole whatever their length (they were cut at 128 characters before); one longer than 95 characters cannot be typed or edited in the form, only renamed (`this code is too long to edit here`). Our PPSSPP patch `0020` keeps the codes in memory and runs them on the game's own thread, whatever the core option "Internal Cheats Support" says, and writes no cheat file into the PSP folder. Codes that patch the game's program stay in its memory when they are turned off, and in save states: turn them off, then start the game again from its own save.

**PSP database.** `python3 -I scripts/pack-psp-cheats.py <cheat.db> <out dir>` turns a CWCheat `cheat.db` into `psp.idx` + `psp.pak` (the format above). `os/package/pocketos-cheats` fetches the database at a pinned commit and puts the pair in the image (user decision 2026-12-26: nobody should have to look for cheats on the internet; the database states no licence, `SOURCE` beside it says so and where it comes from; take the PSP lines out of the package if somebody who made it objects). A pair in `<SD1>/.pocketos/cheats/db/` is used instead, also an older one. The folder of the card the game is on is looked at first, then SD1's; a list there is used instead of the built-in one for any system, and its rows say `Cheat list` (2026-12-26; "From SD card" confused the user; a `.cht` of the user says `Your file`). Codes fit one release of a game only, so each release has two index lines: its disc id (`ucus 12345`) and its title. The UI reads the disc id from `PARAM.SFO` in the `.iso`, `.cso` or `.pbp` (`cheat_psp_id.c`, a few small reads when the cheats row is first shown) and uses that list by itself. A title match, and any `.chd`, only offers lists (`pick a match`): codes of another release may do nothing or crash the game. Nothing is ever on by default. The converter leaves out cheats with unfinished lines (`0x0000XXXX`), joins notes to the cheat above them and turns headings into section labels.

**Sega Saturn (2027-01-01).** Built-in list as for the others, from `scripts/pack-saturn-cheats.py` (`docs/libretro-cores.md`, "Cheat database"). A code is `xxxxxxxx yyyy`, several joined with `+`. Like Dreamcast, a list is only taken automatically when its region is the disc's (`cheat_sat_id.c` reads it from the disc, whatever the file is called); other ones are offered under `pick a match`.

**`start with these on` (fixed 2026-12-25, all systems):** `retroarch_start()` applied the list before the game counted as active, which did nothing, while the toast said `2 cheats on from last time`. It is applied right after now.

**On again at the next start (fixed 2027-01-01, for 1.0.6, all systems):** up to 1.0.5 `start` was 0 unless somebody switched it on, yet the list showed the remembered cheats as on: on in the list, not in the game. The state file says `atstart=` now; the old `start=` is not read, since its 0 was nobody's choice. `scripts/test-cheats.sh`.

**Files.** Own codes and state live under `<POCKET_FILES_ROOT>/.pocketos/cheats/<sys>/` (`/mnt/SD1` on the device). The state file is written only when something changed, when the cheats screen closes and in `retroarch_stop()` (covers every quit path), never in snapshot mode. The two global toggles (`warn before the first cheat`, `show codes in the list`) are stored in `.pocketos/cheats/cheats.conf`, not in `settings.conf`; `settings › games & apps` does not show the warn toggle yet.

**Power.** Nothing is read at library browse or idle. At game start only `<stem>.state` is read (one small file) to learn which cheats are on; if there are any the list is built and applied before the first frame. The first drawer open builds the list (state, user file chain, one index lookup, one inflate); the drawer value is cached per open.

**Saves (§5.2).** `before cheats` is a seventh state file `<rom>.state.cheats` (`GST_CHEATS` in `games_state.h`), written once per session just before the first cheat turns on (also when the warning is off), without a toast. The load picker shows it as a seventh cell (the grid scrolls by rows); loading it turns cheats off. States saved with cheats on carry `'C'` in byte 8 of the thumbnail header and show a `cheats were on` chip on the picture.

**UI.** Full-screen cheats screen with its own band and hint bar (`games_cheats_*`), both looks per §9 from `ui_m()`, focus plate `kb_focus_slide_dy` in list space (rides the scroll; a held D-pad jumps, `gui_slide_hold`) (MO_FOCUS), list scroll MO_SCROLL, sheet MO_SHEET. The whole pause drawer and its sub-views (display & sound, core options, save-state slots; the audio mix sub-view and lite player are gone) have a Console UI version (520 px drawer, 84 px rows with icon tiles, game picture + help card on the right; `games_pause_con.c`, `games_pause_ui.c`), same rows as Modern UI. Differences from the spec: the filter chip is drawn at the right end of the tab row (no layout jump); tab counts are not blue; the own-code field takes up to 95 characters (keyboard limit), not 120; the console toggle is the kit's 88 × 50.

**Open (TODO).**
- **Hardcore (§4.8):** not built; needs RetroAchievements first. `cheat_store_value()` has no `off in hardcore` state yet.
- **Restart table (§7):** not built; the `restart_on_cheat` table needs each shipped core verified on the device. No `needs a restart` sub-labels or banner yet.
- **Library entry (§2.2):** the `cheats` row in the library options sheet (`games_opts.c`) and its `2 at start` value are not built.
- **Start toast (§2.3):** `cheat_store_take_start_msg()` returns `2 cheats on from last time` once; `game_overlay_screen.c` must show it after `retroarch_start()`.
- **Load toast:** loading `before cheats` still toasts `loaded slot 6` (`poll_states()` in `game_overlay_screen.c` should say `loaded before cheats`).
