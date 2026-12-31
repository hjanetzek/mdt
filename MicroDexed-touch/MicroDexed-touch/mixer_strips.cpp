/*
   MicroDexed-touch: the pool of mixer strips used by the active synth
   instances (mixer_strips.h, port/ENGINES_PLAN.md step 5).
*/
#include "config.h"
#include "mixer_strips.h"
#ifdef SYNTH_PLUGINS
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "template_mixer.hpp"
#include "engines.h"
#include "plugins/plugins.h"

extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_r;
extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_l;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];

namespace {

#define STRIP(owner, owner2, master, reverb, delay, kind) \
  { (uint8_t)(owner), (uint8_t)(owner2), (uint8_t)(master), (uint8_t)(reverb), (uint8_t)(delay), kind }

// the pool, in the order a slot looks for a free strip after its own: the
// plugin slots' own strips first (slot s: strip s), then the engines'
const mdt_strip strips[] PROGMEM = {
  STRIP(ENGINE_ROW_PL1, ENGINE_NO_ROW, MASTER_MIX_CH_PLUGIN, REVERB_MIX_CH_PLUGIN, PLUGIN_DELAY_SLOT, STRIP_DELAY_STEREO),
  STRIP(ENGINE_ROW_PL1 + 1, ENGINE_NO_ROW, MASTER_MIX_CH_PLUGIN + 1, REVERB_MIX_CH_PLUGIN + 1, PLUGIN_DELAY_SLOT + 2, STRIP_DELAY_STEREO),
  STRIP(ENGINE_ROW_DX4, ENGINE_NO_ROW, MASTER_MIX_CH_DEXED4, REVERB_MIX_CH_DEXED4, 3, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_DX3, ENGINE_NO_ROW, MASTER_MIX_CH_DEXED3, REVERB_MIX_CH_DEXED3, 2, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_AN2, ENGINE_NO_ROW, MASTER_MIX_CH_ANALOG2, REVERB_MIX_CH_ANALOG2, ANALOG2_DELAY_SLOT, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_TR2, ENGINE_NO_ROW, MASTER_MIX_CH_TRIO2, REVERB_MIX_CH_TRIO2, TRIO2_DELAY_SLOT, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_AN1, ENGINE_NO_ROW, MASTER_MIX_CH_ANALOG, REVERB_MIX_CH_ANALOG, ANALOG_DELAY_SLOT, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_TR1, ENGINE_NO_ROW, MASTER_MIX_CH_TRIO, REVERB_MIX_CH_TRIO, TRIO_DELAY_SLOT, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_SDR, ENGINE_NO_ROW, MASTER_MIX_CH_SYNTH_DRUMS, REVERB_MIX_CH_SYNTH_DRUMS, SYNTH_DRUMS_DELAY_SLOT, STRIP_DELAY_MONO),
#ifdef LXR_DRUMS
  // the LO mix's master pair (the HI pair stays the LXR Drums')
  STRIP(ENGINE_ROW_LXD, ENGINE_ROW_LXN, MASTER_MIX_CH_LXR, REVERB_MIX_CH_LXR, LXR_DELAY_SLOT, STRIP_DELAY_STEREO),
#endif
  STRIP(ENGINE_ROW_BRD, ENGINE_NO_ROW, MASTER_MIX_CH_BRAIDS, REVERB_MIX_CH_BRAIDS, 6, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_DX2, ENGINE_NO_ROW, MASTER_MIX_CH_DEXED2, REVERB_MIX_CH_DEXED2, 1, STRIP_DELAY_MONO),
  STRIP(ENGINE_ROW_DX1, ENGINE_NO_ROW, MASTER_MIX_CH_DEXED1, REVERB_MIX_CH_DEXED1, 0, STRIP_DELAY_MONO),
};
constexpr uint8_t STRIP_COUNT = sizeof(strips) / sizeof(strips[0]);
static_assert(PLUGIN_OWN_STRIPS == 2, "the own strips above");
static_assert(PLUGIN_DELAY_SLOT + 2 * PLUGIN_OWN_STRIPS <= DELAY_MIX_CH_MAX, "the own strips' delay inputs");
static_assert(LXR_DELAY_SLOT + 1 < DELAY_MIX_CH_MAX, "the LXR strip's delay inputs");

// a strip's inputs: 0, 1 master _r / _l; 2, 3 reverb _r / _l; 4, 5 delay
// 1 / 2 (mono: the input, stereo: the left); 6, 7 delay 1 / 2 (stereo: the right)
constexpr uint8_t STRIP_INPUTS = 8;

FLASHMEM uint8_t inputs_of(const mdt_strip& s)
{
  return s.delay_kind == STRIP_DELAY_STEREO ? 8 : (s.delay_kind == STRIP_DELAY_MONO ? 6 : 4);
}

FLASHMEM AudioStream* input_mixer(uint8_t k)
{
  switch (k) {
    case 0: return &master_mixer_r;
    case 1: return &master_mixer_l;
    case 2: return &reverb_mixer_r;
    case 3: return &reverb_mixer_l;
    default: return global_delay_in_mixer[(k - 4) & 1];  // NULL: no delays (NUM_DRUMS 0)
  }
}

FLASHMEM uint8_t input_channel(const mdt_strip& s, uint8_t k)
{
  return k < 2 ? s.master : (k < 4 ? s.reverb : (k < 6 ? s.delay : s.delay + 1));
}

FLASHMEM void input_set_gain(const mdt_strip& s, uint8_t k, float gain)
{
  const uint8_t ch = input_channel(s, k);
  switch (k) {
    case 0: master_mixer_r.set_gain(ch, gain); break;
    case 1: master_mixer_l.set_gain(ch, gain); break;
    case 2: reverb_mixer_r.set_gain(ch, gain); break;
    case 3: reverb_mixer_l.set_gain(ch, gain); break;
    default:
      if (global_delay_in_mixer[(k - 4) & 1])
        global_delay_in_mixer[(k - 4) & 1]->set_gain(ch, gain);
  }
}

FLASHMEM float input_get_gain(const mdt_strip& s, uint8_t k)
{
  const uint8_t ch = input_channel(s, k);
  switch (k) {
    case 0: return master_mixer_r.get_gain(ch);
    case 1: return master_mixer_l.get_gain(ch);
    case 2: return reverb_mixer_r.get_gain(ch);
    case 3: return reverb_mixer_l.get_gain(ch);
    default:
      return global_delay_in_mixer[(k - 4) & 1] ? global_delay_in_mixer[(k - 4) & 1]->get_gain(ch) : 0.0f;
  }
}

// the engines' cords into the strips' inputs (strip_cord()), kept while a
// slot uses the strip (RAM2 on the Teensy; written below cord_count only)
constexpr uint8_t MAX_CORDS = 96;
struct strip_cord_t {
  AudioConnection* cord;
  uint8_t strip;
};
DMAMEM strip_cord_t cords[MAX_CORDS];
uint8_t cord_count;  // (bss: 0 before the first strip_cord(), which come before mixer_strips_setup())

// per strip: the slot using it, the engine's gains while it does
DMAMEM uint8_t strip_user[STRIP_COUNT];
DMAMEM float engine_gain[STRIP_COUNT][STRIP_INPUTS];
// per slot: its strip, its cords (heap: RAM2 on the Teensy)
DMAMEM uint8_t slot_strip[NUM_PLUGIN_SLOTS];
DMAMEM AudioConnection* slot_cords[NUM_PLUGIN_SLOTS][STRIP_INPUTS];
bool strips_ready;

FLASHMEM bool row_in_setup(uint8_t row)
{
  return row != ENGINE_NO_ROW && engine_present(row) && engine_enabled(row);
}

FLASHMEM bool owner_in_setup(const mdt_strip& s)
{
  return row_in_setup(s.owner) || row_in_setup(s.owner2);
}

FLASHMEM bool own_strip(uint8_t slot, uint8_t strip)
{
  return slot < PLUGIN_OWN_STRIPS && strip == slot;
}

FLASHMEM bool strip_free(uint8_t slot, uint8_t strip)
{
  return strip < STRIP_COUNT && strip_user[strip] == STRIP_NONE && (own_strip(slot, strip) || !owner_in_setup(strips[strip]));
}
}  // namespace

uint8_t mixer_inputs_held;  // template_mixer.hpp: the number of slots using a strip

FLASHMEM bool mixer_input_held(const AudioStream* mixer, unsigned int channel, float gain)
{
  if (!strips_ready)
    return false;
  for (uint8_t i = 0; i < STRIP_COUNT; i++) {
    if (strip_user[i] == STRIP_NONE)
      continue;
    const mdt_strip& s = strips[i];
    for (uint8_t k = 0; k < inputs_of(s); k++)
      if (input_mixer(k) == mixer && input_channel(s, k) == channel) {
        engine_gain[i][k] = gain;  // the engine's, applied when the slot gives the strip up
        return true;
      }
  }
  return false;
}

FLASHMEM AudioConnection* strip_cord(AudioStream& src, uint8_t out, AudioStream& dst, uint8_t in)
{
  AudioConnection* c = new AudioConnection(src, out, dst, in);
  for (uint8_t i = 0; i < STRIP_COUNT; i++) {
    const mdt_strip& s = strips[i];
    for (uint8_t k = 0; k < inputs_of(s); k++)
      if (input_mixer(k) == &dst && input_channel(s, k) == in) {
        if (cord_count < MAX_CORDS)
          cords[cord_count++] = { c, i };
        else
          LOG.println(F("mixer strips: too many cords (MAX_CORDS)"));
        return c;
      }
  }
  return c;
}

FLASHMEM uint8_t mixer_strip_count(void)
{
  return STRIP_COUNT;
}

FLASHMEM const mdt_strip* mixer_strip_get(uint8_t strip)
{
  return strip < STRIP_COUNT ? &strips[strip] : NULL;
}

FLASHMEM uint8_t mixer_strip_user(uint8_t strip)
{
  return strips_ready && strip < STRIP_COUNT ? strip_user[strip] : STRIP_NONE;
}

FLASHMEM uint8_t mixer_strip_of_slot(uint8_t slot)
{
  return strips_ready && slot < NUM_PLUGIN_SLOTS ? slot_strip[slot] : STRIP_NONE;
}

FLASHMEM uint8_t mixer_strip_of_engine(uint8_t row)
{
  for (uint8_t i = 0; row != ENGINE_NO_ROW && i < STRIP_COUNT; i++)
    if (strips[i].owner == row || strips[i].owner2 == row)
      return i;
  return STRIP_NONE;
}

FLASHMEM uint8_t mixer_strip_engine_user(uint8_t row)
{
  const uint8_t strip = mixer_strip_of_engine(row);
  if (strip == STRIP_NONE)
    return STRIP_NONE;
  const uint8_t user = mixer_strip_user(strip);
  // a slot's own strip used by that slot: the engine row is the slot itself
  return own_strip(user, strip) ? STRIP_NONE : user;
}

FLASHMEM const char* mixer_strip_name(uint8_t strip)
{
  const mdt_engine* e = strip < STRIP_COUNT ? engine_get(strips[strip].owner) : NULL;
  return e ? e->short_name : "-";
}

FLASHMEM void mixer_strips_setup(void)
{
  memset(strip_user, STRIP_NONE, sizeof strip_user);
  memset(slot_strip, STRIP_NONE, sizeof slot_strip);
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++)
    for (uint8_t k = 0; k < STRIP_INPUTS; k++)
      slot_cords[i][k] = new AudioConnection();  // unconnected until the slot uses a strip
  mixer_inputs_held = 0;
  strips_ready = true;
}

FLASHMEM uint8_t mixer_strip_find(uint8_t slot)
{
  if (!strips_ready || slot >= NUM_PLUGIN_SLOTS)
    return STRIP_NONE;
  if (slot_strip[slot] != STRIP_NONE)
    return slot_strip[slot];
  if (slot < PLUGIN_OWN_STRIPS && strip_free(slot, slot))
    return slot;
  // the engines' strips, then the other slots' own (their slots are empty)
  for (uint8_t i = PLUGIN_OWN_STRIPS; i < STRIP_COUNT; i++)
    if (strip_free(slot, i))
      return i;
  for (uint8_t i = 0; i < PLUGIN_OWN_STRIPS; i++)
    if (strip_free(slot, i))
      return i;
  return STRIP_NONE;
}

// the connections change under the audio lock of AudioConnection itself;
// the ports re-sort their update order after it
FLASHMEM void mixer_strip_take(uint8_t slot, uint8_t strip)
{
  if (!strips_ready || slot >= NUM_PLUGIN_SLOTS || strip >= STRIP_COUNT || slot_strip[slot] != STRIP_NONE
      || strip_user[strip] != STRIP_NONE)
    return;
  const mdt_strip& s = strips[strip];
  // the engine's cords out, its gains kept
  for (uint8_t c = 0; c < cord_count; c++)
    if (cords[c].strip == strip)
      cords[c].cord->disconnect();
  for (uint8_t k = 0; k < inputs_of(s); k++)
    engine_gain[strip][k] = input_get_gain(s, k);
  strip_user[strip] = slot;
  slot_strip[slot] = strip;
  mixer_inputs_held++;

  // the slot's: left (output 0) into the _r mixers, right (1) into _l (as
  // the other engines: MDT's _l mixers feed the right output); a mono
  // delay input the mono sum (2)
  AudioPluginSlot& src = plugin_audio[slot];
  const bool mono = s.delay_kind == STRIP_DELAY_MONO;
  src.set_mono(mono);
  for (uint8_t k = 0; k < inputs_of(s); k++) {
    AudioStream* dst = input_mixer(k);
    if (!dst)
      continue;
    const uint8_t out = k >= 4 && mono ? 2 : (k < 4 ? (k & 1) : (k < 6 ? 0 : 1));
    if (slot_cords[slot][k]->connect(src, out, *dst, input_channel(s, k)) != 0) {
      LOG.print(F("mixer strips: input in use, strip "));  // a cord into it not made by strip_cord()
      LOG.println(strip);
    }
  }
}

FLASHMEM void mixer_strip_free(uint8_t slot)
{
  if (!strips_ready || slot >= NUM_PLUGIN_SLOTS || slot_strip[slot] == STRIP_NONE)
    return;
  const uint8_t strip = slot_strip[slot];
  const mdt_strip& s = strips[strip];
  for (uint8_t k = 0; k < STRIP_INPUTS; k++)
    slot_cords[slot][k]->disconnect();
  plugin_audio[slot].set_mono(false);
  strip_user[strip] = STRIP_NONE;
  slot_strip[slot] = STRIP_NONE;
  mixer_inputs_held--;
  // the engine's gains and cords back (in the order they were made: an
  // input two cords aim at keeps the first, as at boot)
  for (uint8_t k = 0; k < inputs_of(s); k++)
    input_set_gain(s, k, engine_gain[strip][k]);
  for (uint8_t c = 0; c < cord_count; c++)
    if (cords[c].strip == strip)
      cords[c].cord->connect();
}

// a stereo delay pair gets half of each side, a mono input the mono sum
// (already halved): the same level either way
FLASHMEM void mixer_strip_gains(uint8_t slot, float master, float reverb, float delay1, float delay2, float pan)
{
  const uint8_t strip = mixer_strip_of_slot(slot);
  if (strip == STRIP_NONE)
    return;
  const mdt_strip& s = strips[strip];
  const bool stereo = s.delay_kind == STRIP_DELAY_STEREO;
  // the balance on the slot's left and right (the cords: mixer_strip_take());
  // a mono delay input gets the mono sum, unchanged
  pan = pan < -1.0f ? -1.0f : (pan > 1.0f ? 1.0f : pan);
  const float left = pan > 0.0f ? 1.0f - pan : 1.0f, right = pan < 0.0f ? 1.0f + pan : 1.0f;
  for (uint8_t k = 0; k < inputs_of(s); k++) {
    const float delay = ((k - 4) & 1) ? delay2 : delay1;
    const bool is_right = k < 4 ? (k & 1) : k >= 6;
    const float balance = k < 4 || stereo ? (is_right ? right : left) : 1.0f;
    input_set_gain(s, k, (k < 2 ? master : (k < 4 ? reverb : (stereo ? delay / 2 : delay))) * balance);
  }
}

FLASHMEM void mixer_strips_check(void)
{
  if (!strips_ready)
    return;
  for (uint8_t slot = 0; slot < NUM_PLUGIN_SLOTS; slot++) {
    const uint8_t strip = slot_strip[slot];
    if (strip == STRIP_NONE || own_strip(slot, strip) || !owner_in_setup(strips[strip]))
      continue;
    // its engine is in the setup again: another strip, else the slot empty
    mixer_strip_free(slot);
    const uint8_t other = mixer_strip_find(slot);
    if (other != STRIP_NONE) {
      mixer_strip_take(slot, other);
      plugin_update_volume();
      plugin_update_sends();
    } else {
      plugin_select(slot, -1);
      snprintf(plugin_message, sizeof plugin_message, PSTR("SLOT %u: NO FREE MIXER STRIP"), slot + 1);
    }
  }
}

namespace {
FLASHMEM const char* user_name(uint8_t strip)
{
  const uint8_t user = strip_user[strip];
  if (user != STRIP_NONE) {
    const mdt_engine* e = engine_get(ENGINE_ROW_PL1 + user);
    return e ? e->short_name : "?";
  }
  return owner_in_setup(strips[strip]) ? mixer_strip_name(strip) : "-";
}
}

// "engines strips": "strips=N OWNER=USER ..." (USER: the plugin slot using
// it, the owner itself while it is in the setup, "-": free); "engines strip
// I": one in full
FLASHMEM void mixer_strips_command(const char* args, char* reply, size_t size)
{
  while (*args == ' ')
    args++;
  if (!*args) {
    size_t n = snprintf(reply, size, PSTR("strips=%u"), STRIP_COUNT);
    for (uint8_t i = 0; i < STRIP_COUNT && n < size; i++)
      n += snprintf(reply + n, size - n, PSTR(" %s=%s"), mixer_strip_name(i), user_name(i));
    return;
  }
  char* end;
  const long i = strtol(args, &end, 10);
  if (end == args || i < 0 || i >= STRIP_COUNT) {
    snprintf(reply, size, PSTR("error=no strip"));
    return;
  }
  const mdt_strip& s = strips[i];
  static const char k_none[] PROGMEM = "none", k_mono[] PROGMEM = "mono", k_stereo[] PROGMEM = "stereo";
  const char* kind = s.delay_kind == STRIP_DELAY_STEREO ? k_stereo : (s.delay_kind == STRIP_DELAY_MONO ? k_mono : k_none);
  uint8_t n_cords = 0;
  for (uint8_t c = 0; c < cord_count; c++)
    n_cords += cords[c].strip == i;
  // gain, rgain: its master and reverb inputs' gains (x 100) now (a slot's
  // left); gain2: the master's other input (a slot's right)
  snprintf(reply, size, PSTR("strip=%ld owner=%s user=%s master=%u reverb=%u delay=%u kind=%s cords=%u gain=%d rgain=%d gain2=%d"),
           i, mixer_strip_name(i), user_name(i), s.master, s.reverb, s.delay, kind, n_cords,
           (int)(input_get_gain(s, 0) * 100 + 0.5f), (int)(input_get_gain(s, 2) * 100 + 0.5f),
           (int)(input_get_gain(s, 1) * 100 + 0.5f));
}
#endif
