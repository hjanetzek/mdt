# Synth_OB: the OB-Xf engine of PicoVintageSynthCollection

The `OB_Engine` (`include/OB_Engine.h`, `src/OB_Engine.cpp`, the parameter
table `include/ob_params.h`) and the OB-Xf engine headers it ports
(`include/obxf/`) of
[PicoVintageSynthCollection](https://github.com/Michi71/PicoVintageSynthCollection)
(`instruments/PicoFaceOB`), GPL-3.0-or-later (`LICENSE`), copied at 26260b2
(v1.26.0-2-g26260b2). MDT's synth plugin OB (`MicroDexed-touch/plugins/plugin_ob.cpp`)
uses it.

The files under `include/obxf/` are OB-Xf source
(https://github.com/surge-synthesizer/OB-Xf, GPL-3.0-or-later, the successor
of OB-Xd 2.11 by Vadim Filatov and discoDSP) with their copyright headers and
the PicoFaceOB port's `PORTED FOR PicoFaceOB` notes unchanged.

Not copied: the collection's preset table `include/ob_presets.h` (351 of
OB-Xf's factory patches; their licences, "largely CC0" per patch in the
`.fxp` files, are not verified), the instrument adapter, its UI and IPC.

Upstream OB-Xf (6ae74ad, `src/configuration.h`) plays up to 32 voices
(`MAX_VOICES`), stacks up to 8 per key in unison (`MAX_UNISON`), with a
polyphony and a unison-voices parameter; the PicoFaceOB port plays 6 and
dropped unison, OB-Xf's voice priority modes and its modulation matrix.

## Changes, marked `MDT:`

- **Voices:** `MAX_VOICES` 32 (`-D OB_MAX_VOICES=N`, at most 32: a voice
  mask), `OB_Engine::setPolyphony()` plays 1..MAX_VOICES of them (the voices
  above are released and silenced, as upstream's `resetVoiceQueueCount()`).
  The allocator (the port's: retrigger, a free voice round robin, else the
  quietest released voice, else round robin) runs over the voices played.
- **Unison** (`OB_UNISON`, 1..8 voices per key): each key takes
  min(unison, polyphony) voices, as upstream's `voicesPerKey()`; they differ
  by the per-voice oscillator scatter (`OB_UNISON_DETUNE`, upstream's unison
  detune, a parameter of its own again).
- **No shared random state:** `juce::Random::getSystemRandom()`'s static
  (the voices' slop offsets) and `std::rand()` (the noise seeds of the voice
  and its oscillator block) are gone; each voice has its own generator,
  seeded from its index (`Voice::seedRandom()`; voice 0 gets what the shared
  generator gave the first voice), so voices can render on different cores
  and every instance sounds the same.
- **Voice parts:** `OB_Engine::processBegin()` / `processPart(v)` /
  `processMix()`: `renderBlock()` in three steps with the same output, bit
  for bit (`renderBlock()` stays). `Voice::ProcessSample()` is not inlined
  (`OB_NOINLINE`), so a compiler fusing the voice's last multiply into the
  sum (FMA) can't make the two differ; `Voice` is `alignas(64)`.
- **Sample rate:** the engine takes the rate at `init()` and its filters are
  rate-correct as they are (TPT, `tan()` prewarp; the 4-pole saturator's
  `resCorrection` scales by sqrt(44000 / sr)): the resonant peak measured at
  44.1 and 48 kHz agrees within 0.2 % (1.3 % at 250 Hz with the 4-pole, the
  cutoff noise). The one fix: `Smoother` (cutoff, resonance, filter mode)
  corrected its step by sr / 44000, which made its time shorter at higher
  rates; now 44000 / sr.
- **Parameters** appended to `ob_params.h` (for the OB-Xd 2 patches):
  unison, unison detune, transpose, tune, velocity to amp / filter envelope,
  envelope retrigger (legato), the LFO's pitch and PW destinations (both,
  osc 1, osc 2), and envelope / portamento / level slop apart from `Slop`
  (now the cutoff's alone). `LFO Wave` has ten positions: the port's five,
  OB-Xd's sums of sine, square and S&H, and off.
- **Oscillator pitch** continuous (`v * 48` semitones, as upstream; the port
  rounded it to semitones, which OB-Xd patches don't keep to).
- **Presets:** `applyPreset()` takes the values (0..65535); the table is
  MDT's (`ob_volkov.h`, see below).

The sources carry no Teensy placement (`FLASHMEM`):
`pio_scripts/flashmem_libs.py` moves this library's code and constants to
flash on the Teensy.
