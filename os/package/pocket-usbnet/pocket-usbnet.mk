# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# pocket-usbnet: PocketOS USB debugging backend (Rust, Buildroot cargo-package)
# plus the A133 4.9.191 CDC ECM gadget function modules built against the
# Allwinner vendor kernel source (scripts/build-usb-gadget-modules.sh).
#
################################################################################

POCKET_USBNET_VERSION = 0.1.0
POCKET_USBNET_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/../daemons/pocket-usbnet
POCKET_USBNET_SITE_METHOD = local
POCKET_USBNET_LICENSE = AGPL-3.0-only
POCKET_USBNET_LICENSE_FILES = LICENSE
# Never copy a desktop build tree (x86-64 objects) or a stale vendor dir into the build.
POCKET_USBNET_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude=/target --exclude=/VENDOR --exclude=/.cargo

# SITE_METHOD=local skips Buildroot's download step and with it the "cargo"
# download post-process: vendor here, before the (--offline --locked) build.
# Crates are cached in $(DL_DIR)/br-cargo-home exactly like pocket-webd.
define POCKET_USBNET_VENDOR_CRATES
	mkdir -p $(@D)/.cargo $(BR_CARGO_HOME)
	cd $(@D) && if ! cmp -s Cargo.lock VENDOR/.br-Cargo.lock || [ ! -s .cargo/config.toml ]; then \
		rm -rf VENDOR && \
		$(HOST_MAKE_ENV) CARGO_HOME=$(BR_CARGO_HOME) \
		flock $(BR_CARGO_HOME)/.br-lock \
		cargo vendor --manifest-path Cargo.toml --locked VENDOR \
		> .cargo/config.toml.tmp && mv .cargo/config.toml.tmp .cargo/config.toml && \
		cp Cargo.lock VENDOR/.br-Cargo.lock; fi
endef
POCKET_USBNET_PRE_BUILD_HOOKS += POCKET_USBNET_VENDOR_CRATES

# Build the vendor-ABI CDC ECM modules; cached under build/kmod.
define POCKET_USBNET_BUILD_KMOD
	BR2_DL_DIR=$(BR2_DL_DIR) CROSS_COMPILE=$(TARGET_CROSS) \
		$(BR2_EXTERNAL_POCKETOS_PATH)/../scripts/build-usb-gadget-modules.sh
endef
POCKET_USBNET_PRE_BUILD_HOOKS += POCKET_USBNET_BUILD_KMOD

# Size-first release profile for the A133P.
POCKET_USBNET_CARGO_ENV = \
	CARGO_PROFILE_RELEASE_OPT_LEVEL=s \
	CARGO_PROFILE_RELEASE_LTO=true \
	CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 \
	CARGO_PROFILE_RELEASE_PANIC=abort \
	CARGO_PROFILE_RELEASE_STRIP=true

define POCKET_USBNET_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 \
		$(@D)/target/$(RUSTC_TARGET_NAME)/$(if $(BR2_ENABLE_DEBUG),debug,release)/pocket-usbnet \
		$(TARGET_DIR)/usr/bin/pocket-usbnet
	$(INSTALL) -D -m 0644 \
		$(BR2_EXTERNAL_POCKETOS_PATH)/../build/kmod/extmod-a133/u_ether.ko \
		$(TARGET_DIR)/lib/modules/4.9.191/extra/u_ether.ko
	$(INSTALL) -D -m 0644 \
		$(BR2_EXTERNAL_POCKETOS_PATH)/../build/kmod/extmod-a133/usb_f_ecm.ko \
		$(TARGET_DIR)/lib/modules/4.9.191/extra/usb_f_ecm.ko
endef

$(eval $(cargo-package))
