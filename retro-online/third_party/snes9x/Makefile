# Builds the Snes9x libretro core (Super Nintendo / Super Famicom) as a static
# library for Switch 2 (libounce / devkitA64).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/snes9x -j8
#
# Output: lib/libsnes9x_core.a
#
# Notes:
# - Every libretro entry point is renamed to snes_retro_* and its option tables
#   to snes_option_* (rename_libretro.h, forced with -include).
# - libretro-common is NOT compiled here: the helpers (file_path, file_stream,
#   compat_strl, stdstring, vfs...) come from libgambatte_core.a. Only the
#   small compat_stubs.cpp adds vfs_hybrid_init (no-op) and rinflate_* (zip
#   support unused, ROMs are loose .sfc/.smc files).

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libsnes9x_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__
else
B         := build
OUT       := lib/libsnes9x_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__
endif

CC  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
CXX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
AR  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar


DEFS   := -D__LIBRETRO__ -DALLOW_CPU_OVERCLOCK -DSKIP_STDIO_REDEFINES -DHAVE_STRINGS_H \
          -DHAVE_STDINT_H -DHAVE_INTTYPES_H -D_GNU_SOURCE $(PLATDEFS)
INCS   := -I$(CORE)/libretro \
          -I$(CORE)/libretro/libretro-common/include \
          -I$(CORE) \
          -I$(CORE)/apu \
          -I$(CORE)/apu/bapu \
          -I$(DEVKITPRO)/libnx/include
COMMON := -O2 -g -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -fno-strict-aliasing -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h

CFLAGS   := $(COMMON) -std=gnu11
CXXFLAGS := $(COMMON) -std=gnu++17

CORE_SRCS_C := \
	c4emu.c msu1.c zipfile.c srtc.c obc1.c bsflash.c tile.c bsx.c \
	spc7110.c fxemu.c sdd1.c seta.c sa1hw.c dsp.c filter/snes_ntsc.c

CORE_SRCS_CXX := \
	apu/apu.cpp \
	apu/bapu/dsp/sdsp.cpp \
	apu/bapu/smp/smp.cpp \
	apu/bapu/smp/smp_state.cpp \
	cheats2.cpp clip.cpp controls.cpp cpu.cpp cpuexec.cpp cpuops.cpp \
	crosshairs.cpp dma.cpp gfx.cpp globals.cpp loadzip.cpp memmap.cpp \
	ppu.cpp sa1.cpp sa1cpu.cpp snapshot.cpp sha256.cpp bml.cpp fscompat.cpp \
	libretro/libretro.cpp compat_stubs.cpp

OBJS := $(patsubst %.c,$(B)/%.o,$(CORE_SRCS_C)) $(patsubst %.cpp,$(B)/%.o,$(CORE_SRCS_CXX))

all: $(OUT)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	@echo "AR $@"
	@rm -f $@
	@$(AR) rcs $@ $(OBJS)

$(B)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

$(B)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	@rm -rf $(B) $(OUT)

.PHONY: all clean
