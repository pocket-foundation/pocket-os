#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Packs the source code of the other people's projects in a release, for the repo pocket-os-sources (docs/release-process.md):
# what Buildroot's `make legal-info` collected, without the build tools, plus Buildroot itself. Publishes nothing.
#   scripts/make-sources-archive.sh <legal-info folder> <buildroot archive> <version> <new empty folder>
set -euo pipefail
L=$1; BR=$2; N="pocketos-$3-sources"; O=$4
mkdir -p "$O"; [ ! -e "$O/$N" ] || { echo "$O/$N is already there" >&2; exit 1; }
mkdir -p "$O/$N/sources"
for d in "$L"/sources/*; do
    case "$(basename "$d")" in util-linux-libs-* | bluez5_utils-headers-* | pocketos-font-cjk-*) continue ;; esac   # the same archive twice; the font is its own source
    cp -R "$d" "$O/$N/sources/"
done
for g in "$L"/host-sources/gcc-final-*; do cp "$g"/*.patch "$g"/series "$O/$N/sources/$(basename "$g")/"; done   # Buildroot lists them only here
cp -R "$L/licenses" "$L/manifest.csv" "$L/host-manifest.csv" "$L/buildroot.config" "$BR" "$O/$N/"
cd "$O"
COPYFILE_DISABLE=1 tar -cf "$N.tar" "$N"
if command -v sha256sum >/dev/null; then sha256sum "$N.tar"; else shasum -a 256 "$N.tar"; fi > SHA256SUMS
cat SHA256SUMS
