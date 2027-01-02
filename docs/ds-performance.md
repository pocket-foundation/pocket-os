# Nintendo DS speed (melonDS DS 1.4.0)

Goal of the owner (2027-01-01): a heavy 3D game at full speed with the 3D picture at twice the size, edge marking on, no gaps in the sound. Measured on the TrimUI Brick Pro at 2.0 GHz, in the real UI, sharp look. The DS makes 59.8 pictures a second, so one has 16.7 ms. "Scene A" is a game's 3D scene with 30 new pictures a second; "scene B" is a later, heavier one of it with 3D on both screens in turn (60 new pictures a second, edge marking on, some 57,000 geometry commands each).

**Two resolutions (owner, 2027-01-02):** in the in-game menu, Game options › Display & sound › Resolution: Original (1x, the default) or High (2x), for all DS games. The chip draws both. Until that day 1x was drawn by the CPU: scene A ran at 51-60 % with gaps in the sound, now at 99-102 % without one (core 9.9 ms, High 10.7). A change stops the game for 0.7 seconds on resuming.

| | unchanged core, 1x | 1x by the CPU (only without the chip now) | 2x ("High") |
|---|---|---|---|
| Scene A, core alone, ms a picture | 34.6 (48 %) | 28.5 (the CPU draws) | 10.3 (163 %) |
| Scene B, core alone, ms a picture | 40.5 (41 %) | 24.2 (the CPU draws) | 14.3 (117 %) |
| Scene A in the UI | | | 99-102 %, 30 new pictures every second, no gap |
| Scene A in the UI, edge marking forced on | | | 99-102 %, 30 new pictures every second, core 11.2 ms instead of 10.3, no gap |
| Scene B in the UI | | | 98-103 %, its three hardest seconds 96-98 %, no gap |

**Edge marking is the game's choice**, scene by scene (bit 5 of `DISP3DCNT`), and always followed; there is no option to turn it off. Scene A has it off in the game itself, scene B on. For the forced line above the bit was set in a copy of the save state: it stays on, and the lines are in the picture. When scene A moves on to 60 new pictures a second, single seconds are at 97-99 %, also without a gap.

At 1x drawn by the CPU the pictures of both scenes are the same as those of the unchanged core, bit by bit. Drawn by the chip they are not compared bit by bit.

## What makes it fast

All of it is in `os/package/libretro-melondsds/0002-play-at-full-speed-at-twice-the-size.patch`, for every game:

- **The graphics chip draws the 3D** (`GPU3D_Gles.cpp`), on its own thread, with the DS's rules in whole numbers. Without such a chip (or its driver) the software picture is enlarged, slowly.
- **Four threads follow the console:** geometry (`GPU3D.cpp`), 2D lines (`GPU_Soft.cpp`), the chip, and putting the picture together with display captures (`GPU_SoftHires.cpp`). Who changes what they still need waits for them, and only for that part.
- **The main thread does less:** bulk DMA, block transfers, geometry timing from tables, blocks of translated code that jump to the next one.
- **`profile.tar.gz`:** what the compiler learned from both scenes (about 10 %). It fits exactly this source in exactly this build folder (`/Volumes/PocketOSBuild/output/build/...`); elsewhere the core works and is slower, without a message.

In the UI (`frontend/src/domains/games/`):

- `retroarch_paint.c`: a picture of a core the CPU draws is copied to the panel in the background, by **one** helper: two were ready sooner but took 3 to 4 % of the speed in scene B (they push the core's data out of the small shared cache).
- `RA_ENVIRONMENT_PICTURE_STAYS` / `_GOES` (`retroarch_abi.h`): no copy of the picture is made.
- `ra_aud_slow()` (`retroarch_audio.c`): when a core turns out to be heavy (80 % of the time), the sound is stretched a little instead of breaking off.

## What did not help

Main thread on a core of its own or away from the interrupts (0 to 2 %), priority, copies past the cache, fog in the same pass. Direct jumps from one translated block to the next (2027-01-02): right, but the code grows by 17 % and the cache takes the gain back. A longer step between the two processors in fast forward (512 cycles) freezes the game: 128 is used, 256 is the limit.

Leaving out writes of the same value to ITCM used to crash the game. The reason was a fault of melonDS: a block is run while it is translated, and one that changed its own code during that run was out of date from the start; the next write of the same value happened to throw it away. Such a block is now made again at once (`ARMJIT::CompileBlock()`).

## Measure

- `STATE=<state> RES=1 scripts/bench-game.sh <ip> melondsds_libretro.so <game>`.
- **Keep the line numbers of the patched files** where you can: the profile is tied to them, a moved function loses it.
- After any change to the patch: pictures at 1x (CPU) against a core built without 0002, and at 2x against the version before.
- **New profile after a change:** add `-fprofile-generate -fprofile-update=single` to the two flag lines in the `.mk` instead of the `-fprofile-use` ones, build, play both kinds of scene for 1000 pictures with `GCOV_PREFIX=<folder on the handheld>` and quit the game, then pack the `.gcda` files, relative to the package's build folder, into `profile.tar.gz`.

## Not tested

Other DS games with 3D, polygon shadows, W-buffer and the clear bitmap in a real game, battery use, a long session.

## The slide between the screens (2027-01-02)
Scene A on the handheld, same core, sharp look; the core alone stays at 10.4 ms a picture. No gap in the sound in any run.

| | Speed | Pictures a second |
|---|---|---|
| Before, nothing pressed | 99-101 % | 30 |
| Slide view, nothing pressed | 98-102 % | 30 |
| A slide every 2 seconds | 96-101 % | 30, and 60 while it slides |
| Sliding without a pause (2.5 times a second) | 93-98 % | 41-46 |
| The pen moving all the time | 96-103 % | 55-61 |

While it slides the same game picture is drawn again at each new place, 60 times a second. Measured with sound volume 0 through the normal sound path.

## Fast forward (2027-01-02)

Goal of the owner: at least 2x in scene B at High with edge marking on. **Reached** with the installed files, in the UI, 3x setting, three runs of 40 s: 210 to 213 % on average from the 8th second of the run on, lowest second 204 %. The first three seconds after switching it on are slower (178 to 201 %). Before: 184 % at most in the core alone, and stuck at 100 % in the UI. Scene A: 278 %. 21 to 31 pictures a second are shown, see "only just" below.

Found on the way, all of it for every game:

- **The DTCM was never mapped** (`ARMJIT_Memory::MapAtAddress()`): the small fast memory with the stack of the DS's main processor. melonDS leaves a hole for it in the memory around it, and left the same hole in the DTCM itself: marked as mapped, never there. Every access faulted once and went the slowest way from then on, 25,000 words a picture in scene B. Mapped, and taken away again when a game moves it: also 9 % faster at normal speed.
- **Nobody sees most frames of a turn.** PocketOS tells the core how many frames it is until one is shown (`RA_ENVIRONMENT_UNTIL_SHOWN`): only the shown 3D picture is drawn, two frames early, so that the chip has time. Display captures that a game makes now and then are always made.
- Hidden frames mix no sound (fast forward is silent), take all geometry commands at once, and sort polygons only when they are drawn.
- **The console waited for its own 2D lines**, 1.7 ms a picture: the queue of the line thread held 32 lines and was emptied completely when full, and a game that writes to video memory while the picture is drawn stopped everything. Now it holds the lines of most of a picture, writes of the processor (video memory, palette, sprite table) wait in it too, neighbours joined, and the compose thread waits for the last lines, asleep: when it spun, the line thread found no free core. Normal speed gained too (scene B, core alone: 14.2 ms a frame before all of this, 11.6 now).
- **The clock climbed in steps** of a quarter second from what normal play needed. Fast forward takes the top clock at once.
- **A whole turn is planned with averages** (`seen_us`) and may be a little too long when the pictures wait in a queue (`queued`): a hiccup no longer drops it from 2x to 1.5x. It can run up to a tenth faster than the setting.
- **2x only just is not 2x.** Four frames in two vblanks left about 4 % of room, and some runs lost that for half a minute (202 %, single seconds 194 %; not heat, the coolest run was the slowest; cause not found). In the UI a turn is also about 0.6 ms longer than in the core alone, because the painter writes the page while the core works. When such a plan is less than 3 % above its speed, `roomier()` takes six frames in three vblanks: drawn and copied less often, faster, but about 21 pictures a second instead of 31. It goes back at 7 %.
- **The plan could get stuck at 1x** (`retroarch_plan.c`), with any core the CPU draws: slow first frames made hidden ones look too dear to run, so they were never measured again. And the cost of the one drawn frame counted for every hidden one. `scripts/test-ff.sh`.

A test program of our own moves the DTCM about and checks every word: wrong with melonDS as it is, right now. At normal speed 605 pictures each of scenes A and B, at 1x and 2x, are the same as before, bit by bit. In fast forward the 3D picture is up to two frames older than the 2D around it.

**Light drawn as solid white after a save state (found 2027-01-02, fixed in patch `0002`).** The side that keeps the time has its own copy of the matrix stack level. Loading a state did not renew it, so the game was told a wrong level, undid the wrong number of steps, and its black background was thrown away. Now the copy is taken again after every load (`GPU3D::DoSavestate()`). One scene, picture 220, white in the upper screen: 17.80 % before, 0.01 % after, in Original and High. Save and load 12 times: one game without a difference, in the other 1 of 12 loads differs from picture 33 on, not looked into, nothing seen on the screen.

Trap while measuring: in the bench of the whole UI the first argument 1 means High and everything else Original; in the bench of the core alone `RES=2` is High and `RES=1` Original.

Second trap: with the screen dark the processor is held at 408 MHz and every number is four times worse. Wake the handheld first, or set `scaling_max_freq` for the run and put it back.
