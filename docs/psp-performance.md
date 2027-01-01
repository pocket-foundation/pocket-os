# PSP performance: what made it fast

**Status:** measured 2026-12-25 on the TrimUI Brick Pro. **Code:** `os/package/libretro-ppsspp/` (core patches), `frontend/src/domains/games/retroarch*.c`, `games_clock.c`, `frontend/src/fbdev*.c`, `main_hud.c`, `/etc/powervr.ini` in the rootfs overlay. **Tool:** `scripts/bench-game.sh`.

The goal was 60 new pictures a second at full speed in a heavy commercial 3D game. A PSP picture has 16.7 ms. Three threads each need most of that: the emulated CPU, the graphics lists, and the GL driver. They share 512 KB of second level cache, so work saved on one thread also makes the other two faster.

## 1. Result

"Before" is PPSSPP 2.0.2 with patches `0001` to `0009` and the UI from the same day (UI `11f74840`, core `da1d8222`). "After" is the core `daa2b422` with patches `0001` to `0020`. The letter names the UI build used for that number.

| Scene | Before, pictures/s | After, pictures/s | Runs before / after |
|---|---|---|---|
| Fight, look `soft` | 44.4, 43.5 | 59.9, 60.0 (A), 60.0 (B), 60.1 (C) | 2 / 4 |
| Fight, volume bar up | 38.4, 38.4 | 59.9, 59.7 (A), 59.8 (B), 60.0 (C) | 2 / 4 |
| Fight, music in the background | 43.0 | 59.9 (A) | 1 / 1 |
| Fight, look `sharp` (**the default**) | 44.0 | **56.1**, lowest second 51 (B) | 1 / 1 |
| Heavier fight, `soft` | 51.2 | 59.9, but **51 to 57 in seconds 2 to 5** (A) | 1 / 1 |
| Core time per picture, fight, `soft` | 19.7 to 20.4 ms | 12.0 to 12.5 ms | 2 / 4 |

| Start from a save state | Before | After |
|---|---|---|
| Longest stop of the picture | 5.1 to 5.2 s | 0.44 to 0.47 s |
| No sound | 5.9 to 6.1 s | 1.2 s |
| No sound, first time a scene is ever started | 5.9 to 6.1 s | 2.6 s (C, 2 runs) |
| Pictures/s in seconds 2 to 6 | 22, 28, 28, 33, 40 | 55 to 60 from second 2 or 3 on |

Speed was 98 to 100 % in all rows. The sound never ran dry after the first seconds, apart from single gaps of up to 3 ms.

**UI builds.** A = `e21f1268`, B = `2c237ac0`, C = `a6ee5b94` (final). The UI was rebuilt twice after the first table, for the two faults at the end of section 3. The core and the drawing code did not change. Only the rows marked C were measured on the final UI.

**How it was measured**
- Real UI, normal frameskip, stock governor (it reaches 2.0 GHz), screen on.
- Average of seconds 9 to 20 after the start, no buttons pressed. The heavier fight: seconds 9 to 17, because the player's figure was dead after that.
- 42 to 59 °C at the start of a run, 56 to 68 °C at its end.
- The table counts pictures put on the screen. In separate runs with an earlier build a checksum of every page showed that each one was a new picture. The game's films are the exception: they hold 30 different pictures a second, on a PSP too.

**Still below 60:** the look `sharp`, the first seconds of the heavier fight, and looks drawn by the CPU (scanlines, LCD: 28 to 33 in the fight, 47 to 50 on the title; measured with the old build, not repeated). Fast forward gave nothing in heavy scenes until 2027-01-01, see below.

**Fast forward (2027-01-01, patch `0022`; Dreamcast: Flycast patch `0003`).** Every picture was drawn, also those never shown, and the core held itself to 60 a second. Now the UI tells these two cores how fast to go (`RETRO_ENVIRONMENT_GET_THROTTLE_STATE`, `ra_perf_env()`; on purpose not `GET_FASTFORWARDING`: the Saturn core stops skipping pictures on it). A run goes on until the next picture that will be shown, and what lies between is not drawn: 60 pictures a second with time to spare, down to 20 (Dreamcast 30) when it is short. Measured on the handheld at 4x, 2.0 GHz, from save states of the owner's: a heavy PSP game 110 % -> 250 %, a heavy Dreamcast game 100 % -> 157 %, a light PSP program 400 % at 60 pictures as before; after it 100 % again. What is left is the emulated CPU: its one thread is at 93 to 100 %, so 4x is out of reach in such scenes. The mark shows the speed really reached, counted from the game's sound. Achievements are looked at once per shown picture while it runs.

**A game that can't reach 60: section 2.8.** That scene went from 35 to 40 uneven pictures/s with sound gaps to a steady 30 without gaps.

## 2. What made the difference

Ordered by gain. The gains come from separate tests, often in a small test player without frameskip, so they do not add up to the table above. "Patch" means a file in `os/package/libretro-ppsspp/`. To turn a patch off, take the file out and build with `scripts/build-image.sh --dev=libretro-ppsspp`.

### 2.1 The first round (part of "before")

With all of them the test player drew 50 pictures/s in the fight. With one switched off:

| Patch | Problem and fix | Without it |
|---|---|---|
| `0004` | Small copies of vertex data to video memory were drawn into an old framebuffer, a render pass each. Now they are plain copies. | 29 |
| `0009` | The PSP's graphics lists ran on the emulated CPU's thread. Now they have their own. Option "Graphics Lists on Another Thread". | 30 |
| `0007` | Far textures were read in full size. Now the GPU makes smaller ones. **The picture changes:** far textures are softer and shimmer less, 2 to 6 % of the pixels differ visibly. Option "Generate Mipmaps". | 34 |
| `0005` | Each read of the own picture made a copy of it. Depth was loaded and stored for nothing. | 37 |
| `0006` | The driver copied buffers that were still in use. Now they are mapped. | 38 |

### 2.2 Skipping pictures only when it helps (`0017`, `0019`)

- **Problem:** the machine could draw 55 pictures/s, but automatic frameskip turned that into 43 to 45. A skipped picture saves only 3 to 5 ms.
- **Cause 1:** two flips inside one vblank counted as "a whole frame late". The skip caused the next such flip, and so on: 17 to 20 pictures/s for good.
- **Cause 2:** a game that was 13 to 16 ms late stayed late, because pages wait for the vblank. Every small delay then cost a picture. About one run in four stayed at 44 to 52/s.
- **Fix:** late means at least one vblank (`0017`). Up to 40 ms of delay are written off, and once pictures must be left out, that goes on until nothing is missing (`0019`).
- **Gain:** heavier fight 17 to 35 → 52 to 57/s in the first seconds (`0017`, together with the earlier start of the list thread). With `0019`, 9 of 9 runs of the fight were fast; before, 2 of 8 were slow.
- **Trade-off:** the game may run up to 40 ms behind. The sound queue covers it. Option "Auto Frameskip" turns skipping off.

### 2.3 Drawing straight into the screen's memory, in the PSP's size

- **Problem:** the core drew into a buffer, the UI scaled that with the GPU into a 1024 × 768 page, and the screen read the full page.
- **Fix:** the core draws into the page itself (`retroarch_direct.c`, `retroarch_show.c`; patch `0015` turns the picture the right way up). With the look `soft` the page is only 480 × 360, and the display engine enlarges it while it is shown (`fbdev_pan.c`).
- **Gain:** without frameskip 55.5 → 59.4 pictures/s and 93 → 99 % speed for the small page alone. Core time 16.4 → 13.7 ms.
- **Trade-off:** only `soft` can use the small page. Since 2026-12-27 `soft` is what PSP starts with (`games_fx_sys.c`; the user found `sharp` jagged: 480 x 272 grows 2.13 times, so nearest neighbour makes pixels of 2 and 3). A look saved before that stays. To turn it off, choose another look.
- **A page is wiped before the core's first picture in it:** while a game loads, PPSSPP hands over pictures it never drew, and the panel showed what the memory held (old screens, flickering from page to page).

### 2.4 Volume bar and messages on their own display layer

- **Problem:** the game lagged while the volume bar, a message or the fast-forward mark was up.
- **Cause:** the UI left the fast path, waited for the GPU, and drew the bar into every page with the CPU. Each volume press also started the program `amixer` (8 to 12 ms) and wrote the settings file (1 to 5 ms).
- **Fix:** the bar is on a layer above the game (`fbdev_hud.c`, `main_hud.c`), drawn once per change. The volume is set with an ioctl (`core/sys_hw.c`). The level is saved 0.7 s after the last step by a helper thread (`core/later.c`).
- **Gain:** 34 to 45 → 55 to 61 pictures/s with the bar up. The first press still costs one picture of 30 to 42 ms.
- **Trade-off:** a power cut soon after a volume change keeps the old level. There is no switch; without the layer the old way is used by itself.

### 2.5 Shaders: keep them, and compile them once

- **Problem:** 5 s of silence after loading a state, then 7 slow seconds.
- **Cause 1:** the driver needs about 0.13 s per shader program, and a scene has 37.
- **Fix 1:** patch `0016` keeps finished programs in `saves/PSP/SYSTEM/CACHE/<disc id>.glprograms`. It checks them and the driver's version. The file is at most 24 MB; about 0.5 MB in the tests. Deleting it is safe.
- **Cause 2:** the driver compiles every program a second time on its own thread. That took a whole CPU core for 7 s.
- **Fix 2:** `/etc/powervr.ini` with `ShaderRecompileEnable=0`.
- **Gain:** the stop went from 5.1 to 0.45 s. The setting is worth about 15 pictures/s in the first 7 s.
- **Trap:** sections in `powervr.ini` go by **program name**. `[pocketos-ui]` does nothing for a copy called `pocketos-ui-test`. That cost us three wrong explanations.

### 2.6 Smaller gains in the core

| Patch | Problem and fix | Gain |
|---|---|---|
| `0014` | The game clears its 16 bit picture as if it were 32 bit. PPSSPP converted the whole picture there and back. Now it fills it directly. | +3.2 to 3.5 pictures/s |
| `0012` | The game copies vertices and textures to video memory before each draw, 1.27 MB a picture. Now they are read from the source: 0.24 MB. | +1.2 to 1.5 pictures/s |
| `0010` | Blur steps that read an untouched part of the picture share one render pass. A pass costs about 0.65 ms, a draw much less. | +1 to 2 pictures/s |
| `0018` | Colours that are all zero are a constant. A buffer that did not change is not sent again. | +0.5 to 1.1 pictures/s |
| `0013` | Translated code asks for the next lines of code early. The sound mixer has its own thread. | 0.5 to 0.8 ms (mixer) and about 0.8 ms (code) of the emulated CPU's thread; no more pictures/s alone |
| `0011` | Translated code that rarely runs is kept apart, so the rest fits the cache better. | 0.25 to 0.8 ms of the same thread |

Pictures of an earlier build with `0001` to `0018` were compared with the old core in 15 frames of 5 scenes. The largest difference was 10 of 255 in one colour.

### 2.7 Smaller gains in the UI

- **Priority:** while a game runs, its threads are at nice -10 (`PLAY_NICE` in `games_clock.c`), behind the sound. One early test gave +4 pictures/s. A later one could not show it again.
- **Clock at the start:** a game that draws with the GPU starts at the top clock, and goes back there after a pause. Not measured alone.
- **Chores:** the battery is read by a worker (it held the UI for 5 ms every 5 s), and other checks run every fourth turn. 56.7 → 57.4 pictures/s in the heavier fight.

### 2.8 A lower PSP clock when a game can't keep up (`0021`)

- **Problem:** another heavy game stuttered in sound and picture. It asks for the PSP's 333 MHz and then tries for 60 pictures/s, but each one costs the emulated CPU's thread 22 to 26 ms here. So it was always late.
- **What does not help:** skipping pictures (a skipped one costs that thread the same), the look `soft`, no readbacks, lazy texture caching. Making the sound longer (`retroarch_stretch.c`) closed the gaps, but 3 or more repairs a second can be heard.
- **Fix:** while a game is late it gets 222, then 190, then 166 MHz, until it settles at 30. It goes back up in light scenes. If it falls below 25 the last step is taken back for good, because a game that counts pictures would play in slow motion. Code: `__PowerNoteFlip()` in `Core/HLE/scePower.cpp`.
- **Fix in the UI:** cores that draw with the GPU start with a full sound queue (60 ms), not half of one.

| Same scene, seconds 5 to the end | Before (option off) | After |
|---|---|---|
| New pictures/s | 24 to 40, changing | 30, up to 50 for moments |
| Speed | 94.5 % | 99.7 % |
| Sound gaps / repairs | 2 / 52 in 16 s | 0 / 8 in 36 s |

- **Trade-off:** fewer new pictures at best, but evenly spaced. To turn it off: core option "Lower CPU Clock When Too Slow".
- **Not touched:** games that ask for 222 MHz or less, a clock the user picked, and games listed under `RequireDefaultCPUClock` in `compat.ini` (the game of section 1 is one).
- **New pictures** were counted with a checksum of each page on `/dev/fb0`. "Shown" counts repeats too and says 58 here.

## 3. Bugs found on the way

- **Frameskip that never recovers:** section 2.2.
- **Cheat file emptied:** PPSSPP emptied a file in the user's PSP cheat folder at every start, under a wrong name. Codes also ran on the wrong thread. Patch `0020` keeps them in memory (`docs/ux/cheats.md`).
- **Crash on the first copy of a framebuffer:** the driver has the copy function under another name than PPSSPP looks for, so it called address 0. Patch `0003`.
- **Shaders compiled again and again:** section 2.5.
- **"start with these on" for cheats did nothing, on any system:** the list was applied before the game counted as active (`retroarch.c`). The message claimed the opposite.
- **Slow volume bar after a start with the screen off:** the display engine reports the screen's layer as off then. The UI took that for an unknown display and never used its own layer (`fbdev_hud.c`).

## 4. What did not help

| Tried | Result |
|---|---|
| Vulkan | 49 to 51 pictures/s. The GPU needs 19.9 ms a picture, 13.1 with GLES. |
| Threads tied to CPU cores | 60.2 → 60.4: within the noise. |
| Merging draws | Of 130 draws in the main pass, 107 change the texture. Only 6 could be merged. |
| Two GL threads | The driver locks both: 568 µs per pass each, 280 µs for one alone. |
| Base vertex instead of new vertex pointers | +0.1 to 0.3 pictures/s. |
| Last pass folded into the one before | Slower in 6 of 6 runs: 58.5 against 60.1. |
| Leaving out the copy before a blur | Not a copy: it is a half-size version. The picture would change. |
| Real call and return pairs in translated code | 55.2 to 55.5 against 55.6 to 55.8. |
| `-O3`, two frames in flight, a vertex cache | No gain. |
| Driver hints (9 others in `powervr.ini`) | No gain. `HashEnables=0` and `OptimisedValidation=0` are slower. |
| `FBODepthDiscard=1` | +2 pictures/s, but wrong: it drops depth that a game may still need. |
| A thread that only frees fences | About +0.9 pictures/s in the test player. Left out: small, and one more thread. |
| Cache tricks (non-temporal loads, `STRM` prefetch) | This chip ignores them. Only less data helps. |
| A "60 fps cheat" | Not needed: the game does not limit itself below 60, except in films. |

## 5. How to measure again

`scripts/bench-game.sh <ip> <core> <game file on the handheld> [seconds]` runs one game in the real UI and prints each second. It uses its own files and starts the normal UI again. `LOOK`, `STATE`, `UI` and `CORES` choose the look, a save state and other builds. It prints pictures **shown**, so films count double.

- **Compare in turn:** old, new, old, new, in one session. The same core gave 57.2 to 58.4 in one session and 55.6 to 56.1 in a warmer one.
- **Compare the same second of the same scene.** Without buttons the player's figure dies. The "game over" screen takes 1 to 2 ms and looks like a great result. Look at the core time and at the picture.
- **Test the exact files you ship**, under the program name `pocketos-ui`.
- **Which thread is slow:** read `utime` of every `/proc/<pid>/task/*/stat` twice, a few seconds apart. Look for busy threads that should not be there: threads of the driver carry the name of the thread that made them.
- **Real pictures or repeats:** make a checksum of each page before it is shown.
- **Sound gaps:** wrap `SDL_QueueAudio` with `LD_PRELOAD` and note when the queue was empty.
- **What the panel shows, with all layers:** `echo /tmp/x.bmp > /sys/class/disp/disp/attr/capture_dump`.

## 6. Warnings

- **Never write to `red_zone`, `poison` or `store_user` under `/sys/kernel/slab` while the system runs.** The kernel still holds objects in the old layout. It crashed here and needed a reboot.
- **Heat:** from 70 °C the CPU is slowed down. Start each run below 60 °C.
- **Alpha:** the panel shows a pixel's alpha. Everything written to the screen's memory needs a top byte of `0xFF`.
- **The HUD layer outlives the UI.** The kernel does not remove it after a crash. The UI takes a left over one away when it starts; keep that in `fbhud_open()`. A UI from before 2026-12-25 does not do it.
- **A framebuffer that is drawn once and never used again** makes a driver thread spin (0.7 ms a picture).
- **The screen's state changes the numbers:** with the panel off the same core was 2 pictures/s faster.

## 7. Open ideas

- **Kernel option `slub_debug=-` (not tested, needs the user's OK and a reboot).** The vendor kernel checks every small memory object, in all 139 caches. The driver makes many per picture. Switching off one of the four checks (`sanity_checks`, safe at run time) gave +1.1 pictures/s in 3 of 3 pairs. The rest can only go at boot; the estimate is 0.5 to 0.9 ms per picture. The change is ` slub_debug=-` at the end of `cmdline` in `scripts/mk-sunxi-boot.py`, installed with `pocket-bootimg install` and undone with `pocket-bootimg rollback`. Risks: both slots share this partition, so a bad image needs the SD card recovery in `docs/system-maintenance.md`. And driver errors that the checks absorb today could do harm.
- **`sharp` without its own scaling pass:** the 4 pictures/s it still lacks are that pass.
- **Scanlines and LCD on the GPU,** with the same picture.
- **A compiler profile (PGO)** for the core: not tried.
- **Not tested:** a second commercial game, full sleep and wake during a PSP game, long sessions, battery use.
