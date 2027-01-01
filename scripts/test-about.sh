#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of the Ko-fi code in Settings, System, About: opens the page and the large code in every look with the real UI,
# headless, and reads both codes back from the pictures (needs zbarimg: brew install zbar / apt install zbar-tools).
#   POCKETOS_UI_BIN=<abs path>  uses that build instead of making one.   KEEP=<folder>  keeps the pictures.
set -euo pipefail
cd "$(dirname "$0")/.."
command -v zbarimg >/dev/null || { echo "skipped: zbarimg is not installed"; exit 0; }
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
if [ -z "${POCKETOS_UI_BIN:-}" ]; then
    export POCKETOS_UI_BIN="$D/ui"
    make -s -j4 -C frontend TARGET="$D/ui" OBJDIR="${POCKETOS_UI_OBJDIR:-build/obj}" >/dev/null
fi
export SNAPSHOT_NO_BUILD=1   # the program is there: several builds at once trip over each other
URL=$(sed -n 's/^#define KOFI_URL *"\(.*\)"/\1/p' frontend/src/domains/settings/settings_sys.h)
mkdir "$D/card"
one() {   # look, name, keys after About is open
    local go="left,left,a,wait,down,down,right,right,a,wait,down,down,down,down,down,a,wait,wait"
    [ "$1" = modern ] && go="left,left,a,wait,down,down,down,down,down,down,down,down,a,wait,down,down,down,down,down,a,wait,wait"
    local mode=$1 look=classic
    if [ "$1" = dots ]; then   # Home is other tiles there: nothing was played, so Games has the focus
        mode=console look=dots go="down,down,right,a,wait,down,down,right,right,a,wait,down,down,down,down,down,a,wait,wait"; fi
    POCKETOS_UI_MODE=$mode POCKETOS_UI_LOOK=$look POCKET_FILES_ROOT="$D/card" scripts/snapshot-ui.sh "$D/$1-$2.png" "$go$3" onyx </dev/null >/dev/null 2>&1
    [ -z "${KEEP:-}" ] || cp "$D/$1-$2.png" "$KEEP/"
    local got; got=$(zbarimg -q --raw "$D/$1-$2.png" 2>/dev/null || true)
    if [ "$got" = "$URL" ]; then echo "ok    $1, $2"; else echo "FAIL  $1, $2: read \"$got\""; return 1; fi
}
P=()
for m in console modern dots; do
    one "$m" page "" & P+=($!)
    one "$m" large ",a,wait,wait" & P+=($!)
done
bad=0; for p in "${P[@]}"; do wait "$p" || bad=1; done
[ "$bad" = 0 ] && echo "ALL PASSED" || { echo FAILED; exit 1; }
