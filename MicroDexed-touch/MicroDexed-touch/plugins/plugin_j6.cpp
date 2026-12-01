/*
   MicroDexed-touch synth plugin J6: the Roland Juno-60 engine of
   PicoVintageSynthCollection (third-party/Synth_J6, GPL-3.0-or-later).

   Six voices, the instrument's own allocation, HPF and chorus, 56 factory
   programs. The parameters: Program, then the engine's panel table
   (kJunoParams) with names of our own (unique, up to 10 characters):
   continuous controls 0..127, switches Off / On, rotary switches with the
   engine's labels, Tune in cents. Selecting a program writes the patch
   parameters (the instrument settings, arpeggiator and master, stay). CCs go
   to the engine's own map (juno_params.cpp), 120 / 123 included.

   The engine renders float into the instance's buffers; silent (no voice,
   the arpeggiator off) for a second: render() returns false without
   running it (the engine adds a constant hiss at about -100 dBFS, so the
   output level can't tell).

   Voice parts (plugin_api.h): begin() runs the LFO into a block buffer and
   returns six parts, one per voice (one while the arpeggiator runs: its
   steps start notes within the block, part 0 renders all voices then);
   part(v) renders voice v, mono, before the HPF; mix() sums them in voice
   order and runs the chain (decimation, HPF, hiss, VCA level, chorus, DC
   blocker, master, limiter). The output equals render()'s (the engine's
   processFloat(), kept for comparison: "plugin split S off").
*/
#include "config.h"

#if defined(SYNTH_PLUGINS) && defined(PLUGIN_J6)
#include <new>
#include <math.h>
#include "plugin_api.h"
#include "plugin_dsp.h"
#include <juno/juno.h>
static_assert(SAMPLING_RATE == SAMPLE_RATE, "Synth_J6's SAMPLING_RATE (juno_defs.h) differs from SAMPLE_RATE (sample_rate.h)");

namespace {

const char n_name[] PLUGIN_TABLE = "J6";

const unsigned SILENT_BLOCKS = 345;  // a second of 128-frame blocks after the last voice

struct J6 {
  const mdt_host* host;
  Juno juno;
  float left[MDT_PLUGIN_BLOCK], right[MDT_PLUGIN_BLOCK];
  unsigned silent;  // blocks without a voice
};

// our parameter i: 0 the program, then the engine's parameter i - 1
const uint8_t P_PROGRAM = 0;
const uint8_t NUM_PARAMS = 1 + JUNO_TOTAL_COUNT;

const char* const kOnOff[2] = { "Off", "On" };

// unique names (the engine's repeat: LFO, Rate, Mode, Range)
const char* const kNames[JUNO_TOTAL_COUNT] = {
  "LFO Rate", "LFO Delay",
  "DCO Range", "DCO LFO", "PWM", "PWM Mode", "Saw", "Pulse", "Sub", "Sub Level", "Noise",
  "HPF",
  "VCF Freq", "VCF Res", "VCF Env", "VCF Pol", "VCF LFO", "VCF Kybd",
  "VCA Level", "VCA Mode",
  "Attack", "Decay", "Sustain", "Release",
  "Chorus",
  "Tune", "Bend", "LFO Trig", "Octave",
  "Arp", "Arp Mode", "Arp Range", "Arp Rate", "Hold", "Master"
};
static_assert(sizeof(kNames) / sizeof(kNames[0]) == JUNO_TOTAL_COUNT, "a name per engine parameter");

#define J6_CONT(i) { kNames[i], 0, 127, 0, "", NULL }

// the defaults are those of program 0 (create() selects it); Master: full
const mdt_param params[NUM_PARAMS] = {
  { "Program", 0, JUNO_NPROGRAMS - 1, 0, "", NULL },
  J6_CONT(JUNO_LFO_RATE), J6_CONT(JUNO_LFO_DELAY),
  { kNames[JUNO_DCO_RANGE], 0, JUNO_RANGE_COUNT - 1, 1, NULL, kJunoRangeLabels },
  J6_CONT(JUNO_DCO_LFO), J6_CONT(JUNO_DCO_PWM),
  { kNames[JUNO_DCO_PWM_MODE], 0, 2, 0, NULL, kJunoPwmModeLabels },
  { kNames[JUNO_DCO_SAW], 0, 1, 1, NULL, kOnOff },
  { kNames[JUNO_DCO_PULSE], 0, 1, 0, NULL, kOnOff },
  { kNames[JUNO_DCO_SUB], 0, 1, 0, NULL, kOnOff },
  J6_CONT(JUNO_DCO_SUB_LEVEL), J6_CONT(JUNO_DCO_NOISE),
  { kNames[JUNO_HPF], 0, JUNO_HPF_POSITIONS - 1, 0, NULL, kJunoHpfLabels },
  J6_CONT(JUNO_VCF_FREQ), J6_CONT(JUNO_VCF_RES), J6_CONT(JUNO_VCF_ENV),
  { kNames[JUNO_VCF_POLARITY], 0, 1, 1, NULL, NULL },  // labels: the engine's "-" / "+" (static in juno_params.cpp)
  J6_CONT(JUNO_VCF_LFO), J6_CONT(JUNO_VCF_KYBD),
  J6_CONT(JUNO_VCA_LEVEL),
  { kNames[JUNO_VCA_MODE], 0, 1, 0, NULL, kJunoVcaModeLabels },
  J6_CONT(JUNO_ENV_ATTACK), J6_CONT(JUNO_ENV_DECAY), J6_CONT(JUNO_ENV_SUSTAIN), J6_CONT(JUNO_ENV_RELEASE),
  { kNames[JUNO_CHORUS], 0, 3, 1, NULL, kJunoChorusLabels },
  { kNames[JUNO_TUNE], -50, 50, 0, "ct", NULL },
  { kNames[JUNO_BEND_RANGE], 0, 7, 2, NULL, NULL },
  { kNames[JUNO_LFO_TRIG], 0, 1, 0, NULL, kJunoTrigLabels },
  { kNames[JUNO_TRANSPOSE], 0, 4, 2, NULL, kJunoTransposeLabels },
  { kNames[JUNO_ARP_ON], 0, 1, 0, NULL, kOnOff },
  { kNames[JUNO_ARP_MODE], 0, JUNO_ARP_MODES - 1, 0, NULL, kJunoArpModeLabels },
  { kNames[JUNO_ARP_RANGE], 0, JUNO_ARP_RANGES - 1, 0, NULL, kJunoArpRangeLabels },
  J6_CONT(JUNO_ARP_RATE),
  { kNames[JUNO_HOLD], 0, 1, 0, NULL, kOnOff },
  { kNames[JUNO_MASTER], 0, 127, 127, "", NULL },
};

// our integer value <-> the engine's 0..1
PLUGIN_CODE float to_engine(uint8_t index, int16_t value)
{
  const mdt_param& p = params[index];
  const JunoParamDesc& d = kJunoParams[index - 1];
  switch (d.type) {
    case JUNO_T_BIPOLAR: return (value - p.min) / (float)(p.max - p.min);
    case JUNO_T_SWITCH: return value ? 1.0f : 0.0f;
    case JUNO_T_ENUM: return junoParamFromStep(value, d.steps);
    default: return value / 127.0f;
  }
}

PLUGIN_CODE int16_t from_engine(uint8_t index, float v)
{
  const mdt_param& p = params[index];
  const JunoParamDesc& d = kJunoParams[index - 1];
  switch (d.type) {
    case JUNO_T_BIPOLAR: return (int16_t)lroundf(p.min + v * (p.max - p.min));
    case JUNO_T_SWITCH: return v >= 0.5f ? 1 : 0;
    case JUNO_T_ENUM: return (int16_t)junoParamStep(v, d.steps);
    default: return (int16_t)lroundf(v * 127.0f);
  }
}

PLUGIN_CODE size_t instance_size(void)
{
  return sizeof(J6);
}

PLUGIN_CODE void* create(const mdt_host* host, void* mem)
{
  J6* j = new (mem) J6();  // the engine's constructor: its voices, the defaults
  j->host = host;
  j->juno.setSampleRate(host->sample_rate);
  j->juno.setProgram(0);
  j->juno.setParameter(JUNO_MASTER, 1.0f);
  j->silent = SILENT_BLOCKS;
  return j;
}

PLUGIN_CODE void destroy(void* inst)
{
  ((J6*)inst)->~J6();
}

PLUGIN_CODE void note_on(void* inst, uint8_t note, uint8_t velocity)
{
  J6* j = (J6*)inst;
  j->juno.noteOn(note, velocity);
  j->silent = 0;
}

PLUGIN_CODE void note_off(void* inst, uint8_t note)
{
  ((J6*)inst)->juno.noteOff(note);
}

PLUGIN_CODE void control(void* inst, uint8_t cc, uint8_t value)
{
  ((J6*)inst)->juno.processMidiController(cc, value);  // the engine's map, 64, 120, 121, 123
}

// a block to render? (false: silent, the release and the chorus have died away)
PLUGIN_CODE bool sounding(J6* j)
{
  const bool arp = j->juno.getParameter(JUNO_ARP_ON) >= 0.5f;
  if (j->juno.activeVoices() > 0 || arp)
    j->silent = 0;
  else if (j->silent >= SILENT_BLOCKS)
    return false;
  else
    j->silent++;
  return true;
}

PLUGIN_CODE bool render(void* inst, int16_t* left, int16_t* right, uint16_t frames)
{
  J6* j = (J6*)inst;
  if (!sounding(j))
    return false;
  j->juno.processFloat(j->left, j->right, frames);
  j->host->dsp->to_int16(j->left, j->right, left, right, frames);
  return true;
}

// the voice parts: render() in three steps
PLUGIN_CODE uint8_t begin(void* inst, uint16_t frames)
{
  J6* j = (J6*)inst;
  return sounding(j) ? (uint8_t)j->juno.processBegin(frames) : 0;
}

PLUGIN_CODE void part(void* inst, uint8_t p, float* const* scratch, uint16_t frames)
{
  ((J6*)inst)->juno.processPart(p, scratch[0], frames);
}

PLUGIN_CODE bool mix(void* inst, float* const* const* scratch, uint8_t k, int16_t* left, int16_t* right, uint16_t frames)
{
  J6* j = (J6*)inst;
  const float* parts[JUNO_VOICES];
  for (uint8_t p = 0; p < k && p < JUNO_VOICES; p++)
    parts[p] = scratch[p][0];
  j->juno.processMix(parts, k < JUNO_VOICES ? k : JUNO_VOICES, j->left, j->right, frames);
  j->host->dsp->to_int16(j->left, j->right, left, right, frames);
  return true;
}

PLUGIN_CODE const mdt_param* param(uint8_t index)
{
  return index < NUM_PARAMS ? &params[index] : NULL;
}

PLUGIN_CODE void set_param(void* inst, uint8_t index, int16_t value)
{
  J6* j = (J6*)inst;
  if (index == P_PROGRAM)
    j->juno.setProgram(value);  // the patch parameters
  else if (index < NUM_PARAMS)
    j->juno.setParameter(index - 1, to_engine(index, value));
}

PLUGIN_CODE int16_t get_param(void* inst, uint8_t index)
{
  J6* j = (J6*)inst;
  if (index == P_PROGRAM)
    return j->juno.getProgram();
  if (index < NUM_PARAMS)
    return from_engine(index, j->juno.getParameter(index - 1));
  return 0;
}

}  // namespace

extern const mdt_plugin_desc plugin_j6;
const mdt_plugin_desc plugin_j6 PLUGIN_TABLE = {
  MDT_PLUGIN_API, n_name, NUM_PARAMS,
  instance_size, create, destroy, note_on, note_off, control, render, param, set_param, get_param,
  JUNO_VOICES, 1, begin, part, mix
};
static_assert(MDT_PLUGIN_BLOCK <= JUNO_PART_FRAMES, "the engine's LFO buffer holds a block");
#endif
