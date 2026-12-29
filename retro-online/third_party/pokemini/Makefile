# Builds the PokeMini libretro core (Pokemon Mini) as a static library for
# Switch 2 (libounce / devkitA64) and Switch 1 (SWITCH1=1).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/pokemini -j8
#   make -C third_party/pokemini SWITCH1=1 -j8
#
# Output: lib/libpokemini_core.a / lib/switch1/libpokemini_core.a
#
# Notes:
# - Every libretro entry point is renamed to pmini_retro_* (rename_libretro.h,
#   forced with -include).
# - FreeBIOS (freebios/freebios.c) is embedded; bios.min is optional.
# - libretro-common is NOT compiled here: the shared helpers (file_stream,
#   file_path, compat_strl, stdstring...) come from libgambatte_core.a.

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libpokemini_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__ -DSWITCH
else
B         := build
OUT       := lib/libpokemini_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__ -DSWITCH
endif

CC := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
AR := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar

DEFS := -D__LIBRETRO__ -DNDEBUG -D_GNU_SOURCE -DHAVE_STDINT_H $(PLATDEFS)

INCS := -I$(CORE)/libretro -I$(CORE)/libretro/libretro-common/include \
        -I$(CORE)/source -I$(CORE)/resource -I$(CORE)/freebios \
        -I$(DEVKITPRO)/libnx/include

COMMON := -O2 -g -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h \
          -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -Wno-unused-but-set-variable -Wno-format -fno-strict-aliasing
CFLAGS := $(COMMON) -std=gnu11

CORE_SRCS_C := \
	freebios/freebios.c \
	source/CommandLine.c \
	source/Hardware.c \
	source/Joystick.c \
	source/MinxAudio.c \
	source/MinxColorPRC.c \
	source/MinxCPU_CE.c \
	source/MinxCPU_CF.c \
	source/MinxCPU_SP.c \
	source/MinxCPU_XX.c \
	source/MinxCPU.c \
	source/MinxIO.c \
	source/MinxIRQ.c \
	source/MinxLCD.c \
	source/MinxPRC.c \
	source/MinxTimers.c \
	source/Multicart.c \
	source/PMCommon.c \
	source/PokeMini.c \
	source/Video_x1.c \
	source/Video_x2.c \
	source/Video_x3.c \
	source/Video_x4.c \
	source/Video_x5.c \
	source/Video_x6.c \
	source/Video_x7.c \
	source/Video.c \
	resource/PokeMini_ColorPal.c \
	libretro/libretro.c \
	libretro/libretro-common/streams/memory_stream.c

OBJS := $(patsubst %.c,$(B)/%.o,$(CORE_SRCS_C))

all: $(OUT)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	@echo "AR $@"
	@rm -f $@
	@$(AR) rcs $@ $(OBJS)

$(B)/%.o: %.c $(CORE)/rename_libretro.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@rm -rf $(B) $(OUT)

.PHONY: all clean
