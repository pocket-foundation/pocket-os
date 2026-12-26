# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-beetle-wswan
#
################################################################################

LIBRETRO_BEETLE_WSWAN_VERSION = 4b01295838ea89e3f1355bbe4cb5cf98aa6108cd
LIBRETRO_BEETLE_WSWAN_SITE = $(call github,libretro,beetle-wswan-libretro,$(LIBRETRO_BEETLE_WSWAN_VERSION))
LIBRETRO_BEETLE_WSWAN_LICENSE = GPL-2.0
LIBRETRO_BEETLE_WSWAN_LICENSE_FILES = COPYING

define LIBRETRO_BEETLE_WSWAN_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D),Makefile,)
endef

define LIBRETRO_BEETLE_WSWAN_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/mednafen_wswan_libretro.so)
endef

$(eval $(generic-package))
