# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-gambatte
#
################################################################################

LIBRETRO_GAMBATTE_VERSION = b14881d382d251c75dcf465ccc9e0f1e1bb39ca9
LIBRETRO_GAMBATTE_SITE = $(call github,libretro,gambatte-libretro,$(LIBRETRO_GAMBATTE_VERSION))
LIBRETRO_GAMBATTE_LICENSE = GPL-2.0
LIBRETRO_GAMBATTE_LICENSE_FILES = COPYING

define LIBRETRO_GAMBATTE_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D),Makefile.libretro,)
endef

define LIBRETRO_GAMBATTE_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/gambatte_libretro.so)
endef

$(eval $(generic-package))
