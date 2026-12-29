# Builds the Yabause libretro core (Sega Saturn) as a static library for
# Switch 2 (libounce / devkitA64) and Switch 1 (SWITCH1=1).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/yabause -j8
#   make -C third_party/yabause SWITCH1=1 -j8
#
# Output: lib/libyabause_core.a / lib/switch1/libyabause_core.a
#
# Notes:
# - Every libretro entry point is renamed to sat_retro_* (rename_libretro.h,
#   forced with -include). English-only core options (HAVE_NO_LANGEXTRA) avoid
#   the per-language option tables that would clash between cores.
# - Software rendering only (VIDCORE_SOFT, no GL); CHD/CUE/ISO disc images
#   supported through the bundled libchdr (FLAC + LZMA); zlib calls resolve
#   against the system -lz (the bundled zlib is not compiled, its symbols
#   would clash with Genesis Plus GX's Z_PREFIX copy).
# - Interpreter-only SH2 (DYNAREC=0, portable C); the 68000 uses Musashi.
# - Threads via libretro-common rthreads (pthreads on libnx); rthreads.c is
#   compiled here because the other cores do not provide it.
# - The other libretro-common helpers come from libgambatte_core.a.

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
SRC       := $(CORE)/src
LR        := $(SRC)/libretro
LCOMM     := $(LR)/libretro-common
LIBCHDR   := $(SRC)/libchdr
LZMA      := $(LIBCHDR)/deps/lzma-19.00
FLAC      := $(LIBCHDR)/deps/flac-1.3.3
ZLIB      := $(LIBCHDR)/deps/zlib-1.2.11

ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/libyabause_core.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__ -DSWITCH
else
B         := build
OUT       := lib/libyabause_core.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__ -DSWITCH
endif

CC := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
AR := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar

DEFS := -D__LIBRETRO__ -DNO_CLI -DHAVE_SYS_TIME_H -DHAVE_GETTIMEOFDAY -DHAVE_STDINT_H=1 \
        -DVERSION=\"0.9.15\" -DHAVE_SYS_PARAM_H -DHAVE_MUSASHI=1 \
        -DUSE_16BPP=1 -DUSE_RGB_565=1 -DHAVE_THREADS=1 \
        -DENABLE_CHD=1 -DHAVE_LROUND -D_7ZIP_ST -DFLAC__HAS_OGG=0 -DFLAC__NO_DLL \
        -DPACKAGE_VERSION=\"1.3.3\" -DENABLE_ZLIB=1 \
        -DHAVE_NO_LANGEXTRA -DSIZEOF_DOUBLE=8 -D_GNU_SOURCE -DNDEBUG $(PLATDEFS)

INCS := -I$(LR) -I$(SRC) -I$(LCOMM)/include -I$(SRC)/musashi \
        -I$(LIBCHDR)/include -I$(LZMA)/include -I$(FLAC)/include -I$(FLAC)/src/include \
        -I$(ZLIB) -I$(DEVKITPRO)/libnx/include

COMMON := -O2 -g -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -include $(CORE)/rename_libretro.h \
          -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
          -Wno-unused-but-set-variable -Wno-format -Wno-pointer-sign \
          -Wno-stringop-truncation -Wno-deprecated-declarations -Wno-unused-value \
          -fno-strict-aliasing
CFLAGS := $(COMMON) -std=gnu99

CORE_SRCS_C := \
	src/osdcore.c \
	src/bios.c \
	src/cd-libretro.c \
	src/cd_drive.c \
	src/cheat.c \
	src/coffelf.c \
	src/cs0.c \
	src/cs1.c \
	src/cs2.c \
	src/debug.c \
	src/error.c \
	src/gameinfo.c \
	src/japmodem.c \
	src/m68kcore.c \
	src/memory.c \
	src/movie.c \
	src/mpeg_card.c \
	src/netlink.c \
	src/peripheral.c \
	src/profile.c \
	src/scspdsp.c \
	src/scu.c \
	src/sh2cache.c \
	src/sh2core.c \
	src/sh2d.c \
	src/sh2idle.c \
	src/sh2int.c \
	src/sh2trace.c \
	src/sh7034.c \
	src/smpc.c \
	src/ygr.c \
	src/libchdr/src/libchdr_chd.c \
	src/libchdr/src/libchdr_bitstream.c \
	src/libchdr/src/libchdr_huffman.c \
	src/libchdr/src/libchdr_flac.c \
	src/libchdr/src/libchdr_cdrom.c \
	src/libchdr/deps/flac-1.3.3/src/stream_decoder.c \
	src/libchdr/deps/flac-1.3.3/src/format.c \
	src/libchdr/deps/flac-1.3.3/src/bitreader.c \
	src/libchdr/deps/flac-1.3.3/src/crc.c \
	src/libchdr/deps/flac-1.3.3/src/memory.c \
	src/libchdr/deps/flac-1.3.3/src/lpc.c \
	src/libchdr/deps/flac-1.3.3/src/cpu.c \
	src/libchdr/deps/flac-1.3.3/src/md5.c \
	src/libchdr/deps/flac-1.3.3/src/fixed.c \
	src/libchdr/deps/lzma-19.00/src/LzmaEnc.c \
	src/libchdr/deps/lzma-19.00/src/LzFind.c \
	src/libchdr/deps/lzma-19.00/src/LzmaDec.c \
	src/junzip.c \
	src/musashi/m68kcpu.c \
	src/musashi/m68kops.c \
	src/musashi/m68kopnz.c \
	src/musashi/m68kopac.c \
	src/musashi/m68kopdm.c \
	src/m68kmusashi.c \
	src/scsp.c \
	src/snddummy.c \
	src/vdp1.c \
	src/vdp2.c \
	src/vidshared.c \
	src/vidsoft.c \
	src/titan/titan.c \
	src/yabause.c \
	src/libretro/libretro.c \
	src/thr-rthreads.c \
	src/libretro/libretro-common/rthreads/rthreads.c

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
