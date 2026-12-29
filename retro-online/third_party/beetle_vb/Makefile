# Builds the Beetle VB libretro core (Virtual Boy) as a static library for
# Switch 2 (libounce / devkitA64).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/beetle_vb -j8
#
# Output: lib/libbeetle_vb_core.a
#
# Notes:
# - Every libretro entry point is renamed to vb_retro_* and the option table to
#   vb_option_defs_us (rename_libretro.h, forced with -include).
# - Built as 16 bpp RGB565 (WANT_16BPP + FRONTEND_SUPPORTS_RGB565) to match the
#   other cores' video path.
# - libretro-common is NOT compiled here: compat_strl/compat_snprintf come from
#   libgambatte_core.a, as with the other cores.
# - GL/VR support is disabled; only the software framebuffer is used.

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libbeetle_vb_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__
else
B         := build
OUT       := lib/libbeetle_vb_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__
endif

CC  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
CXX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
AR  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar


DEFS := -D__LIBRETRO__ -DFRONTEND_SUPPORTS_RGB565 -DWANT_16BPP -DHAVE_NO_LANGEXTRA \
        -DSTDC_HEADERS -D__STDC_LIMIT_MACROS -DMEDNAFEN_VERSION='"0.9.31"' \
        -DMEDNAFEN_VERSION_NUMERIC=931 -DNDEBUG -D_GNU_SOURCE -DINLINE=inline \
        $(PLATDEFS) -DSWITCH

INCS := -I$(CORE) -I$(CORE)/mednafen -I$(CORE)/mednafen/include \
        -I$(CORE)/mednafen/hw_sound -I$(CORE)/mednafen/hw_cpu \
        -I$(CORE)/mednafen/hw_misc -I$(CORE)/libretro-common/include \
        -I$(DEVKITPRO)/libnx/include

COMMON := -O2 -g -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h -fno-strict-aliasing \
          -Wall -Wno-unused-variable -Wno-unused-function -Wno-unused-but-set-variable \
          -Wno-sign-compare -Wno-format -Wno-uninitialized
CFLAGS   := $(COMMON) -std=gnu11
CXXFLAGS := $(COMMON) -std=gnu++14

CORE_SRCS_C := \
	mednafen/vb/vsu.c \
	mednafen/vb/input.c \
	mednafen/vb/timer.c \
	mednafen/vb/vip.c \
	mednafen/hw_cpu/v810/fpu-new/softfloat.c \
	mednafen/sound/Blip_Buffer.c \
	mednafen/state.c \
	mednafen/settings.c

CORE_SRCS_CXX := \
	mednafen/hw_cpu/v810/v810_cpu.cpp \
	mednafen/mempatcher.cpp \
	libretro.cpp \
	libretro_vr.cpp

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
