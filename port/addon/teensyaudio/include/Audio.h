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
#include "mixer.h"
#include "synth_sine.h"

#endif
