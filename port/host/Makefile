#
# Makefile - MicroDexed-touch on the Linux desktop (see LINUX_BUILD_PLAN.md)
#
#   make [-j16] [SANITIZE=1]       -> build/mdt (needs SDL2, zlib, ALSA)
#
PORT = ..
CIRCLEHOME = $(PORT)/../circle-stdlib/libs/circle
SYNTHDEXED = $(PORT)/../MicroDexed-touch/third-party/Synth_Dexed/src
BUILD = build

include $(PORT)/app/mdt/mdt-sources.mk
include $(PORT)/addon/teensyaudio/sources.mk
include $(PORT)/addon/synthdexed/sources.mk

# the host platform
HOST_OBJS = main.o hostplatform.o platform_host.o arduino_time_host.o hostaudio.o \
	    diskio_host.o ffsystem_host.o hostboard.o hostwindow.o hostcontrol.o hostmidi.o

# portable port code (app/mdt, addon/arduino, addon/teensyaudio), FatFs
PORT_OBJS = ili9341emu.o nativefont.o mdtinput.o zynmcp.o mdtnicontrol.o mykontrol.o \
	    arduino_core.o sd.o wire.o timertool.o usbhost.o zeromalloc.o \
	    Print.o Stream.o WString.o nonstd.o usb_midi.o EventResponder.o \
	    AudioStream.o output_i2s.o \
	    ff.o ffunicode.o

OBJS = $(addprefix $(BUILD)/,$(HOST_OBJS) $(PORT_OBJS) $(TEENSYAUDIO_OBJS) $(SYNTHDEXED_OBJS) $(MDT_OBJS))

# the port's own directories first (AudioStream.cpp, usb_midi.cpp, ...)
VPATH = . $(PORT)/app/mdt $(PORT)/hal/zynthian_v4 $(PORT)/addon/arduino $(PORT)/addon/arduino/teensycore $(PORT)/addon/teensyaudio \
	$(TEENSYAUDIO) $(TEENSYAUDIO)/utility $(SYNTHDEXED) $(MDT_VPATH) $(CIRCLEHOME)/addon/fatfs \
	$(CIRCLEHOME)/addon/nicontrol

DEFINES = $(MDT_DEFINES) -DMDT_HOST -DTEENSY_AUDIO_CIRCLE -DTEENSY_AUDIO_GENERIC_DSP
INCLUDES = -I shim -I . $(MDT_INCLUDE) -I $(PORT)/app/mdt -I $(PORT)/hal/zynthian_v4 \
	   -idirafter $(CIRCLEHOME)/addon $(shell pkg-config --cflags sdl2)

OPT ?= -O2
CFLAGS = $(OPT) -g -fsigned-char -ffunction-sections -fdata-sections -MMD -MP \
	 -include shim/hostcompat.h $(DEFINES) $(INCLUDES) -w
CXXFLAGS = $(CFLAGS) -std=gnu++17
# like the Circle build: unused code is dropped (and may call undefined
# functions); allocations are zeroed (addon/arduino/zeromalloc.cpp)
LDFLAGS = -Wl,--gc-sections -Wl,--wrap=malloc -pthread
LIBS = $(shell pkg-config --libs sdl2 zlib alsa)

ifeq ($(SANITIZE),1)
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS += -fsanitize=address,undefined
endif

# const correctness of MicroDexed-touch vs. glibc's C++ strchr()/strstr()
$(BUILD)/UI.o $(BUILD)/voice_categories.o: CXXFLAGS += -fpermissive

# the port's host code with warnings
$(addprefix $(BUILD)/,$(HOST_OBJS)): CXXFLAGS += -Wall -Wno-unused-parameter

$(BUILD)/mdt: $(OBJS)
	@echo "  LD    $@"
	@$(CXX) $(LDFLAGS) -o $@ $(OBJS) $(LIBS)

# rebuild everything when the flags change (e.g. a define in mdt-sources.mk)
FLAGS_STAMP = $(BUILD)/flags
ifneq ($(file <$(FLAGS_STAMP)),$(CFLAGS) | $(CXXFLAGS))
$(shell mkdir -p $(BUILD))
$(file >$(FLAGS_STAMP),$(CFLAGS) | $(CXXFLAGS))
endif
$(OBJS) $(BUILD)/sketch.cpp: $(FLAGS_STAMP)

$(BUILD)/%.o: %.cpp | $(BUILD)
	@echo "  CPP   $<"
	@$(CXX) $(CXXFLAGS) -c -o $@ $<

$(BUILD)/%.o: %.c | $(BUILD)
	@echo "  CC    $<"
	@$(CC) $(CFLAGS) -c -o $@ $<

# the sketch, converted by tools/ino2cpp.py
$(BUILD)/sketch.cpp: $(MDTSRC)/MicroDexed-touch.ino $(PORT)/tools/ino2cpp.py | $(BUILD)
	@echo "  INO   $<"
	@python3 $(PORT)/tools/ino2cpp.py $< $@ -- $(CXX) $(filter-out -MMD -MP,$(CXXFLAGS)) -E

$(BUILD)/sketch.o: $(BUILD)/sketch.cpp
	@echo "  CPP   $<"
	@$(CXX) $(CXXFLAGS) -I $(MDTSRC) -c -o $@ $<

$(BUILD):
	@mkdir -p $@

clean:
	rm -rf $(BUILD)

.PHONY: clean

-include $(OBJS:.o=.d)
