/*
   MicroDexed-touch: the synth plugin API (SYNTH_PLUGINS, see plugins.h).

   A plugin is a synth compiled into MDT and described by an mdt_plugin_desc
   (a C ABI; C++ plugins welcome behind it). MDT selects plugins at runtime
   into slots (NUM_PLUGIN_SLOTS); each slot is a full MDT instrument
   (sequencer instrument, MIDI channel, mixer channel, reverb and delay sends,
   saved with the performance).

   Rules for plugins:
   - All state in the instance (no static buffers, no writable globals): a
     plugin costs RAM only while a slot holds it, and two slots can run the
     same plugin. MDT allocates the instance (instance_size() bytes: PSRAM if
     there is any, else the heap) and refuses a plugin that doesn't fit.
   - render() runs in the audio interrupt (Teensy) or the audio thread: no
     allocation, no SD, no blocking; it writes the whole block, or returns
     false without touching the buffers when it is silent (no voice sounds,
     its tails have decayed): the slot then transmits nothing and the mixers
     skip it.
   - render() may run on any core, at the same time as other slots'
     render() (multi-core rendering on the ports, port/PLUGIN_PLAN.md), but
     never at the same time as calls to its own instance: note_on(),
     note_off(), control() and set_param() run in the UI thread or the
     sequencer's timer, with the audio update held off.
   - Allocate and touch everything in create() (the instance, tables): not
     first in render() (a page fault there on the Linux ports).
   - Code PLUGIN_CODE (flash on the Teensy), const tables PLUGIN_TABLE
     (flash); the per-sample loops call the shared DSP library (host->dsp,
     plugin_dsp.h, in RAM1 on the Teensy) instead of carrying their own. A
     plugin whose own loop is hot may mark one function PLUGIN_HOT (RAM1).
*/
#ifndef PLUGIN_API_H_
#define PLUGIN_API_H_

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <Arduino.h>  // FLASHMEM, PROGMEM, FASTRUN (empty off the Teensy)

#define MDT_PLUGIN_API 2  // 2: render() returns false when silent
#define MDT_PLUGIN_BLOCK 128  // the most frames of a render() (buffers in the instance)

// code placement (Teensy 4.1: code runs from RAM1 unless FLASHMEM; const
// data without PROGMEM lands in RAM1 too). The ports define the Teensy
// attributes empty: there everything runs from RAM.
#define PLUGIN_CODE FLASHMEM   // a plugin's code: flash, through the cache
#define PLUGIN_TABLE PROGMEM   // a plugin's const tables: flash
#define PLUGIN_DSP FASTRUN     // the shared DSP library (plugin_dsp.cpp): RAM1
#define PLUGIN_HOT FASTRUN     // a plugin's own hot loop: RAM1 (record its size in PLUGIN_PLAN.md)

#ifdef __cplusplus
extern "C" {
#endif

// a parameter: integer values min..max (shown, edited, saved by name)
typedef struct mdt_param {
  const char *name;            // up to 10 characters, unique in the plugin
  int16_t min, max, def;
  const char *unit;            // "", "%", "ms", "Hz", "st", "ct" ... (NULL: none)
  const char *const *values;   // names of min..max (up to 6 characters), NULL: numbers
} mdt_param;

struct mdt_dsp;

// what MDT offers a plugin
typedef struct mdt_host {
  float sample_rate;            // the audio library's AUDIO_SAMPLE_RATE_EXACT
  uint16_t block;               // AUDIO_BLOCK_SAMPLES (128, or 64): the frames of each render()
  const struct mdt_dsp *dsp;    // the shared DSP library (plugin_dsp.h)
  float (*tempo)(void);         // the sequencer's BPM, for synced LFOs and delays
  void (*log)(const char *text);
} mdt_host;

typedef struct mdt_plugin_desc {
  uint16_t api;                 // MDT_PLUGIN_API
  const char *name;             // shown and saved ("MiniSub"), up to 8 characters
  uint8_t num_params;
  size_t (*instance_size)(void);                       // for the memory check before create()
  void *(*create)(const mdt_host *host, void *mem);    // mem: instance_size() bytes; the parameters at their defaults
  void (*destroy)(void *inst);                         // the memory is MDT's (freed after this)
  void (*note_on)(void *inst, uint8_t note, uint8_t velocity);  // velocity 1..127
  void (*note_off)(void *inst, uint8_t note);
  void (*control)(void *inst, uint8_t cc, uint8_t value);       // CC 1, 7, 10, 64, 120, 123 ...
  bool (*render)(void *inst, int16_t *left, int16_t *right, uint16_t frames);  // the audio thread; false: silent, buffers untouched
  const mdt_param *(*param)(uint8_t index);
  void (*set_param)(void *inst, uint8_t index, int16_t value);  // value within min..max
  int16_t (*get_param)(void *inst, uint8_t index);
} mdt_plugin_desc;

#ifdef __cplusplus
}
#endif

#endif
