# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-flycast
#
################################################################################

LIBRETRO_FLYCAST_VERSION = v2.7
LIBRETRO_FLYCAST_SITE = $(call github,flyinghead,flycast,$(LIBRETRO_FLYCAST_VERSION))
LIBRETRO_FLYCAST_LICENSE = GPL-2.0
LIBRETRO_FLYCAST_LICENSE_FILES = LICENSE
LIBRETRO_FLYCAST_SUPPORTS_IN_SOURCE_BUILD = NO
LIBRETRO_FLYCAST_DEPENDENCIES = brick-pro-vendor libcurl sdl2 zlib

# GitHub's archives leave submodules out: the ones this build uses, at the
# commits v2.7 names, as <owner>/<repo>/<commit>/<folder in the source>.
LIBRETRO_FLYCAST_SUBMODULES = \
	flyinghead/asio/d3402006e84efb6114ff93e4f2b8508412ed80d5/core/deps/asio \
	flyinghead/libchdr/5f82799f2c8cad1e9cd26d39a0f8d36369a5534b/core/deps/libchdr \
	paullouisageneau/libjuice/77daa8befd828046169adbb012d8de928bfdcdd4/core/deps/libjuice \
	RetroAchievements/rcheevos/3106e6d3d274b63c59976cb07dda94a292ab45ca/core/deps/rcheevos \
	flyinghead/tinygettext/41572a67f96013691685a38f0032f3c97aa34f79/core/deps/tinygettext \
	Grumbel/tinycmmc/9a51e13802d930feb7261ba8876940659b258cb7/core/deps/tinygettext/external/tinycmmc \
	zaphoyd/websocketpp/1b11fd301531e6df35a6107c1e8665b1e77a2d8e/core/deps/websocketpp
# SDL's Khronos headers stop at OpenGL ES 2; the core includes GLES3/gl3.h.
LIBRETRO_FLYCAST_GLES3 = https://github.com/KhronosGroup/OpenGL-Registry/raw/6af574a14089ccfee87efe230ebcdd8742859813/api/GLES3
LIBRETRO_FLYCAST_EXTRA_DOWNLOADS = $(foreach s,$(LIBRETRO_FLYCAST_SUBMODULES),\
	https://github.com/$(word 1,$(subst /, ,$(s)))/$(word 2,$(subst /, ,$(s)))/archive/$(word 3,$(subst /, ,$(s))).tar.gz) \
	$(LIBRETRO_FLYCAST_GLES3)/gl3.h $(LIBRETRO_FLYCAST_GLES3)/gl3platform.h

define LIBRETRO_FLYCAST_EXTRACT_SUBMODULES
	$(INSTALL) -D -m 0644 -t $(@D)/pocketos-gles/GLES3 $(LIBRETRO_FLYCAST_DL_DIR)/gl3.h $(LIBRETRO_FLYCAST_DL_DIR)/gl3platform.h
	$(foreach s,$(LIBRETRO_FLYCAST_SUBMODULES),\
		mkdir -p $(@D)/$(subst $(space),/,$(wordlist 4,9,$(subst /, ,$(s)))) && \
		$(TAR) -xzf $(LIBRETRO_FLYCAST_DL_DIR)/$(word 3,$(subst /, ,$(s))).tar.gz --strip-components=1 \
			-C $(@D)/$(subst $(space),/,$(wordlist 4,9,$(subst /, ,$(s))))$(sep))
endef
LIBRETRO_FLYCAST_POST_EXTRACT_HOOKS += LIBRETRO_FLYCAST_EXTRACT_SUBMODULES

# OpenGL ES: as in libretro-ppsspp.
LIBRETRO_FLYCAST_GL_LIBS = $(BRICK_PRO_VENDOR_DIR)/gpu/lib
LIBRETRO_FLYCAST_FLAGS = $(LIBRETRO_CORES_CPU_FLAGS) -idirafter $(@D)/pocketos-gles -idirafter $(SDL2_DIR)/src/video/khronos

# -fno-gnu-unique: as in libretro-ppsspp.
LIBRETRO_FLYCAST_CONF_OPTS = \
	-DLIBRETRO=ON \
	-DUSE_GLES=ON \
	-DUSE_VULKAN=OFF \
	-DUSE_OPENMP=OFF \
	-DUSE_LUA=OFF \
	-DUSE_BREAKPAD=OFF \
	-DUSE_HOST_LIBZIP=OFF \
	-DUSE_ALSA=OFF \
	-DUSE_LIBAO=OFF \
	-DUSE_PULSEAUDIO=OFF \
	-DBUILD_SHARED_LIBS=OFF \
	-DCMAKE_C_FLAGS="$(TARGET_CFLAGS) $(LIBRETRO_FLYCAST_FLAGS)" \
	-DCMAKE_CXX_FLAGS="$(TARGET_CXXFLAGS) $(LIBRETRO_FLYCAST_FLAGS) -fno-gnu-unique" \
	-DCMAKE_SHARED_LINKER_FLAGS="$(TARGET_LDFLAGS) -L$(LIBRETRO_FLYCAST_GL_LIBS) -Wl,-rpath-link,$(LIBRETRO_FLYCAST_GL_LIBS)"

LIBRETRO_FLYCAST_BUILD_OPTS = --target flycast_libretro

define LIBRETRO_FLYCAST_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/buildroot-build/flycast_libretro.so)
endef

$(eval $(cmake-package))
