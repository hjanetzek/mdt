/*
   MicroDexed-touch: synth plugins (SYNTH_PLUGINS), see plugins.h.
*/
#include "config.h"
#ifdef SYNTH_PLUGINS
#include "plugins.h"
#include "plugin_dsp.h"
#include "sequencer/unified_seq_engine.h"
#include "sequencer/unified_seq_store.h"
#include "dexed_sd.h"
#include "template_mixer.hpp"
#include <midi_Defs.h>  // MIDI_CHANNEL_OMNI

extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_r;
extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_l;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];
extern float volume_transform(float amp);
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleControlChange(byte inChannel, byte inCtrl, byte inValue);

// the registry: the plugins compiled in (each behind its flag in config.h)
#ifdef PLUGIN_TESTSINE
extern const mdt_plugin_desc plugin_testsine;
#endif
#ifdef PLUGIN_MINISUB
extern const mdt_plugin_desc plugin_minisub;
#endif
#ifdef PLUGIN_J6
extern const mdt_plugin_desc plugin_j6;
#endif

static const mdt_plugin_desc* const plugin_registry[] PROGMEM = {
#ifdef PLUGIN_TESTSINE
  &plugin_testsine,
#endif
#ifdef PLUGIN_MINISUB
  &plugin_minisub,
#endif
#ifdef PLUGIN_J6
  &plugin_j6,
#endif
  NULL
};

FLASHMEM uint8_t plugin_count(void)
{
  return sizeof(plugin_registry) / sizeof(plugin_registry[0]) - 1;
}

FLASHMEM const mdt_plugin_desc* plugin_get(uint8_t index)
{
  return index < plugin_count() ? plugin_registry[index] : NULL;
}

FLASHMEM int8_t plugin_find(const char* name)
{
  for (uint8_t i = 0; i < plugin_count(); i++)
    if (strcmp(plugin_registry[i]->name, name) == 0)
      return i;
  return -1;
}

// what MDT offers the plugins
static float host_tempo(void)
{
  return useqEngine.bpm();
}

FLASHMEM static void host_log(const char* text)
{
  LOG.print(F("plugin: "));
  LOG.println(text);
}

static const mdt_host plugin_host = {
  AUDIO_SAMPLE_RATE_EXACT, AUDIO_BLOCK_SAMPLES, &plugin_dsp, host_tempo, host_log
};

static_assert(AUDIO_BLOCK_SAMPLES <= MDT_PLUGIN_BLOCK, "render() blocks are at most MDT_PLUGIN_BLOCK frames");

plugin_slot_t plugin_slot[NUM_PLUGIN_SLOTS];
char plugin_message[40];
uint8_t plugin_page_slot;
AudioPluginSlot plugin_audio[NUM_PLUGIN_SLOTS];      // the slots' audio
AudioAnalyzePeak plugin_peak[NUM_PLUGIN_SLOTS][2];  // their left and right (meters, test aid)

// the plugins' event calls (UI thread, the sequencer's timer) with the audio
// update held off, so render() never runs at the same time. AudioNoInterrupts()
// doesn't count: a caller's (loading a performance) is kept
struct AudioHold {
  bool held;
  AudioHold() : held(NVIC_IS_ENABLED(IRQ_SOFTWARE))
  {
    if (held)
      AudioNoInterrupts();
  }
  ~AudioHold()
  {
    if (held)
      AudioInterrupts();
  }
};

void AudioPluginSlot::update(void)
{
  const plugin_slot_t& s = plugin_slot[this - plugin_audio];
  if (!s.inst)
    return;  // silence
  audio_block_t* left = allocate();
  if (!left)
    return;
  audio_block_t* right = allocate();
  if (!right) {
    release(left);
    return;
  }
  if (!s.desc->render(s.inst, left->data, right->data, AUDIO_BLOCK_SAMPLES)) {
    release(left);  // silent: nothing transmitted, the mixers skip the slot
    release(right);
    return;
  }

  // the statistics of the left output (test aid)
  float peak = stat_peak, diff = stat_diff, energy = stat_energy;
  int16_t prev = last;
  for (uint16_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
    const float x = left->data[i] * (1.0f / 32768.0f), d = (left->data[i] - prev) * (1.0f / 32768.0f);
    prev = left->data[i];
    peak = fabsf(x) > peak ? fabsf(x) : peak;
    diff += d * d;
    energy += x * x;
  }
  last = prev;
  stat_peak = peak;
  stat_diff = diff;
  stat_energy = energy;

  transmit(left, 0);
  transmit(right, 1);
  release(left);
  release(right);
}

FLASHMEM void AudioPluginSlot::read_stats(float* peak, float* bright)
{
  AudioHold hold;
  *peak = stat_peak;
  *bright = stat_energy > 1e-9f ? stat_diff / stat_energy : 0;
  stat_peak = stat_diff = stat_energy = 0;
}

FLASHMEM void plugin_notes_off(uint8_t slot)
{
  plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst)
    return;
  AudioHold hold;
  s.desc->control(s.inst, 123, 0);  // all notes off
}

FLASHMEM bool plugin_select(uint8_t slot, int8_t index)
{
  if (slot >= NUM_PLUGIN_SLOTS)
    return false;
  plugin_slot_t& s = plugin_slot[slot];
  const mdt_plugin_desc* desc = index >= 0 ? plugin_get(index) : NULL;
  plugin_message[0] = '\0';
  if (index >= 0 && !desc) {
    snprintf(plugin_message, sizeof plugin_message, "NO PLUGIN %d", index);
    return false;
  }
  if (desc && desc->api != MDT_PLUGIN_API) {
    snprintf(plugin_message, sizeof plugin_message, "%s: API %u, NOT %u", desc->name, desc->api, MDT_PLUGIN_API);
    return false;
  }

  // the new instance first: when it doesn't fit, the old plugin stays
  void* mem = NULL;
  void* inst = NULL;
  if (desc) {
    const size_t size = desc->instance_size();
    mem = extmem_malloc(size);  // PSRAM if there is any, else the heap
    if (!mem) {
      snprintf(plugin_message, sizeof plugin_message, "%s: %u BYTES DON'T FIT", desc->name, (unsigned)size);
      host_log(plugin_message);
      return false;
    }
    memset(mem, 0, size);
    inst = desc->create(&plugin_host, mem);
    if (!inst) {
      extmem_free(mem);
      snprintf(plugin_message, sizeof plugin_message, "%s: CREATE FAILED", desc->name);
      host_log(plugin_message);
      return false;
    }
  }

  // notes off, then the swap with the audio update held off
  plugin_notes_off(slot);
  const mdt_plugin_desc* old_desc = s.desc;
  void* old_inst = s.inst;
  void* old_mem = s.mem;
  {
    AudioHold hold;
    s.desc = desc;
    s.inst = inst;
    s.mem = mem;
    s.index = desc ? index : -1;
  }
  float peak, bright;
  plugin_audio[slot].read_stats(&peak, &bright);  // the new plugin's from here
  if (old_inst) {
    old_desc->destroy(old_inst);
    extmem_free(old_mem);
  }
  return true;
}

FLASHMEM void plugin_set_param(uint8_t slot, uint8_t param, int16_t value)
{
  plugin_slot_t& s = plugin_slot[slot];
  AudioHold hold;
  if (!s.inst || param >= s.desc->num_params)
    return;
  const mdt_param* p = s.desc->param(param);
  s.desc->set_param(s.inst, param, constrain(value, p->min, p->max));
}

FLASHMEM int16_t plugin_get_param(uint8_t slot, uint8_t param)
{
  const plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst || param >= s.desc->num_params)
    return 0;
  return s.desc->get_param(s.inst, param);
}

FLASHMEM int16_t plugin_find_param(uint8_t slot, const char* name)
{
  const plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst)
    return -1;
  for (uint8_t i = 0; i < s.desc->num_params; i++)
    if (strcmp(s.desc->param(i)->name, name) == 0)
      return i;
  return -1;
}

FLASHMEM void plugin_param_text(uint8_t slot, uint8_t param, int16_t value, char* text, size_t size)
{
  const plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst || param >= s.desc->num_params) {
    snprintf(text, size, "-");
    return;
  }
  const mdt_param* p = s.desc->param(param);
  if (p->values && value >= p->min && value <= p->max)
    snprintf(text, size, "%s", p->values[value - p->min]);
  else
    snprintf(text, size, "%d%s", value, p->unit ? p->unit : "");
}

FLASHMEM void plugin_note(uint8_t slot, uint8_t note, uint8_t velocity)
{
  plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst)
    return;
  AudioHold hold;
  if (velocity)
    s.desc->note_on(s.inst, note & 0x7f, velocity & 0x7f);
  else
    s.desc->note_off(s.inst, note & 0x7f);
}

FLASHMEM bool plugin_on_channel(uint8_t slot, uint8_t channel)
{
  const plugin_slot_t& s = plugin_slot[slot];
  return s.inst && s.midi_channel != MIDI_CHANNEL_OFF && (s.midi_channel == MIDI_CHANNEL_OMNI || s.midi_channel == channel);
}

FLASHMEM void plugin_control(uint8_t slot, uint8_t cc, uint8_t value)
{
  plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst)
    return;
  AudioHold hold;
  s.desc->control(s.inst, cc & 0x7f, value & 0x7f);
}

// as lxrdrums_setup(): the left output into the _r mixers (MDT's _l mixers
// feed the right output)
FLASHMEM void plugins_setup(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    new AudioConnection(plugin_audio[i], 0, master_mixer_r, MASTER_MIX_CH_PLUGIN + i);
    new AudioConnection(plugin_audio[i], 1, master_mixer_l, MASTER_MIX_CH_PLUGIN + i);
    new AudioConnection(plugin_audio[i], 0, reverb_mixer_r, REVERB_MIX_CH_PLUGIN + i);
    new AudioConnection(plugin_audio[i], 1, reverb_mixer_l, REVERB_MIX_CH_PLUGIN + i);
    new AudioConnection(plugin_audio[i], 0, plugin_peak[i][0], 0);
    new AudioConnection(plugin_audio[i], 1, plugin_peak[i][1], 0);
#if DELAY_MIX_CH_MAX > PLUGIN_DELAY_SLOT + 2 * NUM_PLUGIN_SLOTS - 1
    for (uint8_t d = 0; d < 2; d++)
      if (global_delay_in_mixer[d]) {
        new AudioConnection(plugin_audio[i], 0, *global_delay_in_mixer[d], PLUGIN_DELAY_SLOT + 2 * i);
        new AudioConnection(plugin_audio[i], 1, *global_delay_in_mixer[d], PLUGIN_DELAY_SLOT + 2 * i + 1);
      }
#endif
  }
  plugins_reset();
}

// the curve of the mixer page's synthesized drums
FLASHMEM void plugin_update_volume(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    const float gain = volume_transform(mapfloat(min(plugin_slot[i].volume, (uint8_t)100), 0, 100, 0.0, VOL_MAX_FLOAT));
    master_mixer_r.gain(MASTER_MIX_CH_PLUGIN + i, gain);
    master_mixer_l.gain(MASTER_MIX_CH_PLUGIN + i, gain);
  }
}

// the curves of TRIO and ANALOG; the delay's input is mono: half of each side
FLASHMEM void plugin_update_sends(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    const plugin_slot_t& s = plugin_slot[i];
    const float reverb = mapfloat(s.reverb_send, 0, 100, 0.0, 1.0);
    reverb_mixer_r.gain(REVERB_MIX_CH_PLUGIN + i, reverb);
    reverb_mixer_l.gain(REVERB_MIX_CH_PLUGIN + i, reverb);
#if DELAY_MIX_CH_MAX > PLUGIN_DELAY_SLOT + 2 * NUM_PLUGIN_SLOTS - 1
    for (uint8_t d = 0; d < 2; d++) {
      if (!global_delay_in_mixer[d])
        continue;
      const float delay = mapfloat(s.delay_send[d], 0, 100, 0.0, 0.9) / 2;
      global_delay_in_mixer[d]->gain(PLUGIN_DELAY_SLOT + 2 * i, delay);
      global_delay_in_mixer[d]->gain(PLUGIN_DELAY_SLOT + 2 * i + 1, delay);
    }
#endif
  }
}

FLASHMEM void plugins_reset(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    plugin_select(i, -1);
    plugin_slot_t& s = plugin_slot[i];
    s.midi_channel = DEFAULT_PLUGIN_MIDI_CHANNEL + i;
    s.volume = 100;
    s.reverb_send = s.delay_send[0] = s.delay_send[1] = 0;
  }
  plugin_message[0] = '\0';
  plugin_update_volume();
  plugin_update_sends();
}

// the slot's status: "plugin=NAME midi=CH volume=V reverb=R delay1=D delay2=D"
FLASHMEM static void slot_status(uint8_t slot, char* reply, size_t size)
{
  const plugin_slot_t& s = plugin_slot[slot];
  snprintf(reply, size, "slot=%u plugin=%s params=%u midi=%u volume=%u reverb=%u delay1=%u delay2=%u", slot,
           s.desc ? s.desc->name : "none", s.desc ? s.desc->num_params : 0, s.midi_channel, s.volume,
           s.reverb_send, s.delay_send[0], s.delay_send[1]);
}

namespace {
// the command's parser (no sscanf(): newlib's scanf is about 2.4 KB of RAM1
// code on the Teensy). The next word of s if it is w (then s moves past it)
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

// the next word of s into out (then s moves past it); false if none
FLASHMEM bool is_name(const char*& s, char* out, size_t size)
{
  while (*s == ' ')
    s++;
  size_t n = 0;
  while (s[n] && s[n] != ' ' && n + 1 < size) {
    out[n] = s[n];
    n++;
  }
  out[n] = '\0';
  s += n;
  return n > 0;
}

// a slot number
FLASHMEM bool is_slot(const char*& s, long& v)
{
  return is_number(s, v) && v >= 0 && v < NUM_PLUGIN_SLOTS;
}

FLASHMEM long clamp100(long v)
{
  return v < 0 ? 0 : (v > 100 ? 100 : v);
}
}

FLASHMEM void plugins_command(const char* args, char* reply, size_t size)
{
  long a, b, c, d;
  char name[24];
  const char* s = args;

  if (is_word(s, "list")) {  // the registry
    size_t n = snprintf(reply, size, "count=%u", plugin_count());
    for (uint8_t i = 0; i < plugin_count() && n < size; i++)
      n += snprintf(reply + n, size - n, " %u=%s", i, plugin_get(i)->name);
  } else if (is_word(s, "select") && is_slot(s, a) && is_name(s, name, sizeof name)) {  // a plugin by name, "none"
    const int8_t index = strcmp(name, "none") == 0 ? -1 : plugin_find(name);
    if (index < 0 && strcmp(name, "none") != 0)
      snprintf(reply, size, "error=unknown");
    else if (!plugin_select(a, index))
      snprintf(reply, size, "error=refused %s", plugin_message);
    else
      slot_status(a, reply, size);
  } else if (is_word(s, "get") && is_slot(s, a) && is_number(s, b)) {  // NAME=VALUE text=TEXT
    const plugin_slot_t& slot = plugin_slot[a];
    if (!slot.inst || b < 0 || b >= slot.desc->num_params)
      snprintf(reply, size, "error=no parameter");
    else {
      char text[16];
      const int16_t value = plugin_get_param(a, b);
      plugin_param_text(a, b, value, text, sizeof text);
      snprintf(reply, size, "%s=%d text=%s", slot.desc->param(b)->name, value, text);
    }
  } else if (is_word(s, "set") && is_slot(s, a) && is_number(s, b) && is_number(s, c) && b >= 0 && b < 256) {
    plugin_set_param(a, b, c);
    snprintf(reply, size, "value=%d", plugin_get_param(a, b));
  } else if (is_word(s, "param") && is_slot(s, a) && is_name(s, name, sizeof name) && is_number(s, c)) {  // by name
    const int16_t p = plugin_find_param(a, name);
    if (p < 0)
      snprintf(reply, size, "error=no parameter");
    else {
      plugin_set_param(a, p, c);
      snprintf(reply, size, "%s=%d", name, plugin_get_param(a, p));
    }
  } else if (is_word(s, "params") && is_slot(s, a)) {  // all: NAME=VALUE ...
    const plugin_slot_t& slot = plugin_slot[a];
    size_t n = snprintf(reply, size, "count=%u", slot.desc ? slot.desc->num_params : 0);
    for (uint8_t i = 0; slot.desc && i < slot.desc->num_params && n < size; i++)
      n += snprintf(reply + n, size - n, " %s=%d", slot.desc->param(i)->name, plugin_get_param(a, i));
  } else if (is_word(s, "note") && is_slot(s, a) && is_number(s, b) && is_number(s, c)) {  // slot, note, velocity (0: off)
    plugin_note(a, b, c);
    snprintf(reply, size, "ok");
  } else if (is_word(s, "midi") && is_number(s, a) && is_number(s, b) && is_number(s, c)) {  // as from MIDI: channel, note, velocity (0: off)
    if (c)
      handleNoteOn(a, b, c, 0);
    else
      handleNoteOff(a, b, 0, 0);
    snprintf(reply, size, "ok");
  } else if (is_word(s, "cc") && is_number(s, a) && is_number(s, b) && is_number(s, c)) {  // as from MIDI: channel, CC, value
    handleControlChange(a, b, c);
    snprintf(reply, size, "ok");
  } else if (is_word(s, "peak") && is_slot(s, a)) {  // since the last read: 0..100, 1/10000
    float peak, bright;
    plugin_audio[a].read_stats(&peak, &bright);
    snprintf(reply, size, "peak=%d bright=%d", (int)(peak * 100 + 0.5f), (int)(bright * 10000 + 0.5f));
  } else if (is_word(s, "meter") && is_slot(s, a))  // the meter (after the slot)
    snprintf(reply, size, "meter=%d", (int)(max(plugin_peak[a][0].read(), plugin_peak[a][1].read()) * 100 + 0.5f));
  else if (is_word(s, "channel") && is_slot(s, a) && is_number(s, b)) {
    plugin_slot[a].midi_channel = b < 0 ? 0 : min(b, (long)MIDI_CHANNEL_OFF);
    slot_status(a, reply, size);
  } else if (is_word(s, "volume") && is_slot(s, a) && is_number(s, b)) {
    plugin_slot[a].volume = clamp100(b);
    plugin_update_volume();
    slot_status(a, reply, size);
  } else if (is_word(s, "sends") && is_slot(s, a) && is_number(s, b) && is_number(s, c) && is_number(s, d)) {  // reverb, delay 1, 2
    plugin_slot[a].reverb_send = clamp100(b);
    plugin_slot[a].delay_send[0] = clamp100(c);
    plugin_slot[a].delay_send[1] = clamp100(d);
    plugin_update_sends();
    slot_status(a, reply, size);
  } else if (is_word(s, "save") && is_number(s, a))
    snprintf(reply, size, "saved=%u", save_sd_plugins_json(a) ? 1 : 0);
  else if (is_word(s, "load") && is_number(s, a))  // 0: no plugins.json (the slots empty)
    snprintf(reply, size, "loaded=%u", load_sd_plugins_json(a) ? 1 : 0);
  else if (is_word(s, "track") && is_number(s, a) && a >= 0 && a < USEQ_NUM_TRACKS) {  // [slot]: the track plays the slot
    UseqTrack& t = useqStore.track(a);
    if (is_slot(s, b)) {
      t.device = USEQ_DEV_INTERNAL;
      t.instrument = USEQ_INS_PLUGIN + b;
    }
    snprintf(reply, size, "track=%ld device=%u instrument=%u", a, t.device, t.instrument);
  } else if (is_word(s, "message"))
    snprintf(reply, size, "message=%s", plugin_message[0] ? plugin_message : "-");
  else if (is_slot(s, a))
    slot_status(a, reply, size);
  else
    snprintf(reply, size, "error: plugin [list|S|select S NAME|none|get S P|set S P V|param S NAME V|params S|note S N V|midi CH N V|cc CH CC V|peak S|meter S|channel S CH|volume S V|sends S R D1 D2|save N|load N|track T [S]|message]");
}
#endif
