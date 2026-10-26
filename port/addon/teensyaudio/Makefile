#
# Makefile - Teensy Audio Library for Circle (libteensyaudio.a)
#
# Builds the Circle specific core (AudioStream, I2S device, platform layer)
# and a selected set of objects from the unmodified Teensy Audio checkout.
#
STDLIBHOME	?= ../../../circle-stdlib
TEENSYAUDIO	?= ../../../teensy-audio

include $(STDLIBHOME)/Config.mk

# Circle port
OBJS	= AudioStream.o platform_circle.o output_i2s.o teensyaudiodevice.o

# objects from teensy-audio (found through VPATH, built here)
include sources.mk
OBJS	+= $(TEENSYAUDIO_OBJS)

VPATH	= $(TEENSYAUDIO) $(TEENSYAUDIO)/utility

include ../../circle-build.mk
include $(CIRCLEHOME)/Rules.mk

INCLUDE := -I include -I ../arduino/include -I ../arduino/teensycore $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) -I $(TEENSYAUDIO) -I $(TEENSYAUDIO)/utility
CPPFLAGS += -std=gnu++17
DEFINE += -DTEENSY_AUDIO_GENERIC_DSP -DTEENSY_AUDIO_CIRCLE

EXTRACLEAN = libteensyaudio.a

.DEFAULT_GOAL := libteensyaudio.a

libteensyaudio.a: $(OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(OBJS)

-include $(DEPS)
