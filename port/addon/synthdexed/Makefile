#
# Makefile - Synth_Dexed (from MicroDexed-touch/third-party) for Circle (libsynthdexed.a)
#
# Built in Teensy mode (AudioSynthDexed on the teensyaudio addon), enabled
# by TEENSY_AUDIO_CIRCLE in the guards of the circle-port branch.
#
STDLIBHOME	?= ../../../circle-stdlib
TEENSYAUDIO	?= ../../../teensy-audio
SYNTHDEXED	?= ../../../MicroDexed-touch/third-party/Synth_Dexed/src

include $(STDLIBHOME)/Config.mk

include sources.mk
OBJS	= $(SYNTHDEXED_OBJS)

VPATH	= $(SYNTHDEXED)

include ../../circle-build.mk
include $(CIRCLEHOME)/Rules.mk

INCLUDE := -I ../arduino/include -I ../arduino/teensycore -I ../teensyaudio/include -I $(SYNTHDEXED) $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE) \
	   -I $(TEENSYAUDIO)
CPPFLAGS += -std=gnu++17
DEFINE += -DTEENSY_AUDIO_GENERIC_DSP -DTEENSY_AUDIO_CIRCLE

EXTRACLEAN = libsynthdexed.a

.DEFAULT_GOAL := libsynthdexed.a

libsynthdexed.a: $(OBJS)
	@echo "  AR    $@"
	@rm -f $@
	@$(AR) cr $@ $(OBJS)

-include $(DEPS)
