# Builds the mGBA libretro core (Game Boy Advance) as a static library for
# Switch 2 (libounce / devkitA64) using mGBA's CMake project and Ninja.
#
# Usage (from MSYS2 with DEVKITPRO set):
#   make -C third_party/mgba -j8
#
# Output: lib/libmgba_core.a
#
# Notes:
# - Every libretro entry point is renamed to gba_retro_* and its option tables
#   to mgba_option_* (rename_libretro.h, forced with -include) so mGBA can be
#   linked alongside Gambatte, FCEUmm and Snes9x.
# - Configured only once; `make clean` removes cmake-build/ and lib/.

CORE      := $(CURDIR)
ifeq ($(SWITCH1),1)
BUILD     := cmake-build-switch1
OUT       := lib/switch1/libmgba_core.a
TOOLCHAIN := /opt/devkitpro/cmake/Switch.cmake
CFLAGS_T  := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -ftls-model=local-exec -D__SWITCH__
else
BUILD     := cmake-build
OUT       := lib/libmgba_core.a
TOOLCHAIN := /opt/devkitpro/cmake/Switch2.cmake
CFLAGS_T  :=
endif
CMAKE     ?= /usr/bin/cmake
NINJA     ?= /usr/bin/ninja

.PHONY: all clean

all: $(OUT)

$(OUT):
	@mkdir -p $(BUILD)
	@if [ ! -f $(BUILD)/build.ninja ]; then \
		$(CMAKE) -G Ninja -S $(CORE) -B $(CORE)/$(BUILD) \
			-DCMAKE_TOOLCHAIN_FILE=$(TOOLCHAIN) \
			-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
			-DCMAKE_MAKE_PROGRAM=$(NINJA) \
			-DCMAKE_BUILD_TYPE=Release \
			"-DCMAKE_C_FLAGS=-include $(CORE)/rename_libretro.h $(CFLAGS_T)" \
			-DBUILD_LIBRETRO=ON -DLIBRETRO_STATIC=ON -DSKIP_LIBRARY=ON \
			-DM_CORE_GBA=ON -DM_CORE_GB=ON \
			-DBUILD_GL=OFF -DBUILD_GLES2=OFF -DBUILD_GLES3=OFF \
			-DBUILD_QT=OFF -DBUILD_SDL=OFF -DBUILD_TEST=OFF -DBUILD_PERF=OFF \
			-DBUILD_SUITE=OFF -DBUILD_CINEMA=OFF -DBUILD_HEADLESS=OFF \
			-DBUILD_EXAMPLE=OFF -DBUILD_PYTHON=OFF \
			-DUSE_FFMPEG=OFF -DUSE_ZLIB=OFF -DUSE_LIBZIP=OFF -DUSE_SQLITE3=OFF \
			-DUSE_ELF=OFF -DUSE_EDITLINE=OFF -DUSE_DISCORD_RPC=OFF \
			-DENABLE_SCRIPTING=OFF; \
	fi
	@$(CMAKE) --build $(CORE)/$(BUILD) --target mgba_libretro -j4
	@mkdir -p $(dir $(OUT))
	@cp $(BUILD)/mgba_libretro.a $(OUT)
	@echo "AR $(OUT)"

clean:
	@rm -rf $(BUILD) lib
