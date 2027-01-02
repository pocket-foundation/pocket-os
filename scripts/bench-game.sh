#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Measures one game in the real UI on a handheld: pictures shown, speed and core time, second by second.
#
#   scripts/bench-game.sh <ip> <core> <game file on the handheld> [seconds]
#   scripts/bench-game.sh 192.168.7.2 ppsspp_libretro.so /tmp/test.iso 25
#
# It stops the normal UI, starts one on the game with its own files in /tmp/pocket-bench (saves, states and
# settings of the card are not used) and without sound, prints the result, and starts the normal UI again. It refuses while a
# game is open. Env, all optional:
#   LOOK=<n>    picture: 0 sharp (default), 1 lcd, 2 scanlines, 4 soft (retroarch_fx.h)
#   RES=1       the high resolution (Nintendo DS), else the original
#   FROM=<n>    the average starts at this second (default 9: loading and the first seconds are listed, not counted)
#   STATE=<f>   a save state on the handheld to go on from
#   UI=<f>      another pocketos-ui on the handheld. It has to be called pocketos-ui: /etc/powervr.ini goes by program name
#   CORES=<d>   another folder of cores
#   OPTS=<k=v,k=v>  core options to compare
#   CACHE=<d>   a folder kept between runs for what a core keeps (N64 shaders)
# "shown" counts pictures put on the screen, repeated ones too. Compare builds in turn, at the same second of the
# same scene, and start each run below 60 C: from 70 C on the CPU is slowed down (docs/psp-performance.md).
set -euo pipefail
[ $# -ge 3 ] || { sed -n "3,24p" "$0" | sed 's/^# \{0,1\}//'; exit 2; }
IP="$1"; CORE="$2"; GAME="$3"; SECS="${4:-25}"; LOOK="${LOOK:-0}"; FROM="${FROM:-9}"
for n in "$SECS" "$LOOK" "$FROM"; do case "$n" in ''|*[!0-9]*) echo "not a number: $n" >&2; exit 2;; esac; done
q() { printf "'%s'" "$(printf %s "$1" | sed "s/'/'\\\\''/g")"; }   # for the shell on the other side

ssh -o ConnectTimeout=5 "root@${IP}" "CORE=$(q "$CORE") GAME=$(q "$GAME") SECS=$SECS LOOK=$LOOK RES=$([ "${RES:-0}" = 1 ] && echo 1 || echo 0) STATE=$(q "${STATE:-}") UI=$(q "${UI:-/usr/bin/pocketos-ui}") CORES=$(q "${CORES:-/usr/lib/libretro}") OPTS=$(q "${OPTS:+$OPTS,}") CACHE=$(q "${CACHE:-}") sh -s" <<'EOS' | awk -v from="$FROM" '
/^#/ { print; next }
/second:/ {
    n++; sp = sh = co = mx = "?"
    for (i = 1; i < NF; i++) { if ($i == "speed") sp = $(i+1); if ($(i+1) ~ /^shown/) sh = $i; if ($i == "core") co = $(i+1); if ($i == "(max" && mx == "?") mx = $(i+1) + 0 }
    printf "%3d  shown %5s/s  speed %4s %%  core %5s ms  longest %s ms\n", n, sh, sp, co, mx
    if (n >= from) { k++; S += sh; C += co; if (k == 1 || sh + 0 < lo) lo = sh + 0; if (mx > top) top = mx }
}
END { if (k) printf "seconds %d to %d: %.1f shown/s (lowest %.1f), core %.1f ms, longest %s ms\n", from, n, S / k, lo, C / k, top; else print "too few seconds measured" }'
D=/tmp/pocket-bench
P=$(pidof pocketos-ui || true)
for p in $P; do grep -q _libretro.so "/proc/$p/maps" && { echo "# a game is open, or was since the UI started: quit it and restart the UI first"; exit 0; }; done
[ -r "$GAME" ] && [ -r "$CORES/$CORE" ] && [ -x "$UI" ] || { echo "# game, core or UI not found on the handheld"; exit 0; }
[ -z "$STATE" ] || [ -r "$STATE" ] || { echo "# state not found on the handheld"; exit 0; }
service() { env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root /etc/init.d/S99pocketos-ui "$1" > /dev/null 2>&1 < /dev/null; }
temp() { echo $(($(cat /sys/class/thermal/thermal_zone0/temp) / 1000)); }
U=""
done_() { trap - EXIT; [ -z "$U" ] || { kill "$U"; wait "$U"; } 2> /dev/null; rm -rf /tmp/pocket-bench; service start; }
trap done_ EXIT; trap 'exit 1' HUP INT TERM
rm -rf /tmp/pocket-bench; mkdir -p $D/run $D/roms $D/states/ports
printf 'ports\t%s\t0\t1\t0\t%s\n' "$LOOK" "$RES" > $D/game-display.tsv
printf 'ui_mode=0\ngame_resume=1\nscreen_off=0\nmaster_vol=0\ngame_volume=0\n' > $D/settings.conf; echo 1 > $D/setup-done   # no first-boot question; go on from STATE
[ -z "$CACHE" ] || { mkdir -p "$CACHE" $D/.pocketos; ln -s "$CACHE" $D/.pocketos/cache; }
printf 'domain=games\n' > $D/run/resume                  # the games screen starts POCKET_DIRECT_CORE
b=${GAME##*/}; [ -z "$STATE" ] || cp "$STATE" "$D/states/ports/${b%.*}.state.auto"
echo "# $(md5sum "$UI" | cut -c1-8) ui, $(md5sum "$CORES/$CORE" | cut -c1-8) core, look $LOOK, start at $(temp) C"
service stop; sleep 1
env POCKETOS_GAME_STATS=1 POCKETOS_CORE_OPTS="$OPTS" POCKET_RESUME=1 POCKET_DIRECT_CORE="$CORE" POCKET_DIRECT_CONTENT="$GAME" POCKET_LIBRETRO_CORES="$CORES" POCKET_FILES_ROOT=$D POCKET_ROMS_DIR=$D/roms \
    POCKET_SD2_ROOT=$D/none POCKET_RUN_DIR=$D/run POCKETOS_PREFS=$D/settings.conf POCKETOS_RECENTS=$D/recents.tsv POCKET_MUSIC_SOCK=/run/pocket-musicd.sock HOME=/root "$UI" > $D/log 2>&1 < /dev/null &
U=$!; i=0
while [ "$(grep -c 'second:' $D/log)" -lt "$SECS" ] && [ $i -lt $((SECS + 20)) ] && kill -0 $U 2> /dev/null; do sleep 1; i=$((i + 1)); done
kill -0 $U 2> /dev/null || { wait $U; echo "# the UI ended early (exit code $?, above 128 is a crash):"; tail -3 $D/log | sed 's/^/# /'; }
echo "# end at $(temp) C, clock $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq) kHz"
grep 'second:' $D/log
EOS
