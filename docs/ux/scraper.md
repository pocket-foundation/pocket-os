# Covers (game art): the app, review, fix a match

**Covers app (user decision and built 2026-12-26, this part wins over everything older below).** A friend of the user pressed "scrape this system" and lost the progress. So getting covers is one app now, and **every start opens the page that shows it running**. Approved preview: `docs/covers-app-mock.html`.

- **Where:** fourth tile on the games shelf after Emulation settings (Modern: rail entry, `WALL_TAB_COVERS`, pane says how many games have a cover). Also Settings › Covers and the running mark. `DOMAIN_COVERS`.
- **Start:** `A` on `Get all missing covers` or on a system; on a wall `Y` › `Covers` under `This system` opens the app on that system, `A` starts it (user decision 2026-12-26: one more press, but the same name means the same page everywhere). `B` leaves, the job goes on; `A` pause / go on, `X` twice stops (what was downloaded stays).
- **Three tabs:** `Covers` (big number, time left, newest cover, systems: done, running with a bar, next; a job for **one** system lists its finished games instead, newest first, with cover and result), `To fix` (games of all systems that wait for the user: suggestions first, then not found), `Options` (one list: pictures, details, matching).
- **Words:** `N missing` = never looked for; `N to fix` = looked for, needs the user (pressing get again is not the way); `No details`; `Complete`. The `Y` menu uses the same words under `Covers`.
- **`Y` on a system:** get missing / look again, details again, say yes to all suggestions, leave out, delete its covers (asks first).
- **Code:** `covers_app.c` (tabs, buttons), `covers_model.c` (states, rows, words), `covers_draw.c`, `covers_fix.c`, `covers_opts.c`, `covers_sheet.c`, `art_data.c` (the to-fix list), `art_plan.c` (`art_begin()` starts a job), `art_box.c` (picture box, question). `pocket-scraper run` prints `plan <folder> <todo> <done before>` per system after `start`, so the page knows what comes next; the UI works without it.
- **Test:** `scripts/test-covers.sh` (real UI, made-up helper, both looks).

The hub (§4), the option tabs (§5) and the system screen (§7) below describe the screens this app replaced (`art_hub*.c`, `art_rows.c`, `art_options.c`, `art_system*.c`, `art_sheets*.c` are gone). Rules (§1, except where it lives), states (§3), job rules (§6), the fix sheet's search (§8, §9) and the helper's contract (§12, §13) still hold.

**Art & details (2026-12-23):** the feature gets two things and says so everywhere: pictures ("art") and details (year, maker, genre, players). The hub counts both, one key gets whatever is missing, and "get the details again" exists for all games, one system and one game; none of the details actions touch a cover. See §3.1 (words and counts), §4.1 (overview), §5.4 (details jobs), §8.1 (one game), §10.1 (system sheet). Where older text below says `get missing art` or the tab `get art`, read `get art & details` and `overview`. UI checked with desktop snapshots (both interfaces, console text at 130 %) against the fake states of §12.1; not yet run against the new CLI scopes or on the handheld.

**Status (2026-12-13):** implemented; libretro only (user decision 2026-12-13: ScreenScraper is cancelled and removed, there is no source selection). The hub is five tabs (§4, §5); names and details come from libretro-database (§13). Not yet tested on the handheld as a whole (CLI unit-tested in the build container, UI checked with desktop snapshots in both interfaces; the game list download was checked by hand against the real files, not on the device). Earlier decisions (2026-12-06) stand: similar names held for review, the job may keep the handheld awake on battery (refuses <= 15 %, pauses <= 10 %), arcade list bundled (CC BY-SA 4.0, see NOTICE), `compact` pictures only, letter jump on the wall, hosted art lists.
**Code:** `daemons/pocket-scraper/src/*.rs` (CLI: `run.rs`, `cmds.rs`, `results.rs`, `job.rs`, `source.rs`, `index.rs`, `names.rs`, `arcade.rs`, `db.rs`, `conf.rs`), `frontend/src/core/art_job.c` (+ `art_proc.c`, `art_cmd.c`, `art_job_parse.c`, `art_fake.c`), `core/art_job_text.c` (job words outside the hub), `core/art_one.c` (one game), `core/osk.c`, `shell/shell_art.c`, `domains/games/art_*.c` (`art_hub.c` tabs + input, `art_hub_draw.c`, `art_hub_text.c` the overview's words, `art_details.c` detail counts and their words, `art_rows.c` the one row for both interfaces, `art_options.c`, `art_conf.c`), `games_art.c`, `games_opts.c`.
**Differences from this spec:** systems, kinds, cover and "which games" are kept in `<card>/.pocketos/game-art.conf`, what pocket-scraper must read again on resume in `<card>/.pocketos/scraper.conf` (`region`, `hash`, `unsure`, `details`; old `source` / `ss_*` lines are ignored); the "system" review is a view of the hub screen (one domain, `B` returns to the hub); the storage line in settings → storage is not done (the system sheet shows space per system); `try again` on the not found tab re-runs that system with scope `retry`; heat pause does not yet drop to 1 download at a time; year, publisher, genre and players are saved in gamelist.xml but no PocketOS screen shows them yet.
**Name:** users never see the word "scraper". The feature is called **game art** everywhere in chrome. This file keeps the engineering name.

**Goal:** a person with 3,000 games on a card presses one key, puts the handheld down, and comes back to a library with covers. For the games that did not match, fixing one takes under 20 seconds and never needs a computer.

Problems this fixes:

1. A file name that does not match the art list gets no cover, and the user has no way to say which game it is.
2. A big library has no overview: no counts per system, no estimate, no list of what failed.
3. The job dies when the user leaves the games wall (`B` stops it) and starts from nothing after sleep.
4. Wrong art can never be removed or replaced.

---

## 1. Rules for every game art surface

| Rule | Detail |
| :--- | :--- |
| Words we never show | scraper, scrape, index, metadata, gamelist, xml, cache, rate limit, api, http codes, No-Intro, libretro (except in the one source line), hash, fuzzy, confidence, percent scores. Say **game art**, **box art**, **art list**, **name**, **found**, **not found**, **check**. |
| Never by itself | Nothing touches the network until the user presses a key that says so (`get missing art`, `search`, `resume`). Opening the hub only counts files on the card. |
| One job | At most one `pocket-scraper` process, one job. It belongs to the shell, not to a screen: it keeps running on every screen and while the screen is off. |
| Never rename or move a ROM | "change the name shown" writes the display name only. File names on the card are never changed. |
| Never show wrong art silently | Art for a name that is only similar is held back until the user says yes (§7.3). |
| Only our files are deleted | Remove / delete actions touch only images PocketOS downloaded (recorded in the results file, §12.3). Art the user copied or scraped on a computer is never deleted. |
| The UI writes nothing | Every change to media, names or results goes through `pocket-scraper` subcommands (§12.2). The UI only spawns it and reads lines. |
| Never block the UI thread | Counting, searching, downloads and deletes run in the child process. Lists stay navigable. |
| Copy | Sentence case (AGENTS.md; the examples below are older and lowercase). File names and game titles keep their case, clipped with `font_draw_ellipsis()`. Counts use `font_draw_tnum()` with thousands separators (`2,312`). |
| Focus | One focus: the wall under the options sheet, the hub under a sheet, and a sheet under a dialog or the keyboard draw inside `kb_focus_suppress(1)` … `(0)`. |
| Colour | Blue `accent` only on the one primary key per surface. Red `danger` only on `delete art`. Status words are `text` / `muted` ink; `esc_ink` (ok) only for `complete`. No state is carried by colour alone. |

## 2. Where it lives

*Replaced 2026-12-26: Covers is an app in Games, see the top of this file.*

Three doors, one screen. The hub is a normal shell screen (`shell_push`), so `B` returns to wherever the user came from with the cursor kept.

| Door | Path | Why |
| :--- | :--- | :--- |
| **Games (main)** | games wall → `Y` options → `art & details` | Users notice missing covers on the wall. The door is where the problem is seen. |
| **One game** | games wall, a game focused → `Y` options → `fix art or name` | Opens the fix sheet (§8) for that game directly. No hub visit needed. |
| **One game, again** | games wall, a game focused → `Y` options → `get details again` / `get art & details` | Asks for that game's details again, and its art when it has none (§8.1). The blank year and maker are noticed on the game, so the action is on the game. |
| **Settings** | settings → `games & apps` → `game art and details` (value `1,840 / 2,312`, sub-line `covers and names for your games`) | Where people look for "library" features and storage. Same screen, pushed. |

Not on Home: it is a maintenance task, not an app. Not only in settings: nobody would find it there.

### 2.1 Games options sheet (columns, 2026-12-23)

**Rule and rows since 2026-12-26 (wins over the table below).** A name opens a page, a verb does it now, and the column heading says for how many games.

- **This game:** `Add to favorites` / `Remove from favorites`, `Mark as finished` / `Mark as not finished`, `Start fresh`, `Cover and name` (§8), `About this game`.
- **This system:** `Covers` (always there; `4 missing`, `3 to fix`, `12 without details`, `Nothing missing`, `Left out`, or how far its job is), `Show as a list` / `Show as pictures`, `BIOS files`.
- `BIOS files` in both columns opens Emulation settings › BIOS files; under `This system` with the files of that system on screen.
- **All games:** `Covers`, `BIOS files`, `Rescan rom folders`, `Find a game`.

`games_opts.c`: up to three columns that say what each choice is about; a column with nothing to show is left out. Left / Right keep the row, A runs and closes, B or Y closes.

| this game / `<title>` | this system / `<full name>` | all games / `every system` |
| :--- | :--- | :--- |
| `add to favorites` / `remove from favorites` | `get art & details` + `missing 32 art · 292 details` / `32 missing art` / `292 missing details` (something to get, no job) | `pause game art` / `resume game art` (`pause details` / `resume details` for a details job) + `412 / 2,312` (a job exists) |
| `start fresh` + `your spot is kept` (it has an auto save, can start, and resume games is not off) | `show as a list` / `show covers` | `art & details` + the same counts / `nothing missing`: the hub (§4) |
| `fix art or name` (not ports): the fix sheet (§8) | `bios files` + status (systems that use one) | `bios check` |
| `get details again` + `your cover is kept` / `details missing` (the game has art), or `get art & details` + `art missing` / `both missing` (it has none); not ports: §8.1 | | `rescan rom folders` |
| `about this game` | | `find a game` + `search by name` |

A sub-line that does not fit its column shrinks to 16 px before it is cut (counts are never cut at large text).

Recents have no middle column; on favorites it is headed `favorites` and holds the view row; ports have none; the shelf and the rail have no game column; the PortMaster tile shows `all games` only. `start fresh` is never first: Y then A must not start a game.

Footer line: `art and details from libretro · free · needs wi-fi`. Hint bar: `[A] select  [B] close`.

**Wall changes:** `B` is `back` again (it no longer stops the job; the job survives). The hint-bar right meta shows `art 412 / 2,312` while a job runs. Covers still pop in (cache flush at most every 2 s).

## 3. Words for a game's state

One state per game per system, stored in the results file (§12.3). The score is internal; users see only the word.

| Internal | Score | Shown as | Meaning |
| :--- | :-: | :--- | :--- |
| `new` | – | `not tried yet` | never looked up |
| `found` | 90–100 | `found` | same name, or same name ignoring case / revision |
| `found` + `region` flag | 80–89 | `found · other region` | same game, art from another region |
| `check` | 50–79 | `check this one` | name is only similar; art is held back, not on the wall |
| `miss` | < 50 | `not found` | nothing close in the art list |
| `manual` | – | `picked by you` | the user chose the art (§9) |
| `own` | – | `your own art` | art exists that PocketOS did not download |
| `skip` | – | `skipped by you` | "don't look for art" is on |
| `error` | – | `couldn't download` | found but the download or the write failed; retried next run |

Hub counts: **games** = all; **with art** = `found` + `manual` + `own`; **missing** = games − with art; **to check** = `check`; **not found** = `miss`.

### 3.1 Details: words and counts

Details are year, developer / publisher ("maker"), genre and players, from the game list (§13). They are counted apart from art, per system, by `status` (§12.2):

| Count | From | Shown as |
| :--- | :--- | :--- |
| **have details** | `with_details`: games with a year or a maker | `433 of 2,312 games have details` (details tab) |
| **no details exist** | `no_info`: asked in the last 14 days, the game list has nothing | `no details exist for 212 games`, row word `no details exist` when it is the whole system |
| **missing details** | games − have − none | `1,879 missing details`; this is what `get art & details` / `get details` fetches |

Rules:

- Chrome says **art & details** on doors, keys and titles; a line about one of them names that one. Never "metadata".
- A number that cannot go down is explained where it stands: `no details exist for N` sits beside the counts in the hub display, in the finish line and in the finish toast. Sega CD has no details at all and many NES games have none: the user must not be invited to press again.
- When nothing is left to get, the main key reads `look again` and is drawn as a plain key, not in the accent colour.
- An old summary without these counts (`with_details` absent) is "not counted", not zero: the hub shows the art lines only and the key still reads `get art & details`.
- With year, genre and players all switched off (details tab) details are not wanted: no detail counts are shown and the details actions answer `turn on a detail first: year, genre or players`.
- No details action ever changes a cover, and none changes a game name that is set.

---

## 4. Hub screen — `games / art & details`

*Replaced 2026-12-26 by the Covers app (top of this file).*

Full shell screen, five tabs on `L1`/`R1` (wraps). Both interfaces draw the same rows (`art_rows.c`, sizes from `ui_m()`): Console UI rows are 100 px (two lines) or 78 px (one line), Modern UI 64 / 56 px. Every option is a row on a tab: no "advanced" door. Defaults work: `A` on `get missing art` with nothing changed gets box art, names and details for every system. Everything comes from libretro (thumbnails + database): free, no account, no source to choose.

| Tab | Holds | Rows |
| :--- | :--- | :--- |
| `overview` | status display, keys, the picked systems with their progress | §4.1 |
| `systems` | tick list of every system with games | §4.2 |
| `pictures` | kinds of picture, which one the wall shows, which games | §5.1 |
| `details` | get the details again, what goes into the game list | §5.1, §5.4 |
| `matching` | match by file, region, similar names, help | §5.1 |

`B` always leaves the hub; the job keeps running. A muted note above the hint bar explains the focused row (option tabs).

### 4.1 `overview`

```
[ overview ] systems  pictures  details  matching
┌──────────────────────────────────────────────────────────────┐
│ 949 missing art · 1,879 missing details                      │ display
│ no details exist for 212 · 5 of 6 systems picked · 65 MB used│
└──────────────────────────────────────────────────────────────┘
[ get art & details ]   [ check 31 ]   [ not found 43 ]          keys
 GBA  game boy advance                    4 to check · 380 / 412
 SNES super nintendo               237 missing details · 301 / 538
 MD   mega drive                        no details exist · 166 / 166
```

Sizes: the system list shows at least 5 rows in both interfaces. Console UI: a 100 px display (taller at large text so two lines stand above the bar), 64 px keys and the one-line rows shrink from 78 px to what fits 5 (about 61 px, never under 60 px; `art_rows_draw()`); modern rows are the two-line 64 px rows.

| Key | Shown | `A` | `X` | `Y` |
| :--- | :--- | :--- | :--- | :--- |
| main key (labels below) / `pause` / `resume` | always | start (§5.2) / pause / resume | stop (dialog §6.4) while a job exists | no job: the sheet of all picked systems (§10.1), hint `[Y] more` |
| `check N` | N > 0 | first system with games to check, on its `to check` tab (§7) | – | – |
| `not found N` | N > 0 | first system with games not found, on its `not found` tab: `A` there opens the fix sheet (§8), `X` tries the list again | – | – |

The main key gets whatever is missing; nobody has to pick a scope (`art_auto_scope()`):

| Library | Label | Starts |
| :--- | :--- | :--- |
| games without art | `get art & details` (`get missing art` when no detail is missing or wanted) | `--scope missing --with-details` (or `retry` when `which games` says so): art for games without it, details for every game that lacks them |
| all art there, details missing | `get details` | `--scope details`: no picture is asked for |
| nothing missing | `look again` (plain key) | `--scope retry --with-details` |

Start checks on this screen first: no system picked → toast `pick at least one system`, lands on `systems`. Then the checks of §5.2 (wi-fi, clock, battery, space).

System rows = the picked systems, in the wall's order. `A` opens the system's games (§7), `Y` its sheet (§10.1). Status word while a job exists, from the job's own lines: `waiting` (not reached) → `getting art…` / `getting details…` + `done / to do` (+ bar in Modern UI) → `28 found, 4 not found, 2 to check` / `278 added, 14 none exist`; `paused` when the job stopped inside it. Otherwise: `N to check` → `N not found` → `N missing` → `N missing details` (the fraction beside it then counts details) → `no details exist` (the whole system) → `complete`.

Display by state:

| State | Line 1 | Line 2 |
| :--- | :--- | :--- |
| Counting | `counting your games…` | |
| Idle, both missing | `949 missing art · 1,879 missing details` | `no details exist for 212 · 5 of 6 systems picked · 65 MB used` |
| Idle, art missing only (or details not counted) | `1,363 of 2,312 games have art` | `949 missing · 5 of 6 systems picked · 65 MB used` |
| Idle, details missing only | `all games have art · 1,137 missing details` | `52 MB used` |
| Idle, all done | `all 2,312 games have art & details` | `182 MB used` |
| Idle, all done, some without details | `all 1,116 games have art` | `no details exist for 180 games: nothing more to get` |
| Running | `getting art & details · 412 / 2,312` / `getting details · 412 / 1,562` + bar | `snes · Super Metroid (Japan, USA) · about 14 min left` |
| Paused / waiting | `paused · 412 / 2,312` / `details paused · 412 / 1,562` | reason (§6.3) |
| Finished, art | `done · 441 found, 31 not found` | `12 to check · 3 couldn't download · 182 MB used` |
| Finished, art and details | `done · 441 art found, 1,180 details added` | `31 art not found · 12 to check · no details exist for 212` |
| Finished, details | `done · 1,180 details added` (`updated` after "again"; `no new details`) | `no details exist for 212 games` / `your covers were not changed` |
| Error | `stopped · 412 / 2,312` | the message (§11) |

### 4.2 `systems`

Row 1 `all systems` (`5 of 6 picked`, value `missing 949 art · 1,879 details`): `A` = all / none (tick shows a dash when some). Then one row per system: tick, badge (`games_icon_draw_box`), name, `412 games · 18 MB`, and `missing 32 art · 292 details` / `237 missing details` / `complete` + `380 / 412`. `A` ticks, `X` opens its games (§7), `Y` its sheet (§10.1: get what is missing, get the details again, space used, delete art for this system). A system no source covers (`ports`) is listed dimmed with `no art list`. While a job exists `A` answers `stop the job first to change the systems`. Hint-bar meta: `5 of 6 systems`.

---

## 5. Choosing what to get

### 5.1 Option tabs

`A` toggles or steps a row, `Left`/`Right` step a value row. Changes are refused with `pause first to change this` while the job runs; systems, kinds and `which games` belong to the job and need `stop` first.

| Tab | Row | Values (default first) | Note |
| :--- | :--- | :--- | :--- |
| `pictures` | `box art` | on / off | the wall's cover |
| | `screenshots`, `title screens` | off / on | |
| | `cover shows` | `box art` · `screenshot` · `title screen` | what the wall shows first; the others when it is missing (`games_cover.c`) |
| | `which games` | `only missing` · `also try not found again` · `replace everything` | `replace everything` asks first (§6.4) and also writes names and details again; art picked or copied by the user, names typed by the user and skipped games are never touched |
| `details` | `get the details again` (first row, value `covers are kept`) | – | asks first (§5.4); above the note: `433 of 2,312 games have details · none exist for 212` |
| | `game names` | on / off | the official title from the game list (§13) or the arcade list, in gamelist.xml |
| | `tidy file names` | on / off | when no better name: the file name without `(USA)`, `(Rev 1)`. Files are never renamed |
| | `year and publisher`, `genre`, `players` | on / off | from the game list (§13); written where missing |
| `matching` | `match by file` | on / off | reads each file up to 64 MB once (CRC32) and looks it up in the game list (§13); off = file names only |
| | `region` | `usa first` · `europe first` · `japan first` · `world first` | box art when the file's own region has none; the file's own region always wins |
| | `similar names` | `ask me first` · `use them` | §7.3 |
| | `how games are matched` | – | help panel §9.4 |

No logos row: libretro has logo sets for only some systems (about half of the GBA games, none for Game Boy Color or arcade) and no PocketOS screen shows them. No descriptions or ratings: libretro has none.

At least one kind of picture stays on. The `pictures` tab shows the estimate (§5.3) above the note.

### 5.2 Start

`A` on `get missing art` (hub or options sheet):

1. Checks, in order; the first that fails shows its message and nothing starts (§11): rom folder, card writable, Wi-Fi, clock, battery, free space.
2. **Small job** (≤ 150 games and ≤ 10 MB): starts at once, toast `getting art for 32 games`.
3. **Large job:** confirm dialog, `kb_panel` `{192, 214, 640, 340}`:

```
┌─ get art for 2,312 games? ───────────────────────────────┐
│  about 120 MB · about 20 min · needs wi-fi               │
│                                                          │
│  it keeps going while you do other things, and pauses    │
│  while you play a game or the handheld sleeps.           │
│                                                          │
│        ┌──────────────┐      ┌──────────────┐            │
│        │    start     │      │  not now     │            │
│        └──────────────┘      └──────────────┘            │
└──────────────────────────────────────────────────────────┘
```

Title 24 px SemiBold; body 18 px, 26 px line height; keys `200 × 56`, `start` blue with default focus, `not now` `surface_2`. Hint bar: `[A] select  [B] not now`.

Titles and first body line by what will be fetched (`art_start_words()`): `get art & details?` + `art for 949 games, details for 1,879 · about 55 MB · about 35 min · needs wi-fi`; `get details for 1,137 games?` + `about 3 min · needs wi-fi · your covers are kept`; `get art for 949 games?` as above.

### 5.3 Estimate

| Number | Rule |
| :--- | :--- |
| Games | games in the included systems whose state is in scope (`new`, `error`; plus `miss` for `also try not found again`; plus `found` for `replace everything`), rounded to 2 significant digits above 1,000 with `about` |
| Size | games × mean bytes per kind. Seeds for `compact`: box art 50 KB, screenshot 30 KB, title screen 25 KB (`full`: ×3.5). Replaced by the measured mean from the results file once 50 files exist. Shown as `~24 MB`, `~1.2 GB` |
| Time | games × 0.5 s for the first run (2 downloads at a time, ≥ 250 ms apart), replaced by the measured rate of the last job. Buckets: `under a minute`, `about N min` (rounded to 1 below 10, to 5 above), `about N hours` (rounded to half) |

The seeds are guesses; measure on the handheld with a real card before release and fix the constants. A details lookup is counted at 150 ms a game (`SEED_DET_MS`, a guess: no download per game, one file read when `match by file` is on) and needs no space check.

### 5.4 Details jobs

Two jobs look up details only. They ask for no picture and change none.

| Job | Reached from | CLI | Games |
| :--- | :--- | :--- | :--- |
| **get details** | the main key when only details are missing; `get what is missing` in a sheet | `run --scope details` | games without details that were not asked in the last 14 days |
| **get the details again** | hub › `Y` on the main key › `get the details again` (all picked systems); `details` tab, first row; a system's sheet (§10.1); one game (§8.1) | `run --scope details-all` | every game: the game list is fetched again and year, maker, genre, players are replaced where it has a value |

`get the details again` always asks first, `not now` focused:

```
┌─ get the details again? ─────────────────────────────────┐
│  year, maker, genre and players of 2,312 games are       │
│  looked up again and replaced where the game list has    │
│  them. your covers and game names are kept.              │
│  about 6 min · needs wi-fi                               │
│        ┌──────────────┐      ┌──────────────┐            │
│        │   not now    │      │  get again   │            │
│        └──────────────┘      └──────────────┘            │
└──────────────────────────────────────────────────────────┘
```

Start toast `getting details for 1,137 games`. The job pauses, resumes, waits and shows in the top bar like an art job (§6); its words say `details` instead of `art` (§6.2). Which fields are written follows the `details` tab.

---

## 6. A job that keeps going

### 6.1 Lifecycle

`idle → running ⇄ paused → done | stopped`. A job is a plan (systems, kinds, scope, size) plus a position, saved in `job.txt` (§12.4) after every finished system and at least every 25 games.

| Event | What happens | What the user sees |
| :--- | :--- | :--- |
| Leaves the hub / any screen change | nothing; job runs | top-bar mark (§6.2) |
| Screen turns off (idle timeout) | job runs | nothing |
| Power dialog › sleep | `SIGTERM` before Wi-Fi is suspended; state kept | on wake: mark shows paused, then running once Wi-Fi is back (up to 30 s), toast `getting game art again` |
| Wi-Fi drops | scraper exits 3; state `waiting for wi-fi`; `idle_busy` released | toast `game art paused: no wi-fi`; resumes by itself when Wi-Fi returns in this session |
| Art list limit reached (§6.5) | systems with a list keep going; the rest wait | `waiting for the art list · ready at 15:40` on those rows; job ends `done` for the others |
| Server busy (429 / 5xx on downloads) | back off 30 s, then 2 min, then pause | `the art server is busy. try again later` |
| A game starts (libretro, in-process) | `SIGTERM`; respawn when the game exits | toast on return `getting game art again` |
| A video starts playing | same as a game | same |
| Music playing | job runs | nothing |
| A port starts (UI hands over and exits) | job stopped with the UI | resumes by itself when the UI is back (same boot) |
| Battery ≤ 15 %, not charging | will not start: `battery is low. plug in to get game art` | message |
| Battery ≤ 10 %, not charging, while running | pause, state `waiting for power` | toast `game art paused: battery low`; resumes when plugged in |
| Too hot (if `sys_hw` exposes a thermal reading: ≥ 80 °C for 10 s) | pause 3 min, then resume with 1 download at a time | `paused to cool down` |
| Card full / read-only (exit 5) | stop, state error | `the card is full` / `the card can't be written` |
| Reboot, crash, power loss | job file stays | hub shows `paused · 412 / 2,312` and `resume`; **never resumes by itself after a reboot** |
| User pauses | `SIGTERM`, state `paused` (sticky: nothing resumes it but the user) | `paused` |
| User stops | dialog §6.4; job file deleted; everything downloaded is kept | `stopped: 412 found, 9 not found` |
| Finishes | job file deleted, library rescanned, counts refreshed | toast (§6.2) |

**Auto-resume rule:** only within the same boot (`boot_id` in the job file) and only when the pause was not the user's. Everything else waits for `resume`.

A pause is a clean stop and a later re-run of the same plan; the scraper is already idempotent (existing art is skipped, files are written atomically, each system's names are saved when that system is done). There is no frozen process holding memory.

### 6.2 Indicators outside the hub

| Where | What | Rules |
| :--- | :--- | :--- |
| **Top bar** (`shell_chrome.c`), left of the clock, 14 px gap | `ICON_DOWNLOAD` 24 px (new sprite: arrow into a tray, add to `scripts/gen-icons.py`, `SPRITE_SET_STATUS`) + `18%` 16 px tnum | running: glyph `text`; paused / waiting: glyph `control` + `paused` 16 px muted. Redrawn only when the whole percent changes: no animation, the idle 1 fps bar stays still. Hidden on the hub itself and when no job exists. |
| **Control Center** | one row under the tiles, `960 × 60`: `game art · 412 / 2,312` + `kb_progress` 200 px, value `pause` / `resume` | focusable; `A` pauses / resumes; shown only while a job exists |
| **Games wall** | hint-bar right meta `art 412 / 2,312` (`details 412 / 1,562` for a details job) | replaces the game count while running |
| **Toast on finish** (`shell_toast`, any screen, no focus steal) | `game art done: 441 found, 31 not found` | with `check` items: `game art done: 441 found, 12 to check`. Nothing found at all: `no art found for these games`. With details: `done: 441 art found, 1,180 details added`. Details job: `details done: 1,180 details added, none exist for 212` / `no details exist for these games` (`core/art_job_text.c`) |
| **One line for the shell** (`art_job_line()`, Control Center and settings value) | `412 / 2,312`, `paused · 412 / 2,312` | a details job names itself: `details · 412 / 1,562`, `details paused · 412 / 1,562` |
| **Toast on pause by the system** | `game art paused: no wi-fi` etc. | once per reason per job |

No toast per game, no sound per game. One `done` chime at most (existing ui-sound rules; never during a game or video).

### 6.3 Waiting reasons (status line 2 and Control Center value)

`waiting for wi-fi` · `waiting for power` · `waiting for the art list · ready at 15:40` · `paused to cool down` · `paused while you play` · `the art server is busy. try again later`

### 6.4 Dialogs

Same panel and keys as §5.2. The safe key has default focus; destructive keys are never focused by default.

| Dialog | Title | Body | Keys (default first) |
| :--- | :--- | :--- | :--- |
| Stop | `stop getting game art?` (`stop getting details?`) | `the 412 covers you already have are kept.` (`the 398 details you already have are kept.`) | `keep going` (`surface_2`) · `stop` (blue) |
| Details again (§5.4) | `get the details again?` | `year, maker, genre and players of 2,312 games are looked up again and replaced where the game list has them. your covers and game names are kept.` + `about 6 min · needs wi-fi` | `not now` · `get again` (blue) |
| Replace everything | `download all art again?` | `replaces 1,840 covers PocketOS downloaded. art you picked yourself is kept.` | `not now` · `replace` (blue) |

### 6.5 The art list limit

The art list (which names exist for a system) comes from GitHub's tree API, limited to about 60 requests an hour without an account. Downloads of the images themselves are not counted by that limit.

- Cost today: 2 requests per system per kind. Change: read the system's root tree once and keep the three folder ids, so a system costs 1 + 1 per kind (§12.5). A typical card (5–12 systems, box art) is 10–24 requests.
- Lists are kept on the card for 14 days, so only the first big run can meet the limit.
- When the limit is hit: no error dialog. Systems that have a list carry on; the others show `waiting for the art list · ready at 15:40` (from the server's reset time). If the handheld is still awake at that time and the job is not paused, it continues by itself; otherwise `resume` picks it up.
- The exact-name attempt (one direct download per game) needs no list, so games with clean names still get art while waiting. Review lists and search for that system need the list.

---

## 7. A system — `03 games / game art / snes`

*Replaced 2026-12-26 by the Covers app (top of this file).*

Pushed from a hub row. Review of every game in one system.

```
┌──────────────────────────────────────────────────────────────────────────┐
│ 03 games / game art / super nintendo                 14:05  ⌔  ▭ 86%     │
├──────────────────────────────────────────────────────────────────────────┤
│  [ to check 4 ]  not found 28   found 506   all 538                      │ tabs
│ ┌───────────────────────────────────────────┐ ┌────────────────────────┐ │
│ │ ▢ Chrono Trigger (FR) v1.2                │ │  your file             │ │
│ │   check this one                          │ │  Chrono Trigger (FR)   │ │
│ ├───────────────────────────────────────────┤ │  v1.2.sfc              │ │
│ │ ▢ Final Fantasy 3                         │ │                        │ │
│ │   check this one                          │ │   ┌────────────────┐   │ │
│ │ ▢ Secret of Mana 2 (English)              │ │   │   suggested    │   │ │
│ │   check this one                          │ │   │   art 228×190  │   │ │
│ │ ▢ Zelda 3                                 │ │   └────────────────┘   │ │
│ │   check this one                          │ │  Chrono Trigger (USA)  │ │
│ │                                           │ │  name is similar       │ │
│ └───────────────────────────────────────────┘ └────────────────────────┘ │
├──────────────────────────────────────────────────────────────────────────┤
│ (A) use this art  (X) not right  (Y) options  (L1 R1) list  (B) back  1/4│
└──────────────────────────────────────────────────────────────────────────┘
```

### 7.1 Geometry

| Part | Rect / size | Notes |
| :--- | :--- | :--- |
| Tabs | `kb_tabs()` at `KB_TABS_Y`, 48 px | `to check N` · `not found N` · `found N` · `all N`; `L1`/`R1`; empty tabs stay, dimmed |
| List | `x = 32`, `w = 588`, from `y = 158`: 7 rows `588 × 68`, pitch 75 (`7×68 + 6×7 = 518`, ends 676) | edge scrolling, no wrap |
| Row | thumb slot `52 × 44` at `x + 14` (radius 8; the existing cover LRU, one decode per frame, placeholder tile until loaded); title 20 px SemiBold at `x + 80`, max 480 px; sub-line 16 px muted = the state word (§3) | title = display name; on `not found` and `to check` the **file stem** is shown instead, since that is what failed to match |
| Preview pane | `{640, 158, 352, 518}`, `surface`, radius 18, not focusable | `your file` 16 px muted label; file name 18 px, wrapped to 3 lines (never ellipsised: the end of the name carries the region); art box `228 × 190` centred at `y = 330`; matched art name 18 px wrapped to 2 lines; reason 16 px muted |

Preview art loads 150 ms after focus settles (one decode, never while scrolling). Reason line: `same name` · `other region` · `other version` · `name is similar` · `picked by you` · `your own art` · `nothing close in the art list` · `not tried yet`.

Default tab: the first non-empty of `to check`, `not found`, `all`. Sorting: by name (A–Z, digits first) in every tab.

### 7.2 Buttons

| Tab | `A` | `Y` | `X` | Hint bar |
| :--- | :--- | :--- | :--- | :--- |
| `to check` | use this art (row leaves the list, toast-free; focus stays on the same index) | options: the system sheet §10.1 with `use all suggestions` (`4 to check`) first, which opens the dialog below | `not right` → fix sheet §8 | `[A] use this art  [X] not right  [Y] options  [L1 R1] list  [B] back` |
| `not found` | fix sheet §8 | options (system sheet §10.1) | `try again` (re-runs this system's `not found` games now; needs Wi-Fi) | `[A] fix  [X] try again  [Y] options  [L1 R1] list  [B] back` |
| `found`, `all` | fix sheet §8 | options (system sheet §10.1) | – | `[A] fix  [Y] options  [L2 R2] letter  [L1 R1] list  [B] back` |

Y is the options sheet and X the secondary action everywhere in Games (user decision D1, 2026-12-13).

Right meta: `214 / 538`. `D-pad Up/Down` one row with key repeat; **`L2`/`R2` jump to the previous / next first letter** (`#`, `a`–`z`) and show the letter in a `120 × 120` `kb_panel_box` at the screen centre for 600 ms (64 px ExtraBold). This replaces the usual 5-row page jump on these lists: with thousands of rows a page is too small a step.

`use all` dialog: title `use all 4 suggestions?`, body `you can still fix any of them later.`, keys `not now` (default) · `use all` (blue).

### 7.3 Where "to check" art lives

Art for a `check` match is downloaded into `<media>/<system>/.pocket-scraper/pending/`, which the wall never reads. `use this art` moves it into `covers/`; `not right` → another choice deletes it. Nothing uncertain appears on the wall until the user says yes.

### 7.4 Empty states (list area, `empty_state` `COMPACT`)

| Tab | Title | Body |
| :--- | :--- | :--- |
| `to check` | `nothing to check` | `PocketOS was sure about every match.` |
| `not found` | `everything was found` | (none) |
| `found` | `no art yet` | `go back and press get missing art.` |
| `all` (system emptied meanwhile) | `no games here` | `copy games to roms/snes on the card.` |

---

## 8. Fix sheet — one game

Opened by `A` / `Y` in a review list, or by `fix art or name` in the games options sheet. Overlay panel `kb_panel` `{112, 96, 800, 556}` (the Wi-Fi panel's geometry). The screen below draws with focus suppressed.

```
┌─ fix art or name ─────────────────────────────────────────────────┐
│  file     Chrono Trigger (FR) v1.2.sfc              ┌───────────┐ │
│  shown as Chrono Trigger                            │  current  │ │
│  art      Chrono Trigger (USA) · name is similar    │  art      │ │
│                                                     └───────────┘ │
│  ┌─────────────────────────────────────────────────────────────┐  │
│  │ use this art                                                │  │
│  │ search for the right game                                 ▸ │  │
│  │ change the name shown                       Chrono Trigger ▸│  │
│  │ remove art                                                  │  │
│  │ don't look for art for this game                    (● off) │  │
│  └─────────────────────────────────────────────────────────────┘  │
└───────────────────────────────────────────────────────────────────┘
```

Header block (`y = 124 … 300`): labels 16 px muted at `x = 144`, values 18 px at `x = 244`, max 420 px wide; `file` wraps to 2 lines (26 px line height), the others are one line clipped. Art box `228 × 190` at `{652, 116}` (aspect kept, placeholder tile when none). Rows `736 × 60` at `x = 144`, pitch 66, from `y = 314`.

| # | Row | Shown when | `A` |
| :-: | :--- | :--- | :--- |
| 1 | `use this art` | state `check` (default focus then) | accepts; sheet closes |
| 2 | `search for the right game` | the system has an art list (default focus otherwise) | keyboard §9.1 |
| 3 | `change the name shown` (value = current display name) | always | keyboard §9.3 |
| 4 | `remove art` | the art is PocketOS's (`found`, `manual`, `check`) | removes at once, turns row 5 on, toast `art removed`; `your own art` hides this row |
| 5 | `don't look for art for this game` (`kb_toggle`) | always | toggles `skip` |

`art` line values: the matched art name + reason (§7.1) · `none` · `your own art`. Hint bar: `[A] select  [B] close`. `remove art` is not a red key: it is undone in two presses (toggle row 5 off, `search`), and no user file is deleted.

Arcade and other short-name systems: the `file` line reads `sf2.zip`, and `shown as` shows the full title when known (§10.4).

### 8.1 One game: details again, art when it has none

Games wall, a game focused → `Y` → third row of `this game` (not ports). No sheet and no question: it is one game and nothing of the user's is replaced but details.

| The game | Row | Sub-line | What runs (`core/art_one.c`, through the short command slot) |
| :--- | :--- | :--- | :--- |
| has art | `get details again` | `details missing` / `your cover is kept` | `run --scope details-all --only-file SYS/REL` |
| has no art | `get art & details` | `both missing` / `art missing` | `run --scope retry --only-file SYS/REL` (its art), then the line above. Skipped for a game marked `don't look for art`. |

Toast at once `looking up <title>…`, then one answer on whatever screen the user is: `details updated. your cover is kept` · `no details exist for this game` · `art and details added` · `art added. no details exist for this game` · `details added. no art found for this game` · `details added. similar art is waiting under check` · `nothing found for this game` · `couldn't reach the server. check wi-fi and try again`. Without wi-fi nothing starts: `connect to wi-fi first`. A running job steps aside for it and carries on. The library reads the game list again when the answer lands, so the year and maker appear without leaving the wall. To change a cover the game already has, the row above (`fix art or name`) is the door.

---

## 9. Search and pick

### 9.1 Keyboard

The on-screen keyboard (today `settings_osk.c`; moved to `core/osk` so games may use it, §12.6), title `search super nintendo art`, pre-filled with the **cleaned title**: file stem with every `(...)` / `[...]` group removed, `_` and `.` turned into spaces, `, The` moved to the front, version words (`v1.2`, `rev 1`) dropped. `Chrono Trigger (FR) v1.2` → `Chrono Trigger`. Empty text cannot be submitted. Hints as the keyboard defines them, with the submit label set by the caller: `[A] type  [X] delete  [Y] shift  [L1 R1] symbols  [START] search  [B] cancel`.

### 9.2 Results

Same panel `{112, 96, 800, 556}`.

```
┌─ results for "chrono trigger" ────────────────────────────────────┐
│ ┌────────────────────────────────────────┐   ┌───────────────┐    │
│ │ Chrono Trigger                         │   │               │    │
│ │ usa                                    │   │  art 228×190  │    │
│ ├────────────────────────────────────────┤   │               │    │
│ │ Chrono Trigger                         │   └───────────────┘    │
│ │ japan                                  │   Chrono Trigger (USA) │
│ │ Chrono Trigger                         │   matches your region  │
│ │ usa · beta                             │                        │
│ │ Chrono Trigger - Jet Bike Special      │                        │
│ │ japan · satellaview                    │                        │
│ └────────────────────────────────────────┘                        │
│  4 of 4                                                           │
└───────────────────────────────────────────────────────────────────┘
```

| Part | Rect / size | Notes |
| :--- | :--- | :--- |
| Title | 24 px SemiBold at `{140, 136}` | `results for "<text>"`, clipped |
| List | `{140, 166, 460, 6 rows × 64}`, pitch 70 | title 20 px SemiBold (tags stripped, article moved to the front); sub-line 16 px muted: region(s) lowercase, then revision and other tags joined by ` · ` (`usa, europe · rev 1`, `japan · disc 2`, `usa · beta`) |
| Preview | art box `228 × 190` at `{640, 166}`; full art-list name 16 px wrapped (3 lines) below; one hint line 16 px muted | hint line: `matches your region` · `other region` · (empty) |
| Count | 16 px muted at `{140, 600}` | `4 of 4`; when capped: `first 60 · search with more words` |

- **Order:** all words match in order → all words match → some words match; ties: the ROM's own region first, then world → usa → europe → japan, then shorter names. Max 60 rows.
- **Search is local** in the saved art list: results appear at once and work offline. Only the preview and the final download need Wi-Fi.
- **Preview:** 500 ms after focus settles, one request at a time (the previous one is cancelled), saved to `/run/pocketos/scrape-preview/` (RAM, at most 24 files). While loading the box shows `loading…` 16 px muted; offline: `connect to wi-fi to see the art`.

| Button | Action |
| :--- | :--- |
| `A` | `use this art`: downloads it for this game (all chosen kinds), state `manual`, panels close back to where the fix started, toast `art saved` |
| `X` | `search again`: keyboard with the last text (D1: X = secondary action) |
| `B` | back to the fix sheet |

Hint bar: `[A] use this art  [X] search again  [B] back`.

States: no list yet and online → `getting the snes art list…` (one request pair, then results); no list and offline → `connect to wi-fi to search`; no results → title `nothing found for "crono triger"`, body `try fewer words, or the game's original name.`, hint `[X] search again  [B] back`; download fails → toast `couldn't download. try again` and the list stays.

### 9.3 Change the name shown

Keyboard title `name shown for this game`, pre-filled with the current display name, 80 characters max. Submit writes the display name only (gamelist `<name>`), marks it as the user's (`name_user` flag: later runs never overwrite it), toast `name changed`. Submitting empty text restores the automatic name, toast `name reset`. The file on the card is never renamed; the sheet's `file` line shows that it did not change.

### 9.4 `how names are matched` (help panel)

`kb_panel` `{152, 100, 720, 568}`, title 24 px, body 18 px with 28 px line height, one page, no scrolling. Hint bar `[B] back`. Copy:

> **how names are matched**
> PocketOS first reads the file itself (match by file): a game the libretro game list knows gets its proper name, whatever the file is called. then the name is looked up in the art list.
> · **same name** is found straight away.
> · **region:** `(USA)`, `(Europe)`, `(Japan)`. it prefers art from your game's region. if there is none it uses world, then usa, europe, japan, and says `other region`. `(USA, Europe)` matches either.
> · **versions:** `(Rev 1)`, `(v1.1)`, `(Beta)`, `(Demo)` are ignored. every version uses the same cover.
> · **discs:** `(Disc 2)` uses the art of disc 1.
> · **hacks and translations:** `[T+Eng]`, `[h]`, `(Hack)` are ignored, so a translated game gets the original cover. a hack with its own title is usually not found: search for the game it is based on.
> · **arcade:** short file names like `sf2.zip` are looked up in a built-in list of full titles.
> · **only similar** names are never used without asking. you find them under `to check`.

Engineering mapping of these rules: §12.5.

---

## 10. Storage, size, arcade

### 10.1 System sheet (`Y` on a hub row), and the sheet of all picked systems (`Y` on the main key)

`kb_panel` 640 wide, as tall as its rows, title = system name 24 px (`all picked systems` for the other), rows `584 × 60`, pitch 66. Console UI: a bottom sheet with the same rows; they shrink to fit when six rows meet large text.

| # | Row | Value / control | `A` |
| :-: | :--- | :--- | :--- |
| 1 | `include in art & details` (system only) | `kb_toggle` | toggles |
| 2 | `get what is missing` (`look again` when nothing is) | `32 art · 292 details` / `237 missing details` / `nothing missing` / `no details exist here` | starts the job §4.1 picks, for this system only (§5.2); hidden while a job exists |
| 3 | `get the details again` | `covers are kept` | the dialog of §5.4, for this system; hidden while a job exists |
| 4 | `space used` | `18 MB · 380 pictures` (not focusable, `muted`) | – |
| 5 | `delete art for this system` (system only) | red `danger` text key at the bottom, never default focus | dialog below |

Delete dialog: title `delete snes art?`, body `deletes 380 pictures PocketOS downloaded (18 MB). art you copied yourself and your game names are kept.`, keys `keep` (default, `surface_2`) · `delete` (`danger`). After: toast `deleted 380 pictures`, states return to `not tried yet`; `skipped by you` and user names stay. Hint bar: `[A] select  [B] close`.

Totals: the hub's status display shows the card total (`182 MB used`); each row's sub-line shows its system (`412 games · 18 MB`). Sizes are summed from the results file by `status`, not by walking the card on the UI thread.

### 10.2 Free space

Start is refused when free space on the card < estimate × 1.2 + 50 MB: `not enough space on the card: needs about 120 MB, 40 MB free`. While running, the scraper stops with `the card is full` when a write fails (exit 5).

### 10.3 Picture size

| Choice | Saved as | About | For |
| :--- | :--- | :--- | :--- |
| `compact` (default) | fits `456 × 380` (2× the wall cell), JPG q85; art with transparency stays PNG | 50 KB a game | the wall. Fastest to load. |
| `full` | fits `912 × 760`, JPG q90 | 180 KB a game | a later game page, or using the card with ES-DE on a computer |

Changing the size affects new downloads only (sub-line under the row while focused: `applies to art you get from now on`). `replace everything` re-downloads at the new size. The UI still decodes to `228 × 190` per cell, so `full` costs decode time on scroll; that is why it is not the default.

### 10.4 Arcade short names

`arcade`, `mame`, `fbneo`, `neogeo`, `cps1`, `cps2`, `cps3` files are MAME / FBNeo short names (`sf2.zip`); the art list uses full titles. Lookup order for the title: the gamelist `<name>` (when it differs from the file stem) → a **bundled name list** `/usr/share/pocket-scraper/arcade-names.tsv` (`short<TAB>full title`, generated at build time from the FBNeo and MAME 2003-Plus set lists) → nothing (`not found`, fix by search).

- Size cost (estimate, verify at build): about 25,000 lines, ~1 MB plain in the rootfs, ~300 KB if stored compressed (needs a gzip reader in the scraper). Read only by `pocket-scraper`, never by the UI: zero UI memory.
- With `game names` on, the full title is also written as the display name, so the wall shows `Street Fighter II: The World Warrior` instead of `sf2`. This alone is worth the megabyte.
- Clones (`sf2ce`, `sf2hf`) map to their own title, and fall back to the parent's art (`other version`).

---

## 11. Messages

All lowercase, one line, shown in the hub status display (line 2), as a toast when started from the options sheet, or in the panel named.

| Case | Copy | Action offered |
| :--- | :--- | :--- |
| No rom folder | `no games found on the card` | hub shows empty state: title `no games yet`, body `copy games to the roms folder on the card, then come back.`, hint `[B] back` |
| Wi-Fi off / not connected | `connect to wi-fi first` | hub hint adds `[X] wi-fi` → settings → connections |
| Clock not set (exit 4) | `set the date and time first` | `[X] date & time` → settings → date & time |
| Card read-only | `the card can't be written` | – |
| Card full | `the card is full` | – |
| Not enough space | `not enough space on the card: needs about 120 MB, 40 MB free` | – |
| Battery low | `battery is low. plug in to get game art` | – |
| Server unreachable | `can't reach the art server. try again later` | `resume` |
| Server busy | `the art server is busy. try again later` | `resume` |
| Art list limit | `waiting for the art list · ready at 15:40` | waits by itself |
| System not covered (`ports`) | row status `no art list` | row `A` shows toast `no art list for this system` |
| Tool missing (desktop build) | `game art is not part of this build` | – |
| Snapshot mode | `downloads are off in snapshot mode` | – |
| Job already running (second start) | `already getting game art` | – |
| Changing choices while running | `pause first to change this` | – |
| Card removed while running | `the card was removed` | job stopped, file kept if the card returns |

---

## 12. Engineering notes

### 12.1 Shape

Keep the **one-shot child process**: no daemon, nothing resident, nothing at boot. The UI spawns `pocket-scraper <subcommand>`, reads tab-separated lines from the progress pipe, and the process exits. A "pause" is `SIGTERM` (clean stop, already implemented) and a "resume" is a new spawn with `--resume`. This costs nothing while idle, which is what the hardware needs.

What moves: job ownership leaves the games screen.

| Piece | Where | Notes |
| :--- | :--- | :--- |
| Job runner | `core/art_job.{h,c}` (from `games_scrape.c`) | spawn, non-blocking pipe, bounded line parse per tick, pause / resume / stop, auto-resume rules (§6.1), `idle_busy` counter. Polled from `shell_tick()` (runs on every screen and with the screen off). In `core/` because the shell chrome, the Control Center and settings all read its status, and domains may not import each other. |
| Top-bar mark, CC row | `shell/shell_chrome.c`, `shell/control_center.c` | read `art_job_status()` |
| Covers app, fix sheet | `domains/games/covers_*.c`, `art_fix.c`, `art_search.c`, `art_data.c` (to-fix list) | each ≤ 400 lines; add to `SRCS` in `frontend/Makefile`. Pushed as its own screen (`screen_vtable_t` with `breadcrumb`, `hint_meta`). |
| Keyboard | `core/osk.{h,c}` (from `settings/settings_osk.c`) | games cannot include `domains/settings/*`. Keep the API (`osk_open`, `osk_action`, `osk_text`, `osk_draw`, `osk_hint`); add a title string, a submit label (`search`, `save`) and a "not a password" mode (text always visible). |
| Settings row | `settings_data.c`, `C_GAME`, new `KIND_GAME_ART` | value from `art_job` / summary; `A` = `shell_push` to the hub |
| Snapshot / desktop | `POCKET_SCRAPER_FAKE=idle\|running\|paused\|empty\|done\|limit\|error` and, for details, `complete` (nothing left, some games without details) `\|artdone` (all art, details missing) `\|old` (a summary without detail counts) `\|details\|details-paused\|details-done\|refresh-done\|mixed-done` (snapshot mode only), as `POCKET_NET_FAKE` does; `POCKET_SCRAPER_FAKE_ONE=noinfo` makes the one-game answer "nothing" | lets `scripts/snapshot-ui.sh` capture every state with no network and no writes |

Second operation while a job runs (a fix from the review list): the runner pauses the batch, runs the short command, then resumes. One process at a time, guarded by `/run/pocketos/pocket-scraper.lock`.

### 12.2 CLI changes (`daemons/pocket-scraper`)

Existing flags keep working (no subcommand = `run`).

| Subcommand / flag | Does | Network |
| :--- | :--- | :-: |
| `run` + `--system` repeatable, `--kinds covers,screenshots,titlescreens`, `--scope missing\|retry\|replace`, `--size compact\|full`, `--exclude-system`, `--job FILE`, `--resume` | the batch job; writes results and the job file; honours `skip`, `manual`, `own`, `name_user` | yes |
| `run --only-file <system>/<rel path>` | one game through the normal matcher (used by §8.1 and tests); with `--scope details-all`: that game's details again | yes |
| `run --scope missing\|retry --with-details` | as above, and every game that still lacks a wanted detail gets details only (its art is untouched) | yes |
| `run --scope details` | details only, for games lacking a wanted detail and not asked in the last 14 days | yes |
| `run --scope details-all` | details only, every game: the game list is fetched again; year, developer, publisher, genre, players are replaced where it has a value; art and a set name are never changed | yes |
| `--stage-unsure` (default on from P2) | `check` matches go to `pending/` instead of `covers/` | yes |
| `status` | per-system counts and bytes from the folders + results files; writes `summary.tsv`; prints `sys` lines | no |
| `search --system S --query "text" [--for <rel path>] [--limit 60]` | candidates from the saved art list, ranked (§9.2); fetches the list first when missing | only if the list is missing |
| `preview --system S --name "<art name>" --out FILE` | one image, scaled to `228 × 190`, to a tmpfs path | yes |
| `fetch --system S --file <rel path> --name "<art name>"` | downloads that art for that game (all chosen kinds), state `manual` | yes |
| `set --system S --file <rel path> --accept \| --reject \| --title "…" \| --clear-title \| --skip on\|off \| --remove-art` | local edits to results, `pending/`, media and the gamelist `<name>` / `<image>` | no |
| `accept-all --system S` | every `check` → `found` | no |
| `delete-art --system S` | deletes recorded files, resets states | no |

New exit codes: `6` art list limit (prints `wait <unix time>`), `7` not enough space. `preview` and `fetch` answer `fatal <code> <keyword>` (`noart`, `offline`, `busy`, `down`, `clock`); `preview` falls back to the screenshot or title screen of a name without box art, and the fix sheet says `no picture for this one` / `connect to wi-fi to see the art` (only when wi-fi is really off) / `the art server is busy`. Existing: 0, 2, 3, 4, 5, 130.

**Progress lines v2** (first line `proto 2`; fields separated by TAB so names may hold spaces; the UI ignores unknown lines):

| Line | Fields |
| :--- | :--- |
| `start` | total |
| `system` | folder, count, done-before |
| `progress` | done, total, system, display name |
| `result` | state (`found\|check\|miss\|error\|manual`, and for a details-only game `info\|noinfo`), score, flags (`region`, `version`, `-`), system, rel path, matched art name, bytes |
| `wait` | reason (`list\|busy`), unix time, system |
| `sys` (from `status`) | folder, games, with_art, new, check, miss, skip, own, bytes, files, has_list, with_details, no_info (the last two absent in an old summary: not counted, §3.1) |
| `cand` (from `search`) | score, art name, regions, other tags, same_region (0/1) |
| `done` | found, check, miss, error, info, noinfo |
| `fatal` | exit code, message |

Line-based text stays (not JSON): the C side already has a bounded line parser and needs no JSON reader.

### 12.3 Results file

`<media>/<system>/.pocket-scraper/results.tsv`, one line per game, replacing `misses-*.txt` (migrate: a miss line becomes `miss` with its date).

`rel path <TAB> state <TAB> score <TAB> flags <TAB> source <TAB> art name <TAB> kinds <TAB> bytes <TAB> unix time`

- Plain text, exFAT-safe, written to a temp file and renamed. Appended during a run, rewritten compact (sorted by path) when a system finishes.
- At most 4,096 lines per system (the library limit), about 150 B each: ≤ 600 KB per system on disk.
- `flags`: `region`, `version`, `skip`, `name_user`, `pending`.
- The miss TTL (14 days) becomes: `miss` rows older than 14 days count as `new` for `missing only`.
- Card-wide `ES-DE/.pocket-scraper/summary.tsv` (the `sys` lines) and `job.txt`.

### 12.4 Job file

`<roots[0]>/../ES-DE/.pocket-scraper/job.txt`, `key=value` lines: `version`, `boot_id`, `systems`, `kinds`, `scope` (`missing\|retry\|replace\|details\|details-all`; the UI reads it to word a saved job), `size`, `source`, `total`, `done`, `found`, `check`, `miss`, `error`, `current_system`, `paused_by` (`user|wifi|power|heat|game|sleep|list|none`), `wait_until`, `started`. Written atomically after each system and every 25 games. Deleted on `done` and on user stop. Resume = re-plan from the file; finished games are skipped by their results rows, so a lost update costs at most 25 re-checks, no re-downloads (existing art is skipped).

### 12.5 Matching changes (`names.rs`, `index.rs`, `worker.rs`)

| Rule | Today | Change |
| :--- | :--- | :--- |
| Exact, case-insensitive, revision stripped | yes | emit scores 100 / 95 / 95 |
| Same title key, same region | yes | score 90 |
| Same title key, other region | yes (silent) | score 80–85, flag `region` |
| Disc tags `(Disc N)`, `(Side A)` | dropped with all tags | keep as is; prefer the entry with the same disc, else disc 1 |
| Hack / translation tags (`[T+Eng]`, `[h]`, `(Hack)`, `(Translated En)`) | dropped with all tags | keep; flag `version` |
| Similar title | none | new (P2): token-set match on the title key words (all words of the shorter title present, or edit distance ≤ 2 on titles ≥ 6 letters) → score 50–79 → `check`. Sequels must not match their parent: a trailing number or roman numeral that differs caps the score below 50 |
| Arcade short names | gamelist `<name>` only | + bundled list (§10.4) |
| Art list fetch | 2 API calls per system per kind | 1 root call per system (keep all three folder ids in the cache header) + 1 per kind; send `If-None-Match` with the saved ETag on refresh (a 304 should not count against the limit; verify) |
| Rate limit | treated as "no list" | read `X-RateLimit-Remaining` / `-Reset`; emit `wait list <time>`; exit 6 when nothing else is left to do |

`search` ranking reuses `title_key` word splitting; the list for one system (≤ 60,000 names, ≤ 6 MB cap, typically 1–3 MB of RAM) lives only in the scraper process and only while it runs.

### 12.6 Budgets (A53, 1 GB, no GPU)

| Thing | Budget |
| :--- | :--- |
| UI memory for one open system | ≤ 4,096 rows × (32 B fixed + path offset) + one string arena ≤ 512 KB; freed when the screen is left. Only one system is loaded at a time. |
| Hub | the `sys` lines only (≤ 40 systems) |
| Row thumbs | the existing 32-entry cover LRU (~5.5 MB), one decode per frame, none while the list scrolls faster than 8 rows/s |
| Results load | on a worker thread; the list shows `loading…` if it takes > 100 ms |
| Scraper | 2 downloads in flight, ≥ 250 ms between starts (unchanged); 1 in flight after a heat pause; decoded frame ≤ 16 MB |
| Pipe read | ≤ 16 reads per tick (unchanged) |
| Redraw | the hub redraws on a new line at most 2× a second; the top-bar mark only on a whole-percent change; nothing animates |
| Idle | no process, no timer, no network when no job runs |

### 12.7 Phases

| Phase | Scraper | UI | Done when |
| :--- | :--- | :--- | :--- |
| **P1a — a job that survives** | results file + migration, `status`, job file + `--resume`, multi-system / multi-kind `run`, proto 2 lines, scores for the existing rules, shared root-tree call, rate-limit `wait`, exit 6 / 7 | `core/art_job`, shell-tick polling, hub (§4) with counts, include toggles, `what to get` (box art + names only), estimate, start / pause / resume / stop, top-bar mark, CC row, finish toast, all pause reasons (§6.1), messages (§11), options-sheet rows (§2.1), settings row, fake mode | a 2,000-game job survives sleep, a game session and a reboot, and the wall is usable throughout |
| **P1b — fix a game** | `search`, `preview`, `fetch`, `set` (`--title`, `--skip`, `--remove-art`), `--only-file` | `core/osk`, system screen (§7) with `not found` / `found` / `all`, letter jump, fix sheet (§8), search + results + preview (§9), `fix art or name` from the wall, help panel | a badly named file gets the right cover in under 20 s from the wall |
| **P2 — big libraries, polish** | similar-title matching + `pending/` staging, `set --accept/--reject`, `accept-all`, arcade name list, `--size`, `delete-art`, bytes in `status` | `to check` tab + `use all`, `check N` hub key, screenshots / title screens toggles, picture size, system sheet with space used + delete (§10.1), free-space check, heat pause, storage line in settings → storage | arcade folders get art and full titles; no wrong art appears without a yes |
| **P3 — names and details by file** (done 2026-12-13) | libretro-database game list per system (`db.rs`): CRC32 / disc serial → official name → art list; year, developer, publisher, genre, players in the gamelist | tabbed hub (§4), `details` and `matching` tabs | an oddly named file gets its art and name with no search |

### 12.8 Acceptance checks

- [ ] Opening the hub with Wi-Fi off makes no network request and shows counts within 1 s for 3,000 games (cached), refreshed within 5 s.
- [ ] `B` on the wall and on the hub never stops a job. Only `stop` (with its dialog) and `pause` do.
- [ ] Sleep → wake: the job continues without a key press once Wi-Fi is back. Reboot: it does not; `resume` continues from the saved position with no re-download.
- [ ] Starting a game pauses the job within 1 s; frame pacing in the game is unchanged with a paused job.
- [ ] With the art list limit hit, no error dialog appears and games with exact names still get art.
- [ ] `idle_busy` returns to zero in every waiting and paused state.
- [ ] Rename flow changes only the gamelist `<name>`; the ROM's path and bytes are unchanged (checksum before / after).
- [ ] `remove art` and `delete art` never delete a file that is not in the results file.
- [ ] A 4,096-game system list scrolls at full frame rate; `L2`/`R2` reach any letter in ≤ 13 presses.
- [ ] No text under 16 px; every dynamic string is clipped or wrapped as specified; all three themes pass (`scripts/snapshot-ui.sh` with `POCKET_SCRAPER_FAKE`).
- [ ] No focus ring is visible under any sheet, dialog or the keyboard.

---

## 13. Sources: libretro only

User decision 2026-12-13: game art is libretro only. ScreenScraper (needs registered app developer credentials) is cancelled and its code removed; TheGamesDB was never started. Nothing asks for an account.

| What | From | When | Size |
| :--- | :--- | :--- | :--- |
| Pictures (box art, screenshot, title screen) | `libretro-thumbnails` (one repository per system) | one request per picture, only inside a job or a preview / pick the user asked for | about 58 KB per cover after resizing |
| Art list (which names have pictures) | the list published with PocketOS releases, else GitHub's tree API (§6.5) | first job for a system, then every 14 days | small (names only) |
| Game list (official name by file, year, developer, publisher, genre, players) | `libretro-database`, `rdb/<System>.rdb`: the compiled form of its metadat / dat files, a plain file download (no API limit) | first job for a system with `match by file` or any detail on, then every 14 days | 1.2 MB game boy advance, 1.9 MB super nintendo / mega drive, 7.8 MB playstation; kept as `game-db.tsv` (smaller) next to the art list |

**Matching order for one game** (`db.rs`, `worker.rs`):

1. `match by file` (`romid.rs`): CRC32 of the game, looked up in the game list. For a `.zip` that is the game inside it (from the zip's directory, nothing is unpacked), and a miss is tried again without the copier / emulator header (`.nes`, `.fds`, `.lnx`, `.a78`, `.smc`). Loose files up to 64 MB. PlayStation: the disc serial (`SLUS-00594`), also behind a `.cue`, `.ccd` or `.m3u` and in a `.pbp`. A `.chd` is compressed and skips this step.
2. Else a file already named exactly like an entry of the game list.
   Else, **for details only**, an entry with the same title (tags ignored; the file name, then the name shown). It is another release, so its official name and art are not used.
3. A game found in the list is looked up in the art list under its official name (`Advance Wars 2 - Black Hole Rising (USA)`) with the rules of §12.5; when that has no art, and for every game the list does not know, the file's own name is used as before.
4. Details of a listed game are written even when no art was found.

Arcade folders (`arcade`, `mame`, `fbneo`, `neogeo`, `cps1`, `cps2`, `cps3`) take year and publisher from FBNeo's list by short set name (`mame` adds what only MAME 2003-Plus knows); titles still come from the bundled arcade list (§10.4).

**Gaps in the list** are filled when it is saved (`Db::complete`): from an entry with the same name (NES lists each game twice, with details on one), then from other releases of the title where those agree; the year is the first release. Retail games with a year and a maker, before and after (measured 2026-12-23): nes 32 → 61 %, gba 53 → 76 %, gbc 57 → 61 %, gb 69 → 73 %, snes 72 → 87 %, mega drive 64 → 74 %, master system 47 → 48 %, psx 69 → 85 %, sega cd 0 %.

**Details without art** (`run --scope details`, `--with-details`, `details-all`; `details.rs`): a game with a cover used to be skipped, details included. `details` looks up every game that lacks a chosen detail; one the list does not know is left alone for 14 days (`details.tsv`). `details-all` fetches the list again and overwrites year, maker, genre and players, never the name shown or a picture. `status` counts `with_details` and `no_info` per system.

A failed game list download is not an error: the old copy is used, else names only. The only waiting state left is the art list limit (§6.5).

---

## 14. Open questions

1. **Hosted art lists:** publishing a small pre-built name list per system with each PocketOS release (one download, no GitHub API) would remove the request limit and the `waiting for the art list` state entirely. It needs a place to host and a refresh job. Worth it?
2. **Hold back similar matches (§7.3)** or show them on the wall at once with a `check` mark? This spec holds them back.
3. **Auto-sleep while a job runs:** this spec keeps the handheld awake (screen off) until the job ends, like an OTA download. On battery a 2,000-game run may take 20+ minutes of Wi-Fi. Acceptable, or require the charger above some job size?
4. **Letter jump on `L2`/`R2`** in the review lists departs from the 5-row page rule. Should the games wall get the same jump?
5. **Arcade name list:** about 1 MB in the rootfs, generated from the FBNeo and MAME 2003-Plus set lists. Size and the data's licence terms need a check before it ships.
6. **`full` picture size:** keep it, or ship `compact` only until a game details page exists?
7. (closed 2026-12-13) No second source: ScreenScraper is cancelled, libretro-database fills names and details (§13).

## Without internet (2027-01-01)

The list of covers is kept on the card, so "not in the list" can be said without internet, and was. Now: no Wi-Fi link, `Search by name` shows `No internet` before a name is typed, with what to do; Wi-Fi without internet, the helper asks a server once per run before it reports a miss (`Net::reach()`), ends a search with `fatal 3 offline`, and records an error instead of a miss. `Nothing found` is only said after a server answered.
