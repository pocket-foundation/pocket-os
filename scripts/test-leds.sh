#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Test of the lights (pocket-led) with a made-up light driver: the turbo key blinks in a game whatever the light setting is,
# alone and yellow with the lights off, in the warning colour with a low battery; everything is dark when it should be.
# On macOS it runs in the build container (the script needs Linux tools).
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Linux ]; then
    RT="$(command -v podman || echo /opt/podman/bin/podman)"
    exec "$RT" exec -w /workspace pocketos-builder-ctr bash scripts/test-leds.sh
fi
D=$(mktemp -d); trap 'kill $(cat "$D/pid" 2>/dev/null) 2>/dev/null || true; rm -rf "$D"' EXIT
mkdir "$D/drv"; for f in frame_hex max_scale effect_enable anim_frames_enable; do : > "$D/drv/$f"; done
sed -e "s#^A=.*#A=$D/drv#" -e "s#^STATE=.*#STATE=$D/state#" -e "s#^BREATH_PID=.*#BREATH_PID=$D/pid#" \
    os/board/tui-brick-pro/rootfs-overlay/usr/libexec/pocketos/pocket-led > "$D/led"
export POCKET_LED_CONF="$D/conf"
bad=0
conf() { printf 'colors=%s\nscale=%s\nblink_scale=40\neffect=4\nduration=4000\nscreen_off=%s\nlow_batt=%s\n' "$1" "$2" "$3" "$4" > "$D/conf"; }
# LEDs: 22 is not used, 8 = F2, 9 = F1, 18 / 19 the left shoulder. What was seen in half a second, "colour of F1 / of all others".
seen() { for _ in $(seq 25); do cat "$D/drv/frame_hex"; sleep 0.02; done | awk 'NF == 23 { o = ""; for (i = 1; i <= NF; i++) if (i != 10 && i != 23 && !index(o, $i)) o = o $i; print $10 "/" o }' | sort -u | tr '\n' ' '; }
check() { # words, state arguments, what must be seen, brightness
    sh "$D/led" state $2 < /dev/null; local s; s=$(seen)
    if [ "$s" = "$3 " ] && [ "$(cat "$D/drv/max_scale")" = "$4" ]; then echo "ok    $1"; else echo "FAIL  $1: saw '$s' at $(cat "$D/drv/max_scale"), not '$3' at $4"; bad=1; fi
}
OFF="000000 000000 000000 000000 000000"; ON="FFFFFF FFFFFF 00FF00 FFFFFF FFFFFF"; N=000000
conf "$OFF" 0 off red_pulse
check "lights off: turbo blinks alone, yellow" "on ok f1" "000000/$N FFB000/$N" 40
check "lights off, turbo stopped: dark" "on ok" "000000/$N" 0
check "lights off, screen off: dark, turbo or not" "off ok f1" "000000/$N" 0
check "low battery, red: turbo blinks in red" "on low f1" "000000/FF2A1A2AFF1A FF2A1A/FF2A1A2AFF1A" 10
conf "$ON" 20 off off
check "lights on: turbo blinks in the colour chosen" "on ok f1" "000000/FFFFFF00FF00 00FF00/FFFFFF00FF00" 20
check "lights on, turbo stopped: steady" "on ok" "00FF00/FFFFFF00FF00" 20
check "low battery turns the lights off: turbo still blinks" "on low f1" "000000/$N FFB000/$N" 40
conf "$ON" 20 dim off
check "the same with the screen off: dark" "off low f1" "000000/$N" 0
conf "$OFF" 0 off off; sh "$D/led" state on ok f1 < /dev/null; sh "$D/led" test < /dev/null; s=$(seen)   # "Check the controls" writes the lights from here on
if [ "$s" = "000000/$N " ] && [ "$(cat "$D/drv/max_scale")" = 40 ]; then echo "ok    checking the controls: all dark, bright enough, turbo stopped"; else echo "FAIL  checking the controls: saw '$s' at $(cat "$D/drv/max_scale")"; bad=1; fi
sh "$D/led" off < /dev/null
[ $bad = 0 ] && echo "test-leds: all passed"; exit $bad
