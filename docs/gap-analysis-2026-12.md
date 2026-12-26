# Gap analysis, December 2026

Scope: what `HANDHELD_ENTERTAINMENT_OS_REQUIREMENTS_v1.3_COMPLETE.md` (REQ) and `docs/ux/*.md` call for that the code does not do today. Each row was checked against the code, not against the docs' own status lines. Date: 2026-12-06.

Legend. State: missing = no code; stub = UI or script exists but does not do the job; partial = works for a subset. Impact: H/M/L for a non-technical end user. Size: S under 2 days, M about a week, L more than a week or needs kernel/driver work.

Not listed because done: Keybed themes, network settings (wi-fi, saved networks, auto-join, sleep-wake), SSH toggle, Web Companion (`daemons/pocket-webd`), PortMaster launch flow, ES-DE ROM layout, 15 libretro cores, volume boost, reader font, video resume, cpu profile, background music, hidden folders, file sort, screen-off idle, UI sounds, boot animation, top-bar glyphs, in-game pause menu with 3-channel mixer (`games_pause.c`, `retroarch.c`), hold-to-repeat, OTA check and slot switch UI.

Done since this analysis (2026-12-06, pending on-device tests where noted): game art (`pocket-scraper` + `docs/ux/scraper.md`: resumable shell-owned job, hub, review / fix / search, held-back similar names, arcade titles, release-asset art lists; names and details from libretro-database since 2026-12-13), folder playlists from Files and the music folders tab, in-game lite music player and playlist row, music audit M-01..M-05, likes and `.m3u` playlists, playlist editing and Up Next move / remove (2026-12-09, Music table), 3-band EQ, date/time settings with NTP and a first-boot clock prompt (`docs/date-time.md`), EPUB reader (`domains/ebook/ebook_epub.c`), headphone jack routing, SIGPIPE crash fix. In progress: ID3v2/FLAC tags and embedded music art.

## System

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| First-boot wizard (language, time, wi-fi, storage, theme, hotkeys) | §28.1 P0, F-12 | done 2026-12-06 (not on device yet): welcome, theme, wi-fi, date & time, a / b layout, done (`settings_setup*.c`, `shell/first_boot.c`, `docs/system-maintenance.md`). English only; no storage / hotkey / pairing steps. | H | M |
| Time zone, date/time, 12/24 h | §5.8 P0, F-12 | done 2026-12-06: Settings → date & time (auto/NTP, manual, 33 POSIX zones, 24 h), `pocket-time`, `S08pocket-clock`, unset-clock prompt. Full first-boot wizard still missing (row above). | H | S-M |
| Language / region / i18n | §5.8 P0, §26 | missing. UI strings are hard-coded English in C. No locale or string table. Inter font only (no CJK/RTL coverage check). | M | L |
| Lock screen and pocket protection | §4.6 P1, §5.10 | done 2026-12-06 (pending on-device test): Control Center `lock`, settings > privacy > lock screen (on wake) and unlock code, phone-style since 2026-12-12: power = screen off + silent lock, A unlocks, optional 4 D-pad passcode hashed in `settings.conf`, music card with X / L1 / R1, 10 s auto dark (`shell/lock_screen.c`, `docs/ux/screen-timeout.md` §10). Missing: lock hotkey, hide-metadata option. | M | M |
| Notifications / Do Not Disturb | §5.9 P1, F-21 | partial 2026-12-06: DND flag (`dnd`) honoured by `shell_toast` for unsolicited non-error toasts; last 10 notifications in Control Center > quiet > X (`shell/shell_notify.c`). No per-category toggles. | L | M |
| Control Center completeness | §4.4, F-21 | partial 2026-12-06: added display off, sleep timer (15/30/60/90 min), screenshot, quiet (DND + history) and lock (`shell/control_center.c`, `shell/cc_draw.c`). Still no airplane, incognito, perf profile tile. | M | M |
| Display-off vs suspend as separate modes | §5.4.2 P0 | done 2026-12-06 (pending on-device test): Control Center display off and power button = sleep / screen off, auto sleep 1/5/15/30 min/never, video at screen off pause / keep audio (`core/idle.c idle_force_off`, `shell/shell_power.c`). | M | M |
| Power service daemon, suspend diagnostics, wake-source policy | §5.4.3-5.4.5, §3.3 | missing. `daemons/pocket-powerd/` is an empty directory. No wake-source registry, no last-wake-reason. | L | M |
| Auto-suspend / shutdown timers, critical battery policy | §5.4.6 P1, §5.4 | partial. Low-battery policy exists in `core/sys_power.c`; no idle-to-suspend or timed shutdown settings. | M | S |
| Accessibility: text size, high contrast, reduced motion, colour-blind aids | §26 | missing. No such prefs in `settings_data.c`. Fixed 16 px floor. | M | M |
| Notification of storage / low-space state | §5.11 P0 | done 2026-12-06 (not on device yet): settings → system → storage (statvfs, per-category walk, system slot) and a once-per-boot low-space toast below 500 MB. No cache cleanup, no format (by design). | M | M |
| Diagnostics UI and support bundle | §27.1-27.2 P1 | missing. No diagnostics screen; logs go to stderr and `/var/log` tmpfs. No export. | L | M |
| Hardware tests (display, audio, button, stick) | §27.3 | missing. No test screens. | L | S-M |
| Backup / restore of settings and saves | §23 P0/P1 | done 2026-12-06 (not on device yet): `pocket-backup create/restore`, settings → system → backup & restore. One scope (settings + saves + states), no category picker, retention or other destinations. | M | M |
| Screenshots | §4.4, Control Center spec | done 2026-12-06 (pending on-device test): Control Center tile + `screenshot` hotkey (hotkeys.conf), PNG via zlib off the UI thread to `<SD1>/screenshots/<yyyymmdd-hhmmss>.png`; games capture the core frame (`shell/screenshot.c`, `core/png_write.c`). | L | S |
| Hotkey manager (user-configurable combos) | §17.3-17.4 P0 | stub. `pocket-inputd` hard-codes quit/volume combos for PortMaster (`port_watchdog.c`); RetroArch hotkey btn in `retroarch.cfg:36`. No profile, no UI. | M | M |
| Controller remap and stick calibration | §5.6 P0 | missing. Stick centre 2048 / deadzone 140 hard-coded in `daemons/pocket-inputd/main.c`; audit `docs/brick-pro-reference-audit.md` row 50 says per-unit spread causes drift. | M | M |
| OTA apply from UI | §5.12 P0 | done 2026-12-06 in the UI (tested with a fake feed, not on device): check, notes, download with progress / cancel, SHA-256, install with progress, restart, post-reboot result toast (`settings_update.c`). The muOS ramdisk always booted p5; the PocketOS initramfs (2026-12-06, qemu-user tested only) honours `pocket-slot` with a 3-boot trial fallback, but needs `p1` rewritten on the device (`docs/system-maintenance.md`). Ed25519 release signing 2026-12-13 (`docs/ota-architecture.md` §3.1; desktop-tested, no release key yet). | H | S-M |
| Factory reset / recovery menu | §5.12, §23.3 | done 2026-12-06 (not on device yet): settings → system → reset (reset settings with hold-A, copy to backups first; previous system; erase-from-a-computer advice). No safe mode or boot-time recovery (no boot hook exists). | M | S |

## Games

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| Per-console / per-game emulator choice | §6.3.1 P0 | missing. One core per system from `games_systems.c`; no override UI. | M | M |
| Beginner emulator settings + save-scope prompt | §6.3.2-6.3.3 P0 | partial. Core options list and reset exist (`games_menu_sub.c`); no basic categories, no scope prompt, no per-game/per-console profiles. Shader/aspect toggles via `retroarch_fx.c`. | M | L |
| Advanced / native RetroArch visibility toggles | §5.6.1 P0/P1 | missing. No toggles in `settings_data.c`. | L | S |
| BIOS manager and missing-BIOS check | §6.5 P0 | partial. `games_bios.c`: per-system table (required / one-of / optional / per-extension, HLE flag) with size + MD5 from libretro docs, MD5 cached on disk by path+size+mtime, checked only when a system tab or the bios sheet opens and at launch. Red `bios missing` / `bios doesn't match` badge on the system tab, launch sheet (`games_prompt.c`), Y > `bios files` info sheet. No import wizard, diagnostic export or duplicate detection. | H | M |
| Compatibility center | §6.6 P1 | missing. | L | M |
| Save-state manager (slots, thumbnails) | §6.7 P0 | partial. Auto + 5 slots in a 2 x 3 grid with 176x132 thumbnails, date, overwrite confirm and Y delete (`games_slots.c`); files written on a worker thread (`games_state.c`); auto state on quit + "continue where you left off?" on launch, `settings > gaming > resume games`. No rename, notes, favourites or backup. | H | M |
| RetroAchievements | §6.9 P1 | missing. No code. Needs rcheevos plus TLS and RAM budget. | L | L |
| PortMaster GPU SDL2 | portmaster doc §3, §12 | done (2026-12-12, verified on device). SDL2 `mali` fbdev EGL driver + GLES2; PortMaster GUI, native SDL2, GL4ES, LÖVE, Godot 3 (FRT), GameMaker, westonpack and libretro-core ports (via the `retroarch` shim) run; port buttons setting. Open: quit/volume keys need a physical-button check; Godot 4, Java, Mono untested. | M | done |
| Favorites, play time, last played | §6.1 | partial. Favorites in wall/gamelist; no play-time tracking confirmed beyond recents. | L | S |
| Rewind / fast-forward / disk swap in pause menu | §6.7 | missing. No such actions in `games_pause.c`. | L | S-M |

## Music

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| Equalizer and effects | §7.5 P0/P1 | done 2026-12-06: 3-band biquad EQ in `pocket-musicd` (`eq.c`), bypass at 0 dB; no presets/loudness yet. | M | M |
| Tag reading: ID3v2, FLAC/Vorbis, embedded art | §7.2 P0 | in progress (agent, 2026-12-06). | H | M |
| Lyrics | §7.7 P1 | done 2026-12-06: `.lrc` sidecar + embedded USLT / LYRICS, synced view in Now Playing (Up opens it, §2.2.1 of `docs/ux/01-media-apps.md`), plain text scrolls (`docs/ux/music-playback.md`); no editing, offline provider or karaoke word highlight. | L | S-M |
| Headset buttons, route change auto-pause | §7.3.3 P0/P1 | partial: unplug auto-pause done with jack routing; headset buttons (KEY_MEDIA, volume on the jack input device) not mapped. | M | S |
| Audiobooks and podcasts | §11 | missing. No code or screen. Podcasts need network and storage. | L | L |
| Playlist management and Up Next editing | §7.4, `docs/ux/01-media-apps.md` §2.5 | done 2026-12-09 (desktop, not on device yet): create (keyboard, default "playlist n"), add from the library (Y on a song, album, artist, playlist or folder), from Now Playing options (current song, save queue) and Up Next (save as playlist); inside a playlist play, shuffle, remove, move, rename, delete (cancel first, the `.m3u8` only). `pocket-musicd` writes `<music>/playlists/*.m3u8` atomically (`music_playlists.c`: PLNEW / PLADD / PLRM / PLMOVE / PLREN / PLDEL), keeps missing items as unavailable rows. Up Next: Y move, X remove (QMOVE / QRM, never the playlist file). Missing: play next / add to queue, select mode (several items at once), remove duplicates / missing, "add again?" question, follow Files renames (PL20), playlists from SD2. | M | M |
| Gapless / crossfade, ReplayGain | §7.3 | done 2026-12-06: sample-exact gapless via a pre-opened next track in `player.c`, crossfade off/2/4/6 s with album continuity, ReplayGain off/track/album with peak limiting (`docs/ux/music-playback.md`); not yet measured on the device. | L | M |

## Video

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| External subtitle load, size and delay | §8.3 P0 | done (2026-12): sidecar auto-load (`sub-auto=fuzzy`, same folder), subtitle sheet with track list, size, delay (±5 s / 0.1 s), position; per-video memory (`video_tracks.c`, `video_store.c`). Still missing: preferred / forced language rules, colour / outline options, codepage setting. | M | S |
| Audio track picker | §8.4 P0 | done (2026-12): audio sheet with language, title, codec, channels; per-video memory. Still missing: preferred languages, audio delay. | L | S |
| Hardware decode on A133P | §8.2, §24 | measured (2026-12): no usable hwdec (no V4L2 m2m / request device). Software profile in `video_perf.c` (scale in mpv's filter thread, deblock skip for 1080p H.264 / 720p+ HEVC) reaches ~28-30 fps up to 1080p30 8-bit; measured stutter toast. See `docs/brick-pro-hardware.md` "Video decode". | H | L |
| Video processing, network playback | §8.5-8.6 P1 | missing. | L | M |
| Thumbnails / resume badges in library | §8.1 | partial. Resume exists; no thumbnail generation. | L | M |

## Reader, Photos, Files

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| EPUB and PDF actually render | §9.1-9.2 P0 | partial: EPUB done 2026-12-06 (zlib zip reader, XHTML to text, covers, TOC, resume, italics); no images in chapters. PDF done 2026-12-06 via MuPDF 1.22 (trimmed build: base-14 fonts only, ~5.1 MB lib + ~1.8 MB deps; A53: 36-120 ms text page, ~330 ms 300 dpi scan at 1024 px; peak RSS 30-46 MB): worker-thread render, fit width/page, 5 zoom steps + pan, go to page, outline as TOC, resume by page. No PDF text search, no auto-crop, no continuous scroll. | H | L |
| Comics (CBZ/CBR) | §9.4 P0/P1 | partial (2026-12-06): CBZ (own zip reader) and CBR/CB7/CBT (libarchive, BSD) with natural page order, first page as cover, libjpeg DCT-scaled decode (stb for PNG/GIF/BMP) capped at 2x screen area, only the next page preloaded; fit width/page, zoom + pan, right-to-left toggle (auto from ComicInfo `YesAndRightToLeft`), per-book direction / fit, bookmarks. Missing: WebP pages, rotation, thumbnails, auto-crop, vertical strip mode; Files does not yet route .cbz/.cbr to the reader. | M | M |
| Bookmarks, search in book, TOC, annotations | §9.2-9.3 | partial: TOC (EPUB nav/NCX, PDF outline); bookmarks for EPUB / comics / PDF (reader menu add/remove, list + jump, stored with the position cache); EPUB search (OSK query, chapter-by-chapter worker with cancel, 200 hits with snippets). Annotations / highlights out of scope. | M | M |
| Photo viewer and gallery | §10 P0/P1 | partial. `frontend/src/domains/photos/`: folder grid over `<SD1>/photos` (+ `screenshots`), name/date sort, on-disk thumb cache (`.pocketos/thumbs`), viewer with zoom/pan/turn/info, EXIF orientation, slideshow; Files opens images in it. Missing: favorites, animated GIF, Fill mode, keep-zoom, copy/move/delete from the viewer. Left stick pan done 2026-12-09 (`core/stick.h`). | H | M |
| File operations | §12.3 P0 | partial (2026-12-06, pending on-device test). Copy, move, delete, rename (extension kept apart, SELECT edits it), new folder, exFAT name checks, multi-select (Y marks, select all), folder size on a worker (`files_ops.c`, `files_name.c`). Transfer manager (`files_xfer*.c`): one worker thread, progress with bytes / files / speed / time left, cancel, keep browsing (hint-bar percent), finish toast + failed-file list, conflict dialog (skip default / keep both / replace, apply to all), same-fs move = rename(2), cross-fs = copy + size check + fsync + delete, one sync() at the end, low-space check, auto-sleep held off. Lazy listing (stat only drawn rows, cap 16384). Missing: trash, duplicate as its own op, hash, archives, queue of several transfers, retry, "replace if newer". | M | M |
| Transfer manager | §12.5 P0 | missing. Copies run inline (`copy_data`). | M | M |
| Unsupported-file action sheet | F-27 | done (2026-12-06): "PocketOS can't open .xyz files" with info / move / delete (`files_sheets.c`). | L | S |
| Universal search scope | §13.1 P0 | partial 2026-12-06: sources games (gamelist.xml names + ROM file names), music (daemon list: title/artist/album), videos, books, photos, files; typed on the shared keyboard (`core/osk`), searched 250 ms after typing stops, grouped results with counts, A opens in the app, Y shows in Files (`domains/search/`). On-demand name index per source in `.pocketos/search/<source>.idx`, rebuilt when folder stamps change (`search_index.c`, `search_src.c`); 20,000 entries: build ~45 ms, query ~3 ms (desktop, warm cache). No playlists, apps, typo tolerance, metadata beyond names, or SD2 files. | M | M |
| Recent Activity completeness | §13.5, release gate | partial 2026-12-06: kinds game, music, video, book, comic, photo (photos kept out of "all"); "continue" (game auto save, video/book stopped part way, music queue) separate from "recent"; remove one entry or clear a filter behind a cancel-first confirmation, history only (`home_recent*.c`, `core/recents.c`); settings > privacy & history > incognito + clear history. No audiobook/podcast, retention, export, session details or sort modes. | M | M |

## Network

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| Bluetooth audio output (A2DP) | §5.1, §5.3, §7.3.3 | partial (2026-12-06). bluez-alsa 4.1.1 (SBC, a2dp-source) + bluetoothd audio profiles; `pocket-bt-audio` runs only while the radio is on; ALSA `default` follows `/run/pocketos/asound-route.conf`; music/video reopen and pause on disconnect; volume via bluealsa soft volume; top-bar glyph. Open: one stream per sink (no mixing; UI sounds off on BT), `retroarch.c` take/give hook, not yet verified with a real sink. `docs/bluetooth-audio.md` | H | S |
| Playback handoff and sync with web | §16 P0 | partial. Web music cmd/tracks exist (`pocket-webd` `/api/music/*`); no video, no handoff flow. | L | M |
| Web video, books, photos, search, remote settings | §15.9-15.14 | partial. Routes limited to files, upload, music, info, pair. | L | M |
| Network sources (SMB/WebDAV) | §18 | partial 2026-12-12. SMB2/3 (libsmb2) and FTP in Files → network: saved servers (passwords encrypted with a key bound to the handheld), browse, download and upload with the transfer panel, stream video through a localhost bridge, open songs, books and pictures through a cache. Rust helper `pocket-netfs`. Missing: WebDAV, FTPS/SFTP, browsing the local network (mDNS/NetBIOS), streaming audio, the on-device test. `docs/network-places.md` | L | L |
| Wi-fi captive portal, error copy | F-27 | not found. | L | S |

## Hardware / platform

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| Headphone jack detect and speaker/headphone routing | §5.3, §7.3.3 | done (2026-12-06), pending a plug test on the device: `pocket-inputd` watches `SW_HEADPHONE_INSERT`, `pocket-audio-route` switches amp/LINEOUT, unplug pauses music and video (`docs/brick-pro-hardware.md` "Headphone jack"). | H | M |
| Rumble | §5.6 | missing. GPIO227 held low in `S00pocket-hw`; no daemon or setting, no libretro rumble callback. | L | S |
| RGB LED control and UI | UX 03 | missing. Hardware notes in `docs/brick-pro-hardware.md`; no code touches LED paths. | L | S-M |
| Battery charge LED / low-power LED | | not controlled by OS (kernel handles). | L | S |
| Suspend reliability / wake handling | §5.4.3-5.4.4 | partial. `sys_power.c` quiesces inputd and Wi-Fi then writes mem. No wake reason, no failure fallback proof. XR829 blocks suspend per comments. | M | M |
| Thermal protection and fan/temp readout | §5.5 P1 | missing. Only `cpu profile`; no temperature read or throttle action. | M | S-M |
| RAM budget guard (background services) | §24.2 P0 | unmeasured. No per-service budgets or OOM policy. Device is RAM-limited: libmpv + cores + webd + ssh may collide. | M | M |
| Stick calibration screen | §5.6 | missing (see System). | M | M |

## Release / Compliance

| Item | Req ref | Current state | Impact | Size |
|---|---|---|---|---|
| Kernel / U-Boot GPL source | §25, `docs/release-process.md` | accepted risk. Vendor `kernel.bin`, `boot_package.fex`, `tui_emmc.ko` ship unmodified with no source (TrimUI publishes none). Decision recorded 2026-12-06; release notes must repeat the NOTICE paragraph. Legal-info step exists but not automated in `build-image.sh`. | M | S |
| Provenance of `pocket-inputd` (muOS GPL-3.0 similarity) | audit §5 | partial. Root `LICENSE` and `NOTICE` exist; the daemon has its own LICENSE/NOTICE. Provenance note from the audit still worth a final legal check. | L | S |
| Proprietary Wi-Fi/GPU blobs redistribution terms | portmaster doc | uncertain, recorded as "as other CFWs do". | M | S |
| Release gate tests (hotkey collision, suspend, mixer reset) | §29.3 | missing. No test dir in repo besides architecture script. | M | M |
| Crash reports inspectable before upload | §27.2 | missing. | L | S |

## Suggested next 10 (by end-user impact, low-power / low-RAM aware)

1. Real EPUB (and plain text) rendering in Reader. Use a small streaming parser (miniz plus a minimal HTML-to-text pass) and render one chapter at a time, so RAM stays flat. PDF can wait or use pre-rendered pages. Today the reader opens nothing.
2. Headphone jack detect and speaker/headphone routing (ALSA control events in a tiny watcher, reuse `pocket-inputd` poll loop). Prevents speaker blare with headphones plugged in; no extra RAM.
3. Bluetooth A2DP output via bluez-alsa (about 1 MB, no PipeWire). Pairing UI already exists, so this makes it useful. Add a route indicator in the top bar.
4. Time zone and date/time setting plus 12/24 h, then a short first-boot wizard (language fixed to English for now, time zone, wi-fi, theme). Fixes wrong clock and history ordering with minimal code.
5. Photo viewer: grid and full-screen view with zoom/pan using SDL2_image, downscale on load to cap texture memory (1024x768 max), folder-based. Home already has the tile.
6. Missing-BIOS check with plain-language message and badge at launch (list of required files per core, check `bios/` folder). Prevents the most common "game won't start" support case.
7. Save-state slots with auto-resume prompt and thumbnails in the pause menu (thumbnail at 160x120 stored beside state). Non-technical users expect "continue where I left off".
8. Music tags: ID3v2 and FLAC/Vorbis comments plus embedded cover extraction, cached on SD, off the UI thread. Otherwise libraries show raw filenames.
9. OTA update flow completion in Settings: download with progress, verify, apply, reboot, rollback notice; plus factory reset entry. Verify `KIND_OTA_CHECK` drives `pocket-update download/apply`, since only status is read today.
10. Video playback guard rails: test and document supported codecs and resolutions on the A133P, set mpv `hwdec`/low-quality scaling profile and a "this video may stutter" notice, add external subtitle load and subtitle size. Prevents frozen video on a slow CPU.

Next tier: lock screen/pocket protection, Control Center tiles (display-off, sleep timer), file rename/new-folder, EQ/loudness preset, stick calibration, text size, manual display-off, thermal readout, CBZ comics, per-game emulator and settings profiles, RetroAchievements, PortMaster GPU.
