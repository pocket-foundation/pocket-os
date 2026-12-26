# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-fbneo
#
################################################################################

LIBRETRO_FBNEO_VERSION = 20b552525a5f7993d5257f36d55e55f3f09a5dde
LIBRETRO_FBNEO_SITE = $(call github,libretro,FBNeo,$(LIBRETRO_FBNEO_VERSION))
LIBRETRO_FBNEO_LICENSE = FBNeo non-commercial licence
LIBRETRO_FBNEO_LICENSE_FILES = src/license.txt

define LIBRETRO_FBNEO_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D)/src/burner/libretro,Makefile,USE_CYCLONE=0)
endef

# Too big for the rootfs slot: ships on the ROMS partition at /cores
# (LIBRETRO_CORES_INSTALL_SD, docs/libretro-cores.md "Size and build time").
LIBRETRO_FBNEO_INSTALL_TARGET = NO
LIBRETRO_FBNEO_INSTALL_IMAGES = YES

define LIBRETRO_FBNEO_INSTALL_IMAGES_CMDS
	$(call LIBRETRO_CORES_INSTALL_SD,$(@D)/src/burner/libretro/fbneo_libretro.so)
endef

# Drop a copy left in output/target by builds from before the move.
define LIBRETRO_FBNEO_REMOVE_FROM_ROOTFS
	rm -f $(TARGET_DIR)$(LIBRETRO_CORES_DIR)/fbneo_libretro.so
endef
LIBRETRO_FBNEO_TARGET_FINALIZE_HOOKS += LIBRETRO_FBNEO_REMOVE_FROM_ROOTFS

$(eval $(generic-package))
