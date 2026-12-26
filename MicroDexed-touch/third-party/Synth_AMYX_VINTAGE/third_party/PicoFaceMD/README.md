# PicoFaceMD (the `md` plugin's engine)

The monophonic three-oscillator ladder-filter engine of Michi71's PicoVintageSynthCollection,
`instruments/PicoFaceMD`: only the engine (`include/moog/`, `src/moog/`), not the RP2350 firmware
around it (controller, MIDI front end, bridge, IPC).

- Source: https://github.com/Michi71/PicoVintageSynthCollection, commit
  523cf0d3807b00a039381f55cfd3e8a229b8ca28 (v1.26.1; the engine is identical at 26260b2).
- Licence: GPL-3.0-or-later (`LICENSE`, the collection's; every file has its SPDX line). The
  ladder follows the Krajeski/Huovilainen model of BelaMiniMoogEmulation (public domain).

## Changes

Marked at the line: `MDT:` taken over from upstream MicroDexed-touch's VintageSynthCollection copy
(`VintageSynthCollection/upstream/PicoFaceMD`), `amyx:` made here.

- `MDT:` `moog.h`: `activeVoices()` (1 while the voice sounds), VSC's accessor; the plugin's
  silence test uses it. (VSC's no-op `voiceCapacity()` / `setVoiceLimit()` are not taken: a mono
  engine has no voice limit.)
- `amyx:` `moog_fx.h`, `moog_fx.cpp`, `moog.h`, `moog.cpp`: the effects' lines (chorus 3 x 40 ms,
  delay 750 ms, the reverb's 16 combs and 8 all-passes) are no longer arrays inside the object,
  sized for `SAMPLING_RATE` (44.1 kHz): `Moog(sampleRate, fxMem)` takes the rate and the caller's
  memory (`MoogFx::memFloats(sampleRate)` floats, from the plugin's instance), so the lines fit
  any rate. The reverb's lengths scale with the rate (the original cut the last combs to the
  44.1 kHz buffers above 44.1 kHz). `setSampleRate()` keeps that memory (a rate needing more plays
  without effects). Same output at 44.1 kHz.
- `amyx:` `MoogFx::setDelayReverb(on)`, `Moog::setDelayReverb(on)`: the delay and the reverb on or
  off (off: their slots play dry, as VSC, which removed them, `MDT:` policy there; the chorus
  stays). Switched on, both start from silence. On by default in the engine; the plugin's
  `delay_reverb` parameter sets it (off by default).
- `amyx:` `moog.h`: `setPitchBendNormalised()` (the bend without `setPitchBend()`'s 14-bit
  quantisation: amyx passes semitones) and `fxActive()` (the plugin's silence test).
