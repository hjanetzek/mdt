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
   - The instance memory is aligned to MDT_PLUGIN_ALIGN (64) bytes: a plugin
     may align its voices to cache lines (alignas(64)).

   Voice parts (optional, API 3; port/PER_VOICE_PLAN.md): a polyphonic plugin
   may offer its block in three steps, so the ports can render its voices on
   several cores. max_parts > 0 and begin, part, mix all set; else render()
   only (all zero: API 2 descriptors are unchanged).
   - One code path: for a plugin with parts, the slot never calls render()
     (NULL, or the whole block in one call, for comparison: the test aid
     "plugin split S off"). Each block it calls begin(), then part(p) for
     p = 0..k-1, then mix().
     On the Teensy and with one thread the parts run in that order, on the
     ports in any order and concurrently; the output is the same.
   - begin() (serial, after the block's events) does everything shared and
     stateful: voice planning, arpeggiator steps (as voice start / stop
     samples, or k = 1), glide targets, silence, and every per-sample value
     the voices read (LFO, pitch bend: into read-only block buffers in the
     instance). It returns k <= max_parts parts to render, 0: silent (mix()
     isn't called, nothing transmitted).
   - Part p is voice slot p (a fixed order). part() reads what begin() wrote,
     the parameters and part p's own state; it writes only part p's state and
     its scratch: scratch[c][0..frames) for c < part_channels (the slot's
     memory, not cleared between blocks: write every frame). Per-voice
     stages belong in the part (filter, VCA, the voice's noise). With k = 1
     part 0 runs alone and may do everything (the inline case, e.g. while an
     arpeggiator starts notes within the block).
   - Nothing two parts write is shared: no shared random state, scratch
     buffer or static cache in DSP helpers (a wavetable's "last index",
     static locals in oscillator code); each voice its own noise state.
     Voice allocation only in note_on(), note_off() and begin().
   - mix() (serial) sums parts 0..k-1 in that order into an accumulator that
     starts at 0.0f, then everything on the sum (HPF, chorus, hiss, DC
     blocker, limiter, master), into int16; false: silent.
   - Floating point: the same code on every thread and the mix in a fixed
     order give identical output for any thread count without strict FP.
     Strict FP (-ffp-contract=off) only where a plugin must equal another
     build bit for bit (the Teensy = a port, or the engine's upstream).
   - No deadline in the plugin's sight: every part always completes.
   - part_extra_frames (API 4): a part may write frames + part_extra_frames
     frames per channel (a chunked plugin completing a chunk past the block);
     the slot's guards then stay behind them.

   API 4 additions (optional, zero / NULL: not used; additive, older
   descriptors load unchanged):
   - background(inst): expensive preparation off the audio thread (a
     resonator bank reconfigured for another model), handed to render() /
     begin() through the plugin's own atomics, which swap to it at a block
     boundary. MDT calls it from loop() (the Teensy, the ports' sketch
     thread; test aid "plugin bg S sync": right after each event or
     set_param() in the caller's thread), never concurrently with itself,
     never around create() / destroy() (a plugin switch waits for a running
     call); it MAY run concurrently with render(), begin(), part(), mix() and
     the event calls. It returns nonzero while more work is pending (MDT
     calls it again), 0 when idle (cheap: called on every loop()).
   - fast_size() / create_fast(): a second, small memory block for hot state
     (RAM2 on the Teensy, where the instance itself goes to PSRAM; the heap
     on the ports), zeroed, aligned like the instance. When fast_size()
     returns nonzero, MDT calls create_fast() instead of create().

   API 5 additions (optional, NULL: not used; additive, older descriptors
   load unchanged):
   - pitch_bend(inst, bend): the MIDI pitch bend of the slot's channel,
     -8192..8191 (0: centre). The bend range is the plugin's (a parameter,
     or the engine's own). Like note_on(): the UI thread or the sequencer's
     timer, with the audio update held off; for voice parts it goes through
     begin() into a block value, as the LFO.
   - channel_pressure(inst, value): the MIDI channel pressure (aftertouch) of
     the slot's channel, 0..127, the same way.

   API 6 addition (optional, NULL: not used; additive):
   - status(inst): one line for the user ("MISSING: MELLOTRON/X.RAW",
     "loading"; "" none), the plugin's copy: the Synth Plugins page and the
     slot status show it. Any thread but the audio one; the plugin changes
     it from background() or create() (a torn read shows a mixed line at
     worst, never a crash: the buffer stays).
*/
#ifndef PLUGIN_API_H_
#define PLUGIN_API_H_

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <Arduino.h>  // FLASHMEM, PROGMEM, FASTRUN (empty off the Teensy)

#define MDT_PLUGIN_API 6  // 2: render() returns false when silent; 3: optional voice parts;
                          // 4: background(), part_extra_frames, a fast memory block;
                          // 5: pitch_bend(), channel_pressure(); 6: status()
#define MDT_PLUGIN_API_MIN 2  // the oldest API MDT loads (APIs 3 to 6 only added fields)
#define MDT_PLUGIN_BLOCK 128  // the most frames of a render() (buffers in the instance)
#define MDT_PLUGIN_ALIGN 64   // the instance memory's alignment (a cache line)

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

  // optional voice parts (API 3, see above): all set, or max_parts = 0
  uint8_t max_parts;            // the polyphony
  uint8_t part_channels;        // scratch channels per part (1: mono voices)
  uint8_t (*begin)(void *inst, uint16_t frames);  // serial: k parts this block, 0: silent
  void (*part)(void *inst, uint8_t p, float *const *scratch, uint16_t frames);  // part p into scratch[0..part_channels)
  bool (*mix)(void *inst, float *const *const *scratch, uint8_t k,
              int16_t *left, int16_t *right, uint16_t frames);  // serial: scratch[p][c], sums parts 0..k-1; false: silent

  // API 4 (see above): all optional
  uint8_t part_extra_frames;    // scratch frames per channel a part may write beyond the block
  int (*background)(void *inst);  // loop(): preparation off the audio thread; nonzero: more pending
  size_t (*fast_size)(void);    // a second memory block (RAM2 on the Teensy), 0: none
  void *(*create_fast)(const mdt_host *host, void *mem, void *fast);  // create() with it

  // API 5 (see above): both optional
  void (*pitch_bend)(void *inst, int16_t bend);         // -8192..8191, 0: centre
  void (*channel_pressure)(void *inst, uint8_t value);  // 0..127

  // API 6 (see above): optional
  const char *(*status)(void *inst);  // the plugin's status line, "" none
} mdt_plugin_desc;

#ifdef __cplusplus
}
#endif

#endif
