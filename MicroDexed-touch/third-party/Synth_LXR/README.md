# Synth_LXR

The drum voices of the LXR V2 desktop firmware (Erica Synths) as a Teensy Audio object, for MicroDexed-touch's synthesized drums (`LXR_DRUMS`).

- 6 voices on 7 tracks: 3 drum voices (BD, Tom 1, Tom 2), snare/clap, cymbal, hi-hat (closed and open, choking each other).
- Kits are the LXR's sound parameters (`lxr/Parameters.h`, `PAR_*`, values 0..127), set through the LXR's own parameter setter. The default is the LXR's init kit. The velocity and LFO modulation targets are indices into the LXR's `modTargets` table, as in its kit files.
- MIDI control as the LXR: CC n sets parameter n-1, NRPN n (CC 99, 98, data entry CC 6) parameter 128+n.
- Parameter info from the LXR's menu tables: names (long, short, category), ranges, value text, and the voice pages (7 pages: 6 voices and the open hi-hat, 8 sub pages of up to 8 parameters).
- 64 frames per engine block, 44.1 kHz, 16 bit, one stereo output.

## Licence

GPL-3.0-only with the additional permission and terms of the LXR firmware: [LICENSE](LICENSE), [NOTICE.md](NOTICE.md). "Erica Synths" and "LXR" are trademarks of Erica Synths; this is not official Erica Synths firmware and not affiliated with or endorsed by Erica Synths.

## Files

- `src/synth_lxr.h/.cpp`: `AudioSynthLXR`, the Teensy Audio object (outputs 0 left, 1 right). `noteOn (track, velocity, note)`, `setParameter()`, `loadKit()`, `loadInitKit()`, `midiCC()`. Parameter info and kit access: `lxr_engine.h`.
- `src/lxr_engine.h/.c`: the C engine. `lxr_engine.c` compiles the voice sources as one unit (with `-I lxr -I lxr/shim`: `library.json`, and the MDT port's build files) and holds the block loop (after the LXR's `mixer_calcNextSampleBlock()`).
- `lxr/`: the LXR firmware's sound engine sources, from `Core/Inc` and `Core/Src` (headers next to their sources):
  - `Soundengine/DSPAudio/`: the voices, oscillators, filters, envelopes, LFOs, modulation, tables.
  - `Soundengine/MIDI/ParameterArray.c`: the parameter table.
  - `Soundengine/MIDI/MidiParserCC.c`: `midiParser_ccHandler()` and what it uses, from `MidiParser.c` (the parameter setter; MIDI parsing, routing and MTC are not taken).
  - `Preset/initKit.c`: the init kit.
  - `menu/`: the menu headers (`menu.h`, `MenuText.h`, `menuPages.h`, `CcNr2Text.h`) and `Cc2Text.c` (the modulation targets), unchanged; `MenuData.c`: the parameter names and data types and the menu item names, from `menu.c` (the display, encoder, load/save and front panel code is not taken).
- `lxr/shim/`: stand-ins for the firmware parts the voices include: the STM32 HAL (integer types, `__SSAT`, `__QADD16`, ...: instructions on ARMv7E-M, C elsewhere), the FX bus (state only), sequencer, front panel and UI headers. `lxr_glue.h` declares what `lxr_engine.c` provides.

Not taken: the FX bus (distortion, ring modulator, compressor, delay), the sequencer, the MIDI parser, presets and the UI.

## Source

The LXR V2 desktop firmware, open sourced by Erica Synths, commit `a43cd4f` ("GCC 15 adds thread-jumps by default ..."). Changes to the LXR sources are marked `MDT:` in the code:

- Flash: `menu/menu.h` defines `PROGMEM` (empty in the LXR) as `LXR_FLASH_TABLE`; the menu tables (`MenuText.h`, `menuPages.h`, `Cc2Text.c`, `MenuData.c`) are marked `PROGMEM`: on the Teensy 4 they would take 8 KB of RAM1 otherwise.
- Portability: `Soundengine/config.h`: `REAL_FS` 44100 (the LXR runs at 44140 Hz), no TCM sections (`INDTCM`, `IN_ITCM_RAM` empty), `LXR_FLASH_TABLE` (wavetables and transient samples in flash on the Teensy 4: its const data is in RAM otherwise). `CymbalVoice.h`, `Snare.h`: `"Soundengine/config.h"` instead of `"config.h"` (the front panel's config, unused, and a clash with MDT's `config.h`). `Oscillator.c` `calcNoise()`: the signed overflow of the phase add computed instead of read from the APSR.
- Bug fixes (out of bounds accesses, found by AddressSanitizer on the desktop build):
  - `modulationNode.c` `modNode_setOriginalValueChanged()`: read through the null pointer of parameters without one (parameter 0, "no destination"; address 0 is readable on the STM32).
  - `MidiParserCC.c` `midiParser_ccHandler()`: for CC 0 (parameter 127) wrote `midiParser_originalCcValues[65536]` (`paramNr+1` is an `int`).
  - `Oscillator.c`: the interpolating wavetable reads read one value past the end of a 1024 value table row.
- `lxr/` needs C17 or older (`f()` declarations of functions with parameters): the builds compile `lxr_engine.c` with `-std=gnu17` (GCC 15 defaults to C23).
