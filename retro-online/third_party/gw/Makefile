# Builds the Game & Watch libretro core (gw-libretro) as a static library for
# Switch 2 (libounce / devkitA64) and Switch 1 (SWITCH1=1).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/gw -j8
#   make -C third_party/gw SWITCH1=1 -j8
#
# Output: lib/libgw_core.a / lib/switch1/libgw_core.a
#
# Notes:
# - Every libretro entry point is renamed to gw_retro_* (rename_libretro.h,
#   forced with -include).
# - The core bundles its own Lua 5.3/5.4 interpreter, bzip2 decoder and the
#   "retroluxury" graphics helpers; only standard C is used.
# - The Lua-script and PNG headers in gwlua/ are already generated in the
#   source tree, so no host tools are needed.
# - libretro-common is NOT compiled here: the shared helpers come from
#   libgambatte_core.a, as with the other cores.

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libgw_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__ -DSWITCH
else
B         := build
OUT       := lib/libgw_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__ -DSWITCH
endif

CC := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
AR := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar

DEFS := -D__LIBRETRO__ -Drl_malloc=malloc -Drl_free=free \
        -Dgwlua_malloc=malloc -Dgwlua_realloc=realloc -Dgwlua_free=free \
        -Dgwrom_malloc=malloc -Dgwrom_free=free -DBZ_NO_STDIO \
        -DHAVE_STDINT_H -DNDEBUG -D_GNU_SOURCE $(PLATDEFS)

INCS := -I$(CORE) -I$(CORE)/src -I$(CORE)/gwrom -I$(CORE)/gwlua \
        -I$(CORE)/bzip2 -I$(CORE)/lua/src -I$(CORE)/retroluxury/src \
        -I$(CORE)/src/libretro-common/include -I$(DEVKITPRO)/libnx/include

COMMON := -O2 -g -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h \
          -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -Wno-unused-but-set-variable -Wno-format -Wno-pointer-sign \
          -Wno-stringop-truncation -Wno-deprecated-declarations -fno-strict-aliasing
CFLAGS := $(COMMON) -std=gnu99

CORE_SRCS_C := \
	src/libretro.c \
	src/libretro_version.c \
	src/missing.c \
	gwrom/gwrom.c \
	gwlua/bsreader.c \
	gwlua/functions.c \
	gwlua/gwlua.c \
	gwlua/image.c \
	gwlua/ref.c \
	gwlua/sound.c \
	gwlua/timer.c \
	retroluxury/src/rl_backgrnd.c \
	retroluxury/src/rl_image.c \
	retroluxury/src/rl_map.c \
	retroluxury/src/rl_rand.c \
	retroluxury/src/rl_sound.c \
	retroluxury/src/rl_sprite.c \
	retroluxury/src/rl_tile.c \
	retroluxury/src/rl_version.c \
	bzip2/blocksort.c \
	bzip2/huffman.c \
	bzip2/crctable.c \
	bzip2/randtable.c \
	bzip2/compress.c \
	bzip2/decompress.c \
	bzip2/bzlib.c \
	lua/src/lapi.c \
	lua/src/lcode.c \
	lua/src/lctype.c \
	lua/src/ldebug.c \
	lua/src/ldo.c \
	lua/src/ldump.c \
	lua/src/lfunc.c \
	lua/src/lgc.c \
	lua/src/llex.c \
	lua/src/lmem.c \
	lua/src/lobject.c \
	lua/src/lopcodes.c \
	lua/src/lparser.c \
	lua/src/lstate.c \
	lua/src/lstring.c \
	lua/src/ltable.c \
	lua/src/ltm.c \
	lua/src/lundump.c \
	lua/src/lvm.c \
	lua/src/lzio.c \
	lua/src/lauxlib.c \
	lua/src/lbaselib.c \
	lua/src/lbitlib.c \
	lua/src/lcorolib.c \
	lua/src/ldblib.c \
	lua/src/lmathlib.c \
	lua/src/lstrlib.c \
	lua/src/ltablib.c \
	lua/src/lutf8lib.c \
	lua/src/loadlib.c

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
