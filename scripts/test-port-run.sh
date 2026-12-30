#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# The port runner (os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-port-run) with made-up ports: the result that
# reaches the UI (exit code, play time without the time the port stood still, out of memory), and what it leaves behind.
# Linux; on macOS it runs in the build container. No swap file is made here: that needs the handheld.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Linux ]; then
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker || true)"
    [ -n "${CLI}" ] && "${CLI}" container inspect pocketos-builder-ctr >/dev/null 2>&1 || {
        echo "needs Linux or the pocketos-builder-ctr container (run scripts/build-image.sh once)" >&2; exit 1; }
    "${CLI}" start pocketos-builder-ctr >/dev/null
    exec "${CLI}" exec -i pocketos-builder-ctr /workspace/scripts/test-port-run.sh "$@"
fi
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
mkdir -p "$D/run" "$D/ports" "$D/bin"
export POCKET_RUN_DIR="$D/run" POCKET_PORTS_ROOTS="$D/ports" POCKET_PORTS_DATA="$D/data" POCKET_MUSICD=/bin/true POCKET_SWAP="$D/none/swap"
bad=0
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "FAIL  $1: <$2>, not <$3>"; bad=1; fi; }
run() {   # body of the port
    rm -f "$D/run/port-result"
    printf '#!/bin/bash\n%s\n' "$1" > "$D/ports/a b.sh"
    printf 'kind=port\nscript=%s\nname=test\n' "$D/ports/a b.sh" > "$D/run/launch"
    bash os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-port-run "$D/run/launch" >/dev/null 2>&1
}
get() { sed -n "s/^$1=//p" "$D/run/port-result" 2>/dev/null; }
run 'sleep 1.2; exit 0'
ok "a normal end reaches the UI" "$(get exit)" 0
ok "with its play time" "$([ "$(get secs)" -ge 1 ] && echo yes)" yes
ok "no reason" "$(get reason)" ""
run 'echo "libfoo.so: not found"; exit 3'
ok "a failure, with the last line it said" "$(get exit) $(get reason)" "3 libfoo.so: not found"
run "sleep 2.2; echo 2 > '$D/run/port-rest'"
ok "the time it stood still is no play time" "$([ "$(get secs)" -le 1 ] && echo yes)" yes
run "cat /proc/self/oom_score_adj > '$D/adj'"
ok "the port ends first when memory runs out" "$(cat "$D/adj")" 500
run "echo 'quit binding' > '$D/run/port-quit'"
ok "the log says why PocketOS closed it" "$(grep -c 'PocketOS closed it: quit binding' "$D/data/logs/ports/test.log")" 1
ok "nothing left in the run folder" "$(cd "$D/run" && ls | tr '\n' ' ')" "launch port-result "
# a PICO-8 cart in the user's own PICO-8 (here: a script that writes down how it was called)
mkdir -p "$D/carts" "$D/bios"; : > "$D/carts/my game.p8.png"
printf '#!/bin/bash\nprintf "%%s|" "$@" > "%s/called"\n' "$D" > "$D/bios/pico8_64"; chmod +x "$D/bios/pico8_64"
export POCKET_PICO8_ROOTS="$D/carts" POCKET_PICO8="$D/bios/pico8_64"
pico() { rm -f "$D/run/port-result" "$D/called"; printf 'kind=pico8\nscript=%s\nname=my game\n' "$1" > "$D/run/launch"
    bash os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-port-run "$D/run/launch" >/dev/null 2>&1; }
pico "$D/carts/my game.p8.png"
ok "a cart runs in the user's PICO-8" "$(cat "$D/called")" "-home|$D/data/pico8|-root_path|$D/carts|-draw_rect|128,0,768,768|-run|$D/carts/my game.p8.png|"
ok "and ends normally" "$(get exit)" 0
pico "$D/ports/a b.sh"
ok "nothing outside the carts folder runs in it" "$(get exit) $([ -e "$D/called" ] && echo ran)" "126 "
# PortMaster's own app gets our look once, and keeps another one the user picked
PM="$D/ports/PortMaster"; mkdir -p "$PM/pylibs"; : > "$PM/control.txt"; export POCKET_PM_SHARE="$PWD/os/board/common/rootfs-overlay/usr/share/pocketos/portmaster"
printf '#!/bin/bash\nexit 0\n' > "$PM/PortMaster.sh"
pm() { printf 'kind=port\nscript=%s\nname=PortMaster\n' "$PM/PortMaster.sh" > "$D/run/launch"
    bash os/board/common/rootfs-overlay/usr/libexec/pocketos/pocket-port-run "$D/run/launch" >/dev/null 2>&1; }
val() { python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get(sys.argv[2], ""))' "$PM/config/config.json" "$1"; }
pm
ok "PortMaster in our look, new" "$(val theme) $(get exit) $(cmp "$POCKET_PM_SHARE/theme/pocketos/theme.json" "$PM/themes/pocketos/theme.json" && echo same)" "pocketos 0 same"
printf '{"theme": "other", "first-run": false}' > "$PM/config/config.json"; echo old > "$PM/themes/pocketos/theme.json"; pm
ok "another theme picked later stays" "$(val theme) $(val first-run)" "other False"
ok "our theme is kept up to date" "$(cmp "$POCKET_PM_SHARE/theme/pocketos/theme.json" "$PM/themes/pocketos/theme.json" && echo same)" same
rm "$PM/config/.pocketos-theme"; printf '{"theme": "default_theme", "theme-scheme": "Dark", "keep": 5}' > "$PM/config/config.json"; pm
ok "a PortMaster from before gets it, the rest stays" "$(val theme) $(val keep) [$(val theme-scheme)]" "pocketos 5 []"
rm "$PM/config/.pocketos-theme"; printf '{"theme": "chosen before"}' > "$PM/config/config.json"; pm
ok "a theme picked before the update stays" "$(val theme)" "chosen before"
rm "$PM/config/.pocketos-theme"; printf '{"the' > "$PM/config/config.json"; pm
ok "a broken settings file is left alone, PortMaster starts" "$(cat "$PM/config/config.json") $(get exit) $([ -e "$PM/config/.pocketos-theme" ] && echo marked)" '{"the 0 '
[ "$bad" = 0 ] && echo "ALL PASSED" || { echo FAILED; exit 1; }
