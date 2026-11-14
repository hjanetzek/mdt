// SPDX-License-Identifier: GPL-3.0-only
// See loom_drums_glue.h.
#include "loom_drums_glue.h"

#ifdef LOOM_DRUMS
#include "config.h"
#include <Audio.h>
#include <MIDI.h>
#include "template_mixer.hpp"
#include "loom_drums.h"

extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_l, master_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l, reverb_mixer_r;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

static_assert(LOOM_DELAY_SLOT < DELAY_MIX_CH_MAX, "the drums' delay input slot must exist");

uint8_t loom_drums_midi_channel = MIDI_CHANNEL_OFF;

AudioSynthLoomDrums& loom_drums() {
  static AudioSynthLoomDrums drums;
  return drums;
}

void loom_drums_setup() {
  AudioSynthLoomDrums& d = loom_drums();
  // Connections are created once and kept for the life of the program, as the other instruments' are.
  new AudioConnection(d, 0, master_mixer_l, MASTER_MIX_CH_LOOM_DRUMS);
  new AudioConnection(d, 1, master_mixer_r, MASTER_MIX_CH_LOOM_DRUMS);
  master_mixer_l.gain(MASTER_MIX_CH_LOOM_DRUMS, VOL_MAX_FLOAT);
  master_mixer_r.gain(MASTER_MIX_CH_LOOM_DRUMS, VOL_MAX_FLOAT);

  // reverb send: mono, into both sides of the reverb input
  new AudioConnection(d, 2, reverb_mixer_l, REVERB_MIX_CH_LOOM_DRUMS);
  new AudioConnection(d, 2, reverb_mixer_r, REVERB_MIX_CH_LOOM_DRUMS);

  // delay sends: into delay 1 and delay 2
  new AudioConnection(d, 3, *global_delay_in_mixer[0], LOOM_DELAY_SLOT);
  new AudioConnection(d, 4, *global_delay_in_mixer[1], LOOM_DELAY_SLOT);
}

int loom_drums_key_for_note(uint8_t note) {
  static const uint8_t kNotes[AudioSynthLoomDrums::kKeys] = { 37, 39, 42, 44, 46, 49, 51, 54, 56, 58, 61 };
  for (uint8_t k = 0; k < AudioSynthLoomDrums::kKeys; k++)
    if (kNotes[k] == note) return k;
  return -1;
}

#ifdef LOOM_DRUMS_DEBUG
// Development aid: at most every 5 s (checked when a note arrives, so nothing runs from loop()) print how many CPU
// cycles the drums' update() needed per audio block. The audio ISR budget is one block of time.
static void debug_report() {
  static uint32_t last = 0;
  if (millis() - last < 5000) return;
  last = millis();
  AudioSynthLoomDrums& d = loom_drums();
  // (printf has no floating point on this core: whole numbers, percent in tenths)
  const uint32_t budget = (uint32_t)((uint64_t)F_CPU_ACTUAL * AUDIO_BLOCK_SAMPLES / 44100u);
  const uint32_t tenths = (uint32_t)((uint64_t)d.maxCycles() * 1000u / budget);
  LOG.printf("loom drums: update() cycles last %lu, max %lu = %lu.%lu%% of a block's time (%lu block cycles)\n",
             (unsigned long)d.lastCycles(), (unsigned long)d.maxCycles(), (unsigned long)(tenths / 10),
             (unsigned long)(tenths % 10), (unsigned long)budget);
  d.resetStats();
}
#endif

static inline bool listening(uint8_t channel) {
  return loom_drums_midi_channel != MIDI_CHANNEL_OFF &&
         (loom_drums_midi_channel == MIDI_CHANNEL_OMNI || loom_drums_midi_channel == channel);
}

void loom_drums_note_on(uint8_t channel, uint8_t note, uint8_t velocity) {
  if (!listening(channel)) return;
  const int key = loom_drums_key_for_note(note);
  if (key >= 0) loom_drums().noteOn((uint8_t)key, velocity);
#ifdef LOOM_DRUMS_DEBUG
  debug_report();
#endif
}

void loom_drums_note_off(uint8_t channel, uint8_t note) {
  if (!listening(channel)) return;
  const int key = loom_drums_key_for_note(note);
  if (key >= 0) loom_drums().noteOff((uint8_t)key);
}
#endif
