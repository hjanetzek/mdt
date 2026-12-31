# PicoFaceSM (the `sm` plugin's engine)

The divide-down string ensemble engine of Michi71's PicoVintageSynthCollection,
`instruments/PicoFaceSM`: only the engine (`include/solina/`, `src/solina/`) and its controller
table (`include/sm_cc_map.h`), not the RP2350 firmware around it (controller, MIDI front end,
bridge, IPC).

- Source: https://github.com/Michi71/PicoVintageSynthCollection, commit
  523cf0d3807b00a039381f55cfd3e8a229b8ca28 (v1.26.1; the engine is identical at 26260b2).
- Licence: GPL-3.0-or-later (`LICENSE`, the collection's; every file has its SPDX line). The DSP
  models follow Jean-Pierre Cimalando's string-machine (Boost Software License 1.0, compatible).

## Changes

Marked at the line: `MDT:` taken over from upstream MicroDexed-touch's VintageSynthCollection copy
(`VintageSynthCollection/upstream/PicoFaceSM`), `amyx:` made here.

- `MDT:` `solina_keyboard.h/.cpp`: `activeKeys()` and `setMaxKeys(n)` (at most n keys sound;
  past it a new key takes the furthest-decayed releasing key's gate, else the oldest one's),
  `solina.h`: `activeVoices()`, `voiceCapacity()`, `setVoiceLimit()`: VSC's accessors and key
  limit (the plugin's Keys parameter and its silence test). Not taken: VSC's `vsc_ftoa`
  (integration: the plugin formats its own values).
- `amyx:` `solina_dsp.h`, `solina_ensemble.cpp`: `SolinaSineTable` is a constant table (the
  values the original's `init()` computed with `sinf`, bit for bit), not a writable static
  filled on first use (`tab_` / `inited_`): one image runs several instances.
- `amyx:` `solina_ensemble.h/.cpp`, `solina.h/.cpp`: the ensemble's three delay lines are no longer
  an array in the object sized for 48 kHz (the original cut them to it above 48 kHz):
  `Solina(sampleRate, ensembleMem)` takes the init rate and the caller's memory
  (`Solina::memFloats(rate)` floats), so the lines fit any rate. Everything else already followed
  `setSampleRate()`; same output at 44.1 and 48 kHz.
- `amyx:` denormals: `solinaFlush()` and a `flush()` on every filter (one-poles, biquads, DC
  blockers, the phaser's all-passes), called once per 16-frame block from `renderBlock()`; a
  released bass envelope below the gate's threshold is set to zero. The states of a keyboard
  group no key plays, and every tail, decayed into the denormal range (the original's output
  held 72k denormal samples in a 6 s test); now the output differs from the original's by at
  most 2e-21.
- `amyx:` `Solina::setPitchBendSemitones()` (+-12; amyx passes semitones, `setPitchBend()` has
  14-bit steps and a fixed +-2 range).
