#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Live-patch a PocketOS handheld over SSH (developer use): copy what changed to
# the running device and restart only what that touches. No reflash, user data
# untouched.
#
#   scripts/push-dev.sh <device-ip> [--build[=PKGS]] [--dry-run] [path ...]
#   scripts/push-dev.sh --mark-built
#
#   --build        rebuild only the packages whose sources changed since their
#                  last build (git-visible files under the package folder and
#                  its os/package/<name>), then push. Cross-compiles in the
#                  build container with ./scripts/build-image.sh --dev: no
#                  rootfs, SD image or OTA package (use build-image.sh for those).
#   --build=PKGS   rebuild these, comma-separated: ui, webd, usbnet, scraper, netfs,
#                  inputd, musicd, boot (or full package names: pocketos-cheats,
#                  pocketos-cedarc, ffmpeg, sdl2), or "all". ffmpeg and sdl2 are
#                  re-extracted and re-patched (os/patches/<pkg>): ffmpeg ~5 min.
#   --dry-run      show what would be copied and restarted, change nothing.
#   --mark-built   record the current sources as built (run once after a full
#                  ./scripts/build-image.sh, so the next --build starts from it).
#   path           target paths to push from output/target (default: every
#                  PocketOS binary and asset, plus the rootfs overlay).
#
# Only files whose checksum differs from the device are sent. Overlay files
# (os/board/{common,<device>}/rootfs-overlay: scripts, init.d, config) go straight
# from the source tree, so a script edit needs no build at all. Restarts:
# pocket-inputd -> S10 + UI; pocket-musicd -> S20; pocket-webd -> S30; the UI
# or its fonts/sounds -> UI; pocket-led -> "pocket-led apply".
#
# Needs Settings -> network -> ssh on. Auth: your SSH key if it is in
# /mnt/SD1/.pocketos/authorized_keys, otherwise the image root password
# (POCKET_SSH_PASS: the one Settings shows while remote login is on; "pocketos" up to 0.1.0). The device's / is ext4 mounted rw.
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
. "${ROOT_DIR}/scripts/device-env.sh"   # DEVICE=<folder in devices/>
TARGET="${OUT_DIR}/target"
STAMPS="${OUT_DIR}/.push-dev"
# The common overlay with the device's files over it, as in the image
overlay_file() { local o; for o in "${OVERLAYS[1]}" "${OVERLAYS[0]}"; do [ -e "$o/$1" ] && { echo "$o/$1"; return; }; done; }

# package | source folder | installed paths (output/target, relative)
PKG_TABLE="pocketos-ui|frontend|usr/bin/pocketos-ui usr/share/pocketos/fonts usr/share/pocketos/sounds usr/share/pocketos/logo usr/share/pocketos/wallpapers usr/share/pocketos/system-icons usr/share/pocketos/app-icons usr/share/pocketos/controls usr/share/pocketos/bezels
pocket-webd|daemons/pocket-webd|usr/bin/pocket-webd
pocket-usbnet|daemons/pocket-usbnet|usr/bin/pocket-usbnet usr/lib/modules/4.9.191/extra/u_ether.ko usr/lib/modules/4.9.191/extra/usb_f_ecm.ko
pocket-scraper|daemons/pocket-scraper|usr/bin/pocket-scraper usr/share/pocket-scraper
pocket-netfs|daemons/pocket-netfs|usr/bin/pocket-netfs usr/lib/libsmb2.so.1 usr/lib/libsmb2.so.6.1.0
pocket-inputd|daemons/pocket-inputd|usr/bin/pocket-inputd
pocket-musicd|daemons/pocket-musicd|usr/bin/pocket-musicd
pocket-boot|daemons/pocket-boot|usr/bin/pocket-boot
pocketos-cheats|scripts/pack-cheats.py|usr/share/pocketos/cheats
pocketos-cedarc|os/package/pocketos-cedarc|usr/lib/cedarc etc/cedarc.conf
ffmpeg|os/patches/ffmpeg|usr/lib/libavcodec.so.58.134.100
sdl2|os/patches/sdl2|usr/lib/libSDL2-2.0.so.0.2800.5
pocketos-pulse-simple|os/package/pocketos-pulse-simple|usr/lib/libpulse-simple.so.0"
ALL_PKGS="$(printf '%s\n' "${PKG_TABLE}" | cut -d'|' -f1 | tr '\n' ' ')"
pkg_field() { printf '%s\n' "${PKG_TABLE}" | awk -F'|' -v p="$1" -v f="$2" '$1 == p { print $f }'; }

# md5 of a list of files, one "hash path" line each (md5sum on Linux, md5 -r on macOS)
if command -v md5sum >/dev/null 2>&1; then MD5=(md5sum); else MD5=(md5 -r); fi
md5list() { "${MD5[@]}" "$@" | awk '{ print $1, $NF }'; }

# Fingerprint of a package's sources: every git-visible file (tracked or new,
# ignored build output excluded) under its folder and os/package/<pkg>.
src_hash() {
    local dev=""   # these compile for one handheld (devices/device.mk)
    case "$1" in pocketos-ui|pocket-inputd|pocket-boot) dev="devices/device.mk devices/${DEVICE}" ;; esac
    # shellcheck disable=SC2086
    ( cd "${ROOT_DIR}" &&
      git ls-files -co --exclude-standard -- "$(pkg_field "$1" 2)" "os/package/$1" ${dev} |
      while IFS= read -r f; do [ -f "$f" ] && printf '%s\n' "$f"; done |
      tr '\n' '\0' | xargs -0 "${MD5[@]}" ) | "${MD5[@]}" | cut -d' ' -f1
}
mark_built() { mkdir -p "${STAMPS}"; for p in "$@"; do src_hash "$p" > "${STAMPS}/$p"; done; }

if [ "${1:-}" = "--mark-built" ]; then
    # shellcheck disable=SC2086
    mark_built ${ALL_PKGS}
    echo "[push] sources recorded as built: ${ALL_PKGS}"
    exit 0
fi

IP="${1:-}"
[ -n "${IP}" ] && [ "${IP#-}" = "${IP}" ] || { echo "usage: $0 <device-ip> [--build[=PKGS]] [--dry-run] [path ...] | --mark-built" >&2; exit 1; }
shift
BUILD=""; DRY=0; PATHS=()
for a in "$@"; do
    case "$a" in
        --build) BUILD=auto ;;
        --build=*) BUILD="${a#--build=}" ;;
        --dry-run) DRY=1 ;;
        -*) echo "[push] unknown option: $a" >&2; exit 1 ;;
        *) PATHS+=("${a#/}") ;;
    esac
done

# ---- build ------------------------------------------------------------------
BUILT=()
if [ -n "${BUILD}" ]; then
    WANT=()
    if [ "${BUILD}" = auto ]; then
        for p in ${ALL_PKGS}; do
            if [ ! -f "${STAMPS}/$p" ]; then
                echo "[push] $p: no build record (run --mark-built after a full build); skipped"
            elif [ "$(cat "${STAMPS}/$p")" != "$(src_hash "$p")" ]; then
                WANT+=("$p")
            fi
        done
    else
        for s in ${BUILD//,/ }; do
            case "$s" in
                all) for p in ${ALL_PKGS}; do WANT+=("$p"); done ;;
                ui) WANT+=(pocketos-ui) ;;
                pocket-*|pocketos-*|ffmpeg|sdl2) WANT+=("$s") ;;
                *) WANT+=("pocket-$s") ;;
            esac
        done
        for p in ${WANT[@]+"${WANT[@]}"}; do
            [ -n "$(pkg_field "$p" 1)" ] || { echo "[push] unknown package: $p (one of: ${ALL_PKGS})" >&2; exit 1; }
        done
    fi
    if [ "${#WANT[@]}" -eq 0 ]; then
        echo "[push] no package sources changed: nothing to build"
    elif [ "${DRY}" = 1 ]; then
        echo "[push] would build: ${WANT[*]}"
    else
        echo "[push] building: ${WANT[*]}"
        # Fingerprint the sources before building: an edit made while the build runs
        # must still count as unbuilt next time.
        PRE=""; for p in "${WANT[@]}"; do PRE="${PRE}${p} $(src_hash "$p")
"; done
        "${ROOT_DIR}/scripts/build-image.sh" --dev="$(IFS=,; echo "${WANT[*]}")"
        mkdir -p "${STAMPS}"
        printf '%s' "${PRE}" | while read -r p h; do [ -n "$p" ] && echo "$h" > "${STAMPS}/$p"; done
        BUILT=("${WANT[@]}")
    fi
fi

# ---- candidate files ----------------------------------------------------------
# LIST lines: "<relative path> <root>" where root is T (output/target) or O (overlay).
LIST="$(mktemp)"; STAGE="$(mktemp -d)"; ASKPASS="$(mktemp)"
trap 'rm -rf "${LIST}" "${STAGE}" "${STAGE}.remote" "${ASKPASS}"' EXIT
add_target() {   # relative path (file or folder) under output/target
    if [ -d "${TARGET}/$1" ]; then (cd "${TARGET}" && find "$1" -type f) | sed 's/$/ T/' >> "${LIST}"
    elif [ -f "${TARGET}/$1" ]; then echo "$1 T" >> "${LIST}"
    else echo "[push] skip $1 (not in output/target)"; fi
}
if [ "${#PATHS[@]}" -gt 0 ]; then
    for p in "${PATHS[@]}"; do add_target "$p"; done
else
    for p in ${ALL_PKGS}; do for f in $(pkg_field "$p" 3); do add_target "$f"; done; done 2>/dev/null | grep -v '^\[push\] skip' || true
    for o in "${OVERLAYS[@]}"; do (cd "$o" && find . -type f ! -name .DS_Store ! -name '._*' | sed 's|^\./||; s/$/ O/'); done | sort -u >> "${LIST}"
fi
[ -s "${LIST}" ] || { echo "[push] nothing to push" >&2; exit 1; }

# ---- what differs from the device ---------------------------------------------
printf '#!/bin/sh\necho "%s"\n' "${POCKET_SSH_PASS:-pocketos}" > "${ASKPASS}"
chmod 700 "${ASKPASS}"
SSH_OPTS=(-o StrictHostKeyChecking=accept-new -o ConnectTimeout=8)
export SSH_ASKPASS="${ASKPASS}" SSH_ASKPASS_REQUIRE=prefer DISPLAY="${DISPLAY:-:0}"
dev() { ssh "${SSH_OPTS[@]}" "root@${IP}" "$@"; }

REMOTE="$(cut -d' ' -f1 "${LIST}" | dev 'cd / && xargs md5sum 2>/dev/null; true')"
# One local hash pass for every candidate, then keep the lines whose hash the
# device does not have for that path.
HERE="$(while read -r rel root; do
            if [ "${root}" = O ]; then overlay_file "${rel}"; else echo "${TARGET}/${rel}"; fi
        done < "${LIST}" | tr '\n' '\0' | xargs -0 "${MD5[@]}" | awk '{ print $1 }')"
printf '%s\n' "${REMOTE}" > "${STAGE}.remote"
DIFF="$(paste -d' ' "${LIST}" <(printf '%s\n' "${HERE}") |
        awk 'NR == FNR { have[$2] = $1; next } have[$1] != $3 { print $1, $2 }' "${STAGE}.remote" -)"
CHANGED=()
while read -r rel root; do
    [ -n "${rel}" ] || continue
    src="${TARGET}/${rel}"; [ "${root}" = O ] && src="$(overlay_file "${rel}")"
    if :; then
        CHANGED+=("${rel}")
        mkdir -p "${STAGE}/$(dirname "${rel}")"
        cp -p "${src}" "${STAGE}/${rel}"
        # keep output/target in step with overlay edits (the next image build would anyway)
        [ "${root}" = O ] && [ "${DRY}" = 0 ] && [ -d "${TARGET}" ] && mkdir -p "${TARGET}/$(dirname "${rel}")" && cp -p "${src}" "${TARGET}/${rel}"
    fi
done <<< "${DIFF}"

if [ "${#CHANGED[@]}" -eq 0 ]; then echo "[push] device is up to date"; exit 0; fi
echo "[push] ${#CHANGED[@]} changed file(s):"; printf '         %s\n' "${CHANGED[@]}"

# ---- restarts -------------------------------------------------------------------
ACT=""
for f in "${CHANGED[@]}"; do
    case "$f" in
        usr/bin/pocket-inputd) ACT="${ACT} inputd ui" ;;
        usr/bin/pocket-musicd) ACT="${ACT} musicd" ;;
        usr/bin/pocket-webd) ACT="${ACT} webd" ;;
        usr/bin/pocket-usbnet) ACT="${ACT} usbdebug" ;;
        usr/bin/pocketos-ui|usr/share/pocketos/fonts/*|usr/share/pocketos/sounds/*|usr/share/pocketos/logo/*|usr/share/pocketos/wallpapers/*|usr/share/pocketos/system-icons/*|usr/share/pocketos/app-icons/*|usr/share/pocketos/controls/*|usr/share/pocketos/bezels/*) ACT="${ACT} ui" ;;
        usr/lib/libavcodec.so*|usr/lib/cedarc/*|etc/cedarc.conf) ACT="${ACT} ui" ;;   # video decode
        usr/lib/libSDL2-2.0.so*) ACT="${ACT} ui" ;;   # the UI links SDL2
        usr/libexec/pocketos/pocket-led) ACT="${ACT} led" ;;
        etc/init.d/*) echo "[push] note: $f takes effect when that service next starts" ;;
    esac
done
has() { case " ${ACT} " in *" $1 "*) return 0 ;; esac; return 1; }
CMD=""
has inputd && CMD="${CMD} /etc/init.d/S10pocket-inputd restart >/dev/null 2>&1;"
has musicd && CMD="${CMD} /etc/init.d/S20pocket-musicd restart >/dev/null 2>&1;"
has webd && CMD="${CMD} /etc/init.d/S30pocket-webd restart >/dev/null 2>&1;"
has usbdebug && CMD="${CMD} if [ -f /mnt/SD1/.pocketos/usb-debug-enabled ]; then /usr/libexec/pocketos/pocket-usbdebug stop >/dev/null 2>&1; /usr/libexec/pocketos/pocket-usbdebug on >/dev/null 2>&1; fi;"
has led && CMD="${CMD} /usr/libexec/pocketos/pocket-led apply;"
# The UI runs in a supervisor loop (S99pocketos-ui): killing it restarts the new binary.
has ui && CMD="${CMD} killall pocketos-ui 2>/dev/null;"
WHAT="$(echo ${ACT} | tr ' ' '\n' | sort -u | tr '\n' ' ')"

if [ "${DRY}" = 1 ]; then echo "[push] dry run: would restart: ${WHAT:-nothing}"; exit 0; fi

# Free-space guard: a full rootfs leaves half-written binaries (a UI that dies with
# "Bus error"). Need the payload plus 8 MiB on the root filesystem, else stop here.
NEED_KB=$(( $(cd "${STAGE}" && du -sk "${CHANGED[@]}" | awk '{ s += $1 } END { print s + 0 }') + 8192 ))
FREE_KB="$(dev "df -k / | awk 'NR == 2 { print \$4 }'")"
if [ -n "${FREE_KB}" ] && [ "${FREE_KB}" -lt "${NEED_KB}" ]; then
    echo "[push] ERROR: device rootfs has ${FREE_KB} KiB free, this push needs ${NEED_KB} KiB. Nothing sent." >&2
    exit 1
fi

# tar over ssh: no scp/sftp-server needed on the device (dropbear ships neither).
# BusyBox tar unlinks before writing, so running binaries are replaced safely.
# GNU tar (Linux) vs bsdtar (macOS: also drop ._ AppleDouble files and xattrs).
if tar --version 2>/dev/null | grep -q bsdtar; then
    TAR_OWN=(--uid 0 --gid 0 --uname root --gname root --no-xattrs --no-mac-metadata)
    export COPYFILE_DISABLE=1
else
    TAR_OWN=(--owner=0 --group=0)
fi
( cd "${STAGE}" && tar "${TAR_OWN[@]}" -cf - "${CHANGED[@]}" ) | dev "cd / && tar -xf - && sync; ${CMD} true"
echo "[push] done (restarted: ${WHAT:-nothing}). UI log: ssh root@${IP} tail -f /var/log/pocketos-ui.log"
[ "${#BUILT[@]}" -gt 0 ] && echo "[push] built: ${BUILT[*]}"
exit 0
