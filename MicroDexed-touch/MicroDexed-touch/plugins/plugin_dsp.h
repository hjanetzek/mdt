/*
   MicroDexed-touch: the shared DSP library of the synth plugins
   (SYNTH_PLUGINS, plugin_api.h): the per-sample kernels most synths need,
   once for all plugins, in RAM1 on the Teensy (PLUGIN_DSP). Plugins reach
   it through host->dsp, a table of functions, so they don't link against
   RAM1 addresses.

   Buffers are float (the M7's FPU), the length is the block (n frames, any
   n); a kernel's state lives in the caller's instance (the structs below).
   Phases run 0..1, increments are frequency / sample rate.
*/
#ifndef PLUGIN_DSP_H_
#define PLUGIN_DSP_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { MDT_SVF_LP, MDT_SVF_BP, MDT_SVF_HP };

// state variable filter (TPT, Simper): cutoff and resonance per block, the
// coefficient moves linearly over the block from the last one
typedef struct mdt_svf {
  float ic1, ic2;   // the integrators
  float g;          // the last block's coefficient (0: none yet)
} mdt_svf;

// ADSR (or AD: sustain 0, gate off at once); times as rates per sample
typedef struct mdt_env {
  float level;
  float attack, decay, release;  // per sample increments (env_times() sets them)
  float sustain;                 // 0..1
  uint8_t stage;                 // MDT_ENV_*
} mdt_env;
enum { MDT_ENV_IDLE, MDT_ENV_ATTACK, MDT_ENV_DECAY, MDT_ENV_SUSTAIN, MDT_ENV_RELEASE };

typedef struct mdt_pink {
  uint32_t seed;
  float b0, b1, b2;
} mdt_pink;

typedef struct mdt_dsp {
  uint16_t version;  // MDT_DSP_VERSION

  // oscillators: write n samples (-1..1), advance *phase by inc each
  void (*saw)(float *out, uint16_t n, float *phase, float inc);                  // polyBLEP
  void (*pulse)(float *out, uint16_t n, float *phase, float inc, float width);   // polyBLEP, width 0..1
  void (*triangle)(float *out, uint16_t n, float *phase, float inc);
  void (*sine)(float *out, uint16_t n, float *phase, float inc);                 // polynomial
  // a wavetable (int16, 1 << bits entries, may be PLUGIN_TABLE), linear interpolation
  void (*wavetable)(float *out, uint16_t n, const int16_t *table, uint8_t bits, float *phase, float inc);
  void (*white)(float *out, uint16_t n, uint32_t *seed);
  void (*pink)(float *out, uint16_t n, mdt_pink *state);

  // filters, in place (out may be in)
  void (*svf)(mdt_svf *state, const float *in, float *out, uint16_t n, uint8_t mode,
              float cutoff_hz, float resonance, float sample_rate);              // resonance 0..1
  void (*onepole_lp)(float *state, const float *in, float *out, uint16_t n, float coef);  // coef: onepole_coef()
  void (*onepole_hp)(float *state, const float *in, float *out, uint16_t n, float coef);

  // envelopes: render n levels (0..1); gate on: from the current level
  void (*env_times)(mdt_env *env, float attack_ms, float decay_ms, float sustain, float release_ms,
                    float sample_rate);
  void (*env_gate)(mdt_env *env, uint8_t on);
  void (*env_render)(mdt_env *env, float *out, uint16_t n);  // out may be NULL (only advance)

  // gain, mix, output
  void (*clear)(float *buf, uint16_t n);
  void (*multiply)(float *buf, const float *mod, uint16_t n);                   // buf *= mod
  void (*add)(float *buf, const float *in, uint16_t n, float gain);            // buf += in * gain
  void (*gain_ramp)(float *buf, uint16_t n, float from, float to);
  // add mono in into the stereo mix with a gain ramp and a pan (-1..1, equal power)
  void (*mix_pan)(const float *in, float *left, float *right, uint16_t n, float from, float to, float pan);
  void (*soft_clip)(float *buf, uint16_t n, float drive);                     // drive 1: unity slope
  void (*to_int16)(const float *left, const float *right, int16_t *l16, int16_t *r16, uint16_t n);  // saturating, 1.0 full scale

  // helpers (control rate)
  float (*note_hz)(float note);                    // MIDI note (fractional) to Hz
  float (*exp_range)(float x, float lo, float hi); // x 0..1 to lo..hi, exponential
  float (*onepole_coef)(float hz, float sample_rate);
} mdt_dsp;

#define MDT_DSP_VERSION 1

extern const mdt_dsp plugin_dsp;  // the library (plugin_dsp.cpp)

#ifdef __cplusplus
}
#endif

#endif
