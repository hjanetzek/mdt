/*
   Galactic reverb for MicroDexed-touch (Linux/Circle ports and Teensy 4.1 with PSRAM,
   GALACTIC_REVERBS, see effect_galactic_mem.h)

   A port of Airwindows "Galactic" by Chris Johnson
   (https://github.com/airwindows/airwindows, plugins/.../Galactic).
   Copyright (c) 2016 airwindows. Airwindows uses the MIT license:

   Permission is hereby granted, free of charge, to any person obtaining a copy
   of this software and associated documentation files (the "Software"), to deal
   in the Software without restriction, including without limitation the rights
   to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
   copies of the Software, and to permit persons to whom the Software is
   furnished to do so, subject to the following conditions:

   The above copyright notice and this permission notice shall be included in
   all copies or substantial portions of the Software.

   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
   IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
   FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
   LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
   OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
   THE SOFTWARE.

   Changes for MDT: float delay lines (about 530 KB, allocated when Galactic
   is first selected), only the 44.1 kHz path (MDT's fixed sample rate), always
   100 % wet (MDT feeds the reverb from its send mixers), no output dither (MDT
   converts to 16 bit). The delay network, filters and modulation are the
   original's. Used by AudioEffectPlateReverb as its alternative algorithm.
*/

#ifndef _EFFECT_GALACTIC_H
#define _EFFECT_GALACTIC_H

#include "effect/effect_galactic_mem.h"

#ifdef GALACTIC_REVERBS

#include <stdint.h>

class GalacticReverb
{
public:
  GalacticReverb() {}
  ~GalacticReverb() { end(); }

  // the delay lines; false: out of memory (Galactic then stays silent)
  bool begin(void);
  void end(void);
  bool ready(void) const { return pool != nullptr; }
  void clear(void);                        // silence the tail

  // Galactic's controls, 0..1 each:
  //   replace     how fast the tail is replaced by new sound (higher: shorter)
  //   brightness  the lowpass in the loop (higher: brighter)
  //   detune      the depth of the pitch drift (higher: more chorus)
  //   bigness     the size of the space
  void set(float replace, float brightness, float detune, float bigness)
  {
    A = clamp01(replace); B = clamp01(brightness); C = clamp01(detune); D = clamp01(bigness);
  }

  // n samples, stereo in, stereo out (the reverb alone), -1..1 floats
  void process(const float *inL, const float *inR, float *outL, float *outR, int n);

private:
  static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

  float A = 0.5f, B = 0.5f, C = 0.5f, D = 1.0f;   // Airwindows' defaults

  float *pool = nullptr;                   // every delay line, one allocation
  float *aIL, *aJL, *aKL, *aLL, *aAL, *aBL, *aCL, *aDL, *aEL, *aFL, *aGL, *aHL, *aML;
  float *aIR, *aJR, *aKR, *aLR, *aAR, *aBR, *aCR, *aDR, *aER, *aFR, *aGR, *aHR, *aMR;

  float iirAL = 0, iirBL = 0, iirAR = 0, iirBR = 0;
  float feedbackAL = 0, feedbackBL = 0, feedbackCL = 0, feedbackDL = 0;
  float feedbackAR = 0, feedbackBR = 0, feedbackCR = 0, feedbackDR = 0;
  double vibM = 3.0, oldfpd = 429496.7295;

  int countA = 1, countB = 1, countC = 1, countD = 1;
  int countE = 1, countF = 1, countG = 1, countH = 1;
  int countI = 1, countJ = 1, countK = 1, countL = 1, countM = 1;

  uint32_t fpdL = 17, fpdR = 31;           // noise against denormals (and the drift's seed)
};

#endif // GALACTIC_REVERBS
#endif
