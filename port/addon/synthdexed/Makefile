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

OBJS	= dexed.o dx7note.o EngineMkI.o EngineMsfa.o EngineOpl.o env.o exp2.o \
	  fm_core.o fm_op_kernel.o freqlut.o lfo.o pitchenv.o PluginFx.o porta.o \
	  sin.o synth_dexed.o

VPATH	= $(SYNTHDEXED)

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
