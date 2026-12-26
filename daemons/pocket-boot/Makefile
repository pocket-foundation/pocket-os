CC ?= gcc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -O2 -Wall -Wextra -std=c11

# The handheld (devices/README.md): device.h
DEVICES_DIR ?= ../../devices
all:   # stays the default goal
include $(DEVICES_DIR)/device.mk
override CFLAGS += -I$(DEVICE_H_DIR)
override CFLAGS += $(shell $(PKG_CONFIG) --cflags alsa 2>/dev/null)
override LDFLAGS += $(shell $(PKG_CONFIG) --libs alsa 2>/dev/null || echo -lasound) -lm

SRCS = main.c anim.c scene.c sound.c png.c
OBJS = $(SRCS:.c=.o)
TARGET = pocket-boot

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c anim.h scene.h sound.h png.h $(DEVICE_H)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET) $(DEVICE_H)
