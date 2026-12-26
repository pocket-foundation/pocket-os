# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-nestopia
#
################################################################################

LIBRETRO_NESTOPIA_VERSION = d613c2c38f6d30aea69394f62d26a45a8a0932dc
LIBRETRO_NESTOPIA_SITE = $(call github,libretro,nestopia,$(LIBRETRO_NESTOPIA_VERSION))
LIBRETRO_NESTOPIA_LICENSE = GPL-2.0+
LIBRETRO_NESTOPIA_LICENSE_FILES = COPYING

define LIBRETRO_NESTOPIA_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D)/libretro,Makefile,)
endef

define LIBRETRO_NESTOPIA_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/libretro/nestopia_libretro.so)
endef

$(eval $(generic-package))
