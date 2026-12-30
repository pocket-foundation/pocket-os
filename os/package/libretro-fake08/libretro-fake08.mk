# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-fake08
#
################################################################################

LIBRETRO_FAKE08_VERSION = 814991a2571ad3970e386cef48f3b148aa1c27b9
LIBRETRO_FAKE08_SITE = $(call github,jtothebell,fake-08,$(LIBRETRO_FAKE08_VERSION))
LIBRETRO_FAKE08_LICENSE = MIT
LIBRETRO_FAKE08_LICENSE_FILES = LICENSE.MD

# GitHub's archives leave submodules out: its Lua, at the commit it names.
LIBRETRO_FAKE08_Z8LUA = e6928578d46b61fd5ea30cfcf547e855a30a0553
LIBRETRO_FAKE08_EXTRA_DOWNLOADS = https://github.com/jtothebell/z8lua/archive/$(LIBRETRO_FAKE08_Z8LUA).tar.gz

define LIBRETRO_FAKE08_EXTRACT_Z8LUA
	mkdir -p $(@D)/libs/z8lua
	$(TAR) -xzf $(LIBRETRO_FAKE08_DL_DIR)/$(LIBRETRO_FAKE08_Z8LUA).tar.gz --strip-components=1 -C $(@D)/libs/z8lua
endef
LIBRETRO_FAKE08_POST_EXTRACT_HOOKS += LIBRETRO_FAKE08_EXTRACT_Z8LUA

define LIBRETRO_FAKE08_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D)/platform/libretro,Makefile,)
endef

define LIBRETRO_FAKE08_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/platform/libretro/fake08_libretro.so)
endef

$(eval $(generic-package))
