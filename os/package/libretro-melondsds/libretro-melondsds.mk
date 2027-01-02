# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-melondsds
#
################################################################################

# melonDS DS, the maintained libretro core (libretro/melonDS is a much older melonDS).
LIBRETRO_MELONDSDS_VERSION = 1.4.0
LIBRETRO_MELONDSDS_SITE = https://github.com/JesseTG/melonds-ds/archive/refs/tags
LIBRETRO_MELONDSDS_SOURCE = v$(LIBRETRO_MELONDSDS_VERSION).tar.gz
LIBRETRO_MELONDSDS_LICENSE = GPL-3.0+
LIBRETRO_MELONDSDS_LICENSE_FILES = LICENSE
LIBRETRO_MELONDSDS_SUPPORTS_IN_SOURCE_BUILD = NO

# Its CMake downloads its parts while it configures. Here they are ordinary downloads with a checksum, each at the commit
# cmake/FetchDependencies.cmake of this version asks for: compare them when the version changes. <name>=<repository>=<commit>
LIBRETRO_MELONDSDS_PARTS = \
	melonDS=JesseTG/melonDS=16f127dbb587a73371827ce79689c5d237c4b59b \
	libretro-common=libretro/libretro-common=fa8a1b572a444fcb552007019f8caf68281108aa \
	embed-binaries=andoalon/embed-binaries=078b62beba97e8192c99bfb16d5e17220cfc7598 \
	glm=g-truc/glm=6f14f4792a0cde5d0cf2c910506724d61cb95834 \
	libslirp=JesseTG/libslirp-mirror=e61dbd459c8c06607b3a84694489427e8ec60f17 \
	pntr=robloach/pntr=a47fe167703b0ac3bfad00785b20b0dce6712509 \
	fmt=fmtlib/fmt=1be298e1bd68957e4cd352e1f676f00e07dcfb57 \
	yamc=yohhoy/yamc=4e015a7e8eb0d61c34e6928676c8c78881a72d73 \
	span-lite=martinmoene/span-lite=f63fe2974943b5f555b928b10d910e457fbb93d4 \
	date=HowardHinnant/date=179a6b921ccd6179b5b04dce812a89f71a51b4df \
	zlib=madler/zlib=da607da739fa6047df13e66a2af6b8bec7c2a498

LIBRETRO_MELONDSDS_PART = $(word $(2),$(subst =, ,$(1)))
# Where FetchContent would have put it.
LIBRETRO_MELONDSDS_FOLDER = $(shell echo $(call LIBRETRO_MELONDSDS_PART,$(1),1) | tr A-Z a-z)-src
LIBRETRO_MELONDSDS_EXTRA_DOWNLOADS = $(foreach p,$(LIBRETRO_MELONDSDS_PARTS),\
	https://github.com/$(call LIBRETRO_MELONDSDS_PART,$(p),2)/archive/$(call LIBRETRO_MELONDSDS_PART,$(p),3).tar.gz)

define LIBRETRO_MELONDSDS_EXTRACT_PARTS
	$(foreach p,$(LIBRETRO_MELONDSDS_PARTS),\
		mkdir -p $(@D)/parts/$(call LIBRETRO_MELONDSDS_FOLDER,$(p))$(sep)\
		$(TAR) -xzf $(LIBRETRO_MELONDSDS_DL_DIR)/$(call LIBRETRO_MELONDSDS_PART,$(p),3).tar.gz \
			--strip-components=1 -C $(@D)/parts/$(call LIBRETRO_MELONDSDS_FOLDER,$(p))$(sep))
endef
LIBRETRO_MELONDSDS_POST_EXTRACT_HOOKS += LIBRETRO_MELONDSDS_EXTRACT_PARTS

# What the compiler learned from playing (-fprofile-use): which way the code usually goes, about 10 % speed. It belongs to
# exactly this source, both patches included, in exactly this build folder: where a function has changed it is left out
# without a word. After changing a patch, make it again: docs/libretro-cores.md, "Nintendo DS".
define LIBRETRO_MELONDSDS_PROFILE
	$(TAR) -xzf $(LIBRETRO_MELONDSDS_PKGDIR)profile.tar.gz -C $(@D)
endef
LIBRETRO_MELONDSDS_POST_CONFIGURE_HOOKS += LIBRETRO_MELONDSDS_PROFILE
LIBRETRO_MELONDSDS_PROFILE_FLAGS = -fprofile-use -fprofile-correction -fprofile-partial-training -Wno-missing-profile -Wno-coverage-mismatch

# ENABLE_OPENGL is its own GPU renderers, which want desktop OpenGL; ours (patch 0002) finds GLES when it starts. Its network code stays in, this version does
# not build without it; the UI turns it off (melonds_network_mode in retroarch_opt.c).
# link.T: only retro_* is seen from outside, its zlib and the UI's must not mix.
# -fno-gnu-unique: the core must unload (as in libretro-ppsspp).
LIBRETRO_MELONDSDS_CONF_OPTS = \
	-DFETCHCONTENT_FULLY_DISCONNECTED=ON \
	-DFETCHCONTENT_BASE_DIR=$(@D)/parts \
	-DENABLE_OPENGL=OFF \
	-DENABLE_JIT=ON \
	-DBUILD_SHARED_LIBS=OFF \
	-DCMAKE_MODULE_LINKER_FLAGS="$(TARGET_LDFLAGS) -Wl,--version-script=$(LIBRETRO_MELONDSDS_PKGDIR)link.T" \
	-DCMAKE_C_FLAGS="$(TARGET_CFLAGS) $(LIBRETRO_CORES_CPU_FLAGS) $(LIBRETRO_MELONDSDS_PROFILE_FLAGS)" \
	-DCMAKE_CXX_FLAGS="$(TARGET_CXXFLAGS) $(LIBRETRO_CORES_CPU_FLAGS) -fno-gnu-unique $(LIBRETRO_MELONDSDS_PROFILE_FLAGS)"

LIBRETRO_MELONDSDS_BUILD_OPTS = --target melondsds_libretro

define LIBRETRO_MELONDSDS_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/buildroot-build/src/libretro/melondsds_libretro.so)
endef

$(eval $(cmake-package))
