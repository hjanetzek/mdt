/*
   MicroDexed-touch: the engine's sample rate, at compile time

   One rate for all of MDT's code, C and C++: SAMPLE_RATE (Hz, an integer),
   from MDT_SAMPLE_RATE.
   The C engines (synth_drums/, ambient/) include this file, config.h
   includes it for the rest. The third-party engines keep a default of their
   own that MDT checks against this one at compile time (Synth_Dexed's
   SAMPLE_RATE: here; Synth_LXR's LXR_SAMPLE_RATE: lxr_drums; Synth_J6's
   SAMPLING_RATE: plugins/plugin_j6.cpp; Synth_Braids' BRAIDS_SAMPLE_RATE,
   the rate its pitch tables are corrected for: braids.cpp), as is the
   audio library's rate
   (AUDIO_SAMPLE_RATE_EXACT: MicroDexed-touch.ino; the Teensy's I2S runs at
   44117.6 Hz, the ports at what their AudioStream.h says).

   The built-in drum samples and the samples on the SD card are 44.1 kHz
   data (a few drum samples 48 or 30 kHz): the sample loader plays any WAV
   file at this rate, off pitch at another (the ports, built at 48 kHz with
   -DMDT_SAMPLE_RATE=48000, resample the SD card content with
   tools/sdcontent.py).
*/
#ifndef MDT_SAMPLE_RATE_H
#define MDT_SAMPLE_RATE_H

// set it here, or for the whole build with -DMDT_SAMPLE_RATE=N: the
// third-party engines' defaults and the ports' audio library follow the
// define (the Teensy's I2S rate is fixed: 44100 only)
#ifndef MDT_SAMPLE_RATE
#define MDT_SAMPLE_RATE 44100
#endif

/* Synth_Dexed's synth_dexed.h defines SAMPLE_RATE 44100 unless defined: the
   two must agree, in whatever order they are included */
#ifndef SAMPLE_RATE
#define SAMPLE_RATE MDT_SAMPLE_RATE
#elif SAMPLE_RATE != MDT_SAMPLE_RATE
#error "SAMPLE_RATE (Synth_Dexed's synth_dexed.h) differs from MDT_SAMPLE_RATE (sample_rate.h)"
#endif

#endif
