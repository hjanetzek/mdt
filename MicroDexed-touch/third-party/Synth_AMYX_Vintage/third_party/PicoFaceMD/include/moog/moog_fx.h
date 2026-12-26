// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71

/*
  moog_fx.h -- the effects section

  Three effects, two slots. Each slot is empty or holds one of them, and the
  signal runs slot A then slot B, so the order is the player's choice: a
  chorus into a reverb is a different thing from a reverb into a chorus.

  Two slots and not three is what bounds the cost. Measured against the peak
  load the firmware actually reports on the device, the engine alone sits at
  21 %, and the most expensive pair -- chorus with reverb -- takes it to about
  35 %. A third simultaneous effect would have bought very little and cost the
  headroom that keeps the audio glitch-free while the display is being pushed
  out.

  There is exactly one instance of each effect, which is deliberate: it halves
  the memory a two-slot design would otherwise need, and it makes the same
  effect appearing in both slots impossible rather than merely discouraged.

  The Model D has no effects at all. Every factory preset but one leaves both
  slots empty, so the dry instrument remains what the firmware sounds like;
  "Shine On" is the exception, because a delay is part of that sound rather
  than a decoration on it.
*/

#ifndef MOOG_FX_H
#define MOOG_FX_H

#include "moog_defs.h"
#include "moog_dsp.h"

/* What a slot is set to. The order is the order of the rotary switch. */
enum MoogFxKind {
    MOOG_FX_OFF = 0,
    MOOG_FX_CHORUS,
    MOOG_FX_DELAY,
    MOOG_FX_REVERB,
    MOOG_FX_KIND_COUNT
};

/* ------------------------------------------------------------------------ */
/* Chorus                                                                    */
/* ------------------------------------------------------------------------ */
class MoogChorus
{
public:
    /* amyx: the lines in memory of the caller's (length(sr) floats per line,
     * MOOG_CHORUS_LINES lines), sized for the rate given to init() */
    static int length(float sampleRate)
    {
        return (int) (MOOG_CHORUS_MAX_MS * 0.001f * sampleRate) + 4;
    }
    void  init(float sampleRate, float* mem);
    void  reset();
    void  setRate(float v);      /* 0..1 */
    void  setDepth(float v);
    void  setMix(float v);
    void  setFeedback(float v);
    void  process(float* l, float* r, int n);

private:
    /* amyx: was float buf_[MOOG_CHORUS_LINES][kLen], kLen from SAMPLING_RATE */
    float* buf_  = nullptr;     /* line k at buf_ + k * kLen */
    int   kLen   = 0;
    int   write_ = 0;
    float phase_[MOOG_CHORUS_LINES] = {};
    float inc_   = 0.0f;
    float depth_ = 0.5f;
    float mix_   = 0.5f;
    float fb_    = 0.0f;
    float sr_    = (float) SAMPLING_RATE;
};

/* ------------------------------------------------------------------------ */
/* Delay                                                                     */
/* ------------------------------------------------------------------------ */
class MoogDelay
{
public:
    /* amyx: the line in memory of the caller's (length(sr) floats) */
    static int length(float sampleRate)
    {
        return (int) (MOOG_DELAY_MAX_MS * 0.001f * sampleRate) + 4;
    }
    void  init(float sampleRate, float* mem);
    void  reset();
    void  setTime(float v);      /* 0..1 */
    void  setFeedback(float v);
    void  setMix(float v);
    void  setTone(float v);
    void  process(float* l, float* r, int n);

private:
    /* amyx: was float buf_[kLen], kLen from SAMPLING_RATE */
    float*   buf_   = nullptr;
    int      kLen   = 0;
    int      write_ = 0;
    float    time_  = 0.0f;     /* samples, smoothed */
    float    target_= 0.0f;
    float    fb_    = 0.35f;
    float    mix_   = 0.30f;
    MoogLPF1 tone_;
    float    sr_    = (float) SAMPLING_RATE;
};

/* ------------------------------------------------------------------------ */
/* Reverb                                                                    */
/* ------------------------------------------------------------------------ */
class MoogReverb
{
public:
    /* amyx: the combs and all-passes of both channels in memory of the
     * caller's (floats(sr) floats), their lengths scaled to the rate rather
     * than cut to buffers sized for 44.1 kHz */
    static int floats(float sampleRate);
    void  init(float sampleRate, float* mem);
    void  reset();
    void  setSize(float v);      /* 0..1 */
    void  setDamping(float v);
    void  setMix(float v);
    void  setWidth(float v);
    void  process(float* l, float* r, int n);

private:
    /* Freeverb tunings, in samples at 44.1 kHz. */
    static const int kComb[MOOG_REVERB_COMBS];
    static const int kAllpass[MOOG_REVERB_ALLPASS];
    static const int kCombTotal;
    static const int kAllpassTotal;

    /* One flat block per channel rather than twenty-four separate arrays:
     * the offsets are fixed, and a single block is easier on the linker and
     * on the cache than two dozen scattered ones. */
    /* amyx: the blocks in the caller's memory (see floats()), was
     * float combBuf_[2][kCombLen], allpassBuf_[2][kAllpassLen] with
     * kCombLen = 11024 + 8 * 23, kAllpassLen = 1563 + 4 * 23 (44.1 kHz) */
    static void lengths(float sampleRate, int ch, int* comb, int* allpass);

    float* combBuf_[2]    = {};
    float* allpassBuf_[2] = {};
    int    combTotal_[2]  = {};
    int    apTotal_[2]    = {};

    int   combOff_[2][MOOG_REVERB_COMBS]      = {};
    int   combLen_[2][MOOG_REVERB_COMBS]      = {};
    int   combPos_[2][MOOG_REVERB_COMBS]      = {};
    float combLp_ [2][MOOG_REVERB_COMBS]      = {};

    int   apOff_[2][MOOG_REVERB_ALLPASS]      = {};
    int   apLen_[2][MOOG_REVERB_ALLPASS]      = {};
    int   apPos_[2][MOOG_REVERB_ALLPASS]      = {};

    float feedback_ = 0.84f;
    float damp_     = 0.35f;
    float mix_      = 0.30f;
    float width_    = 1.0f;
    float sr_       = (float) SAMPLING_RATE;
};

/* ------------------------------------------------------------------------ */
/* The section                                                               */
/* ------------------------------------------------------------------------ */
class MoogFx
{
public:
    /* amyx: the memory init() takes, in floats: the lines of all three effects
     * at this rate */
    static int memFloats(float sampleRate);
    /* amyx: mem = memFloats(sampleRate) floats (zeroed or not), NULL: no effects
     * (every slot plays dry) */
    void init(float sampleRate, float* mem);
    void reset();

    /* amyx: the delay and the reverb on or off (off: their slots play dry, as
     * in VintageSynthCollection, which removed them). Switched on, they start
     * from silence. The chorus is not affected. */
    void setDelayReverb(bool on);
    bool delayReverb() const { return delayReverb_; }

    /* Takes the parameter IDs of the effects section; anything else is
     * ignored, so the caller can pass every parameter through. Returns true
     * if the id belonged here. */
    bool setParameter(int id, float value);

    /* In place, stereo. */
    void process(float* l, float* r, int n);

    /* True when both slots are empty -- the caller can then skip the call
     * entirely. */
    bool isBypassed() const
    {
        return kind(0) == MOOG_FX_OFF && kind(1) == MOOG_FX_OFF;   /* amyx: kind() */
    }

private:
    void runSlot(int kind, float* l, float* r, int n);

    /* amyx: what slot s runs: off without the memory, and for the delay and
     * the reverb while they are switched off */
    int kind(int s) const
    {
        const int k = slot_[s];
        if (!mem_) return MOOG_FX_OFF;
        if (!delayReverb_ && (k == MOOG_FX_DELAY || k == MOOG_FX_REVERB)) return MOOG_FX_OFF;
        return k;
    }

    float* mem_ = nullptr;          /* amyx */
    bool   delayReverb_ = true;     /* amyx */

    MoogChorus chorus_;
    MoogDelay  delay_;
    MoogReverb reverb_;

    int slot_[2] = { MOOG_FX_OFF, MOOG_FX_OFF };
};

#endif /* MOOG_FX_H */
