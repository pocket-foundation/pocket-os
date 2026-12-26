# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# pocketos-cedarc: A133P video engine (CedarX VE) H.264 / HEVC decode for FFmpeg/mpv
#
# Allwinner libcedarc ported to glibc by CalvinXu17 (pinned commit): the open
# framework (libvdecoder, libcdc_base, libMemAdapter) is built here; the closed
# libs (libVE: binary-patched Android build; libvideoengine, libawh264,
# libawh265 and the bionic shims libcwrapper/liblogwrapper) come prebuilt from
# the same repo. Everything goes to /usr/lib/cedarc (the plugin loader scans
# the directory of libvdecoder.so for libaw*.so, so only the H.264 and H.265
# plugins are installed). Headers go to staging for FFmpeg's h264_cedar and
# hevc_cedar decoders (os/patches/ffmpeg), which dlopen() these libs only when
# a video is opened with them: no process loads them otherwise.
# Nothing binary is stored in git; the build downloads the commit and patches
# one instruction of libvideoengine.so (below).
#
################################################################################

POCKETOS_CEDARC_VERSION = e68d4a727085d02d4622d85b5234304349d4e448
POCKETOS_CEDARC_SITE = $(call github,CalvinXu17,libcedarc,$(POCKETOS_CEDARC_VERSION))
# No licence file in the repo: the framework sources say "Copyright (c)
# 2008-2016 Allwinner Technology Co. Ltd. All rights reserved"; the libs in
# library/ are Allwinner binaries. docs/brick-pro-hardware.md, "Video decode".
POCKETOS_CEDARC_LICENSE = Proprietary (Allwinner vendor blobs and framework, no licence file)
POCKETOS_CEDARC_REDISTRIBUTE = NO
POCKETOS_CEDARC_INSTALL_STAGING = YES
POCKETOS_CEDARC_AUTORECONF = YES
POCKETOS_CEDARC_DEPENDENCIES = host-patchelf

# A133 (sun50iw10, "a100" in config/cedarc_config.go): without these the libs
# cannot drive the VE.
POCKETOS_CEDARC_CFLAGS = $(TARGET_CFLAGS) -Wno-error \
	-DCONF_KERNEL_VERSION_4_9 -DCONF_IMG_GPU_USE_COMMON_STRUCT -DCONF_USE_IOMMU \
	-DCONF_KERN_BITWIDE=64 -DCONFIG_VE_IPC_ENABLE -DGPU_ALIGN_STRIDE=32 \
	-DCONF_VE_FREQ_ENABLE_SETUP -DCONF_CERES_VE_FREQ_ENABLE_SETUP \
	-DCONF_PIE_AND_NEWER -DCONF_ARMV7_A_NEON
POCKETOS_CEDARC_CONF_ENV = \
	CFLAGS="$(POCKETOS_CEDARC_CFLAGS)" \
	LDFLAGS="$(TARGET_LDFLAGS) -L$(@D)/library/aarch64-linux-gnu"
POCKETOS_CEDARC_CONF_OPTS = --libdir=/usr/lib/cedarc --disable-static

# Decoder only: no encoder, no OpenMAX.
POCKETOS_CEDARC_SUBDIRS = SUBDIRS="base memory vdecoder"
POCKETOS_CEDARC_MAKE_OPTS = $(POCKETOS_CEDARC_SUBDIRS)

POCKETOS_CEDARC_BLOBS = libVE.so libvideoengine.so libawh264.so libawh265.so libcwrapper.so liblogwrapper.so

# H.265 on the A133 VE (decoder IP 0x30210): libvideoengine's
# CreateSpecificDecoder() only gives the H.265 plugin to a fixed list of VE
# versions, and this glibc build (CedarC v1.2.0, 2019) predates the A133.
# Allwinner's later Android build (library/androidq_64) has 0x30210 in that
# list. The glibc lib compares the version with 0x31010, then 0x30111: the
# second constant (`mov w2, #0x111` at file offset 0x1984) becomes 0x210.
# 0x30111 is not this SoC, so nothing else changes. The bytes are checked
# before and after; docs/brick-pro-hardware.md, "Video decode".
POCKETOS_CEDARC_VE_PATCH_OFF = 6532
define POCKETOS_CEDARC_PATCH_VIDEOENGINE
	test "$$(od -An -tx1 -j $(POCKETOS_CEDARC_VE_PATCH_OFF) -N 8 $(1) | tr -d ' \n')" = 222280526200a072
	printf '\002\102\200\122' | dd of=$(1) bs=1 seek=$(POCKETOS_CEDARC_VE_PATCH_OFF) conv=notrunc 2>/dev/null
	test "$$(od -An -tx1 -j $(POCKETOS_CEDARC_VE_PATCH_OFF) -N 8 $(1) | tr -d ' \n')" = 024280526200a072
endef

# The config path is hard-coded for Android (/vendor/etc).
define POCKETOS_CEDARC_CONF_PATH
	$(SED) 's|/vendor/etc/cedarc.conf|/etc/cedarc.conf|g' \
		$(@D)/base/cdcIniparser/cdcIniparserapi.c $(@D)/base/CdcLog.c
endef
POCKETOS_CEDARC_POST_PATCH_HOOKS += POCKETOS_CEDARC_CONF_PATH

define POCKETOS_CEDARC_INSTALL_STAGING_CMDS
	$(INSTALL) -d $(STAGING_DIR)/usr/include/cedarc
	$(INSTALL) -m 0644 $(@D)/include/*.h $(STAGING_DIR)/usr/include/cedarc/
endef

# `make install` into a scratch DESTDIR so libtool relinks with the
# /usr/lib/cedarc rpath, then copy only the decoder libs.
define POCKETOS_CEDARC_INSTALL_TARGET_CMDS
	rm -rf $(@D)/_inst
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(POCKETOS_CEDARC_SUBDIRS) DESTDIR=$(@D)/_inst install
	rm -rf $(TARGET_DIR)/usr/lib/cedarc
	$(INSTALL) -d $(TARGET_DIR)/usr/lib/cedarc
	$(INSTALL) -m 0755 $(addprefix $(@D)/_inst/usr/lib/cedarc/,libvdecoder.so libcdc_base.so libMemAdapter.so) \
		$(TARGET_DIR)/usr/lib/cedarc/
	# libtool leaves the build tree in the rpath
	$(HOST_DIR)/bin/patchelf --set-rpath /usr/lib/cedarc \
		$(addprefix $(TARGET_DIR)/usr/lib/cedarc/,libvdecoder.so libcdc_base.so libMemAdapter.so)
	$(INSTALL) -m 0755 $(addprefix $(@D)/library/aarch64-linux-gnu/,$(POCKETOS_CEDARC_BLOBS)) \
		$(TARGET_DIR)/usr/lib/cedarc/
	$(call POCKETOS_CEDARC_PATCH_VIDEOENGINE,$(TARGET_DIR)/usr/lib/cedarc/libvideoengine.so)
	# The bionic shims have no DT_SONAME, so once dlopen()ed by path they would
	# not satisfy libVE's NEEDED entries: give them their file names as sonames.
	$(HOST_DIR)/bin/patchelf --set-soname libcwrapper.so $(TARGET_DIR)/usr/lib/cedarc/libcwrapper.so
	$(HOST_DIR)/bin/patchelf --set-soname liblogwrapper.so $(TARGET_DIR)/usr/lib/cedarc/liblogwrapper.so
	printf '%s\n' \
		"libcedarc for Allwinner A133 (glibc) - https://github.com/CalvinXu17/libcedarc" \
		"commit $(POCKETOS_CEDARC_VERSION)" \
		"Built from source: libvdecoder.so libcdc_base.so libMemAdapter.so" \
		"Prebuilt Allwinner binaries from library/aarch64-linux-gnu: $(POCKETOS_CEDARC_BLOBS)" \
		"libvideoengine.so patched at build time: offset 0x1984, 4 bytes 22 22 80 52 -> 02 42 80 52" \
		"  (mov w2, #0x111 -> #0x210: H.265 plugin allowed on VE IP 0x30210, the A133)" \
		"Patched libs (soname only): libcwrapper.so liblogwrapper.so" \
		"Licence: proprietary (Allwinner); the repo ships no licence file." \
		> $(TARGET_DIR)/usr/lib/cedarc/SOURCE
	# Logs: errors only (the stock file logs at debug level).
	$(SED) 's/^\(omx\|vdec\|venc\)_log_level = .*/\1_log_level = 6/' $(@D)/conf/cedarc.conf
	$(INSTALL) -m 0644 -D $(@D)/conf/cedarc.conf $(TARGET_DIR)/etc/cedarc.conf
endef

# Wire FFmpeg's h264_cedar / hevc_cedar decoders (patch in os/patches/ffmpeg, applied through
# BR2_GLOBAL_PATCH_DIR). This file is read after package/ffmpeg/ffmpeg.mk, so
# the configure ordering is added as an extra prerequisite; CONF_OPTS is only
# expanded when the configure step runs.
ifeq ($(BR2_PACKAGE_POCKETOS_CEDARC),y)
FFMPEG_CONF_OPTS += --enable-libcedarc --extra-cflags=-I$(STAGING_DIR)/usr/include/cedarc
$(FFMPEG_TARGET_CONFIGURE): | pocketos-cedarc
endif

$(eval $(autotools-package))
