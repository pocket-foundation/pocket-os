# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-ppsspp
#
################################################################################

LIBRETRO_PPSSPP_VERSION = 2.0.2
# The release archive (not the GitHub one): it holds the submodules.
LIBRETRO_PPSSPP_SITE = https://github.com/hrydgard/ppsspp/releases/download/v$(LIBRETRO_PPSSPP_VERSION)
LIBRETRO_PPSSPP_SOURCE = ppsspp-$(LIBRETRO_PPSSPP_VERSION).tar.xz
LIBRETRO_PPSSPP_LICENSE = GPL-2.0+
LIBRETRO_PPSSPP_LICENSE_FILES = LICENSE.TXT
LIBRETRO_PPSSPP_SUPPORTS_IN_SOURCE_BUILD = NO
LIBRETRO_PPSSPP_EXCLUDES = */pspautotests/*
LIBRETRO_PPSSPP_DEPENDENCIES = brick-pro-vendor ffmpeg sdl2 zlib

# OpenGL ES through the vendor libraries: no staging copy of them and no headers
# exist, so link against the vendor package and compile with SDL's Khronos headers
# (as SDL itself does, brick-pro-vendor.mk).
LIBRETRO_PPSSPP_GL_LIBS = $(BRICK_PRO_VENDOR_DIR)/gpu/lib
LIBRETRO_PPSSPP_FLAGS = $(LIBRETRO_CORES_CPU_FLAGS) -idirafter $(SDL2_DIR)/src/video/khronos

# Both keep the core unloadable: with "unique" symbols, or with functions that libstdc++ (never
# unloaded) can bind to, dlclose() leaves the core, its threads and memory in the UI.
LIBRETRO_PPSSPP_EXPORTS = -Wl,--version-script=$(@D)/libretro/link.T
LIBRETRO_PPSSPP_CONF_OPTS = \
	-DBUILD_SHARED_LIBS=OFF \
	-DLIBRETRO=ON \
	-DUSING_GLES2=ON \
	-DUSING_EGL=OFF \
	-DOPENGL_LIBRARIES="GLESv2;EGL" \
	-DUSING_X11_VULKAN=OFF \
	-DUSE_WAYLAND_WSI=OFF \
	-DUSE_SYSTEM_FFMPEG=ON \
	-DUSE_DISCORD=OFF \
	-DUSE_MINIUPNPC=OFF \
	-DHEADLESS=OFF \
	-DUNITTEST=OFF \
	-DCMAKE_C_FLAGS="$(TARGET_CFLAGS) $(LIBRETRO_PPSSPP_FLAGS)" \
	-DCMAKE_CXX_FLAGS="$(TARGET_CXXFLAGS) $(LIBRETRO_PPSSPP_FLAGS) -fno-gnu-unique" \
	-DCMAKE_SHARED_LINKER_FLAGS="$(TARGET_LDFLAGS) -L$(LIBRETRO_PPSSPP_GL_LIBS) -Wl,-rpath-link,$(LIBRETRO_PPSSPP_GL_LIBS) $(LIBRETRO_PPSSPP_EXPORTS)"

LIBRETRO_PPSSPP_BUILD_OPTS = --target ppsspp_libretro

# What the core reads while it runs: PSP system fonts, per-game fixes, the letters of
# the PSP's own dialogs, languages (docs/libretro-cores.md).
LIBRETRO_PPSSPP_ASSETS = compat.ini knownfuncs.ini langregion.ini ppge_atlas.meta ppge_atlas.zim \
	Roboto_Condensed-Regular.ttf flash0 lang
LIBRETRO_PPSSPP_DATA = $(TARGET_DIR)/usr/share/pocketos/cores/PPSSPP

define LIBRETRO_PPSSPP_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/buildroot-build/lib/ppsspp_libretro.so)
	mkdir -p $(LIBRETRO_PPSSPP_DATA)
	$(foreach a,$(LIBRETRO_PPSSPP_ASSETS),cp -r $(@D)/assets/$(a) $(LIBRETRO_PPSSPP_DATA)/$(sep))
endef

$(eval $(cmake-package))
