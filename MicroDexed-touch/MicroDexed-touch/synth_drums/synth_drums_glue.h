// SPDX-License-Identifier: GPL-3.0-only
// Connects AudioSynthDrums to the rest of MicroDexed-touch: the audio mixers, the MIDI channel setting and the
// note routing. Everything here is compiled only when the build defines SYNTH_DRUMS (off by default).
#pragma once
#include <stdint.h>

class AudioSynthDrums;

// The MIDI channel the drums listen on: MIDI_CHANNEL_OFF (default), MIDI_CHANNEL_OMNI or 1..16. Set on the
// "MIDI channels" page, saved with the other channel settings.
extern uint8_t synth_drums_midi_channel;

// Call once from setup(), after the other instruments' mixers exist: creates the drums and connects
// output 0/1 to the master mix, output 2 (reverb send) to the reverb, output 3 to delay 1 and output 4 to delay 2.
void synth_drums_setup();

// Notes from handleNoteOn / handleNoteOff. Only notes on synth_drums_midi_channel play; the note picks the key
// through each key's own note (AudioSynthDrums::note()).
// anyChannel: the note comes from a track aimed at the Synth Drums (a virtual device), so the MIDI channel is ignored.
void synth_drums_note_on(uint8_t channel, uint8_t note, uint8_t velocity, bool anyChannel = false);
void synth_drums_note_off(uint8_t channel, uint8_t note, bool anyChannel = false);

// The kit's name and where it came from (saved with the performance's kit): kit_source is 255 for the
// performance's own kit, or the global preset slot (0..99) it was loaded from or saved to.
static constexpr uint8_t SYNTH_DRUMS_NAME_LEN = 10;
static constexpr uint8_t SYNTH_DRUMS_FROM_PERFORMANCE = 255;
extern char synth_drums_kit_name[SYNTH_DRUMS_NAME_LEN + 1];
extern uint8_t synth_drums_kit_source;

// The performance's own kit, put aside while a global preset is loaded over it, so the page can go back to it.
// Cleared whenever a performance is loaded.
void synth_drums_stash_kit();     // remember the current kit (only call while it is the performance's own)
bool synth_drums_has_stash();
const char* synth_drums_stash_name();   // the stashed kit's name
void synth_drums_restore_kit();   // put the stashed kit back and drop the stash
void synth_drums_drop_stash();

// Global presets on the SD card (SYNTH_DRUMS_PRESET_PATH/pbNN.json), implemented in dexed_sd.cpp.
bool save_sd_synth_drums_preset(uint8_t slot);               // the current kit and its name into the slot
bool load_sd_synth_drums_preset(uint8_t slot);               // replaces the whole current kit
bool get_sd_synth_drums_preset_name(uint8_t slot, char* name); // false when the slot is empty

// Notes that arrived on the drums' MIDI channel but are not set on any key: the distinct ones, oldest first (up to
// SYNTH_DRUMS_MISSED_MAX). The page lists them and lets you assign one to a key.
static constexpr uint8_t SYNTH_DRUMS_MISSED_MAX = 16;
uint8_t synth_drums_missed_count();
uint8_t synth_drums_missed_note(uint8_t index);
void synth_drums_missed_remove(uint8_t note);
void synth_drums_missed_clear();
uint8_t synth_drums_missed_version();   // changes whenever the list does

AudioSynthDrums& synth_drums();

// The drums' level on the master mixers (the MIXER page's SYNTH DRM strip): 0..100, default 100 = full, as before the
// strip existed. Not saved with the kit. synth_drums_setup() applies it.
uint8_t synth_drums_level_get();
void synth_drums_set_level(uint8_t level);
