/*
   MicroDexed-touch synth plugin OB: the OB-Xf engine (an Oberheim OB-X
   emulation, the successor of OB-Xd) as PicoVintageSynthCollection ported it
   (third-party/Synth_OB, GPL-3.0-or-later), with up to 32 voices.

   The parameters: Program (0: the engine's init patch, then the bank's
   programs), Bank (the Volkov Sound Library for OB-Xd, CC0, by Volkov:
   Keys, Pads, Bass, Leads, Drums; ob_volkov.h, made by
   port/tools/obxd_fxb.py), Voices (the voices played, 1..32, default 16:
   the slot's polyphony, not part of a program), then the engine's table
   (ob_params.h, names up to 10 characters) as integers: continuous controls
   0..127, switches Off / On, the steps with labels, the oscillators in
   semitones, the envelope amounts bipolar, Tune in cents. Selecting a
   program or a bank writes the patch (Bend Range stays: a performance
   switch); setting a parameter to the value it shows changes nothing, so
   plugins.json's integers restore a program's exact values. CCs: the
   engine's map (ob_params.h), 1 (the modulation lever: vibrato), 64, 120,
   121, 123.

   Mono: the engine sums its voices to one channel (the original's per-voice
   pan is not ported), the same samples to left and right. Silence: no voice
   sounding (the amp envelope) for TAIL_BLOCKS; the engine has no effects,
   so the tail only covers its 16-sample envelope delay.

   Voice parts (plugin_api.h): begin() runs the LFO and the cutoff,
   resonance and mode smoothers for the block into buffers and returns k,
   the last sounding voice + 1 (the voices are fixed slots, 32 at most);
   part(v) renders voice v into its scratch (mono); mix() sums the parts in
   voice order and applies the volume. The output equals render()'s (the
   engine's renderBlock(), "plugin split S off") bit for bit: see
   third-party/Synth_OB/README.md. Each voice has its own random generator,
   so the voices share no writable state. No flush-to-zero needed in the
   engine: a sounding voice always carries the oscillator block's noise
   floor, the smoothers add 1e-18, and a released voice stops at -94 dB.
*/
#include "config.h"

#if defined(SYNTH_PLUGINS) && defined(PLUGIN_OB)
#include <new>
#include <math.h>
#include "plugin_api.h"
#include "plugin_dsp.h"
// config.h's MAX_VOICES (Dexed's) is a macro; the engine's is a constant
#pragma push_macro("MAX_VOICES")
#undef MAX_VOICES
#include <OB_Engine.h>
#include <ob_volkov.h>
const int OB_VOICES = MAX_VOICES;  // the engine's
#pragma pop_macro("MAX_VOICES")

namespace {

const char n_name[] PLUGIN_TABLE = "OB";

const unsigned TAIL_BLOCKS = 8;  // blocks rendered after the last voice
const uint8_t DEFAULT_VOICES = 16;

struct OB {
  const mdt_host* host;
  OB_Engine engine;
  float out[MDT_PLUGIN_BLOCK];
  unsigned silent;  // blocks without a sounding voice
  uint8_t bank, program;
};

// our parameters: 0 the program, 1 the bank, 2 the voices, then the engine's
// parameter i - FIRST_ENGINE
const uint8_t P_PROGRAM = 0, P_BANK = 1, P_VOICES = 2, FIRST_ENGINE = 3;
const uint8_t NUM_PARAMS = FIRST_ENGINE + OB_PARAM_COUNT;

const char* const kOnOff[2] = { "Off", "On" };
const char* const kBanks[OB_VOLKOV_BANKS] = { "Keys", "Pads", "Bass", "Leads", "Drums" };
const char* const kNoiseColor[3] = { "White", "Pink", "Red" };
const char* const kXpanderMode[NUM_XPANDER_MODES] = {
  "LP4", "LP3", "LP2", "LP1", "HP3", "HP2", "HP1", "BP4", "BP2", "N2", "PH3", "HP2+L1", "HP3+L1", "N2+LP1", "PH3+L1"
};
const char* const kLfoWave[10] = { "Sine", "Tri", "Saw", "Square", "S&H", "Sn+Sq", "Sn+SH", "Sq+SH", "SnSqSH", "Off" };
const char* const kRetrigger[4] = { "None", "Amp", "Filter", "Both" };
const char* const kLfoDest[3] = { "Both", "Osc1", "Osc2" };
const char* const kBendRange[2] = { "Narrow", "Broad" };  // 2, 12 semitones

// how an engine parameter's 0..1 shows as an integer
enum Kind : uint8_t { K_CONT, K_SWITCH, K_ENUM, K_SEMI, K_BIPOLAR, K_CENTS, K_COUNT, K_OCT };
const Kind kinds[OB_PARAM_COUNT] = {
  K_CONT, K_CONT, K_CONT, K_SWITCH, K_SWITCH, K_SWITCH, K_SWITCH, K_CONT, K_CONT, K_SWITCH, K_CONT, K_CONT, K_ENUM, K_CONT, K_SEMI, K_SEMI,
  K_CONT, K_CONT, K_CONT, K_SWITCH, K_BIPOLAR, K_CONT, K_CONT, K_SWITCH, K_SWITCH, K_SWITCH, K_ENUM, K_CONT, K_CONT, K_CONT, K_CONT, K_BIPOLAR,
  K_SWITCH, K_BIPOLAR, K_SWITCH, K_CONT, K_CONT, K_CONT, K_CONT, K_CONT, K_ENUM, K_CONT, K_CONT, K_CONT, K_CONT, K_CONT, K_CONT, K_CONT,
  K_ENUM, K_COUNT, K_CONT, K_OCT, K_CENTS, K_CONT, K_CONT, K_ENUM, K_ENUM, K_ENUM, K_CONT, K_CONT, K_CONT
};

// the defaults are the engine's init patch (ob_params.h), program 0
const mdt_param params[NUM_PARAMS] = {
  { "Program", 0, OB_VOLKOV_BANK_MAX, 0, "", NULL },  // 0: init, then the bank's
  { "Bank", 0, OB_VOLKOV_BANKS - 1, 0, NULL, kBanks },
  { "Voices", 1, OB_VOICES, DEFAULT_VOICES, "", NULL },
  { "Osc1 Mix", 0, 127, 102, "", NULL },
  { "Osc2 Mix", 0, 127, 0, "", NULL },
  { "Detune", 0, 127, 13, "", NULL },
  { "Osc1 Saw", 0, 1, 1, NULL, kOnOff },
  { "Osc1 Puls", 0, 1, 0, NULL, kOnOff },
  { "Osc2 Saw", 0, 1, 1, NULL, kOnOff },
  { "Osc2 Puls", 0, 1, 0, NULL, kOnOff },
  { "PulseWid", 0, 127, 64, "", NULL },
  { "PW Ofs2", 0, 127, 0, "", NULL },
  { "Sync", 0, 1, 0, NULL, kOnOff },
  { "Crossmod", 0, 127, 0, "", NULL },
  { "Noise", 0, 127, 0, "", NULL },
  { "NoiseCol", 0, 2, 0, NULL, kNoiseColor },
  { "RingMod", 0, 127, 0, "", NULL },
  { "Osc1 Semi", -24, 24, 0, "st", NULL },
  { "Osc2 Semi", -24, 24, 0, "st", NULL },
  { "Bright", 0, 127, 127, "", NULL },
  { "Cutoff", 0, 127, 127, "", NULL },
  { "Resonance", 0, 127, 0, "", NULL },
  { "4 Pole", 0, 1, 0, NULL, kOnOff },
  { "Env Amt", -63, 63, 0, "", NULL },
  { "Keytrack", 0, 127, 0, "", NULL },
  { "Multimode", 0, 127, 0, "", NULL },
  { "Push", 0, 1, 0, NULL, kOnOff },
  { "BP Blend", 0, 1, 0, NULL, kOnOff },
  { "Xpander", 0, 1, 0, NULL, kOnOff },
  { "XpandMode", 0, 14, 0, NULL, kXpanderMode },
  { "F Attack", 0, 127, 0, "", NULL },
  { "F Decay", 0, 127, 38, "", NULL },
  { "F Sustain", 0, 127, 0, "", NULL },
  { "F Release", 0, 127, 25, "", NULL },
  { "Env Pitch", -63, 63, 0, "", NULL },
  { "EnvP Both", 0, 1, 1, NULL, kOnOff },
  { "Env PW", -63, 63, 0, "", NULL },
  { "EnvPW Both", 0, 1, 1, NULL, kOnOff },
  { "A Attack", 0, 127, 0, "", NULL },
  { "A Decay", 0, 127, 38, "", NULL },
  { "A Sustain", 0, 127, 127, "", NULL },
  { "A Release", 0, 127, 25, "", NULL },
  { "LFO Rate", 0, 127, 48, "", NULL },
  { "LFO Wave", 0, 9, 0, NULL, kLfoWave },
  { "LFO Pitch", 0, 127, 0, "", NULL },
  { "LFO PW", 0, 127, 0, "", NULL },
  { "LFO Cutof", 0, 127, 0, "", NULL },
  { "LFO Vol", 0, 127, 0, "", NULL },
  { "Portamnto", 0, 127, 0, "", NULL },
  { "Slop", 0, 127, 25, "", NULL },
  { "Volume", 0, 127, 102, "", NULL },
  { "BendRange", 0, 1, 0, NULL, kBendRange },
  { "Unison", 1, 8, 1, "", NULL },
  { "Uni Detune", 0, 127, 25, "", NULL },
  { "Transpose", -2, 2, 0, "oct", NULL },
  { "Tune", -100, 100, 0, "ct", NULL },
  { "Vel Amp", 0, 127, 0, "", NULL },
  { "Vel Filter", 0, 127, 0, "", NULL },
  { "Retrigger", 0, 3, 0, NULL, kRetrigger },
  { "LFO P Dest", 0, 2, 0, NULL, kLfoDest },
  { "LFO PW Dst", 0, 2, 0, NULL, kLfoDest },
  { "Env Slop", 0, 127, 25, "", NULL },
  { "PortaSlop", 0, 127, 25, "", NULL },
  { "LevelSlop", 0, 127, 25, "", NULL },
};
static_assert(OB_PARAM_COUNT == 61, "plugin_ob.cpp's tables are out of step with ob_params.h");
static_assert(MAX_UNISON == 8, "the Unison parameter's range");

// our integer value <-> the engine's 0..1
PLUGIN_CODE float to_engine(uint8_t index, int16_t value)
{
  const mdt_param& p = params[index];
  switch (kinds[index - FIRST_ENGINE]) {
    case K_SWITCH: return value ? 1.0f : 0.0f;
    case K_CONT: return value / 127.0f;
    default: return (value - p.min) / (float)(p.max - p.min);  // the steps, semitones, bipolar, cents
  }
}

PLUGIN_CODE int16_t from_engine(uint8_t index, float v)
{
  const mdt_param& p = params[index];
  switch (kinds[index - FIRST_ENGINE]) {
    case K_SWITCH: return v > 0.5f ? 1 : 0;
    case K_CONT: return (int16_t)lroundf(v * 127.0f);
    default: return (int16_t)lroundf(p.min + v * (p.max - p.min));
  }
}

// the program (0: the init patch) of the bank
PLUGIN_CODE void load_program(OB* o)
{
  const ObBank& b = obVolkovBanks[o->bank];
  if (o->program > b.count)
    o->program = b.count;
  if (o->program == 0) {
    for (uint8_t i = 0; i < OB_PARAM_COUNT; i++)
      if (i != OB_BEND_RANGE)
        o->engine.setParam(i, obParams[i].def);
  } else
    o->engine.applyPreset(obVolkovValues[b.first + o->program - 1]);
}

PLUGIN_CODE size_t instance_size(void)
{
  return sizeof(OB);
}

PLUGIN_CODE void* create(const mdt_host* host, void* mem)
{
  OB* o = new (mem) OB();  // the engine's voices
  o->host = host;
  o->engine.init(host->sample_rate);  // the parameters at the init patch (ob_params.h)
  o->engine.setPolyphony(DEFAULT_VOICES);
  o->bank = o->program = 0;
  o->silent = TAIL_BLOCKS;
  return o;
}

PLUGIN_CODE void destroy(void* inst)
{
  ((OB*)inst)->~OB();
}

PLUGIN_CODE void note_on(void* inst, uint8_t note, uint8_t velocity)
{
  OB* o = (OB*)inst;
  o->engine.noteOn(note, velocity);
  o->silent = 0;
}

PLUGIN_CODE void note_off(void* inst, uint8_t note)
{
  ((OB*)inst)->engine.noteOff(note);
}

PLUGIN_CODE void control(void* inst, uint8_t cc, uint8_t value)
{
  OB_Engine& e = ((OB*)inst)->engine;
  switch (cc) {
    case 1: e.setModWheel(value / 127.0f); return;
    case 64: e.setSustain(value >= 64); return;
    case 121:  // reset the controllers
      e.setModWheel(0);
      e.setSustain(false);
      return;
    case 120:
    case 123: e.allNotesOff(); return;
  }
  for (uint8_t i = 0; i < OB_PARAM_COUNT; i++)
    if (obParams[i].cc == cc) {
      e.setParam(i, value / 127.0f);
      return;
    }
}

// a block to render? (false: silent, the last voice has ended)
PLUGIN_CODE bool sounding(OB* o)
{
  if (o->engine.soundingVoices() > 0)
    o->silent = 0;
  else if (o->silent >= TAIL_BLOCKS)
    return false;
  else
    o->silent++;
  return true;
}

PLUGIN_CODE bool render(void* inst, int16_t* left, int16_t* right, uint16_t frames)
{
  OB* o = (OB*)inst;
  if (!sounding(o))
    return false;
  o->engine.renderBlock(o->out, frames);
  o->host->dsp->to_int16(o->out, o->out, left, right, frames);
  return true;
}

// the voice parts: render() in three steps
PLUGIN_CODE uint8_t begin(void* inst, uint16_t frames)
{
  OB* o = (OB*)inst;
  if (!sounding(o))
    return 0;
  const int k = o->engine.processBegin(frames);
  return k > 0 ? (uint8_t)k : 1;  // the tail: voice 0's silence, the output 0 as render()'s
}

PLUGIN_CODE void part(void* inst, uint8_t p, float* const* scratch, uint16_t frames)
{
  ((OB*)inst)->engine.processPart(p, scratch[0], frames);
}

PLUGIN_CODE bool mix(void* inst, float* const* const* scratch, uint8_t k, int16_t* left, int16_t* right, uint16_t frames)
{
  OB* o = (OB*)inst;
  const float* parts[OB_VOICES];
  if (k > OB_VOICES)
    k = OB_VOICES;
  for (uint8_t p = 0; p < k; p++)
    parts[p] = scratch[p][0];
  o->engine.processMix(parts, k, o->out, frames);
  o->host->dsp->to_int16(o->out, o->out, left, right, frames);
  return true;
}

PLUGIN_CODE const mdt_param* param(uint8_t index)
{
  return index < NUM_PARAMS ? &params[index] : NULL;
}

PLUGIN_CODE int16_t get_param(void* inst, uint8_t index)
{
  OB* o = (OB*)inst;
  switch (index) {
    case P_PROGRAM: return o->program;
    case P_BANK: return o->bank;
    case P_VOICES: return (int16_t)o->engine.polyphony();
  }
  if (index < NUM_PARAMS)
    return from_engine(index, o->engine.getParam(index - FIRST_ENGINE));
  return 0;
}

PLUGIN_CODE void set_param(void* inst, uint8_t index, int16_t value)
{
  OB* o = (OB*)inst;
  switch (index) {
    case P_PROGRAM:
      o->program = (uint8_t)value;
      load_program(o);
      return;
    case P_BANK:
      o->bank = (uint8_t)value;
      load_program(o);  // the bank's program of that number
      return;
    case P_VOICES:
      o->engine.setPolyphony(value);
      return;
  }
  // the value it shows already: unchanged (a program's exact value stays)
  if (index < NUM_PARAMS && get_param(inst, index) != value)
    o->engine.setParam(index - FIRST_ENGINE, to_engine(index, value));
}

}  // namespace

extern const mdt_plugin_desc plugin_ob;
const mdt_plugin_desc plugin_ob PLUGIN_TABLE = {
  MDT_PLUGIN_API, n_name, NUM_PARAMS,
  instance_size, create, destroy, note_on, note_off, control, render, param, set_param, get_param,
  OB_VOICES, 1, begin, part, mix
};
static_assert(MDT_PLUGIN_BLOCK <= OB_Engine::PART_FRAMES, "the engine's block buffers hold a block");
static_assert(sizeof(kBanks) / sizeof(kBanks[0]) == OB_VOLKOV_BANKS, "a name per bank");
#endif
