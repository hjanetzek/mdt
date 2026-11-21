// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_input.h : notes and controllers played into the sequencer
//
//  While the sequencer page is open every incoming note / controller (any
//  channel) goes to the SELECTED track: it is played (through the track's
//  arp while running), recorded when REC is armed and the sequencer runs,
//  or entered at the cursor (step recording) when REC is armed and stopped.
//  Returns true when it took the event (the normal routing is skipped).
// ============================================================================
#pragma once
#include "sequencer/unified_seq_config.h"

bool useq_midi_input(uint8_t channel, uint8_t type, uint8_t data1, uint8_t data2);

// the on-screen keyboard and other UI sources
void useq_input_note(uint8_t note, uint8_t vel, bool on);
void useq_input_all_off();

// the chord last played into the chord zone ("A Minor"), "" when none
const char* useq_input_chord_name();

// keys held right now (all zones), and a counter that changes with every key
bool    useq_input_key_down(uint8_t note);
uint8_t useq_input_keys_version();

// the page opens / closes the input
void useq_input_set_active(bool active);
bool useq_input_active();

// The on-screen keyboard in the LIVE tab (KEYS) follows the selected track:
// it plays (and records) that track. When the user picks another instrument
// on the keyboard itself, it plays that instrument directly instead (not the
// track, not recorded) until the track changes or KEYS is left.
void useq_input_set_keyboard_override(bool on);
bool useq_input_keyboard_override();
// a note of the Chord / Song Arranger keyboard zones: taken (true) or not
bool useq_input_arranger_note(uint8_t note, uint8_t vel, bool on);

// ---- TAPE1-4 (the song track) ----------------------------------------------
// Each TAPE has a state, set on its button in LIVE / SONG (and in TRACK):
//   PLAY  plays (EMPTY when it has nothing yet)
//   REC   takes the MIDI / keyboard input with its own instrument (whatever
//         LIVE track is selected) and records it linear into its own tape
//         while REC is armed and the song plays; only one TAPE at a time.
//         Set only through the REC button: while REC is armed and LIVE /
//         SONG (TAPE) is open, the selected TAPE is in REC.
//   MUTE  silent
enum UseqTapeState : uint8_t { USEQ_TAPE_PLAY = 0, USEQ_TAPE_REC, USEQ_TAPE_MUTE, USEQ_TAPE_STATES };
uint8_t useq_tape_state(uint8_t layer);
void    useq_tape_set_state(uint8_t layer, uint8_t state);   // REC also arms the recorder
// REC off (status bar REC button, MIDI CC, ...) ends a TAPE's REC state.
// Called from useq_loop().
void    useq_tape_rec_sync();
// the TAPE taking the input now (REC state, song track mode, a LIVE track
// selected), -1 = none: the selected track takes it
int8_t  useq_tape_input_layer();

// step recording: the visible editor takes notes while REC is armed and stopped
typedef void (*UseqStepInputFn)(uint8_t note, uint8_t vel, bool on);
void useq_set_step_input(UseqStepInputFn fn);
