#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Puts PocketOS on a microSD card, on macOS and Linux:
#
#   curl -fsSL https://raw.githubusercontent.com/pocket-foundation/pocket-os/main/install.sh | bash
#
# It shows the cards it found, you pick one and type ERASE, it downloads the newest
# release and compares its SHA-256, and only then asks for your password to write.
# Only removable cards are ever offered: never a built-in disk, never the disk this
# computer runs from. Nothing is installed on the computer.
set -euo pipefail

BASE="${POCKETOS_URL:-https://github.com/pocket-foundation/pocket-os/releases/latest/download}"
MODEL="tui-brick-pro"
MIN_BYTES=7000000000      # the smallest "8 GB" cards
OS="$(uname -s)"
WORK=""

say()  { printf '%s\n' "$*"; }
die()  { printf '\n%s\n' "PocketOS: $*" >&2; exit 1; }
ask()  { printf '%s' "$1" > /dev/tty; IFS= read -r REPLY < /dev/tty || die "stopped, nothing was written"; }
gb()   { awk -v b="$1" 'BEGIN { printf "%.0f GB", b / 1e9 }'; }
sha()  { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
clean() { [ -z "$WORK" ] || rm -rf "$WORK"; }

# ---- the cards: one line each, "device <tab> bytes <tab> name" ----

mac_key() { diskutil info -plist "$1" 2>/dev/null | plutil -extract "$2" raw -o - - 2>/dev/null || true; }

cards_mac() {
    local d boot
    boot="$(mac_key / APFSPhysicalStores.0.APFSPhysicalStore)"   # the real disk under the system's APFS container
    boot="${boot:-$(mac_key / ParentWholeDisk)}"; boot="$(printf '%s' "$boot" | sed 's/s[0-9]*$//')"
    for d in $(diskutil list physical | awk '/^\/dev\/disk/ { print $1 }'); do
        [ "$(mac_key "$d" WholeDisk)" = "true" ] || continue
        [ "$(mac_key "$d" RemovableMedia)" = "true" ] || continue
        [ "$(mac_key "$d" VirtualOrPhysical)" != "Virtual" ] || continue
        [ "$(mac_key "$d" BusProtocol)" != "Disk Image" ] || continue
        [ "$d" != "/dev/$boot" ] || continue
        printf '%s\t%s\t%s\n' "$d" "$(mac_key "$d" TotalSize)" "$(mac_key "$d" MediaName)"
    done
}

cards_linux() {
    local n size rm tran model
    for n in $(lsblk -dnr -o NAME,TYPE | awk '$2 == "disk" { print $1 }'); do
        size="$(lsblk -dnrb -o SIZE "/dev/$n" | tr -dc '0-9')"
        rm="$(lsblk -dnr -o RM "/dev/$n" | tr -dc '0-9')"
        tran="$(lsblk -dnr -o TRAN "/dev/$n" | tr -d '[:space:]')"
        model="$(lsblk -dn -o MODEL "/dev/$n" | sed 's/^ *//; s/ *$//')"
        case "$n" in
            mmcblk*) [ "$(cat "${POCKETOS_SYS:-/sys}/block/$n/device/type" 2>/dev/null)" = "SD" ] || continue   # not built-in eMMC
                     model="SD card" ;;
            *)       [ "$rm" = 1 ] && [ "$tran" = "usb" ] || continue ;;
        esac
        # Anything this computer itself uses, also inside LVM or an encrypted disk.
        if lsblk -nr -o MOUNTPOINT "/dev/$n" | grep -qE '^(/|/boot.*|/home|/usr|/var|/nix.*|/etc|\[SWAP\])$'; then continue; fi
        printf '/dev/%s\t%s\t%s\n' "$n" "$size" "$model"
    done
}

cards() { if [ "$OS" = "Darwin" ]; then cards_mac; else cards_linux; fi | awk -F '\t' -v min="$MIN_BYTES" '$2 + 0 >= min'; }

# ---- the steps ----

pick_card() {
    local list n i
    while :; do
        list="$(cards)"
        [ -n "$list" ] && break
        ask "No microSD card found. Put it in the card reader, then press Enter (or type q to stop): "
        [ "$REPLY" != q ] || die "stopped, nothing was written"
    done
    say ""; say "Which card should PocketOS go on?"; say ""
    printf '%s\n' "$list" | awk -F '\t' '{ printf "  %d)  %s   %.0f GB   %s\n", NR, $1, $2 / 1e9, $3 }'
    say ""
    n="$(printf '%s\n' "$list" | wc -l | tr -d ' ')"
    while :; do
        ask "Type its number (1 to $n), or q to stop: "
        case "$REPLY" in q|Q) die "stopped, nothing was written" ;; ''|*[!0-9]*) continue ;; esac
        i="$REPLY"; [ "${#i}" -le 3 ] && [ "$i" -ge 1 ] && [ "$i" -le "$n" ] && break
    done
    CARD="$(printf '%s\n' "$list" | sed -n "${i}p")"
    DEV="$(printf '%s' "$CARD" | cut -f1)"
    say ""
    say "EVERYTHING on this card will be erased:"
    say "  $DEV, $(gb "$(printf '%s' "$CARD" | cut -f2)"), $(printf '%s' "$CARD" | cut -f3)"
    if [ "$OS" = "Darwin" ]; then diskutil list "$DEV" | sed 's/^/  /'; else lsblk -o NAME,SIZE,FSTYPE,LABEL,MOUNTPOINT "$DEV" | sed 's/^/  /'; fi
    say ""
    ask "Type ERASE to go on: "
    [ "$REPLY" = "ERASE" ] || die "stopped, nothing was written"
}

download() {
    local want name
    WORK="$(mktemp -d "${TMPDIR:-/tmp}/pocketos.XXXXXX")"
    curl -fsSL "$BASE/SHA256SUMS" -o "$WORK/sums" || die "can't reach the download page. Check your internet connection and try again"
    name="$(awk '{ print $2 }' "$WORK/sums" | grep -E "^pocketos-${MODEL}-[0-9.]+\.img\.gz$" | head -n1 || true)"
    [ -n "$name" ] || die "the newest release has no image for this handheld"
    want="$(awk -v n="$name" '$2 == n { print $1 }' "$WORK/sums")"
    say ""; say "Downloading $name"
    curl -fL --retry 3 --progress-bar "$BASE/$name" -o "$WORK/image.gz" || die "the download stopped. Nothing was written, try again"
    [ "$(sha "$WORK/image.gz")" = "$want" ] || die "the download is damaged. Nothing was written, try again"
    say "Download checked."
}

write_card() {
    local out="$DEV" part
    # The card may have been swapped while the download ran.
    [ -n "$(cards | grep -xF "$CARD" || true)" ] || die "$DEV is not the same card any more. Nothing was written, start again"
    say ""; say "Writing needs your computer password (sudo). Nothing shows while you type it."
    sudo -v < /dev/tty || die "no permission to write. Nothing was written"
    if [ "$OS" = "Darwin" ]; then
        diskutil unmountDisk "$DEV" >/dev/null || die "$DEV is in use. Close the programs that use it and try again"
        out="/dev/r${DEV#/dev/}"
    else
        for part in $(lsblk -nr -o NAME,MOUNTPOINT "$DEV" | awk '$2 != "" { print $1 }'); do
            sudo umount "/dev/$part" || die "/dev/$part is in use. Close the programs that use it and try again"
        done
    fi
    say "Writing to $DEV. This takes a few minutes: leave the card in."
    if [ "$OS" = "Darwin" ]; then
        gunzip -c "$WORK/image.gz" | sudo dd of="$out" ibs=65536 obs=4194304 status=progress || die "writing failed. The card may be broken or locked: try again or use another card"
    else
        gunzip -c "$WORK/image.gz" | sudo dd of="$out" ibs=65536 obs=4194304 conv=fsync status=progress || die "writing failed. The card may be broken or locked: try again or use another card"
    fi
    sync
    if [ "$OS" = "Darwin" ]; then diskutil eject "$DEV" >/dev/null 2>&1 || true; else sudo eject "$DEV" >/dev/null 2>&1 || true; fi
}

main() {
    trap clean EXIT
    trap 'exit 130' INT TERM
    case "$OS" in
        Darwin) ;;
        Linux) if grep -qi microsoft /proc/version 2>/dev/null; then die "Linux inside Windows can't write cards. Use balenaEtcher in Windows: https://github.com/pocket-foundation/pocket-os#install"; fi
               command -v lsblk >/dev/null 2>&1 || die "lsblk is missing (package util-linux)" ;;
        *) die "this works on macOS and Linux. For Windows: https://github.com/pocket-foundation/pocket-os#install" ;;
    esac
    for c in curl gunzip awk sudo dd; do command -v "$c" >/dev/null 2>&1 || die "$c is missing on this computer"; done
    { : > /dev/tty; } 2>/dev/null || die "run this in a terminal: it has to ask you which card to use"
    say "PocketOS for the TrimUI Brick Pro"
    pick_card
    download
    write_card
    say ""
    say "Done. Take the card out, put it in the handheld while it is turned off, and turn it on."
    say "If your computer says the card can't be read, choose Eject: that is normal."
    say "The first start takes longer. Leave it on until the setup shows."
}

main "$@"   # last line: a download that broke off halfway runs nothing
