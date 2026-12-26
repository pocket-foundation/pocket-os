# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-mame2003-plus
#
################################################################################

LIBRETRO_MAME2003_PLUS_VERSION = a4df20aee7e101304ee094c75a6fdf0c19782f65
LIBRETRO_MAME2003_PLUS_SITE = $(call github,libretro,mame2003-plus-libretro,$(LIBRETRO_MAME2003_PLUS_VERSION))
LIBRETRO_MAME2003_PLUS_LICENSE = MAME non-commercial licence
LIBRETRO_MAME2003_PLUS_LICENSE_FILES = LICENSE.md

define LIBRETRO_MAME2003_PLUS_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D),Makefile,)
endef

# Too big for the rootfs slot: ships on the ROMS partition at /cores
# (LIBRETRO_CORES_INSTALL_SD, docs/libretro-cores.md "Size and build time").
LIBRETRO_MAME2003_PLUS_INSTALL_TARGET = NO
LIBRETRO_MAME2003_PLUS_INSTALL_IMAGES = YES

define LIBRETRO_MAME2003_PLUS_INSTALL_IMAGES_CMDS
	$(call LIBRETRO_CORES_INSTALL_SD,$(@D)/mame2003_plus_libretro.so)
endef

# Drop a copy left in output/target by builds from before the move.
define LIBRETRO_MAME2003_PLUS_REMOVE_FROM_ROOTFS
	rm -f $(TARGET_DIR)$(LIBRETRO_CORES_DIR)/mame2003_plus_libretro.so
endef
LIBRETRO_MAME2003_PLUS_TARGET_FINALIZE_HOOKS += LIBRETRO_MAME2003_PLUS_REMOVE_FROM_ROOTFS

$(eval $(generic-package))
