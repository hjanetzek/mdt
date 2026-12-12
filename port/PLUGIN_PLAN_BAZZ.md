# Bazz: amyx-bazzline's bass voice as an MDT synth plugin (private builds only)

**Licence first.** `bazz_voice` (https://github.com/hjanetzek/amyx-bazzline) is one bass voice of
LXRXXL BAZZLINE (DB-01 style, by L'Cronx), a derivative of the LXR02 Open-Source software. Its voice
(`bazz_dsp.c/.h`), parameter curves and factory sounds (`bazz_map.h`) and the LXR wavetables
(`bazz_tables.c/.h`, `third_party/bazzline/`) are under the **LXR02 Open-Source licence:
non-commercial** (may not be sold or used commercially; binaries from modified sources must come
with the complete source). Its adapter `bazz_voice.c` and `bazz_fastmath.h` are MIT. MicroDexed-touch
is GPL-3, and a non-commercial clause is an extra restriction GPL-3 forbids: **a binary built with
Bazz must not be distributed, released or packaged.** It is for private use only.

So **nothing of amyx-bazzline is in this repository**, not even its MIT adapter: the build compiles
`plugins/bazz_voice/{bazz_voice,bazz_dsp,bazz_tables}.c` from a local checkout when asked. What is
here is our own glue: the adapter's table entry (`plugins/plugin_amyx.cpp`, `#ifdef PLUGIN_AMYX_BAZZ`,
never defined in `config.h`), the build options, the guards and the tests.

## Build (private)

- **Host / Android (CMake):** `cmake -S port/host -B port/host/build-bazz -G Ninja
  -DMDT_BAZZ_DIR=$HOME/bastel/github/amyx-bazzline` (cache path, empty by default; CMake warns).
  Android: `MDT_BAZZ_DIR=<dir> port/tools/android-build.sh x86_64` (the script passes the variable,
  and clears it when unset).
- **Circle:** `make -C port/app/mdt MDT_BAZZ_DIR=<dir> BUILD=$PWD/port/build/circle/mdt-bazz`
  (its own object directory, else toggling it rebuilds everything; the kernel image is the same
  file, `kernel8-rpi4.img`, so rebuild without it before anything else uses that file). Kernel
  +99 KB.
- **Include directories:** both builds take Bazz's own include directories from amyx-bazzline's
  `plugins/bazz_voice/bazz_voice.cmake` (`AMYX_PLUGIN_INCLUDE_DIRS`): CMake includes it
  (HostCore.cmake), Circle runs `port/tools/bazz-includes.cmake`. They apply to Bazz's sources
  only, since they hold headers named like MDT's LXR engine's (`Soundengine/config.h`,
  `wavetable.h`). Needed since amyx-bazzline 0d51d71, whose `bazz_tables.c` compiles Erica
  Synths' `wavetable.c` (the first aarch64 test package hit it).
- **Teensy and CI: never.** No PlatformIO path exists. `port/ci/linux.sh`, `ci/android.sh`,
  `ci/circle.sh` build with `MDT_BAZZ_DIR` empty and check the result with `port/ci/no-bazz.sh`
  (the descriptor's licence id in the binary); the Alpine `APKBUILD` and Arch `PKGBUILD` build with
  `-DMDT_BAZZ_DIR=` and refuse a binary with it.
- Compiled as C with amyx's FP mode for it (`contract`: `-ffp-contract=fast`), the host's flags
  otherwise. Source used: amyx-bazzline f357abb (pinned to amyx b644b466, API v8); the adapter
  needs API 8 for the labels.

## The plugin

- **Name "Bazz"** (what `plugins.json` saves). "BAZZLINE" and "LXRXXL" are the upstream project's
  names, "DB-01" Erica Synths' product: none is used. No synth product called "Bazz" was found (a
  web search, not a registry check).
- **One voice**, no voice parts (`max_parts` 0: `render()`); legato as BAZZLINE's MIDI input: a note
  over a held key slides (no new envelopes), the gate closes when no key is held; velocity > 100 is
  an accent. Stereo (its pan) into the slot's strip.
- **Parameters (39):** `Preset` first (init and BAZZLINE's eight factory sounds: acid, db01, reese,
  sub, fmgrwl, 808, pluck, wave; `load_preset()`; first, so `plugins.json`'s values are applied after
  it), then bazz_voice's 37 sound parameters with amyx's short labels (API v8 `param_info`): Osc,
  Wave, Morph, FM Ratio, FM, Sub, Noise, Swarm, Detune, Sw Rate, Sw Mix, Model, Mode, Cutoff, Reso,
  VCF Env, VCF Atk, VCF Dec, Keytrack, Drive, Drive Pos, Curve, Tone, VCA Atk, VCA Dec, Level, Pan,
  Accent, Sweep, Slide, Pitch Env, Pitch Dec, Mod Wave, Mod Dest, Depth, Sync, Rate, Division.
  - Log parameters (times, frequencies) as BAZZLINE's knobs 0..100 (value = a * b^x, its curves:
    factory sounds land on whole knob positions, e.g. acid's cutoff 28); Pitch Env on its squared
    knob (48 x^2 st); Level in dB (-60 = off .. +2); VCF Env 0..100 = 0..6 octaves; the rest in %
    or as named steps. Defaults: amyx's, scaled (= BAZZLINE's knobs).
  - Value names from amyx's `param_str()`; MDT's own where those are longer than 6 characters
    (Wave: Tri; Model: Polivk; Mod Wave: Tri; Mod Dest: WavFM; the preset names).
  - Not shown: `route` (fixed: added to DAC L/R), the monitors (output parameters), bend range.
  - Scale points (VCA Dec "Gate", Level "Off") have no place in MDT: continuous parameters are bars.
- **CCs:** bazz_voice's own map, through its `midi()` (the adapter forwards every CC but 120 / 123,
  which are `all_notes_off()`): pages 0-45 (CC 0 cutoff, 32 resonance, ...), GM 1 / 7 / 10 / 71 /
  74, switches 102-105 (amyx-bazzline README). They go through `set_param()`, so the page follows.
  CC 0 / 32 are normally bank select: a keyboard sending them moves cutoff / resonance.
- **Note-driven:** no CV, no audio input; `tempo()` (the synced modulator) gets the sequencer's BPM
  at note-on when it changed (a control call, never during `process()`); no pitch bend (MDT's plugin
  API has none).
- **Silence:** `is_silent()` once the voice sleeps (about 93 ms after its VCA reached zero); the slot
  then transmits nothing.
- **Rate:** honours the host's rate (MDT: 48 kHz on the ports, 44.1 on the Teensy). amyx-bazzline's
  `tools/rate_check.py`: below 5 kHz the bands are within 2 dB at 44.1 vs 48 kHz (mean <= 0.3 dB),
  level within 0.15 dB; above 5 kHz the LXR wavetables' aliasing differs (40-60 dB down); the
  filter's resonance peak within 25-50 cents at both rates from 4 to 16 kHz.
- **Memory:** `mem` = 4 KB of BBD line + a small header, `fast_mem` 464 B (the voice); code about
  12.5 KB, const tables about 81 KB (the LXR wavetables).
- **Symbols:** `bz_*`, `bazz_*` (the wavetables renamed: `bazz_sine_table`, `bazz_recTable`, ...)
  and `amyx_dsp_plugin_bazz_voice`; Synth_LXR's own `sine_table`, `recTable`, `sawTable`,
  `triTable` don't clash (host and Circle link with both).

## Tests

`port/tests/host/bazz.sh` (SKIP without a build that has it) against `host/build-bazz/mdt`:
- `tests/host/private/plugins_bazz.sim` (not in `run.sh`'s default): registered, 39 parameters,
  amyx's names and value names, a note sounds, legato in Gate (VCA Dec 0), silence after the
  release, the acid preset, a parameter, its CCs (74, 71, 7), two slots, `plugins.json`;
- `plugin_twins.sh` with `MDT_TWIN_PLUGIN=Bazz` (two slots equal in 40 windows, 3 threads);
- `plugin_split.sh` with `MDT_SPLIT_PLUGIN=Bazz`: no parts, so `render()`'s identity whatever the
  slot's split mode, threads and overlap (7 / 7).

## Cost

Desktop (Threadripper 3960X, Release, 48 kHz, 1 thread, 480-frame null periods; `audioprof` of
the slot over 3 s while a key is held in Gate and a second one slides over it every 0.1 s; mean /
max us per 128-frame block):

| Preset | init | acid | db01 | reese | sub | fmgrwl | 808 | pluck | wave |
|---|---|---|---|---|---|---|---|---|---|
| mean | 5.4 | 7.8 | 7.8 | 7.6 | 9.8 | 10.9 | 5.5 | 5.8 | 9.3 |
| max | 14 | 51 | 17 | 17 | 39 | 36 | 8 | 30 | 17 |

About a quarter of a Resonator at polyphony 4 (25-37 us); silent blocks cost nothing (skipped). On the
AMYboard (ESP32-S3, 240 MHz, 48 kHz, 32-frame blocks) amyx-bazzline measured 26870 cycles per block
mean, i.e. about 17 % of a core.

## Open

- **Distribution:** only if the LXR02 Open-Source licence's holders relicense (e.g. GPL-3
  compatible) or grant MDT an exception; until then private builds only.
- Pitch bend (MDT's plugin API), the monitors (accent / slide / gate LEDs: a controller could show
  them), the bend range.
- The wavetables are the same numbers as Synth_LXR's (`sine_table`, `sawTable`, `recTable`,
  `triTable`: compared value by value), which MDT carries under GPL-3 (Erica Synths' LXR V2
  firmware). A private build with both carries two copies (about 81 KB); bazz_voice could use
  Synth_LXR's. That doesn't change the licence question: the voice itself (`bazz_dsp.c`, a port of
  BAZZLINE's `voice.c`) is LXR02 Open-Source code.
- Names come from amyx's short labels: a relabel upstream renames the keys `plugins.json` saved
  (the test checks some names).
