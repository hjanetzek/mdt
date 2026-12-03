// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_tools.h : pattern operations used by the editors
//
//  Hardware independent (tested on the PC). Every function works on one
//  pattern and only on events whose layer is in layerMask. Callers take an
//  undo snapshot (UseqStore::snapshot) before a tool runs.
// ============================================================================
#pragma once
#include "sequencer/unified_seq_store.h"


// ---------------------------------------------------------------------------
//  Scales
// ---------------------------------------------------------------------------
enum UseqScale : uint8_t {
  USEQ_SCALE_MAJOR = 0, USEQ_SCALE_MINOR, USEQ_SCALE_DORIAN, USEQ_SCALE_PHRYGIAN,
  USEQ_SCALE_LYDIAN, USEQ_SCALE_MIXOLYDIAN, USEQ_SCALE_LOCRIAN, USEQ_SCALE_HARM_MINOR,
  USEQ_SCALE_MEL_MINOR, USEQ_SCALE_PENTA_MAJ, USEQ_SCALE_PENTA_MIN, USEQ_SCALE_BLUES,
  USEQ_SCALE_CHROMATIC, USEQ_SCALE_COUNT
};
extern const uint16_t useq_scale_mask[USEQ_SCALE_COUNT];   // bit n = semitone n
extern const char     useq_scale_names[USEQ_SCALE_COUNT][10];

// ---------------------------------------------------------------------------
//  Editing tools (return the number of changed events, < 0 on error)
// ---------------------------------------------------------------------------
// semitones for NOTE / CHORD / PITCHED_DRUM / POLY_PRESSURE; drum notes
// (track plays drums) only when includeDrumNotes
int32_t useq_tool_transpose(UseqStore& st, uint8_t p, int8_t semis, uint8_t layerMask);

// move note starts to the nearest grid line (grid in ticks, e.g. 24 = 1/16)
// strength 100 = fully on the grid, 50 = half way
int32_t useq_tool_quantize(UseqStore& st, uint8_t p, uint8_t gridTicks, uint8_t strength,
  uint8_t layerMask);

// pitch to the nearest note of the scale (ties go down)
int32_t useq_tool_scale_quantize(UseqStore& st, uint8_t p, uint8_t root, uint8_t scale,
  uint8_t layerMask);

// shift all events (and FX) by 'steps' inside the pattern length, wrapping
int32_t useq_tool_rotate(UseqStore& st, uint8_t p, int16_t steps, uint8_t layerMask);

// mirror the pattern in time (notes and FX)
int32_t useq_tool_reverse(UseqStore& st, uint8_t p, uint8_t layerMask);

// length x2 and copy the content into the new half
int32_t useq_tool_double(UseqStore& st, uint8_t p);

// a note every 'every' steps starting at 'offset' (NOTE or CHORD kind)
int32_t useq_tool_fill(UseqStore& st, uint8_t p, const UseqNote& proto, uint8_t every, uint8_t offset);

// random timing (+/- ticks, only later never earlier than the step) and velocity
int32_t useq_tool_humanize(UseqStore& st, uint8_t p, uint8_t timingTicks, uint8_t velAmount,
  uint8_t layerMask, uint32_t seed);

// set all note lengths (ticks) or scale them (percent)
int32_t useq_tool_set_length(UseqStore& st, uint8_t p, uint16_t ticks, uint8_t layerMask);

// remove notes or controllers or FX; kinds: bit per UseqNoteKind
int32_t useq_tool_clear_kinds(UseqStore& st, uint8_t p, uint8_t kindMask, uint8_t layerMask);

// move all events of one layer to another (merge)
int32_t useq_tool_move_layer(UseqStore& st, uint8_t p, uint8_t fromLayer, uint8_t toLayer);

// Live Sequencer layer actions: the layers stay without gaps.
//   merge = true:  layer L goes into L-1 (not for layer 0)
//   merge = false: layer L is deleted
// layers above L move down by one. Returns the number of changed events.
int32_t useq_tool_remove_layer(UseqStore& st, uint8_t p, uint8_t layer, bool merge);
// notes of the same pitch in the same layer starting at most windowTicks
// apart become one note (earlier start, louder velocity, later end)
int32_t useq_tool_remove_duplicates(UseqStore& st, uint8_t p, uint8_t layerMask, uint8_t windowTicks = 3);
// bridges between the SONG and the LIVE part
//   bounce: the layers in layerMask of src become one new SONG pattern (dst)
//   load:   src (a SONG pattern) replaces layer 1 of the live pattern dst
int32_t useq_tool_bounce(UseqStore& st, uint8_t src, uint8_t dst, uint8_t layerMask);
int32_t useq_tool_load_into_layer(UseqStore& st, uint8_t src, uint8_t dst, uint8_t layer);
// the same for a track's layer mute bits (bit L removed, upper bits down)
uint8_t useq_layer_mutes_after_remove(uint8_t mutes, uint8_t layer);

// controllers: drop values that repeat the previous one (thins live recordings)
int32_t useq_tool_thin_controllers(UseqStore& st, uint8_t p, uint8_t layerMask);

// generate a part (MDTracker GENERATE): replaces the notes of one layer
enum UseqGenStyle : uint8_t { USEQ_GEN_BASS = 0, USEQ_GEN_MELODY, USEQ_GEN_ARP, USEQ_GEN_CHORDS, USEQ_GEN_COUNT };
extern const char useq_gen_style_names[USEQ_GEN_COUNT][8];
int32_t useq_tool_generate(UseqStore& st, uint8_t p, uint8_t root, uint8_t scale, uint8_t octave,
  uint8_t style, uint8_t density, uint32_t seed, uint8_t layer);

// ---------------------------------------------------------------------------
//  Chord Arranger
// ---------------------------------------------------------------------------
// chord from held notes, ported from arranger.cpp (updateCurrentChord):
// >= 3 notes; returns false (and an inactive chord) when nothing fits.
// typeName: the old names ("Major", "Minor", "m7", "Maj7" ...)
bool useq_detect_chord(const uint8_t* notes, uint8_t n, UseqChordInfo& chord, const char** typeName);
void useq_chord_name(uint8_t root, const char* typeName, char* out);     // "A Minor"

// Smart Filter of the drum settings: is a drum sample used by the sequencer?
// (a drum note with its MIDI note on a drum track / drum pattern, or a
// pitched drum with its sample number). Hook for UI.cpp,
// findSmartFilteredSample(), directly before "// Check Live Sequencer":

bool useq_drum_sample_in_use(const UseqStore& st, uint8_t sample, uint8_t midinote);

// ---------------------------------------------------------------------------
//  Analysis (for the info bar and preview)
// ---------------------------------------------------------------------------
// best matching major or minor key; returns false without pitched notes
bool useq_detect_key(const UseqStore& st, uint8_t p, uint8_t& root, uint8_t& scale);

// lowest / highest pitch of note-like events (false if none)
bool useq_pitch_range(const UseqStore& st, uint8_t p, uint8_t& lo, uint8_t& hi);

// chains that use the pattern; writes up to max ids, returns how many in total
uint8_t useq_pattern_usage(const UseqStore& st, uint8_t p, uint8_t* chains, uint8_t max);

// events after the pattern length (kept, but not played)
uint16_t useq_events_beyond_length(const UseqStore& st, uint8_t p);
