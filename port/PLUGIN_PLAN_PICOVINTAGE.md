# Plugin source: PicoVintageSynthCollection

Evaluated 2026-11-26 for `PLUGIN_PLAN.md`: which of the 14 engines of PicoVintageSynthCollection (github.com/Michi71/PicoVintageSynthCollection, clone in `plugins/PicoVintageSynthCollection`, `v1.26.0-2-g26260b2`) could become MDT synth plugins? The project targets the RP2350 (Cortex-M33, 520 KB RAM, 444 MHz, 2 cores). It is GPL-3-or-later and written in C++17. Its engines sit apart from the hardware core and build unchanged on a host, which suits us. Paths below are relative to the clone. CPU "host" figures are offline renders measured for this evaluation (g++ -O2, one Threadripper 3960X core, 44.1 kHz unless noted). The ARM figures are estimates scaled from the RP2350 and host numbers, not measurements.

## Verdict

A good source: plain C++ engines with no RP2350 hardware in the DSP. None of them uses the interpolator, the divider or PIO in the DSP; the only RP2350 traces are `__not_in_flash_func` macros and adapter-side timers. Six engines need no ROM and fit with days of work, four of them on the Teensy too. The five ROM instruments (M1, JV, D-50, CM-32L, RD) work only on the ports (or the Teensy with PSRAM), and only with user-supplied ROMs loaded from SD; those loaders are the real work.

**First candidates:**
1. **J6 (Juno-60):** the cleanest engine. A parameter table with names, enum steps, labels and CCs; 56 presets; 5 KB per instance; 15-25 % of an M7 at 6 voices. It is the template for the shim.
2. **YC (reface YC organ):** MDT has no organ. 35 KB per instance, all generated tables, no presets needed. One writable global to move into the instance.
3. **VS (Prophet VS):** the most distinctive. Vector synthesis over 127 waves rebuilt from a harmonic table, so no ROM is needed. More work: about 55 KB of global banks and user waves, and 116 program fields.

Next after those: SM (Solina), MD (Minimoog, without its 256 KB FX on the Teensy), MT (Mellotron, CC BY data, SD/PSRAM), OB (OB-Xf, CPU-heavy on the Teensy).

| Instrument | Model | ROM | Fit | Targets |
|---|---|---|---|---|
| J6 | Roland Juno-60, modelled | none | good | all, Teensy too |
| YC | Yamaha reface YC organ, modelled | none (generated tables) | good | all, Teensy too |
| SM | ARP Solina, from string-machine | none | good | all; Teensy CPU at 49 keys |
| MD | Minimoog Model D, modelled | none | good | ports; Teensy without its FX |
| VS | Prophet VS, from firmware disassembly | none (optional OS ROM refines) | with work | all, Teensy too |
| MT | Mellotron tape replay, own engine | none; 7.8 MB CC BY recordings | good engine, data from SD | ports; Teensy with PSRAM |
| OB | Oberheim OB-X, ported OB-Xf | none | with work | ports; Teensy with 3-4 voices |
| DX | reface DX 4-op FM, ported RDX (ESP32) | none | with work; **licence unclear** | ports; Teensy without FX |
| JV | Roland JV-880, own engine over ROM PCM | user: 4.25 MB | with work | ports; Teensy with PSRAM |
| M1 | Korg M1, from OS disassembly | user: 4 MB PCM + OS + IC30 | with work (FX tables) | ports; Teensy marginal |
| CM | Roland CM-32L, munt mt32emu (LGPL) | user: 64 KB + 1 MB | with work; **use upstream munt** | ports only |
| D5 | Roland D-50, own LA engine | user: 512 KB PCM (+ EPROM) | with work; crashes at 44.1 kHz | ports only |
| RD | Roland MKS-20 / MK-80, descriptor replay | user: 1.5 MB + offline-made packs | with much work | ports only |
| CP | reface CP, mda-EPiano | none; 3.9 MB sample sets | **not suitable** | - |

CP is not worth taking. MDT already has mda-EPiano and its Rd I data (`third-party/Synth_MDA_EPiano`; the CP's `mdaEPianoData.h` differs in 2 of 422,418 samples). The other five sets are of unknown provenance (`tools/cp_sampleprep/README.md`: "exact origins can no longer be reconstructed").

## The engines

| | Interface (below the adapter) | Writable globals / statics | RAM per instance | Flash / data | Rate, block, format, voices | RP2350 | Host | M7 / A72 / A7 (est.) | Presets |
|---|---|---|---|---|---|---|---|---|---|
| **J6** | `Juno` (`include/juno/juno.h`): `processFloat(l, r, n)`, notes, `processMidiController`, `setParameter(i, 0..1)`, `setProgram`; params `kJunoParams` (`src/juno/juno_params.cpp:66`, 35) | `JunoFilter::table_`, `tableSr_` (`include/juno/juno_filter.h:173-174,187-188`, built at `setSampleRate`) | 5.2 KB | 23 KB (7.4 KB presets) | 44.1 kHz constant, any n, float, 6 voices, stereo (chorus) | ≤ 30-48 % | 0.97 % (6 voices) | 15-25 / 5-8 / 13-22 % | 56 factory, const float table (`src/juno/juno_presets.cpp:144`) |
| **YC** | C functions over structs (`include/yc_engine/yc_engine.h`): `yc_engine_render_block(..., float* L, float* R, n)` (`:153`), `set_param(id, v)` (`YcParamId`, `yc_core.h:24`, 19) | `yc_wavetable_ram[2048]` (`include/yc_engine/yc_wavetable.h:12`), rewritten on every WAVE change | 35 KB (reverb 23 KB) | 52 KB generated LUTs (`yc_lut_data.h`, from `tools/yc_gen_luts`) | 44.1 kHz constant, any n, float, 16 voices, rotary stereo | 60-70 % worst case at 16 voices (`doc/CHANGELOG_YC_ENGINE.md` §36) | 1.9 % (16 voices, 9 footages, FX) | 25-45 / 5-10 / 20-40 % | none (as the original) |
| **SM** | `Solina` (`include/solina/solina.h`), the same shape as `Juno`; 26 params by name only (`solinaParamNames`, `src/solina/solina.cpp:254`) | `SolinaSineTable::tab_`, `inited_` (`include/solina/solina_dsp.h:243-245`, filled in `init()`) | 14.5 KB at 128-frame buses | 15 KB | 44.1 kHz constant, float, 49 keys divide-down (no allocation), mono bass | 30-40 % | 0.7 % (10 keys), 1.75 % (49) | 15-40 / 3.5-14 / 10-40 % | 8 const programs (`solina.cpp:60`) |
| **MD** | `Moog` (`include/moog/moog.h`); 62 params `kMoogParams` (`src/moog/moog_params.cpp:68`) | none | 258 KB, of which `MoogFx` 257 KB (delay 132 KB, reverb 103 KB); voice 1.2 KB | 23 KB (6.6 KB presets) | 44.1 kHz, voice 2× oversampled, float, mono synth | 21 % dry, 31 % with FX | 0.54 / 0.72 % | ~10-15 / 3-5 / 8-12 % | 25 const programs (`src/moog/moog_presets.cpp`) |
| **VS** | `provs::Engine` (`include/provs/engine.h:199-511`): `init(sr)`, notes, `render(float* interleaved, n)`, `loadVsSysex`, `setVsProgram(fields[116])`, arpeggiator, joystick | `gBank`, `gBankCount`, `gPvmBank`, `gUserRaw`, `gUserMips`, `gSine`, `gBuild*` (`src/provs_engine.cpp:45-46,189-191,246-262`), about 55 KB, shared by design | 32 KB (`Fx` 25 KB) | 130 KB waves (generated at configure time) | sr a parameter, modulation every 32 samples, float, 8 voices | 67 % peak, 8 voices | 1.5 % | 25-35 / 7-12 / 25-40 % | INIT only; factory banks from the user's `.syx` |
| **MT** | `mello::Engine` (`include/mello/engine.h`): `init(sr)`, 14 params `setParam(p, 0..1)` (`:24-40`), `process(float* mono, n)` | none; the bank is the global const `kBank[]` (`include/mello/bank.h:34`) | 3.9 KB | 7.78 MB PCM (10 tapes, 22.05 kHz int16) | sr a parameter, float, 16 voices, mono | < 5 % (first bank) | 0.18 % | 2-4 % / negligible | none; tape per track, PC 0-9 |
| **OB** | `OB_Engine` (`include/OB_Engine.h`): `init(sr)`, notes, `setParam(id, 0..1)`, `applyPreset`, `renderBlock(float* mono, n)`; 49 params `obParams` (`include/ob_params.h:95`) | RNG at construction only: `juce::Random` static (`include/obxf/ObxfPort.h:97-100`), `std::rand()` (`include/obxf/Voice.h:346`, `OscillatorBlock.h:164`) | 33 KB (6 × 5.4 KB voices) | ~115 KB (70 KB presets, 17 KB BLEP) | sr a parameter (filter designed for 44 kHz), float, 6 voices, mono | 74-78 % at 6 voices | 2.5 % | 35-45 / 12-20 / 35-55 % | 351 of OB-Xf's 488 factory patches (`include/ob_presets.h`) |
| **DX** | `RDX_Synth`: `applyPatch`, notes, `processCC`, `renderAudioBlock(L, R, n ≤ 64)` (`RDX_Synth.h:55`); `DX_FXHost` | singleton `RDX_State::getState()` (`include/dx_engine/RDX_State.h:13`) referenced from about 15 classes; `static lfsr` (`RDX_LFO.h:67`) | 8 KB; FX host 199 KB | small; LUTs in `.time_critical.*` sections (`RDX_Constants.h:103,256,339`) | 44.1 kHz, LFO per 64-frame block, float, 8 voices | 49-65 % typical, peaks 96 % | 0.5 / 0.64 % | 25-35 / 3-6 / 15-30 % | 32 reface DX factory voices (`src/presets.cpp`) |
| **JV** | `jv::Engine` (`include/jv_engine/jv_engine.h:59-121`): `init(RomView, sr)`, `selectPatch(bank, idx)`, `render(L, R, n)` | `kBSpline[128][4]` (`src/jv_engine/jv_engine.cpp:67`, rebuilt in `init()`) | 139 KB (reverb 114 KB) | ROM: 4 MB wave + 256 KB rom2; 70 KB committed calibration | 32 kHz native (TVF table, reverb lengths fixed in 32 kHz samples), float, 24 voices | 69 % at 24 voices | 4.4 % (synthetic data) | 25-40 / 7-10 / 25-35 % | 192 patches in the user's rom2 |
| **M1** | `m1::Engine` (`include/m1_engine/m1_engine.h:118-171`): `init(RomTables, fxMem)`, programs, combis, `render(L, R, n)` | engine clean; adapter globals only (`src/M1_Bridge.cpp:32-42`) | 10 KB + 128 KB FX delay | ROM: 4 MB PCM + 64 KB kernel/VDF + ~100 KB tables | 31.25 kHz native, EG every 650 samples, float, 16 voices | 32 % at 16 voices | 0.7-1.0 % (synthetic) | 12-20 / 3-5 / 12-18 % | 100 programs, 100 combis, 4 kits from the user's preload `.syx` |
| **CM** | munt `MT32Emu::Synth`: `open(control, pcm)`, `playMsg`/`playSysex`, `render(int16*, n)` | table pointers set once at `open()` (`mt32emu/src/LA32WaveGenerator.cpp:37-47`, `TVA.cpp`, `TVF.cpp`); `rand()` in `TVP.cpp:336` unless per-partial jitter is on | 66 KB object + ~134 KB heap (+ 1 MB PCM with upstream) | ROM: 64 KB + 1 MB | 32 kHz (the copy dropped munt's resampler), int16, 32 partials, 8 parts + rhythm | 50 % average, 61 % peak, both cores | not run (no ROMs) | too heavy / 5-10 / 25-50 % | 128 timbres in the control ROM |
| **D5** | header-only `d5::Patch` (`include/d5_engine/d5_patch.h:345`): `configure(spec, sr)`, notes, `next_stereo(l, r)` per sample | `g_loop_ram` (`d5_patch_map.h:202`), adapter `loopRam` 44 KB, `g_patch_name`, `g_structure` (`src/D5_Bridge.cpp:45-53`) | 164 KB (reverb 84 KB) | ROM: 512 KB PCM; patches up to 168 KB | 32 kHz; **at 44.1 kHz `Reverb::configure` overruns its fixed pool** (`d5_effects.h:513,524,675`, an ASan SEGV); float, 16 voices | ~7 %/voice + 11 %; 11-12 voices fit | 1.2-3.3 % (16 voices, 32 kHz) | 50-65 / 10-20 / 40-70 % | 8 built-in (`include/d5_presets.h`), banks from the user's `.syx` |
| **RD** | `RdNewEngine` (`include/rd_engine/rd_new_engine.h:54-151`): `loadPack`, notes, `renderBlock(int32* acc, n ≤ 64)` adds | core1 worker statics (`src/rd_engine/rd_new_engine.cpp:607-612`); init-once tables (`:23-35`); bridge `accBuf` (`RD_Synth_Bridge_v2.cpp:235`); `std::vector` in `loadPack` | 48 KB + 14-22 KB pack entries | ROM: 512 KB-1 MB bank + 256 KB phase table + packs | 20 or 32 kHz per patch (one sample = one chip tick), integer, 10-16 voices | about one core at 480 MHz, using both | 3.1 % (synthetic) | 50-70 / 12-18 / 40-55 % | 16 patches, one user-made pack each |
| **CP** | `mdaEPiano` (`process()` has no length: `I2S_BUFFER_WORDS`), `RefaceCpChain` FX | `g_sinLUT()` lazy static (`effects/dsp_lut.h:53-57`); `new` in `setPolyphony` | 8.5 KB; FX 161 KB | 3.88 MB samples | 44.1 kHz | - | 0.8 / 1.15 % | - | 8 |

Measured sizes are `sizeof` on x86-64. The engines are float-heavy, so 32-bit sizes are similar; RD measured 47.7 KB on 32-bit. J6, MD, SM and OB compile unmodified for the Teensy toolchain (cortex-m7, fpv5-d16; object sizes before `--gc-sections`). The others were not compiled for the M7.

## Derivation and licences

| Instrument | Derived from | Third-party parts | Notes |
|---|---|---|---|
| J6 | service notes, manual; measurements of pendragon-andyh/Juno60 (MIT); structure of junox (GPL-3) | - | presets transcribed from the owner's manual chart |
| YC | own, setBfree concepts only | - | the AGPL of setBfree does not reach it (README licence notes); some headers say "Generated by glm-5.2" |
| SM | jpcima/string-machine DSP models | BSL-1.0 (compatible) | headers say GPL-3, BSL-1.0 only in comments |
| MD | ladder from BelaMiniMoogEmulation ("no copyright") | - | |
| VS | OS r1.2 disassembly, service manual, CEM3379 data sheet | - | `tools/vs_data/vs_wave_harmonics.txt` is *derived from the ROM waves* (smoothed: magnitudes on a 0.5 dB grid, phases on 90°; README.md:30-35). That is a grey zone, but no ROM bytes are in it |
| MT | own engine | Taijiguy's Mellotron recordings, **CC BY 4.0** | attribution in each `src/data/mello_*.cpp`; MDT must show it |
| OB | OB-Xf / OB-Xd | GPL-3, upstream headers kept (`include/obxf/`) | presets "largely CC0", per-patch licences in the `.fxp` files, not verified |
| DX | copych/RDX-Reface-DX-emu (ESP32) | **upstream has no licence** (checked 2026-11-26) | the GPL-3 relabel is unclear: ask the author before anything goes to MDT or upstream. Presets are Yamaha factory voices |
| CM | munt mt32emu 2.8.6, modified copy | **LGPL-2.1-or-later** | compatible: LGPL-2.1 §3 lets us apply the GPL; keep the headers, `COPYING.LESSER.txt` and `AUTHORS.txt` and mark changes |
| D5 | D-50 EPROM and uPD78312 disassembly; reverb topology after munt's BReverbModel | - | README says no munt code, but `d5_synth_voice.h:108-109,220` says the cutoff path is "ported from munt": LGPL attribution may be owed (compatible either way). Envelope clock calibrated against a plugin "of unclear licence" (`doc/PROJEKTSTAND.md:69`) |
| JV | own engine; calibrated against giulioz/jv880_juce (**non-commercial**, not vendored) | - | committed `tools/jv_extract/jv_calibration.h`, `jv_tone_map.h` are measurements and the tone layout of that emulator; engine files have no SPDX header |
| M1 | M1 OS Rev 19 disassembly | converter `tools/m1_extract/*.py` MIT | 33 effects are an algorithmic port with some assumed values |
| RD | firmware arithmetic; descriptors computed or captured from giulioz/rdpiano (MAME-derived) | `rd_packs_data.h`: "copyright shared" with rdpiano and MAME; `rdn_env_table` copied from rdpiano's `sound_chip.cpp` | rdpiano's licence not verified (the README says "GPL"); the committed `rd_chip_tables.bin.xz` are chip constants from that emulator, not ROM |
| CP | mda-EPiano (GPL-3) | - | 5 sample sets of unknown provenance |

## ROMs

No Korg or Roland ROM data is in the repository. `roms/` is gitignored per instrument, and the project's rules forbid it (`CLAUDE.md`, "Was nie ins Repo darf"). The user supplies the files; CMake runs Python at configure time to make a `.bin`, which a `.S` stub pulls in with `.incbin`. Without the files the instrument drops out of the build. MDT can't redistribute these ROMs either, so in MDT the plugin would be compiled in and read the user's files from SD in `create()`.

| | Files on SD | Load-time work in C++ | Must stay offline (Python) | Shared read-only data |
|---|---|---|---|---|
| JV | `jv880_rom2.bin` 256 KB, `jv880_waverom1.bin`, `jv880_waverom2.bin` 2 MB each | descramble: a 20-bit address and an 8-bit data permutation over 4 MB (`tools/jv_extract/jv_rom.py:17-44`); fill `jv::RomView` | nothing | 4.25 MB |
| CM | `CM32L_CONTROL.ROM` 64 KB, `CM32L_PCM.ROM` 1 MB (munt / mt32-pi names; identified by SHA-1) | upstream munt's `ROMImage` and `loadPCMROM` do it all | nothing | 1 MB PCM (+ 64 KB) |
| M1 | `IC36..IC43.bin` 8 × 512 KB, `IC30.bin` 64 KB, the two Rev 19 OS halves 64 KB each, `M1preld.syx` | PCM interleave, kernel and VDF from IC30, OS tables at fixed offsets, multisounds, the `.syx` unpack (`tools/m1_extract/m1_rom.py:139-245`); fill `m1::RomTables` | the FX tables, `m1_fx_tables.py` (500 lines of firmware arithmetic): port it, or the user writes a `m1_tables.bin` once | 4 MB + ~130 KB |
| D5 | IC30 + IC29 PCM 256 KB each (EPROM IC22 only for names), D-50 `.syx` banks | port `d5_rom.py`'s decoder, or ask for a pre-converted `d5_pcm.bin`; `.syx` patches parse at runtime (`patch_from_bytes`) | possibly the decoder (not inspected in detail) | 512 KB + 44 KB loop RAM |
| RD | `mks20_15179736..41.BIN` and/or `MK80_IC5..7.bin` 128 KB each, `pack_p0..p15.rdp` | descramble (bit permutations, `tools/rd_extract/rd_descramble.py`, 148 lines) and pack into 4-byte words; load the `.rdp` as-is | **making the packs** (`rd_make_packs.py`, about 430 lines; needs the parameter ROMs and `RD200_B.bin`) | 0.5-1 MB bank + 256 KB phase table + packs (sizes not verified) |
| VS (optional) | `VS_OS12.BIN` (exact waves and tables at known offsets, `tools/vs_data/gen_data.py:42-50`), `.syx` banks | read waves and tables; `Engine::loadVsSysex` | nothing | 130 KB |

What MDT needs for this:
- **SD access in `create()`.** `create()` runs in the UI thread, so SD is allowed there; the rule against SD covers only `render()`. The API has no file call yet: add `host->read_file(path, dst, max)` (or let plugins use `SD` directly; a host call is cleaner and works on Android's asset paths). A fixed directory per plugin, e.g. `/ROMS/JV880/`, with a clear message on the page when files are missing.
- **Shared large data.** `instance_size()` is fixed, but ROM data is large and the same for every instance. Add a host hook for a shared, refcounted read-only block: PSRAM on the Teensy, the heap on the ports, loaded once, freed with the last instance. Two JV slots must not cost 8.5 MB.
- **Load time.** 4 MB from SD takes a few seconds on the Teensy. That is acceptable in `create()`, but the UI must show progress, and the audio lock must not be held meanwhile (as in the loaders after 2f651bd).
- **Banks and SysEx.** The API has no SysEx call. Bank dumps (M1, D5, VS, DX, CM) would come as `.syx` files from SD at create or on a "Bank" parameter, not over MIDI.

## The common adaptation layer

One C++ template shim, `pv_shim.h` in `MicroDexed-touch/plugins/`, plus one small descriptor per engine. It has to provide:

- **Build guards.** J6, MD and SM need `-D{JUNO,MOOG,SOLINA}_HOST_BUILD` (the name means only "no Pico audio subsystem") and `SAMPLES_PER_BUFFER=128`. Each defines `SAMPLING_RATE`, `I2S_BUFFER_WORDS` and `I2S_BUFFERS` in its own defs header, so each engine gets its own translation unit, never included from MDT code. Without `pico.h`, `__not_in_flash_func`, `RAM_HOT`, `PROVS_HOT`, `MELLO_HOT`, `CM32_HOT` and `D5_HOT` become empty. DX's `section(".time_critical.*")` LUTs need a macro (its Teensy placement is unverified).
- **Placement.** The engine code goes in flash. On the Teensy that needs `FLASHMEM` on the engine's functions or a section rule for its objects, since the sources carry no `FLASHMEM`; without it they land in RAM1 (the OWL problem). At most one `PLUGIN_HOT` function per plugin. OB's `OscillatorBlock::ProcessSample` is 4.6 KB on the M7, but the RP2350 port found that the XIP cache decides (ARCHITECTURE.md §6b: 91 % → 53 % from RAM placement), so measure on the Teensy's 32 KB I-cache before deciding. Tables `PROGMEM`.
- **Instance.** Placement-new of the engine object into `mem` in `create()`, `init(44100)` there, and the destructor in `destroy()`. Engines that call `new` (CP, CM's `open()`, RD's `std::vector`) either get a per-instance arena or allocate only in `create()`. The ports allow that; the Teensy heap does too, through the host.
- **Render.** The float engine renders into a float scratch in the instance, in the engine's chunk size (DX 64 frames, others any). The shared library's saturating int16 output handles conversion, and mono engines (MT, OB, MD dry) go to L and R. The 32 kHz engines (D5, JV, CM, M1 31.25 kHz, RD 20/32 kHz per patch) render at their native rate into a FIFO and resample. 128 output frames are a fractional number of native frames (92.9 at 32 kHz), so the FIFO carries the remainder. A 4-point Hermite or polyphase resampler belongs in `plugin_dsp` as a new kernel.
- **Silence.** Each engine has a voice count (`activeVoices()`, `soundingVoices()`, `voices_sounding()`, `voice_.isActive()`, `keyboard_.anyActive()`); a few are private and need a one-line accessor. Use it plus a tail timer for chorus and reverb. Output level alone doesn't work: J6 adds constant hiss at about −100 dBFS (`src/juno/juno.cpp:556`), and SM decays into denormals.
- **Denormals.** DX and SM need flush-to-zero: DX overloaded the M33 without it, and SM builds without `-ffast-math`. On the Teensy FTZ is an FPSCR bit; on the ports set FTZ/DAZ in the audio thread, or add guards in the engine.
- **Parameters.** All engines take 0..1 floats. J6, MD and OB have descriptor tables (name, type, enum steps, labels, CC), from which the shim generates `mdt_param` as 0..127 or 0..steps-1 with value names. YC, VS, MT and SM need a hand-written table. Names are limited to 10 characters and value names to 6, so long enum labels must be shortened. Presets go in a `Program` parameter (numbers; names would need the custom draw function, `PLUGIN_PLAN.md` "Not done yet"), and selecting one writes all parameters. In `plugins.json`, saving by name keeps the edited values.
- **MIDI.** `control()` gets each engine's own CC map (J6, MD and OB carry CC numbers in their tables). Pitch bend has no API call yet (it is planned) and all engines use it. `note_on` has no channel: multitimbral engines (CM parts, M1 combis, VS modes 3/4) run as one part per slot, with a "Part" or "Program" parameter.
- **State audit.** The writable statics in the table above move into the instance, or become const tables built at compile time. Most are written only at init and never during render, but two slots may call `create()` while another slot renders. The size check of `PLUGIN_PLAN.md` step 7 finds them.
- **Our own FX instead of theirs.** MD (257 KB), DX (199 KB), CP (161 KB) and JV's reverb (114 KB) bring big effect sections. MDT has its own reverb and delays per slot. A compile flag per engine drops the effects on the Teensy and keeps the part that is the sound, such as the Juno and Solina chorus/ensemble.

## Risks

- **Teensy CPU.** Only J6, MD, SM, MT and YC (in typical registrations) look affordable next to Dexed and the rest of MDT. VS and DX are around 25-35 %, OB 35-45 %, and the ROM engines are worse. The estimates come from scaled RP2350 numbers; step 3's `AudioProcessorUsage()` measurement decides. Several plugins in flash at once share the 32 KB I-cache.
- **Licences.** DX (no upstream licence) is blocked until the author answers. RD depends on rdpiano/MAME code (licence unverified) and D5 on the munt attribution question. VS's harmonic table is derived from the ROM, and the OB patch licences are unverified. Upstream MDT may not want any of the ROM-based ones even as SD loaders. The plain synths (J6, YC, SM, MD, OB, MT with its CC BY credit) are clean GPL-3.
- **ROM legality for users.** We ship only loaders, like mt32-pi and MAME do; the user's dumps are the user's business. That is defensible, but it is a policy call for the MDT maintainer.
- **A moving upstream.** The project releases often (v1.26.0 on 2026-11-15, an instrument a week in November) and is largely written by an AI agent. We would copy engine sources at a commit into `MicroDexed-touch/plugins/<name>/`, like `lv2/` does, with the commit recorded, and accept drift. Their host tests (`tools/host_tests/`) are worth porting as `.sim` checks.
- **Unverified here:** ARM timings (all scaled), CM, M1, JV, RD and D5 with real ROMs (synthetic data or none), RD pack sizes, D5's chorus at 44.1 kHz, DX's `.time_critical` placement on the Teensy, and whether the munt copy matches upstream 2.8.6.

## Done

- **J6** (2026-11-27): `MicroDexed-touch/third-party/Synth_J6` (the engine at 26260b2, one `MDT:` change: `JUNO_HOST_BUILD` always), the plugin `MicroDexed-touch/plugins/plugin_j6.cpp` (`PLUGIN_J6`). No shim template yet: the adapter is direct (about 200 lines); the template comes with the second engine. Parameters: Program (numbers; names need the custom draw function), then the engine's 35 with unique names of our own (the engine's repeat LFO, Rate, Mode, Range), continuous 0..127, switches Off / On, the engine's labels (all fit 6 characters; Polarity and Bend shown as numbers: their labels are static in `juno_params.cpp`), Tune -50..50 ct. Silence: `activeVoices()` 0 and the arpeggiator off for a second. Desktop: six held voices 31-33 us per 128-frame block (one slot; a second slot renders on another core). `tests/host/plugins_j6.sim`. Teensy (with `-D SYNTH_PLUGINS`, psram-capacitive): RAM1 variables +15 KB, code +14 KB against no plugins (65984 free for local variables instead of 113856): the engine's const tables (presets, parameters) need `PROGMEM`, its code `FLASHMEM`; not done (the Teensy builds don't enable the plugin slots).

## If we do it

1. J6 through the shim: parameter table, presets, CC, silence, a `.sim` test (level, voices, a preset), then the Teensy build and its RAM1/flash cost. The shim's first version comes out of this.
2. YC (organ: move the wavetable global, a parameter table, rotary speed on CC 1). Then SM and MD (MD's FX behind a flag).
3. VS: the globals into the instance (banks and user waves as a shared block, see "Shared large data"), the 130 KB wave header generated once and committed (no numpy in MDT's build), 116 fields as parameters, or a reduced set plus `.syx` programs from SD.
4. The API additions the ROM engines need: `read_file`, the shared block, a resampler kernel, pitch bend. Then JV (the simplest ROM loader: C++ only) on the ports. CM from upstream munt (it has the resampler and all ROM sets, and runs on Circle in mt32-pi), taking the port's per-partial jitter (needed for concurrent instances) and shared-PCM changes.
5. Not planned: CP (duplicate), DX (until the licence is clear), RD (offline pack making, rdpiano code).
