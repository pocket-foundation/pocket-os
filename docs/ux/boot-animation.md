# Start screen: the name in a field of dots

**Status:** live (user decision 2027-01-01, for 1.0.5: "name in a field of dots + orange OS"). Mock: `docs/boot-dots-mock.html`, version B. Code: `daemons/pocket-boot` (everything until the screen is black; started by `S02pocket-boot`), `frontend/src/shell/boot_handover.c` (Home comes up). The badge on dark grey it replaces is in the git history and in `docs/pocketos-boot-animation-mock.html`.

**Idea.** The start speaks the language of Console UI: black, a field of small dots, "PocketOS" in the same grid in the dot letters of `core/dots_face.c`, "OS" in the orange of the look. Classic UI gets the same one: the card with the settings is not there yet when it starts.

## Timeline (ms; `anim.h`, `scene.c`)

| When | What |
| :--- | :--- |
| 0–200 | the first frame stands: the field dim, the name in dark dots. It is `bootlogo.bmp`, the picture U-Boot shows |
| 300 | a wave goes outwards from the middle, 0.75 px/ms |
| 340 + 265 per letter | the letters light up, each from its top, with a small overshoot |
| 2200 | the bell in `boot.wav`: the "S" is lit, a second wave starts |
| from 2600 | waiting: a softer wave every 1600 ms, for as long as it takes |
| ready, at 2600 or later | the field fades (350 ms), the name shrinks away from the left; black after 600 ms. Then the UI shows Home (340 ms) |

## The first picture

U-Boot shows `bootlogo.bmp` from the BOOT partition (p4) on every start, seconds before PocketOS runs. An update writes only its own slot, so without more people who update would see the old badge before the dots at every start (seen by the owner, 2027-01-01).

- **New card:** the dots from the first moment.
- **After an update:** `pocket-bootlogo` puts the picture of the running version there, once, in the background: after a trial start is confirmed, else 30 s after the start (`S99zpocket-bootok`). The owner's yes, 2027-01-01. It writes over the old one in place (same size, no other sector changes), only over a picture PocketOS has shipped, under the updater's lock; a note in the slot lets the next start finish it after a power cut. On the handheld: 1.4 s to write once, 0.3 s to compare at later starts. `scripts/test-bootlogo.sh`.
- The very first start after the update still has the old picture: `scene_init()` sees that the screen does not show its first frame and lets a fast first wave (1.5 px/ms) take it away. After going back to an older version the dots stay in front of its badge.

Change the look of the first frame → make `bootlogo.bmp` again with `scripts/make-bootlogo.py` (how: in the script), keep its size, and add its SHA-256 to `SHIPPED` in `pocket-bootlogo`.

## Cost

One cell is 14 × 14 px. A cell is written only when its dot changes by a visible step; the field has at most 17 kinds of dots at a time, each made once and copied. 30 pictures/s, 60 for the exit: the system is starting at the same time.

## Check without a handheld

`pocket-boot --dump-frames DIR --at 0,1000,3300 --ready 3400` writes PNG frames (Linux, e.g. the build container), `--old` starts on a foreign picture, `--offscreen --ready 6000` runs in real time in memory and prints what it cost.
