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
#include "mixer_strips.h"
#include "engines.h"
#include <midi_Defs.h>  // MIDI_CHANNEL_OMNI
#include <atomic>

extern float volume_transform(float amp);
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleControlChange(byte inChannel, byte inCtrl, byte inValue);
extern void handlePitchBend(byte inChannel, int16_t inPitch);
extern void handleAfterTouch(byte inChannel, byte inPressure);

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
#ifdef PLUGIN_OB
extern const mdt_plugin_desc plugin_ob;
#endif
#ifdef PLUGIN_AMYX_RESONATOR
extern const mdt_plugin_desc plugin_amyx_resonator;
#endif
#ifdef PLUGIN_AMYX_BAZZ
extern const mdt_plugin_desc plugin_amyx_bazz;
#endif
#ifdef PLUGIN_AMYX_MD
extern const mdt_plugin_desc plugin_amyx_md;
#endif
#ifdef PLUGIN_AMYX_SM
extern const mdt_plugin_desc plugin_amyx_sm;
#endif
#ifdef PLUGIN_AMYX_MT
extern const mdt_plugin_desc plugin_amyx_mt;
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
#ifdef PLUGIN_AMYX_RESONATOR
  &plugin_amyx_resonator,
#endif
#ifdef PLUGIN_AMYX_BAZZ
  &plugin_amyx_bazz,
#endif
#ifdef PLUGIN_OB
  &plugin_ob,
#endif
#ifdef PLUGIN_AMYX_MD
  &plugin_amyx_md,
#endif
#ifdef PLUGIN_AMYX_SM
  &plugin_amyx_sm,
#endif
#ifdef PLUGIN_AMYX_MT
  &plugin_amyx_mt,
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

// the voice parts' scratch (plugin_api.h): one allocation, the pointers
// first (scratch[p] -> its channels), then the channels, each AUDIO_BLOCK_SAMPLES
// floats plus the plugin's part_extra_frames (API 4), rounded up to a cache
// line, between guards of SCRATCH_GUARD floats. A guard is a cache line, so
// two parts never write one line (on two cores); join_parts() checks them
static const uint16_t SCRATCH_GUARD = MDT_PLUGIN_ALIGN / sizeof(float);
static const uint32_t SCRATCH_GUARD_BITS = 0x7fa5a5a5;  // a NaN no float arithmetic writes

// the plugins' background() (API 4): never concurrently with itself nor
// around a plugin switch. A slot's flag is taken by the call (loop(), or the
// caller of an event in "plugin bg S sync") and by plugin_select() around
// the swap; on the Teensy all of them run in loop(), so it never waits
static std::atomic<bool> slot_bg_busy[NUM_PLUGIN_SLOTS];

// a plugin with voice parts: all set (API 3)
FLASHMEM static bool has_parts(const mdt_plugin_desc* d)
{
  return d->api >= 3 && d->max_parts > 0;
}

FLASHMEM static bool parts_complete(const mdt_plugin_desc* d)
{
  return d->part_channels > 0 && d->begin && d->part && d->mix;
}

FLASHMEM static void* align_up(void* mem)
{
  return (void*)(((uintptr_t)mem + MDT_PLUGIN_ALIGN - 1) & ~(uintptr_t)(MDT_PLUGIN_ALIGN - 1));
}

// the guard before channel i (i = channels: after the last one)
static inline float* scratch_guard(float* const* const* scratch, unsigned i, unsigned stride)
{
  return scratch[0][0] - SCRATCH_GUARD + i * stride;
}

// a channel's floats and its guard
FLASHMEM static uint16_t scratch_stride(const mdt_plugin_desc* d)
{
  const unsigned extra = d->api >= 4 ? d->part_extra_frames : 0;
  return ((AUDIO_BLOCK_SAMPLES + extra + SCRATCH_GUARD - 1) & ~(SCRATCH_GUARD - 1)) + SCRATCH_GUARD;
}

FLASHMEM static void* scratch_create(const mdt_plugin_desc* d, float* const* const** scratch)
{
  const unsigned channels = d->max_parts * d->part_channels;
  const unsigned stride = scratch_stride(d);
  const size_t pointers = d->max_parts * sizeof(float**) + channels * sizeof(float*);
  const size_t floats = SCRATCH_GUARD + channels * stride;
  void* mem = malloc(pointers + MDT_PLUGIN_ALIGN - 1 + floats * sizeof(float));  // RAM2 on the Teensy
  if (!mem)
    return NULL;
  float*** part = (float***)mem;
  float** channel = (float**)(part + d->max_parts);
  float* data = (float*)align_up((char*)mem + pointers);
  memset(data, 0, floats * sizeof(float));
  for (unsigned i = 0; i < channels; i++)
    channel[i] = data + SCRATCH_GUARD + i * stride;
  for (unsigned p = 0; p < d->max_parts; p++)
    part[p] = channel + p * d->part_channels;
  for (unsigned i = 0; i <= channels; i++)
    for (unsigned g = 0; g < SCRATCH_GUARD; g++)
      memcpy(data + i * stride + g, &SCRATCH_GUARD_BITS, sizeof(float));
  *scratch = part;
  return mem;
}

// the guards untouched? (else they are written again)
static bool scratch_guards_ok(float* const* const* scratch, unsigned channels, unsigned stride)
{
  bool ok = true;
  for (unsigned i = 0; i <= channels; i++) {
    float* guard = scratch_guard(scratch, i, stride);
    for (unsigned g = 0; g < SCRATCH_GUARD; g++) {
      uint32_t bits;
      memcpy(&bits, guard + g, sizeof bits);
      if (bits != SCRATCH_GUARD_BITS) {
        memcpy(guard + g, &SCRATCH_GUARD_BITS, sizeof bits);
        ok = false;
      }
    }
  }
  return ok;
}

void AudioPluginSlot::update(void)
{
  const uint8_t k = begin_parts();
  const bool reversed = parts_reversed();
  for (uint8_t i = 0; i < k; i++)
    update_part(reversed ? k - 1 - i : i);
  join_parts();
}

uint8_t AudioPluginSlot::begin_parts(void)
{
  const plugin_slot_t& s = plugin_slot[this - plugin_audio];
  out_left = out_right = NULL;
  mixing = false;
  if (!s.inst)
    return 0;  // silence
  if (s.scratch && !(split_mode_ == SPLIT_OFF && s.desc->render)) {
    // the voice parts: begin() plans the block (0: silent)
    uint8_t k = s.desc->begin(s.inst, AUDIO_BLOCK_SAMPLES);
    if (k > s.desc->max_parts)
      k = s.desc->max_parts;
    parts_ = k;
    if (k > 0)
      mixing = true;
    else
      silent_blocks_++;
    return k;
  }
  parts_ = 0;
  audio_block_t* left = allocate();
  if (!left)
    return 0;
  audio_block_t* right = allocate();
  if (!right) {
    release(left);
    return 0;
  }
  if (!s.desc->render(s.inst, left->data, right->data, AUDIO_BLOCK_SAMPLES)) {
    release(left);  // silent: nothing transmitted, the mixers skip the slot
    release(right);
    silent_blocks_++;
    return 0;
  }
  out_left = left;
  out_right = right;
  return 0;
}

void AudioPluginSlot::update_part(uint8_t p)
{
  const plugin_slot_t& s = plugin_slot[this - plugin_audio];
  s.desc->part(s.inst, p, s.scratch[p], AUDIO_BLOCK_SAMPLES);
  if (slow_us_) {  // test aid "plugin slow"
    const uint32_t start = micros();
    while (micros() - start < slow_us_)
      ;
  }
}

void AudioPluginSlot::join_parts(void)
{
  const plugin_slot_t& s = plugin_slot[this - plugin_audio];
  if (mixing) {
    mixing = false;
    if (!scratch_guards_ok(s.scratch, s.desc->max_parts * s.desc->part_channels, s.scratch_stride))
      guard_hits_++;  // a part wrote outside its scratch (test aid: "plugin S")
    audio_block_t* left = allocate();
    if (!left)
      return;
    audio_block_t* right = allocate();
    if (!right) {
      release(left);
      return;
    }
    if (!s.desc->mix(s.inst, s.scratch, parts_, left->data, right->data, AUDIO_BLOCK_SAMPLES)) {
      release(left);  // silent
      release(right);
      silent_blocks_++;
      return;
    }
    out_left = left;
    out_right = right;
  }
  audio_block_t* left = out_left;
  audio_block_t* right = out_right;
  if (!left)
    return;  // silence
  out_left = out_right = NULL;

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
  if (mono) {
    audio_block_t* sum = allocate();
    if (sum) {
      for (uint16_t i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
        sum->data[i] = (int16_t)(((int32_t)left->data[i] + right->data[i]) >> 1);
      transmit(sum, 2);
      release(sum);
    }
  }
  release(left);
  release(right);
}

FLASHMEM void AudioPluginSlot::set_split(split_mode mode)
{
  AudioHold hold;
  split_mode_ = mode;
}

FLASHMEM void AudioPluginSlot::set_slow(uint16_t us)
{
  AudioHold hold;
  slow_us_ = us;
}

FLASHMEM void AudioPluginSlot::read_stats(float* peak, float* bright)
{
  AudioHold hold;
  *peak = stat_peak;
  *bright = stat_energy > 1e-9f ? stat_diff / stat_energy : 0;
  stat_peak = stat_diff = stat_energy = 0;
}

// the slot's background() flag: true when taken (wait: until it is free)
FLASHMEM static bool bg_take(uint8_t slot, bool wait)
{
  while (slot_bg_busy[slot].exchange(true, std::memory_order_acquire))
    if (!wait)
      return false;
  return true;
}

FLASHMEM static void bg_give(uint8_t slot)
{
  slot_bg_busy[slot].store(false, std::memory_order_release);
}

// the plugin's background(): once (loop()), or until it is idle (sync)
FLASHMEM static void slot_background(uint8_t slot, bool sync)
{
  if (!bg_take(slot, sync))
    return;  // running elsewhere
  const plugin_slot_t& s = plugin_slot[slot];
  if (s.inst && s.desc->api >= 4 && s.desc->background && s.bg_sync == sync) {
    unsigned n = 0;
    while (s.desc->background(s.inst) && sync && ++n < 100000) {
    }
  }
  bg_give(slot);
}

// after an event or set_param() (the audio held off): "plugin bg S sync"
// prepares here, so the swap's block doesn't depend on loop()'s timing
FLASHMEM static void slot_after_call(uint8_t slot)
{
  if (plugin_slot[slot].bg_sync)
    slot_background(slot, true);
}

FLASHMEM void plugins_loop(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++)
    slot_background(i, false);
}

FLASHMEM void plugin_notes_off(uint8_t slot)
{
  plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst)
    return;
  AudioHold hold;
  s.desc->control(s.inst, 123, 0);  // all notes off
  slot_after_call(slot);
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
  if (desc && (desc->api < MDT_PLUGIN_API_MIN || desc->api > MDT_PLUGIN_API)) {
    snprintf(plugin_message, sizeof plugin_message, "%s: API %u, NOT %u", desc->name, desc->api, MDT_PLUGIN_API);
    return false;
  }
  if (desc && has_parts(desc) && !parts_complete(desc)) {
    snprintf(plugin_message, sizeof plugin_message, "%s: VOICE PARTS INCOMPLETE", desc->name);
    return false;
  }

  // a mixer strip for it (mixer_strips.h): the one it uses, else a free one
  const uint8_t strip = desc ? mixer_strip_find(slot) : STRIP_NONE;
  if (desc && strip == STRIP_NONE) {
    snprintf(plugin_message, sizeof plugin_message, "%s: NO FREE MIXER STRIP", desc->name);
    host_log(plugin_message);
    return false;
  }

  // the new instance first: when it doesn't fit, the old plugin stays
  void* mem = NULL;
  void* inst = NULL;
  void* scratch_mem = NULL;
  void* fast_mem = NULL;
  float* const* const* scratch = NULL;
  if (desc) {
    const size_t size = desc->instance_size();
    const size_t fast = desc->api >= 4 && desc->fast_size ? desc->fast_size() : 0;
    if (fast && !desc->create_fast) {
      snprintf(plugin_message, sizeof plugin_message, "%s: NO CREATE_FAST", desc->name);
      return false;
    }
    mem = extmem_malloc(size + MDT_PLUGIN_ALIGN - 1);  // PSRAM if there is any, else the heap
    if (mem && has_parts(desc))
      scratch_mem = scratch_create(desc, &scratch);  // the parts' scratch (RAM2 on the Teensy)
    if (mem && fast)
      fast_mem = malloc(fast + MDT_PLUGIN_ALIGN - 1);  // the fast block (RAM2 on the Teensy)
    if (!mem || (has_parts(desc) && !scratch_mem) || (fast && !fast_mem)) {
      extmem_free(mem);
      free(scratch_mem);
      free(fast_mem);
      snprintf(plugin_message, sizeof plugin_message, "%s: %u BYTES DON'T FIT", desc->name, (unsigned)(size + fast));
      host_log(plugin_message);
      return false;
    }
    void* aligned = align_up(mem);  // MDT_PLUGIN_ALIGN
    memset(aligned, 0, size);
    if (fast) {
      memset(align_up(fast_mem), 0, fast);
      inst = desc->create_fast(&plugin_host, aligned, align_up(fast_mem));
    } else
      inst = desc->create(&plugin_host, aligned);
    if (!inst) {
      extmem_free(mem);
      free(scratch_mem);
      free(fast_mem);
      snprintf(plugin_message, sizeof plugin_message, "%s: CREATE FAILED", desc->name);
      host_log(plugin_message);
      return false;
    }
  }

  // the strip connected while the slot is silent (empty: nothing rendered;
  // a plugin already there keeps its strip), then the gains
  if (desc && mixer_strip_of_slot(slot) == STRIP_NONE) {
    mixer_strip_take(slot, strip);
    plugin_update_volume();
    plugin_update_sends();
  }

  // notes off, then the swap with the audio update held off and no
  // background() running (it may run again from here: the new instance)
  plugin_notes_off(slot);
  const mdt_plugin_desc* old_desc = s.desc;
  void* old_inst = s.inst;
  void* old_mem = s.mem;
  void* old_scratch_mem = s.scratch_mem;
  void* old_fast_mem = s.fast_mem;
  bg_take(slot, true);
  {
    AudioHold hold;
    s.desc = desc;
    s.inst = inst;
    s.mem = mem;
    s.scratch = scratch;
    s.scratch_mem = scratch_mem;
    s.scratch_stride = desc && has_parts(desc) ? scratch_stride(desc) : 0;
    s.fast_mem = fast_mem;
    s.index = desc ? index : -1;
  }
  bg_give(slot);
  float peak, bright;
  plugin_audio[slot].read_stats(&peak, &bright);  // the new plugin's from here
  if (old_inst) {
    old_desc->destroy(old_inst);
    extmem_free(old_mem);
  }
  free(old_scratch_mem);
  free(old_fast_mem);
  if (!desc)
    mixer_strip_free(slot);  // silent now: the strip back to its engine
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
  slot_after_call(slot);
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
  slot_after_call(slot);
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
  slot_after_call(slot);
}

FLASHMEM void plugin_pitch_bend(uint8_t slot, int16_t bend)
{
  plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst || s.desc->api < 5 || !s.desc->pitch_bend)
    return;
  AudioHold hold;
  s.desc->pitch_bend(s.inst, constrain(bend, (int16_t)-8192, (int16_t)8191));
  slot_after_call(slot);
}

FLASHMEM void plugin_pressure(uint8_t slot, uint8_t value)
{
  plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst || s.desc->api < 5 || !s.desc->channel_pressure)
    return;
  AudioHold hold;
  s.desc->channel_pressure(s.inst, value & 0x7f);
  slot_after_call(slot);
}

// the meters; the mixer connections are made by the strip a slot uses
// (mixer_strips.h)
FLASHMEM void plugins_setup(void)
{
  mixer_strips_setup();
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    new AudioConnection(plugin_audio[i], 0, plugin_peak[i][0], 0);
    new AudioConnection(plugin_audio[i], 1, plugin_peak[i][1], 0);
  }
  plugins_reset();
}

// the curve of the mixer page's synthesized drums; the sends: the curves of
// TRIO and ANALOG (the delay's input is mono: half of each side). On the
// slot's strip (none: nothing to set)
FLASHMEM static void slot_update_gains(uint8_t i)
{
  const plugin_slot_t& s = plugin_slot[i];
  const float gain = volume_transform(mapfloat(min(s.volume, (uint8_t)100), 0, 100, 0.0, VOL_MAX_FLOAT));
  mixer_strip_gains(i, gain, mapfloat(s.reverb_send, 0, 100, 0.0, 1.0), mapfloat(s.delay_send[0], 0, 100, 0.0, 0.9),
                    mapfloat(s.delay_send[1], 0, 100, 0.0, 0.9),
                    mapfloat(constrain(s.pan, PANORAMA_MIN, PANORAMA_MAX), PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
}

FLASHMEM void plugin_update_volume(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++)
    slot_update_gains(i);
}

FLASHMEM void plugin_update_sends(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++)
    slot_update_gains(i);
}

FLASHMEM void plugins_reset(void)
{
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    plugin_select(i, -1);
    plugin_slot_t& s = plugin_slot[i];
    s.midi_channel = DEFAULT_PLUGIN_SLOT_MIDI_CHANNEL(i);
    s.volume = 100;
    s.reverb_send = s.delay_send[0] = s.delay_send[1] = 0;
    s.pan = PANORAMA_DEFAULT;
    s.bg_sync = false;
  }
  plugin_message[0] = '\0';
  plugin_update_volume();
  plugin_update_sends();
}

FLASHMEM const char* plugin_status(uint8_t slot)
{
  const plugin_slot_t& s = plugin_slot[slot];
  if (!s.inst || s.desc->api < 6 || !s.desc->status)
    return "";
  const char* t = s.desc->status(s.inst);
  return t ? t : "";
}

// the slot's status: "slot=S plugin=NAME params=N midi=CH volume=V reverb=R
// delay1=D delay2=D pan=P strip=NAME split=on|off|reverse parts=K/MAX guard=G
// bg=loop|sync silent=B slow=US status=TEXT" (parts: the last block's and
// the plugin's most, guard: scratch overruns, silent: blocks the plugin
// reported silent, slow: the test aid's busy-wait per part, status: the
// plugin's status line, API 6, last: it may hold spaces; "-" none)
FLASHMEM static void slot_status(uint8_t slot, char* reply, size_t size)
{
  const plugin_slot_t& s = plugin_slot[slot];
  const AudioPluginSlot& a = plugin_audio[slot];
  const uint8_t strip = mixer_strip_of_slot(slot);
  static const char* const split_names[] = { "on", "off", "reverse" };
  const char* status = plugin_status(slot);
  snprintf(reply, size, "slot=%u plugin=%s params=%u midi=%u volume=%u reverb=%u delay1=%u delay2=%u pan=%u strip=%s split=%s parts=%u/%u guard=%lu bg=%s silent=%lu slow=%u status=%s",
           slot, s.desc ? s.desc->name : "none", s.desc ? s.desc->num_params : 0, s.midi_channel, s.volume,
           s.reverb_send, s.delay_send[0], s.delay_send[1], s.pan, strip == STRIP_NONE ? "-" : mixer_strip_name(strip),
           split_names[a.split()], s.scratch ? a.parts() : 0, s.scratch ? s.desc->max_parts : 0,
           (unsigned long)a.guard_hits(), s.bg_sync ? "sync" : "loop", (unsigned long)a.silent_blocks(), (unsigned)a.slow(),
           status[0] ? status : "-");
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
  } else if (is_word(s, "bend") && is_number(s, a) && is_number(s, b)) {  // as from MIDI: channel, -8192..8191
    handlePitchBend(a, constrain(b, -8192L, 8191L));
    snprintf(reply, size, "ok");
  } else if (is_word(s, "pressure") && is_number(s, a) && is_number(s, b)) {  // as from MIDI: channel, 0..127
    handleAfterTouch(a, constrain(b, 0L, 127L));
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
  } else if (is_word(s, "pan") && is_slot(s, a) && is_number(s, b)) {  // PANORAMA_MIN..MAX
    plugin_slot[a].pan = (uint8_t)constrain(b, (long)PANORAMA_MIN, (long)PANORAMA_MAX);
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
  else if (is_word(s, "vintage") && is_number(s, a))  // upstream's vintage.json of performance N ("all": every engine in it)
    snprintf(reply, size, "imported=%d", load_sd_vintage_json(a, is_word(s, "all")));
  else if (is_word(s, "track") && is_number(s, a) && a >= 0 && a < USEQ_NUM_TRACKS) {  // [slot]: the track plays the slot
    UseqTrack& t = useqStore.track(a);
    if (is_slot(s, b)) {
      t.device = USEQ_DEV_INTERNAL;
      t.instrument = USEQ_INS_PLUGIN + b;
    }
    snprintf(reply, size, "track=%ld device=%u instrument=%u", a, t.device, t.instrument);
  } else if (is_word(s, "split") && is_slot(s, a)) {  // the voice parts: on, off (render()), reverse
    if (is_word(s, "on"))
      plugin_audio[a].set_split(AudioPluginSlot::SPLIT_ON);
    else if (is_word(s, "off"))
      plugin_audio[a].set_split(AudioPluginSlot::SPLIT_OFF);
    else if (is_word(s, "reverse"))
      plugin_audio[a].set_split(AudioPluginSlot::SPLIT_REVERSE);
    slot_status(a, reply, size);
  } else if (is_word(s, "slow") && is_slot(s, a) && is_number(s, b) && b >= 0 && b <= 10000) {  // test aid: US busy-wait per part
    plugin_audio[a].set_slow(b);
    slot_status(a, reply, size);
  } else if (is_word(s, "bg") && is_slot(s, a)) {  // background(): from loop(), or sync after each call
    if (is_word(s, "sync")) {
      bg_take(a, true);
      plugin_slot[a].bg_sync = true;
      bg_give(a);
      slot_background(a, true);  // what loop() hasn't done yet
    } else if (is_word(s, "loop")) {
      bg_take(a, true);
      plugin_slot[a].bg_sync = false;
      bg_give(a);
    }
    slot_status(a, reply, size);
  } else if (is_word(s, "message"))
    snprintf(reply, size, "message=%s", plugin_message[0] ? plugin_message : "-");
  else if (is_slot(s, a))
    slot_status(a, reply, size);
  else
    snprintf(reply, size, "error: plugin [list|S|select S NAME|none|get S P|set S P V|param S NAME V|params S|note S N V|midi CH N V|cc CH CC V|bend CH V|pressure CH V|peak S|meter S|channel S CH|volume S V|pan S P|sends S R D1 D2|save N|load N|vintage N [all]|track T [S]|split S on|off|reverse|slow S US|bg S sync|loop|message]");
}
#endif
