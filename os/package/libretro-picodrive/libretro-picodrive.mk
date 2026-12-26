# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-picodrive
#
################################################################################

LIBRETRO_PICODRIVE_VERSION = 1890c2932234c9d30f4cd3851d02228baae8f09e
# git (not the GitHub archive): emu2413, libchdr and dr_libs are submodules.
LIBRETRO_PICODRIVE_SITE = https://github.com/libretro/picodrive.git
LIBRETRO_PICODRIVE_SITE_METHOD = git
LIBRETRO_PICODRIVE_GIT_SUBMODULES = YES
LIBRETRO_PICODRIVE_LICENSE = PicoDrive non-commercial licence
LIBRETRO_PICODRIVE_LICENSE_FILES = COPYING

# ARCH=aarch64 selects the AArch64 SH2 dynarec (use_sh2drc) for 32X.
define LIBRETRO_PICODRIVE_BUILD_CMDS
	$(call LIBRETRO_CORES_BUILD,$(@D),Makefile.libretro,ARCH=aarch64)
endef

define LIBRETRO_PICODRIVE_INSTALL_TARGET_CMDS
	$(call LIBRETRO_CORES_INSTALL,$(@D)/picodrive_libretro.so)
endef

$(eval $(generic-package))
