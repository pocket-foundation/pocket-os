# Boot Animation — Motion Spec

**Status:** Live spec, implemented: `daemons/pocket-boot` (intro, loop, exit part 1; started by `S02pocket-boot`) and `frontend/src/shell/boot_handover.c` (exit part 2, the mark flight). Desktop check: `daemons/pocket-boot/pocket-boot --plate os/board/tui-brick-pro/bootlogo.bmp --dump-frames DIR --ready 3500 --at 0,1000,2250,3700` writes PNG frames; `--offscreen --ready MS` runs the real-time loop in RAM and prints its CPU use. Watch it: `docs/pocketos-boot-animation-mock.html` (still the earlier key-tile mark; open in a browser; replay, speed 0.25x–1x, "ui ready" exit, dirty-rect overlay, home-theme picker).
**Target:** TrimUI Brick Pro, 1024×768 `/dev/fb0`, Cortex-A53, no GPU. Not a video: every frame is a handful of flat rounded rects redrawn in small regions.

**Idea — "steady badge".** The U-Boot splash shows the brand mark (the pocket badge art, `frontend/assets/logo/`, see `00-foundations-and-shell.md` §3.2 item 6) fully lit, and it stays fully lit with the coral "OS" (user feedback 2026-12-12: the old "lamp test", dimming the badge to 0.35 and greying "OS", made the full-colour badge look muddy). Only the sub-line fades out. While the system finishes booting, the logo quietly "plays" a 4-step pattern. When the UI is ready, the mark flies to its place in the Home top bar.

Rules that keep it cheap and premium:

- The mark and the wordmark never move before the exit. Only the sub-line and a 4-step row change. (Until 2026-12 the mark was a vector key tile whose two keys pressed and glowed; the raster badge then dimmed and relit, which was dropped on 2026-12-12.)
- **Slow change is colour, fast change is geometry.** Anything longer than 400 ms is a colour lerp; position/scale changes are all under 400 ms (sub-pixel crawl looks cheap on a 324 PPI panel).
- Everything sits on the flat canvas, so "opacity" is a per-channel colour lerp towards `bg`. Real alpha blending is used only for text and for the one Home cross-fade.

## 1. Theme and first frame

The boot sequence is **always Onyx**, whatever theme the user has chosen (the U-Boot splash cannot know the user's theme). The hand-over cross-fades to Home in the user's theme (§5).

**Frame 0 = the static U-Boot splash `bootlogo.bmp`**, built by `scripts/make-bootlogo.py` from the dark brand PNGs (box-filtered exactly like `core/logo.c`, so the UI's hand-over frame matches the plate). The script prints the geometry below; `daemons/pocket-boot/scene.c` (`REG`, `OS_X`) and `frontend/src/shell/boot_handover.c` (`PLATE_Y`, `PLATE_H`) must match it.

| Element | Colour | Geometry (px, 1024×768) |
| :--- | :--- | :--- |
| Canvas | Onyx `bg` `#18181A` | full screen |
| Mark (`logo-mark-dark.png`) | brand art | x 424, y 262, 176 × 172 (`MARK`) |
| Wordmark (`logo-wordmark-dark.png`) "Pocket" | `#D2D2CE` (Onyx `text`) | x 336, y 489, 352 × 62 (`WM`) |
| Wordmark "OS" | brand coral `#FD624B` | from x 583 (`OS_X`) |
| Sub-line "trimui brick pro" | `muted` `#9A9A97` | Inter Medium 22 px, centred, baseline y ≈ 592 |

No pure white anywhere: the dark mark's sticker rim and "Pocket" use the Onyx `text` ink.

### Seamless start: the rest plate

The animation program must not re-rasterise anything that is at rest, or sub-pixel differences between its rasteriser and the BMP would show as a 1-frame twitch.

1. On start, load the same `bootlogo.bmp` into RAM (the **rest plate**). Do not clear the framebuffer; frame 0 is whatever U-Boot left, which is the plate.
2. A region is redrawn only when a value inside it differs from the rest value. When every value in a region is back at rest, blit that region from the plate.
3. Text needs no font engine: derive an 8-bit coverage mask from the plate once (`a = (px.r - bg.r) / (ink.r - bg.r)` over the text rect) and recolour with `lerp(bg, colour, a * opacity)`. This gives the "OS" colour change and both text fades.
4. Shapes use a float rounded-box coverage rasteriser (signed distance, 1 px AA ramp) so geometry matches the 4× supersampled BMP and fast scale changes are smooth. `core/draw.h` `draw_rrect` (integer) is acceptable as a fallback; the mock's "integer px" toggle previews it.

## 2. Easing functions

| Name | Definition | Used for |
| :--- | :--- | :--- |
| `STD` | `cubic-bezier(0.4, 0, 0.2, 1)` | fades, colour changes |
| `OUT` | `cubic-bezier(0, 0, 0.2, 1)` | glow and step decays, Home fade |
| `FLY` | `cubic-bezier(0.5, 0, 0.1, 1)` | mark flight x and size |
| `FLY_Y` | `cubic-bezier(0.3, 0, 0.1, 1)` | mark flight y (leads x, slight arc) |
| `LIN` | linear | attacks under 100 ms |
| `spring(t; k, c)` | mass 1, zero start velocity, t in seconds: `w0 = sqrt(k)`, `z = c / (2 w0)`, `wd = w0 sqrt(1 - z²)`, `x(t) = 1 - e^(-z w0 t) (cos(wd t) + (z w0 / wd) sin(wd t))` | key release, step pop-in |

Two reusable envelopes (tau = ms since trigger, 0 before it):

- `dip(tau; depth, down, k, c)`: scale `1 → 1-depth` over `down` ms with `IN`, then `1-depth + depth * spring(tau-down; k, c)`.
- `env(tau; attack, decay)`: `tau/attack` (linear) up to 1, then `1 - OUT((tau-attack)/decay)`.

Bezier evaluation in C: 8 Newton steps on x, or a 64-entry lookup table per curve built at start.

## 3. Intro timeline (0–2800 ms)

`t = 0` is the first animated frame and the start of `boot.wav`. The mark's brightness `m` is a lerp from `bg` to the plate pixels (`m = 1` is the plate itself).

| t (ms) | Element | Property | From → to | Easing |
| :--- | :--- | :--- | :--- | :--- |
| 0–200 | everything | — | hold, identical to `bootlogo.bmp` | — |
| 200–520 | sub-line | opacity | 1 → 0 | `STD` |
| 200–520 | mark | — | stays 1 (no dimming since 2026-12-12) | — |
| 200–520 | "OS" | colour | coral → `text` | `STD` |
| 1450–1690 | "OS" | colour | `text` → coral | `STD` |
| **2200**–2260 | mark | brightness m | 0.35 → 1 | `LIN` |
| 2320 + 70·i (i = 0..3), 200 ms | step i | colour | `bg` → `track` | `STD` |
| 2320 + 70·i, ~300 ms | step i | scale | 0.4 → 1 | `0.4 + 0.6 · spring(k 500, c 26)` |
| 2800 | — | — | loop begins | — |

Step row: four 16×16 keys, r 5, gap 10, at x = 465, 491, 517, 543, y = 578 (centred on the old sub-line). Each scales about its own centre.

## 4. Loop (holds for any duration)

Loop time `lt = t - 2800`. One bar = 4 steps × 400 ms = 1600 ms, repeating until the exit. Every track is a pure function of `lt`, so a late or dropped frame never accumulates error.

| Trigger | Element | Property | Behaviour |
| :--- | :--- | :--- | :--- |
| step i at `lt = 400·i + 1600·n` | step i | colour | `lerp(track, text, level)`; level: 0 → 1 in 60 ms `LIN`, then 1 → 0 over 560 ms `OUT` (a short trail) |

The mark stays at rest (plate pixels) through the loop.

Loader colour: the default active colour is `text` (ink). The mock also offers "four accents" (`accent`, `esc`, `play`, `danger` for steps 1–4); see open decisions.

The step row is always mid-decay, so `STEPS` (1 960 px) is redrawn every frame; nothing else is.

## 5. Exit and hand-over

Two stages, so the splash program and `pocketos-ui` never draw at the same time.

**Request.** When the UI is ready it signals the splash (`SIGUSR1`). The exit starts at the next step boundary, never before `t = 2800`: `xs = 2800 + ceil((max(t, 2800) - 2800) / 400) · 400`. Wait is at most 400 ms. No loop trigger fires at or after `xs`; envelopes already running finish normally. Below, `e = t - xs`.

**X1 — splash program, 360 ms ("ready chord").**

| e (ms) | Element | Property | From → to | Easing |
| :--- | :--- | :--- | :--- | :--- |
| 0–70 | all 4 steps | colour | current → `text` | `LIN` |
| 60–320 | wordmark | opacity | 1 → 0 | `STD` |
| 140–340 | all 4 steps | colour, scale | → `bg`, 1 → 0.6 | `STD` |
| 360 | — | — | end frame **E1**: `bg` canvas + the mark at rest (plate pixels). Splash exits. | — |

**X2 — `pocketos-ui`, 520 ms.** `f = e - 360`. The UI has rendered Home once into a texture (user's theme, top-bar brand left out). Its first frame is E1 redrawn: Onyx `bg` plus the dark mark's 172 px cached texture at (424, 262), the same pixels as the plate.

| f (ms) | Element | Property | From → to | Easing |
| :--- | :--- | :--- | :--- | :--- |
| 0–480 | mark | x, size | 424 → 28, 172 → 44 tall (`shell_brand_geom()`) | `FLY` |
| 0–480 | mark | y | 262 → 13 | `FLY_Y` |
| 60–400 | Home texture | alpha over the `#18181A` canvas | 0 → 1 (call it h) | `OUT` |
| 60–400 | mark | variant | light themes: the light mark cross-fades in over the dark one with alpha h; dark themes keep the dark mark | follows h |
| 340–520 | top-bar wordmark art | opacity | 0 → 1 (`pocket_wordmark_draw`) | `STD` |
| 520 | — | — | normal Home rendering takes over at the same rect | — |

During the flight the mark is the 172 px texture stretched (`logo_draw_scaled()`, linear), so no per-frame rescale is cached.

The cross-fade works for Frost, Onyx and Smoke; with Onyx the canvas barely changes and only the content fades in.

**Fallbacks.** If X2 is not implemented yet, the UI may simply cross-fade from E1 over 300 ms `OUT`. If the splash is killed without a signal, the UI fades in from whatever is on screen. If the UI never signals, the loop runs indefinitely (an error screen after a timeout is out of scope here).

## 6. Dirty rects

Regions are fixed rectangles (x, y, w, h), padded for AA and overshoot. Per frame: recompute the state, compare each region's inputs with the previous frame, redraw only the regions that changed (fill `bg`, then draw back to front, or blit from the plate when at rest).

| Region | Rect | Pixels | Contains |
| :--- | :--- | :--- | :--- |
| `SUB` | 430, 572, 164, 28 | 4 592 | sub-line text |
| `OS` | 583, 489, 105, 62 | 6 510 | "OS" |
| `WM` | 336, 489, 352, 62 | 21 824 | whole wordmark (includes `OS`) |
| `MARK` | 424, 262, 176, 172 | 30 272 | the mark (plate pixels lerped towards `bg`) |
| `STEPS` | 463, 576, 98, 20 | 1 960 | step row |
| `FULL` | 0, 0, 1024, 768 | 786 432 | X2 only |


| Phase | Regions touched | Worst frame |
| :--- | :--- | :--- |
| 0–200 hold | none | 0 px |
| 200–520 lamps off | `SUB`, `OS`, `MARK` | 41 374 px (5.3 %) |
| 1450–1690 OS on | `OS` | 6 510 px (0.8 %) |
| 2200–2260 mark on | `MARK`, then `STEPS` from 2320 | 30 272 px (3.9 %) |
| loop | `STEPS` | 1 960 px (0.3 %) |
| X1 | `STEPS`, `WM` | 23 784 px (3.0 %) |
| X2 | `FULL` | 786 432 px, 16 frames at 30 fps |

The mock's "dirty rects" toggle draws these regions live and prints the per-frame pixel count.

## 7. Frame budget

- **Rate:** aim for 60 fps on vsync (`FBIO_WAITFORVSYNC`), accept 30. All motion is time-based, never frame-counted.
- **Cost before X2:** under 35 k pixels in the worst frame, under 8 k in the loop. A plain C span fill does this in well under 1 ms on an A53; the corner AA pixels are a few hundred blends. CPU stays free for the actual boot.
- **Idle:** the loop redraws about 2–7 k pixels per frame, so wait for vsync (or `poll` with a 16–33 ms timeout so the exit signal wakes it) and expect under 2 % of one core. The loop may run at 30 fps with no visible loss.
- **Memory:** the plate (1024×768×3 = 2.3 MB, or just the ~60 k pixels of the six regions), three coverage masks, no font engine, no SDL.
- **X2 is the only full-screen phase:** one 1024×768 alpha blit per frame for 340 ms (texture alpha-mod over a solid colour), then the mark's rounded rects. Budget 10–14 ms per frame with NEON; if the device misses it, shorten the fade to 240 ms before dropping to 20 fps.
- **Write straight to the visible buffer** inside the dirty rects; regions are small enough that tearing is not visible. If double-buffering is used, each region must be redrawn in both buffers.

## 8. Sound sync (`frontend/assets/sounds/boot.wav`)

Measured from the file (48 kHz stereo, 6.8 s including the tail, audible to ~4.5 s):

| Audio | Time | Visual |
| :--- | :--- | :--- |
| Low drone fades in from silence | 0–900 ms | hold, then lamps go dark (200–520): the screen gets quieter as the sound arrives |
| Pad enters (130 Hz, mid band rises) | ~900 ms | (hold) |
| Pad swells | ~1450 ms | "OS" turns coral again |
| **Glass note onset** (high band jumps ×3) | **2150–2250 ms** | **the mark relights at 2200** |
| Note and pad decay | 2300–4500 ms | steps arrive, loop runs |

- Start playback and the animation clock together; the animation time is `CLOCK_MONOTONIC - t0`.
- Audio output is late by the ALSA buffer (typically 40–100 ms). Add one tunable constant `BOOT_AV_OFFSET_MS` (start at 60) that delays the visual clock. Tune on the device until the mark's relight and the note onset coincide; the eye forgives the picture being up to ~40 ms late, not early.
- The loop's 400 ms steps are not tied to the audio (the pad has no pulse), so the loop can outlast the sound by any amount.
- If audio is unavailable or muted, the animation runs unchanged.

## 9. Implementation shape (proposal)

- A small C11 program `pocket-boot` (libc + `/dev/fb0` + ALSA or a spawned `aplay`), started from an early init script, well before `S99pocketos-ui`. The S99 script already unblanks the framebuffer; the unblank must move to the splash's script and must not clear the screen.
- State is one function `boot_state(t_ms, exit_ms) → struct` (the mock's `state(vt, xs)` is the reference implementation, about 50 lines).
- `pocketos-ui` signals `SIGUSR1` when its first Home frame is rendered off-screen, waits for the splash to exit (at most 400 + 360 ms), then plays X2. In snapshot mode (`dev_snapshot_active()`) and on desktop, X2 is skipped.
- Reduce-motion (if a setting is added later): keep the colour changes, drop the key scales and the mark flight (cross-fade only).

## 10. Decisions (implemented)

Loader = ink steps. Sub-line fades at 200 ms and never returns. Hand-over = the mark flight (X2); it costs the same full-screen blend as the cross-fade fallback plus a few rounded rects. Loop key taps were dropped with the raster brand mark (2026-12): the mark rests through the loop. Boot sound follows the UI-sounds level (`ui_sounds`, 0 = silent, 1 = 0.5 gain, 2 = full) and the saved master volume: pocketos-ui mirrors both to `/var/lib/pocketos/boot.conf` on the rootfs (the SD card is not mounted at S02); `S02pocket-boot` runs `S15pocket-audio` early (idempotent, marker `/run/pocketos/audio-init`), and pocket-boot holds the static first frame (<= 800 ms) until the codec is ready, so the clock and the sound start together. The sound plays in a forked child, so the tail keeps ringing after pocket-boot exits. Watchdog: `--timeout 90` s without SIGUSR1 runs the exit by itself.

## 10a. Open decisions (original list)

1. **Loader colour:** ink steps (default, calmer) or the four accents (more "keybed", but shows red, whose job is danger/volume).
2. **Sub-line:** it fades out at 200 ms and never returns. Alternative: keep it until the exit.
3. **Hand-over:** the mark flight (X2) needs ~16 full-screen blended frames in `pocketos-ui`. The plain cross-fade is the cheaper fallback.
4. **Loop key taps:** the two keys tap once per bar each. If that feels busy over a 15 s boot, keep only the step row.
5. **Boot sound on every boot:** always, or follow the UI-sounds setting / last volume (the splash would need to read prefs).
