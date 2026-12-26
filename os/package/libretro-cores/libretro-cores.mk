# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# libretro-cores: shared helpers for the os/package/libretro-* core packages.
# Defines no package of its own; see docs/libretro-cores.md.
#
################################################################################

# The UI's libretro host (frontend/src/domains/games/retroarch.c, find_core)
# searches /usr/lib/libretro before /usr/share/libretro/cores and /mnt/SD1/cores.
LIBRETRO_CORES_DIR = /usr/lib/libretro

# Allwinner A133P = 4x Cortex-A53. On AArch64 NEON (Advanced SIMD) is
# mandatory, so -mcpu=cortex-a53 is all the cores need; the Buildroot toolchain
# already defaults to it, repeated so upstream "platform=unix" flags keep it.
LIBRETRO_CORES_CPU_FLAGS = -mcpu=cortex-a53

# CFLAGS/CXXFLAGS/LDFLAGS go through the environment (not the make command
# line) so the upstream Makefiles' own "CFLAGS += ..." still apply.
LIBRETRO_CORES_MAKE_ENV = \
	$(TARGET_MAKE_ENV) \
	CFLAGS="$(TARGET_CFLAGS) $(LIBRETRO_CORES_CPU_FLAGS)" \
	CXXFLAGS="$(TARGET_CXXFLAGS) $(LIBRETRO_CORES_CPU_FLAGS)" \
	LDFLAGS="$(TARGET_LDFLAGS)"

LIBRETRO_CORES_MAKE_OPTS = \
	platform=unix \
	CC="$(TARGET_CC)" \
	CXX="$(TARGET_CXX)" \
	AR="$(TARGET_AR)"

# $(1): directory of the libretro Makefile, $(2): Makefile name,
# $(3): extra make variables. "clean" runs as its own command before the
# build (never "clean all" under -j), per AGENTS.md.
define LIBRETRO_CORES_BUILD
	$(LIBRETRO_CORES_MAKE_ENV) $(MAKE) -C $(1) -f $(2) $(LIBRETRO_CORES_MAKE_OPTS) $(3) clean
	$(LIBRETRO_CORES_MAKE_ENV) $(MAKE) -C $(1) -f $(2) $(LIBRETRO_CORES_MAKE_OPTS) $(3)
endef

# $(1): built <core>_libretro.so. Buildroot's target-finalize strips it
# (BR2_STRIP_strip=y).
define LIBRETRO_CORES_INSTALL
	$(INSTALL) -D -m 0644 $(1) $(TARGET_DIR)$(LIBRETRO_CORES_DIR)/$(notdir $(1))
endef

# Cores too big for the 256 MiB A/B rootfs slot (fbneo, mame2003_plus) go to
# the ROMS (exFAT) partition instead: the package installs the stripped .so to
# $(BINARIES_DIR)/roms-partition/cores/, scripts/build-image.sh copies that
# tree into roms.vfat, and S06pocket-growroms keeps it across the first-boot
# reformat. The UI finds them in /mnt/SD1/cores (find_core). OTA never touches
# them. $(1): built <core>_libretro.so.
LIBRETRO_CORES_SD_DIR = $(BINARIES_DIR)/roms-partition/cores

define LIBRETRO_CORES_INSTALL_SD
	$(INSTALL) -D -m 0644 $(1) $(LIBRETRO_CORES_SD_DIR)/$(notdir $(1))
	$(TARGET_STRIP) --strip-unneeded $(LIBRETRO_CORES_SD_DIR)/$(notdir $(1))
	rm -f $(TARGET_DIR)$(LIBRETRO_CORES_DIR)/$(notdir $(1))
endef
