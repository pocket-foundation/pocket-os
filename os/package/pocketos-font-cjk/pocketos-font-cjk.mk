# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# pocketos-font-cjk: Noto Sans CJK SC Regular, the UI's CJK fallback face
#
# Data, not code: one unmodified OTF from the noto-cjk release tag plus its
# OFL licence, both checked against pocketos-font-cjk.hash. Single files, not
# an archive, so the extract step just copies them. The desktop preview gets
# the same file from scripts/fetch-cjk-font.sh (same URL and hash).
#
# Installed into the rootfs (user decision 2026-12-12, with the 1 GiB A/B slots):
# /usr/share/pocketos/fonts/NotoSansCJKsc-Regular.otf (+ its OFL text). The UI opens it
# lazily on the first CJK glyph. A copy in /mnt/SD1/.pocketos/fonts/ is still honoured
# (font_fallback.c) for devices still on the old 256 MB slots.
#
################################################################################

POCKETOS_FONT_CJK_VERSION = Sans2.004
POCKETOS_FONT_CJK_SITE = https://github.com/notofonts/noto-cjk/raw/$(POCKETOS_FONT_CJK_VERSION)/Sans/OTF/SimplifiedChinese
POCKETOS_FONT_CJK_SOURCE = NotoSansCJKsc-Regular.otf
POCKETOS_FONT_CJK_EXTRA_DOWNLOADS = https://github.com/notofonts/noto-cjk/raw/$(POCKETOS_FONT_CJK_VERSION)/LICENSE
POCKETOS_FONT_CJK_LICENSE = OFL-1.1
POCKETOS_FONT_CJK_LICENSE_FILES = LICENSE

define POCKETOS_FONT_CJK_EXTRACT_CMDS
	cp $(POCKETOS_FONT_CJK_DL_DIR)/NotoSansCJKsc-Regular.otf $(@D)/
	cp $(POCKETOS_FONT_CJK_DL_DIR)/LICENSE $(@D)/
endef

define POCKETOS_FONT_CJK_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0644 $(@D)/NotoSansCJKsc-Regular.otf $(TARGET_DIR)/usr/share/pocketos/fonts/NotoSansCJKsc-Regular.otf
	$(INSTALL) -D -m 0644 $(@D)/LICENSE $(TARGET_DIR)/usr/share/pocketos/fonts/NotoSansCJK-LICENSE.txt
	rm -rf $(BINARIES_DIR)/roms-partition/.pocketos/fonts
endef

$(eval $(generic-package))
