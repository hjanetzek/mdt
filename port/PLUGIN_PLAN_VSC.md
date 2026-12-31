# Plugin source: the rest of PicoVintageSynthCollection, with upstream MDT's VintageSynthCollection as a reference

Planned 2026-12-26. **Decided the same day: the amyx route (section 7)**: the engines as amyx_dsp plugins in an `amyx-vintage` repository, vendored into MDT like amyx-bazzline; sections 2-6 remain the engine notes and the native alternative. How the remaining engines of Michi71's PicoVintageSynthCollection (`PLUGIN_PLAN_PICOVINTAGE.md`, the evaluation) become MDT synth plugins through our plugin API (`PLUGIN_PLAN.md`, API 4) and the engine table's plugin slots (`ENGINES_PLAN.md`), as J6 (`plugins/plugin_j6.cpp`, `third-party/Synth_J6`) and OB (`plugins/plugin_ob.cpp`, `third-party/Synth_OB`) already are. This is a new file rather than an extension of `PLUGIN_PLAN_PICOVINTAGE.md`: that one evaluates the engines, this one plans the work and compares them with upstream MDT's copy.

**Fixed (the user's decision):** we keep our plugin approach and our own third-party copies, and the big changes are on our side. Upstream MDT's integration is not taken: not `vintage_synths/`, not its pages, its mixer bank (`AudioSynthVintage`, `MASTER_MIX_CH_VINTAGE`), its MIDI channels, nor its instrument ids as engines of their own (`USEQ_INS_VSC`, `MIDI_INST_VSC`, `VK_VSC`; since 2026-12-31 upstream's ids and its `vintage.json` are understood and mapped onto the plugin slots: "Upstream compatibility" below). Upstream's `VintageSynthCollection/` library is a reference: for engine fixes, ROM loaders and measurements.

Sources read:
- **Michi71** `plugins/PicoVintageSynthCollection`: our clone at 26260b2 (J6, OB copied from it) and 523cf0d (fetched, 2026-12-07, v1.26.1). Between them only JV changed: `jv_engine.cpp` / `.h` ("pitch bend reaches held notes", the reverb and delay levels refit against Nuked-SC55) and its tools (`tools/jv_extract/jv_calibration.h`, `jv_reverb_cal.py`). Every other engine is the same at both commits, so "Michi71" below means either.
- **Upstream MDT's library** (`MicroDexed-touch/VintageSynthCollection/` on branch `upstream-split`): 546a2125 (the collection, engines from 523cf0d in `upstream/PicoFace{CM,CP,D5,J6,JV,M1,MD,MT,OB,RD,SM,VS}`, adapters `src/adapters/vsc_*.cpp` over `include/vsc_engine.h`'s `vsc::Engine`) and 51ebaba8 (the CM-32L as four parts, key shift, engine fixes). Called **VSC** below. It has 12 engines: no YC (organ) and no DX (licence).
- **positionhigh's ports** (`~/bastel/github/MicroDexed-touch-ports`, 3b9512c): the build of VSC (`vsc.cmake`, Circle `make VSC=1` through `tools/vsc_make.py` -> `vsc.mk`, the weak `vsc_fast_alloc` hooks, implemented only on the Blackbox, `port/blackbox/bbplatform.cpp:140`).

## Summary

- **Wrapper shape:** a per-engine plugin file each, as J6 and OB, on one shared C++ base header (`plugins/pv_plugin.h`: instance placement, the rate converter, silence, the Program and Voices parameters, pitch bend, the CC map, the ROM files). No generic `vsc::Engine` shim: its surface is narrower than our API (see "Wrapper shape").
- **Engine sources:** Michi71 523cf0d for the small engines, with VSC's fixes picked by hand and marked `MDT:` as in Synth_OB; VSC's copies for CM, D5 and JV, where its changes are large and wanted. The ROM loaders come from VSC's adapters (C++ ports of Michi71's Python tools), not its MDT glue.
- **API 5** before the ROM engines: pitch bend, value names for parameters (program names), host file access, a shared, refcounted read-only block for ROM data, a rate converter kernel.
- **Build:** namespaces and prefixes already keep the engines apart (checked: no cross-engine symbol, and none against MDT). Per-object include flags as AMYX's, no `ld -r` / `objcopy --localize-hidden`. munt's `config.h` and `globals.h` share names with MDT headers, so CM gets its include path per object only.
- **Order:** engine fixes for J6 / OB, API 5a (pitch bend, names), MD, SM, MT; then API 5b (files, shared data, rate converter); then VS, JV, M1, D5, CM; RD last, if at all. CP not planned.
- **Effort:** about 24-31 agent-days serial, about 9-11 days with three tracks in parallel.

## 1. What upstream MDT changed in the engines

VSC's `upstream/PicoFace*` (at 51ebaba8) against Michi71's 523cf0d, per engine. **Fix**: we want it in our copy. **Integration**: VSC's MDT glue or Teensy build, not needed. **Policy**: a choice VSC made that we share (removing an engine's own reverb and delays, MDT has those per slot); see the open questions. Paths are relative to `upstream/` in VSC (Michi71: `instruments/`).

### J6 (our `third-party/Synth_J6`, 26260b2 + `MDT:` voice parts)

| Hunk | Kind |
|---|---|
| `src/juno/juno_fx.cpp` `JunoChorus::process`: in I+II (`mono_`) the triangle is shaped into a sine (a 5th-order polynomial). The board low-passes the fast triangle; a triangle made the pitch jump between two values (a trill), a sine sways. Comments in `juno_defs.h:430`, `juno_fx.h:19` (51ebaba8) | **Fix**, sound: take it |
| `src/juno/juno.cpp` `processFloat`: `if (voice_[v].isActive())` before `voice_[v].process()` ("a silent voice costs nothing") | **Fix**, CPU. Ours: `processBegin()` returns `JUNO_VOICES` always and renders all six parts. Return k = the last active voice + 1 instead (as OB's begin does). Check first that `JunoVoice::process()` of an inactive voice returns exactly 0 and moves no state, else the output changes; `MDT_SPLIT_PLUGIN=J6 tests/host/plugin_split.sh` must stay 14 / 14 |
| `juno.h`, `juno.cpp`: `voiceLimit_`, `setVoiceLimit()` (the allocator over voices 0..n-1, the voices above released) | Fix we may want: a Voices parameter (1..6) as OB's; low value at 6 voices |
| `juno_params.cpp:154-160`: `vsc_ftoa()` instead of `snprintf("%+.1f")` ("no %f on the Teensy") | Integration: our plugin has its own labels and numbers |

### OB (our `third-party/Synth_OB`, heavily changed: 32 voices, per-voice RNG, voice parts)

| Hunk | Kind |
|---|---|
| `include/obxf/DelayLine.h:30`: `DELAY_BUFFER_SIZE` 64 -> 32 (every line is `B_SAMPLES` = 16 long, `OVERSAMPLE_FACTOR` 1; half the cache lines walked per sample) | **Fix**, memory and cache: take it. The index arithmetic masks with the size, so the output is the same for any power of two above S + 1 (`static_assert(S < DELAY_BUFFER_SIZE - 1)`: 16 < 31 holds); about 1-1.5 KB less per voice, 30-45 KB at 32 voices. Check bit identity with `plugin_split.sh` |
| `src/OB_Engine.cpp` `renderBlock`: voice by voice per 64-sample chunk, the LFO and smoothers into chunk buffers | Already ours: `processBegin()` / `processPart()` do exactly this (and more) |
| `OB_Engine.h`, `.cpp`: `voiceLimit_`, `setVoiceLimit()`; `ObxfPort.h:56`: `MAX_VOICES` 8 (Teensy 6) | Already ours: `OB_MAX_VOICES` 32, `setPolyphony()` |
| `include/ob_presets.h`: "Prophet" -> "Prophex", "It's an OB-X!" -> "It's an OH-X!" (trademarks) | Not relevant: we don't use these presets (Volkov CC0 instead) |

### MD (Minimoog)

- `moog.h:55`: `activeVoices()` (1 while the voice sounds), a no-op voice limit: accessor, **fix** (we need it for silence).
- `moog_fx.h`, `moog_fx.cpp`: `MoogDelay` and `MoogReverb` removed (their slots play dry, the parameters stay so programs load): **policy**. They are 257 KB of the 258 KB instance (delay 132 KB, reverb 103 KB). Take it: MDT's delays and reverb are per slot. The chorus stays.
- `moog_params.cpp`: `vsc_ftoa`: integration.

### SM (Solina)

- `solina_keyboard.h/.cpp`: `activeKeys()`, `setMaxKeys(n)` (past it a new key takes the furthest-decayed releasing key's gate, else the oldest's, `solina_keyboard.cpp:134`): **fix** for CPU control (49 keys cost 2.5x 10 keys); `solina.h:124`: `activeVoices()`, `voiceCapacity()`, `setVoiceLimit()`: accessors, take them.
- `solina.cpp:305-330`: `vsc_ftoa`: integration.

### VS (Prophet VS)

- `engine.h:277`, `provs_engine.cpp:762-780`: `voiceLimit_` in `layerRange()` (halved for split / double), `setVoiceLimit()` releasing the voices outside: **fix** (a Voices parameter).
- `vs_params.cpp:226`: "%d ms" -> "%dms": integration.
- Not changed by VSC: the writable globals (`gBank`, `gPvmBank`, `gUserRaw`, `gUserMips`, `provs_engine.cpp:45,189,246`); VSC runs one instance. Ours to fix (per engine below).

### MT (Mellotron)

- `engine.h:69`, `engine.cpp:218,375`: `voiceLimit_` in `allocVoice()`, `setVoiceLimit()`: **fix** (Voices parameter).
- `engine.cpp:269`: `if (!in.pcm) return;` (a tape not loaded): **fix**, take it: we may load tapes from SD on the Teensy too.
- `bank.h:33`: `kBank[]` non-const under `VSC_DATA_FROM_SD` (Teensy, PCM from the card): the idea is ours too for the Teensy, the mechanism is integration.

### RD (MKS-20 / MK-80)

- `rd_new_engine.h:88`: `kVoices` 16 on the Teensy (1.4 KB each): integration (a build constant).
- `rom_tables.h:29`: `rd_samples_pk4_{a,b,m}` as pointers under `VSC_DATA_FROM_SD` (allocated only when the ROMs are on the card): **fix** in spirit: on the ports too the bank must be loaded at run time, not linked. 51ebaba8 adds a copy `src/rd_engine/rd_new_engine.h`: integration (an include path).

### JV (JV-880)

- VSC is 523cf0d (the newer JV: take that, not 26260b2).
- `jv_engine.h:271`, `jv_engine.cpp:532-670`: the patch-common reverb / delay (`Reverb`, 114 KB of the 139 KB instance) removed with the per-tone reverb send (`revGain`, `t[82]`), `setSendScale()` -> `setChorusScale()`; the ten patches that route the chorus into the reverb now mix it in: **policy**, take it (see open questions: the per-tone sends are lost; a second output pair for a reverb send would keep them, our API has none).
- `jv_engine.h:73`: `editPatch()` (an edit of the playing patch without rebuilding the effects: no click): **fix**, take it (our parameter edits need it).

### M1

- `m1_fx.h`, `m1_fx.cpp`: reverbs (0-5), early reflections (6-8), stereo / cross delay (9-10) and the delay combinations (25-32) removed, play as No Effect (`m1_fx.cpp`: `if (type <= 10) return nullptr;`); chorus, flanger, phaser, rotary, exciter, EQ stay: **policy**, take it. It also drops most of the FX tables the loader must compute.

### D5 (D-50)

- `d5_patch.h`, `d5_effects.h`, `d5_patch_map.h:498`: the patch reverb (32 types) removed: **policy**, take it. It also removes the 44.1 kHz crash (`Reverb::configure` overran its fixed pool, `PLUGIN_PLAN_PICOVINTAGE.md`).
- `d5_patch.h:186-198`: the tone's three shared LFOs step `kModPeriod` samples at a time (`next_n`, `lfo_pending_`, `flush_lfos()` before a retrigger, `lfo_force_`) instead of every sample ("a quarter of the engine's time"): **fix**, CPU.
- `d5_effects.h` `Chorus`: the sweep's sines computed every `kModBlock` (16) samples and interpolated linearly (error below 1e-4 of the sweep): **fix**, CPU.
- `d5_voice.h:211,540`: `mix_setup()` at note-on (the ring gain, mutes, balance weights, `st_`) instead of per sample: **fix**, CPU, same arithmetic.
- `d5_fastmath.h:99,116`: `always_inline` on `fast_sin` / `fast_cos`: **fix**, CPU.
- `d5_patch.h:403-420`: `set_voice_cap()` / `apply_voice_limits()` (MAX VOICES shared out by key mode): **fix**.
- `d5_effects.h`: `kChorusLine[2][1536]` in `.time_critical` (DTCM), a **writable global**, only under `__not_in_flash` (VSC's Teensy build), with `Chorus::use_line()` (`d5_patch.h:47`): integration, and wrong for us (two D5 instances would share the lines). Never define `__not_in_flash`; on the Teensy our fast memory block (`create_fast()`) holds the lines instead.

### CM (CM-32L, munt mt32emu)

546a2125 and 51ebaba8 change 22 files of `PicoFaceCM/mt32emu/` (summary in VSC's `mt32emu/README.md:145-165`, "the output stays the same to the bit"):
- the control ROM read in place (no 64 KB copy per Synth), the 256 expanded timbres (64 KB) out of `MemParams`, `Synth::setSharedROMData()` (timbres and PCM list once for several Synths, bank M read-only), `setRhythmPartEnabled(false)` (no 32 KB rhythm cache): **fix**, wanted: several CM slots on one ROM.
- `Partial::generateOutput()` in runs up to the next event, `LA32WaveGenerator::generatePCMRun()` / `generateSynthRun()`, `LA32Ramp::quietSamples()` / `skip()`, `TVP::nextPitch()` split into a fast path and `fireTimer()`; partials that don't sound skipped (`activeMask`), the display not updated while rendering: **fix**, CPU.
- `setPartialLimit()`, `setPartialBudget()`: **fix** (a Voices / partials parameter).
- the reverb (`BReverbModel`) removed with its API: **policy**, take it.
- `CM32_FAST_CODE`, `CM32_FAST_DATA`, `CM32_SHARED_RUN_BUFFERS` (`internals.h`: static run buffers shared by all Synths, `PartialManager.cpp:47-51`), `setPartialMemory()` (on-chip memory for the partials, through static allocator state, `Partial.cpp:76-79`): integration (Teensy). Keep `setPartialMemory()` (our fast block can feed it), never define `VSC_TEENSY_HOT`.
- Still in the copy, ours to fix: `rand()` in `TVP.cpp:342` (shared state, and glibc's `rand()` takes a lock in the audio thread), the init-once tables `runLogsin9`, `exp12` (`LA32WaveGenerator.cpp:41,50`), `PAN_FACTORS` / `firstRun` (`Partial.cpp:46`).

### CP (reface CP)

- `mdaEPiano.cpp`, `mdaEPianoInstruments.h`: sample sets from SD (`VSC_DATA_FROM_SD`), `vsc_cp_set()` to export them; `vsc_ftoa`; `reface_cp_chain.h`, `reface_cp_fx.h`: the reverb removed. All integration or policy; nothing for our `Synth_MDA_EPiano`.

### VSC's adapters (`src/adapters/`)

Integration by definition, but four hold engine-side code we want: the ROM loaders, all C++ ports of Michi71's Python tools that run at load time:
- `vsc_m1_rom.h` (307 lines): `m1_rom.py`, `m1_fx_tables.py` and `m1_make_blob.py`'s checks and `fill_assumed()` (`PLUGIN_PLAN_PICOVINTAGE.md` called the FX tables the hard part: done there).
- `vsc_jv.cpp:20-60`: the 20-bit address and 8-bit data descramble of the wave ROMs.
- `vsc_d5.cpp` (crc32, the PCM decoder `decode()` with its 64 K lookup): `d5_rom.py`. Its two lazy statics (`vsc_d5.cpp:74,87`) become locals or the shared block.
- `vsc_cm.cpp:140-260` `CMBank`: SHA-1 identification (any file names), unscramble into 16-bit words, one PCM and control image for all instances (a function-local static singleton: ours becomes the host's shared block).
- `vsc_rd.cpp:30-100`: the sample ROM descramble (`rd_descramble.py`, `rd_make_rom.py`); the packs (`pack_p0..15.rdp`) are still made offline by Michi71's `tools/rd_extract`.

VSC's generated data is committed and usable as is: `generated/PicoFaceVS/provs/gen/wavetables.h` (320 KB, the 127 waves from the harmonic table: no numpy in our build), `rom_tables.h`, `pvm_state.h`; `generated/PicoFaceRD/rd_chip_tables.cpp` (600 KB, chip constants from rdpiano, licence unverified); `generated/PicoFaceCM/TablesData.inc`; `generated/PicoFaceD5/d5_pcm_table.h`.

## 2. API 5 (MDT, additive, before the engines that need it)

Older descriptors load unchanged (`MDT_PLUGIN_API_MIN` stays 2).

**5a (with the first new engine):**
- `void (*pitch_bend)(void *inst, int16_t bend)`: -8192..8191. MDT: an `ENGINE_PLUGIN` branch in `handlePitchBendDevice()` (`MicroDexed-touch.ino:5771`, today Dexed only), the sequencer's bend if it has one, the slots' test aid `plugin bend S V`. Bend range: each engine's own (J6, OB, MD, VS, JV, D5 have one in the patch or as a parameter). For voice parts the bend goes through `begin()` into a block value, as the LFO (`plugin_api.h`'s rules already say so). J6 and OB implement it at once (both engines have `setPitchBend()`).
- `void (*channel_pressure)(void *inst, uint8_t value)`: VS (pressure per voice), JV, M1 and D5 use aftertouch. Cheap to add with bend; MDT routes `handleAfterTouch` as bend.
- `const char *(*value_name)(void *inst, uint8_t index, int16_t value, char *buf, uint8_t len)`: a name per value at run time (NULL: `mdt_param.values` or numbers). Needed for programs whose names come from the user's files (JV's 192 in rom2, M1, D5's `.syx`, VS's `.syx`, CM's 128 timbres) and gives J6 / OB / MD their program names too (`PLUGIN_PLAN.md` "Not done yet": the custom draw function; this covers the common case with no drawing). The page shows up to its field width; `plugins.json` keeps saving numbers.

**5b (before VS and the ROM engines):**
- **Files** in `mdt_host`: `long (*file_size)(const char *path)`, `long (*read_file)(const char *path, void *dst, size_t offset, size_t n)`, `int (*list_dir)(const char *dir, void (*cb)(void *ctx, const char *name, long size), void *ctx)`. Called from `create()` or `background()`, never `render()`. MDT implements them over `SD` (the Teensy, the ports' FatFs over a directory: `--sd port/host/sd`, Android's app storage). A plugin's folder: **`/VINTAGE/<NAME>/`, the folder names VSC uses** (`JV880`, `M1`, `D50`, `CM32L`, `MKS20`, `PROPHETVS`, `MELLOTRON`, `VSC_SD_ROOT`, VSC's `src/vsc_core.cpp:93-110`), so one card serves both builds (open question). `port/tools/sdcontent.py` makes the empty folders with a README naming the files.
- **Shared read-only data:** `const void *(*shared_get)(const char *key, size_t size, int (*fill)(void *mem, void *ctx), void *ctx)` and `void (*shared_put)(const char *key)`: a refcounted block per key, PSRAM on the Teensy, the heap on the ports, filled once by the first instance (from `create()` / `background()`), freed with the last. Two JV slots cost one 4 MB copy; four CM slots one PCM (what VSC's `CMBank` does). The fill runs without the audio lock (it takes seconds on the Teensy: the loaders after 2f651bd); the plugin reports progress through `background()` and its status.
- **A status line:** `void (*status)(void *inst_owner, const char *text)` or a `status()` call on the descriptor: "MISSING: JV880/jv880_rom2.bin" on the Synth Plugins page in red, as `plugin_message` does for memory. A plugin without its files creates, renders silence and says why.
- **A rate converter kernel** in `plugin_dsp`: 4-point Hermite (VSC's core uses cubic Hermite over the last four native frames, `vsc_core.cpp:195`), a native-rate FIFO carrying the fraction (128 frames at 48 kHz are 85.3 frames at 32 kHz). For JV, D5, CM (32 kHz), M1 (31.25 kHz), RD (20 or 32 kHz per patch: the ratio changes at a program change). A polyphase version later if the Hermite's images are audible (JV's and D5's PCM at 32 kHz have content near 16 kHz).
- **SysEx: not in 5b.** CM (MT-32 timbre dumps, game music), D5 and VS banks come as `.syx` files from SD through the file calls. A `sysex()` call later if a MIDI use comes up (open question).

## 3. The wrapper

### Shape

**Per-engine plugins on one shared base**, not a generic `vsc::Engine` shim:
- `vsc::Engine` (`vsc_engine.h`) offers params as floats 0..1 with a step count and a display string, programs by index and name, a voice limit, `render()` of exactly 64 frames into floats, `load(FileIO, dir, rate)` with `std::string` / `std::vector`, flash copies (`vsc_flash_*`), fast-allocation hooks. It has no integer parameters with ranges and value names (our page and `plugins.json` save names and integers), no voice parts, no background step, no fast block, and its contract is "every engine loaded at boot and kept forever" (`newFast<T>()` "never deleted", `CMBank` a static singleton). A shim over it would give every engine 0..127 bars and number-only programs and would hide the parts that OB showed are worth it (2.3x at 32 voices, `PLUGIN_PLAN_PICOVINTAGE.md` "Done: OB").
- Each engine's plugin file (`plugins/plugin_<id>.cpp`, about 250-400 lines as J6 / OB) owns its parameter table (names up to 10 characters, value names up to 6, the engine's CC map), its programs, its silence rule and its parts.
- **`plugins/pv_plugin.h`** (new, from what J6 and OB repeat): placement-new of the engine into the instance and its destructor; `host->sample_rate` into the engine, or the rate converter for a native-rate engine; the silence tail (no sounding voice for N blocks, plus a tail time for an engine's chorus); the float -> int16 output through `dsp`; Program / Bank / Voices parameter helpers; pitch bend and pressure; the ROM-file helpers over API 5b (read a file of an expected size into the shared block, a status line). A template over the engine type with a small traits struct, or plain helpers: decide with MD, the first user.
- **The ROM loaders** live next to the engines in our third-party copies (`third-party/Synth_JV/src/jv_rom.cpp` etc.), lifted from VSC's adapters with their `vsc::FileIO` calls replaced by a small reader interface the plugin passes in (over API 5b), so the engine library has no MDT dependency.

### Several instances

Our rule: all state in the instance, any number of slots per plugin (`plugin_api.h`). Per engine below; the general fixes:
- init-once tables written at `init()` (J6's `JunoFilter::table_` today, SM's `SolinaSineTable`, JV's `kBSpline[128][4]` `jv_engine.cpp:67`, CM's `runLogsin9` / `exp12` / `PAN_FACTORS`, RD's `addrTbl`, `s_env_ram`, `s_rdn_exp_base`, `rd_new_engine.cpp:23-35`): they write the same values every time, but a second `create()` writes them while another slot renders: a data race (ThreadSanitizer reports it). Make them `constexpr` tables, or fill them once at registration (`plugins_setup()`, before any render), never in `init()`.
- writable shared state (VS's banks and user waves, D5's `g_loop_ram`, CM's `CMBank`, munt's `rand()`): into the instance, or into the shared block (API 5b) when it is read-only after loading.
- statics used only by the RP2350's second core (RD's `s_rdn_worker_*`, `rd_new_engine.cpp:607-612`): unused on our builds (the worker is off unless `TARGET_RP2350` / `PICO_BUILD`); leave them, check with the size check (`PLUGIN_PLAN.md` step 7).

## 4. Per engine

Costs: the evaluation's estimates (% of one core per instance at full polyphony: M7 / Pi 4's A72 / A7 phones) and its desktop measurements (Threadripper, % of one core), `PLUGIN_PLAN_PICOVINTAGE.md` "The engines"; OB's measured desktop cost (10.4 us per voice per 128-frame block, about 9x on the A7) calibrates them. The ports run at 48 kHz (`port/sample-rate.mk`), 9 % above the 44.1 kHz of the estimates; the 32 kHz engines render fewer native frames plus the converter. VSC publishes no measurements ("a first guess, not measured on the hardware", its README).

### MD: Minimoog Model D

- **Source:** Michi71 (`instruments/PicoFaceMD`), plus VSC's `activeVoices()` and the delay / reverb removal (hunks above), marked `MDT:`. `MOOG_HOST_BUILD`, `SAMPLING_RATE` = MDT's rate as J6's `MDT:` change (`moog_defs.h:61`: 44100 fixed; the chorus line is sized from it: size it for 48000), `setSampleRate(host->sample_rate)`.
- **VSC's adapter** (`vsc_md.cpp`, 69 lines, via `vsc_family.h`): `Moog` per block, mono voice 2x oversampled, FX slots set dry at load; 25 programs; no ROM.
- **Plugin:** Program (25, names via `value_name`), the 62 `kMoogParams` (types, steps, labels, CCs: the J6 recipe), Glide etc. from the table; mono, so no Voices and no parts. Pitch bend: `Moog` has it.
- **Instances:** no writable statics (evaluation): any number. Instance about 2 KB without the delay / reverb (258 KB with).
- **Cost:** ~10-15 / 3-5 / 8-12 %; desktop 0.54 %. Cheap everywhere; no parts (one voice).
- **Licence:** clean GPL-3 (the ladder from BelaMiniMoogEmulation, "no copyright").
- **Effort:** 1-1.5 days including `pv_plugin.h`'s first version.

### SM: Solina String Ensemble

- **Source:** Michi71 + VSC's key limit and accessors. `SOLINA_HOST_BUILD`, rate as MD.
- **VSC's adapter** (`vsc_sm.cpp`, 30 lines): 8 programs, 26 parameters by name only, `setVoiceLimit()` = keys.
- **Plugin:** Program (8), a hand-written table for the 26 parameters (`solinaParamNames`, `solina.cpp:254`: names only, so ranges and labels are ours), Keys (1..49, default 16 on the Teensy, 49 on the ports). CC 1 to the ensemble depth or vibrato (choose with the table).
- **Instances:** `SolinaSineTable::tab_` / `inited_` (`solina_dsp.h:243-245`): fill once at registration or make it constexpr. Then any number.
- **Cost:** 15-40 / 3.5-14 / 10-40 % (10 vs 49 keys); desktop 0.7-1.75 %. Parts: no (a divide-down organ: the dividers are shared, keys are envelopes on shared oscillators).
- **Denormals:** SM decays into denormals and builds without `-ffast-math`: flush-to-zero around the plugin's render (whether the ports' audio threads already set FTZ / DAZ is to check) or a guard in the envelopes.
- **Licence:** GPL-3 header, BSL-1.0 string-machine models (compatible).
- **Effort:** 0.5-1 day.

### MT: Mellotron

- **Source:** Michi71 + VSC's voice limit and the `!in.pcm` guard. The 10 tapes, `src/data/mello_*.cpp` (7.78 MB, 22.05 kHz int16, CC BY 4.0, Taijiguy's recordings), built in on the ports as VSC does (`sources_builtin`).
- **VSC's adapter** (`vsc_mt.cpp`): tape per track, PC 0-9; on the Teensy the PCM from `/VINTAGE/MELLOTRON` (`generated/PicoFaceMT/vsc_mt_bank_sd.cpp`, `tools/make_sd_samples.py`).
- **Plugin:** Tape (10, names), the 14 `setParam` values with our table, Voices (1..16). Mono engine to L and R.
- **Instances:** none to fix (`kBank[]` const, 3.9 KB instance).
- **Cost:** 2-4 % / negligible. No parts.
- **Data and licence:** CC BY 4.0: the credit must be shown (the plugin page's info line or the About text) and kept in the copy's README. 7.8 MB more in every port binary (the Pi's kernel image, the APK, the packages): acceptable, or from SD on every target with API 5b (open question). Teensy: from SD into PSRAM (needs API 5b and 8 MB of PSRAM for all tapes; one tape at a time otherwise).
- **Effort:** 1 day (ports, built in); +0.5 day for the SD path.

### VS: Prophet VS

- **Source:** Michi71 + VSC's voice limit; the generated `wavetables.h`, `rom_tables.h`, `pvm_state.h` from VSC's `generated/PicoFaceVS` (or regenerated by Michi71's `tools/vs_data/gen_data.py` once, committed: no Python in our build).
- **VSC's adapter** (`vsc_vs.cpp`, 121 lines): INIT only plus every `.syx` in `/VINTAGE/PROPHETVS` (`Engine::loadVsSysex`), interleaved stereo render, pitch bend.
- **Plugin:** Program (INIT + the `.syx` programs, names via `value_name`), a curated table of the 116 program fields (`vs_params.cpp` has kinds and ranges: the oscillator waves A-D, the joystick mix, envelopes, filter, LFOs, the mix envelope's points; about 60-70 of them on the page, the rest only through programs), Voices (1..8), the joystick on CC 1 / CC 2 or two parameters, pressure (API 5a).
- **Instances:** `gBank`, `gPvmBank`, `gPvmNames`, `gUserRaw`, `gUserMips` (about 55 KB, `provs_engine.cpp:45-46,189-191,246-247`): the user waves (`gUserMips`, read while rendering) into the instance (about 40 KB more each) or the shared block written only before any instance uses it; the program banks into the instance (a slot's bank is its own). Then any number.
- **Cost:** 25-35 / 7-12 / 25-40 %; desktop 1.5 %. **Parts: yes, later** (8 voices, modulation every 32 samples in `begin()`; the A7 needs it at 8 voices beside MDT).
- **Licence:** GPL-3; `tools/vs_data/vs_wave_harmonics.txt` is derived from the ROM waves (smoothed magnitudes and phases, no ROM bytes): the grey zone of the evaluation, unchanged. Factory `.syx` banks: the user's.
- **Effort:** 2-3 days (+1 for parts). Needs API 5a (names, pressure) and 5b (files) for its programs; without 5b it is an INIT-only synth.

### JV: JV-880

- **Source: VSC's copy** (= 523cf0d, the newer engine, + the reverb removal + `editPatch()`). Plus the descramble from `vsc_jv.cpp` into `third-party/Synth_JV/src/jv_rom.cpp`. `tools/jv_extract/jv_calibration.h` and `jv_tone_map.h` are needed headers (include path, as VSC's json).
- **VSC's adapter** (`vsc_jv.cpp`, 397 lines): `jv880_rom2.bin` (256 KB), `jv880_waverom1.bin`, `jv880_waverom2.bin` (2 MB each), descrambled at load; 32 kHz native; 192 patches (bank A, B, user) from rom2; tone parameters edited through `editPatch()`; 24 voices (16 on the Teensy).
- **Plugin:** Bank (Internal A / B, the card or user if present) and Program (64 each, names from rom2 via `value_name`), the common controls (cutoff, resonance, envelope, level, the chorus scale) as offsets onto the playing patch's tone bytes (VSC's `Field` table, `vsc_jv.cpp:329-360`, shows which bytes), Voices (1..24). Pitch bend (523cf0d: reaches held notes), mod wheel, pressure.
- **Shared data:** the 4.25 MB ROM view in the shared block (`jv::RomView` points into it); the instance then about 25 KB (139 KB with the reverb).
- **Instances:** `kBSpline[128][4]` (`jv_engine.cpp:67`, rebuilt in `init()`): constexpr or filled once. Then any number on one ROM copy.
- **Cost:** 25-40 / 7-10 / 25-35 % at 24 voices; desktop 4.4 % (synthetic data; the reverb was in that number). **Parts: yes** (24 voices; the free-running phases and the chorus in begin / mix).
- **Licence:** the engine is Michi71's (no SPDX header in the engine files: ask or rely on the repository's GPL-3); calibrated against giulioz/jv880_juce (non-commercial, not vendored; the committed calibration headers are measurements). ROMs: the user's.
- **Effort:** 2 days (+1 for parts), after API 5b.

### M1: Korg M1

- **Source:** Michi71's engine with VSC's FX removal (or VSC's copy: the same engine files apart from `m1_fx.*`), plus VSC's `vsc_m1_rom.h` (the C++ loader, 307 lines) into `third-party/Synth_M1/src/m1_rom.cpp`.
- **VSC's adapter** (`vsc_m1.cpp`, 545 lines): IC36..IC43 (8 x 512 KB), IC30 (or IC26 / IC20), the two Rev 19 OS halves (found by content), an ALL DATA `.syx`; FX tables computed at load; 31.25 kHz native; programs and combinations (a combination is up to 8 timbres: one slot plays it whole, as the M1 does); a 64 K-word FX memory per instance (`fxMem_`, 128 KB).
- **Plugin:** Mode (Program / Combi), Program (100 / 100, names from the `.syx`), the edits VSC exposes as offsets on the program (`vsc_m1.cpp:452-508`: volume, rotary, tune, VDF cutoff and its EG, the amp EG, velocity, vibrato and filter MG), Voices (1..16; a double program takes two per note).
- **Shared data:** PCM 4 MB + IC30 + OS tables (`m1::RomTables`) in the shared block; per instance 10 KB + the FX memory.
- **Instances:** the engine is clean; the adapter globals of Michi71's bridge (`M1_Bridge.cpp:32-42`) are not taken.
- **Cost:** 12-20 / 3-5 / 12-18 %; desktop 0.7-1.0 % (synthetic). Parts: probably not worth it (the EG every 650 samples is cheap, 16 voices at 31.25 kHz); measure first.
- **Licence:** OS disassembly; the converter tools MIT; 33 effects an algorithmic port with assumed values (`fill_assumed()`).
- **Effort:** 2-3 days, after API 5b.

### D5: D-50

- **Source: VSC's copy** (the reverb removal, the LFO-block, chorus-sweep and `mix_setup()` speed-ups, the voice cap) without `kChorusLine` (`__not_in_flash` never defined). The PCM decoder from `vsc_d5.cpp` into the copy (`third-party/Synth_D5/src/d5_rom.cpp`), its statics made local. Header-only engine (VSC's json: no sources).
- **VSC's adapter** (`vsc_d5.cpp`, 564 lines): IC30 + IC29 (256 KB each; IC22 only for names), `.syx` banks parsed at load (`patch_from_bytes`), 8 built-in presets (`d5_presets.h`), per-sample `next_stereo()` into 64-frame blocks, 32 kHz native.
- **Plugin:** Program (the 8 built-in + the `.syx` patches, names), the panel's common edits (VSC's page set shows which), Voices (1..16, shared out by key mode).
- **Shared data:** 512 KB PCM; `g_loop_ram` (`d5_patch_map.h:202`, 44 KB, built from the PCM at load): shared block when it is read-only after loading, else into the instance. Instance about 80 KB (164 KB with the reverb).
- **Cost:** 50-65 / 10-20 / 40-70 % before VSC's speed-ups (the LFOs alone were "a quarter of the engine's time"); desktop 1.2-3.3 % (16 voices, 32 kHz). **Parts: yes** (the heaviest after RD on the A7): the tone's shared LFOs step in `begin()`, the voices per part, EQ and chorus per tone in `mix()`; a per-sample engine, so the voice loop must be turned into per-block runs first (VSC's `next_stereo()` per sample): 1-1.5 days of its own.
- **Licence:** own LA engine; `d5_synth_voice.h:108-109,220` says the cutoff path is "ported from munt": keep an LGPL attribution (compatible). The envelope clock calibration against a plugin "of unclear licence" (`doc/PROJEKTSTAND.md:69`): measurements, note it.
- **Effort:** 2-3 days (+1-1.5 for parts), after API 5b.

### CM: CM-32L

- **Source: VSC's mt32emu** (shared ROM data, rhythm off, the run-based rendering, partial limits, no reverb; `README.md` lists it), not upstream munt as the evaluation proposed: VSC already did the multi-instance and memory work munt lacks, and our slots want exactly its shape (one part per Synth). Plus `rand()` -> a per-Synth LCG (`TVP.cpp:342`), the init-once tables once, `CMBank` -> the shared block. LGPL-2.1-or-later: keep `COPYING.LESSER.txt`, `AUTHORS.txt`, the headers, mark our changes.
- **VSC's adapter** (`vsc_cm.cpp`, 591 lines): control ROM v1.02 and PCM found by SHA-1 (any names), unscrambled once for all parts, one `Synth` per part with `setExternalPCMData`, `setSharedROMData`, `setRhythmPartEnabled(false)`, BIT16S renderer, 32 kHz, partial budget 48 over four parts on the Teensy.
- **Plugin:** one CM plugin, each slot one part (MDT's slot = one MIDI channel: the "four parts" of VSC are four slots here, up to `NUM_PLUGIN_SLOTS`); Program (the 128 timbres of the control ROM, names via `value_name`), Partials (reserve / limit), level, pan inside the part. A Drums mode (the rhythm part on) as a later option. munt renders int16 stereo; it goes through the converter to the host rate.
- **Shared data:** 1 MB PCM + 64 KB control + the 64 KB expanded timbres (`SharedROMData`); per Synth about 66 KB + the partials (632 bytes each on 32-bit).
- **Cost:** too heavy for the M7 beside MDT (evaluation; VSC's Teensy runs it with 16 partials in RAM1 and a 48-partial budget, unmeasured) / 5-10 / 25-50 % on the A7. Parts: **no** (munt's partial manager, polys and the part structure are serial; splitting partials would need munt's internals reworked). On the ports each slot is its own task, so four parts already spread over the audio threads.
- **Licence:** LGPL-2.1-or-later (compatible: §3 lets us apply the GPL). ROMs: the user's; ship SHA-1s only.
- **Effort:** 3 days, after API 5b.

### RD: MKS-20 / MK-80

- **Source:** Michi71 (`PicoFaceRD`) + VSC's run-time bank pointers; VSC's descramble (`vsc_rd.cpp`). Packs: Michi71's `tools/rd_extract/rd_make_packs.py` (about 430 lines, needs the parameter ROMs and `RD200_B.bin`) run once by the user; a C++ port is a project of its own.
- **VSC's adapter** (`vsc_rd.cpp`, 321 lines): 16 patches (8 MKS-20, 8 MK-80), each at 20 or 32 kHz (`kRates`, `rateNow()`), integer accumulation in 64-frame blocks, the bank of the patch's ROM set.
- **Plugin:** Program (16), the effects (`RD_VintageFX`: chorus, tremolo, EQ), Voices (1..32). The converter's ratio follows the program.
- **Instances:** the init-once tables (`addrTbl`, `s_env_ram`, `s_rdn_exp_base`) once; `std::vector` in `loadPack` only in `create()`; the worker statics unused.
- **Cost:** 50-70 / 12-18 / 40-55 %, about one 480 MHz core; desktop 3.1 % (synthetic). Parts: possible (integer voices into an accumulator), measure first.
- **Licence: the open one.** `rd_packs_data.h` "copyright shared" with rdpiano and MAME; `rdn_env_table` copied from rdpiano's `sound_chip.cpp`; VSC's `generated/PicoFaceRD/rd_chip_tables.cpp` (600 KB) chip constants from that emulator; rdpiano's licence unverified (its README says "GPL"). Check before anything goes into MDT.
- **Effort:** 3-4 days after API 5b, plus the licence check and the user's offline pack step. Last, and only if the licence is clear.

### CP: reface CP (not planned)

MDT has mda-EPiano and its Rd I data (`third-party/Synth_MDA_EPiano`; the CP's `mdaEPianoData.h` differs in 2 of 422,418 samples). The other five sample sets are of unknown provenance (`tools/cp_sampleprep/README.md`), and VSC's CP is mostly the reface CP effect chain (`reface_cp_chain.h`, `reface_cp_fx.h`) around the same engine. If wanted later: the effect chain as a plugin over our mda-EPiano, not the samples. Its `mdaEPiano` class collides with MDT's own (both global): a namespace first.

### Outside this plan

- **YC** (reface YC organ): in Michi71, not in VSC. The evaluation's second candidate; it fits the same base (one writable global, `yc_wavetable_ram`). A separate small step if wanted.
- **DX** (RDX): still blocked by the missing upstream licence (VSC left it out too).

## 5. Build

### Symbol collisions

Checked 2026-12-26: MD, SM, MT, JV, VS, M1 and RD (VSC's copies) compiled with the host g++, their external symbols compared: no symbol defined by two engines, none in MDT's tree or the other third-party engines. The engines are namespaced (`provs::`, `vs::`, `mello::`, `jv::`, `m1::`, `d5::`, `MT32Emu::`) or prefixed (`Moog*`, `Solina*`, `Rdn*` / `RD_*`; the unscoped globals are `kMoog*`, `moog*`, `solinaPrograms`, `rdn_env_table`). D5 is header-only in `d5::`. The silent kind of clash (two inline or template definitions of one name, which the linker merges without a word) needs a global class name in two engines: only our OB has generic global names (`Voice`, `Filter`, `LFO`, `Mixer`, `juce::Random`), and none of the new engines or MDT defines those (MiniSub's `Voice` is in an anonymous namespace). CP's `mdaEPiano` would collide with MDT's: not planned.

So **no `ld -r` / `objcopy --localize-hidden` / `-fno-gnu-unique` step** (positionhigh's `vsc.cmake:9-77`), which would need a relocatable link per engine in three build systems and the PlatformIO script. Instead:
- OB's obxf headers into `namespace obxf` in our copy (a cheap `MDT:` change, before the third engine with a `Voice` arrives).
- A check script, `port/tools/symclash.py`: `nm` over the engine objects of a build, fails on a symbol (strong or weak, demangled) defined in two libraries. Run in the host CI build. 15 minutes of work now saves an ODR hunt later.

### Headers and per-object flags

munt's `config.h` and `globals.h` have the names of MDT headers (`MicroDexed-touch/config.h`). Quoted includes find the including file's own directory first, so neither side picks the other's today, but a global `-I` for munt's directory would be fragile. So each new engine's include directories and defines go **per object**, as `AMYX_OBJS` / `AMYX_INCLUDE` / `AMYX_FLAGS` (`port/app/mdt/mdt-sources.mk:49-57`, the Makefile's target-specific `INCLUDE +=`, PlatformIO's `library.json` `build.flags`). Only the plugin file needs the engine's public include directory (and with munt's: the plugin file includes MDT's `config.h` before any munt header, or the include goes through a small `cm_api.h` of our own). Each engine also defines `SAMPLING_RATE`, `I2S_BUFFER_WORDS`, `SAMPLES_PER_BUFFER` in its own defs header: they stay inside its objects.

### The three build systems and the Teensy

- **Circle** (`port/app/mdt/mdt-sources.mk`): per engine an `*_OBJS` list with its `*_INCLUDE` / `*_FLAGS`, the plugin object in the plugins line, the source directories in `MDT_VPATH`. Object names must be unique across engines (`engine.o` is MT's and others': prefix them as `amyx_*.o`, or VPATH picks the first).
- **Host and Android** read the same lists (`port/host/core/HostCore.cmake:28`, `mk_read`); per-object flags need the same treatment AMYX got there. Android: `port/android/CMakeLists.txt` and `build.gradle.kts` use the host's lists: check after each engine that `port/tools/android-build.sh` still builds (CLAUDE.md: keep both in step).
- **Teensy** (`MicroDexed-touch/platformio.ini`, 18 environments): each engine a library in `third-party/Synth_<ID>` with a `library.json` (flags, `srcDir`), added to `pio_scripts/flashmem_libs.py`'s `LIBS` (code to `.flashmem`, tables to `.progmem`). The Teensy environments don't define `SYNTH_PLUGINS`, so the plugins compile to nothing there; but PlatformIO's dependency finder compiles a library whose header is included anywhere (it doesn't evaluate `#ifdef`), so every engine must **compile for the M7** in all 18 environments: `port/tools/teensy-build.sh` after each engine (about 40 s per environment), and once with `-f "-D SYNTH_PLUGINS"` on both reference environments. Per the user: RAM budgets ignored (per-user plugin builds later).
- **Which can't run on any Teensy:** none is excluded by memory alone with 16 MB of PSRAM and the ROM data loaded from SD (VSC runs all twelve on the Teensy, unmeasured). By CPU beside MDT: **CM, RD and D5** are beyond the M7 (estimates 50-70 % and "too heavy"), **JV** at 25-40 % and **M1** at 12-20 % need the ROMs in PSRAM (4-4.25 MB each). So: `PLUGIN_MD`, `PLUGIN_SM`, `PLUGIN_MT`, `PLUGIN_VS` in `config.h` under `SYNTH_PLUGINS` like J6 / OB; `PLUGIN_JV`, `PLUGIN_M1`, `PLUGIN_D5`, `PLUGIN_CM`, `PLUGIN_RD` under a second flag, `SYNTH_PLUGINS_ROM` ("plugins that need large user data and more CPU than a Teensy has"), which the ports' builds set beside `SYNTH_PLUGINS` (`mdt-sources.mk:74`) and no Teensy environment does. They still compile for the M7 (`teensy-build.sh -f "-D SYNTH_PLUGINS -D SYNTH_PLUGINS_ROM"`), so a per-user Teensy build can try them.
- **Fast memory:** no weak `vsc_fast_alloc` hooks: our API's `fast_size()` / `create_fast()` give a plugin RAM2 on the Teensy and the heap elsewhere; D5's chorus lines and CM's first partials use it.
- **Tests without ROMs:** CI has no ROMs. Each ROM plugin's `.sim` test checks the missing-files path (create, the status line, silence, no crash; `plugins.json` keeps the program); a local test with the user's ROMs (`MDT_ROM_DIR` or the SD directory) checks level, voices, a program change and the parts' bit identity (`plugin_split.sh`). The `.sim` tests of the no-ROM engines run in CI as J6's and OB's.

## 6. Order and effort

Agent-time estimates (a day: about 6-8 hours of agent work with builds and tests), each step with its commit(s) split by kind (engine copy / MDT fix / plugin / port build), the MDT part separate from the port part.

| # | Step | Effort | Needs | Parallel |
|---|---|---|---|---|
| 0 | J6: chorus I+II sine, begin's k = last active + 1 (check identity), Voices; OB: `DELAY_BUFFER_SIZE` 32, `namespace obxf`; `symclash.py` | 3-5 h | - | with 1 |
| 1 | API 5a: `pitch_bend`, `channel_pressure`, `value_name`; MDT routing (`handlePitchBendDevice`, aftertouch), the page's value names; J6 / OB / AMYX implement; test aid; Teensy compile | 1 day | - | with 0 |
| 2 | MD + `pv_plugin.h` | 1-1.5 days | 1 | - |
| 3 | SM | 0.5-1 day | 2 | with 4, 5 |
| 4 | MT (built in on the ports; CC BY credit) | 1 day | 2 | with 3, 5 |
| 5 | API 5b: files, shared block, status line, Hermite converter kernel, `/VINTAGE/` folders in `sdcontent.py`, a test plugin reading a file | 1.5-2 days | 1 | with 3, 4 |
| 6 | VS (globals into the instance, generated waves, `.syx` programs, curated fields) | 2-3 days | 5 | with 7, 8 |
| 7 | JV (VSC copy, loader, shared ROM, converter) | 2 days | 5 | with 6, 8 |
| 8 | M1 (loader from `vsc_m1_rom.h`, FX section reduced) | 2-3 days | 5 | with 6, 7 |
| 9 | D5 (VSC copy, decoder, `.syx`) | 2-3 days | 5 | with 10 |
| 10 | CM (VSC's mt32emu, one part per slot, shared ROM, `rand()`) | 3 days | 5 | with 9 |
| 11 | Voice parts: JV, VS, D5 (D5's per-sample loop into runs first) | 3-4 days | 6, 7, 9 | per engine |
| 12 | RD (after the licence check; the user's offline packs) | 3-4 days | 5 | last |
| - | MT and others from SD on the Teensy (per-user builds) | 0.5-1 day each | 5 | later |

**Total:** about 24-31 agent-days serial (without RD: 20-27). With three tracks in parallel (worktrees, `port/tools/worktree.sh`, `MDT_TEST_PORT` per worktree): steps 0-2 about 3 days, then 3 / 4 / 5 in parallel (2 days), then 6-10 in two or three tracks (5-6 days), parts and RD after: **about 9-11 days.** Conflicts between tracks are only the registry lines (`plugins.cpp`, `config.h`, `mdt-sources.mk`, `flashmem_libs.py`): trivial merges. Then per engine: the Pi with the real hardware (CPU per core with two heavy slots), the S5 mini's measurement for the parts (`tools/plugin_poly.py`), and the Teensy hardware for MD / SM / MT / VS before anything goes upstream.

## 7. The amyx route (decided 2026-12-26: the engines as amyx plugins) (amyx-plugins' assessment, 2026-12-26)

The user asked whether the engines should rather be built in amyx (github.com/hjanetzek/amyx), as amyx_dsp plugins, so one source runs on MDT (through `plugins/plugin_amyx.cpp`, as the Resonator and Bazz), the ESP32-S3 board, LV2 and later CLAP. The amyx-plugins session's assessment, checked against `dsp/amyx_dsp.h` (API v9):

- **Fit:** good.
  - **Parameters:** float min/max/default, stepped/enum, groups, labels, short labels, scale points; `param_str(mem, ...)` gives runtime value names (a Program parameter with names from the user's ROM / .syx).
  - **Presets:** `num_presets` / `preset_name` / `load_preset` are static (fine for MD's 25, OB's banks); a `preset_name_ex(mem, ...)` with a runtime count is possible in v10.
  - **MIDI:** pitch bend `pitch_bend(mem, semitones)`; channel pressure via v9 `note_expr(-1, PRESSURE)` or raw `midi()`; MPE via `note_on_ex` / `note_expr`.
  - **Voice parts** (v6, at most 16 parts; JV's 24 / OB's 32 voices grouped per part) and `background()` exist.
- **Limits:**
  - the board caps a slot at 32 parameters (MD's 62, VS's 60-70 need a curated set there, or a raised cap);
  - amyx renders at the host's rate and any block size, so fixed-64-frame engines need a FIFO (+ the v5 `latency` field), and the 32 / 31.25 kHz engines a resampler, which amyx doesn't have yet (our Hermite one would go to amyx's `dsp/`).
- **ROM and file data: nothing in amyx today.** Proposed **API v10 host services**, close to our API 5b:
  - a host table at init;
  - `file_size` / `read_file` / `list_dir` (init / background only);
  - a refcounted shared read-only block per key (heap on Linux, PSRAM on the ESP);
  - `status(text)` ("MISSING: ...").
  Per host: MDT maps them onto its SD; LV2 onto a data directory (`~/.local/share/amyx/<NAME>/`); the board has no SD, so **no ROM engines on the board**.
- **ESP32-S3** (2x LX7 240 MHz, 8 MB PSRAM, about 3-4x slower than the M7):
  - MT yes, with a few tapes only (7.8 MB of 8 MB PSRAM);
  - MD probably one instance (measure);
  - SM with a key limit (8-10);
  - VS maybe 2-4 voices with parts;
  - JV / M1 / D5 / CM / RD no.
  The board gets MT / MD / SM / VS-lite; the rest targets MDT's ports and LV2.
- **Build:**
  - an out-of-tree repository **`amyx-vintage`** (amyx as a submodule, `AMYX_EXTRA_PLUGIN_DIRS`), like amyx-bazzline. GPL-3 engines are fine there (amyx stays MIT; bundled as GPL-3). DX skipped (no licence); RD only after the licence check;
  - LV2: one `.so` per bundle with hidden visibility (isolated by construction);
  - MDT and the firmware: one image, so namespaces plus `symclash.py` as in section 5, with the engines' statics moved into the instance (`mem`);
  - per-plugin defines and flags via `AMYX_EXTRA_<p>_DEFINITIONS` / `_CXX` (munt's `config.h` per object);
  - MDT vendors amyx-vintage with `port/tools/amyx-import.sh`, like amyx-bazzline;
  - plugin_amyx.cpp maps bend / pressure / per-note onto amyx's calls (our API 5a, host side only).
- **Effort on amyx's side:** v10 host services + shared data + status about 1.5-2 days; resampler + fixed-block FIFO helper in amyx's `dsp/` 0.5-1 day; optionally `preset_name_ex` and the board's parameter cap about 0.5 day. Nothing blocks MD / SM / MT; v10 and the resampler block the ROM engines.
- **Order on this route:**
  1. amyx-vintage with MD, SM, MT (no ROMs; MT's tapes built in), in parallel with v10;
  2. VS;
  3. JV, M1, D5, CM (after v10 + resampler);
  4. voice parts where measured worthwhile;
  5. RD last.
  The per-engine work in section 4 carries over; the MDT glue gets smaller (one adapter instead of a plugin file per engine), and LV2 / presets / TTL come with it.
- **J6 and OB:** stay native in MDT for now; move later once MD / SM / MT prove the route. J6 is the more useful one to move (a Juno-60 on zynthian via LV2); zynthian has OB-Xf natively already.
- **CLAP:** not built in amyx yet (planned; v9's events are CLAP-shaped), so "LV2 and CLAP" is LV2 for now.

**Comparison with sections 2-6:** the engine work (statics into the instance, ROM loaders, MDT: fixes, rates) is the same on both routes. The amyx route moves the API additions (5a / 5b) into amyx's ABI (v10) plus plugin_amyx.cpp's mapping, and replaces the per-engine MDT plugin files and `pv_plugin.h` with amyx plugin code that also builds for LV2 and the board. It costs a dependency on amyx's release cadence and the board's limits (32 parameters) for the engines meant to run there. **Recommended if the user wants LV2 / board targets:** amyx-vintage, MD / SM / MT first; v10 started by the amyx session on its user's go-ahead.

### Done: MD (2026-12-26, step 1 of the amyx route)

**amyx-vintage** (`~/bastel/github/amyx-vintage-md`, branch `md`, amyx 3ebfcfeb, API v10; not pushed):
- `third_party/PicoFaceMD`: Michi71's engine at 523cf0d (identical at 26260b2), the engine only (`include/moog`, `src/moog`), its GPL-3 LICENSE, a README with the changes:
  - `MDT:` `activeVoices()` (VSC's accessor). Not taken: VSC's no-op voice limit, its `vsc_ftoa` (integration), **its removal of the delay and reverb** (kept, see below).
  - `amyx:` the effects' lines no longer arrays sized for 44.1 kHz inside the object: `Moog(rate, fxMem)` takes the init rate and the caller's memory (`MoogFx::memFloats(rate)`), so the chorus, delay and reverb fit any rate (the reverb's combs scale with it; upstream cut the last combs to the 44.1 kHz buffers above 44.1 kHz). The voice was rate-correct already (`init(rate)`). **No resampler.**
  - `amyx:` `setDelayReverb(on)` (the delay and reverb slots dry while off; switched on, they start from silence), `setPitchBendNormalised()`, `fxActive()`.
- `plugins/md`: `md.c` (the adapter, strict C) and `md_engine.cpp` (the engine behind a C interface, placement-new into `mem`). `display_name` "MD".
  - **Parameters:** the engine's 62 less the bend range, plus `delay_reverb`: 62, in the panel's order and units (knobs 0..10, Tune -5..+5, Cutoff -4..+4, Frequency -7..+7, switches, rotary switches by position with the engine's labels), labels / short labels (API v8), groups of at most four (Control, Modulation, Osc 1-3, Mixer 1-3, Filter, Kbd Ctrl, Filter Env, Loud Env, Output, Voicing, Keyboard, FX, Chorus, Delay, Reverb). Defaults: program 0 (Fat Bass). The bend range is the host's (amyx bends in semitones); the engine's stays at its most, 12.
  - **FX default: `delay_reverb` off.** MDT has a reverb and two delays per slot, LV2 hosts have their own; the original is dry; 24 of the 25 programs ship with empty slots; and VSC removed them for the same reasons. The chorus is unaffected. With it on, Shine On plays as programmed. The lines stay allocated either way (about 257 KB at 44.1 kHz, 280 KB at 48 kHz): `mem_req()` can't depend on a parameter.
  - **Presets:** the 25 programs as amyx presets (and MIDI program change); the switch isn't part of them. Upstream's "Taurus Bass" is named "Pedal Bass" (a product name).
  - **MIDI:** notes (no velocity: a gate, as the original), pitch bend, the engine's CC table through `midi()` (1, 5, 7, 65, 71, 74, ...), 64 sustain, 121 reset controllers, CC 20 (its bend range) ignored. No pressure use (the engine has none).
  - **Silence:** `is_silent` once the voice has ended and the output stayed below -100 dB for 50 ms (1.5 s while an effect runs), decided on a 16-frame grid from the last wake-up: independent of the host's block size and of the host skipping.
  - **Statics:** none writable (checked: no `.data` / `.bss` in the objects); everything in `mem`. Instance: 280 KB at 48 kHz.
- Checks: `amyx-dsp check md` 13-14 pass, 2-3 warn, 0 fail (warns: the `delay_reverb` switch's buffer clear is a control-event burst, ~13 us host / >1/2 ESP block; `exp2f` per sample in the engine; ESP estimate ~30-33 % steady, worst ~100-130 % of a 32-frame block). ctest 26/26 (table and strict), `lv2_bitexact` md case (glide, chorus, bend, CCs, program change, delay_reverb, a release into silence; 44.1 and 48 kHz, six host periods) bit-exact, TTL checks, LV2-only build, lv2lint (only "no foaf:mbox"), the board firmware in espressif/idf:v5.4.1 (registry ok, esp-lint: warnings only, nothing soft-double in process). `vintage_test` removed.
- Render check (amyx-dsp offline): an A4 on one triangle 440.000 Hz at 44.1 kHz, 440.001 Hz at 48 kHz; bend +2 st 493.876 Hz at both; all 25 presets sound; Shine On with `delay_reverb` off: dry, mono, tail 0.0085 rms at 0.7-1 s; on: stereo (side 0.048), tail 0.07 rms, the same at both rates.
- Cost: host harness 4.2 us per 32 frames at 48 kHz (0.6 % of a core), ESP estimate 41 % mean (one instance on the board, probably). No board profile yet (`amyx-dsp profile` needs the board).

**MDT** (worktree `vsc-md`):
- `port/tools/amyx-import.sh --vintage [DIR|URL] [--rev REV] [PLUGIN ...]` vendors amyx-vintage's plugins into `third-party/Synth_AMYX_Vintage` (GPL-3: LICENSE, NOTICE, VERSION with the commits; amyx-vintage's layout `plugins/<id>`, `third_party/<engine>`; generated translation units `src/amyxv_<id>_*`; MDT's README, `library.json`, `include/amyx_vintage.h` kept). The plugins compile against Synth_AMYX's `amyx_dsp.h` (API 8; md's v10 `display_name` is compiled out there).
- API 5 (`PLUGIN_PLAN.md`): `pitch_bend`, `channel_pressure`; routing in `handlePitchBendDevice()` / `handleAfterTouchDevice()`; test aids `plugin bend CH V`, `plugin pressure CH V`. `plugin_amyx.cpp`: bend in semitones via an adapter-side `Bend` parameter (`AX_BEND`, 0..12, default 2) or 2; pressure as `D0` to `midi()`.
- The plugin `MD` (`PLUGIN_AMYX_MD`, the registry's last): 64 MDT parameters (Program with six-character names, Bend, then md's 62: knobs 0..100, Tune / Cutoff / Frequency in hundredths so the programs' detunes survive, the rest by position), its own CC map and program change via `midi()`.
- Builds: `AMYXV_OBJS` / `AMYXV_INCLUDE` in `mdt-sources.mk` (Circle, host, Android through HostCore.cmake); PlatformIO via `library.json` and `flashmem_libs.py` (code and tables to flash).
- Tests: `plugins_md.sim` (registered, a note, silence, a preset, the bend moves the pitch: a triangle's brightness 8 -> 33 an octave up, 2 down, another channel's bend ignored, the switch: a delay slot dry while off, repeats when on, CCs, pressure, plugins.json); `plugins.sim` six plugins; all 17 `.sim` pass; `MDT_SPLIT_PLUGIN=MD plugin_split.sh` 7/7 identical (no parts: render() in every mode).
- Desktop cost (audioprof, 480 / 48000, one held note against none): 24 us per 128-frame block dry, 34 us with delay and reverb on.
- Builds (2026-12-26): desktop, Circle (`kernel8-rpi4.img`, MD linked; built against the main checkout's circle-stdlib: the worktree's has no newlib), Android arm64-v8a (`mdt.apk`), all 18 Teensy environments (`port/ci/teensy.sh`; the library compiles for the M7 everywhere), and `teensy-build.sh -f "-D SYNTH_PLUGINS"` on psram-capacitive and progmem_capacitive (RAM1 free for local variables 196256 / 170528). Not tried on the Pi or the Teensy hardware.
- Not done: `init_ex` (amyx v10 host services) in `plugin_amyx.cpp`: Synth_AMYX's `amyx_dsp.h` is API 8, so it needs Synth_AMYX re-imported at amyx 3ebfcfeb first (modal_res with it); it comes with the ROM engines. J6 / OB `pitch_bend` (API 5) not wired yet.

Deviations from section 4: the delay and reverb kept (behind the switch) instead of removed; no `pv_plugin.h` (the amyx adapter instead); the bend range moved to the host (amyx) / the MDT adapter; no `value_name` (MDT's program names are the adapter's six-character list).

### Done: SM (2026-12-27, step 1 of the amyx route)

**amyx-vintage** (`~/bastel/github/amyx-vintage-smmt`, branch `smmt` on origin/main e067f74, amyx 3ebfcfeb, API v10; not pushed):
- `third_party/PicoFaceSM`: Michi71's engine at 523cf0d (identical at 26260b2; `include/solina`, `src/solina`, the CC table `include/sm_cc_map.h`), its GPL-3 LICENSE (string-machine's models: BSL-1.0), a README with the changes:
  - `MDT:` VSC's `activeKeys()`, `setMaxKeys(n)` (the furthest-decayed releasing key's gate, else the oldest's), `activeVoices()` / `voiceCapacity()` / `setVoiceLimit()`. Not taken: `vsc_ftoa` (integration).
  - `amyx:` **statics:** `SolinaSineTable` a constant table (`static constexpr`, the values the original's `init()` computed with `sinf`, bit for bit), no `tab_` / `inited_`. **Rate:** the engine followed `setSampleRate()` everywhere but the ensemble's three delay lines, arrays sized for 48 kHz (cut above it); now `Solina(rate, ensembleMem)` with the caller's memory (`Solina::memFloats(rate)`). Same output as the original at 44.1 and 48 kHz (within 2e-21, the flush below). No resampler. **Denormals:** a `flush()` per filter (one-poles, biquads, DC blockers, the phaser's all-passes; |x| < 1e-20 to 0), once per 16-frame block; a released bass envelope below the gate's threshold to 0. The original's output held 72k denormal samples in a 6 s test (the idle keyboard groups' filters and every tail), ours none. `setPitchBendSemitones()` (+-12).
- `plugins/sm`: `sm.c` (strict C) and `sm_engine.cpp`. `display_name` "SM".
  - **Parameters:** the engine's 26 in natural units (switches; %; Crescendo 5 ms..1.5 s and Sustain 20 ms..4 s, log; Tune +-1 st; tremolo 3..9 Hz, chorus 0.3..0.9 Hz; Ensemble Tone 2.9..11.8 kHz, log; phaser 0.05..8 Hz, log; the voicing -20..+60 st: the ranges of the engine's own display), labels / short labels, grouped by the panel's sections (Bass, Registers, Output, Ensemble, Modulation, Phaser, Voicing, Keys; at most four, consecutive), plus **keys** (1..49, default 49: the most keys sounding at once). Defaults: program 0 (Violin).
  - **Keys:** all 49 (C2..C6, notes outside folded in by octaves as the instrument's MIDI front end); the key limit is the cheap CPU control (49 keys cost about 3x 4 keys, below).
  - **Presets:** the 8 programs (and program change, modulo 8); keys stays.
  - **MIDI:** notes (a gate: no velocity), pitch bend on the master oscillator (every key), the instrument's CC map through `midi()` (7, 64, 72, 73, 74, 80..85 and 102..107 the registers, 92..95, 108..119, 3; 120, 121, 123). CC 1: nothing (the instrument has no playable vibrato; its table has none).
  - **Blocks and silence:** the engine renders 16-frame blocks (its phaser and keyboard work per block): `process()` renders whole ones and keeps the rest (block-size independent: `amyx-dsp check` n=1..64 identical, and the LV2 bit-exactness for any period). `is_silent` once no key sounds and the output stayed below -100 dB for 50 ms.
  - **Statics:** none writable; instance 7.6 KB at 44.1 kHz (the ensemble's lines with it).
- Checks: `amyx-dsp check sm` 15 pass, 1 warn (ESP estimate 34-36 % steady at 49 keys' stimulus, worst ~104 % of a 32-frame block: the board would need the key limit), 0 fail; ASan build: pass. ctest 26/26 (table, and a strict-FP build), `lv2_bitexact` sm case (bass and registers, a program change under a held note, bend, the phaser, CC registers, the key limit, the sustain pedal, a release into silence; 44.1 and 48 kHz, six host periods) bit-exact, TTL checks, LV2-only build, lv2lint (only "no foaf:mbox"), the board firmware in espressif/idf:v5.4.1 (registry ok; esp-lint: warnings only, nothing soft-double in process).
- Render check (amyx-dsp offline, viola alone, ensemble off): A4 440.000 Hz at 44.1 and 48 kHz; bend +2 st 493.876 Hz at both; all 8 presets sound (a C major chord: 0.025-0.053 rms, stereo).

**MDT** (worktree `vsc-smmt`):
- The plugin `SM` (`PLUGIN_AMYX_SM`): 29 MDT parameters (Program with six-character names, Bend, then sm's 27: switches, levels in %, the times and rates as knobs 0..100 on amyx's curves (AX_EXP for the log ones), Tune in cents, the voicing in tenths of a semitone so the programs' values stay exact, Keys 1..49), its own CC map and program change via `midi()`.
- Tests: `plugins_sm.sim` (registered, parameters, a chord sounds and the slot turns silent, a preset, the bend moves the pitch (the viola's saw: brightness 100 -> 176 an octave up, 80 down), another channel's bend ignored, the key limit (a four-note chord: peak 6 at Keys 1, 12 at 49), CCs, plugins.json); `MDT_SPLIT_PLUGIN=SM plugin_split.sh` 7/7 identical (no parts: render() in every mode; Full Strings with the bass, the phaser, a bend, released to silence).
- Level: faithful to the engine, quiet for one key (a single viola note peaks at 1 % of full scale on MDT's meter, a four-note chord 5-12 %): the engine leaves headroom for 49 keys and a soft limiter at -3 dB.
- Desktop cost (audioprof, 480 / 48000, one thread, Full Strings): 26 us per 128-frame block with 4 keys, 36 us with 10, 82 us with all 49 (1.0 / 1.4 / 3.1 % of a block); 0.2 us silent.

### Done: MT (2026-12-27, step 1 of the amyx route)

**amyx-vintage** (`smmt`, as SM):
- `third_party/PicoFaceMT`: Michi71's engine at 523cf0d (identical at 26260b2; `include/mello`, `src/mello/engine.cpp`) and the key click (`src/data/mello_click.cpp`, 548 samples, CC BY 4.0, unchanged), GPL-3 LICENSE, a README (source, licence, the credit, the changes):
  - `MDT:` VSC's `setVoiceLimit()` / `voiceCapacity()` and the `!pcm` guard in `startVoice()`. Not taken: VSC's non-const `kBank[]` (its Teensy loader).
  - `amyx:` **the tapes from files:** `bank.h`'s `Instrument` describes a recording (`file`, `samples`, the zones) without a `pcm` pointer, one const bank for every instance (`src/data/mello_tapes.cpp`, CC BY 4.0: derived from the recordings' generated files, generated by `tools/mt_tapes.py --bank`; the zones identical to VSC's `vsc_mt_bank_sd.cpp`); each `Engine` gets the PCM through `setTapePcm(i, pcm)`, `tapeInUse(i)` says whether a voice plays it; no voice and no key click from a track without a loaded tape, or one the selector mutes.
- **Tapes: source and format.** The collection carries Taijiguy's recordings (Mellotron M400S #500, 1973, CC BY 4.0; cut by Michi71 to attack plus a crossfaded loop, one per three keys, `tools/mt_sampleprep`) as generated C++ arrays, `instruments/PicoFaceMT/src/data/mello_*.cpp` (7.78 MB). `tools/mt_tapes.py COLLECTION [ROOT]` writes them as the plugin reads them: `ROOT/MELLOTRON/<TAPE>.RAW`, raw 16-bit LE mono PCM at 22.05 kHz, the names upstream MDT's VSC uses on its card (byte-identical with its `make_sd_samples.py`: one card serves both), plus `CREDITS.txt`; `--tapes WORDS`, `--list`; `--synth ROOT`: test tapes (a sine per key zone at its root, the real layout and sizes). The tape data is not committed (7.4 MB; CC BY would allow it, but not in a code repository or its binaries): README "MT's tapes" and NOTICE document making and installing them and the credit.
- `plugins/mt`: `mt.c` (strict C; the GCC / Clang `__atomic` builtins: MDT's Circle build finds libstdc++'s C++-only `stdatomic.h` first, also for C) and `mt_engine.cpp`. `display_name` "MT".
  - **Loading (API v10 host services, after `oot_rom.c`):** `init_ex` keeps the host table and asks for the work; `background()` lists `MELLOTRON/` (case-insensitive names, sizes checked against the bank), publishes the tapes found as a bit mask before `status()` (the runtime labels of `tape_a/b/c`: the bank's names for the tapes found, "" for the others), and loads the three tracks' tapes on demand into shared blocks (key `mt/<tape>`, so every instance in the process uses one copy), each published with a release store. The audio side (process() and note-on, one thread) hands them to the engine; a tape no track uses any more is let go once no voice plays it (the audio side acknowledges, the next `background()` puts the block). `background()` does nothing until a tape parameter or a program change asks (cheap: MDT calls it every `loop()`).
  - **Status:** "loading" in `init_ex`, "MISSING: MELLOTRON/<TAPE>.RAW" (the first missing one of tracks A, B, C), "ERROR: ..." for a wrong size or a failed read, "" when every track's tape is there. Without files the plugin inits and renders silence; v2..v9 hosts get stub services (silence).
  - **Parameters:** tape_a / tape_b / tape_c (0..9, RUNTIME_LABELS, defaults flute, three violins, cello), track (0 A .. 1 B .. 2 C, between: both), the engine's other 13 in the panel's units (%, Pitch +-200 ct, Attack 1..500 ms and Release 5 ms..3 s log, Limit, Rewind 0..2 s), voices (1..16). Groups Tapes, Output, Motor, Keys, Tape.
  - **MIDI:** notes with velocity (it matters with Velocity up), pitch bend (semitones, the engine's range at 12), program change 0..9 (track A's tape, as the instrument), the instrument's CC map through `midi()` (3, 7, 12, 13, 64, 71, 72, 73, 74, 120, 123).
  - **Rate:** the engine steps through the 22.05 kHz tapes at the host rate (32.32 fixed point per voice, linear interpolation: its own way, as at 44.1 kHz); no resampler. 32-frame control blocks rendered whole (block-size independent). Mono to L and R.
  - **Silence:** `is_silent` once no voice sounds and the output stayed below -100 dB for 50 ms.
- Checks: `amyx-dsp check mt` (with test tapes) 17 pass, 1 warn (`reset()` re-inits the engine: a 9.8 us control-event burst, >1/2 ESP block), 0 fail, "host services never called from process()"; ASan build: pass; a harness of two instances on amyx's posix host services: one shared block per tape, a tape let go after its last voice ended, the last reference freed with the instance. `lv2_bitexact` mt case on test tapes in a data root of its own (tracks by CC, a tape change and a program change loaded in background(), velocity, bend, sustain, the tape limit; 44.1 and 48 kHz, six periods) bit-exact; with the LV2 worker in sync mode bit-exact too (a threaded worker loads asynchronously: the offline host renders faster than the load). TTL, LV2-only, lv2lint, firmware (as SM; on the board the stubs: silence).
- Render check (test tapes, wow / flutter / drag off): A4 440.000 Hz at 44.1, 48 and 96 kHz; bend +2 st 493.876 Hz; G2 97.999, C4 261.64, F5 698.457 Hz (zone roots transposed +-1 semitone).

**MDT** (worktree `vsc-smmt`):
- `plugin_amyx.cpp` (MDT): `init_ex` with a host table per instance on the SD card's `/VINTAGE` (file_size; read_file looping over short device reads, short only at EOF; list_dir; no "..", no absolute paths), shared blocks refcounted per key across all instances (`extmem_malloc`: PSRAM on the Teensy, the heap on the ports; a spinlock, held through a fill so a second caller waits), an instance's references dropped by `destroy()`, status copied (two buffers) and logged. Runtime labels become MDT's value names at each `status()` (the configuration's six-character names where amyx names a tape, "-" where it names none). background() runs after init_ex in create()'s warm-up (so a slot starts with its tapes loaded), then from `loop()`.
- Plugin API 6 (`PLUGIN_PLAN.md`): `status(inst)`; the Synth Plugins page shows it in the title row as it changes; `plugin S` ends with `status=TEXT`.
- SD paths: Teensy SD (FAT) and the ports' `sd_posix.cpp` (a directory, names case-insensitive as on FAT) take `/VINTAGE/MELLOTRON/...` alike; MT matches the listed names case-insensitively too.
- The plugin `MT` (`PLUGIN_AMYX_MT`): 19 MDT parameters (Tape A with the tapes' six-character names, Bend, Tape B, Tape C, Track 0..100, levels in %, Pitch in cents, Attack / Release as knobs on amyx's curves, Limit, Rewind 0..100, Voices), its own CC map via `midi()`.
- Synth_AMYX re-imported at amyx 3ebfcfeb (API 10; `amyx-import.sh` follows amyx's new layout: `dsp/mpe`, amyx-mi's `amyx/` shadowing stmlib's files, modal_res's rate check upstream), Synth_AMYX_Vintage at amyx-vintage 5a1b038 with its `tools/` (`mt_tapes.py` for users and tests).
- Tests: `plugins_mt.sim` (`# sd:` in `run.sh`: the flute's test tape on the card; the status names the missing tapes, the flute sounds at its pitch: brightness 33 at A4, 134 an octave up, 9 down, a missing track and tape silent (no click), a tape change loads, CCs, plugins.json); `plugins.sim` (8 plugins; MT on a card without tapes: MISSING, "-", silence); `MDT_SPLIT_PLUGIN=MT plugin_split.sh` 7/7 identical (no parts).
- Desktop cost (audioprof as SM, test tapes): 3.8 us per 128-frame block with 4 voices on track A, 7.1 us with 8 keys at A+B (16 voices): 0.14 / 0.27 % of a block; 0.1 us silent.
- Builds (2026-12-27, SM and MT together): desktop; Circle (`kernel8-rpi4.img` with both, against the main checkout's circle-stdlib as MD's); Android arm64-v8a (`mdt.apk`); all 18 Teensy environments (`port/ci/teensy.sh`: the library compiles for the M7 everywhere, no engine left out) and `teensy-build.sh -f "-D SYNTH_PLUGINS"` on psram-capacitive and progmem_capacitive (plugin_amyx.cpp with the host services on Teensy SD / extmem; RAM1 free for local variables 193952 / 168192). All 19 `.sim` pass (`MDT_TEST_PORT=5189`); `plugin_split.sh` for SM and MT 7/7 each. Not tried on the Pi or the Teensy hardware.
- Credit: `port/README.md` "MT's tapes" (making them, where they go on the card and for LV2, the CC BY 4.0 attribution and `CREDITS.txt`), Synth_AMYX_Vintage's NOTICE / README.

## Upstream compatibility (ids, vintage.json) (2026-12-31)

The user's decision: upstream's songs and performances load here unchanged. We move our ids, not upstream's (the user is the only user of ours).

**Ids.** Upstream numbers the collection's engines (`VintageSynthCollection/include/vsc_config.h`, `VSC_ID_*`: 0 reface CP, 1 Juno-6, 2 Minimoog, 3 Solina, 4 OB-X, 5 Prophet VS, 6 Mellotron, 7 MKS-20, 8 JV-880, 9 D-50, 10 M1, 11..14 the CM-32L's four parts) and gives each a sequencer code `USEQ_INS_VSC + id` (67..81) and a MIDI instrument `MIDI_INST_VSC + id` (19..33, the device byte 51..65), fixed whichever engines a build has. This tree had put its own there; they moved to the top of the byte:

| | before | now |
|---|---|---|
| sequencer: LXR Drums' note voice (`USEQ_INS_LXRDRUMS`) | 67 | 200 |
| sequencer: plugin slots 1..8 (`USEQ_INS_PLUGIN`) | 68..75 | 201..208 |
| MIDI instrument: LXR Drums (`MIDI_INST_LXR_DRUMS`, `_NOTE`) | 19, 20 | 200, 201 |
| MIDI instrument: plugin slots 1..8 (`MIDI_INST_PLUGIN`) | 21..28 | 202..209 (device bytes 234..241) |
| upstream's engines (`USEQ_INS_VSC`, `MIDI_INST_VSC`) | (ours) | 67..81, 19..33 as upstream's |

- `vsc_ids.h` defines `VSC_ID_*` with upstream's names and values (unless upstream's `vsc_config.h` is there).
- An upstream code plays **the first plugin slot holding the engine's plugin** (`engine_vsc_row()`, engines.h; the sequencer through `engine_by_useq()`, targeted notes such as the MIDI file player's through `engine_midi_target()` in `midi_routing.h`), nothing without one (`MIDI_INST_SILENT`). The plugins: Juno-6 `J6`, Minimoog `MD`, Solina `SM`, OB-X `OB`, Mellotron `MT`; the others have none yet and stay silent (VS, JV, M1, D5, CM, RD, CP: as they come, one line each in `engine_vsc_plugin()`). The sequencer names the codes by the collection's codes, whether a slot holds the plugin or not: "VINT MD", short "VMD" (CM: C1..C4).
- **useq.txt** has the line `INSTIDS 2` (the numbering) since. A file without it (every older file, upstream's too) is upstream's when it uses a code 76..81, or when its performance has `vintage.json` and neither `plugins.json` nor `lxrdrums.json`; then its codes stay. Otherwise it is this tree's old numbering: converted while loading (tracks, TAPE1-4, FX INS values, FX targets: 67 -> 200, 68..75 -> 201..208). `port/tools/useq_ids.py` converts a card once with the same rules (port/README.md, "Instrument ids"). FX INS takes codes up to 208 now (it stopped at 66 before: LXR and the slots weren't reachable).

**vintage.json.** Upstream's per-engine settings (`dexed_sd.cpp` `load_sd_vintage_json()` on `upstream-split`): per engine key (`vsc::key()`: `juno6`, `minimoog`, `solina`, `obx`, `mellotron`, ...) `program`, `midi` (0 OMNI, 1..16, 17 OFF), `vol` (0..100), `rev`, `dly1`, `dly2` (0..100), `pan` (`PANORAMA_MIN..MAX`, 20 the centre), `voices` (0: the build's default), `key` (a key shift, -36..36). Upstream writes every engine, used or not.
- A performance without `plugins.json` (upstream's) gets them imported after its song is loaded (`load_sd_vintage_json()` in our `dexed_sd.cpp`; the test aid `plugin vintage N [all]`): an engine on a MIDI channel, or one the song plays (its code on a track, TAPE1-4, an FX INS or target), takes the slot already holding its plugin, else the first empty slot that takes it (memory, a mixer strip; slots 3-8 need a strip of an engine left out of the setup). Our own performances (with `plugins.json`) ignore a `vintage.json`; saving writes `plugins.json`, so the import happens once.
- The mapping, done for MD, SM, MT:

| vintage.json | MD (`minimoog`) | SM (`solina`) | MT (`mellotron`) |
|---|---|---|---|
| `program` | Program (0): the 25 programs, upstream's order | Program (0): the 8 programs, upstream's order | Tape A (0): the ten tapes, upstream's bank order; Track (4) = 0, track A, as upstream's program change |
| `midi` | the slot's MIDI channel (the same encoding) | the same | the same |
| `vol`, `rev`, `dly1`, `dly2` | the slot's volume and sends (0..100) | the same | the same |
| `pan` | the slot's pan (new 2026-12-31: a balance, upstream's law: the far side 1 - \|pan\|) | the same | the same |
| `voices` | (monophonic: none) | Keys (28, 1..49; upstream's voice limit is the keys sounding) | Voices (18, 1..16) |
| `key` | ignored (no key shift in the plugins) | ignored | ignored |

  The curves differ slightly: upstream sends the reverb through `volume_transform()`, ours linearly (the slots' as before); the volume uses the same curve. Upstream's engine parameters beyond the program aren't in `vintage.json`, so nothing else to map. J6 and OB play upstream's codes but aren't imported yet (their program lists aren't upstream's: J6's patches and OB's Volkov bank, VSC's own presets): next, with a program map if wanted.
- **Keep for the import:** the amyx-vintage plugins' program order (MD's `moogPrograms`, SM's `solinaPrograms`, MT's bank `kBank`) as upstream's VSC has it; MDT's adapter lists (`kMdPrograms`, `kSmPrograms`, `kMtTapes` in `plugin_amyx.cpp`) in the same order; the parameter indices above (the importer uses them: append new parameters).
- Tests: `tests/host/ids.sim` (performances by `ids_sd.sh`: the codes, an upstream code with and without MD, upstream's performance with its `vintage.json`, this tree's old file converted, INSTIDS files), `tests/host/useq_ids.sh` (the converter).

## Open questions for the user

1. **Engine reverbs and delays:** follow VSC and remove them (MD, JV, D5, M1, CM; the choruses and ensembles stay) and use MDT's per-slot sends? It saves 100-250 KB per instance and their CPU; the cost is JV's per-tone reverb sends and D5's / M1's reverb as part of a patch. The alternative: keep them behind a flag per engine (off by default).
2. **SD folder layout:** VSC's `/VINTAGE/<ENGINE>/` (one card for both builds) or our own (`/ROMS/<NAME>/`)? (MT uses VSC's `/VINTAGE/MELLOTRON/` and its file names: one card for both builds.)
3. **Plugin names:** the collection's codes (`MD`, `SM`, `MT`, `VS`, `JV`, `M1`, `D5`, `CM`, `RD`), as `J6` and `OB`? VSC uses altered names ("JW-880", "LA-50", "M-ONE", "CN-32L 1-4", "SD/MKX-20", "PROPHEX VS", "MELLATAPE", "REFINE CP", `vsc_core.cpp:93-110`) to avoid trademarks; the codes avoid them too.
4. ~~**Mellotron data:**~~ decided 2026-12-27: files everywhere (the SD card's `/VINTAGE/MELLOTRON`, the LV2 data root), on demand ("Done: MT").
5. **RD:** worth doing at all, given the offline pack step and the rdpiano / MAME-derived tables of unverified licence?
6. **CM:** SysEx (MT-32 timbre dumps, game music) needs an API call: wanted? A Drums mode (the rhythm part)?
7. **CP and YC:** CP stays out (duplicate of our mda-EPiano)? YC as a separate small plan?
8. ~~The route~~: decided 2026-12-26, the amyx route (section 7).
