//
// Audio.h
//
// Circle port: the subset of the Teensy Audio Library built into
// libteensyaudio.a (see Makefile). Hardware I/O objects are replaced by
// output_i2s.h (AudioOutputI2S, AudioInputI2S).
//
#ifndef Audio_h_
#define Audio_h_

#include "Arduino.h"
#include "AudioStream.h"

#include "utility/dspinst.h"	// via object headers on Teensy

#include "output_i2s.h"
#include "output_null.h"

// all portable objects of the library (see Makefile)
#include "analyze_peak.h"
#include "analyze_print.h"
#include "analyze_rms.h"
#include "analyze_tonedetect.h"
#include "effect_bitcrusher.h"
#include "effect_chorus.h"
#include "effect_combine.h"
#include "effect_delay.h"
#include "effect_delay_ext.h"
#include "effect_envelope.h"
#include "effect_fade.h"
#include "effect_flange.h"
#include "effect_freeverb.h"
#include "effect_granular.h"
#include "effect_midside.h"
#include "effect_multiply.h"
#include "effect_rectifier.h"
#include "effect_wavefolder.h"
#include "effect_waveshaper.h"
#include "filter_biquad.h"
#include "filter_variable.h"
#include "mixer.h"
#include "play_memory.h"
#include "play_queue.h"
#include "play_sd_raw.h"
#include "play_sd_wav.h"
#include "play_serialflash_raw.h"
#include "record_queue.h"
#include "synth_dc.h"
#include "synth_karplusstrong.h"
#include "synth_pinknoise.h"
#include "synth_pwm.h"
#include "synth_simple_drum.h"
#include "synth_sine.h"
#include "synth_waveform.h"
#include "synth_wavetable.h"
#include "synth_whitenoise.h"

#endif
