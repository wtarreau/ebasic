# SPDX-License-Identifier: MIT
# ebasic for the Wio Terminal, built with arduino-cli and Seeed's SAMD core
# (see README):
#   make                  build
#   make upload PORT=/dev/ttyACM0
#   make FONT=16 MEMORY=49152 BPP=4

FQBN    ?= Seeeduino:samd:seeed_wio_terminal
PORT    ?= /dev/ttyACM0
FONT    ?= 8        # font height: 8 (40x30 characters) or 16 (40x15)
BPP     ?= 8        # bits per pixel: 8 (256 colors, 76.8 kB) or 4 (16, 38.4 kB)
MEMORY  ?= 32767    # program, variables and strings
BUILD   ?= build

TOP     := $(abspath ../..)
ESPUX   ?= $(abspath $(TOP)/../espux)   # for the font of the LCD console
VERDIR  := $(abspath .version)
DEFS    := -I$(TOP)/include -I$(TOP)/src -I$(TOP)/port/lcd -I$(strip $(ESPUX))/include \
           -I$(strip $(ESPUX))/src -I$(VERDIR) -DBAS_VERSION_H \
           -DBAS_GRAPHICS=1 -DBAS_GFX_BPP=$(strip $(BPP)) -DBAS_ROWS=30 \
           -DLCD_FONT_H=$(strip $(FONT)) -DWIO_MEMORY=$(strip $(MEMORY)) \
           -DBAS_HOME=\"FLASH:\"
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
