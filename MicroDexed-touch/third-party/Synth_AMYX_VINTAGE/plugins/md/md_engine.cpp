// md_engine.cpp -- the PicoFaceMD engine (third_party/PicoFaceMD) behind md_engine.h: the Moog
// object placed in the plugin's memory with its effects' lines behind it, parameters converted
// between the panel's units and the engine's 0..1, the bend range fixed at the engine's 12
// semitones (amyx's hosts bend in semitones).
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "md_engine.h"

#include <math.h>
#include <new>
#include <string.h>

#include "moog/moog.h"

static_assert(MD_ENGINE_PARAMS == MOOG_PARAM_COUNT, "md_engine.h: the engine's parameter count");
static_assert(MD_ENGINE_BEND_RANGE == MOOG_BEND_RANGE, "md_engine.h: the bend range's index");
static_assert(MD_T_CONT == (int)MOOG_T_CONT && MD_T_BIPOLAR == (int)MOOG_T_BIPOLAR && MD_T_SWITCH == (int)MOOG_T_SWITCH &&
                  MD_T_ENUM == (int)MOOG_T_ENUM,
              "md_engine.h: the parameter kinds");
static_assert(MOOG_BLOCK >= MD_ENGINE_CHUNK, "md_engine.h: the chunk");

namespace {

const size_t kMoogBytes = (sizeof(Moog) + 15) & ~(size_t)15;

Moog *moog(void *e) { return static_cast<Moog *>(e); }
const Moog *moog(const void *e) { return static_cast<const Moog *>(e); }

// the bend range at the engine's most: the host's bend arrives in semitones
void full_bend_range(Moog *m)
{
    m->setParameter(MOOG_BEND_RANGE, moogParamFromStep((int)MOOG_BEND_MAX_SEMITONES, 13));
}

} // namespace

extern "C" {

size_t md_engine_bytes(float sample_rate)
{
    return kMoogBytes + sizeof(float) * (size_t)MoogFx::memFloats(sample_rate);
}

void *md_engine_init(void *mem, float sample_rate)
{
    float *fx = reinterpret_cast<float *>(static_cast<char *>(mem) + kMoogBytes);
    Moog *m = new (mem) Moog(sample_rate, fx);   // program 0
    full_bend_range(m);
    return m;
}

void md_engine_render(void *e, float *l, float *r, uint32_t n)
{
    moog(e)->processFloat(l, r, (int)n);
}

int md_engine_active(const void *e) { return moog(e)->activeVoices(); }
int md_engine_fx(const void *e) { return moog(e)->fxActive() ? 1 : 0; }

void md_engine_note_on(void *e, uint8_t note) { moog(e)->noteOn(note, 127); }   // a gate: no velocity
void md_engine_note_off(void *e, uint8_t note) { moog(e)->noteOff(note); }
void md_engine_all_notes_off(void *e) { moog(e)->stopVoices(); }
void md_engine_reset(void *e) { moog(e)->resetVoices(); }

void md_engine_bend(void *e, float semitones)
{
    float n = semitones / MOOG_BEND_MAX_SEMITONES;
    moog(e)->setPitchBendNormalised(n < -1.0f ? -1.0f : n > 1.0f ? 1.0f : n);
}

void md_engine_cc(void *e, uint8_t cc, uint8_t value)
{
    if (moogParamForCc(cc) == MOOG_BEND_RANGE)   // the host's bend range
        return;
    moog(e)->processMidiController(cc, value);
}

void md_engine_set(void *e, int id, float v)
{
    Moog *m = moog(e);
    if (id == MD_ENGINE_DELAY_REVERB) {
        m->setDelayReverb(v >= 0.5f);
        return;
    }
    if (id < 0 || id >= MOOG_PARAM_COUNT || id == MOOG_BEND_RANGE)
        return;
    const MoogParamDesc &d = kMoogParams[id];
    float x;
    switch (d.type) {
    case MOOG_T_SWITCH: x = v >= 0.5f ? 1.0f : 0.0f; break;
    case MOOG_T_ENUM: x = moogParamFromStep((int)lroundf(v), d.steps); break;
    case MOOG_T_BIPOLAR: x = (v / d.scale + 1.0f) * 0.5f; break;
    default: x = v / d.scale; break;
    }
    m->setParameter(id, x);
}

float md_engine_get(const void *e, int id)
{
    const Moog *m = moog(e);
    if (id == MD_ENGINE_DELAY_REVERB)
        return m->delayReverb() ? 1.0f : 0.0f;
    if (id < 0 || id >= MOOG_PARAM_COUNT)
        return 0.0f;
    const MoogParamDesc &d = kMoogParams[id];
    const float x = m->getParameter(id);
    switch (d.type) {
    case MOOG_T_SWITCH: return moogParamOn(x) ? 1.0f : 0.0f;
    case MOOG_T_ENUM: return (float)moogParamStep(x, d.steps);
    case MOOG_T_BIPOLAR: return (x * 2.0f - 1.0f) * d.scale;
    default: return x * d.scale;
    }
}

int md_engine_type(int id) { return id >= 0 && id < MOOG_PARAM_COUNT ? (int)kMoogParams[id].type : (int)MOOG_T_SWITCH; }
int md_engine_steps(int id) { return id >= 0 && id < MOOG_PARAM_COUNT ? kMoogParams[id].steps : 2; }
float md_engine_scale(int id) { return id >= 0 && id < MOOG_PARAM_COUNT ? kMoogParams[id].scale : 1.0f; }
uint8_t md_engine_cc_of(int id) { return id >= 0 && id < MOOG_PARAM_COUNT ? kMoogParams[id].cc : MOOG_CC_NONE; }

const char *md_engine_label(int id, int step)
{
    if (id < 0 || id >= MOOG_PARAM_COUNT)
        return nullptr;
    const MoogParamDesc &d = kMoogParams[id];
    if (d.type != MOOG_T_ENUM || !d.labels || step < 0 || step >= d.steps)
        return nullptr;
    return d.labels[step];
}

uint32_t md_engine_programs(void) { return MOOG_NPROGRAMS; }

const char *md_engine_program_name(uint32_t p)
{
    if (p >= MOOG_NPROGRAMS)
        return "";
    if (!strcmp(moogPrograms[p].name, "Taurus Bass"))   // a product name: as what it is
        return "Pedal Bass";
    return moogPrograms[p].name;
}

void md_engine_program(void *e, uint32_t p)
{
    Moog *m = moog(e);
    m->setProgram((int32_t)p);   // every parameter, the bend range too
    full_bend_range(m);
}

} // extern "C"
