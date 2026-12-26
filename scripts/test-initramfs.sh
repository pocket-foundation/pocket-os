#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Host test for the PocketOS initramfs (/rdinit), no device and no root needed.
#
# Builds the real ramdisk.img (scripts/mk-initramfs.py) plus a test copy that adds
# /etc/pocket-initrd-test, extracts it per case, and runs the real /rdinit with the
# real target busybox (aarch64, through qemu-aarch64-static binfmt) inside
# `unshare -rm chroot`. The hooks replace only the parts that need a kernel:
# devtmpfs/proc/sys mounts, the watchdog, block-device checks (regular files
# /dev/mmcblk0pN), mounts (bind mounts of fake/pN directories) and switch_root.
# Slot choice, pocket-slot / pocket-boot-try / fallback handling and logging run
# unmodified. Also checks S99zpocket-bootok and pocket-update's trial marker.
#
# Usage: scripts/test-initramfs.sh [work_dir]   (needs output/target from a build)
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# unshare + chroot are Linux-only: on macOS run inside the arm64 build container
# (created by scripts/build-image.sh), where the aarch64 busybox runs natively.
if [ "$(uname -s)" != "Linux" ]; then
    CLI="$(command -v podman || command -v /opt/podman/bin/podman || command -v docker || true)"
    [ -n "${CLI}" ] && "${CLI}" container inspect pocketos-builder-ctr >/dev/null 2>&1 || {
        echo "needs Linux or the pocketos-builder-ctr container (run scripts/build-image.sh once)" >&2; exit 1; }
    "${CLI}" start pocketos-builder-ctr >/dev/null
    exec "${CLI}" exec -i pocketos-builder-ctr /workspace/scripts/test-initramfs.sh "$@"
fi
TARGET="${ROOT_DIR}/output/target"
OVERLAY="${ROOT_DIR}/os/board/common/rootfs-overlay"
WORK="${1:-$(mktemp -d)}"
mkdir -p "${WORK}"
QEMU="$(command -v qemu-aarch64-static || true)"
[ -x "${TARGET}/bin/busybox" ] || { echo "no ${TARGET}/bin/busybox: build first" >&2; exit 1; }
# aarch64 hosts run the target busybox natively; others need qemu-user binfmt.
[ -n "${QEMU}" ] || [ "$(uname -m)" = "aarch64" ] || { echo "qemu-aarch64-static not found" >&2; exit 1; }
EMU=(env); [ -z "${QEMU}" ] || EMU=("${QEMU}" -L "${TARGET}")

cat > "${WORK}/hooks.sh" <<'EOF'
# Test hooks: sourced by /rdinit only when /etc/pocket-initrd-test exists.
early_mounts() { mkdir -p /proc /sys /dev /tmp; }
start_watchdog() { log "test: watchdog skipped"; }
is_blk() { [ -e "$1" ]; }
nap() { :; }
sleep() { echo "RESULT stuck"; exit 0; }
mount_fs() {
    src="/fake/${3##*/}"
    [ -d "$src" ] || return 1
    mount --bind "$src" "$4"
}
do_switch_root() {
    echo "RESULT booted=$(cat "$NEWROOT/id")"
    while read -r l; do echo "HANDOFF $l"; done < "$HANDOFF/slot"
    exit 0
}
EOF

python3 -I "${ROOT_DIR}/scripts/mk-initramfs.py" "${TARGET}" \
    "${ROOT_DIR}/os/board/tui-brick-pro/initramfs" "${WORK}/ramdisk.img" >/dev/null
python3 -I "${ROOT_DIR}/scripts/mk-initramfs.py" "${TARGET}" \
    "${ROOT_DIR}/os/board/tui-brick-pro/initramfs" "${WORK}/ramdisk-test.img" \
    --extra "${WORK}/hooks.sh:/etc/pocket-initrd-test" >/dev/null
if gzip -dc "${WORK}/ramdisk.img" | cpio -it 2>/dev/null | grep -q pocket-initrd-test; then
    echo "FAIL: production ramdisk contains the test hooks" >&2; exit 1
fi

PASS=0
FAIL=0
T=""
P4=""

# new_case <name>: fresh tree; p4/p5/p6 present, slot a, p5/p6 bootable
new_case() {
    T="${WORK}/case-$1"
    rm -rf "${T}"
    mkdir -p "${T}"
    (cd "${T}" && gzip -dc "${WORK}/ramdisk-test.img" | cpio -idm --quiet 2>/dev/null || true)
    mkdir -p "${T}/fake/mmcblk0p4" "${T}/dev"
    for p in 5 6; do
        mkdir -p "${T}/fake/mmcblk0p${p}/sbin"
        ln -s ../bin/busybox "${T}/fake/mmcblk0p${p}/sbin/init"
        echo "p${p}" > "${T}/fake/mmcblk0p${p}/id"
        mkdir -p "${T}/fake/mmcblk0p${p}/etc/init.d"
        : > "${T}/fake/mmcblk0p${p}/etc/init.d/S99zpocket-bootok"
    done
    for p in 4 5 6; do : > "${T}/dev/mmcblk0p${p}"; done
    P4="${T}/fake/mmcblk0p4"
    printf 'a\n' > "${P4}/pocket-slot"
    CUR="$1"
}

boot() {
    rm -rf "${T}/dev/.pocketos" "${T}/tmp/initramfs.log"
    OUT=$(unshare -rm chroot "${T}" /bin/sh /rdinit 2>&1 || true)
}

check() {   # check <description> <condition...>
    local d="$1"; shift
    if "$@"; then PASS=$((PASS + 1)); echo "ok   ${CUR}: ${d}"
    else FAIL=$((FAIL + 1)); echo "FAIL ${CUR}: ${d}"; echo "${OUT}" | sed 's/^/     | /'; fi
}
booted() { grep -qx "RESULT booted=$1" <<<"${OUT}"; }
slotfile() { [ "$(tr -d '\n' < "${P4}/pocket-slot")" = "$1" ]; }
tries() { [ "$(tr -d '\n' < "${P4}/pocket-boot-try" 2>/dev/null)" = "$1" ]; }
no_tries() { [ ! -e "${P4}/pocket-boot-try" ]; }
fallback() { [ -f "${P4}/pocket-boot-fallback" ]; }
no_fallback() { [ ! -e "${P4}/pocket-boot-fallback" ]; }
logged() { grep -q "$1" "${P4}/pocketos-boot.log"; }

new_case slot-a; boot
check "boots p5" booted p5
check "pocket-slot unchanged" slotfile a
check "no counter created" no_tries
check "log written to p4" logged "booting slot a"
check "handoff for S05" grep -q "HANDOFF slot=a" <<<"${OUT}"

new_case slot-b; printf 'b\n' > "${P4}/pocket-slot"; boot
check "boots p6" booted p6
check "pocket-slot unchanged" slotfile b

new_case slot-b-crlf; printf 'b\r\n' > "${P4}/pocket-slot"; boot
check "CRLF slot file boots p6" booted p6

new_case missing-p6; printf 'b\n' > "${P4}/pocket-slot"; rm "${T}/dev/mmcblk0p6"; boot
check "falls back to p5" booted p5
check "confirmed slot b kept in pocket-slot" slotfile b

new_case missing-p6-trial; printf 'b\n' > "${P4}/pocket-slot"; printf '0\n' > "${P4}/pocket-boot-try"
rm "${T}/dev/mmcblk0p6"; boot
check "falls back to p5" booted p5
check "pocket-slot rewritten to a" slotfile a
check "counter removed" no_tries
check "fallback marker written" fallback

new_case empty-slot-b-trial; printf 'b\n' > "${P4}/pocket-slot"; printf '0\n' > "${P4}/pocket-boot-try"
rm "${T}/fake/mmcblk0p6/sbin/init"; boot
check "slot without /sbin/init skipped" booted p5
check "pocket-slot rewritten to a" slotfile a

new_case unmountable-p6; printf 'b\n' > "${P4}/pocket-slot"; rm -rf "${T}/fake/mmcblk0p6"; boot
check "mount failure falls back to p5" booted p5

new_case corrupt-slot; printf 'zz\001garbage' > "${P4}/pocket-slot"; boot
check "boots p5" booted p5
check "pocket-slot rewritten to a" slotfile a
check "logged" logged "pocket-slot unreadable"

new_case empty-slot; : > "${P4}/pocket-slot"; boot
check "empty pocket-slot boots p5" booted p5

new_case no-slot-file; rm "${P4}/pocket-slot"; boot
check "missing pocket-slot boots p5" booted p5

new_case no-p4; rm "${T}/dev/mmcblk0p4"; printf 'b\n' > "${P4}/pocket-slot"; boot
check "no p4 boots p5" booted p5
check "handoff still written" grep -q "HANDOFF slot=a" <<<"${OUT}"

new_case unmountable-p4; rm -rf "${T}/fake/mmcblk0p4"; boot
check "unmountable p4 boots p5" booted p5

new_case missing-p5; rm "${T}/dev/mmcblk0p5"; boot
check "no p5 boots p6 once" booted p6
check "pocket-slot unchanged" slotfile a

new_case nothing-bootable; rm "${T}/dev/mmcblk0p5" "${T}/dev/mmcblk0p6"; boot
check "keeps retrying p5 (no panic, no shell)" grep -qx "RESULT stuck" <<<"${OUT}"

new_case trial-counter; printf 'b\n' > "${P4}/pocket-slot"; printf '0\n' > "${P4}/pocket-boot-try"
boot; check "trial boot 1 runs p6" booted p6; check "counter 1" tries 1
boot; check "trial boot 2 runs p6" booted p6; check "counter 2" tries 2
boot; check "trial boot 3 runs p6" booted p6; check "counter 3" tries 3
check "no fallback yet" no_fallback
boot; check "4th boot falls back to p5" booted p5
check "pocket-slot rewritten to a" slotfile a
check "counter removed" no_tries
check "fallback marker" grep -q "from=b to=a tries=3" "${P4}/pocket-boot-fallback"
check "decision logged" logged "falling back to slot a"
boot; check "next boot stays on p5" booted p5

new_case trial-old-system; printf 'b\n' > "${P4}/pocket-slot"; printf '0\n' > "${P4}/pocket-boot-try"
rm "${T}/fake/mmcblk0p6/etc/init.d/S99zpocket-bootok"; boot
check "slot without S99zpocket-bootok boots p6" booted p6
check "its trial is switched off" no_tries
check "pocket-slot kept b" slotfile b

new_case trial-garbage; printf 'b\n' > "${P4}/pocket-slot"; printf 'x!\n' > "${P4}/pocket-boot-try"; boot
check "unreadable counter falls back" booted p5
check "pocket-slot rewritten to a" slotfile a

new_case trial-success; printf 'b\n' > "${P4}/pocket-slot"; printf '0\n' > "${P4}/pocket-boot-try"; boot
check "trial boot runs p6" booted p6
# S99zpocket-bootok with the image's busybox: pidof is a stub that keeps one pid.
mkdir -p "${T}/stub"
printf '#!/bin/sh\necho 4242\n' > "${T}/stub/pidof"; chmod +x "${T}/stub/pidof"
mkdir -p "${T}/run"; echo 4242 > "${T}/run/ui-ready"   # written by the UI's main loop
OUT=$(PATH="${T}/stub:${PATH}" POCKET_BOOT="${P4}" POCKET_RUN="${T}/run" POCKET_BOOTOK_STEP=0 \
    POCKET_BOOTOK_FOREGROUND=1 "${EMU[@]}" "${TARGET}/bin/busybox" sh \
    "${OVERLAY}/etc/init.d/S99zpocket-bootok" start 2>&1 || true)
check "S99zpocket-bootok cleared the counter" no_tries
check "boot-ok recorded" test -f "${T}/run/boot-ok"
boot; check "next boot runs p6 untracked" booted p6
check "no counter after success" no_tries

new_case bootok-crashloop; printf '0\n' > "${P4}/pocket-boot-try"
printf '#!/bin/sh\nn=$(cat "$0.n" 2>/dev/null || echo 0); echo $((n+1)) > "$0.n"; echo $((n+100))\n' > "${T}/pidof"
chmod +x "${T}/pidof"; mkdir -p "${T}/stub"; mv "${T}/pidof" "${T}/stub/pidof"
OUT=$(PATH="${T}/stub:${PATH}" POCKET_BOOT="${P4}" POCKET_RUN="${T}/run" POCKET_BOOTOK_STEP=0 \
    POCKET_BOOTOK_LIMIT=60 POCKET_BOOTOK_FOREGROUND=1 "${EMU[@]}" "${TARGET}/bin/busybox" sh \
    "${OVERLAY}/etc/init.d/S99zpocket-bootok" start 2>&1 || true)
check "restarting UI never marks success" tries 0

new_case bootok-idle; OUT=$(POCKET_BOOT="${P4}" POCKET_RUN="${T}/run" POCKET_BOOTOK_FOREGROUND=1 \
    "${EMU[@]}" "${TARGET}/bin/busybox" sh "${OVERLAY}/etc/init.d/S99zpocket-bootok" start 2>&1 || true)
check "no counter: returns at once, nothing written" test ! -e "${T}/run/boot-ok"

# pocket-update apply/switch start a trial (counter before slot flip)
new_case update-switch; mkdir -p "${T}/run" "${T}/data"
OUT=$(POCKET_BOOT="${P4}" POCKET_RUN="${T}/run" POCKET_DATA="${T}/data" POCKET_SLOT=a \
    "${EMU[@]}" "${TARGET}/bin/busybox" sh \
    "${OVERLAY}/usr/libexec/pocketos/pocket-update" switch b 2>&1 || true)
check "switch b flips pocket-slot" slotfile b
check "switch b starts a trial" tries 0
boot; check "then initramfs boots p6 on trial" booted p6

echo "initramfs tests: ${PASS} passed, ${FAIL} failed (work dir ${WORK})"
[ "${FAIL}" -eq 0 ]
