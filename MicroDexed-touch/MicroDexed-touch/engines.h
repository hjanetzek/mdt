/*
   MicroDexed-touch: the synth engines (port/ENGINES_PLAN.md).

   One table of the engine instances a setup can play: the built-in engines'
   fixed instances (Dexed 1-4, ePiano, MicroSynth 1-2, Braids, multisample
   1-2, drums, slices, granular, Trio 1-2, Analog 1-2, Synth Drums, the LXR
   Drums' drum channel and note voice) and the synth plugin slots. Per
   instance: its sequencer code (UseqInstrument), its routing target
   (MidiInstrument), names, its MIDI channel (over the variable it has always
   had: saved where it was saved) and its page. The rows are in the MIDI
   channels page's order; an instance not in this build (Dexed 3 / 4 with
   two Dexed, granular, LXR, plugin slots) is absent, not removed, so the
   indices are the same in every build.
*/
#ifndef ENGINES_H_
#define ENGINES_H_

#include <stdint.h>
#include <stddef.h>

enum EngineKind : uint8_t {
  ENGINE_DEXED, ENGINE_GRANULAR, ENGINE_EPIANO, ENGINE_TRIO, ENGINE_ANALOG,
  ENGINE_MICROSYNTH, ENGINE_BRAIDS, ENGINE_MULTISAMPLE, ENGINE_DRUMS, ENGINE_SLICES,
  ENGINE_SYNTHDRUMS, ENGINE_LXR_DRUMS, ENGINE_LXR_NOTE, ENGINE_PLUGIN
};

#define ENGINE_NO_USEQ 0xFF  // no sequencer code (the LXR Drums' drum channel: their drums are drum table entries)

struct mdt_engine {
  uint8_t kind;          // EngineKind
  uint8_t instance;      // of its kind: Dexed 0..3, Trio 0..1, plugin slot 0..1, ...
  uint8_t useq;          // UseqInstrument, ENGINE_NO_USEQ: none
  uint8_t midi_inst;     // MidiInstrument (the routing target of the sequencer's notes)
  const char* label;     // the MIDI channels page, up to 15 characters: "DEXED INST #1"
  const char* name;      // the sequencer, up to 8: "DEXED 1"
  const char* short_name;  // track lists, up to 3: "DX1"
};

#define ENGINE_COUNT 28  // (engines_out: a bit each, at most 32)

// the rows (engines.cpp's table order)
enum EngineRow : uint8_t {
  ENGINE_ROW_DX1, ENGINE_ROW_DX2, ENGINE_ROW_DX3, ENGINE_ROW_DX4, ENGINE_ROW_GRN, ENGINE_ROW_EP,
  ENGINE_ROW_TR1, ENGINE_ROW_TR2, ENGINE_ROW_AN1, ENGINE_ROW_AN2, ENGINE_ROW_MS1, ENGINE_ROW_MS2,
  ENGINE_ROW_BRD, ENGINE_ROW_MP1, ENGINE_ROW_MP2, ENGINE_ROW_DRM, ENGINE_ROW_SLC, ENGINE_ROW_SDR,
  ENGINE_ROW_LXD, ENGINE_ROW_LXN, ENGINE_ROW_PL1
};
#define ENGINE_NO_ROW 0xFF

uint8_t engine_count(void);                    // ENGINE_COUNT
const mdt_engine* engine_get(uint8_t index);   // NULL: no such index
bool engine_present(uint8_t index);            // in this build
int8_t engine_by_useq(uint8_t useq);           // the index, -1: none (or absent)
int8_t engine_by_useq_any(uint8_t useq);       // the same, absent ones too (their names)
int8_t engine_by_midi_inst(uint8_t midi_inst); // by MidiInstrument: the index, -1: none (or absent)
// The codes of upstream MicroDexed-touch's VintageSynthCollection engines
// (vsc_ids.h: USEQ_INS_VSC + id, MIDI_INST_VSC + id) play the plugin slot
// holding the engine's plugin (engine_vsc_plugin(): MD, SM, MT, J6, OB),
// the first such slot; nothing without one. engine_by_useq(),
// engine_by_useq_any() and engine_by_midi_inst() return that slot's row.
const char* engine_vsc_plugin(uint8_t vsc_id);   // its plugin's name, NULL: none (yet)
int8_t engine_vsc_row(uint8_t vsc_id);           // the slot's row, -1: none
// its names (the sequencer's lists): up to 8 / 3 characters ("VINT MD", "VMD")
const char* engine_vsc_name(uint8_t vsc_id, bool short_name);
// the routing (midi_routing.h): the instrument a device's target means (an
// upstream VSC id: the slot's MIDI_INST_PLUGIN + s, MIDI_INST_SILENT without
// one), any other unchanged
uint8_t engine_midi_target(uint8_t midi_inst);

// the MIDI channel: 1..16, MIDI_CHANNEL_OMNI, MIDI_CHANNEL_OFF; MIDI_CHANNEL_ABSENT
// for an absent instance (set: ignored)
uint8_t engine_channel(uint8_t index);
void engine_set_channel(uint8_t index, uint8_t channel);

// in the setup (enabled) or left out, per performance (engines.json, saved
// and loaded by dexed_sd.cpp): a left-out engine gets no MIDI (note-offs
// still, so no note hangs), the sequencer doesn't play it, the instrument
// lists, the MIDI channels checks, My Kontrol and the on-screen keyboard
// skip it; its page still opens. Default: all enabled. A plugin slot is
// enabled while it holds a plugin (derived: engine_set_enabled() refuses it).
// An engine not in this build keeps its flag (a performance from another
// build keeps it when saved again).
bool engine_enabled(uint8_t index);
bool engine_set_enabled(uint8_t index, bool on);  // false: a plugin slot, no such index
bool engine_left_out(uint8_t index);              // in this build and not enabled
// the plugin slot using the left-out engine's mixer strip (mixer_strips.h),
// -1: none. Such an engine can't be enabled (engine_set_enabled() false)
// until that slot is emptied: the slot isn't emptied behind the user's back
int8_t engine_strip_user(uint8_t index);
bool engine_useq_left_out(uint8_t useq);          // the same by sequencer code (false: none)
void engines_enable_all(void);                    // a performance without engines.json
int8_t engine_by_short_name(const char* short_name);  // -1: none

// the routing (the MIDI handlers, MicroDexed-touch.ino): the engine takes a
// message on MIDI channel inChannel by its channel rule: its channel or OMNI;
// MicroSynth, slices, granular: their channel only (not OMNI); Synth Drums
// and the plugin slots: not OFF; the plugin slots: only with a plugin in them
bool engine_on_channel(uint8_t index, uint8_t inChannel);
bool engine_cc_on_channel(uint8_t index, uint8_t inChannel);  // CCs: the LXR Drums their channel only
// the engine's channel rule takes OMNI (false: MicroSynth, slices, granular,
// which play their channel only; the MIDI by Channel page greys them
// on its OMNI row)
bool engine_takes_omni(uint8_t index);
// the engine's row on the MIDI channels page, the order of the mixer's
// strips and the on-screen keyboard's instruments: SEQ (MIDI channel OFF:
// no MIDI input, the sequencer's tracks play it) 0, channels 1..16, OMNI 17;
// within a row the table's order
uint8_t engine_channel_group(uint8_t index);
// the order in which the handlers give the engines a message: the index at
// position k (0..ENGINE_COUNT-1); the first ENGINE_ROUTE_FIRST before the
// handlers' MIDI out (Synth Drums, LXR Drums, the plugin slots 1-8, Braids)
uint8_t engine_route(uint8_t k);
#define ENGINE_ROUTE_FIRST 12

// the engine's page; sets the selection that page shows (the Dexed, the
// MicroSynth, the multisample, the ANALOG / TRIO instance, the plugin slot)
typedef void (*engine_page_fn)(uint8_t param);
engine_page_fn engine_page(uint8_t index);

// the mixer (the mixer page, port/ENGINES_PLAN.md step 5b): the level 0..100
// of an engine through the variable and update function it has always had
// (Dexed's, the E-Piano's sound intensity, the drums' volume, the plugin
// slot's volume, ...), its meter (its peak object: 0..1 since the last read;
// 0 for one without: granular). Some rows share one level: the slices the
// drums' (drum_mixer), the LXR Drums' note voice their drum channel's
// (lxrdrums_level); engine_level_row() is the row that owns it (itself
// otherwise). engine_level_row() is in engines.cpp, the others in UI.cpp
// with the mixer page (each kind's level code, as the note code of the
// kinds is in MicroDexed-touch.ino). Absent rows: 0, false.
uint8_t engine_level_row(uint8_t index);
uint8_t engine_level(uint8_t index);
bool engine_set_level(uint8_t index, uint8_t level);  // false: unchanged, absent
float engine_peak(uint8_t index);

// test aid: the messages each engine got from the routing (MicroDexed-touch.ino),
// read and cleared by the control command "engines notes|offs|ccs [clear]"
enum EngineMessage : uint8_t { ENGINE_MSG_NOTE_ON, ENGINE_MSG_NOTE_OFF, ENGINE_MSG_CC, ENGINE_MSG_KINDS };
void engine_count_message(uint8_t message, int8_t index);  // index -1: ignored

// test aid of the ports' control command "engines": [INDEX], notes / offs / ccs
// [clear], clear, channel I CH, on CH N V [DEV], off CH N [DEV], cc CH C V [DEV],
// enable I, disable I, save N, load N (engines.json alone), perf save N,
// perf load N (the whole performance), seq on DEST N V, seq off DEST N (the
// sequencer's output)
void engines_command(const char* args, char* reply, size_t size);

// test aid of the ports' control command "dexed": I (status: split=MODE
// parts=K/POLYPHONY live=N guard=G xrun=X), split I on|off|reverse (the
// voice parts; off: getSamples() as before), note I N V (0: off), data I
// ADDR V (a voice parameter), init I (the init voice)
void dexed_command(const char* args, char* reply, size_t size);

#endif
