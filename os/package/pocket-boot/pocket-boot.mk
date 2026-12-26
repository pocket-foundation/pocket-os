# SPDX-License-Identifier: AGPL-3.0-only
POCKET_BOOT_VERSION = 0.1.0
POCKET_BOOT_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/../daemons/pocket-boot
POCKET_BOOT_SITE_METHOD = local
POCKET_BOOT_LICENSE = AGPL-3.0-only
POCKET_BOOT_LICENSE_FILES = LICENSE
POCKET_BOOT_DEPENDENCIES = alsa-lib

define POCKET_BOOT_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(POCKETOS_DEVICE_OPTS) clean
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) \
		CC="$(TARGET_CC)" \
		$(POCKETOS_DEVICE_OPTS) \
		PKG_CONFIG="$(PKG_CONFIG_HOST_BINARY)" \
		CFLAGS="$(TARGET_CFLAGS) -O2 -Wall -Wextra -std=c11" \
		LDFLAGS="$(TARGET_LDFLAGS)"
endef

# The rest plate is the same BMP U-Boot shows (frame 0 of the animation); the
# BOOT partition copy is not mounted yet when S02pocket-boot starts.
define POCKET_BOOT_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/pocket-boot $(TARGET_DIR)/usr/bin/pocket-boot
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_POCKETOS_PATH)/board/$(POCKETOS_DEVICE)/bootlogo.bmp \
		$(TARGET_DIR)/usr/share/pocketos/bootlogo.bmp
endef

$(eval $(generic-package))
