# ROM folders (ES-DE layout)

PocketOS reads games from the **ROMS partition** (`p7`, exFAT, mounted at `/mnt/SD1` by `S06pocket-growroms`). The UI scans **`/mnt/SD1/roms`** (the shell shows it as `SD1/roms`). On desktop, `POCKET_ROMS_DIR`, `$POCKET_FILES_ROOT/sd1/roms` and `$POCKET_SD2_ROOT/roms` are scanned too (`file_explorer/sd1/roms` in the repo). Each root is `realpath`-deduplicated, so the same folder is never listed twice.

Folder names are the **EmulationStation-DE system names** (lowercase, from ES-DE's `es_systems.xml`). Matching is case-insensitive and legacy names still work (`GBA`, `PS1`, `PSX`, `MD`, `GENESIS`, `FBA`, `FC`, `LYNX`, ...).

`S07pocket-romdirs` creates the skeleton (`mkdir -p`; never deletes, renames or overwrites a file; an empty `sfc` folder of an older version is removed, 2026-12-27: Super Famicom games go in `snes`) and a `roms/README.txt` on every boot. Source of truth for the table: `frontend/src/domains/games/games_systems.c`.

## System -> core -> extensions

Extensions are ES-DE's list for the system, filtered to what the core can load. A tab is shown **only if the folder has games**. Cores are built into the image at `/usr/lib/libretro` by the `os/package/libretro-*` Buildroot packages (`docs/libretro-cores.md`, which also lists BIOS files). They are looked up in `$POCKET_LIBRETRO_CORES`, `~/.config/retroarch/cores`, `/usr/lib/libretro`, `/usr/share/libretro/cores`, `/mnt/SD1/cores`. A system whose core is missing is marked `no emulator`; A says `this system's emulator isn't installed`.

| Folder | Core | Extensions |
| :--- | :--- | :--- |
| `gba` | `mgba_libretro` | gba agb gb gbc zip |
| `gbc` / `gb` | `gambatte_libretro` | gbc gb dmg zip |
| `nes` | `nestopia_libretro` | nes unf unif fds zip |
| `fds` | `nestopia_libretro` | fds nes unf unif zip |
| `snes` (Super Famicom games too) | `snes9x_libretro` | sfc smc swc fig bs st zip |
| `mastersystem` | `genesis_plus_gx_libretro` | sms sg bin zip |
| `sg-1000` | `genesis_plus_gx_libretro` | sg bin zip |
| `megadrive` / `genesis` | `genesis_plus_gx_libretro` | md gen smd mdx 68k bin zip |
| `gamegear` | `genesis_plus_gx_libretro` | gg bin zip |
| `sega32x` | `picodrive_libretro` | 32x md smd bin zip |
| `segacd` | `genesis_plus_gx_libretro` | cue chd iso m3u bin |
| `pcengine` | `mednafen_pce_fast_libretro` | pce sgx cue ccd chd m3u zip |
| `pcenginecd` | `mednafen_pce_fast_libretro` | cue ccd chd m3u |
| `psx` | `pcsx_rearmed_libretro` | cue chd pbp iso img mdf ccd m3u toc cbn bin |
| `psp` | `ppsspp_libretro` (draws with the GPU) | iso cso chd pbp elf prx |
| `nds` | `melondsds_libretro` (software picture) | nds zip |
| `dreamcast` (also `dc`) | `flycast_libretro` (draws with the GPU) | chd gdi cdi cue m3u elf |
| `n64` | `mupen64plus_next_libretro` (draws with the GPU) | z64 n64 v64 zip |
| `saturn` | `yabasanshiro_libretro` (draws with the GPU; needs a BIOS) | ccd chd cue iso mds |
| `pico8` | `fake08_libretro`, or the user's own PICO-8: `pico8_64` and `pico8.dat` from its Raspberry Pi version in `bios` (`docs/libretro-cores.md`) | p8, png (only carts) |
| `ngp` / `ngpc` | `mednafen_ngp_libretro` | ngp ngc ngpc npc zip |
| `wonderswan` / `wonderswancolor` | `mednafen_wswan_libretro` | ws wsc pc2 zip |
| `atari2600` | `stella2014_libretro` | a26 bin zip |
| `atari7800` | `prosystem_libretro` | a78 bin |
| `atarilynx` | `handy_libretro` | lnx lyx o |
| `arcade` | `fbneo_libretro` | zip 7z |
| `mame` | `mame2003_plus_libretro` | zip |
| `fbneo` | `fbneo_libretro` | zip 7z |
| `neogeo` | `fbneo_libretro` | zip 7z (`neogeo.zip`, the BIOS, stays here and is never shown as a game) |
| `cps1` / `cps2` / `cps3` | `fbneo_libretro` (Capcom boards as their own systems; sort the romsets yourself, user decision 2026-12-12) | zip 7z |
| `ports` | none (PortMaster, launched via the supervisor handoff, `docs/portmaster-integration.md` §10; needs the GPU SDL driver) | sh (top level only) |

Not offered: systems without a core package. The in-process libretro host can run cores that draw with OpenGL ES (`retroarch_hw.c`, since 2026-12-24 for `psp`, then `dreamcast`), not Vulkan or desktop OpenGL ones.

## Scanning rules

- Recursive, depth <= 3 below the system folder (`ports`: top level only). Skipped: dot-folders, `images videos manuals media downloaded_media gamelists covers screenshots marquees miximages 3dboxes titlescreens snaps saves states bios`.
- Multi-disc: an `.m3u` is listed and the discs it names are hidden; a `.cue` hides the `.bin` files it names (and `<name>.bin`); `.ccd` hides `.img`, `.mds` hides `.mdf`. Details in "Multi-disc games" below.
- Limits: 4096 games per system, 12000 in total (heap-allocated, ~540 B each).

## Multi-disc games

`psx`, `segacd`, `pcengine` and `pcenginecd` take an `.m3u` playlist: one game on the shelf for all its discs, swapped in-game from the pause drawer (`change disc`, `docs/libretro-cores.md` "Multi-disc games"). Recommended layout, discs in a subfolder named after the game:

```
roms/psx/Final Fantasy VII (USA).m3u
roms/psx/Final Fantasy VII (USA)/Final Fantasy VII (USA) (Disc 1).chd
roms/psx/Final Fantasy VII (USA)/Final Fantasy VII (USA) (Disc 2).chd
roms/psx/Final Fantasy VII (USA)/Final Fantasy VII (USA) (Disc 3).chd
```

with the playlist listing one disc per line, relative to the playlist's folder:

```
Final Fantasy VII (USA)/Final Fantasy VII (USA) (Disc 1).chd
Final Fantasy VII (USA)/Final Fantasy VII (USA) (Disc 2).chd
Final Fantasy VII (USA)/Final Fantasy VII (USA) (Disc 3).chd
```

Discs next to the playlist (`roms/psx/Game (USA) (Disc 1).cue` ...) or in a hidden folder (`roms/psx/.discs/...`, never scanned) work too. Entries can be `.chd`, `.cue` (its `.bin` tracks hide as well), `.ccd` (hides its `.img`), `.pbp` or `.iso`.

- **Title:** the playlist's clean file name: `Final Fantasy VII (USA).m3u` shows as `Final Fantasy VII` (tags in `()` / `[]` dropped; a `gamelist.xml` name wins).
- **Hiding:** every file a playlist names is hidden from the shelf and from search (`core/disc_refs.c`, used by `games_rules.c` and `search/search_discs.c`). A disc no playlist names stays a game of its own (single-disc games need no playlist).
- **Tolerant parsing:** UTF-8 BOM, CRLF line ends, blank lines and `#` comments (`#EXTM3U`), leading / trailing blanks, a RetroArch-style `|label` suffix, Windows backslashes, `./`, `../` and `//` segments, absolute paths, and entries whose letter case differs from the file on the card (matching is case-insensitive, like exFAT).
- **Launch:** PCSX ReARMed reads a playlist strictly (each line glued to the playlist's folder). When a playlist has any of the above, the host hands the core a cleaned copy with the same file name in `/tmp/pocketos/rom-cache/m3u/` (`games_m3u.c`; absolute paths written as `../` from there, letter case corrected against the folder); a plain playlist is loaded as it is. Saves and states keep the playlist's name.

## gamelist.xml

Read from `<system>/gamelist.xml`, then `<roms>/gamelists/<system>/gamelist.xml`, then `<roms>/../ES-DE/gamelists/<system>/gamelist.xml` (later files override fields). Per `<game>`: `<path>` (`./relative`, absolute or `~/`), `<name>` (title), `<hidden>`, `<favorite>` (feeds the **favs** tab), `<playcount>`, `<lastplayed>`, and art from `<cover>`, else `<image>`, `<thumbnail>`, `<marquee>`. The reader (`games_gamelist.c`) is bounded (4 MB), decodes `&amp; &lt; &gt; &quot; &apos; &#N; &#xN;` and CDATA, and tolerates missing fields. The UI itself never writes gamelists; only **game art** (pocket-scraper, below) merges into them, on request.

## Covers

Looked up lazily for visible cells only: gamelist art, then `<roms>/../ES-DE/downloaded_media/<system>/{covers,3dboxes,miximages,screenshots,titlescreens}/<rom path or name>.{png,jpg,jpeg}` (also `<roms>/downloaded_media/...`), then `<system>/media/covers|3dboxes|miximages`, `<system>/images`, `<system>/covers`. PNG/JPEG are decoded with the vendored `frontend/vendor/stb_image.h` (public domain / MIT), box-downscaled to 228x190 (aspect kept) and cached in a 32-entry LRU (~5.5 MB); one new decode per frame, files > 8 MB or > 4096 px are skipped. Anything missing falls back to the flat placeholder art (Modern UI) or the family-pattern letter cover (Console UI, `docs/ux/02-content-and-utility-apps.md` §1.1b, where art is fitted whole on a mat in the system's box shape). The Console UI details panel also reads `<genre>` (first part) and `<releasedate>` (year) from `gamelist.xml`.

## Get covers: game art (pocket-scraper)

Full UX: `docs/ux/scraper.md` (users see **game art**, never "scraper"). Doors: games wall → **Y** → `fix art or name` (focused game), `get missing art` (tab's system, or all included systems), `pause` / `resume game art`, `game art` (hub); settings → games & apps → `game art and details`. The job belongs to the shell (`core/art_job.c`, polled from `shell_tick()`): it keeps running on every screen and with the screen off (it holds `idle_busy`, so auto-sleep waits), pauses by itself for sleep, Wi-Fi loss, a game or video, battery <= 10 % unplugged (refuses to start at <= 15 %) and heat (>= 80 °C for 10 s: 3 min), and resumes by itself within the same boot when the cause is gone; after a reboot it waits for `resume`. **B** on the wall never stops it; only `stop` (dialog) or `pause` do. Top-bar mark (tray glyph + percent), Control Center row, finish toast.

- **CLI** (`daemons/pocket-scraper`, one-shot, never a daemon; protocol 2 TAB lines on `--progress-fd`): `run` (`--system`, `--exclude-system`, `--kinds covers,screenshots,titlescreens`, `--scope missing|retry|replace`, `--size compact`, `--resume`, `--only-file SYS/REL`, `--no-stage-unsure`), `status`, `search`, `preview`, `fetch`, `set` (`--accept|--reject|--title|--clear-title|--skip on/off|--remove-art`), `accept-all`, `delete-art`, `job --clear`, `account --test`. The UI writes no media, names or results itself: every change goes through these. Exit codes: 0, 1 usage, 2 no ROM folder, 3 network, 4 TLS / clock, 5 card not writable / full, 6 art list or quota limit (`wait` lines), 7 not enough space, 8 busy (lock `/run/pocketos/pocket-scraper.lock`), 130 cancelled.
- **Files on the card:** per system `<roms>/../ES-DE/downloaded_media/<system>/.pocket-scraper/results.tsv` (one line per game: state found / check / miss / manual / own / error, score, flags, source id `libretro-github` / `libretro`, art name, kinds, bytes, time; replaces and migrates the old `misses-*.txt`), `art-index.tsv` (the art list, 14 days) and `pending/` (similar-name art held back until accepted: never on the wall). Card-wide `<roms>/../ES-DE/.pocket-scraper/summary.tsv`, `job.txt`, `rate.txt`.
- **Art lists:** the per-system index published with each PocketOS release (`art-index-<repo>.tsv.gz`, built by `scripts/build-art-index.py`; release downloads are not rate limited), else the GitHub tree API (1 + 1 per kind; a used-up quota shows `waiting for the art list · ready at HH:MM`), `--index-url` / `--mirror` override. Images from GitHub raw (`thumbnails.libretro.com` only as `--mirror`).
- **Matching:** exact 100, case / revision 95, same title 90, other region 80-85 (`region`), disc-aware, hack / translation tags flagged `version`; similar titles 50-79 are held for review (`to check`), sequel numbers never match; < 50 not found. Arcade short names use the bundled `arcade-names.tsv.gz` (FBNeo + MAME 2003-Plus, ~9,400 sets, 104 KB) and write the full title as the display name.
- **Output:** `covers/` (and `screenshots/`, `titlescreens/` when picked) `<rom path>.jpg` q85 or `.png` (transparency), fit 456x380 (`compact`; `full` 912x760 is built but not offered). Names, region, revision and libretro-database details (year, developer, publisher, genre, players) are merged into gamelist.xml only where missing; `name_user` names are never overwritten; `gamelist.xml.bak` once; atomic writes.
- **Game list:** `game-db.tsv` per system next to the art list, from libretro-database `rdb/<System>.rdb` (one download per system and 14 days, only inside a run): official name by CRC32 (files <= 64 MB) or PlayStation disc serial, then by file name. See `docs/ux/scraper.md` §13.
- **Politeness / limits:** 2 downloads in flight, >= 250 ms between starts, Retry-After honoured, 8 MB per download, decoded frame <= 16 MB. Measured on the handheld (2026-12-06, Wi-Fi): 40 GBA covers in 86 s (network-bound, 0.2 s CPU each), 58 KB per cover; 7 arcade sets 7/7 found by short name. Log: `/run/pocketos/pocket-scraper.log`.
