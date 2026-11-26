# Plugin source: Mutable Instruments Plaits

Evaluated 2026-11-26 for `PLUGIN_PLAN.md`: which existing port is the best start for Plaits (the macro oscillator after Braids, firmware 1.2: 24 models) as a compiled-in MDT plugin? Clones in `~/bastel/cynthian/plugins/` (shallow, unmodified; paths below relative to it):
- `eurorack` (pichenettes/eurorack, f4cfa76, 2026-10) and `stmlib` (pichenettes/stmlib, d18def8): the original, the reference.
- `squares-and-circles` (eh2k), `cardputer-plaits` (neon-xx), `AudibleInstruments` (VCVRack, without its `eurorack` submodule), `AudioSynthPlaits` (laamaa), `PLAITS` (poetaster, the Plaits library of arduinoMI).

## Verdict

Base the plugin on the original: `eurorack/plaits/dsp` and `resources.*` from firmware 1.2, plus 15 stmlib files, with a few marked changes (about 10 lines, plus the code placement). Nobody has packaged Plaits as a library MDT could just use. `cardputer-plaits` comes closest: the original 1.2 code with three marked changes and a polyphonic MIDI wrapper. `squares-and-circles` is the best reference for the Teensy: Plaits 1.2 with MIDI polyphony on a Cortex-M7, with cycle counts and memory figures. Its code is not reusable as is (file-static state, its own engine API). Plaits' DSP is already almost plugin-ready: it has no hardware access, the voice is an object, its memory comes through an allocator, and only one writable global (`stmlib::Random`) needs fixing.

The cost: a Plaits voice takes about 9 times the CPU of a Braids voice, about 5-7 % of the Teensy each, and 25 KB of RAM per voice as it stands. Default 4 voices, at most 8. The PSRAM build has room for all 8; the progmem build fits 4 unless the voice is trimmed (see Memory).

## Candidates

| Port | Licence | What it is | Changes against the original | Fit |
|---|---|---|---|---|
| [pichenettes/eurorack](https://github.com/pichenettes/eurorack) `plaits/` + [stmlib](https://github.com/pichenettes/stmlib) | MIT (every file) | the firmware (STM32F373, 48 kHz, 12-frame blocks), 1.2: 24 models | none | **the base** |
| [eh2k/squares-and-circles](https://github.com/eh2k/squares-and-circles) `lib/plaits`, `app/SYNTH/plaits/plaits.cpp` | per-file MIT headers, no repository licence; README: "the firmware as a whole is for personal use only" | alternate firmware for the O_C on a Teensy 4.0; Plaits 1.2 as engine SYNTH/Plaits: a CV voice plus 4 MIDI voices; very active (2026-11-24) | 48 kHz, 24-frame blocks, `kCorrectedSampleRate = kSampleRate` (`lib/plaits/dsp/dsp.h:47`); `Voice` takes an `Engine*` and renders float (`lib/plaits/dsp/voice.h:165-175`): one engine per voice, built by placement new when the model changes; LPG `hold` for held keys (`dsp/envelope.h`); `kTriggerDelay 0`; `FLASHMEM` on the LPC words; `JON_CHORDS`; a single-string engine for MIDI voices (`plaits.cpp`, `SingleStringEngine`) | the reference for the Teensy: CPU numbers, MIDI semantics, memory tricks; copy ideas, not code |
| [neon-xx/cardputer-plaits](https://github.com/neon-xx/cardputer-plaits) | MIT (port and vendored code: `LICENSE`, `THIRD_PARTY_NOTICES.md`) | ESP32-S3 (M5Stack Cardputer) synth: 1-8 voices of Plaits 1.2, ladder filter, ADSRs, MIDI; 2026-11, not yet tried on hardware | the DSP unchanged; 3 changes marked `PLAITSPUTER` (`lib/mutable/README.md`): ARM asm only on `__arm__`, `IN_RAM` only on ARM, `user_data.h` stub; 48 kHz with the 47872 Hz tuning (4.6 cents sharp); voices on 2 cores share `stmlib::Random` | the cleanest Plaits-as-a-library: a model for our import. Its wrapper holds the LPG open and adds its own envelopes (not the Plaits sound) |
| [VCVRack/AudibleInstruments](https://github.com/VCVRack/AudibleInstruments) `src/Plaits.cpp` | GPL-3+ (`src/`), MIT (Plaits code) | VCV Rack "Macro Oscillator 2", 16 polyphony channels | Plaits 1.0 (16 models) through VCV's fork; 16 full voices of 16 KB each (`Plaits.cpp:47-49`); 12-frame blocks at 48 kHz, resampled to the engine rate (`Plaits.cpp:52, 238`, speex SRC) | reference for the resampling option only |
| [laamaa/AudioSynthPlaits](https://github.com/laamaa/AudioSynthPlaits) | **none** | a Teensy Audio object (2020), one voice | Plaits 1.0; runs the 48 kHz code at 44.1 kHz unchanged (1.5 semitones flat); calls `Voice::Render(..., 128)` (`src/synth_plaits.cpp:18`) into 24-float buffers (`src/plaits/dsp/voice.h:228`): an overflow | no: buggy, old, no licence |
| [poetaster/PLAITS](https://github.com/poetaster/PLAITS) (of [arduinoMI](https://github.com/poetaster/arduinoMI)) | MIT | Arduino library; "plaits works fine on the RP2350 only"; an ESP32-S3 example in arduinoMI | from v7b1/mi-UGens: 1.0 plus two 1.2 engines (`src/plaits/dsp/voice.inc:40-60`, `kMaxEngines 18`), single-TU build (`plaits_all.cpp` over `.inc`), blocks 32/64 (`dsp.h`), `kSampleRate` outside the namespace | no: a mixed old version |

Seen, not cloned: [sourcebox/mi-plaits-dsp-rs](https://github.com/sourcebox/mi-plaits-dsp-rs) (Rust, MIT, 1.2; not C++), [v7b1/mi-UGens](https://github.com/v7b1/mi-UGens) (SuperCollider, GPL-3; `MiPlaits.cpp:36,75` makes `kSampleRate` a global set to the server's rate), [masseyis/plaits-vst](https://github.com/masseyis/plaits-vst) (JUCE, 16 models, 1-16 voices; MIT by README, no licence file), [dominikglaser/millstone](https://github.com/dominikglaser/millstone) (JUCE, MIT, 8 voices of 3 Plaits), [Reece4000/macro_oscillator_ii](https://github.com/Reece4000/macro_oscillator_ii) (JUCE, AGPL-3), [DMDaudio/plaits-on-models](https://github.com/DMDaudio/plaits-on-models) (11 engines in fixed point, for the Elektron Model:Cycles), [peterall/eurorack-prologue](https://github.com/peterall/eurorack-prologue) (Korg logue SDK), [hemmer/PlaitsPatchInit](https://github.com/hemmer/PlaitsPatchInit) (Daisy, partial, no licence), [jnonis/pd-plaits](https://github.com/jnonis/pd-plaits) (Pure Data). None has an LV2 build. None is a better base than the original.

## What the plugin needs

### Sources and dependencies

- `eurorack/plaits/dsp/**` (39 `.cc` files with `resources.cc`, all 24 models), `plaits/resources.{h,cc}`, `plaits/user_data.h` (replaced by a stub). Not needed: `drivers/`, `ui.*`, `settings.*`, `plaits.cc`, the bootloader.
- stmlib: `stmlib.h`, `dsp/{dsp.h, units.h, units.cc, filter.h, parameter_interpolator.h, polyblep.h, cosine_oscillator.h, hysteresis_quantizer.h, limiter.h, rsqrt.h}`, `utils/{buffer_allocator.h, dsp.h, random.h, random.cc}`; for the polyphony, optionally `algorithms/voice_allocator.h` (a template, no statics).
- External symbols of the whole set compiled for the Cortex-M7: only `memcpy`, `memmove`, `memset`, `sqrtf` (checked with `arm-none-eabi-nm -u`). No CMSIS, no STL beyond `<algorithm>`/`<cmath>`. Float throughout: fine for the M7's single-precision FPU and the ports.
- Changes that are needed:
  - `user_data.h:81-83` reads flash at `0x08007000` unless `TEST` is defined: stub it, as cardputer-plaits did. Don't define `TEST` globally: it also switches stmlib's asm paths.
  - `stmlib/dsp/dsp.h:137,142,154` use the `ssat`/`usat`/`vsqrt` asm unless `TEST`: fine on the Teensy and armv7, but they don't build for x86 or aarch64 (desktop, Pi, Android). Guard them with `__arm__` (cardputer's change 1).
  - Name clash with MDT's Braids: `third-party/Synth_Braids` carries its own stmlib copy with the same include guards (`stmlib.h:25` `STMLIB_STMLIB_H_`, `dsp.h:30` `STMLIB_UTILS_DSP_H_`, `random.h:29` `STMLIB_UTILS_RANDOM_H_`) and a different `stmlib::Random` whose `rng_state_` is defined in `Synth_Braids/random.cpp`. With `stmlib/utils/random.cc` that symbol is defined twice and the link fails; the differing classes would also break the one-definition rule. Fix: give Plaits' stmlib copy its own namespace and include guards (e.g. `namespace stmlib_plaits` plus `namespace stmlib = stmlib_plaits;` in its `stmlib.h`, so the Plaits sources stay unchanged).

### State per instance

The only writable global is `stmlib::Random::rng_state_` (`stmlib/utils/random.h:58`, `random.cc:34`). Plaits calls it at 20 sites in 14 files (noise, particle, swarm, the drums, string excitation, the 6-OP LFO, LPC speech, the arpeggiator). Other `static` hits are `const` tables only: `fm/algorithms.cc:48,109,404,425`, `chords/chord_bank.cc:40,67`, `speech/*.cc`. Plaits has no static locals and no non-const globals, and `resources.cc` is all `const`. Within one slot the voices render one after another, so the race is between two Plaits slots on different cores of the ports. Two fixes:
1. A generator per instance, as Braids got (`RandomState`, MDT commit 5ccae969): each of the 14 users gets a `RandomState*` set in `Init()`. This takes about 30 lines over the 14 files and keeps the plugin rule strict (`.data`/`.bss` 0 in the size check).
2. A replacement `random.h` whose state is a `std::atomic<uint32_t>` advanced with compare-exchange. This needs no edits in Plaits and has defined behaviour on every core, but leaves one 4-byte global as an exception to the rule.

Option 1 is preferred: it stays strict, and the work is mechanical.

### Memory

Measured: sizes compiled for the Cortex-M7 (Teensy toolchain, GCC 11.3, `-O2`), buffer use on the desktop.

| Per voice | Bytes |
|---|---|
| `plaits::Voice` (all 24 engine objects inside, of which `SixOpEngine` is 4,288) | 8,868 |
| the shared buffer (the firmware's `char shared_buffer[16384]`, `plaits.cc:56`, reused by every model, `voice.cc:67-71`) | 16,384 |
| **total** | **~25 KB**: 4 voices 100 KB, 8 voices 200 KB |

Buffer needed per model: Particle 16,384 (its diffuser, `particle_engine.cc:42`), String 15,520 (3 strings in turn), Speech 14,656 (LPC word frames), 6-OP I-III 5,568 (32 decoded patches), String machine 4,332 (ensemble), the others 0-512.

- PSRAM build: 8 voices fit easily. Progmem build (RAM2 heap 166 KB free): 4 voices (100 KB) as they are.
- Trimmed voice, later and only if 8 voices are wanted without PSRAM: a single-string engine for String (about 5 KB, as squares-and-circles does), Particle's diffuser once per slot instead of per voice (or without the diffuser), and Speech's word bank shared or left out. The largest buffer is then 6-OP's 5.5 KB, about 14.5 KB per voice. squares-and-circles goes further (one engine per voice, built when the model changes): 46 KB for its 5 voices.
- Flash, all 24 models: code 76 KB, const data 91 KB:

  | Const data | Bytes |
  |---|---|
  | `wav_integrated_waves` | 50,688 |
  | LPC words (`lpc_speech_synth_words.cc`) | 11,051 |
  | 3 DX7 banks (`syx_bank_0..2`) | 4,096 each |
  | `lut_sine` | 2,564 |
  | the rest | the remainder of the 91 KB |

  squares-and-circles reports 184 KB of code for its build. Both easily fit the 3-6 MB free.
- Placement matters: on the Teensy, code without `FLASHMEM` goes to ITCM and `const` data without `PROGMEM` to DTCM. This 167 KB would not fit RAM1 at all. Braids solved it by editing its sources (`FLASHMEM` on its render functions, `PROGMEM` on its 38 tables). Plaits needs the same: `PLUGIN_CODE` on every out-of-line function in the `.cc` files, `PLUGIN_TABLE` on the tables in `resources.cc`, `fm/algorithms.cc`, `chords/chord_bank.cc`, `speech/*.cc` and `stmlib/dsp/units.cc`. Inline or template code that GCC emits out of line still lands in ITCM: the size check (plan step 7) must list it.
- Code from flash: the hot loops are the engines' own (Plaits has its own oscillators, filters and LPG; it cannot use `plugin_dsp`). One model's working set (the engine, Voice, LPG, limiter) is a few KB and shared by all voices of the slot, so the 32 KB instruction cache should hold it. To measure.

### Parameters

`Patch` (`voice.h`) is the panel, `Modulations` the CV inputs. A proposal (names up to 10 characters, values up to 6):

| Parameter | Range | Maps to |
|---|---|---|
| Model | 0..23 named: VA, WSHAPE, FM, GRAIN, ADDTV, WAVTBL, CHORD, SPEECH, SWARM, NOISE, PARTCL, STRING, MODAL, BD, SD, HH, VAVCF, PHDIST, 6OP-1, 6OP-2, 6OP-3, WTERR, STRMCH, CHIPTN | `patch.engine`: the firmware's order is the orange bank first (`voice.cc:40-65`, indices 0-7 are the 1.2 models), so present green, red, orange: index = (i + 8) % 24 |
| Harmonics, Timbre, Morph | 0..127 | `patch.harmonics/timbre/morph` 0..1 (clamped: squares-and-circles found the wavetable engine reads past its tables at 1.0 plus dither) |
| Coarse, Fine | -24..24 st, -50..50 ct | added to the note (`patch.note`) |
| TimbreEnv, MorphEnv, PitchEnv | -100..100 % | `timbre/morph/frequency_modulation_amount`: the attenuverters; with the trigger patched they scale the internal decay envelope (`voice.cc:193-226`) |
| Decay, LPGColour | 0..127 | `patch.decay`, `patch.lpg_colour` |
| LPGMode | PING, GATE | PING: `trigger_patched`, the LPG pings and decays (Plaits with only a trigger); GATE: also `level_patched`, level = velocity while the key is held, 0 at note off; the LPG follows (`ProcessLP`, `voice.cc:240`) and the drums get velocity as accent |
| Output | OUT, AUX, MIX, STEREO | OUT, the AUX variant (each model has one), both mixed, or OUT left and AUX right |
| VelSens, Voices, Volume | 0..100 %, 1..8, 0..100 % | per-voice gain, polyphony, slot level |

CCs: 1 (mod wheel) to Morph or Timbre, 7, 64 (sustain holds the gate), 120/123; pitch bend once the API has it. Later: the 6-OP models load DX7 32-voice banks (4 KB of packed sysex: `LoadUserData`, `voice.cc:128-135`). MDT has DX7 banks on the SD card. Load them in `set_param` (UI thread), never in `render()`.

### Sample rate (Plaits: 48 kHz, MDT: 44.1 kHz)

- `dsp.h:36` `kSampleRate = 48000`, `dsp.h:47` `kCorrectedSampleRate = 47872.34` (the STM32's real I2S rate; `a0`, the pitch base, uses it).
- About 40 places compute from `kSampleRate`: `voice.cc:155,236`, the drums, `string.cc:57`, SAM, LPC, and the 6-OP via `kCorrectedSampleRate`. Others are normalized constants tuned at 48 kHz, for example:
  - the LPG cutoff, `envelope.h:85` `0.003f + 0.3f * ...`;
  - the ensemble LFOs, `fx/ensemble.h:73-74` ("0.75 Hz", "6.57 Hz").

| Option | How | Cost | Sound |
|---|---|---|---|
| **A. Native 44.1 kHz** (recommended first) | `kSampleRate = kCorrectedSampleRate = 44100` (2 lines); mi-UGens does it at runtime | none | pitch exact, explicit times exact; the normalized constants 8.8 % lower (LPG and filter cutoffs ~1.5 semitones lower, LFOs and some decays slower) |
| B. 48 kHz, resampled | render 48 kHz into a FIFO, resample the slot's mix (not each voice) 160:147 to 44.1 kHz; VCV does this per channel | voices +8.8 %, one polyphase FIR per slot, ~1 ms latency | the original |
| C. A plus corrections | scale each normalized constant by 48000/44100 | an audit of ~25 files, divergence from upstream | close to the original |

Go with A. Compare it against VCV or a Plaits by ear; B is the fallback, and its resampler could go into `plugin_dsp` for other 48 kHz sources.

### Block size

`Voice::Render()` takes at most `kMaxBlockSize` (24) frames and runs its control code once per call, scaled by `kBlockSize` (12): the decay and LPG time constants (`voice.cc:155,236,242`), the trigger delay (`voice.h:71`, 5 calls). 128 is not a multiple of 12. Set `kBlockSize 16` and call it 8 times per block. The time constants follow the constant, and squares-and-circles runs it at 24. Set `kTriggerDelay 0`: the delay is for CV gates that lag, and squares-and-circles uses 0 too. The 6-OP engine scales by the call size itself (`fm/voice.h:164`). Tested on the desktop: blocks of 16 cost the same as 12 (below).

### CPU

Measured on the desktop (Threadripper 3960X, GCC 16 `-O2`, one voice, a note every 0.5 s, Harmonics/Timbre/Morph at the middle), µs per 128 frames at 44.1 kHz (a block is 2,902 µs):

| Model | µs | Model | µs | Model | µs |
|---|---|---|---|---|---|
| VA | 5.8 | Swarm | 11.6 | VA-VCF | 8.1 |
| Waveshape | 6.5 | Noise | 6.9 | Phase dist. | 7.3 |
| 2-OP FM | 13.0 | Particle | 12.2 | 6-OP I-III | 6.6-6.8 |
| Grain | 9.2 | String | 11.9 | Wave terrain | 8.2 |
| Additive | 12.8 | Modal | 9.8 | String machine | 7.6 |
| Wavetable | 7.9 | Bass drum | 8.9 | Chiptune | 2.4 |
| Chord | 10.6 | Snare | 8.1 | | |
| Speech | 1.8 (quiet between words) | Hi-hat | 7.6 | | |

Mean 8.3 µs. MDT's Braids, `MacroOscillator` measured the same way over its 43 shapes: mean 0.9 µs (0.1-1.9). So a Plaits voice costs about 9 Braids voices, about as much as MDT's whole 8-voice Braids engine (7-13 µs in `LINUX_BUILD_PLAN.md`). 8 Plaits voices playing cost about 66 µs on the desktop, the class of Dexed 1-4 (98 µs).

- Teensy (estimated): squares-and-circles measured on its 480 MHz M7, at 48 kHz in 24-frame frames (`app/SYNTH/plaits/README.md:448`): the first sounding voice 16-22k cycles a frame, each further voice 12-18k, idle 2.6-2.9k; 4 voices 32k (String) to 84k (Particle). At 600 MHz and 44.1 kHz: first voice about 5-7 % of the Teensy, each further 4-5 %, before the cost of running from flash.
  - 4 voices: 17-23 %. 8 voices: 35-45 %, too much next to Dexed.
  - So the default is 4 voices, and a voice that is silent must cost nothing (below).
- Pi 4 (estimated): about 3× the desktop, ~25 µs per voice, under 10 % of a block for 8 voices. Multi-core rendering (plan, step 6) takes a whole slot as one task.
- No CPU figures from Mutable Instruments found: the original runs one voice on a 72 MHz Cortex-M4F at 48 kHz.

### Polyphony

The original is one voice, with its own LPG and decay envelope. The plugin holds N `Voice`s (instance sized for the maximum, the Voices parameter limits use), allocated as in MiniSub: a retriggered note keeps its voice, else the oldest released, else the oldest held. All voices play the slot's model: changing it costs nothing in the original `Voice` (all engines are inside, `voice.cc:128-139` resets the new one). Changing models costs up to 20-30k instructions in that frame (squares-and-circles); acceptable, since it happens from the UI.
- Note on: `patch.note` = note + Coarse/Fine, trigger 1 for at least one call (a rising edge), `modulations.level` = velocity in GATE mode.
- Note off: trigger 0; GATE: level 0.
- Silence: Plaits has no idle flag. A voice whose output stays below -84 dB for 8 ms after note off is idle: not rendered until its next note, as squares-and-circles does (`plaits.cpp:111`, `kQuiet`). `render()` returns false when all voices are idle.
- Output: each voice gives int16 `out`/`aux` (`Voice::Frame`, clipped per voice in `ChannelPostProcessor`). Sum them in int32 with headroom (as Plaits' level, -6 dB per doubling) and saturate. A float output (squares-and-circles' change to `voice.h:94-112`) is optional.

## Steps to a first plugin

1. **Import** (MDT, `third-party/Synth_Plaits`, a PlatformIO library like `Synth_Braids`):
   - The files listed above, from eurorack f4cfa76 and stmlib d18def8, with both licences and a README naming the commits.
   - A first commit unchanged; then one commit per change, marked `MDT:`. The changes: user data stub, `__arm__` asm guard, stmlib namespace and guards, `RandomState`, 44.1 kHz, `kBlockSize 16` and `kTriggerDelay 0`, `PLUGIN_CODE`/`PLUGIN_TABLE`.
   - Add the sources to `port/app/mdt/mdt-sources.mk` (the host's CMake reads it).
2. **Plugin** `plugins/plugin_plaits.cpp` (flag `PLUGIN_PLAITS`):
   - 8 voices, 4 active by default; the parameters above.
   - Each voice's `Voice` and 16 KB buffer in the instance, `Voice::Init()` in `create()`.
   - `render()`: 8 × 16 frames per voice, idle voices skipped.
3. **Desktop test** `tests/host/plaits.sim`:
   - every model sounds (`plugin peak`);
   - silence after release (render returns false);
   - velocity in GATE mode;
   - two slots at once;
   - switching the model while notes play.
   - Compare A (44.1 kHz) by ear against VCV's Macro Oscillator 2.
4. **Teensy build** `teensy-build.sh -f "-D SYNTH_PLUGINS -D PLUGIN_PLAITS"`, both environments. RAM1 must not grow beyond the slot code; record flash (expected ~170 KB) and the instance size.
5. **Hardware:**
   - Teensy: `AudioProcessorUsage()` per model with 1, 4 and 8 voices. This decides the default number of voices and whether the hot engine functions are worth `PLUGIN_HOT`.
   - Pi: the same, then two slots on two cores.

## Risks and open questions

- **CPU on the Teensy:** 4 voices take 17-23 %. Can a Teensy build with Dexed afford a Plaits slot at all? Measure on hardware (step 5).
- **RAM in the progmem build:** 100 KB for 4 voices out of 166 KB. Trimming the three large models is the way to 8 voices.
- **Sound at 44.1 kHz:** option A shifts the LPG and the normalized filters by 8.8 %. Decide by listening; fall back to B.
- **Code placement:** 167 KB that must not land in RAM1. Out-of-line inline and template functions need the map-file check (plan step 7).
- **The Random fix** touches 14 upstream files: a later update from upstream needs it replayed. Upstream has been quiet since 1.2.
- **squares-and-circles:** its files carry MIT headers, but the repository has no licence file and its README restricts the firmware as a whole. Take ideas only; ask eh2k before copying `plaits.cpp` code.
- **AudioSynthPlaits:** no licence, so nothing to take.
- Open:
  - all 24 models in every build, or a flag for the large ones (Speech 26 KB of code, 6-OP 30 KB, Particle);
  - Output modes (stereo from AUX);
  - DX7 banks from the SD card for the 6-OP models;
  - one model per slot (as above) or per voice (a "kit" of drums across the keys, like Plaits' drums on the LXR?).
