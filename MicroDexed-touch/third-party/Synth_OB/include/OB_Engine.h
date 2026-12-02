// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71

// OB_Engine.h - voice allocation and parameter mapping for PicoFaceOB.
//
// This is the PicoFace replacement for OB-Xf's Motherboard.h and
// SynthEngine.h (776 + 579 lines). Those two carry the desktop plugin's
// world: 32 voices, unison, MPE, panning, the modulation matrix, patch banks,
// tempo sync and the whole parameter automation layer. None of that fits on
// three encoders and 13875 cycles per sample, so this file keeps only what the
// instrument needs - allocate a voice, set a parameter, render a block - and
// takes the parameter ranges from upstream so the sound stays OB-Xf's.
//
// Part of PicoFaceOB, GPL-3.0-or-later (see instruments/PicoFaceOB/LICENSE).
//
// MDT (MicroDexed-touch, third-party/Synth_OB/README.md):
//   - MAX_VOICES voices compiled in (32), setPolyphony() plays 1..MAX_VOICES
//     of them; unison (OB_UNISON voices per key, upstream's rule: each key
//     takes min(unison, polyphony) voices); the parameters ob_params.h
//     appends
//   - each voice seeded from its index (Voice::seedRandom())
//   - renderBlock() in three steps for rendering the voices on several
//     cores: processBegin() (the LFO, the smoothers into block buffers, the
//     voices' sounding states), processPart(v) (voice v alone), processMix()
//     (the sum in voice order, the volume): the same output
//   - applyPreset() takes the values (the preset table is the plugin's)

#ifndef OB_ENGINE_H
#define OB_ENGINE_H

#include <cstdint>

#include "obxf/Voice.h"
#include "obxf/Smoother.h"
#include "ob_params.h"

class OB_Engine
{
  public:
    void init(float sampleRate);

    // --- note events (core0, from the ring) ---------------------------------
    void noteOn(uint8_t note, uint8_t velocity);
    void noteOff(uint8_t note);
    void allNotesOff();
    void setSustain(bool on);
    void setPitchBend(float bipolar); // -1 .. +1
    void setModWheel(float v01);

    // --- parameters ---------------------------------------------------------
    // Every parameter is normalised 0..1; the mapping to native units follows
    // OB-Xf's SynthEngine.
    void setParam(uint8_t id, float v01);
    // MDT: a preset's values (0..65535 for 0..1, OB_PARAM_COUNT of them; the
    // bend range stays), was an index into the collection's table
    void applyPreset(const uint16_t* value);
    float getParam(uint8_t id) const { return (id < OB_PARAM_COUNT) ? params_[id] : 0.f; }

    // --- audio (producer context) -------------------------------------------
    // Renders one mono block; the adapter writes the same sample to both
    // channels. (The original is stereo - per-voice pan pots to L/R - but
    // this port sums to mono.)
    void renderBlock(float* out, int frames);

    // MDT: renderBlock() in three steps (the same output). processBegin()
    // runs the shared per-sample state (LFO, smoothers) for the block into
    // buffers and returns k: the voices 0..k-1 hold every sounding one (0:
    // none). processPart(v) renders voice v (any thread, any order, voices
    // concurrently: it touches only voice v and reads the buffers);
    // processMix() sums parts[0..k) in voice order and applies the volume.
    static constexpr int PART_FRAMES = 128;  // the most frames of a block
    int processBegin(int frames);
    void processPart(int v, float* out, int frames);
    void processMix(const float* const* parts, int k, float* out, int frames);

    // MDT: the voices played (1..MAX_VOICES); the voices above it are released
    // and silenced at once (upstream's resetVoiceQueueCount())
    void setPolyphony(int voices);
    int polyphony() const { return polyphony_; }

    int soundingVoices();

  private:
    void applyParam(uint8_t id, float v01);
    void updateLfo1PitchDepth();
    int allocateVoice(uint8_t note, uint32_t taken);  // MDT: not one of taken (unison)
    void updateLfoRoutes();  // MDT: the LFO destinations

    Voice voices_[MAX_VOICES];
    LFO lfo1_;

    Smoother cutoffSmoother_;
    Smoother resSmoother_;
    Smoother multimodeSmoother_;

    float params_[OB_PARAM_COUNT]{};
    float sampleRate_{32000.f};
    float volume_{0.24f};
    float pitchBend_{0.f};
    float modWheel_{0.f};
    bool sustain_{false};

    // Round robin start point for voice stealing, so a stolen voice is not
    // always the same one.
    uint8_t nextVoice_{0};

    // MDT: the voices played, the voices per key
    int polyphony_{MAX_VOICES};
    int unison_{1};

    // MDT: the block's shared per-sample values (processBegin())
    float lfoBuf_[PART_FRAMES];
    float cutoffBuf_[PART_FRAMES];
    float resBuf_[PART_FRAMES];
    float modeBuf_[PART_FRAMES];
};

#endif // OB_ENGINE_H
