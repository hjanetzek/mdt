/*
   Galactic reverb for MicroDexed-touch: a port of Airwindows "Galactic"
   (Copyright (c) 2016 airwindows, MIT license; see effect_galactic.h).
*/

#include "effect/effect_galactic_mem.h"

#ifdef GALACTIC_REVERBS

#include "effect/effect_galactic.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#if !defined(MDT_CIRCLE)
#include <Arduino.h>                       // extmem_malloc(), external_psram_size
extern uint8_t external_psram_size;
#endif

// ---- the delay lines' memory (effect_galactic_mem.h) ----
void *galactic_alloc(size_t bytes)
{
#if defined(MDT_CIRCLE)
  return calloc(1, bytes);
#else
  // Teensy: only the external PSRAM; extmem_malloc() would fall back to the
  // internal RAM, which MDT needs, if no PSRAM chip is fitted
  if (external_psram_size == 0)
    return nullptr;
  void *p = extmem_malloc(bytes);
  if (p)
    memset(p, 0, bytes);
  return p;
#endif
}

void galactic_free(void *p)
{
#if defined(MDT_CIRCLE)
  free(p);
#else
  if (p)
    extmem_free(p);
#endif
}

// delay line lengths (the original's array sizes); one set per channel
enum : int {
  LEN_I = 6480, LEN_J = 3660, LEN_K = 1720, LEN_L = 680,
  LEN_A = 9700, LEN_B = 6000, LEN_C = 2320, LEN_D = 940,
  LEN_E = 15220, LEN_F = 8460, LEN_G = 4540, LEN_H = 3200,
  LEN_M = 3111,
  LEN_CHANNEL = LEN_I + LEN_J + LEN_K + LEN_L + LEN_A + LEN_B + LEN_C + LEN_D
              + LEN_E + LEN_F + LEN_G + LEN_H + LEN_M
};

bool GalacticReverb::begin(void)
{
  if (pool)
    return true;
  pool = (float *)galactic_alloc(2 * LEN_CHANNEL * sizeof(float));
  if (!pool)
    return false;

  float *p = pool;
  aIL = p; p += LEN_I; aJL = p; p += LEN_J; aKL = p; p += LEN_K; aLL = p; p += LEN_L;
  aAL = p; p += LEN_A; aBL = p; p += LEN_B; aCL = p; p += LEN_C; aDL = p; p += LEN_D;
  aEL = p; p += LEN_E; aFL = p; p += LEN_F; aGL = p; p += LEN_G; aHL = p; p += LEN_H;
  aML = p; p += LEN_M;
  aIR = p; p += LEN_I; aJR = p; p += LEN_J; aKR = p; p += LEN_K; aLR = p; p += LEN_L;
  aAR = p; p += LEN_A; aBR = p; p += LEN_B; aCR = p; p += LEN_C; aDR = p; p += LEN_D;
  aER = p; p += LEN_E; aFR = p; p += LEN_F; aGR = p; p += LEN_G; aHR = p; p += LEN_H;
  aMR = p;

  clear();
  return true;
}

void GalacticReverb::end(void)
{
  galactic_free(pool);
  pool = nullptr;
}

void GalacticReverb::clear(void)
{
  if (pool)
    memset(pool, 0, 2 * LEN_CHANNEL * sizeof(float));
  iirAL = iirBL = iirAR = iirBR = 0.0f;
  feedbackAL = feedbackBL = feedbackCL = feedbackDL = 0.0f;
  feedbackAR = feedbackBR = feedbackCR = feedbackDR = 0.0f;
  countA = countB = countC = countD = 1;
  countE = countF = countG = countH = 1;
  countI = countJ = countK = countL = countM = 1;
  vibM = 3.0;
  oldfpd = 429496.7295;
  fpdL = 1557111;                          // the original seeds with rand(), >= 16386
  fpdR = 2963201;
}

// one delay line: write, advance, read (the original's index arithmetic)
#define GAL_TAP(buf, count, delay) buf[(count) - (((count) > (delay)) ? (delay) + 1 : 0)]
#define GAL_ADVANCE(count, delay) { count++; if (count < 0 || count > delay) count = 0; }

void GalacticReverb::process(const float *in1, const float *in2, float *out1, float *out2, int sampleFrames)
{
  if (!pool) {                             // no memory: silence
    memset(out1, 0, sampleFrames * sizeof(float));
    memset(out2, 0, sampleFrames * sizeof(float));
    return;
  }

  // the parameters, as the original derives them (overallscale = 1 at 44.1 kHz)
  const float regen = 0.0625f + ((1.0f - A) * 0.0625f);
  const float attenuate = (1.0f - (regen / 0.125f)) * 1.333f;
  const float lowpass = powf(1.00001f - (1.0f - B), 2.0f);
  const double drift = pow(C, 3) * 0.001;
  const float size = (D * 1.77f) + 0.1f;

  const int delayI = (int)(3407.0f * size), delayJ = (int)(1823.0f * size);
  const int delayK = (int)(859.0f * size), delayL = (int)(331.0f * size);
  const int delayA = (int)(4801.0f * size), delayB = (int)(2909.0f * size);
  const int delayC = (int)(1153.0f * size), delayD = (int)(461.0f * size);
  const int delayE = (int)(7607.0f * size), delayF = (int)(4217.0f * size);
  const int delayG = (int)(2269.0f * size), delayH = (int)(1597.0f * size);
  const int delayM = 256;

  for (int s = 0; s < sampleFrames; s++)
  {
    float inputSampleL = in1[s];
    float inputSampleR = in2[s];
    if (fabsf(inputSampleL) < 1.18e-23f) inputSampleL = fpdL * 1.18e-17f;
    if (fabsf(inputSampleR) < 1.18e-23f) inputSampleR = fpdR * 1.18e-17f;

    vibM += (oldfpd * drift);
    if (vibM > (3.141592653589793238 * 2.0)) {
      vibM = 0.0;
      oldfpd = 0.4294967295 + (fpdL * 0.0000000000618);
    }

    // predelay with vibrato
    aML[countM] = inputSampleL * attenuate;
    aMR[countM] = inputSampleR * attenuate;
    GAL_ADVANCE(countM, delayM);

    const float offsetML = (sinf((float)vibM) + 1.0f) * 127.0f;
    const float offsetMR = (sinf((float)vibM + (3.14159265f / 2.0f)) + 1.0f) * 127.0f;
    const int workingML = countM + (int)offsetML;
    const int workingMR = countM + (int)offsetMR;
    const float fracML = offsetML - floorf(offsetML);
    const float fracMR = offsetMR - floorf(offsetMR);
    float interpolML = aML[workingML - ((workingML > delayM) ? delayM + 1 : 0)] * (1.0f - fracML);
    interpolML += aML[workingML + 1 - ((workingML + 1 > delayM) ? delayM + 1 : 0)] * fracML;
    float interpolMR = aMR[workingMR - ((workingMR > delayM) ? delayM + 1 : 0)] * (1.0f - fracMR);
    interpolMR += aMR[workingMR + 1 - ((workingMR + 1 > delayM) ? delayM + 1 : 0)] * fracMR;
    inputSampleL = interpolML;
    inputSampleR = interpolMR;

    // initial filter
    iirAL = (iirAL * (1.0f - lowpass)) + (inputSampleL * lowpass); inputSampleL = iirAL;
    iirAR = (iirAR * (1.0f - lowpass)) + (inputSampleR * lowpass); inputSampleR = iirAR;

    // first block (cross-fed from the other channel's feedback)
    aIL[countI] = inputSampleL + (feedbackAR * regen);
    aJL[countJ] = inputSampleL + (feedbackBR * regen);
    aKL[countK] = inputSampleL + (feedbackCR * regen);
    aLL[countL] = inputSampleL + (feedbackDR * regen);
    aIR[countI] = inputSampleR + (feedbackAL * regen);
    aJR[countJ] = inputSampleR + (feedbackBL * regen);
    aKR[countK] = inputSampleR + (feedbackCL * regen);
    aLR[countL] = inputSampleR + (feedbackDL * regen);
    GAL_ADVANCE(countI, delayI); GAL_ADVANCE(countJ, delayJ);
    GAL_ADVANCE(countK, delayK); GAL_ADVANCE(countL, delayL);

    const float outIL = GAL_TAP(aIL, countI, delayI), outJL = GAL_TAP(aJL, countJ, delayJ);
    const float outKL = GAL_TAP(aKL, countK, delayK), outLL = GAL_TAP(aLL, countL, delayL);
    const float outIR = GAL_TAP(aIR, countI, delayI), outJR = GAL_TAP(aJR, countJ, delayJ);
    const float outKR = GAL_TAP(aKR, countK, delayK), outLR = GAL_TAP(aLR, countL, delayL);

    // second block
    aAL[countA] = (outIL - (outJL + outKL + outLL));
    aBL[countB] = (outJL - (outIL + outKL + outLL));
    aCL[countC] = (outKL - (outIL + outJL + outLL));
    aDL[countD] = (outLL - (outIL + outJL + outKL));
    aAR[countA] = (outIR - (outJR + outKR + outLR));
    aBR[countB] = (outJR - (outIR + outKR + outLR));
    aCR[countC] = (outKR - (outIR + outJR + outLR));
    aDR[countD] = (outLR - (outIR + outJR + outKR));
    GAL_ADVANCE(countA, delayA); GAL_ADVANCE(countB, delayB);
    GAL_ADVANCE(countC, delayC); GAL_ADVANCE(countD, delayD);

    const float outAL = GAL_TAP(aAL, countA, delayA), outBL = GAL_TAP(aBL, countB, delayB);
    const float outCL = GAL_TAP(aCL, countC, delayC), outDL = GAL_TAP(aDL, countD, delayD);
    const float outAR = GAL_TAP(aAR, countA, delayA), outBR = GAL_TAP(aBR, countB, delayB);
    const float outCR = GAL_TAP(aCR, countC, delayC), outDR = GAL_TAP(aDR, countD, delayD);

    // third block
    aEL[countE] = (outAL - (outBL + outCL + outDL));
    aFL[countF] = (outBL - (outAL + outCL + outDL));
    aGL[countG] = (outCL - (outAL + outBL + outDL));
    aHL[countH] = (outDL - (outAL + outBL + outCL));
    aER[countE] = (outAR - (outBR + outCR + outDR));
    aFR[countF] = (outBR - (outAR + outCR + outDR));
    aGR[countG] = (outCR - (outAR + outBR + outDR));
    aHR[countH] = (outDR - (outAR + outBR + outCR));
    GAL_ADVANCE(countE, delayE); GAL_ADVANCE(countF, delayF);
    GAL_ADVANCE(countG, delayG); GAL_ADVANCE(countH, delayH);

    const float outEL = GAL_TAP(aEL, countE, delayE), outFL = GAL_TAP(aFL, countF, delayF);
    const float outGL = GAL_TAP(aGL, countG, delayG), outHL = GAL_TAP(aHL, countH, delayH);
    const float outER = GAL_TAP(aER, countE, delayE), outFR = GAL_TAP(aFR, countF, delayF);
    const float outGR = GAL_TAP(aGR, countG, delayG), outHR = GAL_TAP(aHR, countH, delayH);

    // the feedback into the first block
    feedbackAL = (outEL - (outFL + outGL + outHL));
    feedbackBL = (outFL - (outEL + outGL + outHL));
    feedbackCL = (outGL - (outEL + outFL + outHL));
    feedbackDL = (outHL - (outEL + outFL + outGL));
    feedbackAR = (outER - (outFR + outGR + outHR));
    feedbackBR = (outFR - (outER + outGR + outHR));
    feedbackCR = (outGR - (outER + outFR + outHR));
    feedbackDR = (outHR - (outER + outFR + outGR));

    inputSampleL = (outEL + outFL + outGL + outHL) / 8.0f;
    inputSampleR = (outER + outFR + outGR + outHR) / 8.0f;

    // end filter
    iirBL = (iirBL * (1.0f - lowpass)) + (inputSampleL * lowpass); inputSampleL = iirBL;
    iirBR = (iirBR * (1.0f - lowpass)) + (inputSampleR * lowpass); inputSampleR = iirBR;

    // the noise source (the original advances it in its dither)
    fpdL ^= fpdL << 13; fpdL ^= fpdL >> 17; fpdL ^= fpdL << 5;
    fpdR ^= fpdR << 13; fpdR ^= fpdR >> 17; fpdR ^= fpdR << 5;

    out1[s] = inputSampleL;
    out2[s] = inputSampleR;
  }
}

#endif // GALACTIC_REVERBS
