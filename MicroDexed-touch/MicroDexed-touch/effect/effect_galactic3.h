/*
   Galactic3 reverb for MicroDexed-touch (Linux/Circle ports and Teensy 4.1 with
   PSRAM: GALACTIC_REVERBS, see effect_galactic_mem.h)

   A port of Airwindows "Galactic3" by Chris Johnson
   (https://github.com/airwindows/airwindows). Copyright (c) airwindows.
   Airwindows uses the MIT license:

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

   Changes for MDT: only the 44.1 kHz path (MDT's fixed sample rate), always
   100 % wet (MDT feeds the reverb from its send mixers: Dry/Wet fixed at
   1.0), fixed start values for the denormal guard instead of rand(), no
   output dither (MDT converts to 16 bit), pow(x,4) in the sample loop as
   x*x*x*x. The member variables, reset and processing are the original's
   otherwise (processReplacing). Ports: about 1 MB, Teensy: about 530 KB, allocated when Galactic3 is first selected. The delay lines are
   galactic_sample_t: double on the ports (as the original), float on the
   Teensy, where the object lives in the PSRAM and sin() in the sample loop
   is sinf(). Used by AudioEffectPlateReverb as an alternative algorithm.
*/

#ifndef _EFFECT_GALACTIC3_H
#define _EFFECT_GALACTIC3_H

#include "effect/effect_galactic_mem.h"

#ifdef GALACTIC_REVERBS

#include <stdint.h>

class Galactic3Reverb
{
public:
  Galactic3Reverb() { reset(); }

  void reset(void);                        // the original's start state, no tail

  // Galactic3's controls, 0..1 each:
  //   replace     how fast the tail is replaced (higher: shorter)
  //   brightness  the lowpass (higher: brighter)
  //   detune      the depth of the pitch drift
  //   derez       the internal sample rate (lower: grainier)
  //   bigness     the size of the space
  void set(float replace, float brightness, float detune, float derez, float bigness)
  {
    A = clamp01(replace); B = clamp01(brightness); C = clamp01(detune); D = clamp01(derez); E = clamp01(bigness);
  }

  // n samples, stereo in, stereo out (the reverb alone), -1..1 floats
  void process(const float *inL, const float *inR, float *outL, float *outR, int n);

private:
  static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }


    
	double iirAL;
	double iirBL;
	
	galactic_sample_t aIL[6480];
	galactic_sample_t aJL[3660];
	galactic_sample_t aKL[1720];
	galactic_sample_t aLL[680];
	
	galactic_sample_t aAL[9700];
	galactic_sample_t aBL[6000];
	galactic_sample_t aCL[2320];
	galactic_sample_t aDL[940];
	
	galactic_sample_t aEL[15220];
	galactic_sample_t aFL[8460];
	galactic_sample_t aGL[4540];
	galactic_sample_t aHL[3200];
	
	galactic_sample_t aML[3111];
	galactic_sample_t aMR[3111];
	double vibML, vibMR, depthM, oldfpd;
	
	double feedbackAL;
	double feedbackBL;
	double feedbackCL;
	double feedbackDL;
		
	double iirAR;
	double iirBR;
	
	galactic_sample_t aIR[6480];
	galactic_sample_t aJR[3660];
	galactic_sample_t aKR[1720];
	galactic_sample_t aLR[680];
	
	galactic_sample_t aAR[9700];
	galactic_sample_t aBR[6000];
	galactic_sample_t aCR[2320];
	galactic_sample_t aDR[940];
	
	galactic_sample_t aER[15220];
	galactic_sample_t aFR[8460];
	galactic_sample_t aGR[4540];
	galactic_sample_t aHR[3200];
	
	double feedbackAR;
	double feedbackBR;
	double feedbackCR;
	double feedbackDR;
		
	int countA, delayA;
	int countB, delayB;
	int countC, delayC;
	int countD, delayD;
	int countE, delayE;
	int countF, delayF;
	int countG, delayG;
	int countH, delayH;
	int countI, delayI;
	int countJ, delayJ;
	int countK, delayK;
	int countL, delayL;
	int countM, delayM;//all these ints are shared across channels, not duplicated
	
	double vibM;
	
	enum {
		bez_AL,
		bez_AR,
		bez_BL,
		bez_BR,
		bez_CL,
		bez_CR,	
		bez_InL,
		bez_InR,
		bez_UnInL,
		bez_UnInR,
		bez_SampL,
		bez_SampR,
		bez_cycle,
		bez_total
	}; //the new undersampling. bez signifies the bezier curve reconstruction
	double bez[bez_total];	
	
	uint32_t fpdL;
	uint32_t fpdR;

  float A = 0.5f, B = 0.5f, C = 0.5f, D = 1.0f, E = 1.0f, F = 1.0f;        // Airwindows' defaults, Dry/Wet = 1: 100 % wet
};

#endif // GALACTIC_REVERBS
#endif // _EFFECT_GALACTIC3_H
