# Synth plugins in MDT: plan

Status (2026-11-04): planned. Goal: synths as plugins compiled into MDT, selected at runtime into a few slots, each slot a full MDT instrument (sequencer, MIDI channel, mixer, sends, performance). Only the plugins in a slot use RAM; their code stays in flash, apart from a small shared DSP library in RAM1 for the hot inner loops.

Like all features, this goes in MDT (`MicroDexed-touch/`), Teensy-compatible, behind a `config.h` flag (`SYNTH_PLUGINS`); the ports need nothing new.

## Constraints (Teensy 4.1, measured with LXR_DRUMS on)

| | psram build | progmem build |
|---|---|---|
| RAM1 free for the stack (ITCM code + DTCM data share 512 KB) | 26 KB | 18 KB |
| RAM2 heap free (`malloc`) | 212 KB | 166 KB |
| PSRAM (`extmem_malloc`) | several MB | none |
| Flash free | ~6 MB | ~3 MB |

- Code runs from RAM1 (ITCM) unless marked `FLASHMEM`; ITCM is allocated in 32 KB blocks, so crossing a block boundary costs up to 32 KB at once (the LXR FX bus hit this: 7.5 KB of code cost 28 KB of padding).
- RAM2 and PSRAM are mapped no-execute (MPU); ITCM is read-only after boot. Code can't be loaded at runtime, which is why plugins are compiled in.
- The Cortex-M7 has no MMU, only an MPU. Not needed: compiled-in code sits at link-time addresses, and instance data is reached through the instance pointer, so several plugins (or several instances of one) run at the same time.
- Const tables without `PROGMEM` land in RAM1 (the LXR's wavetables and menu tables had to be moved).
- Flash code runs through the 32 KB instruction cache: fine for setup, parameter and per-block code; per-sample loops of several plugins at once can thrash it.

The Pi, the desktop and Android have none of these limits (the code runs from RAM, memory is plentiful); the same placement macros are empty there.

## The plugin API

A C ABI (C++ plugins welcome behind it), passing the instance everywhere:

```c
typedef struct mdt_plugin_desc {
  uint16_t api;                 // MDT_PLUGIN_API
  const char *name;             // shown and saved ("MiniSub")
  uint8_t num_params;
  size_t (*instance_size)(void);           // for the memory check before create
  void *(*create)(const mdt_host *host, void *mem);   // mem: instance_size() bytes, from the host
  void (*destroy)(void *inst);
  void (*note_on)(void *inst, uint8_t note, uint8_t velocity);
  void (*note_off)(void *inst, uint8_t note);
  void (*control)(void *inst, uint8_t cc, uint8_t value);   // CC 1, 7, 10, 64 ...; pitch bend as its own call later
  void (*render)(void *inst, int16_t *left, int16_t *right, uint16_t frames);   // the audio thread
  const mdt_param *(*param)(uint8_t index);                // name, min, max, default, unit / value names
  void (*set_param)(void *inst, uint8_t index, int16_t value);
  int16_t (*get_param)(void *inst, uint8_t index);
} mdt_plugin_desc;

typedef struct mdt_host {      // what MDT offers a plugin
  float sample_rate;           // 44100
  uint16_t block;              // AUDIO_BLOCK_SAMPLES (128)
  const mdt_dsp *dsp;          // the shared DSP library (RAM1 on the Teensy)
  float (*tempo)(void);        // BPM, for synced LFOs and delays
  void (*log)(const char *text);
} mdt_host;
```

Rules for plugins (checked in review and by the size check, step 6):
- All state in the instance (no static buffers, no writable globals): a plugin costs RAM only while a slot holds it, and two slots can run the same plugin.
- The host allocates the instance (`instance_size()`): PSRAM if there is any, else the RAM2 heap; a plugin that needs more than is free is refused with a message instead of running out of memory.
- `render()` runs in the audio interrupt (Teensy) or audio thread: no allocation, no SD, no blocking; it renders the whole block.
- Code `FLASHMEM` (macro `PLUGIN_CODE`), tables `PROGMEM` (`PLUGIN_TABLE`); hot loops call the shared DSP library (below) instead of carrying their own.

## Code placement: shared hot functions in RAM1

The per-sample work of most synths is a small set of kernels. They go into one shared library in RAM1, used by all plugins; the plugins' own code (note handling, parameters, voice allocation, per-block control) stays in flash, where cache misses cost little because it runs once per block.

`plugin_dsp.h/.cpp` (MDT), `FASTRUN` on the Teensy, a table of functions in `mdt_host.dsp` so plugins don't link against RAM1 addresses directly (and a later runtime-loaded plugin could use the same table):

| Kernel | Per block | Notes |
|---|---|---|
| oscillators: band-limited saw, square/PWM (polyBLEP), triangle, sine (table) | fill a buffer from phase and increment | phase accumulators in the caller's state |
| wavetable read with interpolation | table, phase, increment | tables stay in flash (`PROGMEM`): reads go through the data cache |
| noise (white, pink) | | the seed in the caller's state |
| state variable filter (LP/BP/HP), one-pole LP/HP | with cutoff and resonance per block or per sample (modulation buffer) | float, the M7's FPU |
| ADSR and AD envelopes | render the envelope as a buffer | |
| gain/pan/mix: buffer × gain ramp, add into the stereo mix, saturate to int16 | | the last step of every `render()` |
| soft clip / waveshaper | | |

Budget: about 8 KB of RAM1 for the library (to measure: step 3), inside one ITCM block if possible. The Teensy Audio library already has several of these as objects (`AudioSynthWaveformBandlimited`, `AudioFilterStateVariable`); their inner functions can be reused where they fit buffer-in/buffer-out calls.

Exceptions, when a plugin's own loop is hot and doesn't fit the kernels: a plugin may mark one function `PLUGIN_HOT` (RAM1 only when the plugin's flag is on in the build), with its size recorded in the plan so the RAM1 budget stays visible.

## MDT side

- **Slots:** `NUM_PLUGIN_SLOTS` (start: 1, then 2). Each slot: the instance pointer and its plugin, an `AudioPluginSlot` object (AudioStream, 2 outputs) that calls `render()` (silence while empty), a MIDI channel, a master mixer channel and reverb/delay sends (as the synthesized drums), a volume on the mixer page.
- **Registry:** a table in flash of the compiled-in plugins (each with its flag), so builds can leave plugins out.
- **Sequencer:** instrument numbers for the slots after the synthesized drums (11, 12), dispatched like TRIO, ANALOG and 10.
- **Switching** (UI thread): notes off, `AudioNoInterrupts()`, swap the slot's pointer, `AudioInterrupts()`, `destroy()` and free the old instance, then the new plugin's parameters.
- **UI:** a Plugins page: the slot, the plugin (turning switches, as KIT on the Synth Drums page), then a generic editor per parameter from `param()` (like the Synth Drums page builds its editors from the LXR's tables). Later: a plugin may provide a custom draw function.
- **Performance:** `plugins.json`: per slot the plugin's name and its parameter values (by name, so a plugin's parameter list can grow); loading switches the slots.
- **MIDI channels page:** a row per slot.

## Steps

1. **API and one slot, desktop first.** The descriptor, the registry, slot 1 as instrument 11 with MIDI channel, mixer channel and sends, switching, the generic page, `plugins.json`. A trivial test plugin (a sine with an envelope). Test: `.sim` with a control command `plugin` (slot, plugin, params, a note, the output peak), as `drums` for the synthesized drums.
2. **The shared DSP library**, then a real example plugin on it: a small subtractive synth (2 oscillators, SVF, 2 envelopes, 8 voices) of our own (no licence questions).
3. **Teensy placement:** plugins `FLASHMEM`, the library `FASTRUN`; teensy-build.sh for both environments; record RAM1, RAM2 and flash per plugin and for the library. CPU on the Teensy hardware (`AudioProcessorUsage()`): the example plugin with the library in RAM1 against all in flash (the measurement that decides how much goes in RAM1).
4. **Pi** with the real hardware: CPU, switching while the sequencer runs.
5. **Second slot.** Two instances of the same plugin and two different ones at once; RAM check on the Teensy.
6. **Size check:** a script over the Teensy map file that lists each plugin's `.data`/`.bss` (must be 0: state in the instance) and its RAM1 code (only `PLUGIN_HOT`).
7. **Existing synths as plugins (optional):** Braids, MicroSynth, TRIO and ANALOG are allocated statically today; as plugins they would use RAM only when selected. Each needs its state in an instance. Synth_LXR would need its global state (`voiceSlots`, `activeParameters`, `fxBus`, the 64 KB FX buffer) moved into a context across the imported OpenElixir-02 sources: large, and only worth it if two LXR instances or the RAM back are wanted.

## Open questions

- Upstream: does the MDT maintainer want a plugin API? The slots overlap with how instruments are added today (TRIO, ANALOG: each its own code paths in the sequencer, UI and storage); the plugin slot could become the way to add the next ones.
- Float or int16 in the API: float is the natural format for the M7's FPU and the Pi, int16 is what Teensy Audio passes; `render()` writing int16 keeps the slot object simple, the library works in float internally.
- Polyphony and voice allocation: in the plugin (as now) or a shared voice allocator in the library.
- Which plugins first after the example: candidates with compatible licences (MIT/GPL-3 compatible).

## Plugin sources

Evaluations of existing synth code as plugins, one file each (`PLUGIN_PLAN_<SOURCE>.md`):
- `PLUGIN_PLAN_OWL.md`: Rebel Technology OWL patches (OWL Genius): usable as DSP source; Faust with our own architecture file is the best path; OWL C++ patches through a shim; licence to clarify (GPL-2 vs MDT's GPL-3).
