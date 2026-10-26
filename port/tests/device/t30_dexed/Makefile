#
# Makefile - M2: Dexed played from DIN MIDI, headless
#
STDLIBHOME = ../../../../circle-stdlib
PORT = ../../..
DEVKIT = $(PORT)/devkit
TEENSYAUDIO = $(PORT)/addon/teensyaudio
SYNTHDEXED = $(PORT)/addon/synthdexed
HAL = $(PORT)/hal/zynthian_v4
MDT = $(PORT)/../MicroDexed-touch

include $(STDLIBHOME)/Config.mk

OBJS	= main.o kernel.o midiparser.o \
	  $(DEVKIT)/netdebug.o $(DEVKIT)/crashlog.o $(DEVKIT)/audiotestdevice.o \
	  $(HAL)/zynadac.o

include $(PORT)/circle-build.mk
include $(CIRCLEHOME)/Rules.mk

INCLUDE := -I $(PORT)/addon/arduino/include -I $(PORT)/addon/arduino/teensycore -I $(TEENSYAUDIO)/include -I $(PORT)/../teensy-audio \
	   -I $(MDT)/third-party/Synth_Dexed/src -I $(MDT)/third-party/Synth_Dexed/examples/Banks \
	   $(CIRCLE_STDLIB_INCLUDES) -I $(DEVKIT) -I $(HAL) $(INCLUDE)
LIBS := $(SYNTHDEXED)/libsynthdexed.a $(TEENSYAUDIO)/libteensyaudio.a $(PORT)/addon/arduino/libarduino.a \
	$(CIRCLEHOME)/lib/sound/libsound.a $(CIRCLE_STDLIB_LIBS)
CPPFLAGS += -std=gnu++17
DEFINE += -DTEENSY_AUDIO_GENERIC_DSP -DTEENSY_AUDIO_CIRCLE

-include $(DEPS)
