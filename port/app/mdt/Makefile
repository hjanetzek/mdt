#
# Makefile - MicroDexed-touch on Circle (Zynthian V4)
#
STDLIBHOME = ../../../circle-stdlib
PORT = ../..

include $(STDLIBHOME)/Config.mk

# the Circle kernel and the port's support code
OBJS	= main.o kernel.o ili9341emu.o nativefont.o mdtdisplay.o mdtinput.o mdttouch.o mdtusbmidi.o mdtjam.o \
	  $(PORT)/devkit/netdebug.o $(PORT)/devkit/crashlog.o $(PORT)/devkit/audiotestdevice.o \
	  $(PORT)/hal/zynthian_v4/zynadac.o $(PORT)/hal/zynthian_v4/zynscreen.o $(PORT)/hal/zynthian_v4/zynmcp.o $(PORT)/hal/zynthian_v4/zyntouch.o

include mdt-sources.mk
OBJS	+= $(MDT_OBJS)
VPATH	= $(MDT_VPATH)

# like the Teensy build: unused code is dropped (and may call undefined
# functions, e.g. ILI9341_t3n::drawFontChar)
GC_SECTIONS = 1

# allocations are zeroed, as MicroDexed-touch expects (arduino/zeromalloc.cpp)
LDFLAGS += --wrap=malloc

# Bazz (PLUGIN_AMYX_BAZZ), compiled from an amyx-bazzline checkout:
# make MDT_BAZZ_DIR=<amyx-bazzline>. PRIVATE BUILDS ONLY: non-commercial
# code (LXR02 Open-Source licence) that GPL-3 distribution forbids
# (port/PLUGIN_PLAN_BAZZ.md); port/ci refuses a kernel with it
ifneq ($(MDT_BAZZ_DIR),)
BAZZ_OBJS = bazz_voice.o bazz_dsp.o bazz_tables.o
OBJS	+= $(BAZZ_OBJS)
VPATH	+= $(MDT_BAZZ_DIR)/plugins/bazz_voice
endif

include $(PORT)/circle-build.mk
include $(CIRCLEHOME)/Rules.mk

DEFINE	+= $(MDT_DEFINES) -DTEENSY_AUDIO_CIRCLE -DTEENSY_AUDIO_GENERIC_DSP
ifneq ($(MDT_BAZZ_DIR),)
DEFINE	+= -DPLUGIN_AMYX_BAZZ
$(info MDT_BAZZ_DIR: with Bazz (LXR02 Open-Source licence, non-commercial): private use only, don't distribute)
endif

INCLUDE := $(MDT_INCLUDE) $(CIRCLE_STDLIB_INCLUDES) -I . -I $(PORT)/devkit -I $(PORT)/hal/zynthian_v4 $(INCLUDE)

LIBS := $(PORT)/addon/synthdexed/libsynthdexed.a $(PORT)/addon/teensyaudio/libteensyaudio.a \
	$(PORT)/addon/arduino/libarduino.a $(CIRCLEHOME)/lib/sound/libsound.a \
	$(CIRCLEHOME)/addon/tftpfileserver/libtftpfileserver.a $(CIRCLE_STDLIB_LIBS)

CPPFLAGS += -std=gnu++17

$(BUILD)/sketch.cpp: $(MDTSRC)/MicroDexed-touch.ino $(PORT)/tools/ino2cpp.py | $(BUILD)
	@echo "  INO   $(notdir $<)"
	@python3 $(PORT)/tools/ino2cpp.py $(INO2CPP_FLAGS) $< $@ -- $(CPP) $(CPPFLAGS) -E

$(BUILD)/lxr_engine.o: INCLUDE += $(LXR_INCLUDE)
$(addprefix $(BUILD)/,$(AMYX_OBJS)): INCLUDE += $(AMYX_INCLUDE)
$(addprefix $(BUILD)/,$(AMYX_OBJS)): CPPFLAGS += $(AMYX_FLAGS)
$(addprefix $(BUILD)/,$(AMYXV_OBJS)): INCLUDE += $(AMYXV_INCLUDE)
$(addprefix $(BUILD)/,$(BAZZ_OBJS)): CFLAGS += -ffp-contract=fast -w
# Bazz's own include directories (its bazz_voice.cmake; since amyx-bazzline 0d51d71
# bazz_tables.c compiles Erica Synths' wavetable.c), for its objects only: they hold
# headers with the same names as MDT's LXR engine
ifneq ($(MDT_BAZZ_DIR),)
BAZZ_INCLUDE := $(shell cmake -DMDT_BAZZ_DIR=$(MDT_BAZZ_DIR) -P $(PORT)/tools/bazz-includes.cmake)
$(addprefix $(BUILD)/,$(BAZZ_OBJS)): INCLUDE += $(BAZZ_INCLUDE)
endif

$(BUILD)/sketch.o: $(BUILD)/sketch.cpp
	@echo "  CPP   sketch.o"
	@$(CPP) $(CPPFLAGS) -MMD -MP -c -o $@ $<

# rebuild everything when the flags change (e.g. a define in mdt-sources.mk)
FLAGS_STAMP = $(BUILD)/flags
ifneq ($(file <$(FLAGS_STAMP)),$(CFLAGS) | $(CPPFLAGS))
$(shell mkdir -p $(BUILD))
$(file >$(FLAGS_STAMP),$(CFLAGS) | $(CPPFLAGS))
endif
$(OBJS) $(BUILD)/sketch.cpp: $(FLAGS_STAMP)

# LIBS is set after Rules.mk, whose link rule does not see it
$(TARGET).img: $(LIBS)

-include $(DEPS)
