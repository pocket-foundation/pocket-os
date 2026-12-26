# SPDX-License-Identifier: AGPL-3.0-only
# The handheld: packages that compile for one pass $(POCKETOS_DEVICE_OPTS) to make (devices/device.mk).
POCKETOS_DEVICE = $(call qstrip,$(BR2_POCKETOS_DEVICE))
POCKETOS_DEVICE_OPTS = DEVICE=$(POCKETOS_DEVICE) DEVICES_DIR=$(BR2_EXTERNAL_POCKETOS_PATH)/../devices

include $(sort $(wildcard $(BR2_EXTERNAL_POCKETOS_PATH)/package/*/*.mk))
