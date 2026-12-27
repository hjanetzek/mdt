// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71

/*
  solina_dsp.h -- filter and helper building blocks

  The one-pole filters and the waveshaper are taken from string-machine
  (sources/dsp/OnePoleFilter.h, sources/dsp/AsymWaveshaper.dsp) and converted
  to single precision, because the RP2350 only has a single-precision FPU.
*/

#ifndef SOLINA_DSP_H
#define SOLINA_DSP_H

#include "solina_defs.h"
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* amyx: a filter state this small is set to zero: the states of a filter
 * whose input has stopped (a keyboard group no key plays, a tail) would
 * otherwise decay into the denormal range, which costs many times the CPU on
 * targets without flush-to-zero. Called once per block by the owners
 * (flush()); -400 dB, inaudible. */
static inline void solinaFlush(float& x)
{
    if (x > -1.0e-20f && x < 1.0e-20f)
        x = 0.0f;
}

/* ------------------------------------------------------------------------ */
/* One-pole low-pass (string-machine: OnePoleLPF)                           */
/* ------------------------------------------------------------------------ */
class SolinaLPF1
{
public:
    void init(float sampleRate) { st_ = 1.0f / sampleRate; clear(); }
    void clear() { y1_ = 0.0f; }

    void setCutoff(float hz)
    {
        pole_ = expf(-2.0f * (float) M_PI * hz * st_);
    }

    inline float process(float x)
    {
        y1_ = x * (1.0f - pole_) + y1_ * pole_;
        return y1_;
    }

    void flush() { solinaFlush(y1_); }   /* amyx: */

private:
    float st_ = 0.0f, pole_ = 0.0f, y1_ = 0.0f;
};

/* ------------------------------------------------------------------------ */
/* One-pole high-pass (string-machine: OnePoleHPF)                          */
/* ------------------------------------------------------------------------ */
class SolinaHPF1
{
public:
    void init(float sampleRate) { st_ = 1.0f / sampleRate; clear(); }
    void clear() { x1_ = 0.0f; y1_ = 0.0f; }

    void setCutoff(float hz)
    {
        pole_ = expf(-2.0f * (float) M_PI * hz * st_);
        g_    = 0.5f * (1.0f + pole_);
    }

    inline float process(float x)
    {
        const float y = g_ * (x - x1_) + pole_ * y1_;
        x1_ = x;
        y1_ = y;
        return y;
    }

    void flush() { solinaFlush(x1_); solinaFlush(y1_); }   /* amyx: */

private:
    float st_ = 0.0f, pole_ = 0.0f, g_ = 0.0f, x1_ = 0.0f, y1_ = 0.0f;
};

/* ------------------------------------------------------------------------ */
/* Biquad (RBJ cookbook): low-pass with Q, and high shelf                   */
/* ------------------------------------------------------------------------ */
class SolinaBiquad
{
public:
    void init(float sampleRate) { sr_ = sampleRate; clear(); }
    void clear() { z1_ = z2_ = 0.0f; }

    void setLowpass(float hz, float q)
    {
        const float w = 2.0f * (float) M_PI * hz / sr_;
        const float cw = cosf(w), sw = sinf(w);
        const float alpha = sw / (2.0f * q);
        const float a0 = 1.0f + alpha;
        b0_ = ((1.0f - cw) * 0.5f) / a0;
        b1_ = (1.0f - cw) / a0;
        b2_ = b0_;
        a1_ = (-2.0f * cw) / a0;
        a2_ = (1.0f - alpha) / a0;
    }

    void setHighShelf(float hz, float gainDb, float q)
    {
        const float A  = powf(10.0f, gainDb / 40.0f);
        const float w  = 2.0f * (float) M_PI * hz / sr_;
        const float cw = cosf(w), sw = sinf(w);
        const float alpha = sw / (2.0f * q);
        const float tsa = 2.0f * sqrtf(A) * alpha;
        const float a0 = (A + 1.0f) - (A - 1.0f) * cw + tsa;
        b0_ = (A * ((A + 1.0f) + (A - 1.0f) * cw + tsa)) / a0;
        b1_ = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cw)) / a0;
        b2_ = (A * ((A + 1.0f) + (A - 1.0f) * cw - tsa)) / a0;
        a1_ = (2.0f * ((A - 1.0f) - (A + 1.0f) * cw)) / a0;
        a2_ = ((A + 1.0f) - (A - 1.0f) * cw - tsa) / a0;
    }

    /* Transposed Direct Form II */
    inline float process(float x)
    {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

    void flush() { solinaFlush(z1_); solinaFlush(z2_); }   /* amyx: */

private:
    float sr_ = 44100.0f;
    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f, a1_ = 0.0f, a2_ = 0.0f;
    float z1_ = 0.0f, z2_ = 0.0f;
};

/* ------------------------------------------------------------------------ */
/* Asymmetric soft clipper (string-machine: AsymWaveshaper.dsp)              */
/*                                                                           */
/*     kubic(k,x) = x - (k*x)^3/3                                            */
/*     nl(k,x)    = x > 0 ? x : kubic(k, max(x, lm(k)))                      */
/*     lm(k)      = -sqrt(k^3)/k^3   (local minimum)                         */
/*     y          = nl(k, x - 2/3) + 2/3                                     */
/*                                                                           */
/* Models the one-sided limiting of the gate circuit; it produces the even   */
/* harmonics that give the sound its "strings" roughness.                    */
/* ------------------------------------------------------------------------ */
class SolinaShaper
{
public:
    void setAmount(float k)
    {
        if (k < 0.1f) k = 0.1f;
        if (k > 1.0f) k = 1.0f;
        k_  = k;
        lm_ = -sqrtf(k * k * k) / (k * k * k);

        /*
         * The curve does not pass through the origin: at input 0 it returns a
         * DC offset (0.099 at amount 1.0). Summed over five keyboard groups
         * and two string registers, that produces a step at power-up which
         * the DC blocker behind it only removes over some milliseconds --
         * audible as a plop.
         *
         * string-machine hangs a fi.dcblockerat(35.) directly behind the
         * waveshaper in AsymWaveshaper.dsp. Subtracting the zero point gives
         * the same result without a filter: no settling time, no phase shift
         * in the bass, no CPU cost.
         */
        offset_ = shape(0.0f);
    }

    inline float process(float x) const { return shape(x) - offset_; }

private:
    inline float shape(float x) const
    {
        const float z = 2.0f / 3.0f;
        float v = x - z;
        if (v <= 0.0f)
        {
            if (v < lm_) v = lm_;
            const float kx = k_ * v;
            v = v - kx * kx * kx * (1.0f / 3.0f);
        }
        return v + z;
    }

    float k_ = 1.0f;
    float lm_ = -1.0f;
    float offset_ = 0.0f;
};

/* ------------------------------------------------------------------------ */
/* DC blocker                                                                */
/* ------------------------------------------------------------------------ */
class SolinaDCBlock
{
public:
    void init(float sampleRate, float hz = 20.0f)
    {
        r_ = 1.0f - (2.0f * (float) M_PI * hz / sampleRate);
        clear();
    }
    void clear() { x1_ = y1_ = 0.0f; }

    inline float process(float x)
    {
        const float y = x - x1_ + r_ * y1_;
        x1_ = x;
        y1_ = y;
        return y;
    }

    void flush() { solinaFlush(x1_); solinaFlush(y1_); }   /* amyx: */

private:
    float r_ = 0.999f, x1_ = 0.0f, y1_ = 0.0f;
};

/* ------------------------------------------------------------------------ */
/* Sine table for the control oscillators                                    */
/*                                                                           */
/* The ensemble needs six sine values per sample (two rows times three       */
/* phases). On the RP2350 that would be roughly 265000 sinf calls a second,  */
/* and the Cortex-M33 computes those in software. string-machine solves it   */
/* the same way in LFO3PhaseDual.dsp, through a small interpolated table     */
/* (smallTableSin, 128 entries).                                             */
/* ------------------------------------------------------------------------ */
#define SOLINA_SINTAB_BITS 8
#define SOLINA_SINTAB_SIZE (1 << SOLINA_SINTAB_BITS)
static_assert(SOLINA_SINTAB_BITS == 8, "amyx: the constant table has 256 + 1 entries");

class SolinaSineTable
{
public:
    /* amyx: the table is a constant (no writable statics: one image runs
     * several instances); init() is kept for the callers and does nothing */
    static void init() {}

    /* Phase 0..1 -> sine, linearly interpolated */
    static inline float lookup(float phase)
    {
        const float x  = phase * (float) SOLINA_SINTAB_SIZE;
        const int   i  = (int) x;
        const float mu = x - (float) i;
        const int   j  = i & (SOLINA_SINTAB_SIZE - 1);
        return tab_[j] + (tab_[j + 1] - tab_[j]) * mu;
    }

private:
    /* one entry more, so the interpolation needs no special case.
     * amyx: sinf(2.0f * (float) M_PI * (float) i / (float) SOLINA_SINTAB_SIZE)
     * for i = 0..SOLINA_SINTAB_SIZE, as the original's init() computed it */
    static constexpr float tab_[SOLINA_SINTAB_SIZE + 1] = {
    0.0f, 0.024541229f, 0.0490676761f, 0.0735645667f, 0.0980171412f, 0.122410677f, 0.146730468f, 0.170961902f,
    0.195090324f, 0.219101235f, 0.242980197f, 0.266712785f, 0.290284693f, 0.313681751f, 0.336889863f, 0.359895051f,
    0.382683456f, 0.40524134f, 0.427555084f, 0.449611336f, 0.471396744f, 0.492898226f, 0.514102757f, 0.534997582f,
    0.555570245f, 0.575808227f, 0.59569931f, 0.615231633f, 0.634393334f, 0.653172851f, 0.671558976f, 0.689540565f,
    0.707106769f, 0.724247098f, 0.74095118f, 0.757208884f, 0.773010433f, 0.78834641f, 0.803207517f, 0.817584813f,
    0.831469655f, 0.84485358f, 0.85772866f, 0.870086968f, 0.881921291f, 0.893224299f, 0.903989315f, 0.914209783f,
    0.923879504f, 0.932992816f, 0.941544056f, 0.949528217f, 0.956940353f, 0.963776052f, 0.970031261f, 0.975702107f,
    0.98078531f, 0.985277653f, 0.989176512f, 0.992479563f, 0.99518472f, 0.997290432f, 0.99879545f, 0.999698818f,
    1.0f, 0.999698818f, 0.99879545f, 0.997290432f, 0.99518472f, 0.992479503f, 0.989176512f, 0.985277653f,
    0.980785251f, 0.975702107f, 0.970031261f, 0.963776052f, 0.956940293f, 0.949528158f, 0.941544056f, 0.932992816f,
    0.923879504f, 0.914209723f, 0.903989315f, 0.893224299f, 0.881921232f, 0.870087028f, 0.857728601f, 0.84485352f,
    0.831469536f, 0.817584813f, 0.803207517f, 0.78834635f, 0.773010492f, 0.757208824f, 0.740951061f, 0.724246979f,
    0.707106769f, 0.689540505f, 0.671558857f, 0.653172851f, 0.634393275f, 0.615231514f, 0.595699131f, 0.575808167f,
    0.555570185f, 0.534997463f, 0.514102757f, 0.492898136f, 0.471396625f, 0.449611366f, 0.427555054f, 0.405241221f,
    0.382683277f, 0.359895051f, 0.336889803f, 0.313681602f, 0.290284723f, 0.266712725f, 0.242980078f, 0.219101071f,
    0.195090309f, 0.170961812f, 0.146730334f, 0.1224107f, 0.0980170965f, 0.0735644475f, 0.0490674861f, 0.0245412104f,
    -8.74227766e-08f, -0.0245413855f, -0.0490676612f, -0.0735646188f, -0.0980172679f, -0.122410871f, -0.146730497f, -0.170961991f,
    -0.195090488f, -0.219101235f, -0.242980242f, -0.266712904f, -0.290284872f, -0.313681781f, -0.336889952f, -0.3598952f,
    -0.382683426f, -0.4052414f, -0.427555233f, -0.449611515f, -0.471396774f, -0.492898285f, -0.514102876f, -0.534997642f,
    -0.555570304f, -0.575808346f, -0.59569931f, -0.615231633f, -0.634393394f, -0.65317297f, -0.671558976f, -0.689540625f,
    -0.707106888f, -0.724247098f, -0.74095118f, -0.757208765f, -0.773010433f, -0.788346469f, -0.803207576f, -0.817584932f,
    -0.831469774f, -0.844853759f, -0.857728541f, -0.870086968f, -0.881921291f, -0.893224359f, -0.903989375f, -0.914209843f,
    -0.923879683f, -0.932992756f, -0.941544056f, -0.949528217f, -0.956940353f, -0.963776112f, -0.970031321f, -0.975702226f,
    -0.980785251f, -0.985277653f, -0.989176512f, -0.992479563f, -0.99518472f, -0.997290492f, -0.99879545f, -0.999698818f,
    -1.0f, -0.999698818f, -0.99879545f, -0.997290432f, -0.99518472f, -0.992479503f, -0.989176512f, -0.985277653f,
    -0.980785251f, -0.975702107f, -0.970031202f, -0.963775992f, -0.956940234f, -0.949528217f, -0.941544056f, -0.932992756f,
    -0.923879445f, -0.914209664f, -0.903989136f, -0.89322412f, -0.881921291f, -0.870086968f, -0.857728541f, -0.844853461f,
    -0.831469476f, -0.817584634f, -0.803207576f, -0.78834641f, -0.773010433f, -0.757208765f, -0.740951002f, -0.724246919f,
    -0.707106531f, -0.689540625f, -0.671558976f, -0.653172791f, -0.634393156f, -0.615231454f, -0.595699072f, -0.575807929f,
    -0.555570304f, -0.534997642f, -0.514102697f, -0.492898077f, -0.471396536f, -0.449611068f, -0.427554786f, -0.40524137f,
    -0.382683426f, -0.359894961f, -0.336889714f, -0.313681543f, -0.290284395f, -0.266712397f, -0.242980227f, -0.21910122f,
    -0.195090234f, -0.170961723f, -0.146730244f, -0.122410372f, -0.0980167687f, -0.0735645965f, -0.0490676388f, -0.0245411228f,
    1.74845553e-07f
    };
};

/* ------------------------------------------------------------------------ */
/* Soft limiting of the output stage                                         */
/*                                                                           */
/* The Output Amplifier of the original limits softly against its +/-15 V    */
/* rails. Below the threshold the curve is exactly linear, above it the      */
/* curve approaches 1.0 asymptotically -- so the output can never exceed     */
/* 0 dBFS while normal playing is left completely untouched.                 */
/* ------------------------------------------------------------------------ */
static inline float solinaSoftClip(float x, float threshold)
{
    const float a = (x < 0.0f) ? -x : x;
    if (a <= threshold)
        return x;

    const float over = (a - threshold) / (1.0f - threshold);
    const float y = threshold + (1.0f - threshold) * tanhf(over);
    return (x < 0.0f) ? -y : y;
}

/* ------------------------------------------------------------------------ */
/* Band-limited sawtooth (polyBLEP)                                          */
/*                                                                           */
/* Phase and step size come from the divider chain, so they are exact powers */
/* of two relative to each other -- just as in the original, where every     */
/* note is divided down from one master oscillator.                          */
/* ------------------------------------------------------------------------ */
static inline float solinaPolyBlep(float t, float dt)
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static inline float solinaBlSaw(float phase, float dt)
{
    return (2.0f * phase - 1.0f) - solinaPolyBlep(phase, dt);
}

#endif /* SOLINA_DSP_H */
