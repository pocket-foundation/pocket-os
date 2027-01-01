# SPDX-License-Identifier: AGPL-3.0-only
################################################################################
#
# pocketos-cheats: libretro cheat database packed for the in-game cheats menu
#
# Data, not code: the cht/ folder of libretro-database (CC BY-SA 4.0) at a
# pinned commit, packed by scripts/pack-cheats.py (one zlib stream per .cht,
# files unchanged) into /usr/share/pocketos/cheats/<sys>.pak + <sys>.idx.
# SITE_METHOD=local has no download step, so the build fetches the commit
# itself, once: a shallow, blob-less, sparse fetch of that one commit (cht/ +
# the repo root for LICENSE, ~300 MB checked out) cached in
# $(DL_DIR)/pocketos-cheats/<commit>. Later builds work offline. Needs git,
# flock and python3 on the build host (all in the pocketos-builder container).
# PSP: libretro has no list. Its cheats are the CWCheat database of the PPSSPP
# community (cheat.db, collected at POCKETOS_CHEATS_PSP_REPO), packed by
# scripts/pack-psp-cheats.py. It states no licence: shipped by decision of the
# user (2026-12-26); drop these PSP lines if somebody who made it objects.
# Bump the commit: change VERSION, rebuild with `make pocketos-cheats-rebuild`.
#
################################################################################

POCKETOS_CHEATS_VERSION = 493bd57d76085920649f3e2e07fb14c766fc638b
POCKETOS_CHEATS_SITE = $(BR2_EXTERNAL_POCKETOS_PATH)/package/pocketos-cheats
POCKETOS_CHEATS_SITE_METHOD = local
POCKETOS_CHEATS_LICENSE = CC-BY-SA-4.0 (cheat data), AGPL-3.0-only (packer)
POCKETOS_CHEATS_REPO = https://github.com/libretro/libretro-database.git
POCKETOS_CHEATS_CACHE = $(DL_DIR)/pocketos-cheats/$(POCKETOS_CHEATS_VERSION)
POCKETOS_CHEATS_PACKER = $(BR2_EXTERNAL_POCKETOS_PATH)/../scripts/pack-cheats.py
POCKETOS_CHEATS_DC_PACKER = $(BR2_EXTERNAL_POCKETOS_PATH)/../scripts/pack-dreamcast-cheats.py
POCKETOS_CHEATS_SAT_PACKER = $(BR2_EXTERNAL_POCKETOS_PATH)/../scripts/pack-saturn-cheats.py
POCKETOS_CHEATS_PSP_REPO = https://github.com/Saramagrean/CWCheat-Database-Plus-.git
POCKETOS_CHEATS_PSP_VERSION = c8578fc0097b25f8c0b47e86f3a88176d9a96240
POCKETOS_CHEATS_PSP_CACHE = $(DL_DIR)/pocketos-cheats/psp-$(POCKETOS_CHEATS_PSP_VERSION)
POCKETOS_CHEATS_PSP_PACKER = $(BR2_EXTERNAL_POCKETOS_PATH)/../scripts/pack-psp-cheats.py

define POCKETOS_CHEATS_BUILD_CMDS
	mkdir -p $(DL_DIR)/pocketos-cheats
	flock $(DL_DIR)/pocketos-cheats/.lock sh -c '\
		set -e; c="$(POCKETOS_CHEATS_CACHE)"; \
		if [ ! -f "$$c/.complete" ]; then \
			rm -rf "$$c"; \
			git init -q "$$c"; \
			git -C "$$c" remote add origin $(POCKETOS_CHEATS_REPO); \
			git -C "$$c" sparse-checkout set cht; \
			git -C "$$c" fetch -q --depth 1 --filter=blob:none origin $(POCKETOS_CHEATS_VERSION); \
			git -C "$$c" -c advice.detachedHead=false checkout -q --detach FETCH_HEAD; \
			test "$$(git -C "$$c" rev-parse HEAD)" = $(POCKETOS_CHEATS_VERSION); \
			touch "$$c/.complete"; \
		fi; \
		p="$(POCKETOS_CHEATS_PSP_CACHE)"; \
		if [ ! -f "$$p/.complete" ]; then \
			git init -q "$$p"; \
			git -C "$$p" fetch -q --depth 1 $(POCKETOS_CHEATS_PSP_REPO) $(POCKETOS_CHEATS_PSP_VERSION); \
			git -C "$$p" -c advice.detachedHead=false checkout -q --detach FETCH_HEAD; \
			test "$$(git -C "$$p" rev-parse HEAD)" = $(POCKETOS_CHEATS_PSP_VERSION); \
			touch "$$p/.complete"; \
		fi'
	rm -rf $(@D)/out
	python3 -I $(POCKETOS_CHEATS_PACKER) $(POCKETOS_CHEATS_CACHE)/cht $(@D)/out
	python3 -I $(POCKETOS_CHEATS_DC_PACKER) "$(POCKETOS_CHEATS_CACHE)/cht/Sega - Dreamcast" $(@D)/out
	python3 -I $(POCKETOS_CHEATS_SAT_PACKER) "$(POCKETOS_CHEATS_CACHE)/cht/Sega - Saturn" $(@D)/out
	python3 -I $(POCKETOS_CHEATS_PSP_PACKER) $(POCKETOS_CHEATS_PSP_CACHE)/cheat.db $(@D)/out
	git -C $(POCKETOS_CHEATS_CACHE) show $(POCKETOS_CHEATS_VERSION):LICENSE > $(@D)/out/LICENSE
	printf '%s\n' \
		"libretro-database cht/ - $(POCKETOS_CHEATS_REPO)" \
		"commit $(POCKETOS_CHEATS_VERSION)" \
		"licence: Creative Commons Attribution-ShareAlike 4.0 International (LICENSE)" \
		"The .cht files are unchanged; each <system>.pak holds them as zlib streams and" \
		"<system>.idx indexes them by title (PocketOS scripts/pack-cheats.py)." \
		"Changed: dreamcast.pak. Addresses and values became codes, lines that are not" \
		"cheats were left out (PocketOS scripts/pack-dreamcast-cheats.py)." \
		"Changed: saturn.pak. Codes are written one way, master codes and unfinished ones" \
		"were left out, two slips put right (PocketOS scripts/pack-saturn-cheats.py)." \
		"" \
		"psp.pak, psp.idx - $(POCKETOS_CHEATS_PSP_REPO)" \
		"commit $(POCKETOS_CHEATS_PSP_VERSION)" \
		"licence: none stated; not covered by LICENSE. CWCheat codes collected by the" \
		"PPSSPP community, see the README there for the people behind them. Converted" \
		"by PocketOS scripts/pack-psp-cheats.py." \
		> $(@D)/out/SOURCE
endef

define POCKETOS_CHEATS_INSTALL_TARGET_CMDS
	rm -rf $(TARGET_DIR)/usr/share/pocketos/cheats
	mkdir -p $(TARGET_DIR)/usr/share/pocketos/cheats
	$(INSTALL) -m 0644 $(@D)/out/* $(TARGET_DIR)/usr/share/pocketos/cheats/
endef

$(eval $(generic-package))
