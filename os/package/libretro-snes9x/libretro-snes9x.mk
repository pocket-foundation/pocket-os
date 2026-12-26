# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-snes9x
#
################################################################################

LIBRETRO_SNES9X_VERSION = 204ea1c0b851f960cbf223075eb1c25641cb483c
LIBRETRO_SNES9X_SITE = $(call github,libretro,snes9x,$(LIBRETRO_SNES9X_VERSION))
LIBRETRO_SNES9X_LICENSE = Snes9x non-commercial licence
LIBRETRO_SNES9X_LICENSE_FILES = LICENSE

define LIBRETRO_SNES9X_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D)/libretro,Makefile,)
endef

define LIBRETRO_SNES9X_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/libretro/snes9x_libretro.so)
endef

$(eval $(generic-package))
