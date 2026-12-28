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
[ "$bad" = 0 ] && echo "ALL PASSED" || { echo FAILED; exit 1; }
