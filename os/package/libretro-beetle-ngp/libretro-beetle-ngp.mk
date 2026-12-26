# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-beetle-ngp
#
################################################################################

LIBRETRO_BEETLE_NGP_VERSION = a50d5ac288a81f2104ddf43195a4efdd15c72227
LIBRETRO_BEETLE_NGP_SITE = $(call github,libretro,beetle-ngp-libretro,$(LIBRETRO_BEETLE_NGP_VERSION))
LIBRETRO_BEETLE_NGP_LICENSE = GPL-2.0
LIBRETRO_BEETLE_NGP_LICENSE_FILES = COPYING

define LIBRETRO_BEETLE_NGP_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D),Makefile,)
endef

define LIBRETRO_BEETLE_NGP_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/mednafen_ngp_libretro.so)
endef

$(eval $(generic-package))
