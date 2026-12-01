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

include $(PORT)/circle-build.mk
include $(CIRCLEHOME)/Rules.mk

DEFINE	+= $(MDT_DEFINES) -DTEENSY_AUDIO_CIRCLE -DTEENSY_AUDIO_GENERIC_DSP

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
