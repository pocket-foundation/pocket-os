# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-mupen64plus-next
#
################################################################################

LIBRETRO_MUPEN64PLUS_NEXT_VERSION = 8623e490a8773fcb6c10f424cebbdb0ac44e88ea
LIBRETRO_MUPEN64PLUS_NEXT_SITE = $(call github,libretro,mupen64plus-libretro-nx,$(LIBRETRO_MUPEN64PLUS_NEXT_VERSION))
LIBRETRO_MUPEN64PLUS_NEXT_LICENSE = GPL-2.0
LIBRETRO_MUPEN64PLUS_NEXT_LICENSE_FILES = LICENSE
LIBRETRO_MUPEN64PLUS_NEXT_DEPENDENCIES = brick-pro-vendor sdl2 libretro-flycast

# OpenGL ES: as in libretro-flycast, whose GLES3 headers are used.
LIBRETRO_MUPEN64PLUS_NEXT_GL_LIBS = $(BRICK_PRO_VENDOR_DIR)/gpu/lib
LIBRETRO_MUPEN64PLUS_NEXT_FLAGS = $(LIBRETRO_CORES_CPU_FLAGS) \
	-idirafter $(LIBRETRO_FLYCAST_DIR)/pocketos-gles -idirafter $(SDL2_DIR)/src/video/khronos

# The Makefile links its own flags in from the environment. -fno-gnu-unique: the core must unload (as in libretro-ppsspp). -mno-outline-atomics: this processor has no newer kind to choose, so no call for each one.
LIBRETRO_MUPEN64PLUS_NEXT_ENV = $(TARGET_MAKE_ENV) \
	LDFLAGS="$(TARGET_LDFLAGS) -L$(LIBRETRO_MUPEN64PLUS_NEXT_GL_LIBS) -Wl,-rpath-link,$(LIBRETRO_MUPEN64PLUS_NEXT_GL_LIBS)"
LIBRETRO_MUPEN64PLUS_NEXT_OPTS = platform=arm64_cortex_a53_gles3 HAVE_NEON=1 \
	CC="$(TARGET_CC)" CXX="$(TARGET_CXX)" AR="$(TARGET_AR)" \
	GL_LIB="-lGLESv2 -lEGL" GIT_VERSION=" $(shell echo $(LIBRETRO_MUPEN64PLUS_NEXT_VERSION) | cut -c1-7)" \
	CPUFLAGS="-O3 $(LIBRETRO_MUPEN64PLUS_NEXT_FLAGS) -fno-gnu-unique -mno-outline-atomics"

define LIBRETRO_MUPEN64PLUS_NEXT_BUILD_CMDS
	$(LIBRETRO_MUPEN64PLUS_NEXT_ENV) $(MAKE) -C $(@D) $(LIBRETRO_MUPEN64PLUS_NEXT_OPTS) clean
	$(LIBRETRO_MUPEN64PLUS_NEXT_ENV) $(MAKE) -C $(@D) $(LIBRETRO_MUPEN64PLUS_NEXT_OPTS)
endef

define LIBRETRO_MUPEN64PLUS_NEXT_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/mupen64plus_next_libretro.so)
endef

$(eval $(generic-package))
