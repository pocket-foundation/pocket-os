# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# pocketos-pulse-simple: libpulse-simple.so.0 on ALSA (PortMaster port libraries)
#
################################################################################

POCKETOS_PULSE_SIMPLE_VERSION = 1.0
POCKETOS_PULSE_SIMPLE_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/package/pocketos-pulse-simple/src
POCKETOS_PULSE_SIMPLE_SITE_METHOD = local
POCKETOS_PULSE_SIMPLE_LICENSE = MIT
POCKETOS_PULSE_SIMPLE_DEPENDENCIES = alsa-lib

define POCKETOS_PULSE_SIMPLE_BUILD_CMDS
	$(MAKE) -C $(@D) clean
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) CC="$(TARGET_CC)" CFLAGS="$(TARGET_CFLAGS)" LDFLAGS="$(TARGET_LDFLAGS)" all
endef

define POCKETOS_PULSE_SIMPLE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/libpulse-simple.so.0 $(TARGET_DIR)/usr/lib/libpulse-simple.so.0
endef

$(eval $(generic-package))
