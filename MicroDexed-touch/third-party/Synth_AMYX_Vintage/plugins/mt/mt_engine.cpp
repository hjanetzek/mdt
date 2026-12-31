// mt_engine.cpp -- the PicoFaceMT engine (third_party/PicoFaceMT) behind mt_engine.h: the engine
// placed in the plugin's memory, its parameters converted between natural units and the engine's
// 0..1 (the instrument's panel: MT_Instrument.cpp describe()), the instrument's MIDI front end
// (its CC map, the bend), the tapes per track and the instance's tape PCM.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mt_engine.h"

#include <math.h>
#include <new>
#include <string.h>

#include "mello/engine.h"

static_assert(MT_ENGINE_PARAMS == mello::kNumParams, "mt_engine.h: the engine's parameter count");
static_assert(MT_ENGINE_TRACKS == mello::kNumTracks, "mt_engine.h: the tracks");
static_assert(MT_ENGINE_MAX_TAPES == mello::kBankMax, "mt_engine.h: the bank's most tapes");
static_assert(MT_ENGINE_MAX_VOICES == mello::kMaxVoices, "mt_engine.h: the voices");

namespace {

// the engine and what its init() would reset (mt_engine_reset() restores it)
struct Mt {
    mello::Engine eng;
    float rate;
    int voices;
};

Mt *mt(void *e) { return static_cast<Mt *>(e); }
const Mt *mt(const void *e) { return static_cast<const Mt *>(e); }

struct Range {
    int kind;
    float lo, hi;
};

// natural units: the instrument's panel (MT_Instrument.cpp describe())
const Range kRanges[mello::kNumParams] = {
    { MT_K_PCT, 0, 100 },           // volume
    { MT_K_PCT, 0, 100 },           // tone
    { MT_K_LIN, -200.0f, 200.0f },  // pitch (cents: +-2 semitones)
    { MT_K_LIN, 0.0f, 2.0f },       // track: 0 A, 1 B, 2 C, between: both
    { MT_K_LOG, 1.0f, 500.0f },     // attack (ms: 1 x 500^x)
    { MT_K_LOG, 0.005f, 3.0f },     // release (s: 0.005 x 600^x)
    { MT_K_PCT, 0, 100 },           // velocity
    { MT_K_PCT, 0, 100 },           // wow
    { MT_K_PCT, 0, 100 },           // flutter
    { MT_K_PCT, 0, 100 },           // drive
    { MT_K_PCT, 0, 100 },           // drag
    { MT_K_SWITCH, 0, 1 },          // tape limit (8 s)
    { MT_K_LIN, 0.0f, 2.0f },       // rewind (s a full tape takes back; 0: at once)
    { MT_K_PCT, 0, 100 },           // click
};

float to_engine(int id, float v)
{
    const Range &r = kRanges[id];
    switch (r.kind) {
    case MT_K_SWITCH: return v >= 0.5f ? 1.0f : 0.0f;
    case MT_K_PCT: return v * 0.01f;
    case MT_K_LOG: return v > r.lo ? logf(v / r.lo) / logf(r.hi / r.lo) : 0.0f;
    default: return (v - r.lo) / (r.hi - r.lo);
    }
}

float from_engine(int id, float x)
{
    const Range &r = kRanges[id];
    switch (r.kind) {
    case MT_K_SWITCH: return x >= 0.5f ? 1.0f : 0.0f;
    case MT_K_PCT: return x * 100.0f;
    case MT_K_LOG: return r.lo * powf(r.hi / r.lo, x);
    default: return r.lo + (r.hi - r.lo) * x;
    }
}

// the host's bend arrives in semitones: the engine's range at its most
const float kBendRange = 12.0f;

} // namespace

extern "C" {

size_t mt_engine_bytes(void) { return (sizeof(Mt) + 15) & ~(size_t)15; }

void *mt_engine_init(void *mem, float sample_rate)
{
    Mt *m = new (mem) Mt();
    m->rate = sample_rate;
    m->voices = mello::kMaxVoices;
    m->eng.init(sample_rate);   // the instrument's defaults, the classic frame (flute, three violins, cello)
    m->eng.setBendRange(kBendRange);
    return m;
}

void mt_engine_render(void *e, float *out) { mt(e)->eng.process(out, MT_ENGINE_CHUNK); }
int mt_engine_active(const void *e) { return mt(e)->eng.activeVoices(); }

void mt_engine_note_on(void *e, uint8_t note, uint8_t velocity) { mt(e)->eng.noteOn(note & 0x7F, velocity); }
void mt_engine_note_off(void *e, uint8_t note) { mt(e)->eng.noteOff(note & 0x7F); }
void mt_engine_all_notes_off(void *e) { mt(e)->eng.allNotesOff(); }

void mt_engine_reset(void *e)
{
    Mt *m = mt(e);
    mello::Engine &g = m->eng;
    float p[mello::kNumParams];
    int tape[mello::kNumTracks];
    const int16_t *pcm[mello::kBankMax];
    for (int i = 0; i < mello::kNumParams; i++) p[i] = g.param(mello::Param(i));
    for (int t = 0; t < mello::kNumTracks; t++) tape[t] = g.trackInstrument(t);
    for (int i = 0; i < mello::kBankMax; i++) pcm[i] = g.tapePcm(i);
    g.init(m->rate);   // every voice, key, click, filter and the capstan from the start
    for (int i = 0; i < mello::kNumParams; i++) g.setParam(mello::Param(i), p[i]);
    for (int t = 0; t < mello::kNumTracks; t++) g.setTrackInstrument(t, tape[t]);
    for (int i = 0; i < mello::kBankSize; i++) g.setTapePcm(i, pcm[i]);
    g.setVoiceLimit(m->voices);
    g.setBendRange(kBendRange);
}

void mt_engine_bend(void *e, float semitones) { mt(e)->eng.pitchBend(semitones / kBendRange); }

// MT_Instrument.cpp controlChange(): the panel's values in hundredths, the pedal at >= 64
void mt_engine_cc(void *e, uint8_t cc, uint8_t value)
{
    mello::Engine &g = mt(e)->eng;
    int p;
    switch (cc) {
    case 3: p = mello::kTrack; break;
    case 7: p = mello::kVolume; break;
    case 12: p = mello::kWow; break;
    case 13: p = mello::kFlutter; break;
    case 71: p = mello::kDrive; break;
    case 72: p = mello::kRelease; break;
    case 73: p = mello::kAttack; break;
    case 74: p = mello::kTone; break;
    case 64: g.sustainPedal(value >= 64); return;
    case 120: case 123: g.allNotesOff(); return;
    default: return;
    }
    g.setParam(mello::Param(p), (float)(((int)value * 100 + 63) / 127) / 100.0f);
}

void mt_engine_set(void *e, int id, float v)
{
    Mt *m = mt(e);
    if (id >= MT_ENGINE_TAPE_A && id < MT_ENGINE_TAPE_A + mello::kNumTracks) {
        m->eng.setTrackInstrument(id - MT_ENGINE_TAPE_A, (int)lroundf(v));   // the next note on the track
        return;
    }
    if (id == MT_ENGINE_VOICES) {
        int n = (int)lroundf(v);
        m->voices = n < 1 ? 1 : (n > mello::kMaxVoices ? mello::kMaxVoices : n);
        m->eng.setVoiceLimit(m->voices);
        return;
    }
    if (id < 0 || id >= mello::kNumParams)
        return;
    m->eng.setParam(mello::Param(id), to_engine(id, v));
}

float mt_engine_get(const void *e, int id)
{
    const Mt *m = mt(e);
    if (id >= MT_ENGINE_TAPE_A && id < MT_ENGINE_TAPE_A + mello::kNumTracks)
        return (float)m->eng.trackInstrument(id - MT_ENGINE_TAPE_A);
    if (id == MT_ENGINE_VOICES)
        return (float)m->voices;
    if (id < 0 || id >= mello::kNumParams)
        return 0.0f;
    return from_engine(id, m->eng.param(mello::Param(id)));
}

int mt_engine_range(int id, int *kind, float *lo, float *hi)
{
    if (id >= MT_ENGINE_TAPE_A && id < MT_ENGINE_TAPE_A + mello::kNumTracks) {
        *kind = MT_K_INDEX;
        *lo = 0.0f;
        *hi = (float)(mello::kBankSize - 1);
        return 1;
    }
    if (id == MT_ENGINE_VOICES) {
        *kind = MT_K_INDEX;
        *lo = 1.0f;
        *hi = (float)mello::kMaxVoices;
        return 1;
    }
    if (id < 0 || id >= mello::kNumParams)
        return 0;
    *kind = kRanges[id].kind;
    *lo = kRanges[id].lo;
    *hi = kRanges[id].hi;
    return 1;
}

uint32_t mt_engine_tapes(void) { return (uint32_t)mello::kBankSize; }
const char *mt_engine_tape_name(uint32_t i) { return i < (uint32_t)mello::kBankSize ? mello::kBank[i].name : ""; }
const char *mt_engine_tape_file(uint32_t i) { return i < (uint32_t)mello::kBankSize ? mello::kBank[i].file : ""; }
uint32_t mt_engine_tape_samples(uint32_t i) { return i < (uint32_t)mello::kBankSize ? mello::kBank[i].samples : 0; }

void mt_engine_set_pcm(void *e, uint32_t i, const int16_t *pcm) { mt(e)->eng.setTapePcm((int)i, pcm); }
const int16_t *mt_engine_pcm(const void *e, uint32_t i) { return mt(e)->eng.tapePcm((int)i); }
int mt_engine_tape_in_use(const void *e, uint32_t i) { return mt(e)->eng.tapeInUse((int)i) ? 1 : 0; }
int mt_engine_track_tape(const void *e, int track) { return mt(e)->eng.trackInstrument(track); }

} // extern "C"
