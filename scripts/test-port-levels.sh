#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# What works over a PortMaster port: volume, brightness, power button, side switch, battery.  the UI hands its levels and pictures of its bar to pocket-inputd
# (core/port_levels.c), the keys move them in the same steps (daemons/pocket-inputd/port_levels.c), and the UI takes them
# back and saves them. The keys' part needs Linux; on macOS it runs in the build container. LOOK=<folder> keeps pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "${1:-}" = keys ]; then
    D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; mkdir "$D/run"
    make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h" 2>/dev/null
    I=daemons/pocket-inputd
    P="$I/port_levels.c $I/port_osd.c $I/port_rest.c $I/port_side.c $I/port_sys.c $I/port_watchdog.c $I/rumble.c $I/pad_test.c $I/side_switch.c"
    F="-std=c11 -Wall -Wextra -Wno-unused-function -I$I -I$D/obj/device"
    cc $F -o "$D/t" scripts/testdata/port-levels-keys.c $P -lm
    cc $F -o "$D/r" scripts/testdata/port-rest-test.c $P $I/i2c_stick.c $I/jack.c $I/gpio_irq.c $I/input_conf.c $I/hotkey.c $I/debounce.c $I/run_watch.c $I/boards/tui-brick-pro.c -lm
    bad=0
    POCKET_RUN_DIR="$D/run" "$D/t" 2>/dev/null || bad=1
    rm -rf "$D/run"; mkdir -p "$D/run/conf"
    POCKET_RUN_DIR="$D/run" POCKET_BATTERY_DIR="$D/run" POCKETOS_CONF_DIR="$D/run/conf" "$D/r" 2>/dev/null || bad=1
    exit "$bad"
fi
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; mkdir "$D/run"
export POCKET_RUN_DIR="$D/run" SDL_VIDEODRIVER=dummy
OBJ="${OBJDIR:-$D/obj}"
[ -n "${OBJDIR:-}" ] || make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="$OBJ"
cc -std=c11 -Wall -Wextra $(pkg-config --cflags sdl2 freetype2) -Ifrontend/src -I"$OBJ/device" -c -o "$D/t.o" scripts/testdata/port-levels-test.c
# Everything of the UI but its main(), linked the way the UI is.
OBJS="$D/t.o"
while IFS= read -r o; do   # one whose source is gone is left out
    c="${o#"$OBJ"/}"; case "$c" in src/main.o) continue ;; ext/*) ;; *) [ -f "frontend/${c%.o}.c" ] || continue ;; esac
    OBJS="$OBJS $o"
done < <(find "$OBJ" -name '*.o')
make -s -C frontend TARGET="$D/t" OBJDIR="$OBJ" OBJS="$OBJS" "$D/t"
bad=0
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: <$2>, not <$3>"; bad=1; fi; }
"$D/t" give 65 40
ok "the port gets the volume" "$(cat "$D/run/volume")" 65
"$D/t" look "$D/run/bars" 0 65 "$D/vol.bmp" || { echo "FAIL  no picture for 65 %"; bad=1; }
"$D/t" look "$D/run/bars" 2 40 "$D/light.bmp" >/dev/null || { echo "FAIL  no picture for the brightness"; bad=1; }
"$D/t" look "$D/run/bars" 3 1 "$D/side.bmp" >/dev/null || { echo "FAIL  no line for the side switch"; bad=1; }
"$D/t" look "$D/run/bars" 4 7 "$D/low.bmp" >/dev/null || { echo "FAIL  no line for the battery"; bad=1; }
"$D/t" look "$D/run/bars" 4 2 "$D/empty.bmp" >/dev/null || { echo "FAIL  no line for an empty battery"; bad=1; }
"$D/t" look "$D/run/bars" 5 0 "$D/hint.bmp" >/dev/null || { echo "FAIL  no line for how to quit"; bad=1; }
ok "what the side switch means" "$(cat "$D/run/port-side")" "0 1 0"
ok "both settings of the lights" "$(ls "$D/run" | grep -c '^leds-.*conf')" 2
ok "not muted by the switch" "$(ls "$D/run" | grep -c mute-switch || true)" 0
ok "nothing changed in the port" "$("$D/t" take)" "0 80 60"
printf 'volume=30\nlight=20\n' > "$D/run/port-levels"
ok "the UI takes over what the port changed" "$("$D/t" take)" "1 30 20"
ok "only once" "$("$D/t" take)" "0 80 60"
printf 'volume=999\nlight=junk\n' > "$D/run/port-levels"
ok "nonsense is not taken" "$("$D/t" take)" "0 80 60"
"$D/t" give 60 70 "Muted by the side switch · slide it for sound" >/dev/null
"$D/t" look "$D/run/bars" 1 60 "$D/note.bmp" >/dev/null || { echo "FAIL  no picture with the note"; bad=1; }
[ -z "${LOOK:-}" ] || { mkdir -p "$LOOK"; cp "$D"/*.bmp "$D/run/bars" "$LOOK/"; }
if [ "$(uname -s)" = Linux ]; then "$0" keys || bad=1
else
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker || true)"
    [ -n "${CLI}" ] && "${CLI}" container inspect pocketos-builder-ctr >/dev/null 2>&1 || {
        echo "needs Linux or the pocketos-builder-ctr container (run scripts/build-image.sh once)" >&2; exit 1; }
    "${CLI}" start pocketos-builder-ctr >/dev/null
    "${CLI}" exec -i pocketos-builder-ctr /workspace/scripts/test-port-levels.sh keys || bad=1
fi
[ "$bad" = 0 ] && echo "ALL PASSED" || { echo FAILED; exit 1; }
