// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_types.h : data model
//
//  Time:   a pattern has 1..128 steps (16th grid). Each step has 24 ticks
//          (96 PPQN). A note sits on (step, tick); tick is the micro offset
//          kept from live recording, 0 = exactly on the grid.
//  Notes:  sparse, sorted list per pattern -> many notes per step, empty
//          steps cost nothing, any step is found by binary search.
//  FX:     sparse, sorted list per pattern -> many FX per step, executed in
//          slot order before the notes of that step.
// ============================================================================
#pragma once
#include "sequencer/unified_seq_config.h"

// ---------------------------------------------------------------------------
//  Note events (8 bytes)
// ---------------------------------------------------------------------------
enum UseqNoteKind : uint8_t {
  USEQ_KIND_NOTE = 0,  // note, vel, len; aux = chance % (0 = always)
  USEQ_KIND_CHORD = 1,  // note = root, aux = chord (useq_chord_aux)
  USEQ_KIND_PITCHED_DRUM = 2,  // note = pitch, aux = drum sample index
  USEQ_KIND_CC = 3,  // note = controller, vel = value 0..127
  USEQ_KIND_PITCHBEND = 4,  // note = 0, vel = MSB, aux = LSB (14 bit)
  USEQ_KIND_CHAN_PRESSURE = 5,  // note = 0, vel = pressure
  USEQ_KIND_POLY_PRESSURE = 6,  // note = note, vel = pressure
  USEQ_KIND_AUTOMATION = 7,  // note = UseqAutomation, vel = value
  USEQ_KIND_COUNT = 8
};

// Automation events (kind USEQ_KIND_AUTOMATION)
enum UseqAutomation : uint8_t {
  USEQ_AUTO_LAYER_MUTES = 0,    // vel = layer mute bits (bit set = muted)
  USEQ_AUTO_TRACK_MUTE = 1     // vel = 0 unmute, 1 mute
};

inline bool useq_is_live_track(uint8_t t) { return t >= USEQ_LIVE_FIRST && t < USEQ_NUM_TRACKS; }

// Kinds whose 'note' field does not identify the event (one value per tick)
inline bool useq_kind_is_mono_controller(uint8_t kind) {
  return kind == USEQ_KIND_PITCHBEND || kind == USEQ_KIND_CHAN_PRESSURE;
}
// Kinds that produce sound with a length (handled by the voice table)
inline bool useq_kind_is_note(uint8_t kind) {
  return kind == USEQ_KIND_NOTE || kind == USEQ_KIND_CHORD || kind == USEQ_KIND_PITCHED_DRUM;
}

static constexpr uint16_t USEQ_LEN_LATCH = 0;   // hold until next note on track

struct UseqNote {
  uint8_t  step;    // 0..127
  uint8_t  tick;    // 0..23
  uint8_t  note;    // see kind
  uint8_t  vel;     // see kind, a real MIDI value (no encodings)
  uint16_t len;     // gate in ticks, may reach past the pattern end
  uint8_t  flags;   // bits 0-1 layer, bits 2-4 kind, bits 5-7 reserved
  uint8_t  aux;     // see kind

  uint8_t      layer() const { return flags & 0x03; }
  UseqNoteKind kind()  const { return (UseqNoteKind)((flags >> 2) & 0x07); }
  void setLayer(uint8_t l) { flags = (flags & ~0x03) | (l & 0x03); }
  void setKind(UseqNoteKind k) { flags = (flags & ~0x1C) | (((uint8_t)k & 0x07) << 2); }
};
static_assert(sizeof(UseqNote) == 8, "UseqNote must stay 8 bytes");

// Sort key: step, tick, kind, note, layer. Identical keys are duplicates.
inline uint32_t useq_note_key(uint8_t step, uint8_t tick, uint8_t kind,
  uint8_t note, uint8_t layer) {
  if (useq_kind_is_mono_controller(kind)) note = 0;
  return ((uint32_t)(step & 0x7F) << 19) | ((uint32_t)(tick & 0x1F) << 14) |
    ((uint32_t)(kind & 0x07) << 11) | ((uint32_t)(note & 0x7F) << 4) |
    ((uint32_t)(layer & 0x03) << 2);
}
inline uint32_t useq_note_key(const UseqNote& n) {
  return useq_note_key(n.step, n.tick, n.kind(), n.note, n.layer());
}

inline UseqNote useq_make_note(uint8_t step, uint8_t tick, uint8_t note, uint8_t vel,
  uint16_t len, uint8_t layer = 0,
  UseqNoteKind kind = USEQ_KIND_NOTE, uint8_t aux = 0) {
  UseqNote n{ step, tick, note, vel, len, 0, aux };
  n.setLayer(layer);
  n.setKind(kind);
  return n;
}

// Pitch bend from a signed value -8192..8191
inline UseqNote useq_make_pitchbend(uint8_t step, uint8_t tick, int16_t bend, uint8_t layer = 0) {
  if (bend < -8192) bend = -8192;
  if (bend > 8191) bend = 8191;
  const uint16_t v = (uint16_t)(bend + 8192);
  return useq_make_note(step, tick, 0, (uint8_t)(v >> 7), 0, layer, USEQ_KIND_PITCHBEND,
    (uint8_t)(v & 0x7F));
}
inline int16_t useq_pitchbend_value(const UseqNote& n) {
  return (int16_t)(((uint16_t)n.vel << 7) | (n.aux & 0x7F)) - 8192;
}

// Chords (kind USEQ_KIND_CHORD): aux bits 0-3 chord type, bits 4-6 note count - 1
enum UseqChordType : uint8_t {
  USEQ_CHORD_MAJOR = 0, USEQ_CHORD_MINOR, USEQ_CHORD_7, USEQ_CHORD_AUG, USEQ_CHORD_DIM,
  USEQ_CHORD_MAJ7, USEQ_CHORD_MIN7, USEQ_CHORD_SUS2, USEQ_CHORD_SUS4, USEQ_CHORD_ADD9,
  USEQ_CHORD_9, USEQ_CHORD_MIN9, USEQ_CHORD_POWER, USEQ_CHORD_COUNT
};
inline uint8_t useq_chord_aux(uint8_t type, uint8_t noteCount) {
  if (noteCount < 1) noteCount = 1;
  if (noteCount > 8) noteCount = 8;
  return (type & 0x0F) | (uint8_t)((noteCount - 1) << 4);
}
inline uint8_t useq_chord_type(uint8_t aux) { return aux & 0x0F; }
inline uint8_t useq_chord_count(uint8_t aux) { return ((aux >> 4) & 0x07) + 1; }

// ---------------------------------------------------------------------------
//  Step FX (6 bytes). Values mirror the MDTracker command set so ranges and
//  names stay identical, plus INS (per-step instrument override).
// ---------------------------------------------------------------------------
enum UseqFxCmd : uint8_t {
  USEQ_FX_NONE = 0x00,
  USEQ_FX_REV = 0x01,
  USEQ_FX_DLY1 = 0x02,
  USEQ_FX_DLY2 = 0x03,
  USEQ_FX_CHR = 0x04,
  USEQ_FX_PAN = 0x05,
  USEQ_FX_VOL = 0x06,
  USEQ_FX_TRN = 0x07,
  USEQ_FX_GAT = 0x08,
  USEQ_FX_HLD = 0x09,
  USEQ_FX_ARP_STOP = 0x0A,
  USEQ_FX_ARP_STYLE = 0x0B,
  USEQ_FX_ARP_SPEED = 0x0C,
  USEQ_FX_ARP_LEN = 0x0D,
  USEQ_FX_ARP_MAXNT = 0x0E,
  USEQ_FX_ARP_OCT = 0x0F,
  USEQ_FX_ARP_VEL = 0x10,
  USEQ_FX_ARP_EUCL = 0x11,
  USEQ_FX_ARP_EUOFF = 0x12,
  USEQ_FX_ARP_RESET = 0x13,
  USEQ_FX_VOICE_UP = 0x14,
  USEQ_FX_VOICE_DN = 0x15,
  USEQ_FX_VOICE_SEL = 0x16,
  USEQ_FX_BANK_SEL = 0x17,
  USEQ_FX_POOL_SEL = 0x18,
  USEQ_FX_VOICE_CLR = 0x19,
  USEQ_FX_INS = 0x1A,   // instrument override for this step's notes (UseqInsCode)
  USEQ_FX_COUNT
};

extern const char    useq_fx_names[USEQ_FX_COUNT][3];
extern const uint8_t useq_fx_param_max[USEQ_FX_COUNT];
extern const uint8_t useq_fx_param_default[USEQ_FX_COUNT];

static constexpr uint8_t USEQ_FX_TARGET_TRACK = 0xFF;   // the playing track's instrument

// Instrument code used by FX INS and FX targets:
//   0..15  internal instrument (UseqInstrument)
//   16..31 USB host MIDI channel 1..16
//   32..47 DIN MIDI channel 1..16
//   48..63 USB device MIDI channel 1..16
//   64     CV output
//   65, 66 internal: TRIO 2, ANALOG 2
//   67..81 upstream's VintageSynthCollection engines (the plugin slot holding one)
//   200    internal: LXR Drums' note voice; 201..208 the synth plugin slots

struct UseqFx {
  uint8_t step;     // 0..127
  uint8_t slot;     // 0..7, execution order inside the step
  uint8_t cmd;      // UseqFxCmd
  uint8_t val;
  uint8_t target;   // USEQ_FX_TARGET_TRACK or an instrument id
  uint8_t flags;    // reserved
};
static_assert(sizeof(UseqFx) == 6, "UseqFx must stay 6 bytes");

inline uint16_t useq_fx_key(uint8_t step, uint8_t slot) {
  return ((uint16_t)step << 8) | slot;
}

// ---------------------------------------------------------------------------
//  Patterns, chains, song
// ---------------------------------------------------------------------------
// Pattern style. All styles use the same data and all editors work on all
// of them; the style picks the default editor and the recording behaviour.
//   LIVE: recorded performance - micro timing kept, CC / pitch bend /
//         pressure recorded, opens in the piano roll with controller lanes.
//   SDRUM: hits of the Synth Drums kit. A note is the MIDI note of a kit key
//         (AudioSynthDrums::note(key)); only notes that a key plays are
//         entered, the editors show the key's short name (BD, SD, CH ...).
enum UseqViewHint : uint8_t {
  USEQ_VIEW_DRUM = 0, USEQ_VIEW_INST = 1, USEQ_VIEW_CHORD = 2, USEQ_VIEW_SLICE = 3,
  USEQ_VIEW_LIVE = 4,
  USEQ_VIEW_SDRUM = 5,     // appended: saved projects keep their numbers
  USEQ_VIEW_COUNT
};
// one-shot hits of a kit (drum samples or synth drums): names instead of pitches
inline bool useq_view_is_hits(uint8_t v) { return v == USEQ_VIEW_DRUM || v == USEQ_VIEW_SDRUM; }

enum UseqPatternFlags : uint8_t {
  USEQ_PAT_TAPE = 0x01,  // segment of a tape track (fixed length, not in pattern pickers)
  USEQ_PAT_LIVE = 0x02   // the static pattern of a LIVE track (not in pattern pickers)
};

struct UseqPatternHeader {
  uint8_t length = 16;    // 1..128 steps, individually per pattern
  uint8_t viewHint = USEQ_VIEW_INST;
  uint8_t chance = 100;   // pattern trigger probability
  uint8_t velVar = 0;     // velocity variation
  uint8_t color = 0;
  uint8_t flags = 0;
  char    name[9] = { 0 };
};

struct UseqChainSlot {
  uint8_t pattern = USEQ_NONE;
  int8_t  transpose = 0;
  uint8_t layerMask = 0x0F;   // layers that play in this slot
  uint8_t repeat = 0;      // extra repeats of this slot (0 = play once)
};

struct UseqChain {
  UseqChainSlot slot[USEQ_CHAIN_SLOTS];
};

// Song Arranger: named row ranges. With the arranger on, the playing part
// loops until another part is requested.
#define USEQ_SONG_PARTS 10
struct UseqSongPart {
  uint8_t startRow = USEQ_NONE;    // USEQ_NONE = part not used
  uint8_t endRow = USEQ_NONE;
  uint8_t contRow = USEQ_NONE;     // after the end: go on at this row (USEQ_NONE = loop the part)
  uint8_t color = 0;
  char    name[9] = { 0 };
};

enum UseqPartSwitch : uint8_t {
  USEQ_PARTSW_PART_END = 0,        // the requested part starts when the current part ends
  USEQ_PARTSW_NEXT_ROW = 1         // ... at the next song row
};

struct UseqSong {
  uint8_t cell[USEQ_SONG_ROWS][USEQ_NUM_TRACKS];   // chain id or USEQ_NONE
  uint8_t loopStart = USEQ_NONE;
  uint8_t loopEnd = USEQ_NONE;
  UseqSongPart parts[USEQ_SONG_PARTS];
  uint8_t arranger = 0;            // 1 = parts control the playback
  uint8_t partSwitch = USEQ_PARTSW_PART_END;
  // Chord Arranger: keyboard zones of the played input
  uint8_t chordZoneLo = 0;         // notes lo..hi set the chord (off when hi <= lo)
  uint8_t chordZoneHi = 0;
  uint8_t songZoneLo = 48;         // 10 notes from here request song parts 1-10
  uint8_t songZoneOn = 0;
  uint8_t chordAutostart = 0;      // the first chord starts the song
  uint8_t liveDefaultLen = 64;     // length of new live patterns (steps)
  uint8_t  tapeMute = 0;           // TAPE1-4 muted (bit per layer of the song track)
  uint8_t  tapeRec = 0xFF;         // TAPE layer that REC records into (notes, layer mutes), 0xFF none
  // Song grid (the Live Sequencer's grid song mode): rows of gridBars bars;
  // per row and LIVE track the layers that play. On (gridMode) it arranges
  // the LIVE part instead of the song track (TAPE1-4 and its mute automation).
  uint8_t  gridMode = 0;
  uint8_t  gridBars = 0;           // 0 = AUTO (a row = the longest LIVE loop, as the Live Sequencer), 1, 2, 4, 8
  uint8_t  gridStart = 0, gridEnd = 0, gridLoop = 1;
  uint8_t  grid[USEQ_GRID_ROWS][USEQ_LIVE_TRACKS];   // layer bits
  uint16_t freeLen = 0;            // steps of a pass without song grid (imported Live
  // Sequencer song), 0 = from tapes / automation
};

// Song automation: at a song position (ticks from row 1) a layer of a track
// is muted or unmuted. Imported from the Live Sequencer's song mutes and
// recorded by layer mutes in the LIVE tab while REC is armed.
#define USEQ_SONG_AUTO_MAX 2048
struct UseqSongAuto {
  uint32_t tick;
  uint8_t  track;
  uint8_t  layer;
  uint8_t  mute;       // 1 = mute, 0 = unmute
  uint8_t  songLayer;  // 0 = of the song, 1-4 = recorded in TAPE1-4 (the song track's layers)
};

// the chord played into the chord zone (as in arranger.cpp: pitch classes 0-11)
struct UseqChordInfo {
  uint8_t active = 0;
  uint8_t root = 0, third = 0, fifth = 0, seventh = 0;
  uint8_t hasSeventh = 0;
};

// how a track follows the Chord Arranger (same values as the old arr_type)
enum UseqHarmonize : uint8_t {
  USEQ_HARM_OFF = 0,
  USEQ_HARM_TRANSFORM,             // chord tones in turn, in the note's octave (C2-G6)
  USEQ_HARM_MELODY,                // chord tones in turn, close to the note (C2-G6)
  USEQ_HARM_BASS,                  // root and fifth in turn, C2-C4, root after a chord change
  USEQ_HARM_ROOT,                  // the chord root nearest to the note (C2-G5)
  USEQ_HARM_COUNT
};

// Mute matrix: when a requested mute / unmute takes effect
enum UseqMuteWhen : uint8_t {
  USEQ_MUTE_NOW = 0, USEQ_MUTE_NEXT_PATTERN = 1, USEQ_MUTE_NEXT_ROW = 2
};

// ---------------------------------------------------------------------------
//  Tracks
// ---------------------------------------------------------------------------
enum UseqDevice : uint8_t {
  USEQ_DEV_INTERNAL = 0, USEQ_DEV_MIDI_USB = 1, USEQ_DEV_MIDI_DIN = 2,
  USEQ_DEV_MIDI_INT = 3, USEQ_DEV_CV = 4
};

enum UseqInstrument : uint8_t {
  USEQ_INS_DRUM = 0, USEQ_INS_DX1, USEQ_INS_DX2, USEQ_INS_DX3, USEQ_INS_DX4,
  USEQ_INS_EPIANO, USEQ_INS_MSYNTH1, USEQ_INS_MSYNTH2, USEQ_INS_BRAIDS,
  USEQ_INS_MSP1, USEQ_INS_MSP2, USEQ_INS_SLICES, USEQ_INS_GRANULAR,
  USEQ_INS_TRIO, USEQ_INS_ANALOG,
  USEQ_INS_SYNTHDRUMS,   // appended: saved songs keep their instrument numbers
  USEQ_INS_COUNT,        // (the codes 0..15; 16..64 are MIDI ports and CV)
  // added later: after the CV output, because 16..64 are destinations that
  // saved patterns use (FX INS values, FX targets) and must not move
  USEQ_INS_TRIO2 = 65,
  USEQ_INS_ANALOG2 = 66,
  // upstream MicroDexed-touch's: its VintageSynthCollection's engines, + VSC_ID_*
  // (vsc_ids.h: 67 .. 81), fixed whichever of them a build has (saved songs
  // keep them). Here the engines are synth plugins: such a code plays the
  // plugin slot holding the engine's plugin (engine_by_useq(), engines.h),
  // nothing without one
  USEQ_INS_VSC = 67,
  USEQ_INS_VSC_LAST = USEQ_INS_VSC + 14,
  // this tree's own instruments, at the top of the byte, out of upstream's
  // range (useq.txt's INSTIDS line, unified_seq_io.cpp; before 2026-12-31:
  // LXR 67, the plugin slots 68..75)
  USEQ_INS_LXRDRUMS = 200, // LXR Drums (LXR_DRUMS): a voice played chromatically
                           // (their drums are drum table entries: USEQ_INS_DRUM)
  USEQ_INS_PLUGIN = 201,   // synth plugin slots (SYNTH_PLUGINS): + slot 0..NUM_PLUGIN_SLOTS-1 (201..208)
  USEQ_INS_PLUGIN_LAST = 208
};
// an upstream VintageSynthCollection engine's code, and back (-1: none)
inline bool useq_ins_is_vsc(uint8_t c) { return c >= USEQ_INS_VSC && c <= USEQ_INS_VSC_LAST; }
inline int8_t useq_ins_vsc(uint8_t c) { return useq_ins_is_vsc(c) ? (int8_t)(c - USEQ_INS_VSC) : -1; }
// a synth plugin slot's code: its slot, else -1
inline int8_t useq_ins_plugin_slot(uint8_t c) {
  return (c >= USEQ_INS_PLUGIN && c < USEQ_INS_PLUGIN + NUM_PLUGIN_SLOTS) ? (int8_t)(c - USEQ_INS_PLUGIN) : -1;
}

// every internal instrument, in the order the lists show them (and cycle
// through): synths, drums, samples
static constexpr uint8_t useq_ins_list[] = {
  USEQ_INS_DX1, USEQ_INS_DX2, USEQ_INS_DX3, USEQ_INS_DX4, USEQ_INS_EPIANO,
  USEQ_INS_MSYNTH1, USEQ_INS_MSYNTH2, USEQ_INS_BRAIDS,
  USEQ_INS_TRIO, USEQ_INS_TRIO2, USEQ_INS_ANALOG, USEQ_INS_ANALOG2, USEQ_INS_GRANULAR,
  USEQ_INS_DRUM, USEQ_INS_SYNTHDRUMS,
#ifdef LXR_DRUMS
  USEQ_INS_LXRDRUMS,
#endif
#ifdef SYNTH_PLUGINS
  USEQ_INS_PLUGIN,
#if NUM_PLUGIN_SLOTS > 1
  USEQ_INS_PLUGIN + 1,
#endif
#if NUM_PLUGIN_SLOTS > 2
  USEQ_INS_PLUGIN + 2,
#endif
#if NUM_PLUGIN_SLOTS > 3
  USEQ_INS_PLUGIN + 3,
#endif
#if NUM_PLUGIN_SLOTS > 4
  USEQ_INS_PLUGIN + 4,
#endif
#if NUM_PLUGIN_SLOTS > 5
  USEQ_INS_PLUGIN + 5,
#endif
#if NUM_PLUGIN_SLOTS > 6
  USEQ_INS_PLUGIN + 6,
#endif
#if NUM_PLUGIN_SLOTS > 7
  USEQ_INS_PLUGIN + 7,
#endif
#endif
  USEQ_INS_SLICES, USEQ_INS_MSP1, USEQ_INS_MSP2
};
static constexpr uint8_t USEQ_INS_NUM = sizeof(useq_ins_list);
// an internal instrument code
inline bool useq_ins_valid(uint8_t c) {
  return c < USEQ_INS_COUNT || c == USEQ_INS_TRIO2 || c == USEQ_INS_ANALOG2
#ifdef LXR_DRUMS
         || c == USEQ_INS_LXRDRUMS
#endif
         || useq_ins_plugin_slot(c) >= 0
         || useq_ins_is_vsc(c)   // (kept: the slot holding the engine's plugin, else silent)
    ;
}
// position in useq_ins_list, -1 if none
inline int8_t useq_ins_pos(uint8_t c) {
  for (uint8_t i = 0; i < USEQ_INS_NUM; i++) if (useq_ins_list[i] == c) return (int8_t)i;
  return -1;
}

enum UseqQuantize : uint8_t {
  USEQ_Q_OFF = 0, USEQ_Q_64, USEQ_Q_32, USEQ_Q_16T, USEQ_Q_16,
  USEQ_Q_8T, USEQ_Q_8, USEQ_Q_4,
  USEQ_Q_128,                     // arp rate only (appended: saved indices stay valid)
  USEQ_Q_COUNT
};
extern const uint8_t useq_quantize_ticks[USEQ_Q_COUNT];   // 0,6,12,16,24,32,48,96,3

enum UseqArpMode : uint8_t {
  USEQ_ARP_UP = 0, USEQ_ARP_DOWN, USEQ_ARP_UPDOWN, USEQ_ARP_UPDOWN_P,
  USEQ_ARP_DOWNUP, USEQ_ARP_DOWNUP_P, USEQ_ARP_RANDOM, USEQ_ARP_CHORD,
  USEQ_ARP_COUNT
};

struct UseqArpConfig {
  uint8_t enabled = 0;
  uint8_t mode = USEQ_ARP_UP;
  uint8_t rate = USEQ_Q_16;   // UseqQuantize index
  uint8_t octaves = 1;           // 1..4
  uint8_t gate = 50;          // % of rate, >100 possible
  uint8_t steps = 0;           // notes per arp cycle, 0 = all
  uint8_t maxNotes = 0;           // notes per chord trigger, 0 = unlimited
  uint8_t euclid = 0;           // 0 = linear, else pulses in 16 slots
  uint8_t euclidOffs = 0;           // 0..15
  uint8_t velocity = 0;           // 0 = from input, else fixed
  int8_t  octShift = 0;           // -2..+2 octaves
  uint8_t latch = 0;
  uint8_t noteRepeat = 0;
  uint8_t freerun = 0;
  int8_t  swing = 0;
  uint8_t fade = 1;           // volume fades out over MAX NOTES (old sequencer's arp)
};

// PATTERN (SONG): plays song -> chain -> pattern (LSDJ style, one layer).
// TAPE:    ignores the song grid, plays one continuous timeline that follows
//          the song position; stored as 8-bar segments (normal patterns).
// LIVE:    ignores the song grid, loops one static pattern with 4 layers
//          (Live Sequencer style), with its own length (polyrhythm).
enum UseqTrackMode : uint8_t {
  USEQ_TRACK_PATTERN = 0, USEQ_TRACK_TAPE = 1, USEQ_TRACK_LIVE = 2
};

enum UseqTrackFlags : uint8_t {
  USEQ_TRK_MUTE = 0x01, USEQ_TRK_SOLO = 0x02, USEQ_TRK_REC_ARM = 0x04
};

struct UseqTrack {
  uint8_t  mode = USEQ_TRACK_PATTERN;  // UseqTrackMode
  uint8_t  device = USEQ_DEV_INTERNAL;
  uint8_t  instrument = USEQ_INS_DRUM;   // internal instrument id
  uint8_t  channel = 1;               // MIDI channel for external devices
  uint8_t  quantize = USEQ_Q_16;       // record quantize
  uint8_t  velocity = 0;               // 0 = as played, 1..127 fixed
  int8_t   swing = 0;               // -50..+50 %
  int8_t   transpose = 0;
  uint8_t  layerMute = 0;               // bit per layer
  uint8_t  flags = 0;               // UseqTrackFlags
  uint8_t  harmonize = 0;               // chord arranger type, 0 = off
  uint8_t  livePattern = USEQ_NONE;      // LIVE mode: the track's static pattern
  uint8_t  chordVoices = 0;              // notes per chord: 0 = as entered in the chord, 1..8 = all chords of the track
  //uint8_t  newLen     = 16;              // SONG track: length of patterns created by recording
  char     name[9] = { 0 };
  UseqArpConfig arp;
};

// Results of store operations. Values >= 0 are indexes.
enum UseqResult : int32_t {
  USEQ_ERR_RANGE = -1,   // bad pattern / step / slot / field value
  USEQ_ERR_FULL = -2,   // per pattern, per step or total budget reached
  USEQ_ERR_NOMEM = -3    // allocation failed
};

enum UseqDupPolicy : uint8_t {
  USEQ_DUP_REPLACE = 0,   // overwrite the existing note (tracker entry)
  USEQ_DUP_KEEP_LOUDER = 1,   // keep the higher velocity (live recording)
  USEQ_DUP_KEEP = 2    // leave the existing note untouched
};
