# Builds the FCEUmm libretro core (NES / Famicom) as a static library for
# Switch 2 (libounce / devkitA64).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/fceumm -j8
#
# Output: lib/libfceumm_core.a
#
# Notes:
# - Statically linked with Gambatte: every libretro entry point is renamed to
#   nes_retro_* (rename_libretro.h, forced with -include) to avoid symbol
#   clashes with Gambatte's retro_*.
# - libretro-common is NOT compiled here: the shared helpers (file_path,
#   file_stream, compat_strl, stdstring, vfs...) are already provided by
#   libgambatte_core.a, which is linked in the same group. This avoids
#   duplicate symbols and keeps the archive small.

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libfceumm_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__
else
B         := build
OUT       := lib/libfceumm_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__
endif

CC  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
AR  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar


DEFS   := -D__LIBRETRO__ -DPATH_MAX=1024 -DFCEU_VERSION_NUMERIC=9900 \
          -DFRONTEND_SUPPORTS_RGB565 $(PLATDEFS) -D_GNU_SOURCE \
          -DHAVE_STDINT_H -DHAVE_INTTYPES_H
INCS   := -I$(CORE)/src \
          -I$(CORE)/src/drivers/libretro \
          -I$(CORE)/src/drivers/libretro/libretro-common/include \
          -I$(CORE)/src/input \
          -I$(CORE)/src/boards \
          -I$(DEVKITPRO)/libnx/include
COMMON := -O2 -g -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h

CFLAGS := $(COMMON) -std=gnu11

BOARD_SRCS := $(wildcard src/boards/*.c)
INPUT_SRCS := $(wildcard src/input/*.c)

CORE_SRCS := \
	src/drivers/libretro/libretro.c \
	src/drivers/libretro/libretro_dipswitch.c \
	src/cart.c \
	src/cheat.c \
	src/crc32.c \
	src/fceu-endian.c \
	src/fceu-memory.c \
	src/fceu.c \
	src/fds.c \
	src/fds_apu.c \
	src/file.c \
	src/filter.c \
	src/general.c \
	src/input.c \
	src/md5.c \
	src/nsf.c \
	src/palette.c \
	src/ppu.c \
	src/sound.c \
	src/state.c \
	src/video.c \
	src/vsuni.c \
	src/ines.c \
	src/unif.c \
	src/x6502.c

ALL_SRCS := $(CORE_SRCS) $(BOARD_SRCS) $(INPUT_SRCS)
OBJS := $(patsubst src/%.c,$(B)/%.o,$(ALL_SRCS))

all: $(OUT)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	@echo "AR $@"
	@rm -f $@
	@$(AR) rcs $@ $(OBJS)

$(B)/%.o: src/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@rm -rf $(B) $(OUT)

.PHONY: all clean
