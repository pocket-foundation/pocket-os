# SPDX-License-Identifier: AGPL-3.0-only
POCKET_MUSICD_VERSION = 0.1.0
POCKET_MUSICD_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/../daemons/pocket-musicd
POCKET_MUSICD_SITE_METHOD = local
POCKET_MUSICD_LICENSE = AGPL-3.0-only
POCKET_MUSICD_LICENSE_FILES = LICENSE
# FFmpeg decodes Opus, AAC / ALAC (.m4a) and Ogg Vorbis (ffdec.c); mpv needs it anyway.
POCKET_MUSICD_DEPENDENCIES = ffmpeg host-pkgconf

define POCKET_MUSICD_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) clean
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) \
		CC="$(TARGET_CC)" \
		PKG_CONFIG="$(PKG_CONFIG_HOST_BINARY)" \
		CFLAGS="$(TARGET_CFLAGS) -O2 -Wall -Wextra -std=c11"
endef

define POCKET_MUSICD_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/pocket-musicd $(TARGET_DIR)/usr/bin/pocket-musicd
endef

$(eval $(generic-package))
