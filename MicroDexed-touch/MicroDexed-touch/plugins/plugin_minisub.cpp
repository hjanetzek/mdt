/*
   MicroDexed-touch: MiniSub (PLUGIN_MINISUB, plugin_api.h), a small
   subtractive synth on the shared DSP library: 8 voices, each 2 oscillators
   (saw, square/PWM, triangle, sine; the second detuned) and noise into a
   state variable filter (LP/BP/HP) with its own envelope and key tracking,
   and an amp envelope. CC 1 (mod wheel) opens the filter, CC 7 the volume,
   CC 64 sustain.
*/
#include "config.h"
#if defined(SYNTH_PLUGINS) && defined(PLUGIN_MINISUB)
#include "plugin_api.h"
#include "plugin_dsp.h"

namespace {

#define MINISUB_VOICES 8

enum {
  P_OSC1, P_OSC2, P_SEMI, P_FINE, P_MIX, P_PW, P_NOISE,
  P_FILTER, P_CUTOFF, P_RESO, P_ENVAMT, P_KEYTRK,
  P_FATT, P_FDEC, P_FSUS, P_FREL,
  P_AATT, P_ADEC, P_ASUS, P_AREL,
  P_VELSENS, P_VOLUME,
  NUM_PARAMS
};
enum { W_SAW, W_SQUARE, W_TRI, W_SINE };

// the names in flash (string literals would land in RAM1 on the Teensy)
const char n_osc1[] PLUGIN_TABLE = "Osc1", n_osc2[] PLUGIN_TABLE = "Osc2", n_semi[] PLUGIN_TABLE = "Semi",
           n_fine[] PLUGIN_TABLE = "Fine", n_mix[] PLUGIN_TABLE = "Mix", n_pw[] PLUGIN_TABLE = "PW",
           n_noise[] PLUGIN_TABLE = "Noise", n_filter[] PLUGIN_TABLE = "Filter", n_cutoff[] PLUGIN_TABLE = "Cutoff",
           n_reso[] PLUGIN_TABLE = "Reso", n_envamt[] PLUGIN_TABLE = "EnvAmt", n_keytrk[] PLUGIN_TABLE = "KeyTrk",
           n_fatt[] PLUGIN_TABLE = "F.Att", n_fdec[] PLUGIN_TABLE = "F.Dec", n_fsus[] PLUGIN_TABLE = "F.Sus",
           n_frel[] PLUGIN_TABLE = "F.Rel", n_aatt[] PLUGIN_TABLE = "A.Att", n_adec[] PLUGIN_TABLE = "A.Dec",
           n_asus[] PLUGIN_TABLE = "A.Sus", n_arel[] PLUGIN_TABLE = "A.Rel", n_velsens[] PLUGIN_TABLE = "VelSens",
           n_volume[] PLUGIN_TABLE = "Volume";
const char n_name[] PLUGIN_TABLE = "MiniSub";
const char u_none[] PLUGIN_TABLE = "", u_pct[] PLUGIN_TABLE = "%", u_st[] PLUGIN_TABLE = "st", u_ct[] PLUGIN_TABLE = "ct";
const char w_saw[] PLUGIN_TABLE = "SAW", w_square[] PLUGIN_TABLE = "SQUARE", w_tri[] PLUGIN_TABLE = "TRI",
           w_sine[] PLUGIN_TABLE = "SINE";
const char f_lp[] PLUGIN_TABLE = "LP", f_bp[] PLUGIN_TABLE = "BP", f_hp[] PLUGIN_TABLE = "HP";
const char* const waves[] PLUGIN_TABLE = { w_saw, w_square, w_tri, w_sine };
const char* const filters[] PLUGIN_TABLE = { f_lp, f_bp, f_hp };

// times: 0..127, 1 ms .. 10 s exponential
const mdt_param params[NUM_PARAMS] PLUGIN_TABLE = {
  { n_osc1, 0, 3, W_SAW, u_none, waves },
  { n_osc2, 0, 3, W_SAW, u_none, waves },
  { n_semi, -24, 24, 0, u_st, NULL },
  { n_fine, -50, 50, 7, u_ct, NULL },
  { n_mix, 0, 100, 50, u_pct, NULL },
  { n_pw, 5, 95, 50, u_pct, NULL },
  { n_noise, 0, 100, 0, u_pct, NULL },
  { n_filter, 0, 2, MDT_SVF_LP, u_none, filters },
  { n_cutoff, 0, 127, 80, u_none, NULL },
  { n_reso, 0, 100, 20, u_pct, NULL },
  { n_envamt, -100, 100, 40, u_pct, NULL },
  { n_keytrk, 0, 100, 50, u_pct, NULL },
  { n_fatt, 0, 127, 10, u_none, NULL },
  { n_fdec, 0, 127, 70, u_none, NULL },
  { n_fsus, 0, 100, 30, u_pct, NULL },
  { n_frel, 0, 127, 70, u_none, NULL },
  { n_aatt, 0, 127, 5, u_none, NULL },
  { n_adec, 0, 127, 70, u_none, NULL },
  { n_asus, 0, 100, 80, u_pct, NULL },
  { n_arel, 0, 127, 60, u_none, NULL },
  { n_velsens, 0, 100, 50, u_pct, NULL },
  { n_volume, 0, 100, 80, u_pct, NULL },
};

struct Voice {
  uint8_t note, velocity;
  uint8_t gate;   // key down
  uint8_t held;   // key up, the sustain pedal down
  uint32_t age;   // note-on order, for stealing
  float phase1, phase2;
  mdt_svf svf;
  mdt_env amp, filter;
};

struct MiniSub {
  const mdt_host* host;
  int16_t value[NUM_PARAMS];
  Voice voice[MINISUB_VOICES];
  uint32_t counter;
  uint32_t seed;
  float mod;       // CC 1, 0..1
  float cc_volume; // CC 7, 0..1
  uint8_t sustain; // CC 64
  float a[MDT_PLUGIN_BLOCK], b[MDT_PLUGIN_BLOCK], env[MDT_PLUGIN_BLOCK];
  float left[MDT_PLUGIN_BLOCK], right[MDT_PLUGIN_BLOCK];
};

PLUGIN_CODE size_t instance_size(void)
{
  return sizeof(MiniSub);
}

PLUGIN_CODE float time_ms(const MiniSub* m, uint8_t param)
{
  return m->host->dsp->exp_range(m->value[param] / 127.0f, 1.0f, 10000.0f);
}

PLUGIN_CODE void update_envs(MiniSub* m)
{
  const mdt_dsp* dsp = m->host->dsp;
  const float sr = m->host->sample_rate;
  const float fa = time_ms(m, P_FATT), fd = time_ms(m, P_FDEC), fr = time_ms(m, P_FREL);
  const float aa = time_ms(m, P_AATT), ad = time_ms(m, P_ADEC), ar = time_ms(m, P_AREL);
  for (uint8_t i = 0; i < MINISUB_VOICES; i++) {
    dsp->env_times(&m->voice[i].filter, fa, fd, m->value[P_FSUS] / 100.0f, fr, sr);
    dsp->env_times(&m->voice[i].amp, aa, ad, m->value[P_ASUS] / 100.0f, ar, sr);
  }
}

PLUGIN_CODE void* create(const mdt_host* host, void* mem)
{
  MiniSub* m = (MiniSub*)mem;  // zeroed by the host
  m->host = host;
  for (uint8_t i = 0; i < NUM_PARAMS; i++)
    m->value[i] = params[i].def;
  m->seed = 0x9e3779b9u;
  m->cc_volume = 1.0f;
  update_envs(m);
  return m;
}

PLUGIN_CODE void destroy(void* inst)
{
}

PLUGIN_CODE void release_voice(MiniSub* m, Voice& v)
{
  v.gate = v.held = 0;
  m->host->dsp->env_gate(&v.amp, 0);
  m->host->dsp->env_gate(&v.filter, 0);
}

PLUGIN_CODE void note_on(void* inst, uint8_t note, uint8_t velocity)
{
  MiniSub* m = (MiniSub*)inst;
  // the same note again, else a free voice, else the oldest released, else the oldest
  Voice* v = NULL;
  for (uint8_t i = 0; i < MINISUB_VOICES && !v; i++)
    if ((m->voice[i].gate || m->voice[i].held) && m->voice[i].note == note)
      v = &m->voice[i];
  for (uint8_t i = 0; i < MINISUB_VOICES && !v; i++)
    if (m->voice[i].amp.stage == MDT_ENV_IDLE)
      v = &m->voice[i];
  for (uint8_t pass = 0; pass < 2 && !v; pass++)
    for (uint8_t i = 0; i < MINISUB_VOICES; i++) {
      Voice& c = m->voice[i];
      if ((pass == 1 || (!c.gate && !c.held)) && (!v || c.age < v->age))
        v = &c;
    }
  if (v->amp.stage == MDT_ENV_IDLE) {
    v->svf.ic1 = v->svf.ic2 = 0;
    v->svf.g = 0;
  }
  v->note = note;
  v->velocity = velocity;
  v->gate = 1;
  v->held = 0;
  v->age = ++m->counter;
  m->host->dsp->env_gate(&v->amp, 1);
  m->host->dsp->env_gate(&v->filter, 1);
}

PLUGIN_CODE void note_off(void* inst, uint8_t note)
{
  MiniSub* m = (MiniSub*)inst;
  for (uint8_t i = 0; i < MINISUB_VOICES; i++) {
    Voice& v = m->voice[i];
    if (v.gate && v.note == note) {
      if (m->sustain) {
        v.gate = 0;
        v.held = 1;
      } else
        release_voice(m, v);
    }
  }
}

PLUGIN_CODE void control(void* inst, uint8_t cc, uint8_t value)
{
  MiniSub* m = (MiniSub*)inst;
  switch (cc) {
    case 1:
      m->mod = value / 127.0f;
      break;
    case 7:
      m->cc_volume = value / 127.0f;
      break;
    case 64:
      m->sustain = value >= 64;
      if (!m->sustain)
        for (uint8_t i = 0; i < MINISUB_VOICES; i++)
          if (m->voice[i].held)
            release_voice(m, m->voice[i]);
      break;
    case 120:  // all sound off
      for (uint8_t i = 0; i < MINISUB_VOICES; i++) {
        release_voice(m, m->voice[i]);
        m->voice[i].amp.stage = MDT_ENV_IDLE;
        m->voice[i].amp.level = 0;
      }
      break;
    case 123:  // all notes off
      for (uint8_t i = 0; i < MINISUB_VOICES; i++)
        release_voice(m, m->voice[i]);
      break;
  }
}

PLUGIN_CODE void oscillator(const mdt_dsp* dsp, uint8_t wave, float* out, uint16_t n, float* phase, float inc, float pw)
{
  switch (wave) {
    case W_SQUARE: dsp->pulse(out, n, phase, inc, pw); break;
    case W_TRI: dsp->triangle(out, n, phase, inc); break;
    case W_SINE: dsp->sine(out, n, phase, inc); break;
    default: dsp->saw(out, n, phase, inc); break;
  }
}

// per block: the voices' control values, the kernels for the samples
PLUGIN_CODE bool render(void* inst, int16_t* left, int16_t* right, uint16_t frames)
{
  MiniSub* m = (MiniSub*)inst;
  bool sounding = false;
  for (uint8_t i = 0; i < MINISUB_VOICES; i++)
    sounding |= m->voice[i].amp.stage != MDT_ENV_IDLE;
  if (!sounding)
    return false;  // silent: every amplitude envelope has ended
  const mdt_dsp* dsp = m->host->dsp;
  const float sr = m->host->sample_rate;
  const int16_t* p = m->value;
  const float mix = p[P_MIX] / 100.0f, pw = p[P_PW] / 100.0f, noise = p[P_NOISE] / 100.0f;
  const float detune = p[P_SEMI] + p[P_FINE] / 100.0f;
  const float base = dsp->exp_range(p[P_CUTOFF] / 127.0f, 20.0f, 18000.0f);
  const float reso = p[P_RESO] / 100.0f, envamt = p[P_ENVAMT] / 100.0f, keytrk = p[P_KEYTRK] / 100.0f;
  const float volume = p[P_VOLUME] / 100.0f * m->cc_volume * 0.5f;  // headroom for the voices (and the soft clip)
  const float velsens = p[P_VELSENS] / 100.0f;

  dsp->clear(m->left, frames);
  dsp->clear(m->right, frames);
  for (uint8_t i = 0; i < MINISUB_VOICES; i++) {
    Voice& v = m->voice[i];
    if (v.amp.stage == MDT_ENV_IDLE)
      continue;
    oscillator(dsp, p[P_OSC1], m->a, frames, &v.phase1, dsp->note_hz(v.note) / sr, pw);
    oscillator(dsp, p[P_OSC2], m->b, frames, &v.phase2, dsp->note_hz(v.note + detune) / sr, pw);
    dsp->gain_ramp(m->a, frames, 1.0f - mix, 1.0f - mix);
    dsp->add(m->a, m->b, frames, mix);
    if (noise > 0) {
      dsp->white(m->b, frames, &m->seed);
      dsp->add(m->a, m->b, frames, noise);
    }
    // the filter: its envelope (5 octaves at 100%), key tracking around C4, the mod wheel (2 octaves)
    dsp->env_render(&v.filter, m->env, frames);
    const float octaves = envamt * 5.0f * m->env[frames - 1] + keytrk * (v.note - 60) / 12.0f + 2.0f * m->mod;
    const float cutoff = base * dsp->exp_range(octaves / 16.0f + 0.5f, 1.0f / 256.0f, 256.0f);  // 2^octaves
    dsp->svf(&v.svf, m->a, m->a, frames, p[P_FILTER], cutoff, reso, sr);
    dsp->env_render(&v.amp, m->env, frames);
    dsp->multiply(m->a, m->env, frames);
    const float gain = volume * (1.0f - velsens * (1.0f - v.velocity / 127.0f));
    dsp->mix_pan(m->a, m->left, m->right, frames, gain, gain, 0);
  }
  dsp->soft_clip(m->left, frames, 1.0f);
  dsp->soft_clip(m->right, frames, 1.0f);
  dsp->to_int16(m->left, m->right, left, right, frames);
  return true;
}

PLUGIN_CODE const mdt_param* param(uint8_t index)
{
  return index < NUM_PARAMS ? &params[index] : NULL;
}

PLUGIN_CODE void set_param(void* inst, uint8_t index, int16_t value)
{
  MiniSub* m = (MiniSub*)inst;
  if (index >= NUM_PARAMS)
    return;
  m->value[index] = value;
  if (index >= P_FATT && index <= P_AREL)
    update_envs(m);
}

PLUGIN_CODE int16_t get_param(void* inst, uint8_t index)
{
  return index < NUM_PARAMS ? ((MiniSub*)inst)->value[index] : 0;
}

}  // namespace

extern const mdt_plugin_desc plugin_minisub;
const mdt_plugin_desc plugin_minisub PLUGIN_TABLE = {
  MDT_PLUGIN_API, n_name, NUM_PARAMS,
  instance_size, create, destroy, note_on, note_off, control, render, param, set_param, get_param
};
#endif
