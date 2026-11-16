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

// step recording: the visible editor takes notes while REC is armed and stopped
typedef void (*UseqStepInputFn)(uint8_t note, uint8_t vel, bool on);
void useq_set_step_input(UseqStepInputFn fn);
