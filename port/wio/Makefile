# SPDX-License-Identifier: MIT
# ebasic for the Wio Terminal, built with arduino-cli and Seeed's SAMD core
# (see README):
#   make                  build
#   make upload PORT=/dev/ttyACM0
#   make FONT=16 MEMORY=49152 BPP=8 NET=0

FQBN    ?= Seeeduino:samd:seeed_wio_terminal
PORT    ?= /dev/ttyACM0
FONT    ?= 8        # font height: 8 (40x30 characters) or 16 (40x15)
NET     ?= 1        # Wi-Fi (RTL8720DN, Seeed's rpcWiFi): takes 54 kB of RAM
# bits per pixel: 4 (16 colors, 38.4 kB) or 8 (256 colors, 76.8 kB, which
# leaves too little RAM with NET=1)
ifeq ($(strip $(NET)),1)
BPP     ?= 4
else
BPP     ?= 8
endif
NTP     ?= pool.ntp.org
MEMORY  ?= 32767    # program, variables and strings
BUILD   ?= build

TOP     := $(abspath ../..)
ESPUX   ?= $(abspath $(TOP)/../espux)   # the lib and the board's drivers
VERDIR  := $(abspath .version)
DEFS    := -I$(TOP)/include -I$(TOP)/core -I$(TOP)/port/lcd -I$(TOP)/port/hw \
           -I$(strip $(ESPUX))/include -I$(strip $(ESPUX))/lib -I$(strip $(ESPUX))/drivers \
           -I$(strip $(ESPUX))/platform/wio -I$(VERDIR) -DBAS_VERSION_H \
           -DBAS_GRAPHICS=1 -DBAS_GFX_BPP=$(strip $(BPP)) -DBAS_ROWS=30 \
           -DLCD_FONT_H=$(strip $(FONT)) -DWIO_MEMORY=$(strip $(MEMORY)) \
           -DBAS_HOME=\"FLASH:\"
ifeq ($(strip $(NET)),1)
ifeq ($(strip $(BPP)),8)
$(error NET=1 leaves no RAM for 256 colors: BPP=4, or NET=0)
endif
DEFS    += -DBAS_NET=1 -DUX_WIO_RTOS=1 -I$(TOP)/port/net -I$(strip $(ESPUX))/net/lwip \
           -DNET_NTP_SERVER=\"$(strip $(NTP))\"
endif
PROPS   := --build-property "compiler.c.extra_flags=$(DEFS)" \
           --build-property "compiler.cpp.extra_flags=$(DEFS)"

all:
	@mkdir -p $(VERDIR)
	@sh $(TOP)/tools/version.sh -o $(VERDIR)/bas_version.h
	arduino-cli compile --fqbn $(FQBN) --build-path $(BUILD) $(PROPS) ebasic

upload: all
	arduino-cli upload --fqbn $(FQBN) --input-dir $(BUILD) -p $(PORT) ebasic

clean:
	rm -rf $(BUILD) .version

.PHONY: all upload clean
