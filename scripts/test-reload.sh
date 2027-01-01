#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Test of pocket-inputd: a button held while a new button mapping is applied is not sent a second time as another button
# (that press used to answer "Keep this layout?" and to send the first-start guide a page back). Linux; on macOS it runs
# in the build container.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != Linux ]; then
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker || true)"
    [ -n "${CLI}" ] && "${CLI}" container inspect pocketos-builder-ctr >/dev/null 2>&1 || {
        echo "needs Linux or the pocketos-builder-ctr container (run scripts/build-image.sh once)" >&2; exit 1; }
    "${CLI}" start pocketos-builder-ctr >/dev/null
    exec "${CLI}" exec -i pocketos-builder-ctr /workspace/scripts/test-reload.sh "$@"
fi
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
mkdir "$D/conf"
cp -r daemons/pocket-inputd "$D/src"
rm -f "$D"/src/*.o "$D"/src/pocket-inputd
make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h" 2>/dev/null
cd "$D/src"
cc -std=c11 -Wall -Wextra -Wno-unused-function -I. -I"$D/obj/device" -o "$D/t" "$OLDPWD/scripts/testdata/reload-test.c" \
    i2c_stick.c port_watchdog.c jack.c gpio_irq.c input_conf.c hotkey.c debounce.c run_watch.c side_switch.c port_levels.c port_osd.c port_rest.c port_side.c port_sys.c rumble.c pad_test.c boards/tui-brick-pro.c -lm
POCKETOS_CONF_DIR="$D/conf" "$D/t" "$D/conf/buttons.conf"
