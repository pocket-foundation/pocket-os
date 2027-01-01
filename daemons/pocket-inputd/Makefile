CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -std=c11

# The handheld (devices/README.md): device.h and the button wiring
DEVICES_DIR ?= ../../devices
all:   # stays the default goal
include $(DEVICES_DIR)/device.mk
override CFLAGS += -I. -I$(DEVICE_H_DIR)
override LDFLAGS += -lm

SRCS = main.c sunxi_gpio.c i2c_stick.c uinput_pad.c port_watchdog.c jack.c gpio_irq.c input_conf.c hotkey.c debounce.c run_watch.c side_switch.c port_levels.c port_osd.c port_rest.c port_side.c port_sys.c rumble.c pad_test.c boards/$(DEVICE).c
OBJS = $(SRCS:.c=.o)
TARGET = pocket-inputd

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)

%.o: %.c $(DEVICE_H)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(TARGET) $(DEVICE_H)
