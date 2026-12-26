# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-pcsx-rearmed
#
################################################################################

LIBRETRO_PCSX_REARMED_VERSION = 921faa093e588c892d702b96419af2196f3d08dc
LIBRETRO_PCSX_REARMED_SITE = $(call github,libretro,pcsx_rearmed,$(LIBRETRO_PCSX_REARMED_VERSION))
LIBRETRO_PCSX_REARMED_LICENSE = GPL-2.0+
LIBRETRO_PCSX_REARMED_LICENSE_FILES = COPYING

define LIBRETRO_PCSX_REARMED_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D),Makefile.libretro,ARCH=aarch64 DYNAREC=ari64 BUILTIN_GPU=neon NDRC_THREAD=1)
endef

define LIBRETRO_PCSX_REARMED_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/pcsx_rearmed_libretro.so)
endef

$(eval $(generic-package))
