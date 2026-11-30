# SPDX-License-Identifier: MIT
CC       ?= cc
CFLAGS   ?= -O2 -g -Wall -Wextra
CPPFLAGS += -Iinclude
LDFLAGS  ?=

# the core is one compilation unit (basic.c includes all the other files),
# so everything in core/ is always built; nothing else may be put there
CORE_SRC = core/basic.c
CORE_DEP = $(wildcard core/*.c core/*.h include/*.h)
# glue/ holds optional units of a single file each; lcdcon is compiled here (-L)
UNIX_SRC = $(ESPUX_SRC) port/unix/port_unix.c port/unix/ext_unix.c port/unix/png.c \
           port/unix/main.c glue/lcdcon.c

# the Unix port has the graphics statements, its screen saved as PNG, and
# networking (LISTEN, HTTP)
CPPFLAGS += -DBAS_GRAPHICS=1 -DBAS_NET=1

# espux, next to this repository: its portable lib (the character set and
# the fonts, URL, JSON, PNG) and its Unix platform, compiled here (nolibc)
ESPUX    ?= ../espux
CPPFLAGS += -I$(ESPUX)/include -I$(ESPUX)/lib
ESPUX_SRC = $(ESPUX)/lib/cp437.c $(ESPUX)/lib/url.c $(ESPUX)/lib/json.c $(ESPUX)/lib/http.c $(ESPUX)/lib/httpd.c \
            $(ESPUX)/lib/png.c $(ESPUX)/lib/gfx_fb.c $(ESPUX)/lib/font8x8.c \
            $(ESPUX)/lib/font8x16.c $(ESPUX)/lib/vt.c $(ESPUX)/platform/unix/png_fd.c

# the version from git, in a header rewritten only when it changes
VERSION_H = .version/bas_version.h
CPPFLAGS += -I.version -DBAS_VERSION_H

OBJ = $(CORE_SRC:.c=.o) $(UNIX_SRC:.c=.o)

# nolibc build: NOLIBC_INC points to nolibc's sysroot, UAPI_INC to kernel
# UAPI headers (linux/, asm/, asm-generic/) without any libc header. By
# default a directory of symlinks to the distro's UAPI headers is created.
NOLIBC_INC ?= ../nolibc/sysroot/include
UAPI_INC   ?= .uapi
MULTIARCH  := $(shell $(CC) -print-multiarch 2>/dev/null)
NOLIBC_CFLAGS ?= -Os -g -Wall -Wextra -fno-asynchronous-unwind-tables -fno-ident

all: ebasic

ebasic: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJ)

core/basic.o: $(CORE_DEP) $(VERSION_H)

$(VERSION_H): FORCE
	@mkdir -p .version
	@sh tools/version.sh -o $@
$(UNIX_SRC:.c=.o): include/*.h port/unix/*.h

nolibc: ebasic-nolibc

ebasic-nolibc: $(CORE_DEP) $(VERSION_H) $(UNIX_SRC) port/unix/*.h $(if $(filter .uapi,$(UAPI_INC)),.uapi/linux)
	@test -e $(NOLIBC_INC)/nolibc.h || { echo "nolibc.h not found in NOLIBC_INC=$(NOLIBC_INC)"; exit 1; }
	$(CC) $(NOLIBC_CFLAGS) -nostdinc -isystem $(NOLIBC_INC) -isystem $(UAPI_INC) \
		-include nolibc.h $(CPPFLAGS) -nostdlib -static -o $@ $(CORE_SRC) $(UNIX_SRC) -lgcc

.uapi/linux:
	mkdir -p .uapi
	ln -sfn /usr/include/linux .uapi/linux
	ln -sfn /usr/include/asm-generic .uapi/asm-generic
	ln -sfn $(if $(wildcard /usr/include/$(MULTIARCH)/asm),/usr/include/$(MULTIARCH)/asm,/usr/include/asm) .uapi/asm

test: ebasic
	@sh tests/run.sh

test-nolibc: ebasic-nolibc
	@EBASIC=./ebasic-nolibc sh tests/run.sh

# code size of the core for 32-bit targets, with the cross compilers found
# the core's charset statements use espux's declarations only
SIZE_FLAGS = -Os -ffreestanding -ffunction-sections -fdata-sections \
             -Iinclude -I$(ESPUX)/include
size:
	@mkdir -p .size
	@$(CC) -m32 $(SIZE_FLAGS) -c $(CORE_SRC) -o .size/x86.o && size .size/x86.o | sed '1!s/$$/  (x86 32-bit)/'
	@if command -v arm-none-eabi-gcc >/dev/null; then \
		arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb $(SIZE_FLAGS) -c $(CORE_SRC) -o .size/cm3.o && \
		arm-none-eabi-size .size/cm3.o | sed '1d;s/$$/  (Cortex-M3)/'; fi
	@if command -v xtensa-lx106-elf-gcc >/dev/null; then \
		xtensa-lx106-elf-gcc -mlongcalls $(SIZE_FLAGS) -c $(CORE_SRC) -o .size/lx106.o && \
		xtensa-lx106-elf-size .size/lx106.o | sed '1d;s/$$/  (ESP8266 lx106)/'; fi
	@if clang --target=riscv32 -march=rv32imc -E -x c /dev/null >/dev/null 2>&1; then \
		printf 'typedef long jmp_buf[16];\nint setjmp(jmp_buf);\n__attribute__((noreturn)) void longjmp(jmp_buf, int);\n' >.size/setjmp.h; \
		clang --target=riscv32 -march=rv32imc -DBAS_LIBC_SETJMP=1 -I.size $(SIZE_FLAGS) -Oz -c $(CORE_SRC) -o .size/rv32.o && \
		size .size/rv32.o | sed '1d;s/$$/  (rv32imc, clang -Oz)/'; fi
	@rm -rf .size

clean:
	rm -f ebasic ebasic-nolibc $(OBJ)
	rm -rf .version
	rm -rf .uapi .size

.PHONY: all test test-nolibc nolibc size clean FORCE
