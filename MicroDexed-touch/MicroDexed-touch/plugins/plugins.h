/*
   MicroDexed-touch: synth plugins (SYNTH_PLUGINS, port/PLUGIN_PLAN.md).

   Synths compiled into MDT (the registry, each plugin behind its flag),
   selected at runtime into slots. Each slot is an MDT instrument: sequencer
   instrument USEQ_INS_PLUGIN + slot (MIDI_INST_PLUGIN + slot), its MIDI
   channel, a mixer strip while it holds a plugin (mixer_strips.h: its own
   for the first PLUGIN_OWN_STRIPS slots, else one of an engine left out of
   the setup) with its volume, pan, reverb and delay sends; plugins.json in the performance holds the plugin
   and its parameters by name. Only a slot's plugin uses RAM (its instance).
   The API for plugins: plugin_api.h, their DSP library: plugin_dsp.h.
*/
#ifndef PLUGINS_H_
#define PLUGINS_H_

#include <Arduino.h>
#include "config.h"

#ifdef SYNTH_PLUGINS
#include <Audio.h>
#include "plugin_api.h"

// the compiled-in plugins
uint8_t plugin_count(void);
const mdt_plugin_desc* plugin_get(uint8_t index);  // NULL: no such plugin
int8_t plugin_find(const char* name);              // -1: none of that name

struct plugin_slot_t {
  const mdt_plugin_desc* desc;  // NULL: empty
  void* inst;                   // what create() returned
  void* mem;                    // its memory (extmem_malloc(), inst: aligned in it)
  float* const* const* scratch; // the voice parts' scratch[p][c] (plugin_api.h), NULL: no parts
  void* scratch_mem;            // its memory (malloc(): RAM2 on the Teensy)
  uint16_t scratch_stride;      // floats from one channel to the next (the block, the extra frames, a guard)
  void* fast_mem;               // the plugin's fast block (API 4, malloc(): RAM2 on the Teensy), NULL: none
  bool bg_sync;                 // background() right after each call (test aid "plugin bg"), else from loop()
  int8_t index;                 // in the registry, -1: empty
  uint8_t midi_channel;         // 1..16, MIDI_CHANNEL_OMNI, MIDI_CHANNEL_OFF
  uint8_t volume;               // 0..100 (the mixer page)
  uint8_t reverb_send;          // 0..100
  uint8_t delay_send[2];        // 0..100
  uint8_t pan;                  // PANORAMA_MIN..PANORAMA_MAX (PANORAMA_DEFAULT: centre), a balance
};
extern plugin_slot_t plugin_slot[NUM_PLUGIN_SLOTS];
extern char plugin_message[40];  // why the last selection failed ("" none)

extern uint8_t plugin_page_slot;  // the slot the Synth Plugins page shows

// a slot's audio: calls the plugin's render(), or its voice parts (begin,
// the parts, mix); nothing transmitted (silence) while empty or while the
// plugin reports silence. Outputs 0, 1: left, right; 2: the mono sum
// (L + R) / 2, only while set_mono() (a strip with a mono delay input,
// mixer_strips.h)
class AudioPluginSlot : public AudioStream {
public:
  AudioPluginSlot() : AudioStream(0, NULL) {}
  void update(void) override;
  // update() in three steps: begin_parts() returns k, then update_part(p)
  // for each p < k (in any order, on any core: the parts touch only their
  // voice and scratch), then join_parts() (the mix, the transmits). k = 0:
  // nothing to split (render(), silence, an empty slot), join_parts() alone
  // finishes the block. On the Teensy update() runs them in order; a port
  // may spread the parts over its audio threads (port/PER_VOICE_PLAN.md)
  uint8_t begin_parts(void);
  void update_part(uint8_t p);
  void join_parts(void);
  bool parts_reversed(void) { return split_mode_ == SPLIT_REVERSE; }  // the parts k-1..0 (test aid)
  // the voice parts (test aid "plugin split"): ON as the plugin offers
  // them; OFF: render() instead (a plugin that has one); REVERSE: the parts
  // in reverse order (the same output)
  enum split_mode : uint8_t { SPLIT_ON,
                              SPLIT_OFF,
                              SPLIT_REVERSE };
  void set_split(split_mode mode);
  split_mode split(void) const { return split_mode_; }
  // test aid "plugin slow": each part busy-waits this long per block (a
  // heavier plugin on a fast machine; the output unchanged)
  void set_slow(uint16_t us);
  uint16_t slow(void) const { return slow_us_; }
  uint8_t parts(void) const { return parts_; }               // the last block's k
  uint32_t guard_hits(void) const { return guard_hits_; }  // scratch overruns seen
  uint32_t silent_blocks(void) const { return silent_blocks_; }  // blocks the plugin reported silent
  void set_mono(bool on) { mono = on; }
  // the left output since the last read (test aid): the peak (0..1) and the
  // brightness (the energy of the sample differences over the signal's)
  void read_stats(float* peak, float* bright);
private:
  float stat_peak = 0, stat_diff = 0, stat_energy = 0;
  int16_t last = 0;
  volatile bool mono = false;
  // the block between begin_parts() and join_parts()
  audio_block_t* out_left = NULL;
  audio_block_t* out_right = NULL;
  uint8_t parts_ = 0;
  bool mixing = false;  // the block comes from the parts (else render() wrote it)
  volatile split_mode split_mode_ = SPLIT_ON;
  volatile uint16_t slow_us_ = 0;
  uint32_t guard_hits_ = 0;
  uint32_t silent_blocks_ = 0;
};
extern AudioPluginSlot plugin_audio[NUM_PLUGIN_SLOTS];
extern AudioAnalyzePeak plugin_peak[NUM_PLUGIN_SLOTS][2];  // the mixer page's meters

// the UI thread: switches the slot's plugin (index -1: none) with its
// parameters at their defaults. false: refused (plugin_message says why)
bool plugin_select(uint8_t slot, int8_t index);
void plugin_set_param(uint8_t slot, uint8_t param, int16_t value);  // clamped to the range
int16_t plugin_get_param(uint8_t slot, uint8_t param);
int16_t plugin_find_param(uint8_t slot, const char* name);           // -1: none
// the plugin's status line (API 6: "MISSING: ...", "loading"), "" none
const char* plugin_status(uint8_t slot);
// a value as text: its name (values), else the number and unit
void plugin_param_text(uint8_t slot, uint8_t param, int16_t value, char* text, size_t size);

// MIDI to a slot (handleNoteOn, handleNoteOff, handleControlChange ask
// plugin_on_channel() through midi_for(MIDI_INST_PLUGIN + slot, ...))
bool plugin_on_channel(uint8_t slot, uint8_t channel);  // the slot holds a plugin and listens on channel
void plugin_note(uint8_t slot, uint8_t note, uint8_t velocity);  // velocity 0: off
void plugin_control(uint8_t slot, uint8_t cc, uint8_t value);
// API 5: the slot's pitch bend (-8192..8191) and channel pressure (0..127),
// from handlePitchBend / handleAfterTouch (nothing for older plugins)
void plugin_pitch_bend(uint8_t slot, int16_t bend);
void plugin_pressure(uint8_t slot, uint8_t value);
void plugin_notes_off(uint8_t slot);

// the mixer and the sends (volume_transform() curve as the synthesized drums)
void plugin_update_volume(void);
void plugin_update_sends(void);
void plugins_setup(void);  // setup(): the audio connections, then plugins_reset()
void plugins_reset(void);  // all slots empty, the defaults (a performance without plugins.json)
void plugins_loop(void);   // loop(): the plugins' background work (API 4)

// test aid of the ports' control command "plugin"
void plugins_command(const char* args, char* reply, size_t size);
#endif

#endif
