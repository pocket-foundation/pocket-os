# Dreamcast performance: what made it faster

**Status:** measured 2026-12-25 / 26 on the TrimUI Brick Pro. **Code:** `os/package/libretro-flycast/0001-pocketos-speed-and-frontend.patch` (Flycast v2.7), and in `frontend/src/domains/games/`: `retroarch_audio.c`, `retroarch_input.c`, `retroarch_opt.c`. **Tool:** `scripts/bench-game.sh`.

The goal is 60 pictures a second at full speed in a heavy 3D fighting game. A picture has 16.7 ms. It is reached in the heaviest scene known so far, except for short moments: section 5.

## 1. Result

Core `15288683` is Flycast 2.7 without the speed work, `28062f8d` is the first tuned one (`j15`; the second round is in 1.1). Both with UI `28a9c17c`, 640 x 480, look `sharp`, stock governor, no frameskip.

| First fight, real UI | Before | After |
|---|---|---|
| Speed | 54 to 72 % | 86 to 102 % in most seconds, about 94 % on average |
| Pictures/s | 32 to 43 | 51 to 61 |
| Core time per picture | 23 to 30 ms | 15.6 to 18.3 ms (last 8 s) |
| Menus, character select | 60 | 60 |

Three runs before, one after. The runs press the same buttons but do not show exactly the same pictures. The "after" run went from 47 to 66 °C.

**Same pictures each time.** For the steps below a state in the fight was loaded and the time of the same pictures was taken. "Emulation" is the CPU time of the thread that runs the console's processor.

| Step (name of the test build) | Per picture | Emulation |
|---|---|---|
| Before | 24.1 ms (pictures 300 to 900) | 24.0 ms |
| Sections 2.1 to 2.4, sound still on the emulation thread for this game (`j11`) | 20.9 to 21.3 ms (300 to 1050) | 19.8 ms |
| + sound really on its own thread (`j12`) | 20.6 ms | 18.0 ms |
| + depth by the GPU (`j14`) | **18.1 to 18.3 ms** | 17.2 ms |

Runs of the same build differ by up to about 0.5 ms, so smaller gains are not proven one by one.

### 1.1 Second round (2026-12-26): a stage with water

A fight on a stage with water, from a save state, ran at about 75 % with the core above. There the drawing thread was the limit (99 % of a CPU), not the console's processor. Same state, START pressed at the same picture, 640 x 480:

| Build | Pictures/s, live fight | Per picture (300 to 1050) | Emulation |
|---|---|---|---|
| Before (`j15`) | about 45 | 21 to 23 ms | not the limit |
| + fewer draws for see-through surfaces (`j18`, 2.3) | 54 | 18.5 ms | 17.9 ms |
| + small vertices (`j19`, 2.3) | 57.6 | 17.35 ms | 16.7 ms |
| + empty surfaces dropped, idle check on every 4th time slice (`j20`) | 57.7 | 17.33 ms | 16.7 ms |
| + compact translated code (`j21`, 2.1) | **59.3** | **16.8 ms** (16.7 is the display) | 15.9 ms |

`j21` for 64 s at 73 to 78 °C: 59.6 pictures/s on average, lowest second 55.3, no gap in the sound during the fight. The paused picture differs from `j15` in 47 of 786 432 pixels, by at most 13 of 255. Repeated runs of one build were within 0.2 ms.

## 2. What made the difference

### 2.1 The SH4 translator (`core/rec-ARM64/rec_arm64.cpp`)

The first profile showed about 96 % of the emulation thread in translated code and its block lookup.

- Blocks jump straight to each other with one instruction. The check for the end of a time slice is one instruction, its slow part is out of the way.
- The cycle counter stays in a register.
- Memory is read and written directly with the registers in use. An access that turns out not to be memory faults once and is then moved to a slow path.
- A return goes straight to the calling block, not through the lookup table, so the CPU predicts it.
- `FIPR` and `FTRV` (vector and matrix maths) are inlined, with the same double precision as the C code.
- The game's own cache prefetches are kept as real ones.
- **Translated code is compact** (`j21`). The hot code of a fight is about 130 KB, the instruction cache 32 KB. 64 unused bytes added to each block cost 1.0 ms per picture, so every byte counts. The exits for blocks that are not linked are gone (the stub finds the address itself), the end of a time slice takes 2 instructions in front of a block instead of 6, and store queue writes moved behind the block. **Keep this in mind for any change to the translator.**

### 2.2 Waiting loops are skipped (`core/hw/sh4/dyna/idle_loop.cpp`)

Games wait for the next picture by reading one variable over and over. Such a loop is recognised by simulating one round on a copy of the registers. If nothing can change before the next event, the result of all rounds is computed at once and the time is added to the clock. The outcome is the same as running the loop. It is not tied to a game.

### 2.3 Drawing (`core/hw/pvr/`, `core/rend/gles/`)

- **The drawing list is parsed on its own thread** (`Flycast-TA`), as soon as it is complete.
- **The console goes on while a picture is drawn**: it waits only until the textures of that picture were read.
- **A vertex has 28 bytes, not 56** (`SMALL_VERTEX` in `ta_ctx.h`), from the parser to the GPU. The rest is for Naomi 2 arcade boards and an effect this renderer does not have. A picture has about 30 000 vertices, more than the caches hold, so the copies slowed every thread. Price: Naomi 2 games are refused.
- **Fewer draws for see-through surfaces** (`DrawGrouper` in `ta_util.cpp`). Flycast sorts these triangles by depth and starts a new draw each time the material changes: over 500 draws in the water stage, most of them a few triangles. A triangle now joins an earlier draw with its material if nothing drawn in between can touch the same pixels (a grid of 10 x 10 pixel cells). Order only matters where triangles overlap, and there it is kept. 683 → 328 draws, 45 → 54 pictures/s.
- Surfaces that were merged into another one are dropped from the list (3256 → about 280), which is walked three times per picture.
- **Depth by the GPU** (test build `j14`, the largest single step of the second half: 20.7 → 18.1 ms). Flycast computed the depth of every pixel in the shader, which stops this kind of GPU from sorting out hidden pixels first. Now the GPU interpolates it, in a float depth buffer with a 0 to 1 range (`GL_EXT_clip_control`), and the depth is thrown away after the picture (`glInvalidateFramebuffer`). Without that extension the old way is used. What gave it away: with the emulation thread already at 18 ms a picture still took 20.7 ms, and a test at half resolution took 17.5 ms.

### 2.4 Sound (`core/hw/aica/`)

- Only channels that play are visited, and the sound CPU reads its memory without a call.
- **Sound CPU and generator have their own thread** (`Flycast-aica`). They may be behind only while the console does not look at them: `aica::sync()` brings them up to date before each access. They stay on the emulation thread when the console waits for a sound interrupt that must be on time. An interrupt that the sound program raises itself may be up to 0.7 ms late.
- Checked: 11.8 s of the fight's sound were identical with and without the last step (`j12`).

### 2.5 The build

Only the libretro functions are exported, so calls inside the core are direct (about 2 % of the emulation thread, from the profile).

## 3. Fixes that are not about speed

| Problem | Fix |
|---|---|
| No controller and no memory card: Flycast starts with nothing plugged in, and our host never said what is | `ra_in_plug()` in `retroarch_input.c` |
| Games that draw less than 60 pictures/s ran at up to twice the speed: `retro_run` lasts until the next picture, not one frame | `ra_aud_ahead()` in `retroarch_audio.c` holds the next turn back while the sound is ahead of the clock |
| Sound stuttered below full speed: a game at 92 % makes 92 % of the sound, so the queue ran dry 1 to 3 times a second (7 to 9 times at 71 %) | `retroarch_stretch.c`: when the queue gets short, 7 to 20 ms of sound are repeated with a cross-fade, at the same pitch. In the fight: no gap in 14 s at 88 to 98 %. At full speed the sound passes unchanged. Only for cores that draw with the GPU (Flycast, PPSSPP). Test: `scripts/test-stretch.sh` (55 to 100 % speed). Loading stops of 100 ms and more still leave a gap |
| Saving a state could fail: the core runs on between "how big" and "save", and the state grew | 2 MB in reserve |
| The core crashed without a log function, and it switched the UI's `SIGPIPE` handler off | both in the patch |

## 4. Tried, not kept

- **The same grouping for solid surfaces:** they overlap too much (280 → 257 draws), and the check costs more than it saves.
- **Writing vertices straight into mapped buffers** (2027-01-01): slower than `glBufferSubData` here (52 against 56 pictures/s). Careful: in this build libretro's `glUnmapBuffer` is a stub that returns false (`glsm.c`), so the buffer stays mapped, **nothing is drawn and the speed looks perfect**.
- **Saved shader programs** (`glProgramBinary`): the driver refuses its own files.
- **Half resolution:** only a test to find the limit. The picture stays 640 x 480.
- **Frameskip** (`reicast_auto_skip_frame`): not used. It is in the core options for those who want it.

No OS setting was changed for the Dreamcast.

## 5. What is left

- Single seconds still fall to 91 to 97 %, and the first two seconds after a state is loaded to about 85 %: the code is translated then.
- One of four runs on 2026-12-26 had the fight at 68 to 73 % (core 23 ms) with the same core. Not explained: another scene or a slow start. The next run, with the clock logged, was at 87 to 97 %.
- Loading shows short stops (100 ms and more). That is Flycast's time limit while the game draws nothing.
- A program that switches the memory unit on and off all the time stands still: each switch throws away all translated code. Seen with one unfinished homebrew game.

**Not tested**
- Quitting a game and starting another one without leaving the UI. Saving in a fight and going on from that state works (`j21`).
- Other commercial games, CD music, games with their own frame rate such as 50 Hz.
- The image package with this patch: it applies cleanly and gives the same sources, but it was not rebuilt with it. The package built before.

## 5b. Windows CE games (2027-01-01)

These games switch the console's memory unit (MMU) on, and every address is translated. All of section 2.1 was off for them. Patch `0004`, measured with a Windows CE shooter that draws 30 pictures/s by design, same save state:

| Build | Speed | Emulation thread |
|---|---|---|
| Before | 48 % | 100 % busy, 47 % of it looking for the next block |
| + linked blocks and a jump table | 84 to 99 % | 100 % |
| + a jump table per address space, CD music on the sound thread | 100 % | about 90 % |
| + short memory accesses | 100 % | 66 %, including the game's own waiting loop |

Played by a script, three stages, 110 to 150 s each: 99.4 to 99.8 % on average. Single seconds at 94 to 96 % stand next to ones above 100 % (timing). Loading a stage: one second at about 83 %; the logos at the start 58 to 89 %. A heavy fighting game without the MMU runs as before.

- **Linked blocks** (`RelinkMmuBlock()`): a block may go straight to another one in the same 4 KB page, or within unmapped kernel memory: both are always mapped the same way. It enters behind the check of the address (`MMU_LINK_ENTRY`). Temporary blocks (code that changes all the time) are never linked.
- **Other jumps** use a table of 4096 entries by virtual address. Windows CE changes the address space about 900 times a second, so there is one table for each of 4 address spaces (`mmuJumpSwitch()`); everything is forgotten when the mapping changes.
- **Memory accesses** take 5 instructions, not about 15: the table gives what to add to the virtual address to reach the memory. Unknown pages and hardware registers are handled behind the block.
- **Registers are saved only before an exception really happens** (`LazyMemFlush` in `ssa_regalloc.h`), not before each access.
- **CD music**: the emulation thread only reads the sector when it is due, the sound thread mixes it (`cddaSampleDue()`). This helps every game with CD music.

## 5c. Steadier heavy fights (2027-01-01)

Patch `0005`. Counters of the processor showed about half of its time spent waiting for memory, mostly for the next instructions. Real play from two save states, 40 s each, picture checked; speed in % (100 = 60 pictures/s), the second the state loads left out:

| | Pictures/s before | now | Lowest second before | now | Seconds under 58.5 before | now | Gaps in the sound before | now |
|---|---|---|---|---|---|---|---|---|
| State 1, code known | 59.3 | 59.9 | 47.0 | 58.8 | 4 of 37 | 0 of 32 | 1 | 0 |
| State 1, first time ever | 59.3 | 59.2 | 47.0 | 47.7 | 4 of 37 | 4 of 32 | 1 | 1 |
| State 2, code known | 58.9 | 59.5 | 49.4 | 56.8 | 7 of 37 | 4 of 32 | 1 | 0 |

One run each. While a state loads (the second left out) the sound breaks 2 to 4 times, before and now. Most seconds are at 97 to 102. The very first time a fight is played it still dips once (78), until its code is known. It is **not** a locked 60: single seconds drop one to four pictures. The emulation thread is still the limit.

- **Memory window**: the console's address space is mapped as it is into 4 GB, so an access needs no masking (`addrspace.cpp`, `WINDOW_AREAS`). Only three of the eight areas are mapped. An access to another one must reach `rewrite()`; until patch `0006` the fault handler took it for main memory and the game stood still for ever, with the emulation thread at 100 % in the kernel (1.0.5: a game stuck on the Sega logo). That pattern in `/proc/<pid>/task/*/stat` means a fault loop.
- **Traces** (`rdv_Profile` in `driver.cpp`): blocks that often follow each other are compiled again as one unit that keeps its values in registers. This is the "superblocks" idea that was dropped before; it pays off when only the hot paths get it.
- **Known code**: what a game needed is kept in `bios/dc/<game id>.blocks` (code) and `.programs` (shaders) and compiled while a state is loaded, up to 0.6 s. It removes the standstill when a fight begins, from the second start of a game on. The files hold addresses and checksums, no game data; deleting them is safe. Not for Windows CE games.
- The console's memory is the same as with the old code at twelve checkpoints in both states.

## 6. How to measure

```sh
scripts/bench-game.sh <ip> flycast_libretro.so <game on the handheld> 50
```

- Look at the screen before you trust a number: a message screen or the pause after loading a state runs at 60 without effort. A black screen does too: **save a picture with every run and check that it is not black.**
- Compare the same scene, start below 60 °C, and look at **speed** as well as pictures/s. Many games draw 30 or fewer on a real console.
- Core time that stays high while the emulation thread has room means the GPU or a wait is the limit.

## Fast forward (2027-01-01)

Flycast patch `0003`: pictures that are never shown are not drawn, and the game no longer waits for the ones that are. A heavy game at 4x: 100 % before, 157 % now. The limit is the emulated CPU (its thread is at 100 % at 2.0 GHz), not drawing. How it works and the PSP: `docs/psp-performance.md`. Pictures a game draws for its own use (render to texture) are still all drawn.
