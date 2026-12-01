/*
   MicroDexed-touch: LXR Drums (LXR_DRUMS), see lxrdrums.h.

   Teensy RAM1: everything here is FLASHMEM (the engine renders in its
   audio object's update(), third-party/Synth_LXR); the note functions are
   called from the MIDI handlers and the sequencer, not from the audio
   interrupt.
*/
#include "mixer_strips.h"  // strip_cord(): the pool of mixer strips
#include "config.h"
#ifdef LXR_DRUMS
#include <stdlib.h>
#include <string.h>
#include <Audio.h>
#include <MIDI.h>
#include <synth_lxr.h>
static_assert(LXR_SAMPLE_RATE == SAMPLE_RATE, "the LXR voices' LXR_SAMPLE_RATE (Synth_LXR lxr_engine.h) differs from SAMPLE_RATE (sample_rate.h)");
#include "template_mixer.hpp"
#include "drums.h"
#include "dexed_sd.h"
#include "lxrdrums.h"

AudioSynthLXR lxr_drums;  // the LXR drum voices (one engine per program)

// meters of the LO (left, right) and HI mixes (the mixer page, the test aid)
static AudioAnalyzePeak lxrdrums_peaks[4];

extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_r;
extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_l;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];
extern AudioAnalyzePeak reverb_return_peak_l;
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
extern float volume_transform(float amp);
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);

uint8_t lxrdrums_midi_channel = DEFAULT_LXR_DRUMS_MIDI_CHANNEL;
uint8_t lxrdrums_note_midi_channel = DEFAULT_LXR_NOTE_MIDI_CHANNEL;
uint8_t lxrdrums_note_track = LXR_TRACK_DRUM1;
uint8_t lxrdrums_reverb_send = 0;
uint8_t lxrdrums_delay_send[2] = { 0, 0 };
uint8_t lxrdrums_level = 100;
uint8_t lxrdrums_volume[2] = { 100, 100 };
uint8_t lxrdrums_split = LXR_SPLIT_ENGINE;
uint8_t lxrdrums_fx_mix = 0;

// ---- audio connections, levels, sends ----

// as the Synth Drums (synth_drums_glue.cpp): MicroDexed-touch's "_l" mixers
// feed the right output, so the engine's left outputs go into the "_r" ones
FLASHMEM void lxrdrums_setup(void)
{
  for (uint8_t m = 0; m < 2; m++) {  // the LO (outputs 2, 3) and HI (4, 5) mixes
    strip_cord(lxr_drums, 2 + 2 * m, master_mixer_r, MASTER_MIX_CH_LXR + m);
    strip_cord(lxr_drums, 3 + 2 * m, master_mixer_l, MASTER_MIX_CH_LXR + m);
    new AudioConnection(lxr_drums, 2 + 2 * m, lxrdrums_peaks[2 * m], 0);
    new AudioConnection(lxr_drums, 3 + 2 * m, lxrdrums_peaks[2 * m + 1], 0);
  }
  // the sends take both mixes (outputs 0, 1)
  strip_cord(lxr_drums, 0, reverb_mixer_r, REVERB_MIX_CH_LXR);
  strip_cord(lxr_drums, 1, reverb_mixer_l, REVERB_MIX_CH_LXR);
#if DELAY_MIX_CH_MAX > LXR_DELAY_SLOT + 1
  for (uint8_t d = 0; d < 2; d++)
    if (global_delay_in_mixer[d]) {
      strip_cord(lxr_drums, 0, *global_delay_in_mixer[d], LXR_DELAY_SLOT);
      strip_cord(lxr_drums, 1, *global_delay_in_mixer[d], LXR_DELAY_SLOT + 1);
    }
#endif
  lxrdrums_update_volume();
  lxrdrums_update_sends();
  lxrdrums_update_split();
}

// the curve of the mixer page's strips, the level on top of each mix's volume
FLASHMEM void lxrdrums_update_volume(void)
{
  for (uint8_t m = 0; m < 2; m++) {
    const float volume = min(lxrdrums_volume[m], (uint8_t)100) * min(lxrdrums_level, (uint8_t)100) / 100.0f;
    const float gain = volume_transform(mapfloat(volume, 0, 100, 0.0, VOL_MAX_FLOAT));
    master_mixer_r.gain(MASTER_MIX_CH_LXR + m, gain);
    master_mixer_l.gain(MASTER_MIX_CH_LXR + m, gain);
  }
}

FLASHMEM void lxrdrums_update_split(void)
{
  lxr_drums.setSplit(lxrdrums_split, lxrdrums_fx_mix);
}

// the curves of TRIO and ANALOG; the delay's input is mono: half of each side
FLASHMEM void lxrdrums_update_sends(void)
{
  const float reverb = mapfloat(lxrdrums_reverb_send, 0, 100, 0.0, 1.0);
  reverb_mixer_r.gain(REVERB_MIX_CH_LXR, reverb);
  reverb_mixer_l.gain(REVERB_MIX_CH_LXR, reverb);
#if DELAY_MIX_CH_MAX > LXR_DELAY_SLOT + 1
  for (uint8_t d = 0; d < 2; d++) {
    if (!global_delay_in_mixer[d])
      continue;
    const float delay = mapfloat(lxrdrums_delay_send[d], 0, 100, 0.0, 0.9) / 2;
    global_delay_in_mixer[d]->gain(LXR_DELAY_SLOT, delay);
    global_delay_in_mixer[d]->gain(LXR_DELAY_SLOT + 1, delay);
  }
#endif
}

FLASHMEM float lxrdrums_peak(void)
{
  float peak = 0;
  for (uint8_t i = 0; i < 4; i++)
    if (lxrdrums_peaks[i].available())
      peak = max(peak, lxrdrums_peaks[i].read());
  return peak;
}

// ---- notes, CC, tempo ----

FLASHMEM void lxrdrums_table_note_on(uint8_t index, uint8_t velocity)
{
  if (!isLxrDrum(index) || velocity == 0)
    return;
  // the entry's volume scales the velocity; the other sample settings (pan,
  // pitch, filter, envelope, sends) do not apply: the voices have their own
  const uint8_t v = constrain(velocity * drum_config[index].vol_max / 100, 1, 127);
  lxr_drums.noteOn(index - LXR_DRUMS_FIRST, v);
}

// General MIDI drum notes to the 7 tracks
FLASHMEM void lxrdrums_gm_note_on(uint8_t note, uint8_t velocity)
{
  int8_t track = -1;
  switch (note) {
    case 35: case 36: track = LXR_TRACK_DRUM1; break;                    // bass drum
    case 41: case 43: case 45: track = LXR_TRACK_DRUM2; break;           // low toms
    case 47: case 48: case 50: track = LXR_TRACK_DRUM3; break;           // high toms
    case 37: case 38: case 39: case 40: track = LXR_TRACK_SNARE; break;  // rim, snare, clap
    case 49: case 51: case 52: case 55: case 57: case 59: track = LXR_TRACK_CYMBAL; break;
    case 42: case 44: track = LXR_TRACK_HIHAT_CLOSED; break;             // closed, pedal
    case 46: track = LXR_TRACK_HIHAT_OPEN; break;
  }
  if (track >= 0 && velocity > 0)
    lxr_drums.noteOn(track, velocity);
}

// the note voice (the voices are one-shots: note-offs do nothing)
FLASHMEM void lxrdrums_note_on(uint8_t note, uint8_t velocity)
{
  if (velocity > 0)
    lxr_drums.noteOn(lxrdrums_note_track, velocity, note);
}

FLASHMEM void lxrdrums_midi_cc(uint8_t cc, uint8_t value)
{
  lxr_drums.midiCC(cc, value);
}

FLASHMEM void lxrdrums_set_tempo(float bpm)
{
  static uint16_t tempo = 0;
  const uint16_t t = bpm < 1 ? 1 : (uint16_t)(bpm + 0.5f);
  if (t != tempo) {
    tempo = t;
    lxr_drums.setTempo(t);
  }
}

// ---- test aid ----

namespace {
// the next word of s if it is w (then s moves past it)
FLASHMEM bool is_word(const char*& s, const char* w)
{
  while (*s == ' ')
    s++;
  const size_t n = strlen(w);
  if (strncmp(s, w, n) != 0 || (s[n] != '\0' && s[n] != ' '))
    return false;
  s += n;
  return true;
}

// the next number of s (then s moves past it)
FLASHMEM bool is_number(const char*& s, long& v)
{
  while (*s == ' ')
    s++;
  char* end;
  v = strtol(s, &end, 10);
  if (end == s)
    return false;
  s = end;
  return true;
}

// the rest of s, without the leading spaces; false if empty
FLASHMEM bool is_rest(const char*& s, char* out, size_t size)
{
  while (*s == ' ')
    s++;
  size_t n = 0;
  while (s[n] && s[n] != ' ' && n + 1 < size) {
    out[n] = s[n];
    n++;
  }
  out[n] = '\0';
  return n > 0;
}
}

FLASHMEM void lxrdrums_command(const char* args, char* reply, size_t size)
{
  long a, b, c;
  char path[64];
  const char* s = args;
  while (*s == ' ')
    s++;

  if (*s == '\0')
    lxr_engine_status(reply, size);
  else if (is_word(s, "get") && is_number(s, a)) {
    char text[24];
    lxr_engine_param_text(a, lxr_drums.getParameter(a), text, sizeof text);
    snprintf(reply, size, "%u %s=%s", lxr_drums.getParameter(a), lxr_engine_param_name(a, LXR_NAME_LONG), text);
  } else if (is_word(s, "set") && is_number(s, a) && is_number(s, b)) {
    lxr_drums.setParameter(a, b);
    snprintf(reply, size, "%u", lxr_drums.getParameter(a));
  } else if (is_word(s, "cc") && is_number(s, a) && is_number(s, b)) {
    lxrdrums_midi_cc(a, b);
    snprintf(reply, size, "ok");
  } else if (is_word(s, "name")) {
    if (is_rest(s, path, 9))
      snprintf(lxrdrums_kit_name, sizeof(lxrdrums_kit_name), "%.8s", path);
    snprintf(reply, size, "%s", lxrdrums_kit_name);
  } else if (is_word(s, "save") && is_number(s, a))
    snprintf(reply, size, "%s", save_sd_lxrdrums_json(a) ? "ok" : "error");
  else if (is_word(s, "load") && is_number(s, a))
    snprintf(reply, size, "%s", load_sd_lxrdrums_json(a) ? "ok" : "init kit");
  else if (is_word(s, "engine") && is_number(s, a)) {  // slot [engine]
    if (is_number(s, b))
      lxr_drums.setEngine(a, b);
    snprintf(reply, size, "engine=%s", lxr_engine_engine_name(lxr_drums.getEngine(a)));
  } else if (is_word(s, "banks")) {  // the kit banks (kit = bank * 100 + slot)
    scan_sd_lxrdrums_banks();
    size_t n = 0;
    reply[0] = '\0';
    for (uint8_t bank = 0; bank < get_sd_lxrdrums_bank_count() && n < size; bank++)
      n += snprintf(reply + n, size - n, "%s%s", bank ? " " : "", get_sd_lxrdrums_bank_name(bank));
  } else if (is_word(s, "saveslot") && is_number(s, a))
    snprintf(reply, size, "%s", save_sd_lxrdrums_slot(a) ? "ok" : "error");
  else if (is_word(s, "loadslot") && is_number(s, a))
    snprintf(reply, size, "%s", load_sd_lxrdrums_slot(a) ? "ok" : "error");
  else if (is_word(s, "slotname") && is_number(s, a)) {
    char name[9];
    snprintf(reply, size, "%s", get_sd_lxrdrums_slot_name(a, name) ? name : "-");
  } else if (is_word(s, "savesnd") && is_rest(s, path, sizeof path))
    snprintf(reply, size, "%s", save_sd_lxrdrums_snd(path) ? "ok" : "error");
  else if (is_word(s, "loadsnd") && is_rest(s, path, sizeof path))
    snprintf(reply, size, "%s", load_sd_lxrdrums_snd(path) ? "ok" : "error");
  else if (is_word(s, "midi") && is_number(s, a) && is_number(s, b) && is_number(s, c)) {  // a note-on as from MIDI
    handleNoteOn(a, b, c, 0);
    snprintf(reply, size, "ok");
  } else if (is_word(s, "notevoice")) {
    if (is_number(s, a))
      lxrdrums_note_track = constrain(a, 0, LXR_ENGINE_TRACKS - 1);
    snprintf(reply, size, "notevoice=%u", lxrdrums_note_track);
  } else if (is_word(s, "morphed") && is_number(s, a))  // the value the voice has (kit morph)
    snprintf(reply, size, "morphed=%u", lxr_engine_get_morphed_parameter(a));
  else if (is_word(s, "morph")) {  // the morph kit: a kit slot, -1 none
    if (is_number(s, a))
      load_sd_lxrdrums_morph_slot(a);
    snprintf(reply, size, "morph=%d", lxrdrums_morph_slot);
  } else if (is_word(s, "sends")) {  // reverb, delay 1, delay 2 (0..100); the reverb return's peak since the last read
    if (is_number(s, a) && is_number(s, b) && is_number(s, c)) {
      lxrdrums_reverb_send = constrain(a, 0, 100);
      lxrdrums_delay_send[0] = constrain(b, 0, 100);
      lxrdrums_delay_send[1] = constrain(c, 0, 100);
      lxrdrums_update_sends();
      snprintf(reply, size, "ok");
    } else
      snprintf(reply, size, "reverb=%u delay1=%u delay2=%u revpeak=%d", lxrdrums_reverb_send,
               lxrdrums_delay_send[0], lxrdrums_delay_send[1], (int)(reverb_return_peak_l.read() * 100));
  } else if (is_word(s, "mix")) {  // split (0 engine, 1 kit, 2 all LO), FX bus mix (0 LO, 1 HI); the mixes' peaks
    if (is_number(s, a) && is_number(s, b)) {
      lxrdrums_split = constrain(a, 0, LXR_SPLIT_MODES - 1);
      lxrdrums_fx_mix = b ? 1 : 0;
      lxrdrums_update_split();
      snprintf(reply, size, "ok");
    } else {
      int peak[2];
      for (uint8_t m = 0; m < 2; m++)
        peak[m] = (int)(max(lxrdrums_peaks[2 * m].read(), lxrdrums_peaks[2 * m + 1].read()) * 100);
      snprintf(reply, size, "split=%u fx=%u volume=%u,%u level=%u lo=%d hi=%d", lxrdrums_split, lxrdrums_fx_mix,
               lxrdrums_volume[0], lxrdrums_volume[1], lxrdrums_level, peak[0], peak[1]);
    }
  } else if (is_word(s, "volume") && is_number(s, a) && is_number(s, b)) {  // LO, HI (0..100)
    lxrdrums_volume[0] = constrain(a, 0, 100);
    lxrdrums_volume[1] = constrain(b, 0, 100);
    lxrdrums_update_volume();
    snprintf(reply, size, "ok");
  } else if (is_word(s, "channels")) {  // the MIDI channels: drums, note voice (0 omni, 1..16, 17 off)
    if (is_number(s, a) && is_number(s, b)) {
      lxrdrums_midi_channel = constrain(a, 0, MIDI_CHANNEL_OFF);
      lxrdrums_note_midi_channel = constrain(b, 0, MIDI_CHANNEL_OFF);
    }
    snprintf(reply, size, "drums=%u note=%u", lxrdrums_midi_channel, lxrdrums_note_midi_channel);
  } else if (is_word(s, "level")) {  // the mixer page's strip (0..100)
    if (is_number(s, a)) {
      lxrdrums_level = constrain(a, 0, 100);
      lxrdrums_update_volume();
    }
    snprintf(reply, size, "level=%u", lxrdrums_level);
  } else
    snprintf(reply, size, "error: lxr [get P|set P V|cc C V|name [NAME]|save N|load N|engine S [E]|banks|saveslot K|"
                          "loadslot K|slotname K|savesnd PATH|loadsnd PATH|midi CH NOTE VEL|notevoice [T]|morph [SLOT]|"
                          "morphed P|sends [R D1 D2]|mix [SPLIT FX]|volume LO HI|level [L]|channels [D N]]");
}
#endif
