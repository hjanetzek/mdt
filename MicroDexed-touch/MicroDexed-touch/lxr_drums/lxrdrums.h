/*
   MicroDexed-touch: LXR Drums (LXR_DRUMS), the LXR V2 / OpenElixir-02 drum
   voices (third-party/Synth_LXR) next to the Synth Drums. Connects the
   engine to the rest of MicroDexed-touch, as synth_drums/synth_drums_glue.h
   does for the Synth Drums: audio connections, mixer levels and sends, MIDI
   channels and notes, the page's state for controllers, the test aid.

   - the 7 tracks are entries of the drum table (LXR_DRUMS_FIRST ..,
     "LXR 1" .. "LXR 6 B"): drum tracks and the drum MIDI channel play them
     like samples (lxrdrums_table_note_on())
   - General MIDI drum notes on lxrdrums_midi_channel play the tracks, its
     CCs / NRPNs set the sound parameters as on the LXR
   - the sequencer instrument USEQ_INS_LXRDRUMS (and lxrdrums_note_midi_channel)
     plays one voice chromatically (lxrdrums_note_track)
   Kits and the performance's file: dexed_sd.cpp (lxrdrums.json, /LXRKITS).
   The page: lxrdrums_page.h (included by UI.cpp).
*/
#ifndef LXRDRUMS_H_
#define LXRDRUMS_H_

#include <Arduino.h>
#include "config.h"

// a drum table entry played by the LXR engine (no sample data)
inline bool isLxrDrum(uint8_t index)
{
  return NUM_LXR_DRUMS > 0 && index >= LXR_DRUMS_FIRST && index < LXR_DRUMS_FIRST + NUM_LXR_DRUMS;
}

#ifdef LXR_DRUMS

// the MIDI channels (MIDI_CHANNEL_OFF, MIDI_CHANNEL_OMNI or 1..16), on the
// "MIDI channels" page, saved with the performance's other channels
extern uint8_t lxrdrums_midi_channel;       // General MIDI drum notes, the LXR's CC / NRPN
extern uint8_t lxrdrums_note_midi_channel;  // the note voice, played chromatically

// once from setup(), after the mixers and delays exist: the audio connections
void lxrdrums_setup(void);

// notes from handleNoteOn(): a drum table entry (index), with the entry's
// volume; a General MIDI drum note; a note of the note voice
void lxrdrums_table_note_on(uint8_t index, uint8_t velocity);
void lxrdrums_gm_note_on(uint8_t note, uint8_t velocity);
void lxrdrums_note_on(uint8_t note, uint8_t velocity);
// a control change on lxrdrums_midi_channel (CC n: parameter n-1, NRPN n: parameter 128+n)
void lxrdrums_midi_cc(uint8_t cc, uint8_t value);
// the tempo the LFOs synchronize to (only passed on when it changed)
void lxrdrums_set_tempo(float bpm);

// the track (voice) the note voice plays; saved with the kit in the performance
extern uint8_t lxrdrums_note_track;

// the reverb and delay 1/2 sends of all voices (0..100), saved with the kit
// in the performance; lxrdrums_update_sends() sets the mixers
extern uint8_t lxrdrums_reverb_send;
extern uint8_t lxrdrums_delay_send[2];
void lxrdrums_update_sends(void);

// the mixer: the level (the mixer page's LXR strip, 0..100), the LO and HI
// mixes' volumes (0..100, MASTER_MIX_CH_LXR, _LXR2), which voices play in
// which (LXR_SPLIT_*) and the FX bus' mix (0 LO, 1 HI); saved with the kit
// in the performance
extern uint8_t lxrdrums_level;
extern uint8_t lxrdrums_volume[2];
extern uint8_t lxrdrums_split;
extern uint8_t lxrdrums_fx_mix;
void lxrdrums_update_volume(void);
void lxrdrums_update_split(void);
float lxrdrums_peak(void);  // the mixer page's meter: the louder mix since the last read (0..1)

// the LXR Drums page (lxrdrums_page.h), for controllers: the voice page
// shown (0..5, 6 the open hi-hat) and the sub page selected (0..7; the
// screen shows its half), and the track a voice page plays
uint8_t lxrdrums_page_voice(void);
uint8_t lxrdrums_page_sub(void);
uint8_t lxrdrums_voice_track(uint8_t voice);
void lxrdrums_page_select(uint8_t voice, uint8_t sub);  // redraws the page if open
void lxrdrums_page_refresh(void);                       // values changed elsewhere
bool lxrdrums_page_open(void);
// a controller's preset step: the next / previous kit of all banks (lxrdrums_page.h)
bool lxrdrums_kit_step(int8_t dir, char* name, size_t size);

// test aid of the ports' control command "lxr": "" (the triggers per
// track), "get PARAM", "set PARAM VALUE", "cc CC VALUE", "engine SLOT
// [ENGINE]", "name [NAME]", "save PERF", "load PERF", "saveslot N",
// "loadslot N", "slotname N", "banks", "savesnd PATH", "loadsnd PATH",
// "midi CH NOTE VEL", "notevoice [T]", "morph [SLOT]", "morphed P",
// "sends [R D1 D2]", "mix [SPLIT FX]", "volume LO HI", "level [L]",
// "channels [DRUMS NOTE]"
void lxrdrums_command(const char* args, char* reply, size_t size);

#endif
#endif
