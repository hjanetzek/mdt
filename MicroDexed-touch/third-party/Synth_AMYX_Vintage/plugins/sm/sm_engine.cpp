// sm_engine.cpp -- the PicoFaceSM engine (third_party/PicoFaceSM) behind sm_engine.h: the Solina
// object placed in the plugin's memory with its ensemble's lines behind it, parameters converted
// between natural units and the engine's 0..1 (the ranges the engine's own display uses,
// solina.cpp getParameterDisplay()), the instrument's MIDI front end (SM_Midi.cpp: the keyboard
// fold, the CC map of sm_cc_map.h).
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "sm_engine.h"

#include <math.h>
#include <new>
#include <string.h>

#include "sm_cc_map.h"
#include "solina/solina.h"

static_assert(SM_ENGINE_PARAMS == SOLINA_PARAM_COUNT, "sm_engine.h: the engine's parameter count");
static_assert(SM_ENGINE_CHUNK == SOLINA_BLOCK, "sm_engine.h: the engine's block");
static_assert(SM_ENGINE_MAX_KEYS == SOLINA_MAX_ACTIVE_KEYS, "sm_engine.h: the keys");

namespace {

const size_t kSolinaBytes = (sizeof(Solina) + 15) & ~(size_t)15;

// the engine's object and the key limit (the engine keeps it in its keyboard, without a getter)
struct Sm {
    Solina solina;
    int keys;
    Sm(float rate, float *ens) : solina(rate, ens), keys(SOLINA_MAX_ACTIVE_KEYS) {}
};
const size_t kSmBytes = (sizeof(Sm) + 15) & ~(size_t)15;

Sm *sm(void *e) { return static_cast<Sm *>(e); }
const Sm *sm(const void *e) { return static_cast<const Sm *>(e); }

struct Range {
    int kind;
    float lo, hi;
};

// natural units: the engine's own display (solina.cpp: solinaTime, solinaLerp, solinaSemis)
const Range kRanges[SOLINA_PARAM_COUNT] = {
    { SM_K_SWITCH, 0, 1 },          // contrabass
    { SM_K_SWITCH, 0, 1 },          // cello
    { SM_K_SWITCH, 0, 1 },          // viola
    { SM_K_SWITCH, 0, 1 },          // violin
    { SM_K_SWITCH, 0, 1 },          // trumpet
    { SM_K_SWITCH, 0, 1 },          // horn
    { SM_K_PCT, 0, 100 },           // bass volume
    { SM_K_LOG, 0.005f, 1.5f },     // crescendo (s)
    { SM_K_LOG, 0.020f, 4.0f },     // sustain (s)
    { SM_K_PCT, 0, 100 },           // volume
    { SM_K_LIN, -1.0f, 1.0f },      // tune (st)
    { SM_K_SWITCH, 0, 1 },          // ensemble
    { SM_K_LIN, SOLINA_TREMOLO_HZ_MIN, SOLINA_TREMOLO_HZ_MAX },   // tremolo rate (Hz)
    { SM_K_PCT, 0, 100 },           // tremolo depth
    { SM_K_LIN, SOLINA_CHORUS_HZ_MIN, SOLINA_CHORUS_HZ_MAX },     // chorus rate (Hz)
    { SM_K_PCT, 0, 100 },           // chorus depth
    { SM_K_LOG, SOLINA_RECON_F2 * 0.5f, SOLINA_RECON_F2 * 2.0f },   // ensemble tone (Hz): F2 x 2^((v - 0.5) x 2)
    { SM_K_PCT, 0, 100 },           // ensemble width
    { SM_K_SWITCH, 0, 1 },          // phaser
    { SM_K_LOG, SOLINA_PHASER_HZ_MIN, SOLINA_PHASER_HZ_MAX },     // phaser rate (Hz)
    { SM_K_PCT, 0, 100 },           // phaser color
    { SM_K_LIN, -20.0f, 60.0f },    // tone lowpass (st)
    { SM_K_LIN, -20.0f, 60.0f },    // tone highpass
    { SM_K_LIN, -20.0f, 60.0f },    // tone shelf
    { SM_K_LIN, -20.0f, 60.0f },    // formant
    { SM_K_PCT, 0, 100 },           // shaper
};

float to_engine(int id, float v)
{
    const Range &r = kRanges[id];
    switch (r.kind) {
    case SM_K_SWITCH: return v >= 0.5f ? 1.0f : 0.0f;
    case SM_K_PCT: return v * 0.01f;
    case SM_K_LOG: return v > r.lo ? logf(v / r.lo) / logf(r.hi / r.lo) : 0.0f;
    default: return (v - r.lo) / (r.hi - r.lo);
    }
}

float from_engine(int id, float x)
{
    const Range &r = kRanges[id];
    switch (r.kind) {
    case SM_K_SWITCH: return x != 0.0f ? 1.0f : 0.0f;
    case SM_K_PCT: return x * 100.0f;
    case SM_K_LOG: return r.lo * powf(r.hi / r.lo, x);
    default: return r.lo + (r.hi - r.lo) * x;
    }
}

bool is_switch(int id) { return kRanges[id].kind == SM_K_SWITCH; }

// the instrument's keyboard: C2..C6, notes outside folded in by octaves (SM_Midi.cpp foldToRange)
uint8_t fold(uint8_t note)
{
    while (note < SOLINA_KEY_FIRST) note += 12;
    while (note > SOLINA_KEY_LAST) note -= 12;
    return note;
}

} // namespace

extern "C" {

size_t sm_engine_bytes(float sample_rate)
{
    return kSmBytes + sizeof(float) * (size_t)Solina::memFloats(sample_rate);
}

void *sm_engine_init(void *mem, float sample_rate)
{
    float *ens = reinterpret_cast<float *>(static_cast<char *>(mem) + kSmBytes);
    return new (mem) Sm(sample_rate, ens);   // program 0
}

void sm_engine_render(void *e, float *l, float *r) { sm(e)->solina.processFloat(l, r, SOLINA_BLOCK); }
int sm_engine_active(const void *e) { return sm(e)->solina.activeVoices(); }

void sm_engine_note_on(void *e, uint8_t note) { sm(e)->solina.noteOn(fold(note & 0x7F), 127); }   // a gate: no velocity
void sm_engine_note_off(void *e, uint8_t note) { sm(e)->solina.noteOff(fold(note & 0x7F)); }
void sm_engine_all_notes_off(void *e) { sm(e)->solina.stopVoices(); }
void sm_engine_reset(void *e) { sm(e)->solina.resetVoices(); }
void sm_engine_bend(void *e, float semitones) { sm(e)->solina.setPitchBendSemitones(semitones); }

// SM_Midi.cpp onControlChange: the standard controllers, the register tabs on 80..85, the
// switches on 93 / 95, then the panel table (sm_cc_map.h) in per mille; switches at >= 64
void sm_engine_cc(void *e, uint8_t cc, uint8_t value)
{
    Solina &s = sm(e)->solina;
    switch (cc) {
    case 7: case 64: case 120: case 121: case 123:
        s.processMidiController(cc, value);
        return;
    case 80: case 81: case 82: case 83: case 84: case 85:   // CONTRABASS..HORN
        s.setParameter(SOLINA_CONTRABASS + (cc - 80), value >= 64 ? 1.0f : 0.0f);
        return;
    default:
        break;
    }
    const int id = solinaParamForCc(cc);
    if (id < 0)
        return;
    if (is_switch(id))
        s.setParameter(id, value >= 64 ? 1.0f : 0.0f);
    else
        s.setParameter(id, (float)(((int)value * 1000 + 63) / 127) / 1000.0f);
}

void sm_engine_set(void *e, int id, float v)
{
    Sm *m = sm(e);
    if (id == SM_ENGINE_KEYS) {
        int k = (int)lroundf(v);
        m->keys = k < 1 ? 1 : (k > SOLINA_MAX_ACTIVE_KEYS ? SOLINA_MAX_ACTIVE_KEYS : k);
        m->solina.setVoiceLimit(m->keys);
        return;
    }
    if (id < 0 || id >= SOLINA_PARAM_COUNT)
        return;
    m->solina.setParameter(id, to_engine(id, v));
}

float sm_engine_get(const void *e, int id)
{
    const Sm *m = sm(e);
    if (id == SM_ENGINE_KEYS)
        return (float)m->keys;
    if (id < 0 || id >= SOLINA_PARAM_COUNT)
        return 0.0f;
    return from_engine(id, m->solina.getParameter(id));
}

int sm_engine_range(int id, int *kind, float *lo, float *hi)
{
    if (id == SM_ENGINE_KEYS) {
        *kind = SM_K_KEYS;
        *lo = 1.0f;
        *hi = (float)SOLINA_MAX_ACTIVE_KEYS;
        return 1;
    }
    if (id < 0 || id >= SOLINA_PARAM_COUNT)
        return 0;
    *kind = kRanges[id].kind;
    *lo = kRanges[id].lo;
    *hi = kRanges[id].hi;
    return 1;
}

uint32_t sm_engine_programs(void) { return SOLINA_NPROGRAMS; }

const char *sm_engine_program_name(uint32_t p) { return p < SOLINA_NPROGRAMS ? solinaPrograms[p].name : ""; }

void sm_engine_program(void *e, uint32_t p) { sm(e)->solina.setProgram((int32_t)p); }

} // extern "C"
