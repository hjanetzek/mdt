#
# sources.mk - objects of the unmodified teensy-audio checkout that the port
# uses: all portable objects (no Teensy I/O hardware, no codec control).
# Shared by the Circle build (Makefile) and the Linux host build.
#
TEENSYAUDIO_OBJS = analyze_peak.o analyze_print.o analyze_rms.o analyze_tonedetect.o data_bandlimit_step.o data_ulaw.o data_waveforms.o data_windows.o effect_bitcrusher.o effect_chorus.o effect_combine.o effect_delay.o effect_delay_ext.o effect_envelope.o effect_fade.o effect_flange.o effect_freeverb.o effect_granular.o effect_midside.o effect_multiply.o effect_rectifier.o effect_wavefolder.o effect_waveshaper.o filter_biquad.o filter_variable.o mixer.o play_memory.o play_queue.o play_sd_raw.o play_sd_wav.o play_serialflash_raw.o record_queue.o synth_dc.o synth_karplusstrong.o synth_pinknoise.o synth_pwm.o synth_simple_drum.o synth_sine.o synth_waveform.o synth_wavetable.o synth_whitenoise.o
