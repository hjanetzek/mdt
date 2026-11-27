# Synth engines on MIDI channels: plan

Status (2026-11-27): step 1 done (MDT branch `engines`); see "Done". Goal: one model of "the engines a setup uses", built-in and plugin alike, so that a page can assign engines to the 16 MIDI channels (one or a layer per channel), engines can be enabled or left out, and engines can run in several instances. Like all features this goes in MDT (`MicroDexed-touch/`), Teensy-compatible; the ports need nothing new.

## Today

The plugin slots (`PLUGIN_PLAN.md`) hold three plugins (TestSine, MiniSub, J6) in two slots. Every other engine is built in, with a fixed number of instances allocated at boot: Dexed x4, ePiano, MicroSynth x2, Braids, multisample x2, drums, slices, granular, Trio x2, Analog x2, Synth Drums, LXR (drum channel and note voice). Each has its own MIDI channel variable, and the knowledge "which engines exist, their channel, name, page" is repeated in many places:

| Where | What it knows per engine |
|---|---|
| `MicroDexed-touch.ino` `handleNoteOn` / `handleNoteOff` / `handleControlChangeDevice` | the routing: `midi_for(MIDI_INST_x, channel matches)` per engine, then its note code |
| `sequencer/unified_seq_output.cpp` `useq_resolve()`, `useq_instrument()` | sequencer code (`UseqInstrument`) -> MIDI channel, -> `MidiInstrument` |
| `sequencer/unified_seq_ui.cpp` `useq_instrument_name()`, `unified_seq_ui_live.cpp` / `_patt.cpp` `destShort()` | names (8 and 3 characters) |
| `sequencer/unified_seq_ui_live.cpp`, `virtual_input.cpp` | the engine's page (and the instance the page shows) |
| `UI.cpp` MIDI channels page (`midi_channel_layout`, `_labels`, `midi_channel_ptr()`), `count_omni()`, `count_midi_channel_duplicates()` | rows, labels, the channel variable |
| `mykontrol.cpp` `dest_target()`, `page_dest()` | kind, instance, name, channel, page |
| `virtualkeyboard.cpp` | the on-screen keyboard's channel per instrument |
| `ambient/ambient_garden_impl.h`, `apc.cpp`, `midi_cc_mapping.h` | some channels directly (Braids, Dexed, drums) |
| `dexed_sd.cpp` | where each channel is saved (configuration, `sequencer.json`, the engine's JSON) |

Adding an engine (LXR, the plugin slots) meant touching all of them; a page "per channel" would need all of them too.

## The model

An **engine instance**: one playable thing with a MIDI channel. For a built-in engine it is one of its fixed instances (Dexed 3, Trio 2, the LXR note voice); for a plugin it is a slot. Each has:

- its sequencer code (`UseqInstrument`: 0..15, 65..67, 68.. for the slots: unchanged, saved songs keep them) and its `MidiInstrument` (the routing target),
- names: long (the MIDI channels page, 15 characters), 8 (the sequencer), 3 (track lists),
- its MIDI channel (a getter / setter over the existing variable: saved where it is saved today),
- its page (and the selection that page needs: Dexed instance, MicroSynth instance, multisample, ANALOG / TRIO instance, plugin slot),
- present or not in this build (granular, LXR, Dexed 3/4, plugins by flag),
- later: its mixer strip, enabled / disabled, its plugin (for slots).

## Steps

1. **The engine table** (no behaviour change). `MicroDexed-touch/engines.h/.cpp`: a const table (`PROGMEM`, the accessors `FLASHMEM`: no RAM1 on the Teensy) of the engine instances in the MIDI channels page's order, with the fields above; lookups by sequencer code, by `MidiInstrument`, by index. Then the consumers that only read become table lookups: `useq_resolve()` / `useq_instrument()`, the names, the page jumps (`virtual_input`, the LIVE tab), the MIDI channels page (rows, labels, channel), `count_omni()` / `count_midi_channel_duplicates()`, My Kontrol's `dest_target()`. The routing in `handleNoteOn` and the engines' own code stay. Test: the existing `.sim` tests unchanged, plus a control command `engines` (index, codes, names, channel, present) and `tests/host/engines.sim`. Teensy: both environments, RAM1 unchanged within a few hundred bytes.
2. **Routing from the table.** `handleNoteOn` / `Off` / CC loop over the table for the channel match (`midi_for(e.midi_inst, channel matches)`) and call the engine's note function (a function per kind: the per-engine code moves into small `engine_note_on(kind, instance, ...)` functions, unchanged inside). Then a new engine is one table row and its functions. Risk: the drum / slice / multisample note paths are long; keep them as they are behind the function.
3. **Built-in engines as plugins** ("built-in plugins"). A descriptor per built-in engine kind whose `create()` hands out one of its static instances (not allocating), its page as the plugin's custom page (an API addition: `page`), its parameters empty (the engine's page edits them). Slots and built-ins then share one notion: "an engine in the setup". Enabling / disabling: a disabled built-in gets no MIDI (channel OFF) and its audio objects are set inactive (`AudioStream::active`, so they cost nothing; silence skip covers most already). The number of instances stays what each engine has (4 Dexed, 2 Trio, ...) until step 6.
4. **The page per MIDI channel.** 16 rows: per channel the engines on it (one, or a layer: several engines on one channel play together, as today), with add / remove / select; OMNI and OFF as now. The per-engine view stays as a second tab (it is today's page). Saved as today (each engine's channel where it is), so performances stay compatible. Needs a small editor of a set (the engines of a channel).
5. **More plugin slots.** Two slots aren't enough for "the engines I want, several of one": 8 (ports; the Teensy as RAM allows). The cost is the shared mixers, not the slots: the delay input mixer has 44 channels and 40 are taken. A submixer for the slots (each slot's level and sends inside it, one strip each into master, reverb and the delays), the slots' `UseqInstrument` 68.. and `MidiInstrument` 21.. ranges grown, the MIDI channels page rows from the table (step 1).
6. **Built-in engines converted to real plugins**, one at a time where it pays: state into the instance, allocation in `create()` (RAM only while loaded, any number of instances, and on the ports each instance its own task for the audio threads). Needs the plugin API additions the plugin sources ask for too (`PLUGIN_PLAN_PICOVINTAGE.md`): SD access in `create()` (presets, banks), the custom page, pitch bend, voice groups as tasks. Order by payoff and effort: Braids (small, its shared state already fixed), MicroSynth, ePiano, Dexed (banks from SD, a big page), Trio / Analog; drums, slices, multisample and granular share the sample pool (later or never); LXR has global state across the imported OpenElixir sources (`PLUGIN_PLAN.md` step 8: only if two LXR are wanted).

## Done

- **Step 1** (2026-11-27): `MicroDexed-touch/engines.h/.cpp`, 22 rows. Read from it: the sequencer's channel and routing target per internal instrument (`useq_resolve()`, `useq_instrument()`), its names (`useq_instrument_name()`, `destShort()` in PATT / LIVE), the page jumps (`virtual_input_instrument_page()`, the LIVE tab), the MIDI channels page (rows, labels, editing; its layout stays in `UI.cpp`), `count_omni()`, `count_midi_channel_duplicates()`. Not yet: My Kontrol's `dest_target()` / `page_dest()` (its own names and kinds; step 2), the on-screen keyboard's channel per instrument, Ambient Garden's and the APC's direct channel reads, `useq_ins_list` (the track instrument list). Behaviour changes: the LIVE tab's page jump selects the track's MicroSynth / multisample instance (as `virtual_input` did); with two Dexed the MIDI channels page shows no Dexed 3 / 4 rows. Teensy: RAM1 code 144 bytes smaller (the replaced switches were RAM1 code). Test aid `engines [I]` (desktop and Circle), `tests/host/engines.sim` (rows, codes, a channel edited on the MIDI channels page, a plugin slot's channel).

## Open questions

- Upstream: the MDT maintainer's view on an engine table and a per-channel page (it touches the routing every instrument uses).
- Layers: several engines on one channel play together today. The per-channel page shows and edits that; should it also offer key splits (later)?
- Teensy: how many plugin slots fit next to the built-ins; built-ins disabled at runtime still use their static RAM until step 6.
- The sequencer's track instrument list (`useq_ins_list`) from the table too (step 1 or 3), with disabled engines hidden.
