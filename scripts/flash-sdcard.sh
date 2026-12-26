#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
. "${ROOT_DIR}/scripts/device-env.sh"   # DEVICE=<folder in devices/>
IMG_PATH="${IMG_PATH:-${OUT_DIR}/images/pocketos-${DEVICE}.img}"
OS="$(uname -s)"
DEV=""
[ "${OS}" = "Linux" ] && DEV="/dev/sda"   # macOS: no default, name the card's /dev/diskN
DO_BUILD=0
DO_FAST=0
ASSUME_YES=0

usage() {
    cat <<'EOF'
Usage: ./scripts/flash-sdcard.sh [--build] [--fast] [--yes] [DEVICE]

Builds (optional) and safely flashes PocketOS to an SD card.
DEVICE: Linux /dev/sdX (default /dev/sda); macOS /dev/diskN (required; run
without it to list removable disks, built-in SD reader included; written
through the faster /dev/rdiskN).

Options:
  --build    Run ./scripts/build-image.sh before flashing
  --fast     Fast incremental rebuild of PocketOS packages only, then flash
  --yes      Skip the interactive confirmation prompt
  -h, --help Show this help message
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --build) DO_BUILD=1; shift ;;
        --fast)  DO_BUILD=1; DO_FAST=1; shift ;;
        --yes)   ASSUME_YES=1; shift ;;
        -h|--help) usage; exit 0 ;;
        /dev/*)  DEV="$1"; shift ;;
        *) echo "[PocketOS] Unknown argument: $1" >&2; usage; exit 1 ;;
    esac
done

if [ -z "${DEV}" ]; then
    echo "[PocketOS] ERROR: name the SD card, e.g. ./scripts/flash-sdcard.sh /dev/disk4. Removable disks:" >&2
    # Not `diskutil list external`: the built-in SD reader reports Internal=true.
    for d in $(diskutil list physical | awk '/^\/dev\/disk/{print $1}'); do
        rm="$(diskutil info -plist "${d}" | plutil -extract RemovableMedia raw -o - - 2>/dev/null || true)"
        [ "${rm}" = "true" ] && diskutil list "${d}" >&2
    done
    exit 1
fi

if [ "${DO_BUILD}" = "1" ] || [ ! -f "${IMG_PATH}" ]; then
    if [ "${DO_BUILD}" = "0" ]; then
        echo "[PocketOS] Image not found at ${IMG_PATH} — building first..."
    fi
    if [ "${DO_FAST}" = "1" ]; then
        "${ROOT_DIR}/scripts/build-image.sh" --fast
    else
        "${ROOT_DIR}/scripts/build-image.sh"
    fi
fi

if [ ! -f "${IMG_PATH}" ]; then
    echo "[PocketOS] ERROR: image not found: ${IMG_PATH}" >&2
    exit 1
fi

OUT_DEV="${DEV}"   # what dd writes to
if [ "${OS}" = "Darwin" ]; then
    DEV="${DEV/#\/dev\/rdisk//dev/disk}"
    OUT_DEV="${DEV/#\/dev\/disk//dev/rdisk}"
fi

if [ ! -b "${DEV}" ]; then
    echo "[PocketOS] ERROR: ${DEV} is not a block device. Insert the SD card and check 'lsblk' (macOS: 'diskutil list')." >&2
    exit 1
fi

if [ "${OS}" = "Darwin" ]; then
    dkey() { diskutil info -plist "$1" | plutil -extract "$2" raw -o - - 2>/dev/null || true; }
    if [ "$(dkey "${DEV}" WholeDisk)" != "true" ]; then
        echo "[PocketOS] ERROR: ${DEV} is a partition, expected a whole disk (e.g. /dev/disk4, not /dev/disk4s1)." >&2
        exit 1
    fi
    # Safety checks: never flash a disk image/APFS container, an internal fixed
    # disk, or the disk macOS booted from.
    if [ "$(dkey "${DEV}" VirtualOrPhysical)" = "Virtual" ] || [ "$(dkey "${DEV}" BusProtocol)" = "Disk Image" ]; then
        echo "[PocketOS] ABORT: ${DEV} is a virtual disk (disk image or APFS container), not an SD card." >&2
        exit 1
    fi
    IS_RM=0
    [ "$(dkey "${DEV}" RemovableMedia)" = "true" ] && IS_RM=1
    if [ "$(dkey "${DEV}" Internal)" = "true" ] && [ "${IS_RM}" != "1" ]; then
        echo "[PocketOS] ABORT: ${DEV} is an internal fixed disk!" >&2
        exit 1
    fi
    BOOT_STORE="$(diskutil info -plist / | plutil -extract APFSPhysicalStores.0.APFSPhysicalStore raw -o - - 2>/dev/null || true)"
    BOOT_STORE="${BOOT_STORE:-$(dkey / ParentWholeDisk)}"
    if [ -n "${BOOT_STORE}" ] && [ "/dev/${BOOT_STORE%s[0-9]*}" = "${DEV}" ]; then
        echo "[PocketOS] ABORT: ${DEV} holds the running macOS system!" >&2
        exit 1
    fi
else
    DEV_TYPE="$(lsblk -dn -o TYPE "${DEV}" 2>/dev/null | head -n1 | tr -d '[:space:]')"
    if [ "${DEV_TYPE}" != "disk" ]; then
        echo "[PocketOS] ERROR: ${DEV} is type '${DEV_TYPE}', expected whole 'disk' (e.g. /dev/sda, not /dev/sda1)." >&2
        exit 1
    fi

    # Safety check: never flash a disk containing /, /boot, or /home
    MOUNTED_CRITICAL="$(lsblk -rn -o MOUNTPOINT "${DEV}" | grep -E '^(/|/boot|/home)$' || true)"
    if [ -n "${MOUNTED_CRITICAL}" ]; then
        echo "[PocketOS] ABORT: ${DEV} contains a critical host mount (${MOUNTED_CRITICAL})!" >&2
        exit 1
    fi

    IS_RM="$(lsblk -dn -o RM "${DEV}" 2>/dev/null | head -n1 | tr -d '[:space:]')"
fi
IMG_SIZE="$(du -h "${IMG_PATH}" | cut -f1)"

show_disk() {
    if [ "${OS}" = "Darwin" ]; then diskutil list "${DEV}"
    else lsblk -o "$1" "${DEV}"; fi
}

echo "================================================================"
echo "  PocketOS SD Card Flasher (TrimUI Brick Pro)"
echo "================================================================"
echo "  Image : ${IMG_PATH} (${IMG_SIZE})"
echo "  Target: ${DEV}"
echo "----------------------------------------------------------------"
show_disk NAME,SIZE,MODEL,TRAN,RM,MOUNTPOINTS
[ "${OS}" = "Darwin" ] && echo "  Media : $(dkey "${DEV}" MediaName) ($(dkey "${DEV}" BusProtocol))"
echo "----------------------------------------------------------------"
if [ "${IS_RM}" != "1" ]; then
    echo "  WARNING: ${DEV} is NOT flagged as removable (RM=${IS_RM})!"
fi

if [ "${ASSUME_YES}" != "1" ]; then
    echo "  ALL DATA ON ${DEV} WILL BE PERMANENTLY ERASED."
    read -r -p "  Type FLASH to continue: " CONFIRM
    if [ "${CONFIRM}" != "FLASH" ]; then
        echo "[PocketOS] Aborted."
        exit 1
    fi
fi

echo "[PocketOS] Unmounting any mounted partitions on ${DEV}..."
if [ "${OS}" = "Darwin" ]; then
    diskutil unmountDisk "${DEV}"
else
    while read -r part mp; do
        if [ -n "${mp}" ]; then
            echo "  umount /dev/${part} (${mp})"
            sudo umount "/dev/${part}"
        fi
    done < <(lsblk -rn -o NAME,MOUNTPOINT "${DEV}")
fi

echo "[PocketOS] Flashing ${IMG_PATH} -> ${OUT_DEV}..."
sudo dd if="${IMG_PATH}" of="${OUT_DEV}" bs=4M status=progress conv=fsync
sudo sync
if command -v partprobe >/dev/null 2>&1; then
    sudo partprobe "${DEV}" || true
fi

echo ""
echo "[PocketOS] Flash complete! Resulting layout on ${DEV}:"
show_disk NAME,SIZE,FSTYPE,LABEL,PARTLABEL
echo ""
if [ "${OS}" = "Darwin" ]; then
    echo "[PocketOS] Eject with 'diskutil eject ${DEV}', insert into TrimUI Brick Pro SD1 slot, and power on."
else
    echo "[PocketOS] Safely eject ${DEV}, insert into TrimUI Brick Pro SD1 slot, and power on."
fi
