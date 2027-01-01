# SPDX-License-Identifier: AGPL-3.0-only
POCKETOS_UI_VERSION = 0.1.0
POCKETOS_UI_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/../frontend
POCKETOS_UI_SITE_METHOD = local
# Desktop build output never goes into the cross build (clean below removes it anyway);
# nor does the desktop copy of the CJK font (scripts/fetch-cjk-font.sh): the
# image gets it from the pocketos-font-cjk package.
POCKETOS_UI_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude /build --exclude /pocketos-ui \
	--exclude /assets/fonts/NotoSansCJKsc-Regular.otf
POCKETOS_UI_LICENSE = AGPL-3.0-only
POCKETOS_UI_LICENSE_FILES = LICENSE
POCKETOS_UI_DEPENDENCIES = sdl2 freetype mpv zlib mupdf libarchive jpeg

# The reader only needs MuPDF's PDF engine: drop the embedded Noto / CJK /
# SIL fallback fonts (base-14 stay), ICC colour management and the other
# document handlers, so libmupdf.so stays a few MB instead of tens of MB.
# Command-line XCFLAGS override the package's environment one.
MUPDF_MAKE_OPTS += XCFLAGS="$(TARGET_CFLAGS) -DTOFU -DTOFU_CJK -DNO_ICC \
	-DFZ_ENABLE_XPS=0 -DFZ_ENABLE_SVG=0 -DFZ_ENABLE_CBZ=0 -DFZ_ENABLE_IMG=0 \
	-DFZ_ENABLE_HTML=0 -DFZ_ENABLE_EPUB=0 -DFZ_ENABLE_JS=0 \
	-DFZ_ENABLE_OCR_OUTPUT=0 -DFZ_ENABLE_DOCX_OUTPUT=0 -DFZ_ENABLE_ODT_OUTPUT=0"

# Dev pushes (build-image.sh --dev) pass POCKETOS_DEV_INCREMENTAL=1: keep the cross
# objects (only ever aarch64: /build and the desktop binary are rsync-excluded above;
# -MMD deps catch header edits). Every image build still cleans first.
define POCKETOS_UI_BUILD_CMDS
	$(if $(POCKETOS_DEV_INCREMENTAL),,$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(POCKETOS_DEVICE_OPTS) clean)
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) \
		CC="$(TARGET_CC)" \
		PKG_CONFIG="$(PKG_CONFIG_HOST_BINARY)" \
		MUSICD_DIR="$(BR2_EXTERNAL_POCKETOS_PATH)/../daemons/pocket-musicd" \
		$(POCKETOS_DEVICE_OPTS)
endef

define POCKETOS_UI_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/pocketos-ui $(TARGET_DIR)/usr/bin/pocketos-ui
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/fonts
	$(INSTALL) -m 0644 $(@D)/assets/fonts/*.ttf $(TARGET_DIR)/usr/share/pocketos/fonts/
	# UI sounds (core/sfx.c) + boot.wav (played by pocket-boot)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/sounds
	$(INSTALL) -m 0644 $(@D)/assets/sounds/*.wav $(TARGET_DIR)/usr/share/pocketos/sounds/
	# Brand art (core/logo.c; scripts/make-logo-assets.py)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/logo
	$(INSTALL) -m 0644 $(@D)/assets/logo/*.png $(TARGET_DIR)/usr/share/pocketos/logo/
	# Stock lock screen wallpapers (core/wallpaper.c; scripts/gen-wallpapers.py)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/wallpapers
	$(INSTALL) -m 0644 $(@D)/assets/wallpapers/*.png $(TARGET_DIR)/usr/share/pocketos/wallpapers/
	# Console Home app pictures (core/app_icon.c)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/app-icons
	$(INSTALL) -m 0644 $(@D)/assets/app-icons/*.png $(TARGET_DIR)/usr/share/pocketos/app-icons/
	# "Check the controls" (domains/settings/settings_check_draw.c)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/controls
	$(INSTALL) -m 0644 $(@D)/assets/controls/*.png $(TARGET_DIR)/usr/share/pocketos/controls/
	# Games shelf system icons (domains/games/games_sysart.c; private build, user decision 2026-12-21)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/system-icons
	$(INSTALL) -m 0644 $(@D)/assets/system-icons/*.png $(TARGET_DIR)/usr/share/pocketos/system-icons/
	# Handheld bezels and their credits (domains/games/retroarch_bezel.c, user decision 2026-12-23)
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/bezels
	$(INSTALL) -m 0644 $(@D)/assets/bezels/*.png $(@D)/assets/bezels/CREDITS.md $(TARGET_DIR)/usr/share/pocketos/bezels/
	# Licence notice shown in settings > system > about > licences (settings_about.c, ~5 KB)
	$(INSTALL) -D -m 0644 $(BR2_EXTERNAL_POCKETOS_PATH)/../NOTICE $(TARGET_DIR)/usr/share/pocketos/NOTICE
endef

$(eval $(generic-package))
