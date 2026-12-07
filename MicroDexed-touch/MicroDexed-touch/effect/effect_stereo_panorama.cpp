/*
   Copyright (c) 2021 H. Wirtz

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
*/

#include <Arduino.h>
#include <Audio.h>
#include "limits.h"
#include "effect/effect_stereo_panorama.h"
#include "config.h"

// Written by Holger Wirtz
// 20211124 - initial version

static const audio_block_t zeroblock = {
    0, 0, 0, {
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#if AUDIO_BLOCK_SAMPLES > 16
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 32
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 48
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 64
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 80
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 96
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 112
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
                 0,
#endif
#if AUDIO_BLOCK_SAMPLES > 128
#error AUDIO_BLOCK_SAMPLES > 128 is a problem for this class
#endif
             }};

#ifndef _MAPFLOAT
#define _MAPFLOAT
inline float mapfloat(float val, float in_min, float in_max, float out_min, float out_max)
{
  return (val - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
#endif

void AudioEffectStereoPanorama::panorama(float p)
{
  pan = constrain(p, -1.0, 1.0);
}

// scratch buffers of update(), one set for all instances (they were members:
// 2 KB of RAM1 per instance). Safe because the Teensy audio library runs all
// update() calls one after another in its software interrupt.
static float in_f[2][AUDIO_BLOCK_SAMPLES];
static float out_f[2][AUDIO_BLOCK_SAMPLES];

void AudioEffectStereoPanorama::update(void)
{
  audio_block_t *in[2];
  audio_block_t *out[2];

  in[0] = receiveReadOnly(0);
  in[1] = receiveReadOnly(1);

  // no input: silent blocks for a while (SILENCE_HOLD_BLOCKS), then none
  if (!in[0] && !in[1])
  {
    if (silent_blocks >= SILENCE_HOLD_BLOCKS)
      return;
    silent_blocks++;
  }
  else
    silent_blocks = 0;

  const float p = pan;

  // centre: the output is the input (the float round trip was exact), so the
  // blocks go on as they are (both inputs there: a missing one still becomes
  // a silent block below, see SILENCE_HOLD_BLOCKS)
  if (p == 0.0f && in[0] && in[1])
  {
    transmit(in[0], 0);
    release(in[0]);
    transmit(in[1], 1);
    release(in[1]);
    return;
  }

  if (!in[0])
    in[0] = (audio_block_t *)&zeroblock;
  if (!in[1])
    in[1] = (audio_block_t *)&zeroblock;

  out[0] = allocate();
  out[1] = allocate();

  if (out[0] && out[1])
  {
    arm_q15_to_float(in[0]->data, in_f[0], AUDIO_BLOCK_SAMPLES);
    arm_q15_to_float(in[1]->data, in_f[1], AUDIO_BLOCK_SAMPLES);

    // the gains once per block, in float (were double, per sample)
    if (p > 0.0f)
    {
      const float g = 1.0f - p;
      for (uint16_t n = 0; n < AUDIO_BLOCK_SAMPLES; n++)
      {
        out_f[1][n] = (p * in_f[0][n]) + (g * in_f[1][n]);
        out_f[0][n] = g * in_f[0][n];
      }
    }
    else
    {
      const float a = fabsf(p);
      const float g = 1.0f - a;
      for (uint16_t n = 0; n < AUDIO_BLOCK_SAMPLES; n++)
      {
        out_f[0][n] = (a * in_f[1][n]) + (g * in_f[0][n]);
        out_f[1][n] = g * in_f[1][n];
      }
    }

    arm_float_to_q15(out_f[0], out[0]->data, AUDIO_BLOCK_SAMPLES);
    arm_float_to_q15(out_f[1], out[1]->data, AUDIO_BLOCK_SAMPLES);
  }

  if (in[0] != (audio_block_t *)&zeroblock)
  {
    release(in[0]);
  }
  if (in[1] != (audio_block_t *)&zeroblock)
  {
    release(in[1]);
  }

  if (out[0] && out[1])
  {
    transmit(out[0], 0);
    transmit(out[1], 1);
  }
  if (out[0])
    release(out[0]);
  if (out[1])
    release(out[1]);
}
