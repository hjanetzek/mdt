// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71

// ob_params.h - the parameter set PicoFaceOB exposes on its three encoders
// and over MIDI CC.
//
// Every value is normalised 0..1, which is exactly what the OB-Xf parameter
// setters expect; the engine does the linsc/logsc mapping to native units.
// The table is the single source of truth for the panel, the CC map and the
// persisted settings record - the same arrangement as sm_cc_map.h.
//
// Settings version 4 reordered the enum into panel sections and added nine
// parameters for the factory preset import. All of them drive fields that the
// ported Voice code always computed anyway (env->pitch/PW, PW offset, noise
// colour, LFO->volume, Xpander modes) - exposing them costs nothing per
// sample and lets ~200 more OB-Xf factory patches translate.
//
// Part of PicoFaceOB, GPL-3.0-or-later (see instruments/PicoFaceOB/LICENSE).
//
// MDT (MicroDexed-touch, third-party/Synth_OB/README.md): twelve parameters
// appended for the OB-Xd 2 patches (port/tools/obxd_fxb.py), each driving a
// field the voice code already had or upstream's allocator: unison, unison
// detune, transpose, tune, velocity to amp / filter envelope, envelope
// legato, the LFO's pitch and PW destinations, and the four slop amounts
// apart (Slop is now the filter's alone). LFO Wave has OB-Xd's waveform sums.
#ifndef OB_PARAMS_H
#define OB_PARAMS_H

#include <stdint.h>

enum ObParam : uint8_t {
    // oscillators and mixer
    OB_OSC1_MIX = 0,
    OB_OSC2_MIX,
    OB_OSC2_DETUNE,
    OB_OSC1_SAW,
    OB_OSC1_PULSE,
    OB_OSC2_SAW,
    OB_OSC2_PULSE,
    OB_PULSE_WIDTH,
    OB_PW_OFFSET,        // osc2-only pulse width offset
    OB_OSC_SYNC,
    OB_CROSSMOD,
    OB_NOISE_MIX,
    OB_NOISE_COLOR,      // white / pink / red
    OB_RINGMOD_MIX,
    OB_OSC1_PITCH,
    OB_OSC2_PITCH,
    OB_BRIGHTNESS,
    // filter
    OB_CUTOFF,
    OB_RESONANCE,
    OB_FOUR_POLE,
    OB_FILTER_ENV_AMT,   // bipolar: 0.5 neutral, below = inverted envelope
    OB_FILTER_KEYTRACK,
    OB_MULTIMODE,
    OB_PUSH_2POLE,
    OB_BP_BLEND,         // 2 pole: multimode blends LP-BP-HP instead of LP-HP
    OB_XPANDER,          // 4 pole Xpander mode enable
    OB_XPANDER_MODE,     // 15 pole-mix responses
    // filter envelope and its modulation targets
    OB_FILT_ATTACK,
    OB_FILT_DECAY,
    OB_FILT_SUSTAIN,
    OB_FILT_RELEASE,
    OB_ENV_TO_PITCH,     // bipolar: 0.5 neutral, +-40 semitones
    OB_ENV_PITCH_BOTH,   // off = osc2 only (sync sweep territory)
    OB_ENV_TO_PW,        // bipolar: 0.5 neutral
    OB_ENV_PW_BOTH,      // off = osc2 only
    // amp envelope
    OB_AMP_ATTACK,
    OB_AMP_DECAY,
    OB_AMP_SUSTAIN,
    OB_AMP_RELEASE,
    // LFO 1 (global)
    OB_LFO_RATE,
    OB_LFO_WAVE,
    OB_LFO_TO_PITCH,
    OB_LFO_TO_PW,
    OB_LFO_TO_CUTOFF,
    OB_LFO_TO_VOL,       // tremolo depth
    // global
    OB_PORTAMENTO,
    OB_VOICE_SLOP,
    OB_VOLUME,
    OB_BEND_RANGE,       // performance switch, applyPreset() leaves it alone
    // MDT: appended
    OB_UNISON,           // voices per key, 1..8 (upstream: Unison, Unison Voices)
    OB_UNISON_DETUNE,    // upstream's per-voice oscillator scatter (was part of Slop)
    OB_TRANSPOSE,        // -24, -12, 0, +12, +24 semitones
    OB_TUNE,             // +-1 semitone
    OB_VEL_TO_AMP,       // velocity to the amp envelope's level
    OB_VEL_TO_FILTER,    // velocity to the filter envelope's level
    OB_ENV_LEGATO,       // a gated voice's retrigger: none, amp, filter, both
    OB_LFO_PITCH_DEST,   // LFO Pitch on both oscillators, osc 1, osc 2
    OB_LFO_PW_DEST,      // LFO PW on both, osc 1, osc 2
    OB_ENV_SLOP,         // envelope timing scatter (was part of Slop)
    OB_PORTA_SLOP,       // portamento scatter (was part of Slop)
    OB_LEVEL_SLOP,       // level scatter (was part of Slop)
    OB_PARAM_COUNT
};

struct ObParamDesc {
    const char* name;   // <= 10 chars, the 128 px display is not wide
    float       def;    // power-on default, 0..1
    uint8_t     cc;     // MIDI CC for send and receive, 0xFF = none
    uint8_t     steps;  // 0 = continuous, otherwise the number of discrete positions
};

// CC assignment follows the house rules from ARCHITECTURE.md section 6a:
// standard controllers where they genuinely fit (71 resonance, 72 release,
// 73 attack, 74 cutoff), the GM effect block for modulation, the rest out of
// the undefined ranges (85-90, 102-119 and 20-31 for the preset-import
// parameters). CC 7, 64 and 120/121/123 stay free.
inline const ObParamDesc obParams[OB_PARAM_COUNT] = {
    {"Osc1 Mix",  0.80f, 102, 0},
    {"Osc2 Mix",  0.00f, 103, 0},
    {"Detune",    0.10f, 104, 0},
    {"Osc1 Saw",  1.00f, 105, 2},
    {"Osc1 Puls", 0.00f, 106, 2},
    {"Osc2 Saw",  1.00f, 107, 2},
    {"Osc2 Puls", 0.00f, 108, 2},
    {"PulseWid",  0.50f,  70, 0},
    {"PW Ofs2",   0.00f,  24, 0},
    {"Sync",      0.00f, 109, 2},
    {"Crossmod",  0.00f, 110, 0},
    {"Noise",     0.00f, 111, 0},
    {"NoiseCol",  0.00f,  25, 3},
    {"RingMod",   0.00f, 112, 0},
    {"Osc1 Semi", 0.50f,  84, 0},
    {"Osc2 Semi", 0.50f, 113, 0},
    {"Bright",    1.00f,  75, 0},

    {"Cutoff",    1.00f,  74, 0},
    {"Resonance", 0.00f,  71, 0},
    // 2 pole at power-on: the OB-X voice card has only the discrete 2 pole
    // state variable filter; the 4 pole mode is the OB-Xa/OB-8 side of OB-Xf.
    {"4 Pole",    0.00f, 114, 2},
    {"Env Amt",   0.50f, 115, 0},
    {"Keytrack",  0.00f, 116, 0},
    {"Multimode", 0.00f, 117, 0},
    {"Push",      0.00f, 118, 2},
    {"BP Blend",  0.00f,  29, 2},
    {"Xpander",   0.00f,  27, 2},
    {"XpandMode", 0.00f,  28, 15},

    {"F Attack",  0.00f,  76, 0},
    {"F Decay",   0.30f,  77, 0},
    {"F Sustain", 0.00f,  78, 0},
    {"F Release", 0.20f,  79, 0},
    {"Env Pitch", 0.50f,  20, 0},
    {"EnvP Both", 1.00f,  21, 2},
    {"Env PW",    0.50f,  22, 0},
    {"EnvPW Both",1.00f,  23, 2},

    {"A Attack",  0.00f,  73, 0},
    {"A Decay",   0.30f,  80, 0},
    {"A Sustain", 1.00f,  81, 0},
    {"A Release", 0.20f,  72, 0},

    // 0.38 on the upstream logsc(0, 250, 3775) curve is ~1.5 Hz, the same
    // power-on rate the previous 0.30 gave on the old 0.01..50 Hz curve.
    {"LFO Rate",  0.38f,  92, 0},
    // MDT: 10 positions (was 5): sine, triangle, saw, square, S&H, then
    // OB-Xd's sums sine + square, sine + S&H, square + S&H, all three, off
    {"LFO Wave",  0.00f,  93, 10},
    {"LFO Pitch", 0.00f,  94, 0},
    {"LFO PW",    0.00f,  95, 0},
    {"LFO Cutof", 0.00f, 119, 0},
    {"LFO Vol",   0.00f,  26, 0},

    {"Portamnto", 0.00f,   5, 0},
    {"Slop",      0.20f,  86, 0}, // MDT: the filter cutoff's scatter alone
    {"Volume",    0.80f,  87, 0},

    // The bend assembly's Narrow/Broad switch: 2 or 12 semitones, the two
    // calibration points in the OB-X service manual (0.167 V / 1.000 V).
    // Like the hardware switch it is a performance control - applyPreset()
    // leaves it alone.
    {"BendRange", 0.00f,  85, 2},

    // MDT: appended (CCs from the undefined ones the table left free)
    {"Unison",    0.00f,  30, 8},
    {"Uni Detune",0.20f,  31, 0},
    {"Transpose", 0.50f,  88, 5},
    {"Tune",      0.50f,  89, 0},
    {"Vel Amp",   0.00f,  90, 0},
    {"Vel Filter",0.00f,   3, 0},
    {"Retrigger", 0.00f,   9, 4},
    {"LFO P Dest",0.00f,  14, 3},
    {"LFO PW Dst",0.00f,  15, 3},
    {"Env Slop",  0.20f, 0xFF, 0},
    {"PortaSlop", 0.20f, 0xFF, 0},
    {"LevelSlop", 0.20f, 0xFF, 0},
};

#endif // OB_PARAMS_H
