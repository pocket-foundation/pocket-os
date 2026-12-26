# Settings → look: lights

Live doc. Code: `frontend/src/domains/settings/settings_lights.c` (picker, applying the rows),
`frontend/src/core/leds.c` (templates, state edges), helper
`os/board/tui-brick-pro/rootfs-overlay/usr/libexec/pocketos/pocket-led`, boot
`etc/init.d/S11pocket-led`. Hardware notes: `docs/brick-pro-hardware.md` (RGB LEDs).

## Where it sits

Settings → `look`, under the heading `lights` (2026-12-24; the category was called
`customization`). The other rows of `look`: `docs/ux/03-system-flows-and-states.md` §1.2.

| Row | Values | Prefs key (`settings.conf`) | Default |
| :-- | :-- | :-- | :-- |
| light colours | template picker (A opens) | `led_template` | 0 `standard` |
| light brightness | low · medium · high (max_scale 8 / 20 / 40 of 60) | `led_bright` | low |
| lights when the screen is off | off · dim (a third, min 2) · stay on | `led_screenoff` | off |
| low battery light | no change · red · amber · dim my colours · turn lights off | `led_lowbatt` (2, the old "red steady", shows as red) | red |

**Always steady (2026-12-07).** The "light effect" row is hidden and every light is
steady, the low-battery red too. Breathe was tried as a 25 fps loop over all LEDs:
it stays in step, but the LEDs have too few brightness levels when dim, so every fade
(the driver's own breath too) visibly steps. `led_effect` stays in `settings.conf`
but is ignored; `pocket-led` still honours `effect=2` (25 fps loop, 25 % floor) if a
future build writes it.

No per-LED colour picking. Templates (logical RRGGBB; left stick, right stick, F1 key,
F2 key, back light). The L shoulder takes the F1 colour and the R shoulder the F2 colour.
Every LED is written through the driver's raw 23-LED frame (`frame_hex`):

| Template | Colours |
| :-- | :-- |
| standard | frost / onyx / smoke below, following the UI theme |
| frost | A8D8FF A8D8FF D6E6FF D6E6FF 7CC0FF |
| onyx | FFB04A FFB04A FF9440 FF9440 FFC878 |
| smoke | B7A6E6 B7A6E6 9C90C8 9C90C8 CDBFF0 |
| ocean | 1E9BFF 1EC8C0 2A6CFF 2A6CFF 4FE0D2 |
| sunset | FF6A3D FF3D7A FFA040 FFA040 FF5050 |
| forest | 3CC85A 3CC85A 8FD14F 8FD14F 2E9E6A |
| sakura | FF8FB8 FF8FB8 FFB8D2 FFB8D2 FF6FA0 |
| retro | 3C6EFF FF3C3C 3CC850 FFD23C A08CFF |
| neon | FF2BD6 2BF5FF 9D4BFF 9D4BFF 7CFF2B |
| candle | B85A14 B85A14 9A4A10 9A4A10 C8701E |
| nextui | FF00FF on every LED: NextUI's stock Brick Pro colour (static 440044 at max_scale 100, `LedControl.pak/ledsettings_brickpro.txt`), stored at full strength because PocketOS scales by light brightness (440044 at max_scale 8 did not read as purple); added 2026-12-13 |
| off | all dark |

Saved choices are template indices (`prefs led_template`), so a new template is appended after `off` (index 12) and `ORDER[]` in `core/leds.c` sets the picker order, with `off` shown last.

Brightness is one global `max_scale`, so "off" lives only in the template list
(not also in brightness or effect).

## Picker

Modal panel (routed as `CTRL_LIGHTS` through `settings_ctrl.c`): two columns of seven,
each row = name, mood line (or `in use` in accent ink) and a swatch: a dark display
window with the left stick ring, the F1/F2 keys and the back-light bar in the template's
colours (content, not chrome). D-pad moves and previews the template on the real
LEDs; A keeps it (toast `lights changed`), B puts the saved one back.

## Runtime (low power)

- Steady is one frame write; nothing loops or polls. (The dormant breathe loop: one
  detached `pocket-led` process, 25 frames a second, ~1 % of one core, only with the
  screen on. The driver's own zone breath is never used: it does not reach the right
  stick or the shoulders and drifts against the frame.)
- The UI writes `.pocketos/leds.conf` (resolved colours, scale, effect, screen-off and
  low-battery modes) and runs `pocket-led state <on|off> <ok|low|critical>` only on
  edges: a setting change, screen on/off, battery state change, UI theme change with
  `standard`. The helper runs detached (~70 ms), is reaped from the frame loop, and
  a change while it runs is coalesced into one more run.
- Suspend: `pocket-led sleep` (dark, synchronous) before `mem`, `pocket-led wake` after.
- Boot: `S11pocket-led` (after `/mnt/SD1` is mounted) runs `pocket-led boot`, which
  also reads the battery from sysfs. No `leds.conf` = LEDs stay dark.
- Desktop / snapshots: no helper, only the setting is stored.

## Low battery

Same levels as the low-battery toasts (`core/sys_power.c`): low at ≤ 10 %, critical at
≤ 5 %, both only without a charger; back to normal on charge or at ≥ 12 % (+2 %
hysteresis; critical → low at ≥ 7 %). Uses the cached 5-second battery sample, no new
polling. Red and amber are steady. They show at
`max_scale` 10 even with the screen off and even when the template is `off` (they are
the warning's own setting; pick `no change` to disable). `dim my colours` caps the
scale at 4 and then follows "lights when the screen is off"; `turn lights off` is dark.
The AXP2202 on this kernel exposes no `work_led` / `lowpwr_led` attributes, so there
is no PMIC charge LED to fight.

## Known gaps

- Frame layout confirmed on a Brick Pro (2026-12-07, readback + by eye): back bar 0–7,
  F2 8, F1 9, left stick 10–13, right stick 14–17 (sticks GRB), L shoulder 18–19,
  R shoulder 20–21 (RGB); index 22 unused. The `FRAME_*` lists at the top of
  `pocket-led` are the only thing to change.
- A settings reset or backup restore changes `settings.conf` without rewriting
  `leds.conf`; the LEDs follow on the next settings change or theme change.
