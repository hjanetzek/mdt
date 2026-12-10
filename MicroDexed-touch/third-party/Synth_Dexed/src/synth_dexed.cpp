/*
   synth_dexed

   synth_dexed is a port of the Dexed sound engine (https://github.com/asb2m10/dexed)
   as library for the Teensy-3.5/3.6/4.x with an audio shield.
   Dexed ist heavily based on https://github.com/google/music-synthesizer-for-android

   (c)2018-2021 H. Wirtz <wirtz@parasitstudio.de>

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software Foundation,
   Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA

*/

#include "synth_dexed.h"

#if defined(AUDIO_SILENCE_SKIP)
// silence skipping (the ports' AudioStream.cpp, the Teensy's audio_silence.cpp):
// a silent block without rendering one, and the updates since the last
// non-silent output of an object
void audio_transmit_silence(AudioStream &stream, unsigned char index);
uint16_t audio_silent_updates(const AudioStream &stream);
#endif

#if defined(TEENSYDUINO) || defined(TEENSY_AUDIO_CIRCLE)
#include <string.h>

// MDT: the voice parts' scratch (synth_dexed.h)
static const uint16_t SCRATCH_GUARD = 64 / sizeof(float);   // a cache line
static const uint16_t SCRATCH_STRIDE = AUDIO_BLOCK_SAMPLES + SCRATCH_GUARD;
static const uint32_t SCRATCH_GUARD_BITS = 0x7fa5a5a5;  // a NaN no float arithmetic writes
static_assert(AUDIO_BLOCK_SAMPLES % SCRATCH_GUARD == 0, "the scratch's channels on cache lines");
static_assert(AUDIO_BLOCK_SAMPLES <= DEXED_PARTS_MAX_SAMPLES, "Dexed::beginParts() takes the block");

FLASHMEM AudioSynthDexed::AudioSynthDexed(uint8_t max_notes, uint16_t sample_rate)
  : AudioStream(0, NULL), Dexed(max_notes, sample_rate)
{
  // one allocation (the heap: RAM2 on the Teensy), 64-byte aligned: a guard,
  // then per voice its floats and a guard; without it the parts stay off
  const size_t floats = SCRATCH_GUARD + (size_t)max_notes * SCRATCH_STRIDE;
  void* mem = malloc(floats * sizeof(float) + 63 + max_notes * sizeof(float*));
  if (!mem || max_notes == 0)
  {
    free(mem);
    return;
  }
  scratch_ = (float**)mem;
  scratch_mem_ = (float*)mem;
  float* data = (float*)(((uintptr_t)(scratch_ + max_notes) + 63) & ~(uintptr_t)63);
  memset(data, 0, floats * sizeof(float));
  for (uint8_t v = 0; v < max_notes; v++)
    scratch_[v] = data + SCRATCH_GUARD + v * SCRATCH_STRIDE;
  for (uint16_t i = 0; i <= max_notes; i++)
    for (uint16_t g = 0; g < SCRATCH_GUARD; g++)
      memcpy(data + i * SCRATCH_STRIDE + g, &SCRATCH_GUARD_BITS, sizeof(float));
}

AudioSynthDexed::~AudioSynthDexed()
{
  free(scratch_mem_);
}

// the guards untouched? (else they are written again)
static bool scratch_guards_ok(float* const* scratch, uint8_t voices)
{
  bool ok = true;
  for (uint16_t i = 0; i <= voices; i++)
  {
    float* guard = scratch[0] - SCRATCH_GUARD + i * SCRATCH_STRIDE;
    for (uint16_t g = 0; g < SCRATCH_GUARD; g++)
    {
      uint32_t bits;
      memcpy(&bits, guard + g, sizeof bits);
      if (bits != SCRATCH_GUARD_BITS)
      {
        memcpy(guard + g, &SCRATCH_GUARD_BITS, sizeof bits);
        ok = false;
      }
    }
  }
  return ok;
}

void AudioSynthDexed::update(void)
{
  const uint8_t k = begin_parts();
  const bool reversed = parts_reversed();
  for (uint8_t i = 0; i < k; i++)
    update_part(reversed ? k - 1 - i : i);
  join_parts();
}

uint8_t AudioSynthDexed::begin_parts(void)
{
  if (in_update == true)
  {
    xrun++;
    reentered_ = true;  // its join_parts() does nothing
    return 0;
  }
  else
    in_update = true;
  state_ = BLOCK_NONE;
  parts_ = 0;

  // silent for half a second without a live voice: no block (the Teensy
  // Audio convention for silence; the effects after it have decayed by then)
  const uint16_t silent_hold = AUDIO_SAMPLE_RATE_EXACT / AUDIO_BLOCK_SAMPLES / 2;
  live_ = hasLiveVoice();
  if (!live_ && silent_blocks >= silent_hold)
  {
    skipSamples(AUDIO_BLOCK_SAMPLES);
    return 0;
  }

  render_start_ = micros();
  block_ = allocate();
  if (!block_)
    return 0;

  if (live_ && scratch_ && split_mode_ != SPLIT_OFF)
  {
    const uint8_t k = beginParts(AUDIO_BLOCK_SAMPLES);
    if (k > 0)
    {
      parts_ = k;
      state_ = BLOCK_PARTS;
      return k;
    }
  }
  getSamples(block_->data, AUDIO_BLOCK_SAMPLES);
  state_ = BLOCK_RENDERED;
  return 0;
}

void AudioSynthDexed::update_part(uint8_t p)
{
  computePart(p, scratch_[p], AUDIO_BLOCK_SAMPLES);
}

void AudioSynthDexed::join_parts(void)
{
  if (reentered_)
  {
    reentered_ = false;
    return;
  }
  if (state_ == BLOCK_PARTS)
  {
    if (!scratch_guards_ok(scratch_, max_notes))
      guard_hits_++;  // a part wrote outside its scratch (test aid: "dexed I")
    float tmp[AUDIO_BLOCK_SAMPLES];
    mixParts(tmp, scratch_, parts_, AUDIO_BLOCK_SAMPLES);
    arm_float_to_q15(tmp, (q15_t*)block_->data, AUDIO_BLOCK_SAMPLES);  // as getSamples(int16_t*)
    state_ = BLOCK_RENDERED;
  }
  if (state_ != BLOCK_RENDERED)
  {
    in_update = false;
    return;
  }
  state_ = BLOCK_NONE;
  audio_block_t* block = block_;
  block_ = NULL;

  const uint16_t silent_hold = AUDIO_SAMPLE_RATE_EXACT / AUDIO_BLOCK_SAMPLES / 2;
  bool silent = !live_;
  for (uint16_t i = 0; silent && i < AUDIO_BLOCK_SAMPLES; i++)
    silent = block->data[i] == 0;
  if (!silent)
    silent_blocks = 0;
  else if (silent_blocks < silent_hold)
    silent_blocks++;

  const uint32_t render_time = micros() - render_start_;
  if (render_time > audio_block_time_us) // everything greater audio_block_time_us (2.9ms for buffer size of 128) is a buffer underrun!
    xrun++;

  if (render_time > render_time_max)
    render_time_max = render_time;

  transmit(block, 0);
  release(block);

  in_update = false;
}

FLASHMEM void AudioSynthDexed::set_split(split_mode mode)
{
  AudioNoInterrupts();
  split_mode_ = mode;
  AudioInterrupts();
}
#endif
