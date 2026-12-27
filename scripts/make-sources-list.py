# SPDX-License-Identifier: AGPL-3.0-only
"""Writes SOURCES.md, the list of every open-source part of the image, from Buildroot's legal-info:  make-sources-list.py <legal-info folder> <version> > SOURCES.md"""
import csv, re, sys
D, VER = sys.argv[1:3]
FORK = {'libretro-ppsspp': 'ppsspp', 'libretro-flycast': 'flycast', 'libretro-fbneo': 'FBNeo', 'ffmpeg': 'FFmpeg', 'sdl2': 'SDL'}
UP = {'ffmpeg': 'https://github.com/FFmpeg/FFmpeg', 'sdl2': 'https://github.com/libsdl-org/SDL'}
SKIP = {'util-linux-libs', 'bluez5_utils-headers'}
NAME = {'gcc-final': 'gcc (runtime libraries)', 'bluez5_utils': 'bluez', 'libzlib': 'zlib', 'libopenssl': 'openssl', 'libcurl': 'curl', 'libglib2': 'glib', 'pocketos-font-cjk': 'Noto Sans CJK (font)'}
def rows(f): return [r for r in csv.DictReader(open(D + '/' + f))]
def home(r):
    if r['PACKAGE'] in UP: return UP[r['PACKAGE']]
    s = r['SOURCE SITE']; m = re.match(r'https://github\.com/([^/]+/[^/]+?)(\.git)?(/|$)', s)
    if m: return 'https://github.com/' + m[1]
    m = re.match(r'https?://downloads\.sourceforge\.net/(?:project|sourceforge)/([^/]+)', s)
    return 'https://sourceforge.net/projects/' + m[1] + '/' if m else s
def home_tool(r):
    if 'pythonhosted' in r['SOURCE SITE']: return 'https://pypi.org/project/' + re.sub(r'^host-python-', '', r['PACKAGE']) + '/'
    return 'https://www.rust-lang.org' if 'rust-lang' in r['SOURCE SITE'] else home(r)
def ver(v): return v[:10] if re.fullmatch(r'[0-9a-f]{40}', v) else re.sub(r'-g[0-9a-f]{40}$', '', v)
print(f'''# The open-source projects in PocketOS {VER}

PocketOS stands on the work of these projects. Thank you.

You don't need any of this to install PocketOS. A copy of these sources, exactly as used, is kept in [pocket-os-sources](https://github.com/pocket-foundation/pocket-os-sources/releases/tag/v{VER}). PocketOS's own code is in [pocket-os](https://github.com/pocket-foundation/pocket-os).

## Projects we changed

Ready to work on: our changes are in the branch `pocketos-{VER}`, one change per commit.

| Project | Version | Licence | With our changes | Original |
| :--- | :--- | :--- | :--- | :--- |''')
R = [r for r in rows('manifest.csv') if r['SOURCE SITE'].startswith('http') and r['PACKAGE'] not in SKIP]
nm = lambda r: NAME.get(r['PACKAGE'], r['PACKAGE'].replace('libretro-', ''))
for r in R:
    if r['PACKAGE'] in FORK: k = FORK[r['PACKAGE']]; print(f"| {nm(r)} | {ver(r['VERSION'])} | {r['LICENSE']} | [pocket-foundation/{k}](https://github.com/pocket-foundation/{k}) | {home(r)} |")
print('''
## Everything else

Used as it is, or with the small build fixes that Buildroot brings.

| Project | Version | Licence | Original |
| :--- | :--- | :--- | :--- |''')
for r in sorted(R, key=lambda r: nm(r).lower()):
    if r['PACKAGE'] not in FORK and r['PACKAGE'] not in ('linux-headers', 'pocketos-cedarc'): print(f"| {nm(r)} | {ver(r['VERSION'])} | {r['LICENSE']} | {home(r)} |")
print('''
## Used only to build it

Not part of PocketOS. [Buildroot](https://buildroot.org) 2024.02.9 downloads these.

''' + ', '.join(sorted({f"[{r['PACKAGE'].replace('host-', '')}]({home_tool(r)}) {ver(r['VERSION'])}" for r in rows('host-manifest.csv') + [x for x in R if x['PACKAGE'] == 'linux-headers'] if r['SOURCE SITE'].startswith('http')}, key=str.lower)) + '''.

## Not open source

TrimUI's and Allwinner's own files (Linux kernel, U-Boot, graphics, Wi-Fi and video decoder) are used unmodified. What is known about them, and which of them should have public source but don't, is in [NOTICE](https://github.com/pocket-foundation/pocket-os/blob/main/NOTICE).''')
