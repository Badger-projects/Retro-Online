# Builds the Genesis Plus GX libretro core (Mega Drive / Genesis) as a static
# library for Switch 2 (libounce / devkitA64).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/genesis_plus_gx -j8
#
# Output: lib/libgenesis_core.a
#
# Notes:
# - Every libretro entry point is renamed to md_retro_* and the option tables
#   to md_option_* (rename_libretro.h, forced with -include).
# - libretro-common is NOT compiled here: the shared helpers (file_path,
#   file_stream, compat_strl, stdstring...) come from libgambatte_core.a, as
#   with the other cores.
# - Z_PREFIX renames the bundled zlib symbols (z_crc32, z_inflate...) so they
#   do not clash with the system zlib used by SDL_image/libpng or mGBA.
# - CHD/CD-ROM image support is disabled (only loose Mega Drive ROMs are used).

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libgenesis_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__
else
B         := build
OUT       := lib/libgenesis_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__
endif

CC  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
AR  := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar


DEFS := -D__LIBRETRO__ -DUSE_16BPP_RENDERING -DFRONTEND_SUPPORTS_RGB565 \
        -DLSB_FIRST -DBYTE_ORDER=LITTLE_ENDIAN -DHAVE_ZLIB -DZ_PREFIX \
        -DENABLE_SUB_68K_ADDRESS_ERROR_EXCEPTIONS -DUSE_LIBTREMOR \
        -DUSE_PER_SOUND_CHANNELS_CONFIG -DHAVE_YM3438_CORE -DHAVE_OPLL_CORE \
        -DM68K_OVERCLOCK_SHIFT=20 -DZ80_OVERCLOCK_SHIFT=20 -DMAXROMSIZE=33554432 \
        -DHAVE_NO_LANGEXTRA -D_GNU_SOURCE $(PLATDEFS) -DSWITCH

INCS := -I$(CORE)/core -I$(CORE)/core/z80 -I$(CORE)/core/m68k -I$(CORE)/core/ntsc \
        -I$(CORE)/core/sound -I$(CORE)/core/sound/tremor -I$(CORE)/core/sound/minimp3 \
        -I$(CORE)/core/input_hw -I$(CORE)/core/cd_hw -I$(CORE)/core/cart_hw \
        -I$(CORE)/core/cart_hw/svp -I$(CORE)/libretro \
        -I$(CORE)/libretro/libretro-common/include -I$(DEVKITPRO)/libnx/include

COMMON := -O2 -g -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h -DINLINE='static inline' \
          -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -Wno-unused-but-set-variable -Wno-format -fno-strict-aliasing
CFLAGS := $(COMMON) -std=gnu11

CORE_SRCS_C := \
	$(wildcard core/*.c) \
	$(wildcard core/z80/*.c) \
	$(wildcard core/m68k/*.c) \
	$(wildcard core/ntsc/*.c) \
	$(wildcard core/sound/*.c) \
	$(wildcard core/input_hw/*.c) \
	$(wildcard core/cd_hw/*.c) \
	$(wildcard core/cart_hw/*.c) \
	$(wildcard core/cart_hw/svp/*.c) \
	$(wildcard core/sound/tremor/*.c) \
	libretro/deps/zlib-1.2.11/adler32.c \
	libretro/deps/zlib-1.2.11/crc32.c \
	libretro/deps/zlib-1.2.11/inffast.c \
	libretro/deps/zlib-1.2.11/inflate.c \
	libretro/deps/zlib-1.2.11/inftrees.c \
	libretro/deps/zlib-1.2.11/zutil.c \
	libretro/libretro.c

OBJS := $(patsubst %.c,$(B)/%.o,$(CORE_SRCS_C))

all: $(OUT)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	@echo "AR $@"
	@rm -f $@
	@$(AR) rcs $@ $(OBJS)

$(B)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@rm -rf $(B) $(OUT)

.PHONY: all clean
