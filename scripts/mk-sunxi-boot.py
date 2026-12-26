#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Generate Allwinner A133P Android v0 boot.img and CRC32-signed U-Boot env.img."""
import hashlib
import struct
import sys
import zlib
from pathlib import Path

PAGE_SIZE = 2048
ENV_SIZE = 131072  # 128 KiB (matches TrimUI A133P env partition)
BOOT_PART_SIZE = 15360 * 1024  # p1 in os/board/tui-brick-pro/genimage.cfg

KERNEL_ADDR = 0x40080000
RAMDISK_ADDR = 0x42000000
SECOND_ADDR = 0x40F00000
TAGS_ADDR = 0x40000100


def pad(data: bytes, align: int) -> bytes:
    rem = len(data) % align
    return data if rem == 0 else data + b"\x00" * (align - rem)


def make_boot_img(kernel_path: Path, ramdisk_path: Path, out_path: Path) -> None:
    kernel = kernel_path.read_bytes()
    ramdisk = ramdisk_path.read_bytes()

    sha = hashlib.sha1()
    sha.update(kernel)
    sha.update(struct.pack("<I", len(kernel)))
    sha.update(ramdisk)
    sha.update(struct.pack("<I", len(ramdisk)))
    sha.update(b"")
    sha.update(struct.pack("<I", 0))
    boot_id = sha.digest().ljust(32, b"\x00")

    # Android boot image v0 header (matches MustardOS TUI-BRICK-PRO boot.img)
    cmdline = b"console=ttyS0,115200 root=/dev/mmcblk0p5 rootwait init=/sbin/init"
    hdr = struct.pack(
        "<8s10I16s512s32s",
        b"ANDROID!",
        len(kernel),
        KERNEL_ADDR,
        len(ramdisk),
        RAMDISK_ADDR,
        0,
        SECOND_ADDR,
        TAGS_ADDR,
        PAGE_SIZE,
        0,
        0,
        b"sun50i_arm64".ljust(16, b"\x00"),
        cmdline.ljust(512, b"\x00"),
        boot_id,
    )
    img = pad(hdr, PAGE_SIZE) + pad(kernel, PAGE_SIZE) + pad(ramdisk, PAGE_SIZE)
    if len(img) > BOOT_PART_SIZE:
        raise ValueError(f"boot.img is {len(img)} bytes, p1 holds {BOOT_PART_SIZE}")
    out_path.write_bytes(img)
    print(f"[PocketOS] Wrote {out_path} ({len(img)} bytes, kernel={len(kernel)}, ramdisk={len(ramdisk)})")


def make_env_img(out_path: Path, mmc_root: str = "/dev/mmcblk0p5") -> None:
    entries = [
        "bootdelay=0",
        "bootcmd=run setargs_nand boot_normal",
        "earlyprintk=",
        "initcall_debug=0",
        "console=ttyS0,115200",
        "nand_root=/dev/nandd",
        f"mmc_root={mmc_root}",
        "boot_partition=boot",
        "root_partition=rootfs",
        "init=/sbin/init",
        "rdinit=/rdinit",
        "loglevel=4",  # quiet console: heavy ttyS0 output can starve I2C and panic (see docs/brick-pro-reference-audit.md)
        "cma=64M",
        "setargs_nand=setenv bootargs console=${console} root=${nand_root} rootwait init=${init} rdinit=${rdinit} loglevel=${loglevel} earlyprintk=${earlyprintk} initcall_debug=${initcall_debug} partitions=${partitions} cma=${cma} gpt=1",
        "setargs_mmc=setenv bootargs console=${console} root=${mmc_root} rootwait init=${init} rdinit=${rdinit} loglevel=${loglevel} earlyprintk=${earlyprintk} initcall_debug=${initcall_debug} partitions=${partitions} cma=${cma} gpt=1",
        "boot_normal=sunxi_flash read 45000000 ${boot_partition};bootm 45000000",
        "boot_recovery=sunxi_flash read 45000000 recovery;bootm 45000000",
        "boot_fastboot=fastboot",
    ]
    payload = ("\x00".join(entries) + "\x00\x00").encode("ascii")
    # Redundant U-Boot env (CONFIG_SYS_REDUNDAND_ENVIRONMENT): 4-byte CRC32 + 1-byte flag (0x01) + body
    data_len = ENV_SIZE - 5
    if len(payload) > data_len:
        raise ValueError("env payload exceeds 128 KiB")
    body = payload.ljust(data_len, b"\x00")
    crc = zlib.crc32(body) & 0xFFFFFFFF
    out_path.write_bytes(struct.pack("<IB", crc, 0x01) + body)
    print(f"[PocketOS] Wrote {out_path} ({ENV_SIZE} bytes, redund crc32=0x{crc:08x}, root={mmc_root})")


def main() -> int:
    if len(sys.argv) != 5:
        print(f"Usage: {sys.argv[0]} <kernel.bin> <ramdisk.img> <out_boot.img> <out_env.img>", file=sys.stderr)
        return 1
    make_boot_img(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]))
    make_env_img(Path(sys.argv[4]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
