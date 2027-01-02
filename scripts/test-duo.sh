#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test of a console with two screens on one panel (retroarch_duo.c): the slide, the short look, the pen and how it is let go.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
cc -std=c11 -Wall -Wextra -Werror -Ifrontend/src -o "$D/t" scripts/testdata/duo-test.c frontend/src/domains/games/retroarch_duo.c -lm
"$D/t"
