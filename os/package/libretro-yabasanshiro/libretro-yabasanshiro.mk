# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-yabasanshiro
#
################################################################################

# branch yabasanshiro
LIBRETRO_YABASANSHIRO_VERSION = 848ad362e946dee15ff6f9fa66a61366913eda8e
LIBRETRO_YABASANSHIRO_SITE = $(call github,libretro,yabause,$(LIBRETRO_YABASANSHIRO_VERSION))
LIBRETRO_YABASANSHIRO_LICENSE = GPL-2.0
LIBRETRO_YABASANSHIRO_LICENSE_FILES = LICENSE
LIBRETRO_YABASANSHIRO_DEPENDENCIES = brick-pro-vendor sdl2 libretro-flycast
LIBRETRO_YABASANSHIRO_DIR_LR = $(@D)/yabause/src/libretro

# OpenGL ES: as in libretro-mupen64plus-next.
LIBRETRO_YABASANSHIRO_GL_LIBS = $(BRICK_PRO_VENDOR_DIR)/gpu/lib
LIBRETRO_YABASANSHIRO_FLAGS = $(LIBRETRO_CORES_CPU_FLAGS) \
	-idirafter $(LIBRETRO_FLYCAST_DIR)/pocketos-gles -idirafter $(SDL2_DIR)/src/video/khronos

# Compiled as a whole (-flto) and without stack checks: 10 % faster, the hot functions are called for every memory access.
LIBRETRO_YABASANSHIRO_FLAGS += -fno-stack-protector -flto=4

# The Makefile adds its own flags to those of the environment. -fno-gnu-unique: the core must unload (as in libretro-ppsspp).
LIBRETRO_YABASANSHIRO_ENV = $(TARGET_MAKE_ENV) \
	CFLAGS="$(TARGET_CFLAGS) $(LIBRETRO_YABASANSHIRO_FLAGS)" \
	CXXFLAGS="$(TARGET_CXXFLAGS) $(LIBRETRO_YABASANSHIRO_FLAGS) -fno-gnu-unique" \
	LDFLAGS="$(TARGET_LDFLAGS) -L$(LIBRETRO_YABASANSHIRO_GL_LIBS) -Wl,-rpath-link,$(LIBRETRO_YABASANSHIRO_GL_LIBS)"
LIBRETRO_YABASANSHIRO_OPTS = platform=arm64_cortex_a53_gles3 \
	CC="$(TARGET_CC)" CXX="$(TARGET_CXX)" AR="$(TARGET_AR)" CC_AS="$(TARGET_CC)" \
	GIT_VERSION="\" $(shell echo $(LIBRETRO_YABASANSHIRO_VERSION) | cut -c1-7)\""

define LIBRETRO_YABASANSHIRO_BUILD_CMDS
	$(LIBRETRO_YABASANSHIRO_ENV) $(MAKE) -C $(LIBRETRO_YABASANSHIRO_DIR_LR) $(LIBRETRO_YABASANSHIRO_OPTS) clean
	$(LIBRETRO_YABASANSHIRO_ENV) $(MAKE) -C $(LIBRETRO_YABASANSHIRO_DIR_LR) $(LIBRETRO_YABASANSHIRO_OPTS)
endef

define LIBRETRO_YABASANSHIRO_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(LIBRETRO_YABASANSHIRO_DIR_LR)/yabasanshiro_libretro.so)
endef

$(eval $(generic-package))
