/*
   MicroDexed-touch: the shared DSP library of the synth plugins, see
   plugin_dsp.h. The kernels are PLUGIN_DSP (RAM1 on the Teensy), the
   control rate helpers PLUGIN_CODE (flash).
*/
#include "config.h"
#ifdef SYNTH_PLUGINS
#include "plugin_api.h"
#include "plugin_dsp.h"
#include <math.h>

static inline float wrap(float phase)
{
  return phase >= 1.0f ? phase - 1.0f : phase;
}

// the polyBLEP correction of a step at phase 0 (t: phase, dt: increment)
static inline float blep(float t, float dt)
{
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1.0f;
  }
  if (t > 1.0f - dt) {
    t = (t - 1.0f) / dt;
    return t * t + t + t + 1.0f;
  }
  return 0.0f;
}

PLUGIN_DSP static void dsp_saw(float* out, uint16_t n, float* phase, float inc)
{
  float p = *phase;
  for (uint16_t i = 0; i < n; i++) {
    out[i] = 2.0f * p - 1.0f - blep(p, inc);
    p = wrap(p + inc);
  }
  *phase = p;
}

PLUGIN_DSP static void dsp_pulse(float* out, uint16_t n, float* phase, float inc, float width)
{
  float p = *phase;
  width = width < 0.01f ? 0.01f : width > 0.99f ? 0.99f : width;
  for (uint16_t i = 0; i < n; i++) {
    float v = p < width ? 1.0f : -1.0f;
    v += blep(p, inc);
    v -= blep(wrap(p + 1.0f - width), inc);
    out[i] = v;
    p = wrap(p + inc);
  }
  *phase = p;
}

PLUGIN_DSP static void dsp_triangle(float* out, uint16_t n, float* phase, float inc)
{
  float p = *phase;
  for (uint16_t i = 0; i < n; i++) {
    const float v = p < 0.5f ? p : 1.0f - p;  // 0..0.5..0
    out[i] = 4.0f * v - 1.0f;
    p = wrap(p + inc);
  }
  *phase = p;
}

// sin(2 pi p): folded to a quarter wave, sin(pi/2 u) as a polynomial to u^9
// (error below 4e-6)
static inline float sine_of(float p)
{
  float u = p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
  const float u2 = u * u;
  return u * (1.5707963f + u2 * (-0.6459641f + u2 * (0.0796926f + u2 * (-0.0046818f + u2 * 0.0001604f))));
}

PLUGIN_DSP static void dsp_sine(float* out, uint16_t n, float* phase, float inc)
{
  float p = *phase;
  for (uint16_t i = 0; i < n; i++) {
    out[i] = sine_of(p);
    p = wrap(p + inc);
  }
  *phase = p;
}

PLUGIN_DSP static void dsp_wavetable(float* out, uint16_t n, const int16_t* table, uint8_t bits, float* phase, float inc)
{
  const uint32_t size = 1u << bits, mask = size - 1;
  float p = *phase;
  for (uint16_t i = 0; i < n; i++) {
    const float x = p * size;
    const uint32_t k = (uint32_t)x & mask;
    const float frac = x - (float)(uint32_t)x;
    const float a = table[k], b = table[(k + 1) & mask];
    out[i] = (a + (b - a) * frac) * (1.0f / 32768.0f);
    p = wrap(p + inc);
  }
  *phase = p;
}

static inline uint32_t xorshift(uint32_t x)
{
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return x;
}

PLUGIN_DSP static void dsp_white(float* out, uint16_t n, uint32_t* seed)
{
  uint32_t s = *seed ? *seed : 0x12345678u;
  for (uint16_t i = 0; i < n; i++) {
    s = xorshift(s);
    out[i] = (float)(int32_t)s * (1.0f / 2147483648.0f);
  }
  *seed = s;
}

// Paul Kellet's economy pink filter
PLUGIN_DSP static void dsp_pink(float* out, uint16_t n, mdt_pink* st)
{
  uint32_t s = st->seed ? st->seed : 0x2468ace1u;
  float b0 = st->b0, b1 = st->b1, b2 = st->b2;
  for (uint16_t i = 0; i < n; i++) {
    s = xorshift(s);
    const float w = (float)(int32_t)s * (1.0f / 2147483648.0f);
    b0 = 0.99765f * b0 + w * 0.0990460f;
    b1 = 0.96300f * b1 + w * 0.2965164f;
    b2 = 0.57000f * b2 + w * 1.0526913f;
    out[i] = (b0 + b1 + b2 + w * 0.1848f) * 0.25f;
  }
  st->seed = s;
  st->b0 = b0;
  st->b1 = b1;
  st->b2 = b2;
}

PLUGIN_DSP static void dsp_svf(mdt_svf* st, const float* in, float* out, uint16_t n, uint8_t mode,
                               float cutoff_hz, float resonance, float sample_rate)
{
  const float nyquist_limit = 0.49f * sample_rate;
  cutoff_hz = cutoff_hz < 10.0f ? 10.0f : cutoff_hz > nyquist_limit ? nyquist_limit : cutoff_hz;
  resonance = resonance < 0.0f ? 0.0f : resonance > 1.0f ? 1.0f : resonance;
  const float g1 = tanf(3.14159265f * cutoff_hz / sample_rate);
  const float g0 = st->g > 0.0f ? st->g : g1;
  const float k = 2.0f - 1.98f * resonance;  // 2: no resonance, 0.02: about self-oscillation
  const float dg = (g1 - g0) / n;
  float ic1 = st->ic1, ic2 = st->ic2, g = g0;
  for (uint16_t i = 0; i < n; i++) {
    g += dg;
    const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
    const float v0 = in[i];
    const float v3 = v0 - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    out[i] = mode == MDT_SVF_LP ? v2 : mode == MDT_SVF_BP ? v1 : v0 - k * v1 - v2;
  }
  // keep denormals and blown up states out
  if (!(fabsf(ic1) < 1e6f) || !(fabsf(ic2) < 1e6f))
    ic1 = ic2 = 0.0f;
  st->ic1 = fabsf(ic1) < 1e-20f ? 0.0f : ic1;
  st->ic2 = fabsf(ic2) < 1e-20f ? 0.0f : ic2;
  st->g = g1;
}

PLUGIN_DSP static void dsp_onepole_lp(float* state, const float* in, float* out, uint16_t n, float coef)
{
  float s = *state;
  for (uint16_t i = 0; i < n; i++) {
    s += coef * (in[i] - s);
    out[i] = s;
  }
  *state = fabsf(s) < 1e-20f ? 0.0f : s;
}

PLUGIN_DSP static void dsp_onepole_hp(float* state, const float* in, float* out, uint16_t n, float coef)
{
  float s = *state;
  for (uint16_t i = 0; i < n; i++) {
    s += coef * (in[i] - s);
    out[i] = in[i] - s;
  }
  *state = fabsf(s) < 1e-20f ? 0.0f : s;
}

// attack linear, decay and release exponential (to 1% in the time given)
PLUGIN_CODE static void dsp_env_times(mdt_env* env, float attack_ms, float decay_ms, float sustain, float release_ms,
                                      float sample_rate)
{
  const float spm = sample_rate / 1000.0f;
  const float a = attack_ms * spm, d = decay_ms * spm, r = release_ms * spm;
  env->attack = a < 1.0f ? 1.0f : 1.0f / a;
  env->decay = d < 1.0f ? 1.0f : 1.0f - expf(-4.6f / d);
  env->release = r < 1.0f ? 1.0f : 1.0f - expf(-4.6f / r);
  env->sustain = sustain < 0.0f ? 0.0f : sustain > 1.0f ? 1.0f : sustain;
}

PLUGIN_CODE static void dsp_env_gate(mdt_env* env, uint8_t on)
{
  if (on)
    env->stage = MDT_ENV_ATTACK;
  else if (env->stage != MDT_ENV_IDLE)
    env->stage = MDT_ENV_RELEASE;
}

PLUGIN_DSP static void dsp_env_render(mdt_env* env, float* out, uint16_t n)
{
  float level = env->level;
  uint8_t stage = env->stage;
  for (uint16_t i = 0; i < n; i++) {
    switch (stage) {
      case MDT_ENV_ATTACK:
        level += env->attack;
        if (level >= 1.0f) {
          level = 1.0f;
          stage = MDT_ENV_DECAY;
        }
        break;
      case MDT_ENV_DECAY:
        level += (env->sustain - level) * env->decay;
        if (level - env->sustain < 1e-4f) {
          level = env->sustain;
          stage = env->sustain > 0.0f ? MDT_ENV_SUSTAIN : MDT_ENV_IDLE;
        }
        break;
      case MDT_ENV_SUSTAIN:
        level = env->sustain;
        break;
      case MDT_ENV_RELEASE:
        level -= level * env->release;
        if (level < 1e-4f) {
          level = 0.0f;
          stage = MDT_ENV_IDLE;
        }
        break;
      default:
        level = 0.0f;
        break;
    }
    if (out)
      out[i] = level;
  }
  env->level = level;
  env->stage = stage;
}

PLUGIN_DSP static void dsp_clear(float* buf, uint16_t n)
{
  for (uint16_t i = 0; i < n; i++)
    buf[i] = 0.0f;
}

PLUGIN_DSP static void dsp_multiply(float* buf, const float* mod, uint16_t n)
{
  for (uint16_t i = 0; i < n; i++)
    buf[i] *= mod[i];
}

PLUGIN_DSP static void dsp_add(float* buf, const float* in, uint16_t n, float gain)
{
  for (uint16_t i = 0; i < n; i++)
    buf[i] += in[i] * gain;
}

PLUGIN_DSP static void dsp_gain_ramp(float* buf, uint16_t n, float from, float to)
{
  const float d = (to - from) / n;
  float g = from;
  for (uint16_t i = 0; i < n; i++) {
    g += d;
    buf[i] *= g;
  }
}

PLUGIN_DSP static void dsp_mix_pan(const float* in, float* left, float* right, uint16_t n, float from, float to, float pan)
{
  pan = pan < -1.0f ? -1.0f : pan > 1.0f ? 1.0f : pan;
  // equal power: cos and sin of (pan + 1) pi / 4, from the quarter wave
  const float gl = sine_of(0.25f - (pan + 1.0f) * 0.125f), gr = sine_of((pan + 1.0f) * 0.125f);
  const float d = (to - from) / n;
  float g = from;
  for (uint16_t i = 0; i < n; i++) {
    g += d;
    const float v = in[i] * g;
    left[i] += v * gl;
    right[i] += v * gr;
  }
}

PLUGIN_DSP static void dsp_soft_clip(float* buf, uint16_t n, float drive)
{
  for (uint16_t i = 0; i < n; i++) {
    float x = buf[i] * drive;
    x = x < -3.0f ? -3.0f : x > 3.0f ? 3.0f : x;
    buf[i] = x * (27.0f + x * x) / (27.0f + 9.0f * x * x);  // tanh, rational
  }
}

PLUGIN_DSP static void dsp_to_int16(const float* left, const float* right, int16_t* l16, int16_t* r16, uint16_t n)
{
  for (uint16_t i = 0; i < n; i++) {
    float l = left[i] * 32767.0f, r = right[i] * 32767.0f;
    l = l < -32768.0f ? -32768.0f : l > 32767.0f ? 32767.0f : l;
    r = r < -32768.0f ? -32768.0f : r > 32767.0f ? 32767.0f : r;
    l16[i] = (int16_t)l;
    r16[i] = (int16_t)r;
  }
}

PLUGIN_CODE static float dsp_note_hz(float note)
{
  return 440.0f * powf(2.0f, (note - 69.0f) * (1.0f / 12.0f));
}

PLUGIN_CODE static float dsp_exp_range(float x, float lo, float hi)
{
  x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
  return lo * powf(hi / lo, x);
}

PLUGIN_CODE static float dsp_onepole_coef(float hz, float sample_rate)
{
  return 1.0f - expf(-6.2831853f * hz / sample_rate);
}

const mdt_dsp plugin_dsp = {
  MDT_DSP_VERSION,
  dsp_saw, dsp_pulse, dsp_triangle, dsp_sine, dsp_wavetable, dsp_white, dsp_pink,
  dsp_svf, dsp_onepole_lp, dsp_onepole_hp,
  dsp_env_times, dsp_env_gate, dsp_env_render,
  dsp_clear, dsp_multiply, dsp_add, dsp_gain_ramp, dsp_mix_pan, dsp_soft_clip, dsp_to_int16,
  dsp_note_hz, dsp_exp_range, dsp_onepole_coef,
};
#endif
