# Synth plugins in MDT: plan

Status (2026-12-01): API 4 (background, scratch extra frames, a fast memory block) and the first wrapped plugin, Rings (AMYboard's `modal_res`, `PLUGIN_PLAN_RINGS.md`). Before (2026-11-26): steps 1, 2 and 5 (two slots) done on the desktop, on the unified sequencer (`useq`), with the code of step 3; Teensy builds compile; the Pi not tried yet. See "Done" below. Multi-core rendering on the ports added to the plan 2026-11-26. Goal: synths as plugins compiled into MDT, selected at runtime into a few slots, each slot a full MDT instrument (sequencer, MIDI channel, mixer, sends, performance). Only the plugins in a slot use RAM; their code stays in flash, apart from a small shared DSP library in RAM1 for the hot inner loops.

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
  bool (*render)(void *inst, int16_t *left, int16_t *right, uint16_t frames);   // the audio thread; false: silent, buffers untouched
  const mdt_param *(*param)(uint8_t index);                // name, min, max, default, unit / value names
  void (*set_param)(void *inst, uint8_t index, int16_t value);
  int16_t (*get_param)(void *inst, uint8_t index);

  // optional voice parts (API 3, PER_VOICE_PLAN.md): all set, or max_parts = 0
  uint8_t max_parts;            // the polyphony
  uint8_t part_channels;        // scratch channels per part (1: mono voices)
  uint8_t (*begin)(void *inst, uint16_t frames);   // serial: k parts this block, 0: silent
  void (*part)(void *inst, uint8_t p, float *const *scratch, uint16_t frames);  // voice p only
  bool (*mix)(void *inst, float *const *const *scratch, uint8_t k,
              int16_t *left, int16_t *right, uint16_t frames);  // serial: parts 0..k-1 in order

  // API 4 (optional, additive; PLUGIN_PLAN_RINGS.md)
  uint8_t part_extra_frames;    // scratch frames a part may write beyond the block
  int (*background)(void *inst);   // loop(): preparation off the audio thread; nonzero: more pending
  size_t (*fast_size)(void);    // a second memory block (RAM2 on the Teensy), 0: none
  void *(*create_fast)(const mdt_host *host, void *mem, void *fast);  // create() with it
} mdt_plugin_desc;

typedef struct mdt_host {      // what MDT offers a plugin
  float sample_rate;           // 44100
  uint16_t block;              // AUDIO_BLOCK_SAMPLES (128)
  const mdt_dsp *dsp;          // the shared DSP library (RAM1 on the Teensy)
  float (*tempo)(void);        // BPM, for synced LFOs and delays
  void (*log)(const char *text);
} mdt_host;
```

Rules for plugins (checked in review and by the size check, step 7):
- All state in the instance (no static buffers, no writable globals): a plugin costs RAM only while a slot holds it, and two slots can run the same plugin.
- The host allocates the instance (`instance_size()`): PSRAM if there is any, else the RAM2 heap; a plugin that needs more than is free is refused with a message instead of running out of memory.
- `render()` runs in the audio interrupt (Teensy) or audio thread: no allocation, no SD, no blocking; it renders the whole block.
- Code `FLASHMEM` (macro `PLUGIN_CODE`), tables `PROGMEM` (`PLUGIN_TABLE`); hot loops call the shared DSP library (below) instead of carrying their own. Vendored third-party engines get it from the build: `pio_scripts/flashmem_libs.py` renames their objects' `.text.*` / `.rodata.*` sections to `.flashmem.*` / `.progmem.*` (Synth_AMYX, Synth_J6; 2026-12-01).
- Silence: `render()` returns false without touching the buffers when no voice sounds and its tails have decayed; the slot then transmits nothing (as Teensy Audio objects do) and the mixer skips it. Measured in the Linux build on an armv7 phone (Galaxy S III Neo, 2026-11-26): about 40 % of MDT's idle render time is engines rendering silence (LXR all voices and its FX bus, Trio/Analog with MIDI channel OFF, Dexed choruses, Braids); skipping it alone is worth up to ~1.7x at idle, as much as parallel rendering.
- Threading: `render()` may run on any core, at the same time as other slots' `render()` (see Multi-core rendering), but never at the same time as calls to its own instance (`note_on`, `control`, `set_param`, ...): the host guarantees that.
- API 4 (optional, 2026-12-01, `plugin_api.h`): `background(inst)` for expensive preparation off the audio thread (a resonator bank for another model), called from `loop()` (`plugins_loop()`: the Teensy, the ports' sketch thread; test aid `plugin bg S sync`: right after each event / `set_param()`, so a swap's block doesn't depend on `loop()`), never concurrently with itself, never around a plugin switch (a per-slot flag `plugin_select()` takes around the swap), concurrently with `render()` / the parts allowed (the plugin hands over through its atomics); `part_extra_frames` (the scratch stride grows by them, rounded to a cache line, the guards behind); `fast_size()` / `create_fast()`, a second zeroed block from `malloc()` (RAM2 on the Teensy, the instance itself in PSRAM). No instance count per plugin: a plugin whose state is all in its instance runs in any number of slots (Rings does; a plugin with globals, e.g. Plaits, would need copies). The slot status ends `bg=loop|sync silent=N` (blocks reported silent).
- API 5 (optional, 2026-12-26, `plugin_api.h`; `PLUGIN_PLAN_VSC.md` section 2, 5a without `value_name`): `pitch_bend(inst, bend)` (-8192..8191) and `channel_pressure(inst, value)` (0..127) of the slot's MIDI channel. `handlePitchBendDevice()` / `handleAfterTouchDevice()` route them to `ENGINE_PLUGIN` rows on that channel (`plugin_pitch_bend()`, `plugin_pressure()`: the audio update held off, `background()` after the call as for every event); older descriptors get nothing. The bend range is the plugin's. Test aids `plugin bend CH V`, `plugin pressure CH V` (as from MIDI). `plugin_amyx.cpp` maps them onto amyx (bend in semitones: an adapter-side `Bend` parameter, `AX_BEND`, or 2; pressure as a `D0` message to `midi()`), so the Resonator and Bazz follow the bend too. Not yet: J6 / OB (both engines have `setPitchBend()`), the sequencer's bend, `value_name`.
- API 6 (optional, 2026-12-27, `plugin_api.h`; `PLUGIN_PLAN_VSC.md` "Done: MT"): `status(inst)`, the plugin's status line ("MISSING: MELLOTRON/X.RAW", "loading"; "" none, its own copy). The Synth Plugins page shows it in the title row as it changes (unless a refused selection's message is there); `plugin S` ends with `status=TEXT` ("-": none). `plugin_amyx.cpp` fills it from amyx's v10 `status()` and implements amyx's host services on the SD card's `/VINTAGE` (files, shared refcounted blocks in `extmem_malloc` memory, runtime labels as MDT's value names), for plugins whose data are files (MT's tapes; later the ROM engines).
- Voice parts (API 3, optional; `PER_VOICE_PLAN.md`, the rules in `plugin_api.h`): a polyphonic plugin offers its block as `begin` (serial: shared state, the LFO and other per-sample values into block buffers, silence; returns k), `part(p)` per voice (only voice p's state and its scratch; any order, any core) and `mix` (the parts summed in order from 0.0f, then the shared chain). The slot then never calls `render()`; the scratch is the slot's (malloc: RAM2 on the Teensy), the instance memory 64-byte aligned (`MDT_PLUGIN_ALIGN`). API 2 descriptors leave the fields zero.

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

Loops written to vectorise on the Linux targets: contiguous float buffers, `restrict`, no aliasing between state and buffers. On armv7 GCC vectorises float code with NEON only with `-funsafe-math-optimizations` (NEON flushes denormals), and even then MDT's engine code yields almost no NEON (about 400 q-register instructions of 422k); its armv7 gain came from `-O3` plus scalar FMA/reassociation (render load 0.70/0.82 with xruns → 0.48/0.64, idle/playing). Kernels that matter get intrinsics (or xsimd) there.

Budget: about 8 KB of RAM1 for the library (to measure: step 3), inside one ITCM block if possible. The Teensy Audio library already has several of these as objects (`AudioSynthWaveformBandlimited`, `AudioFilterStateVariable`); their inner functions can be reused where they fit buffer-in/buffer-out calls.

Exceptions, when a plugin's own loop is hot and doesn't fit the kernels: a plugin may mark one function `PLUGIN_HOT` (RAM1 only when the plugin's flag is on in the build), with its size recorded in the plan so the RAM1 budget stays visible.

## Multi-core rendering (ports)

The general design is in `LINUX_BUILD_PLAN.md`, "Audio threads: measurements": the port's `update_all()` (`addon/teensyaudio/AudioStream.cpp`) sorts the update list by data flow, splits it into tasks (each instrument's subgraph up to its first shared mixer), renders the tasks on N-1 workers plus the audio thread, then the serial tail (send mixers, delays, reverb, master, compressor, output). It covers today's engines too and needs no MDT change for scheduling. A plugin slot is one more task in it. The Teensy keeps the single list and calls `render()` inline.

What the plugin rules add: they are the condition for a task to be safe. Two tasks run at the same time, so an engine must not write state shared with another instance or engine (writable globals, static buffers, shared scratch). Plugins guarantee it by rule (state only in the instance, checked by the size check, step 7); today's engines have to be audited for it before their chains run in parallel (Dexed: 4 instances at once, check that its globals are read-only tables; Synth_LXR: global state, see step 8; Teensy Audio objects with static scratch buffers).

- **Fork-join inside `update_all()`, not pipelining.** Workers render only inside the update window, while the audio thread holds the audio lock. Notes and parameters from core 0 (UI, MIDI) and from the sequencer timers on core 3 (which hold the lock too, `AUDIO_LOCK_ISR`) stay serialized against all rendering, as now: no event queue, no extra latency. Rendering a block ahead would need lock-free event FIFOs per slot and one more block of latency.
- **Block pool.** On the port `__disable_irq()` is the cross-core audio lock (`addon/arduino/include/Arduino.h`), held by the audio thread during the update: a worker calling `allocate()`/`release()` would spin until the update ends. The general design makes the pool and `ref_count` thread safe (atomics or per-thread caches). Until then a plugin slot can render into a buffer it owns, and its `update()` on the audio thread allocates, copies and transmits.
- **Which cores (Pi).** Core 2 runs display, touch and the hang monitor, core 3 the timer service (MCP poll at 1 kHz, sequencer timers); both are mostly polling. Either their loops gain a step "take a pending task", or display and timers share one core and a whole core renders. To measure: a task on core 2 must not wait behind a display transfer (the deadline is the block, 2.9 ms).
- **Linux hosts (desktop, armv7/aarch64 phones, Android).** Workers are threads with the audio thread's real-time class (under PipeWire's JACK the process callback runs SCHED_FIFO 83: workers the same, via `jack_client_create_thread` or pthread SCHED_FIFO), synchronised once per block or per period (a semaphore barrier costs microseconds; 10-30 µs per handoff estimated on a Cortex-A7). Pin them away from the CPU that takes the device IRQs (CPU0 on the S3; a first 5-minute test was inconclusive). Plugin instances and tables are allocated and touched at `create()`, not first in `render()`, so MDT's `mlockall()` covers them and the audio thread doesn't page-fault.
- **Measured** (`audioprof`, desktop, µs per 128-frame block, idle / light / playing; details in `LINUX_BUILD_PLAN.md`): all objects 137 / 202 / 282 (4.7 / 7.0 / 9.7 % of a block); Dexed 1-4 together 4.6 / 47 / 98; LXR drums 27 µs always (the largest single task, it renders all voices and its FX bus even when silent); the serial tail about 56-66. Parallel share 57 % idle, 66 % light, 76 % playing. On the S3 (4× Cortex-A7, Linux build, `-O3`): render load 0.45-0.52 of a 480-frame period idle, 0.62-0.67 light. Expected with 3-4 threads: about 1.5x idle (LXR limits it), 1.7-1.9x light, up to 2.2x playing; 2 threads 1.3-1.45x.
- **Silence first.** About 40 % of the idle time is engines rendering silence (LXR, Trio and Analog with their MIDI channels OFF, Dexed choruses, Braids); skipping it (the plugin rule on `render()`, and the same for today's engines in MDT) gives up to ~1.7x at idle, more than the threads. Splitting the largest tasks (LXR voices vs. FX, Dexed voices) is an MDT-side gain for the threads.
- **For plugins.** One light slot doesn't need a worker; several heavy slots (Faust/OWL patches, a second LXR) do, and then the slot's task should be short enough not to become the critical path (a plugin with many voices may want to split, later).

## Done (steps 1, 2, the code of 3)

First on the classic sequencer (MDT branch `plugin-slots`, 2026-11-04), then replayed onto `useq` (MDT branch `plugins`, 2026-11-26) the way stage 4 of `USEQ_REBASE_PLAN.md` integrated the LXR Drums. Flag `SYNTH_PLUGINS`: set in `port/app/mdt/mdt-sources.mk` for the ports, not in the Teensy environments (`teensy-build.sh -f "-D SYNTH_PLUGINS"` builds it).

- **Sources** `MicroDexed-touch/plugins/`: `plugin_api.h` (the ABI), `plugins.h/.cpp` (registry, slots, `AudioPluginSlot`, MIDI, mixer, test aid), `plugin_dsp.h/.cpp` (the shared kernels), `plugin_testsine.cpp`, `plugin_minisub.cpp`, `plugins_page.h` (the page, included at the end of `UI.cpp`).
- **API 2:** as above, with `MDT_PLUGIN_BLOCK` (128) and `mdt_param.values`; `render()` returns false when silent (the slot transmits nothing, the mixers skip it); the rules include the threading rule and allocation in `create()`. Parameter names have no spaces (saved by name).
- **Slots:** `NUM_PLUGIN_SLOTS 2` (step 5: slot 2 is instrument 69, MIDI channel 16, delay slots 39 / 40; two instances of one plugin and two different ones at once are tested; Teensy: about 160 bytes of RAM1 more than one slot). The instance from `extmem_malloc()` (PSRAM, else the heap), zeroed; one that doesn't fit is refused, the old plugin stays, `plugin_message` says why (on the page). The plugins' event calls run with the audio update held off (`AudioNoInterrupts()`, keeping a caller's). Switching: the new instance first, notes off, the swap held off, then `destroy()` and free.
- **Sequencer:** `USEQ_INS_PLUGIN` = 68 + slot (after LXR's 67; **201 + slot since 2026-12-31**, LXR 200, MIDI instruments 202 + slot: out of upstream's range, `PLUGIN_PLAN_VSC.md` "Upstream compatibility"), in `useq_ins_list` / `useq_ins_valid()`; `unified_seq_output.cpp` resolves the slot's channel and `MIDI_INST_PLUGIN` (21 + slot), so the sequencer plays the slot whatever its MIDI channel; names "PLUGIN 1" / "PL1"; the LIVE tab and `virtual_input` (controllers) open the Synth Plugins page on that slot.
- **MIDI:** per slot a channel (default 15, slot 2: 16; OMNI / OFF), rows 20 / 21 on the MIDI channels page, the OMNI and duplicate checks; all CCs on the slot's channel go to `control()`.
- **Mixer:** `MASTER_MIX_CH_PLUGIN`, `REVERB_MIX_CH_PLUGIN`, delay slots 37 / 38 (slot 2: 39 / 40), connected by `plugins_setup()` as `lxrdrums_setup()`; the curves of the LXR Drums. The volume is on the Synth Plugins page; no strip on the mixer page yet.
- **Page** "Synth Plugins" (main menu after LXR Drums, id 18; `COND_synth_plugins`: the same ids without the flag): SLOT, PLUGIN (turning switches), MIDI CH, PLAY (long push: C4), REVERB, DELAY 1 / 2, VOLUME, then an editor per parameter (named values as fields, numbers as bars). Editors are named `FLASHMEM` functions (lambdas would be RAM1 code).
- **plugins.json** with the performance: `{"slots":[{"plugin":"MiniSub","midi":15,"volume":100,"reverb":0,"delay1":0,"delay2":0,"params":{"Cutoff":80,...}}]}`; loading switches the slots (a name not in the build: empty, with a message); unknown parameter names skipped, missing ones at their defaults; no file: all empty.
- **DSP library:** polyBLEP saw and pulse, triangle, sine (a polynomial: no table), wavetable (int16, linear), white and pink noise, TPT SVF (LP / BP / HP, coefficient ramped over the block), one-pole LP / HP, ADSR / AD, clear, multiply, add, gain ramp, equal-power pan, soft clip, saturating int16 output; note -> Hz, exponential ranges. Float throughout, `render()` writes int16.
- **Plugins:** TestSine (the last note, AR; 4 parameters) and MiniSub (ours: 8 voices, 2 oscillators SAW / SQUARE / TRI / SINE with detune and PW, noise, SVF with envelope, key tracking and the mod wheel, filter and amp ADSR, velocity; CC 1, 7, 64, 120, 123; 22 parameters; instance about 3.3 KB).
- **Test aid:** control command `plugin` (`plugins_command()`, from `host/core/hostcontrol.cpp` and `app/mdt/kernel.cpp`; parsed without `sscanf()`): `list`, `S`, `select S NAME|none`, `get / set S P [V]`, `param S NAME V`, `params S`, `note S N V`, `midi CH N V`, `peak S` (peak and brightness since the last read), `meter S`, `channel / volume / sends`, `save / load PERF`, `track T [S]` (a unified sequencer track plays the slot), `message`. `tests/host/plugins.sim` passes on `useq`: empty slot silent, TestSine's level, the MIDI channel, MiniSub's filter and voices, the reverb send, `plugins.json`, sequencer tracks playing the slot, switching while it plays, the page.
- **Teensy (step 3, first numbers, 2026-11-26; Teensy builds without LXR_DRUMS):** with `SYNTH_PLUGINS`, RAM1 code +3.5 KB (the DSP kernels about 2 KB, `AudioPluginSlot::update()`, the larger mixers' instantiations), RAM1 data +0.3 KB (the DSP table, a switch table), flash code +12.7 KB. The psram-capacitive build without plugins ends 200 bytes below a 32 KB ITCM boundary, so the plugins cost a whole block of padding there: 76.8 KB free for the stack instead of 113.9 KB (progmem-capacitive: 98.2 KB instead of 102.5 KB). Step 3's measurement (the library in flash against RAM1) decides; with the library in flash the psram build would stay inside its block.
- **Bug fix on the way:** the MIDI channels page hung when turning past the last present row (without LXR_DRUMS: rows 18 / 19 absent); its own commit.

Not done yet: a strip on the mixer page; controller mappings of the parameters (My Kontrol, Jam strips); the refusal when memory is short is untested on hardware; a custom draw function per plugin; the CPU measurements of step 3 (Teensy hardware) and step 4 (Pi).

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
6. **Parallel slots on the Pi** (see Multi-core rendering; with or after the general scheduler of `LINUX_BUILD_PLAN.md`): slots as tasks, worker steps on cores 2 and 3 (or one freed core). Test: a `.sim` on the desktop comparing the output with and without workers (must be identical), then CPU per core on the Pi (`stats`) with two heavy slots.
7. **Size check:** a script over the Teensy map file that lists each plugin's `.data`/`.bss` (must be 0: state in the instance) and its RAM1 code (only `PLUGIN_HOT`).
8. **Existing synths as plugins (optional):** Braids, MicroSynth, TRIO and ANALOG are allocated statically today; as plugins they would use RAM only when selected, and on the ports they could render on other cores (step 6). Each needs its state in an instance. Synth_LXR would need its global state (`voiceSlots`, `activeParameters`, `fxBus`, the 64 KB FX buffer) moved into a context across the imported OpenElixir-02 sources: large, and only worth it if two LXR instances or the RAM back are wanted.

## Open questions

- Upstream: does the MDT maintainer want a plugin API? The slots overlap with how instruments are added today (TRIO, ANALOG: each its own code paths in the sequencer, UI and storage); the plugin slot could become the way to add the next ones.
- Float or int16 in the API: float is the natural format for the M7's FPU and the Pi, int16 is what Teensy Audio passes; `render()` writing int16 keeps the slot object simple, the library works in float internally.
- Polyphony and voice allocation: in the plugin (as now) or a shared voice allocator in the library.
- Which plugins first after the example: candidates with compatible licences (MIT/GPL-3 compatible).

## Plugin sources

Evaluations of existing synth code as plugins, one file each (`PLUGIN_PLAN_<SOURCE>.md`):
- `PLUGIN_PLAN_OWL.md`: Rebel Technology OWL patches (OWL Genius): usable as DSP source; Faust with our own architecture file is the best path; OWL C++ patches through a shim; licence to clarify (GPL-2 vs MDT's GPL-3).
- `PLUGIN_PLAN_PLAITS.md`: Mutable Instruments Plaits (MIT) and its ports: the original eurorack Plaits 1.2 DSP plus 15 stmlib files as `third-party/Synth_Plaits` is the best base (none of the ports is better); natively at 44.1 kHz, about 25 KB per voice, about 9x a Braids voice's CPU.
- `PLUGIN_PLAN_RINGS.md`: AMYboard's amyx_dsp plugins (MIT) through one adapter: Rings (`modal_res`, already split into voice parts) first, then Plaits (`macro_osc`); vendored staged copies in `third-party/Synth_AMYX`; MDT API 4 additions (background, scratch extra frames, fast memory). **Rings done 2026-12-01** (the plugin `Resonator`, `plugins/plugin_amyx.cpp`); re-synced 2026-12-11 from the public amyx repo (github.com/hjanetzek/amyx, API v8, modal_res 1.2.1).
- `PLUGIN_PLAN_BAZZ.md`: amyx-bazzline's `bazz_voice` (one LXRXXL BAZZLINE bass voice, DB-01 style) as the plugin `Bazz` through the amyx adapter. **Private builds only:** its voice is LXR02 Open-Source code, **non-commercial**, which conflicts with GPL-3 distribution, so binaries built with it (`MDT_BAZZ_DIR`) must not be distributed, released or packaged; nothing of it is in this repository (compiled from a local amyx-bazzline checkout), CI and packaging refuse it (`ci/no-bazz.sh`). Done 2026-12-11 (host, Android, Circle; never the Teensy).
- `PLUGIN_PLAN_PICOVINTAGE.md`: PicoVintageSynthCollection (GPL-3, 14 RP2350 engines): J6 (Juno-60), YC (organ) and VS (Prophet VS) first (J6 done: the plugin `J6`); six need no ROM, the five ROM instruments only on the ports with user-supplied ROMs.
The sources evaluated are clones in `plugins/` (untracked).
