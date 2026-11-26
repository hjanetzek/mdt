/*
   MicroDexed-touch: TestSine, the slots' test plugin (PLUGIN_TESTSINE,
   plugin_api.h): one sine voice (the last note) with an AR envelope.
*/
#include "config.h"
#if defined(SYNTH_PLUGINS) && defined(PLUGIN_TESTSINE)
#include "plugin_api.h"
#include "plugin_dsp.h"

namespace {

enum { P_ATTACK, P_RELEASE, P_LEVEL, P_OCTAVE, NUM_PARAMS };

// the names in flash (string literals would land in RAM1 on the Teensy)
const char n_attack[] PLUGIN_TABLE = "Attack", n_release[] PLUGIN_TABLE = "Release", n_level[] PLUGIN_TABLE = "Level",
           n_octave[] PLUGIN_TABLE = "Octave", n_name[] PLUGIN_TABLE = "TestSine";
const char u_ms[] PLUGIN_TABLE = "ms", u_pct[] PLUGIN_TABLE = "%", u_none[] PLUGIN_TABLE = "";

const mdt_param params[NUM_PARAMS] PLUGIN_TABLE = {
  { n_attack, 0, 2000, 5, u_ms, NULL },
  { n_release, 0, 4000, 200, u_ms, NULL },
  { n_level, 0, 100, 80, u_pct, NULL },
  { n_octave, -2, 2, 0, u_none, NULL },
};

struct TestSine {
  const mdt_host* host;
  int16_t value[NUM_PARAMS];
  uint8_t note;      // sounding (0: none)
  uint8_t velocity;
  float phase;
  mdt_env env;
  float osc[MDT_PLUGIN_BLOCK], level[MDT_PLUGIN_BLOCK];
  float left[MDT_PLUGIN_BLOCK], right[MDT_PLUGIN_BLOCK];
};

PLUGIN_CODE size_t instance_size(void)
{
  return sizeof(TestSine);
}

PLUGIN_CODE void update_env(TestSine* t)
{
  t->host->dsp->env_times(&t->env, t->value[P_ATTACK], 1, 1.0f, t->value[P_RELEASE], t->host->sample_rate);
}

PLUGIN_CODE void* create(const mdt_host* host, void* mem)
{
  TestSine* t = (TestSine*)mem;  // zeroed by the host
  t->host = host;
  for (uint8_t i = 0; i < NUM_PARAMS; i++)
    t->value[i] = params[i].def;
  update_env(t);
  return t;
}

PLUGIN_CODE void destroy(void* inst)
{
}

PLUGIN_CODE void note_on(void* inst, uint8_t note, uint8_t velocity)
{
  TestSine* t = (TestSine*)inst;
  t->note = note;
  t->velocity = velocity;
  t->host->dsp->env_gate(&t->env, 1);
}

PLUGIN_CODE void note_off(void* inst, uint8_t note)
{
  TestSine* t = (TestSine*)inst;
  if (note == t->note)
    t->host->dsp->env_gate(&t->env, 0);
}

PLUGIN_CODE void control(void* inst, uint8_t cc, uint8_t value)
{
  TestSine* t = (TestSine*)inst;
  if (cc == 120 || cc == 123)  // all sound / notes off
    t->host->dsp->env_gate(&t->env, 0);
}

PLUGIN_CODE bool render(void* inst, int16_t* left, int16_t* right, uint16_t frames)
{
  TestSine* t = (TestSine*)inst;
  const mdt_dsp* dsp = t->host->dsp;
  if (t->env.stage == MDT_ENV_IDLE)
    return false;  // silent (the envelope has ended)
  dsp->clear(t->left, frames);
  dsp->clear(t->right, frames);
  if (t->env.stage != MDT_ENV_IDLE) {
    const float hz = dsp->note_hz(t->note + 12 * t->value[P_OCTAVE]);
    dsp->sine(t->osc, frames, &t->phase, hz / t->host->sample_rate);
    dsp->env_render(&t->env, t->level, frames);
    dsp->multiply(t->osc, t->level, frames);
    const float gain = t->value[P_LEVEL] / 100.0f * t->velocity / 127.0f;
    dsp->mix_pan(t->osc, t->left, t->right, frames, gain, gain, 0);
  }
  dsp->to_int16(t->left, t->right, left, right, frames);
  return true;
}

PLUGIN_CODE const mdt_param* param(uint8_t index)
{
  return index < NUM_PARAMS ? &params[index] : NULL;
}

PLUGIN_CODE void set_param(void* inst, uint8_t index, int16_t value)
{
  TestSine* t = (TestSine*)inst;
  if (index >= NUM_PARAMS)
    return;
  t->value[index] = value;
  if (index == P_ATTACK || index == P_RELEASE)
    update_env(t);
}

PLUGIN_CODE int16_t get_param(void* inst, uint8_t index)
{
  return index < NUM_PARAMS ? ((TestSine*)inst)->value[index] : 0;
}

}  // namespace

extern const mdt_plugin_desc plugin_testsine;
const mdt_plugin_desc plugin_testsine PLUGIN_TABLE = {
  MDT_PLUGIN_API, n_name, NUM_PARAMS,
  instance_size, create, destroy, note_on, note_off, control, render, param, set_param, get_param
};
#endif
