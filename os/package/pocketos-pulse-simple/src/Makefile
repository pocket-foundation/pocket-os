# SPDX-License-Identifier: MIT
CC ?= cc
override CFLAGS += -O2 -Wall -Wextra -Werror -std=c11 -Werror=implicit-function-declaration -fPIC -fvisibility=hidden -D_POSIX_C_SOURCE=200809L
override LDFLAGS += -shared -Wl,-soname,libpulse-simple.so.0 -Wl,--version-script=libpulse-simple.map -Wl,-z,now -Wl,--no-undefined
LIB = libpulse-simple.so.0

all: $(LIB)
$(LIB): pulse_simple.c libpulse-simple.map
	$(CC) $(CFLAGS) -o $@ pulse_simple.c $(LDFLAGS) -lasound
clean:
	rm -f $(LIB)
.PHONY: all clean
