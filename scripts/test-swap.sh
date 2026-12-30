#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of "Confirm with" (A and B swapped in PocketOS only): the press, the letters on the screen, and that the swap
# of 1.0.0, which also reached the games, is moved over once.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
mkdir "$D/conf"
make -s -C frontend OBJDIR="$D/obj" "$D/obj/device/device.h"
cc -std=c11 -Wall -Wextra -Werror $(pkg-config --cflags sdl2) -Ifrontend/src -I"$D/obj/device" \
    -o "$D/t" scripts/testdata/swap-test.c frontend/src/main_input.c frontend/src/core/{ui,prefs,fsx,light}.c \
    frontend/src/domains/settings/ctrl_conf.c $(pkg-config --libs sdl2) -lm -lpthread
POCKETOS_PREFS="$D/conf/settings.conf" "$D/t" "$D/conf"
