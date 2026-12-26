# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# brick-pro-vendor: prebuilt TrimUI Brick Pro GPU / Wi-Fi / BT vendor binaries
# Blobs live in device/brick-pro-vendor/ (provenance: its NOTICE).
#
################################################################################

BRICK_PRO_VENDOR_VERSION = muos-2606.0
BRICK_PRO_VENDOR_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/../device/brick-pro-vendor
BRICK_PRO_VENDOR_SITE_METHOD = local
BRICK_PRO_VENDOR_LICENSE = Proprietary (vendor firmware/userspace), GPL-2.0 (xradio modules), Dual MIT/GPL (PowerVR modules)
BRICK_PRO_VENDOR_LICENSE_FILES = NOTICE
# Redistribution rights are unclear: keep the binaries out of legal-info.
BRICK_PRO_VENDOR_REDISTRIBUTE = NO
BRICK_PRO_VENDOR_DEPENDENCIES = host-kmod

BRICK_PRO_VENDOR_KVER = 4.9.191
BRICK_PRO_VENDOR_MODDIR = $(TARGET_DIR)/lib/modules/$(BRICK_PRO_VENDOR_KVER)/extra
BRICK_PRO_VENDOR_PKGDIR = $(BR2_EXTERNAL_POCKETOS_PATH)/package/brick-pro-vendor

BRICK_PRO_VENDOR_GPU_LIBS = libEGL.so libGLESv2.so libGLES_CM.so libIMGegl.so \
	libsrv_um.so libusc.so libglslcompiler.so libpvrNULL_WSEGL.so

ifeq ($(BR2_PACKAGE_BRICK_PRO_VENDOR_GPU),y)
define BRICK_PRO_VENDOR_INSTALL_GPU
	$(INSTALL) -D -m 0644 $(@D)/gpu/modules/pvrsrvkm.ko $(BRICK_PRO_VENDOR_MODDIR)/pvrsrvkm.ko
	$(INSTALL) -D -m 0644 $(@D)/gpu/modules/dc_sunxi.ko $(BRICK_PRO_VENDOR_MODDIR)/dc_sunxi.ko
	$(foreach l,$(BRICK_PRO_VENDOR_GPU_LIBS),$(INSTALL) -D -m 0755 $(@D)/gpu/lib/$(l) $(TARGET_DIR)/usr/lib/$(l)$(sep))
	# SONAME links that SDL2, gl4es and PortMaster ports dlopen (same as muOS).
	ln -sf libEGL.so $(TARGET_DIR)/usr/lib/libEGL.so.1
	ln -sf libGLESv2.so $(TARGET_DIR)/usr/lib/libGLESv2.so.2
	ln -sf libGLES_CM.so $(TARGET_DIR)/usr/lib/libGLES_CM.so.1
	ln -sf libGLES_CM.so $(TARGET_DIR)/usr/lib/libGLESv1_CM.so
	ln -sf libGLES_CM.so $(TARGET_DIR)/usr/lib/libGLESv1_CM.so.1
	$(INSTALL) -D -m 0755 $(@D)/gpu/bin/pvrsrvctl $(TARGET_DIR)/usr/bin/pvrsrvctl
	$(INSTALL) -D -m 0644 $(@D)/gpu/firmware/rgx.fw.22.102.54.38 $(TARGET_DIR)/lib/firmware/rgx.fw.22.102.54.38
	$(INSTALL) -D -m 0644 $(@D)/gpu/firmware/rgx.sh.22.102.54.38 $(TARGET_DIR)/lib/firmware/rgx.sh.22.102.54.38
	$(INSTALL) -D -m 0644 $(BRICK_PRO_VENDOR_PKGDIR)/brick-pro-gpu.conf $(TARGET_DIR)/etc/modprobe.d/brick-pro-gpu.conf
	$(INSTALL) -D -m 0755 $(BRICK_PRO_VENDOR_PKGDIR)/S08pocket-gpu $(TARGET_DIR)/etc/init.d/S08pocket-gpu
endef

# SDL2 for ports: the fbdev EGL "mali" video driver (os/patches/sdl2) and the GLES2
# renderer. SDL dlopens libEGL/libGLESv2 at run time and compiles against its bundled
# Khronos headers (src/video/khronos), so it needs no staging libs and no
# BR2_PACKAGE_HAS_LIBGLES provider (which would also switch other packages to GLES).
# Keep "dummy": pocketos-ui draws through it. GLES1 renderer off (no GLES/gl.h; ES1
# contexts still work, SDL dlopens libGLESv1_CM). Existing output trees need
# "make sdl2-dirclean sdl2" (build-image.sh --dev=sdl2) to pick this up.
SDL2_CONF_ENV += CPPFLAGS="$(TARGET_CPPFLAGS) -idirafter $(@D)/src/video/khronos"
SDL2_CONF_OPTS += --enable-video-dummy --enable-video-fbegl \
	--enable-video-opengles --disable-video-opengles1 --enable-video-opengles2
endif

ifeq ($(BR2_PACKAGE_BRICK_PRO_VENDOR_WIFI),y)
define BRICK_PRO_VENDOR_INSTALL_WIFI
	$(foreach m,xradio_mac xradio_core xradio_wlan,$(INSTALL) -D -m 0644 $(@D)/wifi/modules/$(m).ko $(BRICK_PRO_VENDOR_MODDIR)/$(m).ko$(sep))
	$(foreach f,boot_xr829.bin fw_xr829.bin sdd_xr829.bin etf_xr829.bin,$(INSTALL) -D -m 0644 $(@D)/wifi/firmware/$(f) $(TARGET_DIR)/lib/firmware/$(f)$(sep))
	$(INSTALL) -D -m 0755 $(BRICK_PRO_VENDOR_PKGDIR)/S25pocket-wifi $(TARGET_DIR)/etc/init.d/S25pocket-wifi
endef
endif

ifeq ($(BR2_PACKAGE_BRICK_PRO_VENDOR_BT),y)
define BRICK_PRO_VENDOR_INSTALL_BT
	$(INSTALL) -D -m 0644 $(@D)/bt/firmware/fw_xr829_bt.bin $(TARGET_DIR)/lib/firmware/fw_xr829_bt.bin
	$(INSTALL) -D -m 0755 $(@D)/bt/bin/rtk_hciattach $(TARGET_DIR)/usr/bin/rtk_hciattach
	$(INSTALL) -D -m 0755 $(BRICK_PRO_VENDOR_PKGDIR)/pocket-bt-attach $(TARGET_DIR)/usr/libexec/pocketos/pocket-bt-attach
endef
endif

define BRICK_PRO_VENDOR_INSTALL_TARGET_CMDS
	$(BRICK_PRO_VENDOR_INSTALL_GPU)
	$(BRICK_PRO_VENDOR_INSTALL_WIFI)
	$(BRICK_PRO_VENDOR_INSTALL_BT)
endef

# No Buildroot kernel package, so nothing else runs depmod. Run it at
# target-finalize (after every package) so modules.dep/.alias/.bin exist for
# busybox modprobe (pocket-net) and eudev's libkmod.
define BRICK_PRO_VENDOR_DEPMOD
	if [ -d $(TARGET_DIR)/lib/modules/$(BRICK_PRO_VENDOR_KVER) ]; then \
		$(HOST_DIR)/sbin/depmod -a -b $(TARGET_DIR) $(BRICK_PRO_VENDOR_KVER); \
	fi
endef
BRICK_PRO_VENDOR_TARGET_FINALIZE_HOOKS += BRICK_PRO_VENDOR_DEPMOD

$(eval $(generic-package))
