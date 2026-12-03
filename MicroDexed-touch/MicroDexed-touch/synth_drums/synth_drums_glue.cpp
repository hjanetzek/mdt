// SPDX-License-Identifier: GPL-3.0-only
// See synth_drums_glue.h.
#include "mixer_strips.h"  // strip_cord(): the pool of mixer strips
#include "synth_drums_glue.h"
#include "sd_flash.h"

#include "config.h"
#include <Audio.h>
#include <MIDI.h>
#include "template_mixer.hpp"
#include "synth_drums.h"

extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_l, master_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l, reverb_mixer_r;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

static_assert(SYNTH_DRUMS_DELAY_SLOT < DELAY_MIX_CH_MAX, "the drums' delay input slot must exist");

uint8_t synth_drums_midi_channel = MIDI_CHANNEL_OFF;
char synth_drums_kit_name[SYNTH_DRUMS_NAME_LEN + 1] = "";
uint8_t synth_drums_kit_source = SYNTH_DRUMS_FROM_PERFORMANCE;

// ---- the stash (about 300 bytes, in PSRAM) ----
// PSRAM is not cleared at boot, so the stash has no initialiser and its "valid" flag is kept apart, in RAM1, where it
// starts as false. Without a PSRAM chip there is no stash (the page's PERF button then has nothing to go back to).
namespace {
struct Stash {
  uint8_t note[AudioSynthDrums::kKeys], model[AudioSynthDrums::kKeys];
  uint8_t knob[AudioSynthDrums::kKeys][AudioSynthDrums::kKnobs];
  uint8_t param[AudioSynthDrums::kKeys][AudioSynthDrums::kKeyParams];
  char name[SYNTH_DRUMS_NAME_LEN + 1];
  uint8_t source;
};
Stash stash SD_EXT;
bool stash_valid = false;
}

AudioSynthDrums& synth_drums();

// ---- mixer: level and meters ----
AudioAnalyzePeak synth_drums_peak_l, synth_drums_peak_r;   // the mixer page's meters (before the level, like the drums' own)
static uint8_t drums_level = 100;
SD_CODE static void apply_level() {
  // level 100 = VOL_MAX_FLOAT (what the glue always used), a squared curve below it like the other strips
  const float x = (float)drums_level * 0.01f;
  const float g = VOL_MAX_FLOAT * x * x;
  master_mixer_l.gain(MASTER_MIX_CH_SYNTH_DRUMS, g);
  master_mixer_r.gain(MASTER_MIX_CH_SYNTH_DRUMS, g);
}
SD_CODE uint8_t synth_drums_level_get() { return drums_level; }
SD_CODE void synth_drums_set_level(uint8_t level) {
  drums_level = level > 100 ? 100 : level;
  apply_level();
}

SD_CODE void synth_drums_stash_kit() {
  if (!sd_psram_ok()) return;
  AudioSynthDrums& d = synth_drums();
  for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++) {
    stash.note[k] = d.note(k);
    stash.model[k] = d.model(k);
    for (uint8_t i = 0; i < AudioSynthDrums::kKnobs; i++) stash.knob[k][i] = d.knob(k, i);
    for (uint8_t i = 0; i < AudioSynthDrums::kKeyParams; i++)
      stash.param[k][i] = d.keyParam(k, (AudioSynthDrums::KeyParam)i);
  }
  strlcpy(stash.name, synth_drums_kit_name, sizeof stash.name);
  stash.source = synth_drums_kit_source;
  stash_valid = true;
}

SD_CODE bool synth_drums_has_stash() { return stash_valid; }
SD_CODE const char* synth_drums_stash_name() { return stash_valid ? stash.name : ""; }
SD_CODE void synth_drums_drop_stash() { stash_valid = false; }

SD_CODE void synth_drums_restore_kit() {
  if (!stash_valid) return;
  AudioSynthDrums& d = synth_drums();
  for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++) {
    d.setNote(k, stash.note[k]);
    d.setModel(k, stash.model[k]);                 // loads the model's default knobs, the saved ones follow
    for (uint8_t i = 0; i < AudioSynthDrums::kKnobs; i++) d.setKnob(k, i, stash.knob[k][i]);
    for (uint8_t i = 0; i < AudioSynthDrums::kKeyParams; i++)
      d.setKeyParam(k, (AudioSynthDrums::KeyParam)i, stash.param[k][i]);
  }
  strlcpy(synth_drums_kit_name, stash.name, sizeof synth_drums_kit_name);
  synth_drums_kit_source = stash.source;
  stash_valid = false;
}

SD_CODE AudioSynthDrums& synth_drums() {
  // A static object of a few dozen bytes; its 3 KB of state are in PSRAM (synth_drums.cpp). (Tried on the heap, which is
  // in the nearly full RAM2: the board then boot-looped. Keep it off the heap and off DMAMEM.)
  static AudioSynthDrums drums;
  return drums;
}

SD_CODE void synth_drums_setup() {
  AudioSynthDrums& d = synth_drums();
  // Connections are created once and kept for the life of the program, as the other instruments' are.
  // MicroDexed-touch's "_l" mixers feed I2S channel 1, the right output, and its drums put a high pan value into
  // "_l" (see the DRUMS page). The engine's left output (low pan values) therefore goes into the "_r" mixer, so the
  // PAN setting runs the same way as everywhere else: low = left, high = right.
  strip_cord(d, 0, master_mixer_r, MASTER_MIX_CH_SYNTH_DRUMS);
  strip_cord(d, 1, master_mixer_l, MASTER_MIX_CH_SYNTH_DRUMS);
  apply_level();
  new AudioConnection(d, 0, synth_drums_peak_l, 0);   // meters for the mixer page
  new AudioConnection(d, 1, synth_drums_peak_r, 0);

  // reverb send: mono, into both sides of the reverb input
  strip_cord(d, 2, reverb_mixer_l, REVERB_MIX_CH_SYNTH_DRUMS);
  strip_cord(d, 2, reverb_mixer_r, REVERB_MIX_CH_SYNTH_DRUMS);

  // delay sends: into delay 1 and delay 2
  strip_cord(d, 3, *global_delay_in_mixer[0], SYNTH_DRUMS_DELAY_SLOT);
  strip_cord(d, 4, *global_delay_in_mixer[1], SYNTH_DRUMS_DELAY_SLOT);
}

#ifdef SYNTH_DRUMS_DEBUG
// Development aid: at most every 5 s (checked when a note arrives, so nothing runs from loop()) print how many CPU
// cycles the drums' update() needed per audio block. The audio ISR budget is one block of time.
SD_CODE static void debug_report() {
  static uint32_t last = 0;
  if (millis() - last < 5000) return;
  last = millis();
  AudioSynthDrums& d = synth_drums();
  // (printf has no floating point on this core: whole numbers, percent in tenths)
  const uint32_t budget = (uint32_t)((uint64_t)F_CPU_ACTUAL * AUDIO_BLOCK_SAMPLES / SAMPLE_RATE);
  const uint32_t tenths = (uint32_t)((uint64_t)d.maxCycles() * 1000u / budget);
  LOG.printf("synth drums: update() cycles last %lu, max %lu = %lu.%lu%% of a block's time (%lu block cycles)\n",
             (unsigned long)d.lastCycles(), (unsigned long)d.maxCycles(), (unsigned long)(tenths / 10),
             (unsigned long)(tenths % 10), (unsigned long)budget);
  d.resetStats();
  // per model, while one voice sounded: blocks, average and worst cycles, and the average as a share of a block
  for (uint8_t mo = 0; mo < AudioSynthDrums::kModels; mo++) {
    uint32_t n, avg, mx;
    if (!synth_drums_debug_model_stats(mo, &n, &avg, &mx)) continue;
    const uint32_t t = (uint32_t)((uint64_t)avg * 1000u / budget);
    LOG.printf("synth drums model %s: %lu blocks, avg %lu cycles = %lu.%lu%%, max %lu\n", AudioSynthDrums::modelName(mo),
               (unsigned long)n, (unsigned long)avg, (unsigned long)(t / 10), (unsigned long)(t % 10), (unsigned long)mx);
  }
}
#endif

SD_CODE static inline bool listening(uint8_t channel) {
  return synth_drums_midi_channel != MIDI_CHANNEL_OFF &&
         (synth_drums_midi_channel == MIDI_CHANNEL_OMNI || synth_drums_midi_channel == channel);
}

// ---- notes that no key plays ----
namespace {
volatile uint8_t missed[SYNTH_DRUMS_MISSED_MAX];
volatile uint8_t missed_n = 0;
volatile uint8_t missed_ver = 0;
}
SD_CODE uint8_t synth_drums_missed_count() { return missed_n; }
SD_CODE uint8_t synth_drums_missed_note(uint8_t i) { return i < missed_n ? missed[i] : 0; }
SD_CODE uint8_t synth_drums_missed_version() { return missed_ver; }
SD_CODE void synth_drums_missed_clear() { missed_n = 0; missed_ver = missed_ver + 1; }
SD_CODE void synth_drums_missed_remove(uint8_t note) {
  for (uint8_t i = 0; i < missed_n; i++) {
    if (missed[i] != note) continue;
    for (uint8_t j = i; j + 1 < missed_n; j++) missed[j] = missed[j + 1];
    missed_n = missed_n - 1;
    missed_ver = missed_ver + 1;
    return;
  }
}
SD_CODE static void remember_missed(uint8_t note) {
  for (uint8_t i = 0; i < missed_n; i++)
    if (missed[i] == note) return;                 // already listed
  if (missed_n >= SYNTH_DRUMS_MISSED_MAX) return;  // full: keep the oldest
  missed[missed_n] = note;
  missed_n = missed_n + 1;
  missed_ver = missed_ver + 1;
}

SD_CODE void synth_drums_note_on(uint8_t channel, uint8_t note, uint8_t velocity, bool anyChannel) {
  if (!anyChannel && !listening(channel)) return;
  AudioSynthDrums& d = synth_drums();
  bool played = false;
  for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++)   // every key set to this note (usually one)
    if (d.note(k) == note) { d.noteOn(k, velocity); played = true; }
  if (!played && velocity > 0) remember_missed(note);
#ifdef SYNTH_DRUMS_DEBUG
  debug_report();
#endif
}

SD_CODE void synth_drums_note_off(uint8_t channel, uint8_t note, bool anyChannel) {
  if (!anyChannel && !listening(channel)) return;
  AudioSynthDrums& d = synth_drums();
  for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++)
    if (d.note(k) == note) d.noteOff(k);
}
