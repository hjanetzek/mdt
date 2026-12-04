/*
   Galactic2 reverb for MicroDexed-touch (Linux/Circle ports and Teensy 4.1 with
   PSRAM: GALACTIC_REVERBS, see effect_galactic_mem.h)

   A port of Airwindows "Galactic2" by Chris Johnson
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
   100 % wet (MDT feeds the reverb from its send mixers: Wetness fixed at
   1.0), fixed start values for the denormal guard instead of rand(), no
   output dither (MDT converts to 16 bit), pow(x,4) in the sample loop as
   x*x*x*x. The member variables, reset and processing are the original's
   otherwise (processReplacing). Ports: about 460 KB, Teensy: about 230 KB, allocated when Galactic2 is first selected. The delay lines are
   galactic_sample_t: double on the ports (as the original), float on the
   Teensy, where the object lives in the PSRAM and sin() in the sample loop
   is sinf(). Used by AudioEffectPlateReverb as an alternative algorithm.
*/

#ifndef _EFFECT_GALACTIC2_H
#define _EFFECT_GALACTIC2_H

#include "effect/effect_galactic_mem.h"

#ifdef GALACTIC_REVERBS

#include <stdint.h>

class Galactic2Reverb
{
public:
  Galactic2Reverb() { reset(); }

  void reset(void);                        // the original's start state, no tail

  // Galactic2's controls, 0..1 each:
  //   drive       the input level into the tank
  //   sustain     the regeneration (higher: longer tail)
  //   darken      how many averaging stages (higher: darker)
  void set(float drive, float sustain, float darken)
  {
    A = clamp01(drive); B = clamp01(sustain); C = clamp01(darken);
  }

  // n samples, stereo in, stereo out (the reverb alone), -1..1 floats
  void process(const float *inL, const float *inR, float *outL, float *outR, int n);

private:
  static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
  static constexpr int shortA = 683;
  static constexpr int shortB = 2339;
  static constexpr int shortC = 2381;
  static constexpr int shortD = 887;
  static constexpr int shortE = 743;
  static constexpr int shortF = 1823;
  static constexpr int shortG = 1151;
  static constexpr int shortH = 2833;
  static constexpr int shortI = 521;
  static constexpr int shortJ = 3331;
  static constexpr int shortK = 2851;
  static constexpr int shortL = 1747;
  static constexpr int shortM = 3389;
  static constexpr int shortN = 83;
  static constexpr int shortO = 443;
  static constexpr int shortP = 3221; //290 ms, 10004 seat stadium. Scarcity, 1 in 55796

	
	double feedbackA;
	double feedbackB;
	double feedbackC;
	double feedbackD;
	
	double iirA;
	double iirB;
	double iirC;
	double iirD;
	double iirE;
	double iirF;
	double iirG;
	double iirH;
	
	galactic_sample_t aAL[shortA+5];
	galactic_sample_t aBL[shortB+5];
	galactic_sample_t aCL[shortC+5];
	galactic_sample_t aDL[shortD+5];
	galactic_sample_t aEL[shortE+5];
	galactic_sample_t aFL[shortF+5];
	galactic_sample_t aGL[shortG+5];
	galactic_sample_t aHL[shortH+5];
	galactic_sample_t aIL[shortI+5];
	galactic_sample_t aJL[shortJ+5];
	galactic_sample_t aKL[shortK+5];
	galactic_sample_t aLL[shortL+5];
	galactic_sample_t aML[shortM+5];
	galactic_sample_t aNL[shortN+5];
	galactic_sample_t aOL[shortO+5];
	galactic_sample_t aPL[shortP+5];
	
	galactic_sample_t aAR[shortA+5];
	galactic_sample_t aBR[shortB+5];
	galactic_sample_t aCR[shortC+5];
	galactic_sample_t aDR[shortD+5];
	galactic_sample_t aER[shortE+5];
	galactic_sample_t aFR[shortF+5];
	galactic_sample_t aGR[shortG+5];
	galactic_sample_t aHR[shortH+5];
	galactic_sample_t aIR[shortI+5];
	galactic_sample_t aJR[shortJ+5];
	galactic_sample_t aKR[shortK+5];
	galactic_sample_t aLR[shortL+5];
	galactic_sample_t aMR[shortM+5];
	galactic_sample_t aNR[shortN+5];
	galactic_sample_t aOR[shortO+5];
	galactic_sample_t aPR[shortP+5];
	
	double feedbackAL;
	double feedbackBL;
	double feedbackCL;
	double feedbackDL;
	
	double feedbackDR;
	double feedbackHR;
	double feedbackLR;
	double feedbackPR;
	
	double previousAL;
	double previousBL;
	double previousCL;
	double previousDL;
	double previousEL;
	
	double lastRefL[7];
	
	double previousAR;
	double previousBR;
	double previousCR;
	double previousDR;
	double previousER;
	
	double lastRefR[7];
	
	int countAL;
	int countBL;
	int countCL;
	int countDL;
	int countEL;
	int countFL;
	int countGL;
	int countHL;
	int countIL;
	int countJL;
	int countKL;
	int countLL;		
	int countML;		
	int countNL;		
	int countOL;		
	int countPL;		
	
	int countAR;
	int countBR;
	int countCR;
	int countDR;
	int countER;
	int countFR;
	int countGR;
	int countHR;
	int countIR;
	int countJR;
	int countKR;
	int countLR;		
	int countMR;		
	int countNR;		
	int countOR;		
	int countPR;		
	
	int countZ;		
	
	int cycle;
	
	double prevMulchAL;
	double prevMulchAR;
	double prevMulchBL;
	double prevMulchBR;
	double prevMulchCL;
	double prevMulchCR;
	double prevMulchDL;
	double prevMulchDR;
	double prevMulchEL;
	double prevMulchER;
	
	double prevOutAL;
	double prevOutAR;
	double prevOutBL;
	double prevOutBR;
	double prevOutCL;
	double prevOutCR;
	double prevOutDL;
	double prevOutDR;
	double prevOutEL;
	double prevOutER;
	
	double finalOutAL;
	double finalOutAR;
	double finalOutBL;
	double finalOutBR;
	double finalOutCL;
	double finalOutCR;
	double finalOutDL;
	double finalOutDR;
	double finalOutEL;
	double finalOutER;
	
	double prevInAL;
	double prevInAR;
	double prevInBL;
	double prevInBR;
	double prevInCL;
	double prevInCR;
	double prevInDL;
	double prevInDR;
	double prevInEL;
	double prevInER;
	
	double inTrimA;
	double inTrimB;
	double wetA;
	double wetB;	
		
	uint32_t fpdL;
	uint32_t fpdR;

  float A = 0.5f, B = 0.5f, C = 0.5f, D = 1.0f;        // Airwindows' defaults, Wetness = 1: 100 % wet
};

#endif // GALACTIC_REVERBS
#endif // _EFFECT_GALACTIC2_H
