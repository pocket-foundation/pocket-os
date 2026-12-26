# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# pocket-netfs: PocketOS SMB / FTP client for Files -> network (Rust, cargo-package)
#
# Same pattern as pocket-webd: Buildroot 2024.02.9 provides host-rust-bin
# 1.74.1, the crate declares rust-version = 1.74 and its Cargo.lock (v3) is
# resolved for that toolchain.
#
################################################################################

POCKET_NETFS_VERSION = 0.1.0
POCKET_NETFS_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/../daemons/pocket-netfs
POCKET_NETFS_SITE_METHOD = local
POCKET_NETFS_LICENSE = AGPL-3.0-only
POCKET_NETFS_LICENSE_FILES = LICENSE
POCKET_NETFS_DEPENDENCIES = libsmb2
# Never copy a desktop build tree (x86-64 objects) or a stale vendor dir into the build.
POCKET_NETFS_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = --exclude=/target --exclude=/VENDOR --exclude=/.cargo

# SITE_METHOD=local skips Buildroot's download step and with it the "cargo"
# download post-process that vendors crates: vendor here, before the
# (--offline --locked) build. Crates are cached in $(DL_DIR)/br-cargo-home,
# so only the first build needs network access.
# Re-vendor only when Cargo.lock changed: fresh vendored files made cargo
# rebuild every dependency on each dev rebuild (scripts/push-dev.sh --build).
define POCKET_NETFS_VENDOR_CRATES
	mkdir -p $(@D)/.cargo $(BR_CARGO_HOME)
	cd $(@D) && if ! cmp -s Cargo.lock VENDOR/.br-Cargo.lock || [ ! -s .cargo/config.toml ]; then \
		rm -rf VENDOR && \
		$(HOST_MAKE_ENV) CARGO_HOME=$(BR_CARGO_HOME) \
		flock $(BR_CARGO_HOME)/.br-lock \
		cargo vendor --manifest-path Cargo.toml --locked VENDOR \
		> .cargo/config.toml.tmp && mv .cargo/config.toml.tmp .cargo/config.toml && \
		cp Cargo.lock VENDOR/.br-Cargo.lock; fi
endef
POCKET_NETFS_PRE_BUILD_HOOKS += POCKET_NETFS_VENDOR_CRATES

# Size-first release profile (PKG_CARGO_ENV sets the profile from BR2_OPTIMIZE_*;
# these come later and win). libsmb2 comes from the target sysroot (build.rs
# links -lsmb2; the cross linker searches the sysroot already).
POCKET_NETFS_CARGO_ENV = \
	CARGO_PROFILE_RELEASE_OPT_LEVEL=s \
	CARGO_PROFILE_RELEASE_LTO=true \
	CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 \
	CARGO_PROFILE_RELEASE_PANIC=abort \
	CARGO_PROFILE_RELEASE_STRIP=true

# Install only the binary (cargo install would also drop .crates.toml/.crates2.json into /usr).
define POCKET_NETFS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 \
		$(@D)/target/$(RUSTC_TARGET_NAME)/$(if $(BR2_ENABLE_DEBUG),debug,release)/pocket-netfs \
		$(TARGET_DIR)/usr/bin/pocket-netfs
endef

$(eval $(cargo-package))
