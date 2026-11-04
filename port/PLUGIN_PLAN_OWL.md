# Plugin source: Rebel Technology OWL

Evaluated 2026-11-04 for `PLUGIN_PLAN.md`: can programs ("patches") for the OWL platform (OWL Genius, https://www.rebeltech.org/product/genius/, and the other OWL devices) run as compiled-in MDT plugins on the Teensy 4.1? Sources: `~/bastel/github/owl/` (paths below relative to it):
- `OwlProgram` (RebelTechnology/OwlProgram): the patch SDK and build: C++ patches, Faust, Gen~, Heavy (Pure Data).
- `OwlWare` (pingdynasty/OwlWare): firmware of the older STM32F4 devices; `OwlSim`: a JUCE simulator; `OwlPatches` (ddf/OwlPatches): third-party patches.

## Verdict

Usable as a source of DSP code, not as a ready-made plugin format. Best path: Faust with our own small architecture file (no OWL SDK). Hand-written OWL C++ patches work through a shim, for selected patches. The licence needs clarifying first.

| Path | Effort | Fit |
|---|---|---|
| Plain Faust, our own architecture file (~200 lines) | 3-5 days | Best: parameters with names and ranges from Faust's UI description, polyphony through Faust's voices or our allocator, state per instance, no OWL code |
| OWL C++ patches through a shim | 1-2 weeks | Selected patches; parameters without ranges or units |
| Heavy (Pure Data, hvcc) | possible | State per instance (`HeavyContext`), every allocation through `hv_malloc`; hvcc here needs Python 2.7, the generated code is large |
| Gen~ | not practical | Writing patches needs Max (commercial); the generated C++ (`GenSource/genlib.cpp`, MIT) would compile |
| SOUL (`SoulSource/`) | no | The project is dead |

## The patch API (`OwlProgram/LibSource/Patch.h`, `Source/Patch.cpp`)

- A patch derives from `Patch` and implements `processAudio(AudioBuffer&)`; optional `processMidi(MidiMessage)` (raw 4-byte messages), `buttonChanged()`, `processScreen()` (the Genius' screen, `LibSource/MonochromeScreenPatch.h`).
- Parameters: `registerParameter(PARAMETER_A.., name)`, read as 0-1 floats (`getParameterValue()`), or `getFloatParameter`/`getIntParameter(name, min, max, default, smoothing, hysteresis, skew)`; up to 42 (A-H, AA-DH: `Source/device.h`, `LibSource/OpenWareMidiControl.h`). Patches can also write parameters and buttons (CV and LED outputs).
- Audio: float, non-interleaved per channel (`Source/MemoryBuffer.hpp`, `FloatArray`), always stereo in place (synth patches overwrite the input); block size and sample rate from the platform (`getBlockSize()`, `getSampleRate()`, up to 1024 frames): 128 frames at 44.1 kHz work.
- Synth helpers: `AbstractSynth.h`, `VoiceAllocator.h`, `PolyphonicProcessor.h`, `MidiProcessor.h`.
- Most published patches are audio-input effects or Eurorack-style oscillators driven by voltage inputs (V/Oct, FM through the audio inputs: `OwlPatches/OwlPatches/KnoscillatorPatch.hpp`); few are MIDI synths.

## What a Teensy shim would provide

- The `ProgramVector` (`Source/ProgramVector.h`: parameters, buttons, block size, sample rate, registration callbacks), `serviceCall()` (`Source/ServiceCall.h`: FFT init with CMSIS-DSP `arm_rfft_fast_init_f32`, the fast log/pow tables, resources), `error()`/`debugMessage()` (`Source/message.cpp`, must not block in the audio interrupt).
- Memory: all `operator new` goes to `pvPortMalloc`/`vPortFree` (`Source/heap_5.c`, `operators.cpp`): pointed at a per-slot arena in the host-allocated instance memory, this fits the plugin plan well.
- `LibSource/basicmaths.h` redefines `malloc`/`free`, `sin`/`cos` (`arm_sin_f32`), `pow`/`exp`/`log` (`fast_*`), `min`/`max`/`abs`: the SDK must compile in its own translation units, never included from MDT code.
- Flags `-fno-rtti -fno-exceptions -O3 -ffast-math -fsingle-precision-constant` (`compile.mk`); the build targets the Cortex-M7 already (OWL3); CMSIS-DSP comes with the Teensy core; STL only `<algorithm>`/`<cmath>`.
- Global state, against the plan's instance-only rule: `programVector` is a global (`Source/main.cpp`) read by `getParameterValue()`, `isButtonPressed()`, `getSampleRate()`; parameter registration goes through a static `PatchProcessor` (`Source/PatchProgram.cpp`). Several instances: the shim sets a current-context pointer before every create, render and MIDI call (cheap), or `Patch.cpp` gets a context per patch. The fast log/pow tables (`LibSource/fastlog.c`, `fastpow.c`, about 1.3 KB) are read-only globals: fine. Patches' `static const` tables (`GlitchLichPatch.hpp`): `PROGMEM`.
- Placement: the SDK sources carry no `FLASHMEM`; without a section rule or wrapper they would land in RAM1 (ITCM) and its 32 KB padding.

## Memory and CPU

The Genius class (OWL3, STM32H7) gives patches 512 KB RAM plus 8 MB of external SDRAM as heap (`OwlProgram/Source/owl3.ld`), and patches use it:

| Patch | Buffers | RAM |
|---|---|---|
| `GrainzPatch.hpp` | `1<<19` complex samples | 2-4 MB |
| `GlitchLichPatch.hpp` | 2 × 128K floats | 1 MB |
| `SpectralHarpGeniusPatch.hpp` | 4096-point FFT, reverb | several 100 KB |
| `SpectralHarpLichPatch.hpp` | 256-point FFT | a few KB |
| `KnoscillatorPatch.hpp` | 64 × 64 float noise table | about 16 KB |

So the MB patches only in the PSRAM build; the RAM2 heap (166-212 KB) fits the small ones. Patches assume a 400-480 MHz H7 to themselves, float throughout, `sinf`/`cosf` per sample; in MDT they share the M7 with the other synths and run from flash: to measure before choosing patches.

## Faust

Faust generates plain C++ (`mydsp`, `compute(count, inputs, outputs)`) that compiles anywhere. OWL's architecture file (`OwlProgram/FaustSource/owl.cpp`, `faust.mk`: `-light -i -inpl -mem`) doesn't suit us: parameters through `[OWL:A]` label metadata, a monophonic `MonoVoiceAllocator` on file-static `fKey`/`fFreq`/`fGate`/`fBend` and a global `allocator` (one instance, no polyphony), static `classInit` tables. Our own architecture file wraps `mydsp` into `mdt_plugin_desc`: the parameter list from `buildUserInterface()` (names, min, max, default, step), polyphony through Faust's `nvoices` or the plan's voice allocator, `-mem` tables in the instance or `PROGMEM`.

## Licences

- OwlProgram, OwlPatches, OwlWare, OwlSim: the repositories ship the GPL-2 text (`*/LICENSE`); most files have no header; of those that do, `OwlProgram/LibSource/fastlog.c` says "version 2 or (at your option) any later version", `OwlProgram/LibSource/TemplatePatch.hpp` GPL-3 or later. GPL-2 §9: a program that specifies no version may be used under any version (then GPL-3 compatible); read as GPL-2 only it isn't compatible with MDT (GPL-3). To clarify with Rebel Technology, or file by file, before merging OWL code.
- Bundled libraries, GPL-3 compatible: DaisySP (MIT, `Libraries/DaisySP/LICENSE`), polyblep (MIT), CMSIS (Apache-2.0), genlib (MIT), the Heavy runtime (ISC-style); hvcc itself GPL-3 (`Tools/hvcc/LICENSE`); Faust's architecture section GPL-3 with an exception for unmodified use (`FaustSource/owl.cpp`); Faust's generated code is unencumbered.

## Suitable and not

- Suitable: MIDI-driven synth and voice patches; small effects, if a slot gets an audio input later.
- Not: MB-buffer granular and delay patches outside the PSRAM build; patches built around voltage inputs (V/Oct, gates) unless fed from a note-to-voltage shim; the Genius' screen patches (drawing stubbed).

## If we do it

1. After the plugin slot (`PLUGIN_PLAN.md` steps 1-2): a Faust architecture file and a small polyphonic `.dsp` of our own (`OwlProgram/TestPatches/FaustTest/FaustTest.dsp` is only a button test).
2. For a specific OWL C++ patch: the shim (ProgramVector, serviceCall, the arena behind `pvPortMalloc`, the context swap, MIDI to `processMidi`, float to int16 stereo). First patch: `OwlPatches/OwlPatches/SpectralHarpLichPatch.hpp` (`SpectralHarpPatch<256,false,Patch>`: plays MIDI notes, a few KB, exercises FFT, parameters and the heap; audio inputs fed silence, strum position from the note). A pure synth without FFT: `KnoscillatorPatch.hpp` with the V/Oct and FM inputs from a note-to-voltage shim.
3. The licence question settled before any OWL code goes into MDT.
