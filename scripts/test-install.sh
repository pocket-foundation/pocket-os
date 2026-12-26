#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Test of the one-line installer (docs/releases-repo/install.sh) with made-up disks: which ones it offers, that it stops
# without ERASE, on a damaged download and when the card was swapped, that sudo comes after all of that, and that
# the card gets exactly the image. No real disk is touched: diskutil, lsblk, sudo, umount are stand-ins.
set -euo pipefail
cd "$(dirname "$0")/.."
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT
python3 scripts/testdata/test_install.py "$D" docs/releases-repo/install.sh
