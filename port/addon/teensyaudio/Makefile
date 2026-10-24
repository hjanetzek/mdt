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
# all portable objects (no Teensy I/O hardware, no codec control)
OBJS	+= analyze_peak.o analyze_print.o analyze_rms.o analyze_tonedetect.o data_bandlimit_step.o data_ulaw.o data_waveforms.o data_windows.o effect_bitcrusher.o effect_chorus.o effect_combine.o effect_delay.o effect_delay_ext.o effect_envelope.o effect_fade.o effect_flange.o effect_freeverb.o effect_granular.o effect_midside.o effect_multiply.o effect_rectifier.o effect_wavefolder.o effect_waveshaper.o filter_biquad.o filter_variable.o mixer.o play_memory.o play_queue.o play_sd_raw.o play_sd_wav.o play_serialflash_raw.o record_queue.o synth_dc.o synth_karplusstrong.o synth_pinknoise.o synth_pwm.o synth_simple_drum.o synth_sine.o synth_waveform.o synth_wavetable.o synth_whitenoise.o

VPATH	= $(TEENSYAUDIO) $(TEENSYAUDIO)/utility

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
