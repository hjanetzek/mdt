#
# Makefile - T2.3/T2.4: I2S slave output + loopback input, Teensy Audio graph on core 1
#
STDLIBHOME = ../../../../circle-stdlib
PORT = ../../..
DEVKIT = $(PORT)/devkit
TEENSYAUDIO = $(PORT)/addon/teensyaudio
HAL = $(PORT)/hal/zynthian_v4

include $(STDLIBHOME)/Config.mk

OBJS	= main.o kernel.o $(DEVKIT)/netdebug.o $(DEVKIT)/crashlog.o $(DEVKIT)/audiotestdevice.o $(HAL)/zynadac.o

include $(CIRCLEHOME)/Rules.mk

INCLUDE := -I $(TEENSYAUDIO)/include -I $(PORT)/../teensy-audio $(CIRCLE_STDLIB_INCLUDES) \
	   -I $(DEVKIT) -I $(HAL) $(INCLUDE)
LIBS := $(TEENSYAUDIO)/libteensyaudio.a $(CIRCLEHOME)/lib/sound/libsound.a $(CIRCLE_STDLIB_LIBS)
CPPFLAGS += -std=c++17
DEFINE += -DTEENSY_AUDIO_GENERIC_DSP

-include $(DEPS)
