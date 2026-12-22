ROOT_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../../../..)
HOST_DIR := $(ROOT_DIR)/output/host
CC       := $(HOST_DIR)/bin/x86_64-buildroot-linux-gnu-gcc
PKGCONF  := $(HOST_DIR)/bin/pkg-config
STRIP    := $(HOST_DIR)/bin/x86_64-buildroot-linux-gnu-strip
OUT      := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../overlay/usr/bin/myos-welcome)

CFLAGS  := -O2 -Wall -Wextra $(shell $(PKGCONF) --cflags gtk+-3.0)
LDFLAGS := $(shell $(PKGCONF) --libs gtk+-3.0)

.PHONY: all clean

all: $(OUT)

$(OUT): myos-welcome.c
	@mkdir -p $(dir $(OUT))
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)
	$(STRIP) $@
	chmod 755 $@

clean:
	rm -f $(OUT)
