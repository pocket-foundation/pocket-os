# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-mgba
#
################################################################################

LIBRETRO_MGBA_VERSION = 1cf9aba08f86ce07e855cb255bfc254c56e24cd8
LIBRETRO_MGBA_SITE = $(call github,libretro,mgba,$(LIBRETRO_MGBA_VERSION))
LIBRETRO_MGBA_LICENSE = MPL-2.0
LIBRETRO_MGBA_LICENSE_FILES = LICENSE
LIBRETRO_MGBA_SUPPORTS_IN_SOURCE_BUILD = NO

# The libretro fork builds the core with CMake only (no Makefile.libretro).
# Core only: no libmgba, frontends, GL or optional third-party deps.
LIBRETRO_MGBA_CONF_OPTS = \
	-DBUILD_LIBRETRO=ON \
	-DLIBMGBA_ONLY=ON \
	-DSKIP_LIBRARY=ON \
	-DBUILD_QT=OFF \
	-DBUILD_SDL=OFF \
	-DBUILD_GL=OFF \
	-DBUILD_GLES2=OFF \
	-DBUILD_GLES3=OFF \
	-DBUILD_LTO=OFF \
	-DDISABLE_DEPS=ON \
	-DUSE_DISCORD_RPC=OFF \
	-DUSE_EDITLINE=OFF \
	-DUSE_EPOXY=OFF \
	-DUSE_FFMPEG=OFF \
	-DUSE_LZMA=OFF \
	-DUSE_MINIZIP=OFF \
	-DUSE_LIBZIP=OFF \
	-DUSE_LUA=OFF \
	-DUSE_ELF=OFF \
	-DCMAKE_C_FLAGS="$(TARGET_CFLAGS) $(LIBRETRO_CORES_CPU_FLAGS)" \
	-DCMAKE_CXX_FLAGS="$(TARGET_CXXFLAGS) $(LIBRETRO_CORES_CPU_FLAGS)"

define LIBRETRO_MGBA_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/buildroot-build/mgba_libretro.so)
endef

$(eval $(cmake-package))
