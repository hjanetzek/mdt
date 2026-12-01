# Plugin source: AMYboard's amyx_dsp plugins (Rings first)

Evaluated 2026-12-01 for `PER_VOICE_PLAN.md` step 4 (the first heavy plugin with voice parts) and `PLUGIN_PLAN.md`. The question: should MDT get Mutable Instruments Rings (the modal / string resonator) by porting its DSP as we did with J6, or by wrapping AMYboard's adapted version? tulipcc (AMYboard) was asked and recommends wrapping. This plan follows that advice and widens it: **AMYboard plugins in MDT through one amyx_dsp adapter**, with Rings (`modal_res`) first, Plaits (`macro_osc`) second, and AMYboard's own reverb / EQ as options.

Sources read (paths below are relative to these roots):
- **upstream:** `~/bastel/cynthian/plugins/eurorack` (pichenettes/eurorack f4cfa76, the commit AMYboard pins) and `plugins/stmlib`;
- **AMYboard:** `~/bastel/github/tulipcc` (HEAD 512168a3): `tulip/amyboard/dsp/amyx_dsp.h`, `dsp/mi/{modal_res.cc, mi_glue.h, mi.cmake, fetch.sh, NOTICE, tools/mi_prepare.py}`, `dsp/fp_modes.txt` and `tools/amyboard-usbif/lv2/amyx_lv2.c`;
- **MDT:** `MicroDexed-touch/MicroDexed-touch/plugins/` (MDT `overlap` c000f5ca);
- **plans:** `PER_VOICE_PLAN.md`, `MULTICORE_OSCAIRN_NOTES.md`, `PLUGIN_PLAN.md` and `PLUGIN_PLAN_PLAITS.md`.

There is no other Rings copy locally apart from `plugins/squares-and-circles/lib/rings` (eh2k, licence unclear; see `PLUGIN_PLAN_PLAITS.md`), which was not used.

## Verdict

**Wrap AMYboard's `modal_res`; don't port Rings again.** MDT gets a generic adapter (`plugins/plugin_amyx.cpp`) that turns an `amyx_dsp_plugin_t` (API v6) into an `mdt_plugin_desc` (API 3, plus four small additions). The amyx v6 per-voice contract and MDT's API 3 have the same shape (`num_parts` / `process_part` / `process_mix` against `begin` / `part` / `mix`), because MDT copied it from AMYboard. So the adapter is thin, and Rings arrives already split and tested by AMYboard's harness (split = serial = reversed = 2 threads, bit-exact).

A port of our own, as with J6, would repeat what tulipcc has done and is maintaining:
- making `Part::Process` into plan / voice / mix (`modal_res.cc:273-680`);
- per-voice RNG streams;
- the const chord table;
- the background swap of a model change (about 700k cycles of `ConfigureResonators` that must not run in the audio thread);
- the anti-denormal offset;
- the 16-frame chunk FIFO that makes the output independent of the block size.

Wrapping keeps one source shared by two projects. The cost is a few MDT API additions and a vendored, staged copy of the MI sources (below). Plaits then comes almost free through the same adapter. That would replace most of `PLUGIN_PLAN_PLAITS.md`'s own import, keeping its findings on the Braids stmlib clash and on the Teensy.

**The catch, for MDT as a synth:** `modal_res` is Rings the module, an effect played as a voice. It takes the last note of a note stack and fires one strum per 16-frame chunk, and the module's strummer blocks a second strum for 10 ms. A chord struck at once therefore sounds as one strum of its top note, and note-on velocity is ignored (`modal_res.cc:287-290`, `796-808`; `rings/dsp/strummer.h:47,76-83`). MDT needs a poly-notes mode (each note-on strums its own voice, velocity scaling the exciter). tulipcc has agreed to add it as a parameter (pending). Until then, MDT plays Rings' MONO strum.

**Cost:** Rings is not as heavy as `PER_VOICE_PLAN.md` assumed. Measured on the desktop it costs 27-30 µs per block at polyphony 4, about one J6. On the A7 that is an estimated 0.25-0.5 ms, below the 0.7-1 ms bound where a single plugin becomes the critical path. The split still helps when the overlap doesn't hide the slot (the first block of a burst, two heavy slots), and Rings remains the right first user. It is the only amyx plugin with parts, and AMYboard's split is the template. But the "about 2.2× on the critical path" gain belongs to the heavier engines (OB-Xf, VS).

## Rings in short (upstream)

- **Models** (`rings/dsp/part.h:51-61`): Modal (a bank of SVF band-pass modes), Sympathetic strings, String (Karplus-Strong with dispersion), and three bonus models: FM voice, Sympathetic quantized (chords) and String + reverb. The Easter-egg string synth (`string_synth_part.{h,cc}`: 12 additive voices in 4 groups, formant / chorus / reverb / ensemble FX on the shared reverb RAM) is a separate part. `modal_res` leaves it out (`mi_prepare.py:39-40`).
- **Polyphony 1 / 2 / 4, one CPU budget** (`part.cc:67-122`):
  - Modal: each voice gets `64 / polyphony - 4` modes (60 / 28 / 12).
  - Sympathetic: `2 * 4 / polyphony` strings per voice (8 / 4 / 2; `part.cc:465` in `RenderStringVoice`, mirrored in `modal_res.cc:463-473`).
  - String and FM: one object per voice. Their cost grows with the polyphony (measured below).
- **Voices are not MIDI voices.** Rings rotates `active_voice_` on each strum (`part.cc:484-492`; a ping pattern for odd polyphony). The new note goes to that voice, and the other voices keep ringing at their old notes.
- **Exciter:** the module resonates its audio input. Without an input, the internal exciter takes over: a filtered pulse into the modal bank (`part.cc` `RenderModalVoice`, `modal_res.cc:422-424`), a noise burst through a comb filter for the strings (`Plucker`, `plucker.h:72`), or the internal envelope for FM. An MDT slot has no audio input, so it always runs on the internal exciter (`exciter = Internal`), and the adapter feeds zeros to `io->in[]`. A real audio input, an MDT send into the slot, would make Rings an insert effect: possible later, not planned.
- **Block:** `kMaxBlockSize 24` at `kSampleRate 48000` (`rings/dsp/dsp.h:39-41`). The firmware calls `Part::Process` per 24-frame codec block (`rings.cc:147`, `Init` at `:137`). `modal_res` uses 16-frame chunks through a FIFO (`modal_res.cc:32-35`): 2 chunks per 32-frame AMYboard block, and exactly **8 chunks per MDT 128-frame block**. The FIFO's position stays 0 at n = 128, so a part writes exactly 128 frames, and the 15 extra frames only matter for other block sizes. Latency: 16 frames.
  - **Trap (tulipcc is verifying it; if real, their fix changes the output):** `Part::Init` initialises the note filter at `kSampleRate / kMaxBlockSize` (`part.cc:59-64`), and the string LFOs advance by `kMaxBlockSize / kSampleRate` per call (`part.cc:96-98`). Both assume 24-frame calls, but `modal_res` calls every 16 frames, so the note-filter lag and the LFOs run 1.5× fast.
- **The ports run at 48 kHz (2026-12-01), Rings' native rate** (`port/sample-rate.mk`; only the Teensy stays at 44.1 kHz).
- **Sample rate:** 48 kHz throughout (normalised frequencies, `a3 = 440 / 48000`, the SVF tables, the reverb times). At 44.1 kHz, `modal_res` retunes by +1.468 semitones (`mi_glue.h:40-46`, `modal_res.cc:260,289`). Time constants, decays and filter shapes stay 8.8 % slow (option A of `PLUGIN_PLAN_PLAITS.md`). tulipcc is checking 44.1 kHz (tuning, resonator tables, reverb); pending.
- **Post FX:** the String + reverb model has the reverb after the voice sum (`part.cc:546-562`, an FxEngine of 32768 16-bit words, `fx/reverb.h:167`, 64 KiB, `rings.cc:43`), then a limiter for every model (`part.cc:565`). Chorus and ensemble belong only to the string synth. In the split, these run in the mix (`modal_res.cc:644-662`).
- **Writable globals:** only `stmlib::Random::rng_state_` (`plucker.h:72`, `string.cc:146`) and `Part::model_gains_` (`part.h:185`, `part.cc:569`, never written). The built `modal_res_all.o` confirms this (tulipcc build tree, `nm`): `rng_state_` 4 B, `model_gains_` 24 B, and the rest const descriptor tables.

## AMYboard's modal_res and its split

The rest of `amyx_dsp.h` matters to the adapter too: `mem_req` / `init` with `mem` + `fast_mem` (`:94-104`, `:148-151`), events (`:162-168`), presets (`:171-173`), v4 background (`:175-202`), v5 `get_param`, busses, latency (`:204-215`) and v6 parts (`:217-262`). Its v6 contract matches MDT's rules, with one difference: a late part (`done[p] = 0`) is never used by MDT (no silence policy, `PER_VOICE_PLAN.md`), so the adapter always passes all-ones.

Staging (`mi_prepare.py:76-127`): patched copies of the fetched sources, the checkout untouched.
- `resources.{h,cc}`: the pointer tables become `* const`.
- `part.h`: `Part` public, because `modal_res` renders the voices itself.
- `plucker.h`, `string.{h,cc}`, `stmlib/utils/random.h`: an RNG state pointer per object (`set_rng`), with `Random::GetFloat(uint32_t*)`.
- `part.cc`: the chord table `const`.

`modal_res.cc`, the split (template for any MDT plugin with parts):
- **begin = `num_parts`** (`:367-408`):
  - background swap timing and a deferred request;
  - the input FIFO and, per completing chunk, `plan_chunk` (`:274-365`): patch and performance state from the parameters, the module's noise gate, the strummer, the anti-denormal ±1e-20, an incremental slice of the reverb RAM clear;
  - `Part::ConfigureResonators()` (a no-op unless dirty) and the note filter, the strum's voice rotation and notes. These write shared Part state, so they stay serial;
  - fade gains.
  - Returns k = the polyphony.
- **part(v) = `process_part`** (`:557-599`): for each planned chunk, `rings::Part`'s voice loop body verbatim, with stack buffers in place of the Part's shared `resonator_input_` / `out_buffer_` / ... (`part.h:175-180`: the shared-scratch trap). It writes `ob` / `ab` (polyphony 1) or `ob - ab` (more voices) into `scratch[v][0..1]`.
- **mix = `process_mix`** (`:603-680`):
  - the sum in voice order from 0 (polyphony 1: out / aux; else odd / even voices to aux / out, as `part.cc:531-543`);
  - String + reverb's crossfade and reverb, the limiter, mono / stereo, level and fade;
  - the output FIFO.
- `process()` is the three run serially (`:683-696`), so split on or off is bit-exact by construction.
- **Traps handled:**
  - **RNG:** one stream per voice (`set_rngs`, `:164-178`); voice 0 keeps the global one, so polyphony 1 sounds like the module.
  - **String ownership:** string i belongs to voice `i % polyphony` (its `CosineOscillator` LFO too: `lfo_[i].Next()` in the part only touches that voice's strings).
  - **Shared scratch:** per call on the stack.
  - **Statics:** the chord table made const.
  - **Background preparation:** a shadow Part configured off the audio thread and swapped exactly `kSwapBlocks` = 96 blocks after the request (`:37-50`, `:730-743`).
- **Memory:** 2 × Part + 2 × 64 KiB reverb + 64 chunk plans + `process()`'s own scratch: about 354 KiB (`:224-229`).
- **FP mode:** `fast` (`fp_modes.txt`: 12 % faster than strict, inaudible).

## The adapter (MDT, `plugins/plugin_amyx.cpp`)

Feature code in MDT, Teensy-compatible, flag `PLUGIN_AMYX_RINGS` (later `PLUGIN_AMYX_PLAITS`, `PLUGIN_AMYX_REVERB`, ...). The reference is AMYboard's LV2 adapter, `tools/amyboard-usbif/lv2/amyx_lv2.c`: its instantiate (`:11`, `:150-176`), zero inputs (`:160`, `:332`), background (`:208-237`), serial parts (`:378-390`).

| MDT call | amyx | Notes |
|---|---|---|
| `instance_size()` | `mem_req(44100, 128)` | header + `mem` + `fast_mem` + io + a zero buffer, 16-byte aligned inside MDT's 64-byte-aligned instance |
| `create(host, mem)` | `init(mem, fast_mem, 44100, 128)` | then the adapter's defaults: `exciter` = Internal, `route` = DAC Add (out pre-zeroed), `stereo` = Auto |
| `note_on` / `note_off` | `note_on(n, vel / 127.0f)` / `note_off` | |
| `control(cc, v)` | a CC map per plugin → `set_param` (natural units) | 120 / 123 → `all_notes_off`; pitch bend → `pitch_bend` once MDT's API has it |
| `render()` | `process(mem, io)` → int16 | io: `in[]` all point to the zero buffer, `out[0..1]` the adapter's float L / R (zeroed), `n` = 128, `frame` counted |
| `begin(frames)` | `num_parts(mem, io)` | the io built here, kept in the instance for the parts |
| `part(p, scratch)` | `process_part(mem, io, p, scratch)` | the same pointer types |
| `mix(scratch, k, l, r)` | `process_mix(mem, io, scratch, ones, k)` → int16 | `ones`: a const all-ones `done[]` |
| `param(i)` / `set_param` / `get_param` | params, `set_param`, `get_param` | float to int16 by a per-plugin step table (0..1 → 0..100, stepped as is, coarse -48..48 st); output params (`model_active`) not offered; enum labels from MDT-side tables (MDT values are ≤ 6 characters, amyx labels ≤ 10: "Sympathet.") |
| (new) `background(inst)` | `background(mem)` | below |

- **Descriptors:** one `mdt_plugin_desc` per amyx descriptor, from a macro over a small per-plugin config: MDT name (≤ 8 characters: "Rings", "Plaits"), CC map, steps and labels. The amyx descriptor is used only through its pointers, so the adapter never includes MI headers.
- **Silence:** amyx has no silent flag, so `render()` and `begin` would always return "sounding". That breaks MDT's silence rule (40 % of idle time on the A7 is engines rendering silence, `PLUGIN_PLAN.md`). First version: the adapter treats the slot as silent when the output peak stays below -90 dBFS for 64 blocks with no note held, keeps calling `process()`, and returns false (the slot transmits nothing). That saves the mixers, not the plugin. tulipcc will define an optional `is_silent(mem)` with a bit-exact contract (pending); the adapter does not skip `process()` before it exists.
- **Rings parameters** (`modal_res.cc:55-81`), as MDT shows them:

  | MDT name | Range | amyx |
  |---|---|---|
  | Structure, Bright, Damping, Position | 0..100 | `structure` / `brightness` / `damping` / `position` 0..1 (defaults 40 / 50 / 50 / 50) |
  | Model | MODAL, SYMPAT, STRING, FM, SYMPQ, STRVRB | `model` 0..5 |
  | Poly | 1, 2, 4 | `polyphony` 0..2 (max_parts 4; k = 1 / 2 / 4) |
  | Chord | 11 names | `chord` (the labels change with polyphony 4: intervals) |
  | Coarse | -48..48 st | `coarse` |
  | Level | 0..100 | `level` |
  | Stereo | OD/EV, MONO, AUTO | `stereo` |
  | Notes (pending on tulipcc) | MONO, POLY | MONO: Rings' strum and voice rotation; POLY: one strum per note-on, velocity → exciter level |

  Not offered: `exciter` (fixed Internal), `strum` (onsets need an input), `input_gain`, `route`.
- **CCs:** 1 → Brightness, 71 → Damping, 74 → Brightness, 75 → Structure, 76 → Position, 7 → Level, 120 / 123 → all notes off. Pitch bend: `pitch_bend` (semitones after MDT's range) once the API has it.
- **Velocity → strum level:** in MONO mode nothing (as the module); in POLY mode `modal_res` scales the internal exciter by the note's velocity (agreed by tulipcc, pending).

### MDT API additions (MDT_PLUGIN_API 4, additive)

1. **`background(inst)`** (optional, returns nonzero while more work is pending), amyx v4's contract:
   - called after any control call and again while it returns nonzero;
   - never concurrently with itself, and stopped around reset / unload (plugin switch);
   - may run concurrently with `render` / `begin` / `part` / `mix`; the plugin uses atomics.

   Where it runs:
   - **Teensy:** from `loop()` (`plugins_loop()`, preempted by the audio interrupt, the same kind of concurrency).
   - **Desktop / Android:** a low-priority thread in the port, or the sketch thread first.
   - **Circle:** core 0's loop.

   A preparation that is late on a busy `loop()` swaps late (counted, `swap_stats`), so Teensy and ports may differ in the swap block. That is acceptable: the bit-identity tests run with `background` synchronous (the harness's compare mode).
2. **`part_extra_frames`**: scratch frames per channel beyond 128. Not strictly needed at n = 128 (see above), but declared so the slot's guards hold for any plugin. The scratch stride becomes `128 + extra` rounded up to 16 floats.
3. **`fast_size`** (optional second memory block, RAM2 / DTCM on the Teensy, the heap on the ports): `macro_osc` asks for 32 KiB of `fast_mem` (Plaits' shared buffer). In PSRAM it would be slow on the Teensy. The ports ignore it (one block).
4. **Instance count per plugin:** a registry entry can stand for N copies (`copies`, the descriptors `_0.._N-1`). `plugin_select()` takes a free copy and refuses with "ALL IN USE" when none is left. A plugin is saved by its MDT name, never by copy. Rings needs no copies if tulipcc's per-instance-RNG option lands (below).

Not needed now: presets (`num_presets` is 0 in `modal_res`; for Plaits later, a `PRESET` parameter mapped to `load_preset`); a host-side `param_str` (MDT-side label tables cover it).

### Several slots: copies vs instance state

MDT has `NUM_PLUGIN_SLOTS 8` on the ports (`config.h:264`). Two Rings slots on the ports render as parallel tasks, so a shared `rng_state_` would be a data race, and the output would depend on timing.
- **Rings: no copies (preferred).** Voice 0's global stream and the never-written `model_gains_` are the only globals. tulipcc has agreed to an `mi_prepare` option giving voice 0 a per-instance stream and making `model_gains_` const (pending). Then `modal_res` lives entirely in `mem`, any number of slots work, and the size check (`PLUGIN_PLAN.md` step 7) passes. If tulipcc doesn't add it, the patch is three lines in our staged copy.
- **Plaits: copies.** Random has about 20 call sites in 14 files (`PLUGIN_PLAN_PLAITS.md`), so `macro_osc` stays a per-copy plugin. AMYboard prefixes symbols with `ld -r` + `logue_prefix.py` (`mi.cmake:111-128`), which is awkward in PlatformIO. MDT instead compiles **unity TUs per copy** with namespace macros (`-Dplaits=plaits_1 -Dstmlib=stmlib_1 -Damyx_dsp_plugin_macro_osc=amyx_dsp_plugin_macro_osc_1` around `#include`s of the `.cc` files). The same files then build in PlatformIO, CMake and Circle make without objcopy, and the const tables (`resources.cc`) are compiled once outside the macros.
  - Copies: Teensy 1 (86 KB of code per copy on the ESP, more on the M7), ports 2.
  - `mi_glue.h`'s `state_restore()` needs `amyx_mi_state_*`, which only the prefix step binds. Asked: an unprefixed mode.

### Source in MDT: vendored staged copies

`third-party/Synth_AMYX/` (a PlatformIO library, like `Synth_J6`):
- `amyx_dsp.h`, `mi/mi_glue.h`, `mi/modal_res.cc` (later `macro_osc.cc`) from tulipcc at a pinned commit;
- the MI sources as `mi_prepare.py` stages them: `rings/dsp/**`, `rings/resources.*`, the stmlib files; later `plaits/**`;
- the NOTICE (MIT; tulipcc's files are MIT too, `NOTICE:62`) and a README naming both commits.

`port/tools/amyx-import.sh` refreshes it: run tulipcc's `fetch.sh` + `mi_prepare.py` into a temporary directory, copy, and show the diff.

Why vendor rather than fetch at build time:
- MDT's Teensy build is PlatformIO, offline and reproducible;
- an upstream MDT pull request must build by itself;
- `CLAUDE.md` wants feature code in MDT;
- `Synth_J6` set the precedent.

MDT-side changes to the staged copy are marked `MDT:` and kept to the build:
- **stmlib namespace:** MDT's `Synth_Braids` carries its own stmlib with the same include guards and its own `stmlib::Random::rng_state_` (`Synth_Braids/random.h:38-45`; `PLUGIN_PLAN_PLAITS.md:36`). The vendored stmlib gets `-Dstmlib=stmlib_amyx` as a library build flag, and only the library sees it: the adapter includes only `amyx_dsp.h`. Its headers must not be found from Braids' include path, and the reverse; check the PlatformIO LDF order.
- **ARM asm guards:** stmlib's `ssat` / `usat` / `vsqrt` asm only on `__arm__` (`PLUGIN_PLAN_PLAITS.md:35`). AMYboard builds with `-DTEST`, which also avoids it; the same for us.
- **Teensy placement:** all MI and amyx code in flash. The Teensy linker sends every `.text*` to ITCM. Options: a PlatformIO `extra_script` that renames the library objects' `.text.*` sections to `.flashmem.*` (sources unchanged; preferred), or `PLUGIN_CODE` inserted by the import script. J6 hasn't solved this either (its engine is still RAM1 code, `PER_VOICE_PLAN.md` step 2), so solve it once for both. The const tables go to flash by `-fdata-sections` and `const` (the staged `* const` tables help).
- **FP:** `-ffp-contract=fast -ffast-math -fno-finite-math-only` for the library on the ports, as AMYboard (`fp_modes.txt`); the adapter's int16 conversion stays strict. Bit identity across thread counts needs nothing more (`PER_VOICE_PLAN.md`, "Floating point").

## Cost

**Measured on the desktop** (Threadripper 3960X, GCC `-O2`, upstream `rings::Part::Process` at 24 frames, internal exciter, a strum every 100 ms, 20 s per row; µs per 128 frames, a block is 2,902 µs; bench in the session scratchpad, not committed):

| Model | poly 1 | poly 2 | poly 4 |
|---|---|---|---|
| Modal | 21.1 | 25.1 | 29.1 |
| Sympathetic | 20.3 | 22.6 | 27.0 |
| String | 7.1 | 13.5 | 26.5 |
| FM voice | 4.8 | 8.9 | 16.8 |
| Symp. quantized | 20.2 | 22.6 | 26.0 |
| String + reverb | 10.8 | 17.1 | 30.2 |
| (string synth, not in modal_res) | 14.0 | 16.9 | 15.4 |

- Polyphony 4 costs 26-30 µs (FM 17 µs): about one J6 (31 µs). Per voice that is about 6.5-7 µs, plus a serial share of about 1-4 µs (plan, mix, limiter; String + reverb's reverb about 4 µs).
- `modal_res` adds the 16-frame chunking (more per-call overhead than 24) and `fast` FP (-12 %). Measure the adapter itself in step 2.
- The budget split is visible: Modal at polyphony 1 already costs 21 µs (60 modes), and it can't split.

| Target | Rings poly 4 per block | Per voice | Basis |
|---|---|---|---|
| Desktop | 26-30 µs | ~7 µs | measured |
| Cortex-A7 (S5 mini, S3) | ~0.25-0.5 ms (9-17 % of a block) | ~65-120 µs | ×9.4 (`LINUX_BUILD_PLAN.md:137`) = 0.25-0.28 ms; the ESP32-S3 points higher: 102 % of a 240 MHz core serial (commit 2bd4eb4e, `MULTICORE_OSCAIRN_NOTES.md:131`), i.e. ~0.5 ms at 1.4 GHz if an A7 cycle equals an LX7 cycle; that is a p99 under a stress sweep at 48 kHz with the Part in PSRAM, so an upper bound |
| Teensy 4.1 (600 MHz M7) | ~15-30 % | ~4-7 % | ×15-20 from the desktop (as Plaits: 8.3 µs ↔ 5-7 %), or from the module: an STM32F405 at 168 MHz runs polyphony 4 at 48 kHz in 24-frame blocks with its CPU largely used; the M7 is ~2.5-3× that. Before the costs of flash code and PSRAM (below) |

- **Split on the A7 (3 threads, 4 voices):** begin + mix ≈ 30-60 µs, parts 4 × 65-120 µs → about 0.1-0.2 ms wall plus hand-offs, against 0.25-0.5 ms serial. Rings alone is below the tail (0.67 ms on the S3), so with the overlap it is not the critical path, and the gain shows where the slot does bound the block: the first block of a burst, two Rings slots, Rings next to Dexed's heavy load, and Circle's 2 items. Polyphony 1 doesn't split.
- **Voices per target:** Rings' polyphony is fixed at 1 / 2 / 4 per slot, with a constant or rising budget.
  - **Desktop:** 8 slots × 4 voices is nothing.
  - **A7:** two Rings slots at polyphony 4 (0.5-1 ms) fit next to today's load, split; four would make the period tight (measure).
  - **Teensy:** one slot at polyphony 4 if Dexed is light, otherwise polyphony 2 (Modal / Sympathetic cost almost the same at 1 / 2 / 4: use 4). PSRAM build only (memory).
- **Model change:** `ConfigureResonators` + `Part::Init` take about 700-750k cycles on the ESP (`modal_res.cc:37-47`). On the Teensy that is an estimated 0.3-0.5 ms (several blocks of slack in `loop()`); on the ports, a background thread.

## Memory

| Item | Bytes | Source |
|---|---|---|
| `rings::Part` | 110,704 (x86; 8 × `String` 12,448: 2048 + 1024 floats of delay, `string.h:43,93-94,157-158`; 4 × `Resonator` 1,308; 4 × `Plucker` 1,080 with a 256-float comb) | bench `sizeof` |
| reverb RAM | 65,536 (32768 × uint16) | `rings.cc:43`, `fx/reverb.h:167` |
| `modal_res` total | ~354 KiB: 2 Parts + 2 reverbs + 64 chunk plans (~9 KB; MDT needs 8) + `process()`'s scratch | `modal_res.cc:224-229` |
| MDT slot scratch | 4 parts × 2 channels × (128 + 16) floats + guards ≈ 5 KB | `plugins.cpp:104-160` (RAM2 on the Teensy) |
| Code | ~41 KB x86 for `modal_res` with Rings (`size modal_res_all.o`, eh_frame included); the render path ~18 KB on the ESP (`mi.cmake:20-21`) | |

- **Ports:** nothing to worry about. Allocate and touch the memory at `create()` so `mlockall()` covers it (the instance is zeroed, but the reverb RAM and the shadow Part must be written once).
- **Teensy psram build:** the instance (354 KiB) goes to PSRAM (`extmem_malloc`, `plugins.cpp:343`), and the scratch to RAM2.
  - **Risk:** the string models' working set (8 strings × 12 KB of delay) is three times the M7's 32 KB data cache, and PSRAM is QSPI. String / Sympathetic at polyphony 4 may cost much more than the estimate. Modal and FM touch only about 1-5 KB per voice. Measure (step 5).
  - **Option:** the hot Part in RAM2 (110 KB of 212 KB free) and the shadow Part and the reverbs in PSRAM. That needs a `mem` / `fast_mem` split that `modal_res` would have to offer (still open with tulipcc).
- **Teensy progmem build:** RAM2 has 166 KB free, so even a single Part (110 KB) + the reverb (64 KB) doesn't fit. Rings stays out of the progmem build until tulipcc's single-Part build with the reverb only for String + reverb lands (agreed, pending): 110 KB + scratch, which just fits.
- **RAM1:** nothing beyond the adapter's few hundred bytes of slot code (the MI code in flash, see placement). The hot path (18 KB) can't go to RAM1 (18-26 KB free, `PLUGIN_PLAN.md`). It runs from flash through the 32 KB instruction cache, which holds it while Rings is the only heavy plugin.

## Steps

1. **Source in** (MDT, `third-party/Synth_AMYX`): `amyx-import.sh`, the staged Rings + stmlib + `amyx_dsp.h` + `mi_glue.h` + `modal_res.cc` at tulipcc's pinned commits. The first commit unchanged, then one commit per `MDT:` change (stmlib namespace, the `state_restore` stub until tulipcc's unprefixed mode, the per-instance RNG if tulipcc hasn't). Add it to `port/app/mdt/mdt-sources.mk` (the host's CMake reads it), with the FP flags per file.
2. **Serial plugin first:** `plugin_amyx.cpp` with `render()` only (max_parts 0), Rings as `PLUGIN_AMYX_RINGS`; `background` synchronous inside `set_param` for now (the desktop doesn't mind).
   - `tests/host/rings.sim`: every model sounds (`plugin peak`), polyphony 1 / 2 / 4, a model change while it rings, silence after release (the adapter's detector), two slots.
   - Measure the adapter per block (`audioprof`) against the bench above.
3. **API 4 additions:** `background` (the Teensy's `loop()` hook, a host thread), `part_extra_frames`, `fast_size`, `copies`; the test aid gets `plugin bg S sync|thread`.
4. **The voice parts:** `begin` / `part` / `mix` mapped to `num_parts` / `process_part` / `process_mix`.
   - `tests/host/plugin_split.sh` with a Rings slot: off (render) = on = reverse = 2 / 3 threads, bit-exact, overlap on and off, polyphony 4 (split) and 1 (not split), each model, and a String + reverb tail (the FTZ / decaying-tail case). Background synchronous during the comparison.
   - The guard check, and a TSan run with reversed parts and two Rings slots (catches a shared `rng_state_` if the per-instance RNG is missing).
5. **Teensy:** `teensy-build.sh -f "-D SYNTH_PLUGINS -D PLUGIN_AMYX_RINGS"`, both environments (progmem without Rings, or refused at select).
   - RAM1 must not grow beyond the adapter: the map-file check, and the `.text` → `.flashmem` script.
   - Record flash and the instance size.
   - On hardware: `AudioProcessorUsage()` per model at polyphony 1 / 2 / 4, the cost of PSRAM on the string models, the model-change swap from `loop()`.
6. **S5 mini:** split against not split (`audiothreads diag 1`, `split_task_ns` / `split_ideal_ns`, `audiothreads split 0` / `1000000`), with one and two Rings slots at polyphony 4, overlap on and off. That tests `PER_VOICE_PLAN.md`'s claim on a real plugin and gives the A7's hand-off per item.
7. **Plaits:** `macro_osc` through the same adapter (copies, `fast_size`, 44.1 kHz retune as in `macro_osc.cc`), replacing `PLUGIN_PLAN_PLAITS.md` steps 1-2. Then `am_reverb` / `biquad_eq` as plugins only if MDT wants them (it has its own reverb and EQ; probably not).

## Questions for tulipcc, and their answers

Asked in one message to the tulipcc session on 2026-12-01. Answers the same day, relayed. Items 1-7 are tasks for tulipcc's host agent: **pending on tulipcc**. Our steps don't wait for them: one Rings instance, the 128-frame swap delay accepted, no skipping of `process()`.
1. **swap_frames:** we asked for ≤ 3072 frames for `modal_res` (today's 96 × 32: 64 ms at 48 kHz, 70 ms at 44.1 kHz) and ≤ 1024 for `macro_osc` (32 × 32), i.e. 24 and 8 MDT blocks: count frames processed, swap at the first chunk boundary at or after `swap_frames`. **Agreed** as specified, as an optional ABI field. Until it lands, `swap_blocks` at 128 frames delays the swaps 4× (280 ms / 85 ms): accepted.
2. **Instances without objcopy:** **agreed in principle**. An `mi_prepare.py` option gives voice 0 a per-instance RNG stream and makes `model_gains_` const, which puts `modal_res`'s state entirely in `mem`; they will verify that no other writable statics exist. For `macro_osc`, unity TUs with namespace macros should work; they are checking for obstacles (stmlib statics, static locals, `extern "C"`). Until then: one Rings instance (`copies` 1, a second select refused).
3. **`state_restore()` without the prefix step** (`mi_glue.h:25-38`): **yes**, an unprefixed mode (no-op or RNG reseed), together with 2. Until then: an `MDT:` stub in the staged copy.
4. **Poly notes:** **yes**, a "notes: poly" parameter appended (LV2 indices stay stable), with velocity scaling the internal exciter. Until then: Rings' MONO strum.
5. **Silence:** **an optional `is_silent(mem)`**, with a bit-exact contract (skipping must equal processing silence, free-running state included). **Don't skip `process()` before it exists.** The adapter's peak detector only stops the slot transmitting (as written above).
6. **44.1 kHz and the 16-vs-24-frame constants:** **being verified**. If the note filter and the LFO constants assume 24-frame calls, it is their bug, and the fix changes the output (a minor version bump of `modal_res`; re-record our reference if we keep one).
7. **Memory:** **yes**, as build or load options: a single-Part build (in-place reconfiguration with a fade, like the module), and the reverb RAM only for String + reverb. Still open: whether the hot Part can be split off from the shadow (`fast_mem`).
8. **Their numbers:**
   - **102 %:** `modal_res` serial on the board's worker core at 48 kHz in 32-frame blocks; the stress phase (sweeps across models × polyphony × chord); p99 cycles per block (budget 160k).
   - **38-46 %:** the inline split at polyphony 4, models 0 / 2 / 5 with a live tone input, p99 of core 1's critical path.
   - Both with the Part (`mem`) in octal PSRAM at 80 MHz and `fast_mem` in SRAM.
   - Polyphony 1 is the most expensive single case: about 67 % p99 serial.

   So the ESP figures are worst-case p99 with PSRAM. The A7 estimate above (0.25-0.5 ms) stays a range until step 6.

## Risks and open questions

- **One source, two owners:** MDT follows tulipcc's `modal_res` (import script, pinned commit). A change there that breaks the API 3 mapping shows up in our tests, not theirs. Their harness checks split = serial, ours checks MDT's thread counts.
- **MONO note handling:** if POLY isn't added, Rings in MDT is the module's monophonic strum with voice rotation. It is musical, but chords need an arpeggio or the strum spread. Our own patch would then be the fallback.
- **Teensy:** PSRAM only, and the string models' cache misses on PSRAM are unmeasured. With Dexed, a Rings slot may only fit at polyphony 2.
- **Code placement** on the Teensy (section renaming in PlatformIO) is new and also unsolved for J6.
- **stmlib twice** (Braids' copy and ours): the namespace macro and the include paths must keep them apart in all three build systems.
- **44.1 kHz:** 8.8 % slow time constants and the 16-vs-24-frame constants. Decide by ear against VCV's Resonator (AudibleInstruments) after tulipcc's check.
- **Gain from the split:** small on today's mix (Rings is below the tail on the A7). Step 6 decides whether a heavier plugin (OB-Xf, VS) should be the showcase of `PER_VOICE_PLAN.md` instead.
- **Open:**
  - the string synth (Easter egg) as a seventh model: it isn't in `modal_res`, and its 12 voices in 4 groups would split by group;
  - an audio input into the slot (Rings as an insert effect on an MDT send);
  - presets.

## tulipcc's findings (2026-12-01, from their host agent)

- **The 16- vs 24-frame bug is confirmed:** Rings derives per-call rates from kMaxBlockSize = 24 (note_filter_ at 2000 Hz, the string LFOs), modal_res called it every 16 frames, so both ran 1.5x fast. Fixed in **modal_res 1.2**, together with **proper 44.1 kHz**: Rings' compile-time kSampleRate is now a runtime value set at init (strict 48 k stays bit-exact). The reverb delays stay in samples, so at 44.1 kHz the room is 8.8 % shorter in time (no pitch shift). Import modal_res >= 1.2.
- **Writable globals (nm):** modal_res only `stmlib::Random::rng_state_` and `rings::Part::model_gains_` (never written); an mi_prepare option makes voice 0's RNG per-instance and `model_gains_` const: **modal_res is state-in-mem, any number of slots without copies**, `state_restore()` a no-op unprefixed. macro_osc only `rng_state_`; no function-local statics; extern "C" only in files not compiled.
- **macro_osc per instance with namespace macros:** workable, but `-Dplaits=...` also renames the resource LUTs (~100 KB) and duplicates them per instance: rename only the stateful code and compile the resources once under the plain name (preferred for the Teensy's flash), or accept the duplicates; header guards need care with one TU per instance.
- **Coming, in order:** `swap_frames` (ABI, our semantics), the `note_mode` poly param (appended; velocity -> internal exciter), `is_silent()` (a pure query: process() canonicalizes after ~64 quiet chunks, flushing states and resetting free-running phases, so skip == process bit-exactly; the host checks that its inputs and events are zero), then the single-Part and no-reverb build options (sizes to follow).
- **Update (host side, uncommitted on tulipcc's branch):**
  - **modal_res 1.2:** note filter and string LFOs on the 16-frame chunk (sympathetic strings borderline audibly different, band max 0.5 dB; the others unchanged with strummed notes); a 24-frame build is bit-exact with 1.1 at 48 kHz.
  - **The sample rate:** `rings::kSampleRate` is a runtime value set at init (44.1 kHz with the module's own tuning and time constants). It is the **only remaining global and process-wide**, so all Rings instances share one rate (fine: MDT has one).
  - **State in mem by default:** voice 0's RNG in the instance, `model_gains_` const; `state_restore()` is a no-op unless `AMYX_MI_PREFIXED`. Verified: a plain g++ build without objcopy runs two instances in one process with identical hashes at 44.1 kHz, n = 128.
  - **swap_frames** (modal_res 3072, macro_osc 1024): n = 32 and n = 128 render bit-exactly the same for changes at the same frame.
  - **amyx API v7** (approved): `uint32_t swap_frames;` and `int (*is_silent)(void *mem, uint32_t n)`. Call it on the audio thread right before the block, after checking that the inputs it reads are zero and no events are pending. n matters for chunked plugins (128 is fine); a plugin in an overwriting route is never silent. Our adapter: when is_silent says so, skip begin / parts / mix and don't transmit.
  - **macro_osc:** the only stateful global is `stmlib::Random::rng_state_`; keep `resources.cc` and the stmlib units in their own unrenamed TU.
  - Next from tulipcc: note_mode poly, the is_silent implementation, the single-Part / no-reverb options with sizes.
- **Done on tulipcc's side (2026-12-01; branch `usb-expander` in ~/bastel/github/tulipcc, local, not pushed):** amyx API v7 (`swap_frames`, `is_silent`: true only when frozen, chunk-aligned, n % 16 == 0 and the route additive; the host checks that the inputs are zero and no events are pending), modal_res 1.2 (chunk-rate fix, runtime 44.1 / 48 kHz, state in mem), `note_mode` poly (group "Notes": one strum per note per chunk, velocity scales the Modal pulse and the string noise burst; a 4-note chord plays all 4), quiescence (frozen after 64 quiet chunks: skip == process; 85-92 % of quiet blocks skipped), and the build options `AMYX_MODAL_RES_SINGLE_PART` and `AMYX_MODAL_RES_NO_REVERB`. mem at 44.1 kHz with max_block 128: default 360 KB, no reverb 229 KB, single Part 184 KB, both **118 KB** (fits the Teensy progmem build's ~166 KB heap). Adapter notes: `init(rate, 128)`; scratch per part = 128 + 15 floats per channel; `process_mix` with `done[]` all 1; zero `io->out[]` for a synth slot.
