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

#pragma once
#include "dexed.h"
#if defined(TEENSYDUINO) || defined(TEENSY_AUDIO_CIRCLE)
#include <AudioStream.h>
#endif
#include <stdint.h>

#define SYNTH_DEXED_VERSION "1.0.1"
//#define DEBUG 1
// MicroDexed-touch: its sample_rate.h sets the rate (and checks this
// default), -DMDT_SAMPLE_RATE=N for the whole build
#ifndef SAMPLE_RATE
#ifdef MDT_SAMPLE_RATE
#define SAMPLE_RATE MDT_SAMPLE_RATE
#else
#define SAMPLE_RATE 44100
#endif
#endif

#define TRANSPOSE_FIX 24
#define VOICE_SILENCE_LEVEL 1100

#define PB_RANGE_DEFAULT 1
#define PB_STEP_DEFAULT 0
#define MW_RANGE_DEFAULT 50
#define MW_ASSIGN_DEFAULT 0 // Bitmapped: 0: Pitch, 1: Amp, 2: Bias
#define MW_MODE_DEFAULT 0
#define FC_RANGE_DEFAULT 50
#define FC_ASSIGN_DEFAULT 0 // Bitmapped: 0: Pitch, 1: Amp, 2: Bias
#define FC_MODE_DEFAULT 0
#define BC_RANGE_DEFAULT 50
#define BC_ASSIGN_DEFAULT 0 // Bitmapped: 0: Pitch, 1: Amp, 2: Bias
#define BC_MODE_DEFAULT 0
#define AT_RANGE_DEFAULT 50
#define AT_ASSIGN_DEFAULT 0 // Bitmapped: 0: Pitch, 1: Amp, 2: Bias
#define AT_MODE_DEFAULT 0
#define PORTAMENTO_MODE_DEFAULT 0 // 0: Retain, 1: Follow
#define PORTAMENTO_GLISSANDO_DEFAULT 0
#define PORTAMENTO_TIME_DEFAULT 0


#if defined(TEENSYDUINO) || defined(TEENSY_AUDIO_CIRCLE)
class AudioSynthDexed : public AudioStream, public Dexed
{
  public:

    AudioSynthDexed(uint8_t max_notes, uint16_t sample_rate);
    ~AudioSynthDexed();

    // MDT: update() in three steps (voice parts, Dexed::beginParts()):
    // begin_parts() returns k, then update_part(p) for each p < k (on the
    // Teensy here, serially; the ports' scheduler may run them on several
    // threads, in any order, at once: plain methods here, overriding the
    // port's AudioStream virtuals of the same signatures), then join_parts()
    // (the mix, the effects, the transmit). k = 0: nothing to split (no
    // live voice, split off), begin_parts() rendered the block whole.
    uint8_t begin_parts(void);
    void update_part(uint8_t p);
    void join_parts(void);
    bool parts_reversed(void) { return split_mode_ == SPLIT_REVERSE; }  // the parts k-1..0 (test aid)
    // the voice parts (test aid "dexed split"): ON, OFF (getSamples(), as
    // before), REVERSE (the parts in the order k-1..0: the same output)
    enum split_mode : uint8_t { SPLIT_ON,
                                SPLIT_OFF,
                                SPLIT_REVERSE };
    void set_split(split_mode mode);
    split_mode split(void) const { return split_mode_; }
    uint8_t parts(void) const { return parts_; }       // the last block's k
    uint32_t guard_hits(void) const { return guard_hits_; }  // scratch overruns seen

  protected:
    const uint16_t audio_block_time_us = 1000000 / (SAMPLE_RATE / AUDIO_BLOCK_SAMPLES);
    volatile bool in_update = false;
    uint16_t silent_blocks = 0;  // output blocks in a row that were silent without a live voice
    void update(void);

  private:
    // the block between begin_parts() and join_parts()
    enum block_state : uint8_t { BLOCK_NONE,      // nothing to transmit (silent, no block)
                                 BLOCK_RENDERED,  // block holds the rendered samples
                                 BLOCK_PARTS };   // the parts render into the scratch
    block_state state_ = BLOCK_NONE;
    bool reentered_ = false;        // an update() inside an update() (counted as xrun)
    bool live_ = false;             // a voice was live at begin_parts()
    audio_block_t* block_ = NULL;
    uint32_t render_start_ = 0;     // micros() at begin_parts()
    uint8_t parts_ = 0;
    volatile split_mode split_mode_ = SPLIT_ON;
    uint32_t guard_hits_ = 0;
    // the voice parts' scratch: max_notes channels of AUDIO_BLOCK_SAMPLES
    // floats between guards of a cache line each (two parts never write one
    // line), checked in every join_parts()
    float* scratch_mem_ = NULL;
    float** scratch_ = NULL;        // scratch_[v]: voice v's floats
};
#endif
