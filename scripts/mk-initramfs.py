#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Build the PocketOS initramfs (ramdisk.img) for the TrimUI Brick Pro.

Contents: the target's own busybox (output/target/bin/busybox) plus the shared
libraries it needs, applet symlinks, /dev/console, and /rdinit from
os/board/tui-brick-pro/initramfs/ (with /init -> rdinit). Nothing is executed:
libraries come from the ELF DT_NEEDED / PT_INTERP entries, applets from the
busybox symlinks Buildroot installed. Output: gzip'd newc cpio, reproducible
(fixed mtime, uid/gid 0).

Usage: mk-initramfs.py <target_dir> <initramfs_src_dir> <out.img> [--extra SRC:DEST ...]
"""
import gzip
import io
import os
import stat
import struct
import sys
from pathlib import Path

MTIME = 1735689600  # fixed timestamp for reproducible images (2025-01-01)

# Applets /rdinit uses (plus a few for a serial console). Each must be a busybox
# symlink in the target, or the build fails (better than a dead boot).
APPLETS = [
    "sh", "ash", "cat", "cp", "echo", "head", "ls", "mdev", "mkdir", "mount",
    "mv", "printf", "rm", "sleep", "switch_root", "sync", "test", "tr",
    "umount", "usleep", "watchdog", "dmesg",
]

DIRS = ["bin", "dev", "etc", "lib", "proc", "sys", "tmp", "newroot", "bootfs"]


def elf_deps(path: Path):
    """Return (interp, [needed sonames]) of a 64-bit little-endian ELF."""
    data = path.read_bytes()
    if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        raise ValueError(f"{path}: not a 64-bit LE ELF")
    phoff, = struct.unpack_from("<Q", data, 0x20)
    phentsize, phnum = struct.unpack_from("<HH", data, 0x36)
    interp, dyn, loads = None, None, []
    for i in range(phnum):
        p_type, _flags, p_off, p_vaddr, _pa, p_filesz, _memsz, _al = struct.unpack_from(
            "<IIQQQQQQ", data, phoff + i * phentsize)
        if p_type == 3:
            interp = data[p_off:p_off + p_filesz].rstrip(b"\0").decode()
        elif p_type == 2:
            dyn = (p_off, p_filesz)
        elif p_type == 1:
            loads.append((p_vaddr, p_off, p_filesz))
    needed, strtab = [], None
    if dyn:
        off, size = dyn
        for j in range(0, size, 16):
            tag, val = struct.unpack_from("<qQ", data, off + j)
            if tag == 0:
                break
            if tag == 1:
                needed.append(val)
            elif tag == 5:
                strtab = val
    names = []
    if needed:
        stroff = next(o + (strtab - va) for va, o, sz in loads if va <= strtab < va + sz)
        for n in needed:
            end = data.index(b"\0", stroff + n)
            names.append(data[stroff + n:end].decode())
    return interp, names


def find_lib(target: Path, name: str) -> Path:
    for d in ("lib", "lib64", "usr/lib", "usr/lib64"):
        p = target / d / name
        if p.exists():
            return p
    raise FileNotFoundError(f"library {name} not found in {target}")


class Cpio:
    def __init__(self):
        self.buf = io.BytesIO()
        self.ino = 1000
        self.names = set()

    def _entry(self, name, mode, data=b"", rdev=(0, 0)):
        if name in self.names:
            return
        self.names.add(name)
        self.ino += 1
        nb = name.encode() + b"\0"
        hdr = "070701" + "".join(f"{v:08x}" for v in (
            self.ino, mode, 0, 0, 1, MTIME, len(data), 0, 0, rdev[0], rdev[1], len(nb), 0))
        self.buf.write(hdr.encode() + nb)
        self.buf.write(b"\0" * ((4 - (110 + len(nb)) % 4) % 4))
        self.buf.write(data)
        self.buf.write(b"\0" * ((4 - len(data) % 4) % 4))

    def dir(self, name):
        parts = name.split("/")
        for i in range(1, len(parts) + 1):
            self._entry("/".join(parts[:i]), stat.S_IFDIR | 0o755)

    def file(self, name, data, mode=0o755):
        if "/" in name:
            self.dir(os.path.dirname(name))
        self._entry(name, stat.S_IFREG | mode, data)

    def link(self, name, target):
        self._entry(name, stat.S_IFLNK | 0o777, target.encode())

    def chardev(self, name, major, minor, mode=0o600):
        self._entry(name, stat.S_IFCHR | mode, rdev=(major, minor))

    def finish(self) -> bytes:
        self._entry("TRAILER!!!", 0)
        self.buf.write(b"\0" * ((512 - self.buf.tell() % 512) % 512))
        return self.buf.getvalue()


def main(argv):
    extras = []
    while "--extra" in argv:
        i = argv.index("--extra")
        extras.append(argv[i + 1].split(":", 1))
        del argv[i:i + 2]
    if len(argv) != 4:
        print(__doc__, file=sys.stderr)
        return 1
    target, src, out = Path(argv[1]), Path(argv[2]), Path(argv[3])

    bb = target / "bin" / "busybox"
    c = Cpio()
    for d in DIRS:
        c.dir(d)
    c.chardev("dev/console", 5, 1)
    c.chardev("dev/null", 1, 3, 0o666)
    c.file("bin/busybox", bb.read_bytes())

    # Shared libraries, transitively (glibc: ld-linux, libc, maybe libm/libresolv).
    interp, todo = elf_deps(bb)
    seen = set()
    if interp:
        ip = target / interp.lstrip("/")
        c.file(interp.lstrip("/"), ip.resolve().read_bytes())
        seen.add(Path(interp).name)
    while todo:
        name = todo.pop()
        if name in seen:
            continue
        seen.add(name)
        lp = find_lib(target, name)
        c.file(f"lib/{name}", lp.resolve().read_bytes())
        todo.extend(elf_deps(lp.resolve())[1])
    if (target / "lib64").is_symlink():
        c.link("lib64", "lib")

    # Applets: only ones Buildroot linked to busybox in this target.
    have = {}
    for d in ("bin", "sbin", "usr/bin", "usr/sbin"):
        for p in (target / d).glob("*"):
            if p.is_symlink() and os.readlink(p).endswith("busybox"):
                have[p.name] = p
    missing = [a for a in APPLETS if a not in have and a not in ("sh", "echo", "printf", "test")]
    if missing:
        print(f"[PocketOS] ERROR: busybox lacks applets: {' '.join(missing)}", file=sys.stderr)
        return 1
    for a in APPLETS:
        c.link(f"bin/{a}", "busybox")
    c.link("sbin", "bin")
    c.link("usr", ".")

    c.file("rdinit", (src / "rdinit").read_bytes(), 0o755)
    c.link("init", "rdinit")
    for s, d in extras:
        c.file(d.lstrip("/"), Path(s).read_bytes(), 0o644)

    raw = c.finish()
    gz = io.BytesIO()
    with gzip.GzipFile(filename="", mode="wb", fileobj=gz, mtime=0, compresslevel=9) as f:
        f.write(raw)
    out.write_bytes(gz.getvalue())
    print(f"[PocketOS] Wrote {out} ({len(gz.getvalue())} bytes gzip, {len(raw)} bytes cpio, "
          f"libs: {' '.join(sorted(seen))})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
