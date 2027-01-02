#-------------------------------------------------------------------------------
# Retro Online - emulador multi-consola para Switch 2 (kaiHEN, ounce-devkit) y
# Nintendo Switch 1 (libnx + devkitPro SDL2).
#
# Switch 2 (por defecto):
#   make -j4                     (tools/build.ps1 -> retro-online.nro)
# Switch 1:
#   make PLATFORM=switch1 -j4    (tools/build-switch1.sh -> retro-online-switch1.nro)
#-------------------------------------------------------------------------------
.SUFFIXES:
#-------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)
PLATFORM ?= switch2

#-------------------------------------------------------------------------------
ifeq ($(PLATFORM),switch1)
# Nintendo Switch 1 (Atmosphere / hbmenu): libnx + portlibs/switch. Uses
# libnx JIT for the Nintendo 64 dynarec and has no kaiHEN extras.
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := retro-online-switch1
BUILD       := build-switch1
SOURCES     := source
INCLUDES    := include third_party/gambatte/libgambatte/libretro-common/include third_party/rcheevos/include third_party/rcheevos/src
ROMFS       := romfs

APP_TITLE   := Retro Online 1.0.1 (Switch 1)
APP_AUTHOR  := Retro Online
APP_VERSION := 1.0.1
ICON        := retro-online.jpg

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS      := -g -Wall -O2 -ffunction-sections -fdata-sections \
               $(ARCH) $(DEFINES)
CFLAGS      += $(INCLUDE) -D__SWITCH__ -DRETRO_NO_N64
CFLAGS      += -I$(DEVKITPRO)/portlibs/switch/include/SDL2

CXXFLAGS    := $(CFLAGS) -std=gnu++17 -Wno-unused-parameter
ASFLAGS     := -g $(ARCH)
LDFLAGS      = -specs=$(LIBNX)/switch.specs -g $(ARCH) \
               -Wl,-Map,$(notdir $*.map) -Wl,--gc-sections
# v1.6.0 diagnostics: route abort() to __wrap_abort (logs the crash reason and
# exits cleanly instead of an Atmosphere panic that hides the trace).
LDFLAGS     += -Wl,--wrap=abort

SW1PORTS    := $(DEVKITPRO)/portlibs/switch
SW1LIBS     := $(CURDIR)/third_party/gambatte/lib/switch1 $(CURDIR)/third_party/fceumm/lib/switch1 \
               $(CURDIR)/third_party/snes9x/lib/switch1 $(CURDIR)/third_party/mgba/lib/switch1 \
               $(CURDIR)/third_party/genesis_plus_gx/lib/switch1 $(CURDIR)/third_party/beetle_vb/lib/switch1 \
               $(CURDIR)/third_party/gw/lib/switch1 $(CURDIR)/third_party/pokemini/lib/switch1 \
               $(CURDIR)/third_party/yabause/lib/switch1 $(CURDIR)/third_party/mupen64plus_next/lib/switch1 \
               $(CURDIR)/third_party/rcheevos/lib/switch1

LIBS        := -Wl,--start-group \
               -lSDL2_image -lSDL2_ttf -lSDL2 \
               -lfreetype -lharfbuzz -lpng -ljpeg -lwebp -lz -lbz2 \
               -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx -lpthread -lm \
               -lgambatte_core -lfceumm_core -lsnes9x_core -lmgba_core \
               -lgenesis_core -lbeetle_vb_core -lgw_core -lpokemini_core -lyabause_core \
               -lmupen64_next_core -lrcheevos \
               -Wl,--end-group

LIBDIRS     := $(SW1PORTS) $(DEVKITPRO)/libnx
CORELIBDIRS := $(SW1LIBS)
CORE_DIRS   := gambatte fceumm snes9x mgba genesis_plus_gx beetle_vb gw pokemini yabause rcheevos

else
# Nintendo Switch 2 (kaiHEN / ounce-devkit): libounce + OunceVK + libkaihen.
include $(DEVKITPRO)/libounce/switch2_rules

TARGET      := retro-online
BUILD       := build
SOURCES     := source
INCLUDES    := include third_party/gambatte/libgambatte/libretro-common/include third_party/rcheevos/include third_party/rcheevos/src
ROMFS       := romfs

APP_TITLE   := Retro Online 1.0.1
APP_AUTHOR  := Retro Online
APP_VERSION := 1.0.1
ICON        := retro-online.jpg

ARCH        := $(SWITCH2_CPU) -mtp=soft -fPIE

CFLAGS      := -g -Wall -O2 -ffunction-sections -fdata-sections \
               $(ARCH) $(DEFINES)
CFLAGS      += $(INCLUDE) -D__SWITCH__ -D__SWITCH2__
CFLAGS      += -I$(PORTLIBS)/include/SDL2

CXXFLAGS    := $(CFLAGS) -std=gnu++17 -Wno-unused-parameter
ASFLAGS     := -g $(ARCH)
LDFLAGS      = -specs=$(LIBNX)/switch.specs -g $(ARCH) \
               -Wl,-Map,$(notdir $*.map) -Wl,--gc-sections

LIBS        := -Wl,--start-group \
               -lSDL2_image -lSDL2_ttf -lSDL2 \
               -lfreetype -lharfbuzz -lpng -ljpeg -lwebp -lz -lbz2 \
               -lEGL -lGLESv2 -lglapi -ldrm_nouveau -lnx -lpthread -lm \
               -lgambatte_core -lfceumm_core -lsnes9x_core -lmgba_core \
               -lgenesis_core -lbeetle_vb_core -lgw_core -lpokemini_core -lyabause_core \
               -lmupen64_next_core -lrcheevos \
               $(DEVKITPRO)/portlibs/switch2/lib/kaihen-jit.o \
               -Wl,--end-group

LIBDIRS     := $(PORTLIBS) $(LIBNX) $(CURDIR)/third_party/gambatte $(CURDIR)/third_party/fceumm \
               $(CURDIR)/third_party/snes9x $(CURDIR)/third_party/mgba \
               $(CURDIR)/third_party/genesis_plus_gx $(CURDIR)/third_party/beetle_vb \
               $(CURDIR)/third_party/gw $(CURDIR)/third_party/pokemini $(CURDIR)/third_party/yabause \
               $(CURDIR)/third_party/mupen64plus_next $(CURDIR)/third_party/rcheevos $(DEVKITPRO)/portlibs/switch2
CORELIBDIRS := $(CURDIR)/third_party/gambatte $(CURDIR)/third_party/fceumm \
               $(CURDIR)/third_party/snes9x $(CURDIR)/third_party/mgba \
               $(CURDIR)/third_party/genesis_plus_gx $(CURDIR)/third_party/beetle_vb \
               $(CURDIR)/third_party/gw $(CURDIR)/third_party/pokemini $(CURDIR)/third_party/yabause
CORE_DIRS   := gambatte fceumm snes9x mgba genesis_plus_gx beetle_vb gw pokemini yabause rcheevos
endif

ifneq ($(BUILD),$(notdir $(CURDIR)))
#-------------------------------------------------------------------------------
export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)

export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES      := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES      := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))

ifeq ($(strip $(CPPFILES)),)
    export LD := $(CC)
else
    export LD := $(CXX)
endif

export SRCFILES := $(CPPFILES) $(CFILES) $(SFILES)
export OFILES   := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                   $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                   -I$(CURDIR)/$(BUILD)

# Library search paths: LIBDIRS (each with /lib) and the core archives
# (third_party/<core>/lib on Switch 2; on Switch 1 CORELIBDIRS already holds
# the lib/switch1 folders).
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib) $(foreach dir,$(CORELIBDIRS),-L$(dir)/lib) \
                   $(if $(filter switch1,$(PLATFORM)),$(foreach dir,$(CORELIBDIRS),-L$(dir)))

export APP_ICON := $(TOPDIR)/$(ICON)
export NROFLAGS += --icon=$(APP_ICON)
export NROFLAGS += --nacp=$(CURDIR)/$(TARGET).nacp
ifneq ($(ROMFS),)
    export NROFLAGS += --romfsdir=$(CURDIR)/$(ROMFS)
endif

.PHONY: $(BUILD) clean all core

all: $(BUILD)

core:
ifeq ($(PLATFORM),switch1)
	@for d in $(CORE_DIRS); do $(MAKE) --no-print-directory -C third_party/$$d SWITCH1=1 -j4 || exit 1; done
else
	@$(MAKE) --no-print-directory -C third_party/gambatte -j4
	@$(MAKE) --no-print-directory -C third_party/fceumm -j4
	@$(MAKE) --no-print-directory -C third_party/snes9x -j4
	@$(MAKE) --no-print-directory -C third_party/mgba -j4
	@$(MAKE) --no-print-directory -C third_party/genesis_plus_gx -j4
	@$(MAKE) --no-print-directory -C third_party/beetle_vb -j4
	@$(MAKE) --no-print-directory -C third_party/gw -j4
	@$(MAKE) --no-print-directory -C third_party/pokemini -j4
	@$(MAKE) --no-print-directory -C third_party/yabause -j4
	@$(MAKE) --no-print-directory -C third_party/rcheevos -j4
endif

$(BUILD): core
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f "$(CURDIR)/Makefile"

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).nacp $(TARGET).elf
ifeq ($(PLATFORM),switch1)
	@for d in $(CORE_DIRS); do $(MAKE) --no-print-directory -C third_party/$$d SWITCH1=1 clean; done
else
	@$(MAKE) --no-print-directory -C third_party/gambatte clean
	@$(MAKE) --no-print-directory -C third_party/fceumm clean
	@$(MAKE) --no-print-directory -C third_party/snes9x clean
	@$(MAKE) --no-print-directory -C third_party/mgba clean
	@$(MAKE) --no-print-directory -C third_party/genesis_plus_gx clean
	@$(MAKE) --no-print-directory -C third_party/beetle_vb clean
	@$(MAKE) --no-print-directory -C third_party/gw clean
	@$(MAKE) --no-print-directory -C third_party/pokemini clean
	@$(MAKE) --no-print-directory -C third_party/yabause clean
	@$(MAKE) --no-print-directory -C third_party/rcheevos clean
endif

#-------------------------------------------------------------------------------
else
#-------------------------------------------------------------------------------
.PHONY: all

DEPENDS := $(OFILES:.o=.d)

all: $(OUTPUT).nro

$(OUTPUT).nro : $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf : $(OFILES)

-include $(DEPENDS)

#-------------------------------------------------------------------------------
endif
#-------------------------------------------------------------------------------
