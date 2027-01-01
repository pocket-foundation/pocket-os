#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Test of "Check the controls": pocket-inputd tells the page everything and nobody else anything, and works again when the
# page is gone (made-up pins, Linux: on macOS in the build container); what the page finds out and says; and the page in the
# real UI, from scripted lines: opens, rests, leaves, goes to calibrating and back. POCKETOS_UI_BIN: a build of your own.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "${1:-}" = inputd ]; then
    D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
    mkdir "$D/conf" "$D/run"
    cp -r daemons/pocket-inputd "$D/src"; rm -f "$D"/src/*.o "$D"/src/pocket-inputd
    make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h" 2>/dev/null
    R=$PWD; cd "$D/src"
    cc -std=c11 -Wall -Wextra -Wno-unused-function -I. -I"$D/obj/device" -o "$D/t" "$R/scripts/testdata/controls-inputd.c" \
        i2c_stick.c port_watchdog.c jack.c gpio_irq.c input_conf.c hotkey.c debounce.c run_watch.c side_switch.c port_levels.c port_osd.c port_rest.c port_side.c port_sys.c rumble.c pad_test.c boards/tui-brick-pro.c -lm
    POCKET_RUN_DIR="$D/run" POCKETOS_CONF_DIR="$D/conf" "$D/t" "$D/run" 2> "$D/err" || { cat "$D/err"; exit 1; }
    exit 0
fi
D=$(mktemp -d); trap '[ -z "${KEEP_SHOTS:-}" ] || cp "$D"/*.png "$KEEP_SHOTS"/; rm -rf "$D"' EXIT
make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h"
cc -std=c11 -Wall -Wextra -Werror -Ifrontend/src -I"$D/obj/device" $(pkg-config --cflags sdl2) -o "$D/judge" scripts/testdata/controls-judge.c frontend/src/domains/settings/settings_check_judge.c -lm
"$D/judge"

GO="start"; [ "${POCKETOS_UI_LOOK:-}" != classic ] || GO="left,left,a"
OPEN="$GO,wait,down,right,a,wait,a,wait,wait,wait"   # Home, Settings, Buttons, Check the controls
shot() { POCKETOS_PADTEST="$D/$1.in" scripts/snapshot-ui.sh "$D/$1.png" "$OPEN$2" 1 > "$D/$1.log" 2>&1 || { cat "$D/$1.log"; exit 1; }; }
export SNAPSHOT_NO_BUILD=1 POCKETOS_UI_BIN="${POCKETOS_UI_BIN:-$D/ui}"
[ -x "$POCKETOS_UI_BIN" ] || make -s -j4 -C frontend TARGET="$POCKETOS_UI_BIN" OBJDIR="$D/obj"
printf 'w 0\n' > "$D/start.in"
printf 'w 0\nd a\n@ 50\n' > "$D/a.in"
printf 'w 1\n' > "$D/down.in"
printf 'w 0\nd b\n@ 1300\nu b\n' > "$D/leave.in"
printf 'w 0\ns 1800 2048 2048 2048\n@ 600\ns 1800 2048 2048 2048\n@ 600\nd x\n@ 1300\nu x\n' > "$D/cal.in"
printf 'w 0\nd b\n@ 1300\n' > "$D/letgo.in"
printf 'w 0\ns 1800 2048 2048 2048\n@ 600\ns 1800 2048 2048 2048\n@ 600\nd x\n@ 1300\n' > "$D/letcal.in"
: > "$D/none.in"
shot start "" & shot a "" & shot down "" & shot leave "" & shot cal "" & shot none ",b,wait" & shot letgo "" & shot letcal "" & wait
python3 - "$D" <<'P'
import os, sys
from PIL import Image, ImageChops
D = sys.argv[1] + "/"
DOTS = os.environ.get("POCKETOS_UI_LOOK") != "classic"
P = lambda n: Image.open(D + n + ".png")
def diff(a, b): return ImageChops.difference(P(a).crop((0, 74, 1024, 768)), P(b).crop((0, 74, 1024, 768))).getbbox()   # not the clock
bad = 0
def ok(good, what):
    global bad
    print("ok  " if good else "FAIL", what); bad |= not good
r, g, b = P("a").getpixel((902, 270)); r0, g0, b0 = P("start").getpixel((902, 270))
if DOTS: ok(sum(P("a").getpixel((880, 250))) > sum(P("start").getpixel((880, 250))) + 250, "A goes from grey to cream")
else: ok(r > 150 and r > 2 * b and abs(r0 - b0) < 30, "A goes from grey to coral")
knob = lambda n: [sum(P(n).getpixel((996, y))) for y in (178, 214)]
ok(knob("start")[0] > knob("start")[1] + 60 and knob("down")[1] > knob("down")[0] + 60, "the side switch is drawn where it is: 0 = up, 1 = down")
ok(P("start").getpixel((2, 740)) == P("start").getpixel((1020, 90)), "no wallpaper behind the page")
ok(diff("leave", "none") is None and diff("leave", "start") is not None, "holding B leaves to Settings, as B without the handheld does")
changed = sum(v > 24 for v in ImageChops.difference(P("cal").convert("L"), P("letcal").convert("L")).getdata()) / (1024 * 768)
ok(changed > 0.3 and diff("cal", "leave") is not None, "holding X with a stick off centre goes to calibrating (%.0f %% of the picture is another one)" % (changed * 100))
def room(n, x):   # the full bar behind a held button: how far its text stays from its right end
    im = P(n); fill = im.getpixel((x, 717 if DOTS else 737)); near = lambda p: max(abs(p[i] - fill[i]) for i in range(3)) < 12
    end = x
    while end < 1000 and (near(im.getpixel((end, 714))) or near(im.getpixel((end, 760)))): end += 1
    text = max(q for q in range(x, end - 6) if any(sum(im.getpixel((q, y))) > 600 for y in range(724, 752)))
    return end - text
ok(room("letcal", 445) >= 8, "'Let go to calibrate' too (%d px)" % room("letcal", 445))
ok(room("letgo", 100) >= 8, "'Let go to leave' has room on the right (%d px)" % room("letgo", 100))
sys.exit(bad)
P
if [ "$(uname -s)" = Linux ]; then "$0" inputd
else
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker || true)"
    [ -n "$CLI" ] || { echo "needs the build container (scripts/build-image.sh once)" >&2; exit 1; }
    "$CLI" start pocketos-builder-ctr > /dev/null
    "$CLI" exec pocketos-builder-ctr /workspace/scripts/test-controls.sh inputd
fi
