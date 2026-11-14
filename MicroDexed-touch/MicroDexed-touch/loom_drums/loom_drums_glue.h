// SPDX-License-Identifier: GPL-3.0-only
// Connects AudioSynthLoomDrums to the rest of MicroDexed-touch: the audio mixers, the MIDI channel setting and the
// note routing. Everything here is compiled only when the build defines LOOM_DRUMS (off by default).
#pragma once
#include <stdint.h>

#ifdef LOOM_DRUMS
class AudioSynthLoomDrums;

// The MIDI channel the drums listen on: MIDI_CHANNEL_OFF (default), MIDI_CHANNEL_OMNI or 1..16. Set on the
// "MIDI channels" page, saved with the other channel settings.
extern uint8_t loom_drums_midi_channel;

// Call once from setup(), after the other instruments' mixers exist: creates the drums and connects
// output 0/1 to the master mix, output 2 (reverb send) to the reverb, output 3 to delay 1 and output 4 to delay 2.
void loom_drums_setup();

// Notes from handleNoteOn / handleNoteOff. Only notes on loom_drums_midi_channel play; the note picks the key
// through loom_drums_key_for_note().
void loom_drums_note_on(uint8_t channel, uint8_t note, uint8_t velocity);
void loom_drums_note_off(uint8_t channel, uint8_t note);

// The note -> key table (a key is 0..10). Returns -1 for a note that plays nothing. The default map is the 11 black
// keys from C#2; this is the one place to change it (for example to a General MIDI layout).
int loom_drums_key_for_note(uint8_t note);

AudioSynthLoomDrums& loom_drums();
#endif
