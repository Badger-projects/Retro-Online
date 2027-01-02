# Builds RetroAchievements' rcheevos 12.5 (client + runtime + ROM hashing) as a
# static library for Switch 2 (libounce / devkitA64) and Switch 1 (SWITCH1=1).
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/rcheevos -j8
#   make -C third_party/rcheevos SWITCH1=1 -j8
#
# Output: lib/librcheevos.a / lib/switch1/librcheevos.a
#
# Only ROM hashing is compiled (no disc/zip/encrypted-image readers), and
# RC_NO_THREADS is used because the client is driven from the main thread.

DEVKITPRO ?= /opt/devkitpro
CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
B         := build-switch1
OUT       := lib/switch1/librcheevos.a
ARCH      := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIC -ftls-model=local-exec
PLATDEFS  := -D__SWITCH__ -DSWITCH
else
B         := build
OUT       := lib/librcheevos.a
include $(DEVKITPRO)/libounce/switch2_cpu.mk
ARCH      := $(SWITCH2_CPU) -mtp=soft -fPIE
PLATDEFS  := -D__SWITCH__ -D__SWITCH2__ -DSWITCH
endif

CC := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-gcc
AR := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-ar

DEFS := $(PLATDEFS) -DNDEBUG -D_GNU_SOURCE -DHAVE_STDINT_H \
        -DRC_NO_THREADS -DRC_HASH_NO_DISC -DRC_HASH_NO_ENCRYPTED -DRC_HASH_NO_ZIP

INCS := -I$(CORE)/include -I$(CORE)/src \
        -I$(CORE)/../gambatte/libgambatte/libretro-common/include

COMMON := -O2 -g -ffunction-sections -fdata-sections $(ARCH) $(DEFS) $(INCS) \
          -std=gnu11 -Wall -Wno-unused-function -Wno-unused-variable \
          -Wno-unused-but-set-variable -Wno-sign-compare -fno-strict-aliasing
CFLAGS := $(COMMON)

CORE_SRCS_C := \
	src/rc_client.c \
	src/rc_compat.c \
	src/rc_libretro.c \
	src/rc_util.c \
	src/rc_version.c \
	src/rapi/rc_api_common.c \
	src/rapi/rc_api_editor.c \
	src/rapi/rc_api_info.c \
	src/rapi/rc_api_runtime.c \
	src/rapi/rc_api_user.c \
	src/rcheevos/alloc.c \
	src/rcheevos/condition.c \
	src/rcheevos/condset.c \
	src/rcheevos/consoleinfo.c \
	src/rcheevos/format.c \
	src/rcheevos/lboard.c \
	src/rcheevos/memref.c \
	src/rcheevos/operand.c \
	src/rcheevos/rc_validate.c \
	src/rcheevos/richpresence.c \
	src/rcheevos/runtime.c \
	src/rcheevos/runtime_progress.c \
	src/rcheevos/trigger.c \
	src/rcheevos/value.c \
	src/rhash/hash.c \
	src/rhash/hash_rom.c \
	src/rhash/md5.c

OBJS := $(patsubst %.c,$(B)/%.o,$(CORE_SRCS_C))
RC_HEADERS := $(shell find $(CORE)/include $(CORE)/src -name '*.h')

all: $(OUT)

$(OUT): $(OBJS)
	@mkdir -p $(dir $@)
	@echo "AR $@"
	@rm -f $@
	@$(AR) rcs $@ $(OBJS)

$(B)/%.o: %.c $(RC_HEADERS)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

clean:
	@rm -rf $(B) $(OUT)

.PHONY: all clean
