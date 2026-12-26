# SPDX-License-Identifier: AGPL-3.0-only
# Included by every Makefile that builds for one handheld. Set before: DEVICES_DIR (this folder).
#   make DEVICE=<folder in devices/>      default: tui-brick-pro
# Gives $(DEVICE_H), device.h with a DEV_<KEY> for each line of device.conf (add -I$(DEVICE_H_DIR) and make
# the objects depend on it), and DEV_SOC, DEV_SOC_FAMILY to choose sources by.
DEVICE ?= tui-brick-pro
DEVICE_CONF  := $(DEVICES_DIR)/$(DEVICE)/device.conf
DEVICE_H_DIR ?= .
DEVICE_H      = $(DEVICE_H_DIR)/device.h
ifeq ($(wildcard $(DEVICE_CONF)),)
$(error unknown DEVICE '$(DEVICE)': no $(DEVICE_CONF))
endif
DEV_SOC        := $(shell sed -n 's/^SOC=//p' $(DEVICE_CONF))
DEV_SOC_FAMILY := $(shell sed -n 's/^SOC_FAMILY=//p' $(DEVICE_CONF))

# Looked at in every build, rewritten only when it differs: another DEVICE rebuilds what uses it.
.PHONY: device-h-check
device-h-check:
$(DEVICE_H): device-h-check
	@mkdir -p $(DEVICE_H_DIR)
	@awk -F= 'BEGIN { print "/* Generated from devices/$(DEVICE)/device.conf by devices/device.mk */"; print "#pragma once" } \
	    /^[A-Z][A-Z0-9_]*=/ { v = substr($$0, length($$1) + 2); gsub(/^"|"$$/, "", v); \
	    if (v !~ /^(0x[0-9A-Fa-f]+|-?[0-9]+)$$/) v = "\"" v "\""; print "#define DEV_" $$1 " " v }' $(DEVICE_CONF) > $@.new
	@if cmp -s $@.new $@; then rm -f $@.new; else mv $@.new $@; fi
