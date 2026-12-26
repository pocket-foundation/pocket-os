# SPDX-License-Identifier: AGPL-3.0-only
"""The cases of scripts/test-install.sh: the installer in a terminal of its own, with stand-ins for every disk tool."""
import gzip, hashlib, os, pty, select, shutil, stat, sys, time

D, SCRIPT = os.path.realpath(sys.argv[1]), os.path.abspath(sys.argv[2])
IMG = os.urandom(3 << 20) + bytes(6 << 20) + os.urandom(512)
NAME = "pocketos-tui-brick-pro-9.9.9.img.gz"

# device: size, name, whole, removable, virtual, bus
MAC = {"disk0": (1000e9, "APPLE SSD", "true", "false", "Physical", "PCI-Express"), "disk3": (900e9, "system", "true", "false", "Virtual", "PCI-Express"),
       "disk4": (64e9, "Card Reader", "true", "true", "Physical", "USB"), "disk5": (2000e9, "Backup HDD", "true", "false", "Physical", "USB"),
       "disk6": (32e9, "SDXC Reader", "true", "true", "Physical", "Secure Digital"), "disk7": (1e9, "Old stick", "true", "true", "Physical", "USB"),
       "disk8": (20e9, "Image", "true", "true", "Virtual", "Disk Image")}
# device: size, removable, transport, name, mountpoints, mmc type
LIN = {"sda": (1000e9, 0, "sata", "SSD", ["/", "/home"], ""), "sdb": (64e9, 1, "usb", "Card Reader", ["/media/x"], ""), "sdc": (2000e9, 0, "usb", "Backup HDD", ["/mnt/b"], ""),
       "sdd": (32e9, 1, "usb", "Live stick", ["/boot/efi"], ""), "mmcblk0": (64e9, 0, "", "", ["/x"], "MMC"), "mmcblk1": (128e9, 0, "", "", [], "SD"), "nvme0n1": (500e9, 0, "nvme", "NVMe", ["[SWAP]"], "")}

FAKE = '''#!%s
import os, sys
D, MAC, LIN, TOOL, a = %r, %r, %r, os.path.basename(sys.argv[0]), sys.argv[1:]
swapped = os.path.exists(D + "/swapped")
def log(*w): open(D + "/log", "a").write(" ".join(w) + "\\n")
if TOOL == "uname": print(open(D + "/os").read())
elif TOOL == "diskutil":
    if a[:2] == ["list", "physical"]:
        for d in MAC: print("/dev/%%s (x):\\n   #: TYPE NAME" %% d)
    elif a[0] == "list": print(a[1])
    elif a[0] == "info": open(D + "/asked", "w").write(a[2]); print(a[2])
    else: log(TOOL, *a)
elif TOOL == "plutil":
    d, k = sys.stdin.read().strip(), a[1]
    if d == "/": sys.exit(print({"ParentWholeDisk": "disk3", "APFSPhysicalStores.0.APFSPhysicalStore": "disk0s2"}.get(k, "")))
    s, n, w, r, v, b = MAC[d[5:]]
    if swapped: n = "Another card"
    print({"WholeDisk": w, "RemovableMedia": r, "VirtualOrPhysical": v, "BusProtocol": b, "TotalSize": int(s), "MediaName": n}.get(k, ""))
elif TOOL == "lsblk":
    cols = a[a.index("-o") + 1]; dev = [x[5:] for x in a if x.startswith("/dev/")]
    if not dev: [print(d, "disk") for d in LIN]; print("loop0 loop"); sys.exit()
    s, r, t, n, m, _ = LIN[dev[0]]
    if swapped: n = "Another card"
    if cols == "MOUNTPOINT": print("\\n".join([""] + m))
    elif cols == "NAME,MOUNTPOINT": print(dev[0]); [print(dev[0] + str(i + 1), x) for i, x in enumerate(m)]
    else: print({"SIZE": int(s), "RM": r, "TRAN": t, "MODEL": n}.get(cols, dev[0]))
elif TOOL == "sudo":
    log("sudo", *a)
    if a[0] == "dd":
        of = [x[3:] for x in a if x.startswith("of=")][0]; log("WROTE", of)
        a = [("of=" + D + "/card") if x.startswith("of=") else x for x in a if x != "status=progress"]
        os.execvp("dd", a)
''' % (sys.executable, D, MAC, LIN)


def setup():
    os.makedirs(D + "/bin")
    for t in ("uname", "diskutil", "plutil", "lsblk", "sudo", "umount"):
        open(D + "/bin/" + t, "w").write(FAKE); os.chmod(D + "/bin/" + t, 0o755)
    for d, v in LIN.items():
        if v[5]: os.makedirs(D + "/sys/block/%s/device" % d); open(D + "/sys/block/%s/device/type" % d, "w").write(v[5] + "\n")
    for kind in ("good", "bad"):
        os.makedirs(D + "/" + kind); gz = gzip.compress(IMG, 1); open(D + "/%s/%s" % (kind, NAME), "wb").write(gz)
        h = hashlib.sha256(gz).hexdigest() if kind == "good" else "0" * 64
        open(D + "/%s/SHA256SUMS" % kind, "w").write("%s  other.tar\n%s  %s\n" % ("1" * 64, h, NAME))


def run(os_name, answers, kind="good", swap=False):
    """answers: [(text to wait for, what to type)]. Gives back everything shown, the log and the exit code."""
    for f in ("log", "card", "swapped"):
        if os.path.exists(D + "/" + f): os.remove(D + "/" + f)
    open(D + "/os", "w").write(os_name); open(D + "/log", "w").close()
    pid, fd = pty.fork()
    if pid == 0:
        os.environ.update(PATH=D + "/bin:" + os.environ["PATH"], POCKETOS_URL="file://%s/%s" % (D, kind), POCKETOS_SYS=D + "/sys", TMPDIR=D)
        os.execvp("bash", ["bash", "-c", "cat '%s' | bash" % SCRIPT])   # like curl | bash: stdin is the script
    seen, mark, end = "", 0, time.time() + 40
    while time.time() < end:
        if select.select([fd], [], [], .2)[0]:
            try: b = os.read(fd, 65536)
            except OSError: break
            if not b: break
            seen += b.decode(errors="replace")
        if answers and answers[0][0] in seen[mark:]:
            mark = len(seen); a = answers.pop(0)[1]
            if swap and a == "ERASE": open(D + "/swapped", "w").close()
            os.write(fd, a.encode() + b"\n")
    code = os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1])
    return seen, open(D + "/log").read(), code


def card(): return open(D + "/card", "rb").read() if os.path.exists(D + "/card") else None


setup()
for o, cards, never, out in (("Darwin", ["/dev/disk4", "/dev/disk6"], ["/dev/disk0", "/dev/disk3", "/dev/disk5", "/dev/disk7", "/dev/disk8"], "/dev/rdisk6"),
                             ("Linux", ["/dev/sdb", "/dev/mmcblk1"], ["/dev/sda", "/dev/sdc", "/dev/sdd", "/dev/mmcblk0", "/dev/nvme0n1"], "/dev/mmcblk1")):
    s, log, code = run(o, [("Type its number", "x"), ("Type its number", "3"), ("Type its number", "2"), ("Type ERASE", "ERASE")])
    assert all(c in s for c in cards) and not any(n in s for n in never), "%s: offered the wrong disks:\n%s" % (o, s)
    assert code == 0 and "Done." in s, "%s: %s %s" % (o, code, s)
    assert "WROTE " + out in log and card() == IMG, "%s: the card is not the image: %s" % (o, log)
    assert s.index("Type ERASE") < s.index("Download checked") < s.index("computer password"), "the password came too early"
    for what, answers, kw in (("no", [("Type its number", "1"), ("Type ERASE", "yes")], {}), ("q", [("Type its number", "q")], {}),
                              ("damaged download", [("Type its number", "1"), ("Type ERASE", "ERASE")], {"kind": "bad"}), ("card swapped", [("Type its number", "1"), ("Type ERASE", "ERASE")], {"swap": True})):
        s, log, code = run(o, answers, **kw)
        assert code != 0 and "sudo" not in log and card() is None, "%s, %s: went on: %s %s" % (o, what, s, log)
    assert not [f for f in os.listdir(D) if f.startswith("pocketos.")], "the download was left behind"
    print("ok   ", o)
print("test-install: all passed")
