# LXR drum synth in MDT: plan

Status (2026-11-24): replayed onto upstream 2.0.13 (the unified sequencer, next to upstream's own Synth Drums), renamed "LXR Drums" (see "On MDT 2.0.13" below; the sections after it describe the 2.0.1 / 2.0.5 integration, with its old names). Steps 1 to 5 done, tempo sync, DJ filter, the note voice, kit morph, reverb/delay sends, the FX bus; the engine is OpenElixir-02 since 2026-11-03. Goal: the LXR V2's synthesized drum voices as a drum engine in MDT, beside the sample drums, on the Teensy, the Pi and the desktop.

Source: the open-sourced LXR V2 desktop firmware (Erica Synths, GPL-3.0-only with section 7 terms), checked out in `~/bastel/github/erica-synths-lxr-desktop`. Paths below are relative to its `Core/`.

## On MDT 2.0.13 (2026-11-24, USEQ_REBASE_PLAN.md stage 4)

Upstream 2.0.13 has its own "Synth Drums" (LOOM-8, `synth_drums/`), so ours is "LXR Drums" everywhere (decision D1), integrated the way upstream integrates its Synth Drums (D3; the comparison is in the stage 4 report of `USEQ_REBASE_PLAN.md`):
- MDT: `lxr_drums/lxrdrums.h/.cpp` (the glue: audio connections, mixer level / volumes / sends, MIDI channels and notes, tempo, the test aid), `lxr_drums/lxrdrums_page.h` (the page, included at the end of `UI.cpp` as `synth_drums_page.h`), kits in `dexed_sd.cpp` (`*_sd_lxrdrums_*`). Flag `LXR_DRUMS` as before (on in the port's builds).
- Drum table: "LXR 1" .. "LXR 6", "LXR 6 B" (indices `LXR_DRUMS_FIRST` 90..96, notes 108..114, `isLxrDrum()`): drum tracks of the unified sequencer and the drum MIDI channel play them like samples (recorded and played back: `drums.sim`).
- Instrument `USEQ_INS_LXRDRUMS` = 67, **200 since 2026-12-31** (out of upstream's range: `PLUGIN_PLAN_VSC.md`, "Upstream compatibility") ("LXR NOTE", "LXR" in the track lists; decision D2): the note voice played chromatically, through the unified sequencer's output (`MIDI_INST_LXR_NOTE`), as TRIO 2 / ANALOG 2 (65 / 66) appended after the CV output. Old instrument 10 is gone.
- MIDI channels as settings (the old TODO): "LXR DRUMS" (General MIDI drum notes, the LXR's CC / NRPN) and "LXR NOTE" on the MIDI channels page, off by default (as the Synth Drums; the sequencer needs none), in the performance's `sequencer.json` (`lxr_drums_midi_channel`, `lxr_note_midi_channel`), in the duplicate / omni checks. `MIDI_INST_LXR_DRUMS` / `MIDI_INST_LXR_NOTE` route them (`midi_for()`).
- Mixer page: one strip "LXR" ("LXR DRUMS", row 2 next to SDR with 4 DEXED, row 1 with 2): the level of both mixes; their LO / HI volumes moved to the page's GLOBAL view (Mixer, with SPLIT and FX MIX). The level is saved with the kit (`"level"`).
- Performance: `/PERFORMANCE/N/lxrdrums.json` (as before, plus `"level"`), loaded under its own load option (`perf_lxrdrums`, Load Perf.'s "LXR DRUMS" button in the old LIVESEQ DATA place). Kit banks in `/LXRKITS` (was `/SYNTHKITS`); menu "LXR Drums" (after Synth Drums), Load/Save > "LXR Kits", hidden "Save LXR Kit".
- Sends: reverb (`REVERB_MIX_CH_LXR`), delays in slots 35 / 36 (`LXR_DELAY_SLOT`; 32..34 are upstream's Synth Drums and TRIO 2 / ANALOG 2 now).
- Controllers: the Maschine Jam's Synth view (reduced control: while the LXR Drums page is shown; pads 1..7 the voices, scene buttons the sub pages, strips the parameters); My Kontrol follows LXR NOTE tracks and the page (preset steps: the kits of all banks). The APC per-sample faders (pan / attack / decay of a voice) are gone with our APC work (stage 3).
- Test aid: control command `lxr` (was `drums`), `tests/host/drums.sim` on the unified sequencer and the reduced Jam.
- Not (yet) like the Synth Drums: no entry in upstream's MIDI CC mapping (`midi_cc_params.h`: the LXR channel keeps the LXR's own CC / NRPN map), no on-screen keyboard instrument (VK_*), no RA display panel entry. `tools/lxr2mdt.py` writes the unified sequencer's `useq.txt` (since 2026-11-25); performances saved before the rename keep their kit (`synthdrums.json` is read when there is no `lxrdrums.json`, MDT `a2f17702`).
- Licence note: the section 7 trademark term (below) asked to avoid "LXR" as a product name in the UI; the rename puts "LXR" into menu, page and mixer labels (the user's decision D1): to be checked against the NOTICE before upstreaming.

## What the LXR has

### Drum synth (the part worth porting)
- 6 voices, 7 tracks: 3 drum voices (BD, Tom 1, Tom 2; `DrumVoice.c`), snare/clap (`Snare.c`), cymbal (`CymbalVoice.c`), hi-hat (`HiHat.c`; track 7 is the open hi-hat on the same voice, it chokes the closed one).
- Drum voices: main and mod oscillator (sine, triangle, saw, square, noise, PWM; `Oscillator.c`, wavetables in `wavetable.c`), FM or mix of the two (`ENABLE_MIX_OSC`).
- Snare: tone oscillator plus noise, with a mix. Cymbal: 3-operator FM plus noise.
- Per voice: pitch envelope (`DecayEg`), click generator (`transientGenerator.c`, tables in `transientTables.c`), LFO, state-variable filter LP/HP/BP (`ResonantFilter.c`), distortion, sample-rate reduction, dither, pan.
- Velocity modulation: 6 slots, velocity to any parameter (`modulationNode.c`).
- Kit morphing: blends between two kits (`preset_morph_tick`, `presetManager.c`).
- Samples: the sample oscillator code is disabled (`#if 0` in `Oscillator.c`); only the synth voices are live.
- About 250 sound parameters (`ParameterArray.h`, up to `END_OF_SOUND_PARAMETERS`), set over MIDI CC/NRPN or the front panel (`MidiParser.c`, `ParameterArray.c`).

What MDT gains: MDT's Noisemaker synthesizes drums too, but renders them once into samples; the LXR synthesizes on every hit, so parameters can change per step and per velocity.

### FX bus (`FxBus.c`, `FX/`)
One effect on a send bus: distortion, ring modulator, compressor, delay (normal or ping-pong, up to 0x7FFF samples, about 0.74 s, in an fp16 buffer). The reverb is compiled out (`USE_REVERB 0`). MDT already has plate reverb, delays, chorus, multiband compressor and gate; only the ring modulator and bus distortion are new. Not ported in the first steps.

### Sequencer (`Sequencer/`)
64 patterns × 7 tracks × up to 64 steps. Per step: velocity, probability, note, 2 parameter locks (`SeqStep.h`), flam ×2…×8 and a ±7 timing shift (`StepTiming`). Per track length, shuffle, Euclidean generator (`EuklidGenerator.c`), songs of 64 patterns, MIDI clock sync. The pattern set is about 230 KB of RAM. Not ported: MDT has its own sequencers; probability, flams, parameter locks and the Euclidean generator are ideas for MDT's drum sequencer (step 6).

## Hardware

| | LXR V2 (STM32F765VG) | Teensy 4.1 (i.MX RT1062) |
|---|---|---|
| CPU | Cortex-M7, 216 MHz, double precision FPU | Cortex-M7, 600 MHz, double precision FPU |
| RAM | 512 KB (16 KB ITCM, 128 KB DTCM, 384 KB SRAM) | 1 MB (512 KB TCM) + 16 MB PSRAM on the MDT PCB |
| Flash | 1 MB | 8 MB |
| Audio | 44.1 kHz (44140 Hz real), 16 bit, 64 sample blocks, 2 stereo DACs | 44.1 kHz, 128 sample blocks |

- The LXR engine is sized for its 216 MHz: the README says it needs `-O3`, hot code runs from ITCM (`IN_ITCM_RAM`), amp envelopes are per block (`AMP_EG_SYNC 0`) to save time.
- Estimate (not measured): at 2.8× the clock the engine takes at most about a third of the Teensy's CPU. Whether that fits beside MDT's Dexed instances is the first thing to measure (step 2). On the Pi 4 the cost is negligible.

## OpenElixir-02 (2026-11-03)

Synth_LXR now builds on OpenElixir-02 (tunefish777/openelixir-02, 1.2, a fork of the same LXR firmware commit): voice engines per slot (each of the 6 slots runs drum, snare, cymbal or hi-hat; track 7 is slot 6's second trigger), the 32-bit mix with a limiter, the DJ filter, stock bug fixes. Imported unchanged first (MDT `da7a235b`), then the MDT changes re-applied (`0388ec3e`).

- The engine now uses the LXR's own mixer (`mixer_calcNextSampleBlock()`, its two outputs summed) and voice slots (`slot_trigger()`), engines through `KitEngines.c` (a slot starts from the engine's defaults, as on the LXR; NRPN 98). Parameter names, ranges and pages follow the engines. Tuning values are shown around 60 (OpenElixir-02), e.g. the init kit's BD Coarse −29 (was −32).
- MDT: ENGINE on the Synth Drums page; engines saved with the kit (`synthdrums.json` `"engines"`, `.snd` with OpenElixir-02's engine block, compatible with the LXR-02 running OpenElixir-02; stock kits load with the stock engines). The drum table entries are "Synth 1" .. "Synth 6", "Synth 6 B".
- Our three bug fixes are still needed in OpenElixir-02 1.2 (null read in `modNode_setOriginalValueChanged()`, the CC 0 write past `midiParser_originalCcValues`, the wavetable row read past the end): worth reporting there.
- Measured: Pi audio CPU unchanged (15.5 % idle, 22.7 % with all 7 tracks every 125 ms). Teensy RAM1 free for the stack: 31 KB (psram-capacitive), 23 KB (progmem-capacitive), 3 KB less (slot union, per-engine pages, kit engines).

## Done (2026-11-02)

- `MicroDexed-touch/third-party/Synth_LXR` (README.md there): the LXR voice sources, imported unchanged (commit `0481a525`), then the portability changes and fixes; `lxr_engine.c` (the voices as one unit, the block loop) and `AudioSynthLXR` (Teensy Audio object, stereo). Kits go through the LXR's own parameter setter (`midiParser_ccHandler()`, extracted to `MidiParserCC.c`); the default is the LXR's init kit.
- Three out of bounds bugs in the LXR code, found by AddressSanitizer (README.md there). On the STM32 they read address 0 or memory beyond arrays without crashing.
- MDT, flag `LXR_DRUMS` (on in the port's builds, `mdt-sources.mk`): `lxr_drums` on master mixer channel `MASTER_MIX_CH_LXR`; General MIDI drum notes on MIDI channel 13 (`LXR_DRUMS_MIDI_CHANNEL`; 11 is the granular synth's and multisample player 1's default).
- Builds: desktop, Pi, Android, Teensy (`tools/teensy-build.sh -f "-D LXR_DRUMS"`, both default environments). On the Teensy the wavetables and transient samples (94 KB) had to go to flash (`LXR_FLASH_TABLE`): Teensy 4 const data is in RAM1 otherwise, which overflowed by 55 KB. RAM1 free for the stack: 35 KB (53 KB without the engine). The functions are in ITCM (+19.5 KB); the setter and init code could go to flash (`FLASHMEM`) if RAM1 gets short.
- Pi test aid: control command `midiin` (a USB MIDI event packet into the sketch's first USB MIDIDevice), e.g. `tools/mdtctl.py midiin 09 9C 24 64` (note-on, channel 13, BD).

### Step 3: triggering (2026-11-02)
- The 7 tracks are entries of MDT's drum table `drum_config` (`drumset.h`), after the samples and before the empty last entry: indices `SYNTH_DRUMS_FIRST` (90) to 96, notes 108 (C8) to 114, names "Synth BD", "Synth Tom 1", "Synth Tom 2", "Synth Snare", "Synth Cymbal", "Synth HH cl", "Synth HH op", no sample data (`isSynthDrum()`, `NUM_SYNTH_DRUMS` in `config.h`). So everything that picks samples picks them too: the drum pattern editor, the APC and Jam step views, song mode, previews.
- The drum note handler (`handleNoteOn()`, drum channel) triggers the engine for them instead of taking a sample voice; the sample's volume (`vol_max`, or a step's volume override) scales the velocity. Pan, pitch, filter, envelope and the sends of the sample settings do not apply (the LXR voices have their own).
- Sample loading at boot skips them.
- Test: `tests/host/drums.sim` (Jam step view: Synth BD and Synth Snare on two steps, play; control command `drums` counts the engine's triggers per track; also on the Pi).
- Saved drum settings with the old table size (`sample_voice_group` per index) load as before: the new entries are after the old ones.
- Found on the way: with `LXR_DRUMS` off the Teensy build failed (Arduino's generated prototypes go before the sketch's first function, which was the GM note map inside `#ifdef LXR_DRUMS`); fixed by moving it. The Pi's `midiin` now uses an unconnected USB MIDI slot: with a My Kontrol in slot 1 its filter moved the injected notes to the keyboard's channel.

### Step 4: parameters and kits (2026-11-02)
- Parameter info from the LXR's menu tables (`menu/` in Synth_LXR: `menu.h`, `MenuText.h`, `menuPages.h`, `Cc2Text.c` unchanged, `MenuData.c` extracted from `menu.c`): `lxr_engine_param_name()` (long, short, category), `lxr_engine_param_range()`, `lxr_engine_param_text()` (menu names like Sin/LP, signed values, note names, modulation targets as "voice name"), `lxr_engine_page_param()` (the LXR's voice pages: 6 voices and the open hi-hat, 8 sub pages of up to 8 parameters). For the UI (step 5), MIDI and the controllers.
- Velocity and LFO modulation targets: through the LXR's `modTargets` table (index stored in the kit, as in LXR kit files), set after the other parameters. Checked: velocity to voice 1's coarse tune changes the pitch with the velocity.
- MIDI on channel 13: CC n sets parameter n-1, NRPN n (CC 99, 98, 6) parameter 128+n, as the LXR (`lxr_engine_midi_cc()`, `handleControlChange()`); CC 0 and 1 do not set parameters. The channel's CCs go to the drums only.
- Kits in MDT (`dexed_sd.cpp`): with the performance as `/PERFORMANCE/N/synthdrums.json` (`{"name", "kit": [247 values]}`, saved and loaded with the performance; a performance without one loads the init kit), and as LXR kit files (`.snd`: 8 byte name, the sound parameters; `load_sd_synthdrums_snd()`, `save_sd_synthdrums_snd()`), so kits move between MDT and an LXR.
- Test aid `synthdrums_command()` (MDT, `synthdrums.cpp`), control command `drums` (desktop and Pi): `get P`, `set P V`, `cc C V`, `name`, `save N`, `load N`, `savesnd PATH`, `loadsnd PATH`. `tests/host/drums.sim` checks CC, NRPN, performance save/load, the init kit fallback and a `.snd` round trip.
- Teensy RAM1 free for the stack: 30 KB (psram-capacitive), 22 KB (progmem_capacitive); the menu tables cost 4.6 KB. If it gets short: the text tables to flash (`LXR_FLASH_TABLE`), the setter and init code to `FLASHMEM`.
- Desktop CMake now re-runs when a `*.mk` source list changes (`cmake/MakeVars.cmake`).

### Step 5: UI on the screen (2026-11-02)
- Page "Synth Drums" (main menu, after Drums; `ui_synthdrums_impl.h`, included by `UI.cpp`): a voice at a time (VOICE: BD, Tom 1, Tom 2, Snare, Cymbal, HH cl, HH op), laid out as the LXR's voice pages, 4 of the 8 sub pages on screen (PAGE: oscillator, amp EG, modulation, FM / noise; or transient, filter, LFO, mix). One editor kind for every LXR parameter (the parameter number is the editor's value): bars for numbers (signed for the ±63 ones), on/off, texts for menu items and modulation targets ("1 coa"). PLAY or a long push plays the voice.
- Kits: KIT selects a slot in `/SYNTHKITS` and loads it; SAVE KIT opens the save page (hidden menu entry "Save Synth Kit": slot, then the name with MDT's typewriter, as the other name pages). Slot files are named as the LXR names its kits (`NN-NAME.snd`: the slot, 5 characters of the name), so kits from an LXR card can be copied in.
- Menu: the new entries are `LCDML_addAdvanced` with conditions (`COND_synth_drums`, `COND_hide`), so the numbering is the same with and without `LXR_DRUMS`; the ids, positions and parent names after them are renumbered, `_LCDML_DISP_cnt` +2. (Unchanged quirk: `LCDML_createMenu(_LCDML_DISP_cnt)` creates ids up to the count only, so the last hidden pattern editor entries are not created.)
- Teensy: the LXR's menu tables in flash (`PROGMEM` = `LXR_FLASH_TABLE`), the page helpers `FLASHMEM`: RAM1 free for the stack 34 KB (psram-capacitive), 26 KB (progmem_capacitive).
- Test: `drums.sim` opens the page and turns voice 1's Coarse; slots with `drums saveslot/loadslot/slotname`. Checked on the desktop (screenshots, save flow with the typewriter) and on the Pi.
- Native 480×320 layout: the page is drawn on the 320×240 grid, scaled by the port (`UI_NATIVE_PLAN.md`).

### Step 5: APC and Maschine Jam (2026-11-02)
- Pads: the synthesized drums are drum table entries, so the Jam's pad and step views and the APC pattern editor play and place them like samples (scroll to sample 90).
- Jam, Synth view (`jam_control.cpp`, `VIEW_SYNTH`): follows the Synth Drums page (and opens it). Top row pads 1..7: the voices (selects the voice on the page and plays it), scene buttons: the voice's 8 sub pages (the selected one: white heading on the page, its half shown), strips 1..8: the sub page's parameters with their values as LED bars. The page's selection is shared (`synthdrums_page_select()`, `synthdrums_page_refresh()`).
- APC per-sample faders (sample select mode): for a synthesized drum, pan, attack and decay set the voice's own LXR parameters (`synthdrums_edit_voice()`, found by the LXR's names; the hi-hats: closed / open decay); volume is the sample's (scales the velocity); the other per-sample edits (sends, filter, pitch, hold/sustain/release) do not apply to synthesized drums.
- Tests (`drums.sim`): the Jam's synth view (voice pad, scene, strip to Coarse and its LEDs); the voice pan/attack/decay lookup through the test command (`drums voice T 0-2 V`). The APC fader path itself is not simulated.

### Measured

| | audio CPU |
|---|---|
| Pi 4, before the engine (2026-10-27) | 12.2 % |
| Pi 4, engine idle | 15.5 % |
| Pi 4, all 7 tracks hit every 125 ms | 22.7 % |
| desktop | 4–5 %, no difference within the noise |
| standalone engine on the desktop (x86) | 0.6–0.8 % of a core |

No new underruns. The engine renders all 6 voices in every block, also when silent (the LXR does the same); skipping silent voices would save most of the idle cost. Teensy hardware: not measured.

### After step 5 (2026-11-03)
- LFO tempo sync follows MDT's tempo (`update_seq_speed()` → `setTempo()` → the LXR's `lfo_recalcSync()`; checked: the phase increment doubles from 60 to 120 BPM).
- Global settings (not in kits) on the page's GLOBAL view (PAGE 2): the DJ filter (cutoff, 63 = off; resonance) and the mixer's limiter. Checked: the lowpass cuts the hi-hat's RMS from 1161 to 4.
- Instrument 10 (`MDT_INST_SYNTHDRUMS`, "SYN" in the sequencer's track list, after TRIO and ANALOG as the MDT maintainer suggested): one voice played chromatically on MIDI channel 14 (`LXR_SYNTH_MIDI_CHANNEL`), the note setting its tuning; the voice: NOTE VOICE on the GLOBAL view (`synthdrums.json` `"note_voice"`). Note-offs are ignored (the voices are one-shots). The live sequencer has its own instrument list (`INSTR_*`): not added. Tests: `drums midi CH NOTE VEL` (MDT's MIDI note handler), `drums notevoice [T]`; on the Pi through USB MIDI (`midiin 09 9D ...`).
- Kit morph (`PAR_MORPH`, as the LXR's `preset_morph_tick()`, applied at once): MORPH KIT (a kit slot in `/SYNTHKITS`) and Morph (0..255) on the GLOBAL view, both saved with the performance (`synthdrums.json` `"morph_kit"`, `"morph"`). Tests: `drums morph [SLOT]`, `drums morphed P` (the value the voice has).
- Reverb and delay sends of all voices (REVERB, DELAY 1, DELAY 2, 0..100, on the GLOBAL view; `synthdrums.json` `"reverb"`, `"delay1"`, `"delay2"`): the engine's output into MDT's reverb mixer (`REVERB_MIX_CH_LXR`) and both delay inputs (`LXR_DELAY_SLOT` 32/33, left and right at half each: the delays are mono), with the curves of TRIO and ANALOG. Test: `drums sends [R D1 D2]` (with the reverb return's peak: 0 without the send, 10 with a snare hit at 100).
- The LXR's FX bus (OpenElixir-02's: distortion tube/fold/rat, ring modulator, compressor, delay normal/ping pong; its reverb is off there): imported unchanged (MDT `1cd878a2`), then built in. PAGE 3 "FX BUS" on the Synth Drums page shows the FX page of the FX type (the LXR's labels: P1 is Overdrive, Frequency, Attack or Time); a voice goes through it with its audio output set to FX. Checked with a standalone harness (each type: the sound changes; the delays' echoes, no DC afterwards); found on the way: the tube and fold distortion leave DC (the LXR's outputs are AC coupled: a 10 Hz DC blocker on the engine output now), and the FM oscillators' float to unsigned conversion is undefined for negative values (UBSan; `lxr_f2u()`, as the Cortex-M7 converts). The rat with feedback self-oscillates (by design). Pi: +0.3 to +1.2 % audio CPU with the FX on. Teensy: FX buffer 64 KB in RAM2, the FX code but the bus and the plain delay in flash (RAM1 free 26 KB / 18 KB).
- Mixer page (2026-11-03): DSYNTH LO and HI, two channels after DRM (volume 0..100 each, meters; `synthdrums.json` `"volume"`). The engine renders its two mixes separately (the LXR's DACs); SPLIT on the Synth Drums page's GLOBAL view picks the voices of each: ENGINE (default: the drum engine's voices LO, snare, cymbal, hi-hat HI), KIT (the kit's "St1"/"St2"), ALL LO; FX MIX: the FX bus' channel. Voices routed to the FX bus stay on it, so a kit that routes all voices through the FX bus (28 of the 117 installed kits, e.g. Brownie) plays in one channel. Reverb and delay sends take both mixes. Test: `drums mix [SPLIT FX]` (with both mixes' peaks), `drums volume LO HI`. Pi: audio CPU 17.4 % (the engine now sends 6 blocks).

## Open
- The sample settings' pitch for the synthesized drums (a per-step note or pitch to the LXR note).
- Teensy hardware: CPU (`AudioProcessorUsage()`), flash table reads in the audio interrupt.
- Split for kits that route every voice through the FX bus: a SPLIT mode that takes the voices off the FX bus (without its effect), or a second FX bus instance per mix (CPU, the 64 KB FX buffer twice).
- MIDI channels as settings: the synthesized drums' channels are `#define`s (`LXR_DRUMS_MIDI_CHANNEL` 13, `LXR_SYNTH_MIDI_CHANNEL` 14), so the MIDI channels page (`UI_func_midi_channels`) can't show them and its conflict check doesn't see them. TODO: variables as `drum_midi_channel` (saved in `synthdrums.json`), rows "SYN DRUM" and "SYN NOTE" on that page; instrument 10 follows SYN NOTE.
- Kit banks from LXR kit collections (done 2026-11-03; TODO: the same for Android, whose card image comes from `addon/SD`): the LXR factory kits and the HRTL collections (`tmp/lxr`, not in git: their licences are unclear, so not in `addon/SD`) installed on the SD card as banks, one folder per bank in `/SYNTHKITS` (`/SYNTHKITS/FACTORY/NN-NAME.snd`, as an LXR project folder; `/SYNTHKITS` itself: the user bank). Tool `tools/synthkits.py`: LXR project folders to banks (placeholder kits left out, duplicates of other projects' kits too), installed into an SD image (mtools) or on the Pi's card (TFTP, `sdmkdir`/`sdmv`). MDT: the slots' bank (`find_sd_synthdrums_slot()` per bank, the occupied slots cached per bank), a Load/Save entry "Synth Kits" as "Name Braids" (turning goes through the kits and loads them, push: name and save), the Synth Drums page's KIT through all kits of all banks, SAVE KIT and MORPH KIT with the bank. Installed: FACTORY 85 kits (PROJ00's 63, plus 22 from PROJ01-05 whose parameters differ from PROJ00's kits of the same name), HRTLUNTZ 16, HRTLDLC 16 (the rest of both: "Initkit" placeholders); on `host/sd.img` and the Pi's card. A kit is `bank * 100 + slot` (`drums loadslot K`, `drums banks`); performances keep the morph kit as bank folder and slot (`"morph_bank"`), so a new bank doesn't shift it. Turning the Synth Kits page loads every kit it passes (as Braids' page): unsaved edits of the kit are lost then.

- LXR patterns and songs as MDT performances: `tools/lxr2mdt.py`, documented in `LXR_PATTERN_CONVERTER.md` (done 2026-11-03: steps, velocities, chance per bar, song, kit, tempo). TODO, in its order there: step notes (the factory patterns' note 63: 3 semitones), parameter locks, a kit per pattern, step probabilities, flams and shift, polymeter, shuffle.

### Polyphonic note synth (option A, planned)
The engine is one LXR: 6 voice slots, each one monophonic voice (a new trigger cuts the slot's sound), the voices are one-shots (no sustain: percussive and plucked sounds, velocity yes, note-off nothing to do). Polyphony therefore uses several slots for one sound, within the one engine:
- POLY (1..6) next to NOTE VOICE on the GLOBAL view: the note voice's engine and sound are copied to the next POLY-1 slots and kept in step (editing the voice, kit load, morph). A "copy slot" in the engine (`kitEngines_loadVoice()` does it for kits: the slot's parameters by role).
- Notes on the note channel go round robin to the group; with all voices busy the oldest one is taken.
- The group's slots don't play their own drums meanwhile (their drum notes play the synth sound). Track 7 shares slot 6: the group ends at slot 6 or leaves it out.
- No extra CPU or RAM: works on the Teensy too; MDT code plus the copy in the engine. Saved in `synthdrums.json` (`"poly"`).
- Not chosen (for now): a second engine instance for the synth (drums and a 6-voice synth at once): the LXR engine's state is global (`voiceSlots`, `activeParameters`, `fxBus`, ...), so a context struct throughout the imported sources or the engine compiled twice with renamed symbols; double CPU (Pi about +7 %); no room on the Teensy (RAM1 18-26 KB free, RAM2 has the FX buffer). Pi/desktop only, its own flag, if wanted later.

## Steps

### 1. The engine as a library (desktop first)
- Copy the DSP code into MDT as a third-party library (`MicroDexed-touch/third-party/lxr/`, keeping the GPL headers and `NOTICE.md`): `DSPAudio/` without `Samples.c`, `wavetable.c`, `transientTables.c`, the voice files, `modulationNode.c`, `lfo.c`. Leave out sequencer, MIDI parser, preset manager, UI, HAL, USB.
- Replace the STM32 parts: `stm32f7xx_hal.h` includes, `__QADD16`/`__SSAT` (CMSIS intrinsics: available on the Teensy, a portable fallback for the Pi/desktop, which build MDT for AArch64/x86), `INDTCM`/`IN_ITCM_RAM` (`DMAMEM`/`FASTRUN` on the Teensy, empty elsewhere), `REAL_FS` (44100).
- Globals (`voiceArray`, `snareVoice`, `cymbalVoice`, `hatVoice`, `fxBus`): keep them for now (one engine instance), wrap them in step 2.
- Check: compiles in the desktop build (`port/host`), the Pi build and `tools/teensy-build.sh`.

### 2. An audio object and the CPU cost
- `AudioSynthLXR : AudioStream` (stereo out): `update()` calls the LXR mixer (`mixer_calcNextSampleBlock (output, output2)`, interleaved stereo for its 2 DACs) twice per 128 sample block and sums or routes the two stereo pairs (the LXR mixer routes each voice to DAC 1 or 2; one stereo out in MDT); `noteOn (track, velocity, note)` calls `Drum_trigger`, `Snare_trigger`, `Cymbal_trigger`, `HiHat_trigger (vel, isOpen, note)` (`seq_triggerVoice` in `sequencer.c` shows the mapping, including the open/closed hi-hat choke).
- Into MDT's graph beside the sample drums (`drum_mixer_l/r` in `MicroDexed-touch.ino`), behind a `config.h` flag (`LXR_DRUMS`), like `APC`.
- Default kit: the LXR's init values (`initDrumVoice`, `Snare_init`, ...) or a kit converted from an LXR kit file.
- Measure the render time: desktop and Pi (`mdtstats`, max render ticks), Teensy (`AudioProcessorUsage()` per object) with all 7 tracks playing, with and without Dexed. Decide here whether the Teensy gets it (all PSRAM builds, a lighter variant, or Pi/desktop only).

### 3. Triggering from MDT
- MIDI: notes on the drum channel map to the 7 tracks (a fixed note map; the LXR itself gives each voice its own MIDI channel, `midi_MidiChannels` in `MidiParser.c`).
- MDT's drum sequencer: a drum slot can point at an LXR track instead of a sample (`drum_config`), so existing patterns play it.
- Check: a `.sim` test (`port/tests/host`) that plays a pattern and checks the output level (`--record`).

### 4. Parameters and kits
- A parameter table on MDT's side: name, range, voice, setter (from `ParameterArray.h` and the LXR's `paramArray` setters, `ParameterArray.c`/`MidiParser.c`), so the UI, MIDI CC and the controllers share it.
- Kits: save and load the parameter values as MDT files on the SD card (MDT's own format, like the drum set and performance files); optionally an importer for LXR kit files (`presetManager.c`, `preset_readDrumsetData`).
- Velocity modulation (6 slots) and morphing between two kits: once the parameter table exists.

### 5. UI
- A drum synth page per voice (oscillator, envelopes, filter, distortion, LFO, mix), at 320×240 and the native 480×320 (`UI_NATIVE_PLAN.md`).
- APC / Maschine Jam: pads trigger the tracks, encoders edit the selected voice.
- This is most of the work.

### 6. Sequencer ideas (MDT feature, optional)
- Per-step probability, flams and parameter locks for LXR tracks in MDT's drum sequencer; a Euclidean generator. Each a separate MDT feature, Teensy-compatible.

### 7. FX bus (optional)
- Ring modulator and bus distortion as Teensy Audio objects, if MDT wants them.

## Licence and naming
- GPL-3.0-only; MDT is GPL-3 (with Apache-2 parts), so the code can go in. The section 7 terms in `NOTICE.md` travel with the code:
  - The trademark term: "Erica Synths" and "LXR" not in a way that suggests endorsement. A truthful credit ("drum engine based on the LXR firmware by Erica Synths") is fine; the UI and flag names avoid "LXR" as a product name (e.g. "Synth drums").
  - The marking term is written for modified LXR firmware; check with the MDT developers how they read it for MDT.
- GPL-3.0-only (not "or later"): fine for MDT, which is GPL-3.
- Ask the MDT developers before step 2 is proposed upstream.

## Checks
- Desktop and Pi build, `tools/teensy-build.sh`, `port/tests/host/run.sh`.
- Sound against the LXR hardware, if one is available: the same kit, trigger and parameters; record both and compare.
- No new audio underruns (`mdtstats`) with all tracks playing.
