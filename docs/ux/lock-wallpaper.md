# Wallpapers

The picture behind the lock screen, and behind Home and the other screens in Console UI. 118 stock pictures in eleven collections, a photo the user crops to fit, or plain (dark, no picture). Never chosen = `hills`, on Home and the lock screen alike (user decision 2026-12-24). **The first start** puts `orbits` (`WALL_CONSOLE`, dotted) behind Console UI and keeps `hills` for Classic UI, unless a wallpaper was chosen before (`wall_first_look()`); changing the look later in Settings never changes the wallpaper (user decision 2027-01-01, `scripts/test-setup.sh`). Modern UI shows it on the lock screen only.

Code: `core/wall_list.c` (names, collections, last used, surprise, daily change), `core/wallpaper.c` (files, grade, crop), `domains/settings/settings_wall.c` + `settings_wall_draw.c` (picker), `shell/lock_wall.c` (the lock's texture, the full-size view, the crop editor), `scripts/gen-wallpapers.py` + `scripts/wallpapers/*.py` (stock art).

## Where

| Path | What happens |
| --- | --- |
| settings › look › `wallpaper` | The picker. The row shows the picture's name or `new every day`. |
| Control Center › `wallpaper` | A small picture of the one in use. `A` surprise: another one at once, the panel stays open. `START` opens the picker. |
| files › a picture › `Y` file ops › `lock wallpaper` | The crop editor over Files, for a picture in any folder on the card. |
| photos › viewer › `Y` photo options › `lock wallpaper` | The crop editor over the viewer (on the card only: a network picture's key is dimmed with `copy it to the card to use it as the lock wallpaper`). |

## Picker

Never all 118 at once: one large picture with the live clock, and one row of at most 12 small ones. It opens on the picture in use.

| Tab | Pictures |
| --- | --- |
| yours | the last 5 stock pictures used (the one in use first), my photo, plain, add a photo |
| nature (12) | hills, waves, fjord, pines, koi, dunes, tulips, reef, birch, jungle, river, mesa |
| sky (10) | aurora, balloons, clouds, comet, crescent, eclipse, rainbow, saturn, storm, sunset |
| shapes (11) | rings, arches, balance, bends, bloom, cubes, drift, facets, overlap, quarters, ribbon |
| patterns (12) | dots, stripes, contours, hive, knit, meander, plaid, quilt, reeds, scales, terrazzo, weave |
| little things (11) | keycaps, bicycle, books, cassette, catnap, fishbowl, lamp, paperboat, socks, teacup, umbrella |
| **For Console UI, in dots:** dials (10) | tuner, gauge, dimmer, bezel, level, mercury, metronome, hourglass, cradle, punchtape |
| space (10) | moon, orbits, atlas, galaxy, satellite, starwhale, phases, startrails, corona, gravity |
| signals (10) | swell, spectrum, ripple, sonar, tremor, vinyl, faders, meters, tincan, scope |
| places (10) | peaks, skyline, lighthouse, nightdrive, bridge, firstsnow, volcano, turbines, fireflies, tide |
| dot life (10) | wire, sheep, cactus, octopus, dandelion, ants, dominoes, ladybird, peas, cobweb |
| games (12) | gamepad, arcade, handheld, cartridges, joystick, lives, platforms, racer, starship, bricks, dungeon, dice |

| Key | Action |
| --- | --- |
| Left / Right | Previous / next picture; stops at the ends |
| `L1` / `R1`, Up / Down | Previous / next collection; each remembers its place |
| `A` | Look at it full size. On `add a photo`: Photos opens as a picker, then the crop editor |
| `X` | Surprise me: a random picture full size, never one of the last 5 |
| `Y` | Options: `new one every day` (off, from all, from this collection), add / choose another photo, plain; in `Yours` also remove (below) |
| `B` | Back |

Console UI shows the five dotted collections right after yours, Classic UI last (`wall_tab_at()`; the saved number of a collection stays the same). The row of names moves with the chosen one.

The focused small picture grows and gets a bar under it; the one in use has a check disc.

## Full size

The real lock screen look: clock, date, status line. A pill names the picture (`fjord · nature 3 of 12`).

| Key | Action |
| --- | --- |
| Left / Right | Previous / next in the collection |
| `X` | Another random one |
| `A` | Use it: toast `wallpaper set`, back to the picker |
| `B` | Back to the picker, on the picture that was showing |

## New one every day

No background work: the day is compared with the saved one when something happens anyway (screen on, arriving on Home), never during a game and never while the clock is not set. On a new day the next picture of the set is chosen and saved. Every picture of the set comes once before any repeats; `from all` walks in steps of 19, so it jumps between collections.

- Turning it on keeps today's picture; the first change is tomorrow.
- Choosing a picture by hand turns it off (toast `wallpaper set · daily change is off`). A surprise from the Control Center only replaces today's picture.

## Crop editor (a photo)

Full screen, over any screen. It shows exactly what the lock screen will show: the picture at the chosen crop, graded, under the real status line, clock and date. The screen is the 4:3 frame, so there is no separate crop box.

| Key | Action |
| --- | --- |
| D-pad | Move the picture (48 px a press, key repeat) |
| `R2` / `L2` | Zoom in / out (× 1.2 a press; the zoom keys of every viewer, user decision D2 2026-12-13) |
| `A` | Set: writes the 1024 × 768 result, toast `wallpaper set` |
| `B` | Cancel, nothing changes |

- Opens filled (the short side fits, centred). Zoom stops at 2 screen pixels per kept pixel; a hint is only shown for what the picture allows.
- Portrait pictures fill the width; Up / Down choose the part.
- `opening picture…` shows while the picture decodes (once; up to a few seconds for a 12 MP photo).

## Removing from Yours (2026-12-26)

`Y` on a picture in `Yours`. **My photo:** `Remove my photo`, `A` twice; only the cropped copy goes, the photo stays in Photos; when it was in use, hills is back. **A stock picture used before:** `Remove from Yours`, one press, it stays in its collection. The one in use, plain and add a photo have no such row. `wall_remove()`, `scripts/test-wallpaper.sh`.

## Legibility

- Stock art is drawn dark (the generator fails above luma 92 at the 90th percentile) and is shown as drawn.
- A photo is graded once when it is read (`wall_grade`): one gain so the 90th percentile of the luma under the status line, clock and hint is at most 88 (text `#D2D2CE` keeps about 4.5:1), then a soft dark ramp over the top 110 px (to 62 %) and the last 168 px (to 50 %). A dark photo is not dimmed.
- On a wallpaper the date, status line and hint take the full text ink instead of muted. The music card keeps its own surface; the empty passcode dots take the muted ink so they show on a picture.
- The key hints at the foot of the lock screen sit on a dark see-through pill, so the word never lands on a bright shape.

## States

| State | Behaviour |
| --- | --- |
| A stock file is missing | Grey tile with an info icon; `A` toasts `this wallpaper is missing`; surprise, daily and Left / Right in full size skip it. |
| The chosen picture's file is gone | `hills` shows until it returns; the choice is kept. |
| A small picture is not read yet | Flat tile in its place, filled in the next frames. |
| No photos | The Photos picker shows `no photos to choose from` and how to add some; `B` goes back. |
| Unreadable photo | Toast `can't open this picture`; the editor closes. |
| Too large (JPEG > 24 MP, others > 12 MP) | Toast `this picture is too large` (refused before decoding, as in Photos). |
| Too small (under 256 × 192) | Toast `this picture is too small for a wallpaper`. |
| Card full / read-only | Toast `could not save the wallpaper`; the old choice stays. The editor stays open. |
| Locking while the editor is open | The editor closes without saving. |

## Storage, memory, power

- Stock: 236 PNGs (118 pictures and 118 thumbnails), 1.5 MB in `/usr/share/pocketos/wallpapers`.
- The user's picture: `<card>/.pocketos/lock-wallpaper.bmp`, 1024 × 768, 24-bit, 2.3 MB. The original is never changed.
- `settings.conf`: `lock_wall` (0 never chosen, 1–99 and 102–120 stock (never 100 and 101), 100 the user's picture, 101 plain), `wall_daily` (0 off, 1 from all, 2–7 from one collection), `wall_day` (day of the last change, `20261224`), `wall_used1`–`wall_used5`. A number never changes its picture: new ones are appended.
- Lock screen: one 1024 × 768 texture (3 MB), read when the lock screen first draws and freed on unlock.
- Picker: only the small pictures on screen are read, one per frame (at most 11, about 1.4 MB), and one large one (3 MB) once the focus has rested 150 ms; until then the small one stands in. No redraw at rest; all freed on leaving.
- Editor: the decoded photo (at most 2048 × 1536, 12.6 MB) plus the view (3 MB + 3 MB texture) while it is open.

## Drawing a new one

Flat shapes, no gradients, no logos, no real consoles or known characters; the clock and status line sit on the calm part; luma p90 at most 92 (the scripts fail above it). Put the function in the script of its collection, run it, append the name to `NAMES` in `core/wall_list.c` and its number to a collection there, and raise `WALL_STOCK_N` (and the limits of `lock_wall` and `wall_used*` in `core/prefs.c`).
