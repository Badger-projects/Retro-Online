# Builds the Gambatte libretro core (Game Boy / Game Boy Color) as a static
# library for Switch 2 (libounce / devkitA64).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/gambatte -j8
#
# Output: lib/libgambatte_core.a

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libgambatte_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__
else
B         := build
OUT       := lib/libgambatte_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__
endif

CC  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
CXX := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-g++
AR  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar


# VIDEO_RGB565 selects the well-tested 16-bit output path of the core (the
# 32-bit path emits 5-bit components and looks dark). The host converts the
# RGB565 frames to ARGB8888 for SDL.
DEFS   := $(PLATDEFS) -D__LIBRETRO__ -D_GNU_SOURCE -DHAVE_NETWORK=1 \
          -DHAVE_STDINT_H -DHAVE_INTTYPES_H -DCC_RESAMPLER_NO_HIGHPASS -DVIDEO_RGB565
INCS   := -I$(CORE)/libgambatte/src \
          -I$(CORE)/libgambatte/include \
          -I$(CORE)/common \
          -I$(CORE)/libgambatte/libretro \
          -I$(CORE)/libgambatte/libretro-common/include \
          -I$(DEVKITPRO)/libnx/include
COMMON := -O2 -g -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS)

CFLAGS   := $(COMMON) -std=gnu11
# Exceptions/RTTI stay enabled so the target build matches the host test build.
CXXFLAGS := $(COMMON) -std=gnu++14

# --- core sources -----------------------------------------------------------
CORE_SRCS_C := \
	libgambatte/libretro/gambatte_log.c \
	libgambatte/libretro/blipper.c \
	libgambatte/libretro/cc_resampler.c

CORE_SRCS_CXX := \
	libgambatte/src/bootloader.cpp \
	libgambatte/src/cpu.cpp \
	libgambatte/src/gambatte.cpp \
	libgambatte/src/initstate.cpp \
	libgambatte/src/interrupter.cpp \
	libgambatte/src/interruptrequester.cpp \
	libgambatte/src/gambatte-memory.cpp \
	libgambatte/src/sound.cpp \
	libgambatte/src/statesaver.cpp \
	libgambatte/src/tima.cpp \
	libgambatte/src/video.cpp \
	libgambatte/src/video_libretro.cpp \
	libgambatte/src/mem/cartridge.cpp \
	libgambatte/src/mem/cartridge_libretro.cpp \
	libgambatte/src/mem/huc3.cpp \
	libgambatte/src/mem/memptrs.cpp \
	libgambatte/src/mem/rtc.cpp \
	libgambatte/src/sound/channel1.cpp \
	libgambatte/src/sound/channel2.cpp \
	libgambatte/src/sound/channel3.cpp \
	libgambatte/src/sound/channel4.cpp \
	libgambatte/src/sound/duty_unit.cpp \
	libgambatte/src/sound/envelope_unit.cpp \
	libgambatte/src/sound/length_counter.cpp \
	libgambatte/src/video/ly_counter.cpp \
	libgambatte/src/video/lyc_irq.cpp \
	libgambatte/src/video/next_m0_time.cpp \
	libgambatte/src/video/ppu.cpp \
	libgambatte/src/video/sprite_mapper.cpp \
	libgambatte/libretro/net_serial.cpp \
	libgambatte/libretro/link_ports.cpp \
	libgambatte/libretro/link_port_base.cpp \
	libgambatte/libretro/link_serial.cpp \
	libgambatte/libretro/link_infrared.cpp \
	libgambatte/libretro/libretro.cpp

# --- libretro-common support code needed by the libretro glue ----------------
COMMON_SRCS_C := \
	libgambatte/libretro-common/compat/compat_posix_string.c \
	libgambatte/libretro-common/compat/compat_snprintf.c \
	libgambatte/libretro-common/compat/compat_strcasestr.c \
	libgambatte/libretro-common/compat/compat_strl.c \
	libgambatte/libretro-common/compat/fopen_utf8.c \
	libgambatte/libretro-common/encodings/encoding_utf.c \
	libgambatte/libretro-common/file/file_path.c \
	libgambatte/libretro-common/file/file_path_io.c \
	libgambatte/libretro-common/streams/file_stream.c \
	libgambatte/libretro-common/streams/file_stream_transforms.c \
	libgambatte/libretro-common/string/stdstring.c \
	libgambatte/libretro-common/time/rtime.c \
	libgambatte/libretro-common/vfs/vfs_implementation.c

OBJS := $(patsubst %.c,$(B)/%.o,$(CORE_SRCS_C) $(COMMON_SRCS_C)) \
        $(patsubst %.cpp,$(B)/%.o,$(CORE_SRCS_CXX))

# net_serial.cpp uses htons()/ntohs() without including <arpa/inet.h>.
$(B)/libgambatte/libretro/net_serial.o: CXXFLAGS += -include arpa/inet.h

all: $(OUT)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	@echo "AR $@"
	@rm -f $@
	@$(AR) rcs $@ $(OBJS)

$(B)/%.o: %.c
	@mkdir -p $(dir $@)
	@echo "CC $(notdir $<)"
	@$(CC) $(CFLAGS) -c $< -o $@

$(B)/%.o: %.cpp
	@mkdir -p $(dir $@)
	@echo "CXX $(notdir $<)"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	@rm -rf $(B) $(OUT)

.PHONY: all clean
