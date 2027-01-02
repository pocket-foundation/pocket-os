# The open-source projects in PocketOS 1.0.0 to 1.0.6

PocketOS stands on the work of these projects. Thank you.

You don't need any of this to install PocketOS. A copy of these sources, exactly as used, is kept in [pocket-os-sources](https://github.com/pocket-foundation/pocket-os-sources/releases/tag/v1.0.0). PocketOS's own code is in [pocket-os](https://github.com/pocket-foundation/pocket-os).

## Projects we changed

Ready to work on: our changes are in the branch `pocketos-1.0.0`, one change per commit. Flycast has one more for 1.0.1, the cheats, in `pocketos-1.0.1`, and FBNeo one more for 1.0.3, faster CV1000 games, in `pocketos-1.0.3`. Since 1.0.5 there are more: for flycast the patch files from 0003 on in `os/package/libretro-flycast` (faster fast forward, Windows CE games, steadier heavy games, and since 1.0.6 a fix for games that stood still), for ppsspp 0022 in `os/package/libretro-ppsspp` (faster fast forward).

| Project | Version | Licence | With our changes | Original |
| :--- | :--- | :--- | :--- | :--- |
| ffmpeg | 4.4.4 | LGPL-2.1+, libjpeg license | [pocket-foundation/FFmpeg](https://github.com/pocket-foundation/FFmpeg) | https://github.com/FFmpeg/FFmpeg |
| sdl2 | 2.28.5 | Zlib | [pocket-foundation/SDL](https://github.com/pocket-foundation/SDL) | https://github.com/libsdl-org/SDL |
| fbneo | 20b552525a | FBNeo non-commercial licence | [pocket-foundation/FBNeo](https://github.com/pocket-foundation/FBNeo) | https://github.com/libretro/FBNeo |
| flycast | v2.7 | GPL-2.0 | [pocket-foundation/flycast](https://github.com/pocket-foundation/flycast) | https://github.com/flyinghead/flycast |
| ppsspp | 2.0.2 | GPL-2.0+ | [pocket-foundation/ppsspp](https://github.com/pocket-foundation/ppsspp) | https://github.com/hrydgard/ppsspp |

New in 1.0.4 (get their source at the original address, it is not in the copy above). 1.0.5 uses the same versions, with more of our changes for Nintendo 64. Our changes to these two are patch files in this repository, applied in the order of their numbers to the version named here:

| Project | Version | Licence | Our changes | Original |
| :--- | :--- | :--- | :--- | :--- |
| mupen64plus-next (Nintendo 64) | 8623e490a8 | GPL-2.0 | [os/package/libretro-mupen64plus-next](os/package/libretro-mupen64plus-next) | https://github.com/libretro/mupen64plus-libretro-nx |
| yabasanshiro (Sega Saturn) | 848ad362e9 | GPL-2.0 | [os/package/libretro-yabasanshiro](os/package/libretro-yabasanshiro) | https://github.com/libretro/yabause |
| fake-08 (PICO-8) | 814991a257 | MIT | [os/package/libretro-fake08](os/package/libretro-fake08) | https://github.com/jtothebell/fake-08 |

New in 1.0.6, with our changes as patch files in the same way. The parts it is built from (melonDS and others), each with its exact version, are listed in `libretro-melondsds.mk` there:

| Project | Version | Licence | Our changes | Original |
| :--- | :--- | :--- | :--- | :--- |
| melonDS DS (Nintendo DS) | 1.4.0 | GPL-3.0+ | [os/package/libretro-melondsds](os/package/libretro-melondsds) | https://github.com/JesseTG/melonds-ds |

## Inside PocketOS's own code

New in 1.0.3, unchanged, in `frontend/vendor` of this repository: [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT), the RetroAchievements library, and [libchdr](https://github.com/rtissera/libchdr) (BSD-3-Clause), which reads packed discs.

## Everything else

Used as it is, or with the small build fixes that Buildroot brings.

| Project | Version | Licence | Original |
| :--- | :--- | :--- | :--- |
| alsa-lib | 1.2.11 | LGPL-2.1+ (library), GPL-2.0+ (aserver) | https://www.alsa-project.org/files/pub/lib |
| alsa-utils | 1.2.11 | GPL-2.0 | https://www.alsa-project.org/files/pub/utils |
| bash | 5.2.21 | GPL-3.0+ | https://ftpmirror.gnu.org/bash |
| beetle-ngp | a50d5ac288 | GPL-2.0 | https://github.com/libretro/beetle-ngp-libretro |
| beetle-pce-fast | 2e08e70fdb | GPL-2.0 | https://github.com/libretro/beetle-pce-fast-libretro |
| beetle-wswan | 4b01295838 | GPL-2.0 | https://github.com/libretro/beetle-wswan-libretro |
| bluez | 5.72 | GPL-2.0+, LGPL-2.1+ | https://cdn.kernel.org/pub/linux/bluetooth |
| bluez-alsa | 4.1.1 | MIT | https://github.com/Arkq/bluez-alsa |
| busybox | 1.36.1 | GPL-2.0, bzip2-1.0.4 | https://www.busybox.net/downloads |
| bzip2 | 1.0.8 | bzip2 license | https://sourceware.org/pub/bzip2 |
| ca-certificates | 20230311 | GPL-2.0+ (script), MPL-2.0 (data) | https://snapshot.debian.org/archive/debian/20230317T205011Z/pool/main/c/ca-certificates |
| curl | 8.11.0 | curl | https://curl.se/download |
| dbus | 1.14.10 | AFL-2.1 or GPL-2.0+ (library, tools), GPL-2.0+ (tools) | https://dbus.freedesktop.org/releases/dbus |
| dosfstools | 4.2 | GPL-3.0+ | https://github.com/dosfstools/dosfstools |
| dropbear | 2024.85 | MIT, BSD-2-Clause, Public domain, Unlicense, WTFPL | https://matt.ucc.asn.au/dropbear/releases |
| e2fsprogs | 1.47.0 | GPL-2.0, MIT-like with advertising clause (libss and libet) | https://cdn.kernel.org/pub/linux/kernel/people/tytso/e2fsprogs/v1.47.0 |
| eudev | 3.2.14 | GPL-2.0+ (programs), LGPL-2.1+ (libraries) | https://github.com/eudev-project/eudev |
| evtest | 1.35 | GPL-2.0+ | https://gitlab.freedesktop.org/libevdev/evtest/-/archive/evtest-1.35 |
| exfatprogs | 1.2.2 | GPL-2.0+ | https://github.com/exfatprogs/exfatprogs |
| expat | 2.6.4 | MIT | https://github.com/libexpat/libexpat |
| freetype | 2.13.2 | FTL or GPL-2.0+ | http://download.savannah.gnu.org/releases/freetype |
| gambatte | b14881d382 | GPL-2.0 | https://github.com/libretro/gambatte-libretro |
| gcc (runtime libraries) | 12.4.0 | GPL-3.0-with-GCC-exception | https://ftpmirror.gnu.org/gcc/gcc-12.4.0 |
| genesis-plus-gx | 51348f6573 | Genesis Plus GX non-commercial licence | https://github.com/libretro/Genesis-Plus-GX |
| glib | 2.76.1 | LGPL-2.1+ | https://download.gnome.org/sources/glib/2.76 |
| glibc | 2.38-81 | GPL-2.0+ (programs), LGPL-2.1+, BSD-3-Clause, MIT (library) | https://github.com/bminor/glibc |
| gptfdisk | 1.0.9 | GPL-2.0+ | https://sourceforge.net/projects/gptfdisk/ |
| gumbo-parser | 0.10.1 | Apache-2.0 | https://github.com/google/gumbo-parser |
| handy | bc55d462f0 | Zlib | https://github.com/libretro/libretro-handy |
| harfbuzz | 8.3.1 | MIT, ISC (ucdn library) | https://github.com/harfbuzz/harfbuzz |
| haveged | 1.9.18 | GPL-3.0+ | https://github.com/jirka-h/haveged |
| i2c-tools | 4.3 | GPL-2.0+, GPL-2.0 (py-smbus), LGPL-2.1+ (libi2c) | https://www.kernel.org/pub/software/utils/i2c-tools |
| iw | 5.19 | ISC | https://cdn.kernel.org/pub/software/network/iw |
| jbig2dec | 0.19 | AGPL-3.0+ | https://github.com/ArtifexSoftware/ghostpdl-downloads |
| jpeg-turbo | 2.1.5 | IJG (libjpeg), BSD-3-Clause (TurboJPEG), Zlib (SIMD) | https://sourceforge.net/projects/libjpeg-turbo/ |
| kmod | 31 | LGPL-2.1+ (library) | https://cdn.kernel.org/pub/linux/utils/kernel/kmod |
| lcms2 | 2.16 | MIT | https://sourceforge.net/projects/lcms/ |
| libarchive | 3.7.7 | BSD-2-Clause, BSD-3-Clause, CC0-1.0, OpenSSL, Apache-2.0 | https://www.libarchive.de/downloads |
| libass | 0.17.1 | ISC | https://github.com/libass/libass |
| libevdev | 1.13.1 | MIT | http://www.freedesktop.org/software/libevdev |
| libffi | 3.4.4 | MIT | https://github.com/libffi/libffi |
| libfribidi | 1.0.13 | LGPL-2.1+ | https://github.com/fribidi/fribidi |
| libnl | 3.9.0 | LGPL-2.1+ | https://github.com/thom311/libnl |
| libogg | 1.3.5 | BSD-3-Clause | http://downloads.xiph.org/releases/ogg |
| libpng | 1.6.43 | Libpng-2.0 | https://sourceforge.net/projects/libpng/ |
| libsmb2 | 6.2 | LGPL-2.1+ | https://github.com/sahlberg/libsmb2 |
| libsndfile | 1.2.2 | LGPL-2.1+ | https://github.com/libsndfile/libsndfile |
| libtheora | 1.1.1 | BSD-3-Clause | http://downloads.xiph.org/releases/theora |
| libvorbis | 1.3.7 | BSD-3-Clause | https://downloads.xiph.org/releases/vorbis |
| libxml2 | 2.12.9 | MIT | https://download.gnome.org/sources/libxml2/2.12 |
| mame2003-plus | a4df20aee7 | MAME non-commercial licence | https://github.com/libretro/mame2003-plus-libretro |
| mgba | 1cf9aba08f | MPL-2.0 | https://github.com/libretro/mgba |
| mpg123 | 1.32.3 | LGPL-2.1 | https://sourceforge.net/projects/mpg123/ |
| mpv | 0.35.1 | GPL-2.0+ | https://github.com/mpv-player/mpv |
| mupdf | 1.22.0 | AGPL-3.0+ | https://mupdf.com/downloads/archive |
| ncurses | 6.4-20230603 | MIT with advertising clause | https://github.com/ThomasDickey/ncurses-snapshots |
| nestopia | d613c2c38f | GPL-2.0+ | https://github.com/libretro/nestopia |
| Noto Sans CJK (font) | Sans2.004 | OFL-1.1 | https://github.com/notofonts/noto-cjk |
| openal | 1.22.0 | LGPL-2.0+ | https://github.com/kcat/openal-soft |
| openjpeg | 2.5.2 | BSD-2-Clause | https://github.com/uclouvain/openjpeg |
| openssl | 3.2.3 | Apache-2.0 | https://github.com/openssl/openssl |
| pcre2 | 10.42 | BSD-3-Clause | https://github.com/PCRE2Project/pcre2 |
| pcsx-rearmed | 921faa093e | GPL-2.0+ | https://github.com/libretro/pcsx_rearmed |
| picodrive | 1890c29322 | PicoDrive non-commercial licence | https://github.com/libretro/picodrive |
| popt | 1.19 | MIT | http://ftp.rpm.org/popt/releases/popt-1.x |
| procps-ng | 4.0.4 | GPL-2.0+, LGPL-2.0+ (libproc and libps) | https://sourceforge.net/projects/procps-ng/ |
| prosystem | 8a88014287 | GPL-2.0 | https://github.com/libretro/prosystem-libretro |
| python3 | 3.11.10 | Python-2.0, others | https://python.org/ftp/python/3.11.10 |
| readline | 8.2 | GPL-3.0+ | https://ftpmirror.gnu.org/readline |
| sbc | 2.0 | LGPL-2.1+ (library) | https://cdn.kernel.org/pub/linux/bluetooth |
| sdl2_image | 2.8.2 | Zlib | http://www.libsdl.org/projects/SDL_image/release |
| sdl2_mixer | 2.6.3 | Zlib | http://www.libsdl.org/projects/SDL_mixer/release |
| sdl2_ttf | 2.22.0 | Zlib | http://www.libsdl.org/projects/SDL_ttf/release |
| snes9x | 204ea1c0b8 | Snes9x non-commercial licence | https://github.com/libretro/snes9x |
| stella2014 | 7d1361e407 | GPL-2.0 | https://github.com/libretro/stella2014-libretro |
| unzip | 6.0 | Info-ZIP | https://snapshot.debian.org/archive/debian/20220916T090657Z/pool/main/u/unzip |
| util-linux | 2.39.3 | GPL-2.0+, BSD-4-Clause, LGPL-2.1+ (libblkid, libfdisk, libmount), BSD-3-Clause (libuuid), BSD-2-Clause (xxhash), ISC (rfkill) | https://cdn.kernel.org/pub/linux/utils/util-linux/v2.39 |
| wpa_supplicant | 2.10 | BSD-3-Clause | http://w1.fi/releases |
| xz | 5.4.5 | Public Domain, GPL-2.0+, GPL-3.0+, LGPL-2.1+ | https://tukaani.org/xz |
| zlib | 1.3.1 | Zlib | https://www.zlib.net |
| zstd | 1.5.5 | BSD-3-Clause or GPL-2.0 | https://github.com/facebook/zstd |

## Used only to build it

Not part of PocketOS. [Buildroot](https://buildroot.org) 2024.02.9 downloads these.

[acl](https://download.savannah.nongnu.org/releases/acl) 2.3.2, [attr](http://download.savannah.gnu.org/releases/attr) 2.5.2, [autoconf-archive](https://ftpmirror.gnu.org/autoconf-archive) 2023.02.20, [autoconf](https://ftpmirror.gnu.org/autoconf) 2.72, [automake](https://ftpmirror.gnu.org/automake) 1.16.5, [binutils](https://ftpmirror.gnu.org/binutils) 2.40, [bison](https://ftpmirror.gnu.org/bison) 3.8.2, [ccache](https://github.com/ccache/ccache) 4.8.2, [cmake](https://cmake.org/files/v3.28) 3.28.3, [dosfstools](https://github.com/dosfstools/dosfstools) 4.2, [e2fsprogs](https://cdn.kernel.org/pub/linux/kernel/people/tytso/e2fsprogs/v1.47.0) 1.47.0, [eudev](https://github.com/eudev-project/eudev) 3.2.14, [expat](https://github.com/libexpat/libexpat) 2.6.4, [fakeroot](https://snapshot.debian.org/archive/debian/20230724T160429Z/pool/main/f/fakeroot) 1.32.1, [flex](https://github.com/westes/flex) 2.6.4, [gawk](https://ftpmirror.gnu.org/gawk) 5.3.0, [gcc-final](https://ftpmirror.gnu.org/gcc/gcc-12.4.0) 12.4.0, [gcc-initial](https://ftpmirror.gnu.org/gcc/gcc-12.4.0) 12.4.0, [genimage](https://github.com/pengutronix/genimage) 17, [gettext-tiny](https://github.com/sabotage-linux/gettext-tiny) 0.3.2, [gmp](https://ftpmirror.gnu.org/gmp) 6.3.0, [gperf](https://ftpmirror.gnu.org/gperf) 3.1, [hiredis](https://github.com/redis/hiredis) 1.2.0, [kmod](https://cdn.kernel.org/pub/linux/utils/kernel/kmod) 31, [libconfuse](https://github.com/martinh/libconfuse) 3.3, [libffi](https://github.com/libffi/libffi) 3.4.4, [libglib2](https://download.gnome.org/sources/glib/2.76) 2.76.1, [libopenssl](https://github.com/openssl/openssl) 3.2.3, [libtool](https://ftpmirror.gnu.org/libtool) 2.4.6, [libzlib](https://www.zlib.net) 1.3.1, [linux-headers](https://cdn.kernel.org/pub/linux/kernel/v4.x) 4.19.325, [lzip](http://download.savannah.gnu.org/releases/lzip) 1.23, [m4](https://ftpmirror.gnu.org/m4) 1.4.19, [meson](https://github.com/mesonbuild/meson) 1.3.1, [mpc](https://ftpmirror.gnu.org/mpc) 1.2.1, [mpfr](http://www.mpfr.org/mpfr-4.1.1) 4.1.1, [mtools](https://ftpmirror.gnu.org/mtools) 4.0.43, [ncurses](https://github.com/ThomasDickey/ncurses-snapshots) 6.4-20230603, [ninja](https://github.com/Kitware/ninja) 1.11.1.g95dee.kitware.jobserver-1, [patchelf](https://github.com/NixOS/patchelf) 0.13, [pcre2](https://github.com/PCRE2Project/pcre2) 10.42, [pkgconf](https://distfiles.ariadne.space/pkgconf) 1.6.3, [python-flit-core](https://pypi.org/project/python-flit-core/) 3.9.0, [python-installer](https://pypi.org/project/python-installer/) 0.7.0, [python-packaging](https://pypi.org/project/python-packaging/) 23.2, [python-pypa-build](https://pypi.org/project/python-pypa-build/) 1.0.3, [python-pyproject-hooks](https://pypi.org/project/python-pyproject-hooks/) 1.0.0, [python-setuptools](https://pypi.org/project/python-setuptools/) 69.0.3, [python-wheel](https://pypi.org/project/python-wheel/) 0.40.0, [python3](https://python.org/ftp/python/3.11.10) 3.11.10, [rust-bin](https://www.rust-lang.org) 1.74.1, [tar](https://ftpmirror.gnu.org/tar) 1.34, [util-linux](https://cdn.kernel.org/pub/linux/utils/util-linux/v2.39) 2.39.3, [waf](https://waf.io) 2.0.26, [zstd](https://github.com/facebook/zstd) 1.5.5.

## Not open source

TrimUI's and Allwinner's own files (Linux kernel, U-Boot, graphics, Wi-Fi and video decoder) are used unmodified. What is known about them, and which of them should have public source but don't, is in [NOTICE](https://github.com/pocket-foundation/pocket-os/blob/main/NOTICE).
