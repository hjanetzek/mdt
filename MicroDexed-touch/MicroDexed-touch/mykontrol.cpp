/*
   MicroDexed-touch

   My Kontrol keyboards as MDT's controller, see mykontrol.h.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#include "config.h"

#ifdef MY_KONTROL

#include <Arduino.h>
#include <Audio.h>
#include <USBHost_t36.h>
#include <SD.h>
#include "UI.h"
#include "sequencer.h"
#include "sequencer/unified_seq_engine.h"   // useq_track_dest()
#include "sequencer/unified_seq_store.h"    // useqStore
#include "sequencer/unified_seq_ui.h"       // useqSel
#include "sequencer/unified_seq_record.h"   // useqRecorder
#include "LCDMenuLib2.h"
#include "microsynth.h"
#include "braids.h"
#include "midi_devices.h"
#include "virtual_input.h"
#include "mykontrol_protocol.h"
#include "mykontrol.h"

extern LCDMenuLib2 LCDML;
extern sequencer_t seq;
extern config_t configuration;
extern uint8_t selected_instance_id;
extern uint8_t microsynth_selected_instance;
extern microsynth_t microsynth[NUM_MICROSYNTH];
extern braids_t braids_osc;
extern uint8_t drum_midi_channel;
extern MIDIDevice* midi_usb_devices[MAX_USB_MIDI_DEVICES];
extern void handleStart(void);
extern void handleStop(void);
extern void handleControlChange_MIDI_DEVICE_USB_HOST(byte inChannel, byte inData1, byte inData2);
extern void reset_live_modifiers();
extern bool load_sd_voice(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);
extern char g_voice_name[NUM_DEXED][VOICE_NAME_LEN];
extern bool load_sd_microsynth_json(uint8_t ms, uint8_t instance_id);
extern bool load_sd_braids_json(uint8_t number, uint8_t braidsmode);
extern bool get_sd_braids_name(uint8_t number, uint8_t mode);
extern bool check_sd_braids_patch_exists(uint8_t number);
extern void get_sd_performance_name_json(uint8_t number);
extern void update_selective_values_microsynth();
extern void update_selective_values_braids();
extern bool generic_full_draw_required;
extern uint8_t braids_presetno;
extern bool load_sd_epiano_json(uint8_t number);
extern bool load_sd_drumsettings_json(uint8_t number);
extern bool load_sd_drummappings_json(uint8_t number);
#ifdef COMPILE_FOR_PSRAM
extern bool load_sd_samples_json(uint8_t number);
#endif
extern void update_selective_values_epiano();
extern void UI_update_instance_icons();
extern uint8_t activeSample;
extern multisample_t msp[NUM_MULTISAMPLES];
extern trio_t trio_osc[NUM_TRIO_INST];
extern analog_t analog_osc[NUM_ANALOG_INST];
extern uint8_t slices_midi_channel;
extern uint8_t synth_drums_midi_channel;
extern uint8_t as_inst;
#ifdef GRANULAR
#include "granular.h"
extern granular_params_t granular_params;
#endif
extern void UI_func_synth_drums(uint8_t param);
extern const char* as_preset_step(uint8_t inst, bool trio, int dir); // UI.cpp
extern bool synth_drums_kit_step(int8_t dir, char* name, size_t size); // synth_drums_page.h
#ifdef LXR_DRUMS
#include "lxr_drums/lxrdrums.h"   // the LXR Drums' note voice: channel, page, kit steps
#include "plugins/plugins.h"       // the synth plugin slots: channel, page
#endif

typedef MyKontrolProtocol MK;

static const uint8_t DAW_CABLE = 1;
static const unsigned MODE_FOLLOW = MK::ModeInstrument;
static const unsigned MODE_CHANNEL = MK::ModeHost;
static const unsigned KNOBS = 8;
static const uint32_t SCAN_MS = 200;
static const uint32_t TARGET_MS = 50;

static const struct
{
  uint8_t cc;
  uint8_t initial;
  bool bipolar;
  const char* name;
} KNOB_MAP[KNOBS] = {
  { 7, 100, false, "Volume" },
  { 10, 64, true, "Pan" },
  { 91, 0, false, "Reverb" },
  { 93, 0, false, "Chorus" },
  { 107, 0, false, "Delay" },
  { 104, 127, false, "Cutoff" },
  { 103, 0, false, "Resonance" },
  { 1, 0, false, "Modulation" }
};

// buttons that MDT uses (lit dim)
static const uint8_t MAPPED[] = { MK::ControlUndo, MK::ControlBrowser, MK::ControlLoop,
                                  MK::ControlQuantize, MK::ControlIdeas, MK::ControlMetro,
                                  MK::ControlStop, MK::ControlPresetUp, MK::ControlPresetDown };

static MK host("MicroDexed-touch", VERSION);

static int8_t keyboard = -1;  // index in midi_usb_devices, -1: none
static uint32_t next_scan_ms;

static uint8_t channel_view = 1;  // Channel view: 1..16
static uint8_t out_channel = 1;   // routed channel 1..16
static char target_name[24] = "DX1";
static bool have_target;          // from a page, not the default
static char follow_name[24] = "DX1"; // Instrument view: the instrument
static uint8_t follow_channel = 1;   //   followed last
static uint32_t next_target_ms;
static uint8_t shown_channel;     // of the page sent, 0: none
static char shown_name[24];

static uint8_t note_channel[128]; // channel of each sounding note
static uint8_t knob_value[16][KNOBS]; // per channel
static bool knobs_initialized;

static bool was_running;
static bool was_recording;
static int shown_tempo = -1;

// ---- MDT: instruments, presets, pages ----

// the kind of instrument follow_target() found last
enum { TargetDexed, TargetMicrosynth, TargetBraids, TargetEPiano, TargetDrums, TargetMultisample,
       TargetSlices, TargetGranular, TargetTrio, TargetAnalog, TargetSynthDrums, TargetLxrDrums, TargetPlugin, TargetOther };
static int target_kind = TargetDexed;
static uint8_t target_instance; // of a Dexed, microsynth, multisample, trio or analog target

// 0xff: no page open (the menu), or a function that is not in this build's
// menu; never a match
FLASHMEM static bool is_page(LCDML_FuncPtr_pu8 func)
{
  const uint8_t id = LCDML.FUNC_getID();
  return id != 0xff && id == LCDML.OTHER_getIDFromFunction(func);
}

// an instrument the keyboard can follow, by its unified sequencer
// destination (UseqInstrument): its kind, instance, short name and MIDI
// channel (0 = omni, 17 = off); false: none (MIDI outputs, CV)
struct target_t
{
  int kind;
  uint8_t instance;
  const char* name;
  uint8_t channel;
};

FLASHMEM static bool dest_target(uint8_t dest, target_t* t)
{
  static const char* const dexed_names[] = { "DX1", "DX2", "DX3", "DX4" };
  switch (dest) {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
    if (dest - USEQ_INS_DX1 >= NUM_DEXED)
      return false;
    *t = { TargetDexed, (uint8_t)(dest - USEQ_INS_DX1), dexed_names[dest - USEQ_INS_DX1],
           configuration.dexed[dest - USEQ_INS_DX1].midi_channel };
    return true;
  case USEQ_INS_MSYNTH1: case USEQ_INS_MSYNTH2:
    *t = { TargetMicrosynth, (uint8_t)(dest - USEQ_INS_MSYNTH1), dest == USEQ_INS_MSYNTH2 ? "MS2" : "MS1",
           microsynth[dest - USEQ_INS_MSYNTH1].midi_channel };
    return true;
  case USEQ_INS_BRAIDS: *t = { TargetBraids, 0, "BRAIDS", braids_osc.midi_channel }; return true;
  case USEQ_INS_EPIANO: *t = { TargetEPiano, 0, "EPIANO", configuration.epiano.midi_channel }; return true;
  case USEQ_INS_DRUM: *t = { TargetDrums, 0, "DRUMS", drum_midi_channel }; return true;
  case USEQ_INS_MSP1: case USEQ_INS_MSP2:
    *t = { TargetMultisample, (uint8_t)(dest - USEQ_INS_MSP1), dest == USEQ_INS_MSP2 ? "MSP2" : "MSP1",
           msp[dest - USEQ_INS_MSP1].midi_channel };
    return true;
  case USEQ_INS_SLICES: *t = { TargetSlices, 0, "SLICES", slices_midi_channel }; return true;
#ifdef GRANULAR
  case USEQ_INS_GRANULAR: *t = { TargetGranular, 0, "GRANULAR", granular_params.midi_channel }; return true;
#endif
  case USEQ_INS_TRIO: case USEQ_INS_TRIO2: {
    const uint8_t i = dest == USEQ_INS_TRIO2 ? 1 : 0;
    *t = { TargetTrio, i, i ? "TRIO2" : "TRIO1", trio_osc[i].midi_channel };
    return true;
  }
  case USEQ_INS_ANALOG: case USEQ_INS_ANALOG2: {
    const uint8_t i = dest == USEQ_INS_ANALOG2 ? 1 : 0;
    *t = { TargetAnalog, i, i ? "ANALOG2" : "ANALOG1", analog_osc[i].midi_channel };
    return true;
  }
  case USEQ_INS_SYNTHDRUMS: *t = { TargetSynthDrums, 0, "SYNTHDRUMS", synth_drums_midi_channel }; return true;
#ifdef LXR_DRUMS
  case USEQ_INS_LXRDRUMS: *t = { TargetLxrDrums, 0, "LXR", lxrdrums_note_midi_channel }; return true;
#endif
  default:
#ifdef SYNTH_PLUGINS
    if (useq_ins_plugin_slot(dest) >= 0) { // a synth plugin slot: the plugin's name
      static const char* const slot_names[] = { "PLUGIN1", "PLUGIN2" };
      const uint8_t slot = useq_ins_plugin_slot(dest);
      const plugin_slot_t& ps = plugin_slot[slot];
      *t = { TargetPlugin, slot, ps.desc ? ps.desc->name : slot_names[slot & 1], ps.midi_channel };
      return true;
    }
#endif
    return false;
  }
}

// the destination the current page edits, like the on-screen keyboard's
// preselection (virtual_keyboard_smart_preselect_mode); the sequencer page:
// the selected track's; -1: none
FLASHMEM static int page_dest(void)
{
  if (is_page(UI_func_voice_select))
    return USEQ_INS_DX1 + selected_instance_id;
  if (is_page(UI_func_microsynth))
    return USEQ_INS_MSYNTH1 + microsynth_selected_instance;
  if (is_page(UI_func_braids))
    return USEQ_INS_BRAIDS;
  if (is_page(UI_func_epiano))
    return USEQ_INS_EPIANO;
  if (is_page(UI_func_drums))
    return USEQ_INS_DRUM;
  if (is_page(UI_func_MultiSamplePlay))
    return seq.active_multisample < NUM_MULTISAMPLES ? USEQ_INS_MSP1 + seq.active_multisample : USEQ_INS_MSP1;
  if (is_page(UI_func_slice_editor))
    return USEQ_INS_SLICES;
#ifdef GRANULAR
  if (is_page(UI_func_granular))
    return USEQ_INS_GRANULAR;
#endif
  if (is_page(UI_func_analog_synths)) {
    // the page shows ANALOG and TRIO of one instance: the one followed if it
    // is on the page (e.g. a TRIO track's), else ANALOG
    if (target_kind == TargetTrio && target_instance == as_inst)
      return as_inst ? USEQ_INS_TRIO2 : USEQ_INS_TRIO;
    return as_inst ? USEQ_INS_ANALOG2 : USEQ_INS_ANALOG;
  }
  if (is_page(UI_func_synth_drums))
    return USEQ_INS_SYNTHDRUMS;
#ifdef LXR_DRUMS
  if (is_page(UI_func_lxr_drums))
    return USEQ_INS_LXRDRUMS;
#endif
#ifdef SYNTH_PLUGINS
  if (is_page(UI_func_plugins))
    return USEQ_INS_PLUGIN + plugin_page_slot;
#endif
  if (is_page(UI_func_unified_sequencer)) // all tabs: the selected track's instrument
    return useq_track_dest(useqStore.track(useqSel.track));
  return -1;
}

// The instrument the current page edits: its MIDI channel (0 = omni,
// 17 = off) and a short name; -1 if the page edits none (or a MIDI output).
FLASHMEM static int follow_target(const char** name)
{
  const int dest = page_dest();
  target_t t;
  if (dest < 0 || !dest_target(dest, &t))
    return -1;
  target_kind = t.kind;
  target_instance = t.instance;
  *name = t.name;
  return t.channel;
}

// the target before any instrument page was shown: Dexed instance 1, as
// follow_target() reports it on the voice select page
FLASHMEM static int default_target(const char** name)
{
  target_kind = TargetDexed;
  target_instance = 0;
  *name = "DX1";
  return configuration.dexed[0].midi_channel;
}

// redraw an instrument page that is open, after its settings or selected
// instance changed (jumping to the open page does nothing)
FLASHMEM static void redraw_page(void)
{
  if (is_page(UI_func_voice_select)) {
    print_voice_settings_in_dexed_voice_select(true, true);
    UI_update_instance_icons();
    printLiveModButtons();
    drawVoiceNameButton();
  } else if (is_page(UI_func_microsynth) || is_page(UI_func_braids) || is_page(UI_func_epiano)) {
    generic_full_draw_required = true;
    if (is_page(UI_func_microsynth))
      update_selective_values_microsynth();
    else if (is_page(UI_func_braids))
      update_selective_values_braids();
    else
      update_selective_values_epiano();
    generic_full_draw_required = false;
  } else if (is_page(UI_func_drums)) {
    const uint8_t sample = activeSample;
    activeSample = sample ? 0 : 1; // selectSample() redraws on a change
    selectSample(sample);
  }
}

// does /PERFORMANCE/n/<name>.json exist
FLASHMEM static bool performance_file_exists(int n, const char* name)
{
  char filename[64];
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, n, name);
  return SD.exists(filename);
}

// next performance slot from *slot in direction dir that has the file, -1 if none
FLASHMEM static int next_performance_with(int* slot, int dir, const char* name)
{
  int n = *slot < 0 ? (dir > 0 ? -1 : 0) : *slot;
  for (int i = 0; i < 100; i++) {
    n = (n + dir + 100) % 100;
    if (performance_file_exists(n, name)) {
      *slot = n;
      return n;
    }
  }
  return -1;
}

FLASHMEM static const char* performance_label(int n)
{
  static char label[48];
  get_sd_performance_name_json(n);
  snprintf(label, sizeof(label), "P%02d %s", n, seq.name_temp);
  return label;
}

// next (dir 1) or previous (-1) voice of the Dexed instance followed, across
// banks like the voice select page
FLASHMEM static int dexed_step(int dir, const char** name)
{
  const uint8_t instance = target_instance < NUM_DEXED ? target_instance : 0;
  auto& dexed = configuration.dexed[instance];
  int voice = dexed.voice + dir;
  int bank = dexed.bank;
  if (voice < 0) {
    if (bank == 0)
      return 0;
    bank--;
    voice = MAX_VOICES - 1;
  } else if (voice >= MAX_VOICES) {
    if (bank + 1 >= MAX_BANKS)
      return 0;
    bank++;
    voice = 0;
  }
  dexed.bank = bank;
  dexed.voice = voice;
  load_sd_voice(dexed.pool, dexed.bank, dexed.voice, instance);
  reset_live_modifiers();
  redraw_page();
  *name = g_voice_name[instance];
  return 1;
}

// the next existing braids preset (/BRAIDS/pbNN.json)
FLASHMEM static int braids_step(int dir, const char** name)
{
  int n = braids_presetno;
  for (int i = 0; i < 100; i++) {
    n = (n + dir + 100) % 100;
    if (check_sd_braids_patch_exists(n)) {
      braids_presetno = n;
      load_sd_braids_json(n, 1);
      get_sd_braids_name(n, 0);
      redraw_page();
      *name = braids_osc.name;
      return 1;
    }
  }
  return 0;
}

// microsynth has no presets of its own: its settings from the next
// performance that has them (/PERFORMANCE/N/msynthI.json); the MIDI channel
// stays
FLASHMEM static int microsynth_step(int dir, const char** name)
{
  static int slot[NUM_MICROSYNTH] = { -1, -1 };
  const uint8_t instance = target_instance < NUM_MICROSYNTH ? target_instance : 0;
  char file[16];
  snprintf(file, sizeof(file), "%s%d", MICROSYNTH_CONFIG_NAME, instance + 1);
  const int n = next_performance_with(&slot[instance], dir, file);
  if (n < 0)
    return 0;
  const uint8_t channel = microsynth[instance].midi_channel;
  load_sd_microsynth_json(n, instance);
  microsynth[instance].midi_channel = channel;
  redraw_page();
  *name = performance_label(n);
  return 1;
}

// epiano: its settings from the next performance that has them; the MIDI
// channel stays
FLASHMEM static int epiano_step(int dir, const char** name)
{
  static int slot = -1;
  const int n = next_performance_with(&slot, dir, EPIANO_CONFIG_NAME);
  if (n < 0)
    return 0;
  const uint8_t channel = configuration.epiano.midi_channel;
  load_sd_epiano_json(n);
  configuration.epiano.midi_channel = channel;
  redraw_page();
  *name = performance_label(n);
  return 1;
}

// drum kit: custom samples (PSRAM builds), drum settings and note mapping of the next
// performance that has drum settings (loading samples takes a moment)
FLASHMEM static int drums_step(int dir, const char** name)
{
  static int slot = -1;
  const int n = next_performance_with(&slot, dir, DRUMS_CONFIG_NAME);
  if (n < 0)
    return 0;
#ifdef COMPILE_FOR_PSRAM // custom samples
  if (performance_file_exists(n, SAMPLES_CONFIG_NAME))
    load_sd_samples_json(n);
#endif
  load_sd_drumsettings_json(n);
  if (performance_file_exists(n, DRUMS_MAPPING_NAME))
    load_sd_drummappings_json(n);
  redraw_page();
  *name = performance_label(n);
  return 1;
}

// next (dir 1) or previous (-1) preset of the instrument follow_target()
// found last; its name in *name. 0 if not possible.
FLASHMEM static int preset_step(int dir, const char** name)
{
  switch (target_kind) {
  case TargetDexed:      return dexed_step(dir, name);
  case TargetMicrosynth: return microsynth_step(dir, name);
  case TargetBraids:     return braids_step(dir, name);
  case TargetEPiano:     return epiano_step(dir, name);
  case TargetDrums:      return drums_step(dir, name);
  case TargetTrio:
  case TargetAnalog:     return (*name = as_preset_step(target_instance, target_kind == TargetTrio, dir)) != nullptr;
  case TargetSynthDrums: {
    static char kit[24];
    *name = kit;
    return synth_drums_kit_step(dir, kit, sizeof kit);
  }
#ifdef LXR_DRUMS
  case TargetLxrDrums: {
    static char kit[24];
    *name = kit;
    return lxrdrums_kit_step(dir, kit, sizeof kit);
  }
#endif
  default:               return 0; // multisample, slices, granular: no presets of their own
  }
}

// The page of an instrument on MIDI channel 1..16 (exact match, omni
// instruments only if none matches); repeated calls for the same channel
// cycle through all of them. Selects the instance (Dexed, microsynth,
// multisample, trio / analog) and returns the page's LCDML id and the
// instrument's name; -2 if the page is open already (it is redrawn), -1 if
// there is no instrument.
FLASHMEM static int instrument_page(int channel, const char** name)
{
  static const uint8_t DESTS[] = {
    USEQ_INS_DX1, USEQ_INS_DX2, USEQ_INS_DX3, USEQ_INS_DX4, USEQ_INS_MSYNTH1, USEQ_INS_MSYNTH2,
    USEQ_INS_BRAIDS, USEQ_INS_EPIANO, USEQ_INS_DRUM, USEQ_INS_MSP1, USEQ_INS_MSP2, USEQ_INS_SLICES,
    USEQ_INS_GRANULAR, USEQ_INS_TRIO, USEQ_INS_TRIO2, USEQ_INS_ANALOG, USEQ_INS_ANALOG2, USEQ_INS_SYNTHDRUMS,
#ifdef LXR_DRUMS
    USEQ_INS_LXRDRUMS,
#endif
  };
  const unsigned COUNT = sizeof DESTS / sizeof DESTS[0];
  uint8_t matches[COUNT];
  int nmatches = 0;
  target_t t;
  for (int pass = 0; pass < 2 && nmatches == 0; pass++)
    for (unsigned i = 0; i < COUNT; i++)
      if (dest_target(DESTS[i], &t) && t.channel == (pass == 0 ? channel : MIDI_CHANNEL_OMNI))
        matches[nmatches++] = DESTS[i];
  if (nmatches == 0)
    return -1;

  static int last_channel = -1;
  static int next = 0;
  if (channel != last_channel)
    next = 0;
  last_channel = channel;
  const uint8_t found = matches[next++ % nmatches];

  dest_target(found, &t);
  if (t.kind == TargetTrio || t.kind == TargetAnalog) { // the page's instance: the one followed
    target_kind = t.kind;
    target_instance = t.instance;
  }
  const LCDML_FuncPtr_pu8 page = virtual_input_instrument_page(found); // selects the instance
  *name = t.name;
  if (is_page(page)) {
    redraw_page(); // already open: show the selected instance
    return -2;
  }
  return LCDML.OTHER_getIDFromFunction(page);
}

FLASHMEM static bool is_recording(void)
{
  return useqRecorder.armed();
}

// ---- the keyboard ----

FLASHMEM static bool is_follow(void)
{
  return host.get_mode() != MODE_CHANNEL;
}

FLASHMEM static void send_handler(const uint8_t* data, unsigned length, void* param)
{
  // the protocol's messages are framed (F0 .. F7): sent without the frame,
  // the driver adds it (send_sysex_add_term_bytes(), which MDT links anyway;
  // its has_term variant would cost the Teensy RAM1)
  if (keyboard >= 0 && *midi_usb_devices[keyboard] && length >= 2)
    midi_usb_devices[keyboard]->sendSysEx(length - 2, data + 1, false, DAW_CABLE);
}

FLASHMEM static void update_target(void)
{
  if (!is_follow()) {
    out_channel = channel_view;
    snprintf(target_name, sizeof target_name, "Channel %u", channel_view);
    return;
  }

  const char* name = nullptr;
  int channel = follow_target(&name);
  if (channel < 0) {
    if (have_target) {
      // the page edits no instrument: keep the instrument followed last
      // (also after the Channel view)
      strcpy(target_name, follow_name);
      out_channel = follow_channel;
      return;
    }
    channel = default_target(&name); // none yet: DX1 (its channel may still be loaded)
  } else
    have_target = true;

  if (channel >= 1 && channel <= 16) {
    out_channel = channel;
    snprintf(target_name, sizeof target_name, "%s", name);
  } else if (channel == 0) { // omni
    out_channel = 1;
    snprintf(target_name, sizeof target_name, "%s (omni)", name);
  } else
    snprintf(target_name, sizeof target_name, "%s (off)", name);

  strcpy(follow_name, target_name);
  follow_channel = out_channel;
}

FLASHMEM static void send_knob_value(unsigned knob)
{
  const unsigned value = knob_value[out_channel - 1][knob];
  char text[8];
  if (KNOB_MAP[knob].bipolar)
    snprintf(text, sizeof text, "%d", (int)value - 64);
  else
    snprintf(text, sizeof text, "%u", value);
  host.send_value(knob, value * 16383 / 127, text);
}

FLASHMEM static void send_page(void)
{
  char subtitle[24];
  snprintf(subtitle, sizeof subtitle, "MIDI channel %u", out_channel);
  host.send_page(host.get_mode(), target_name, subtitle);

  for (unsigned i = 0; i < KNOBS; i++) {
    host.send_slot(i, MK::SlotContinuous, KNOB_MAP[i].name, KNOB_MAP[i].bipolar);
    send_knob_value(i);
  }

  shown_channel = out_channel;
  strcpy(shown_name, target_name);
}

FLASHMEM static void send_lights(void)
{
  for (uint8_t control : MAPPED)
    host.send_light(control, MK::LightDim);

  host.send_light(MK::ControlPlay, was_running ? MK::LightOn : MK::LightDim);
  host.send_light(MK::ControlRec, was_recording ? MK::LightOn : MK::LightDim);
}

FLASHMEM static void send_full_state(void)
{
  static const uint8_t ids[] = { MODE_FOLLOW, MODE_CHANNEL };
  static const uint8_t flags[] = { 1, 1 };
  static const char* const names[] = { "Instrument", "Channel" };
  host.send_modes(2, ids, flags, names); // answered by VIEW -> send_page()

  update_target();
  send_page();

  was_running = seq_any_running();
  was_recording = is_recording();
  shown_tempo = (int)(seq_current_bpm() + 0.5f);
  host.send_transport(was_running, was_recording, shown_tempo * 10);
  send_lights();
}

FLASHMEM static void handle_button(unsigned control)
{
  switch (control) {
  case MK::ControlPlay:
    if (!seq_any_running())
      handleStart();
    else
      handleStop();
    break;
  case MK::ControlStop:
    if (seq_any_running())
      handleStop();
    break;

  case MK::ControlUndo:     virtual_input_jump_root(); break;
  // the unified sequencer's tabs: PATT (pattern editor), SONG, LIVE (live
  // sequencer), Shift + M: LIVE in its mute matrix (MTX)
  case MK::ControlLoop:     virtual_input_jump_sequencer(2); break;
  case MK::ControlQuantize: virtual_input_jump_sequencer(0); break;
  case MK::ControlIdeas:    virtual_input_jump_sequencer(3); break;
  case MK::ControlMetro:    virtual_input_jump_func(UI_func_mixer); break;
  case MK::ControlMute:     virtual_input_jump_live(1); break; // Shift + M
  case MK::ControlRec: // arm / disarm recording, as the sequencer page's REC
    useqRecorder.setArmed(!useqRecorder.armed());
    useq_ui_message(useqRecorder.armed() ? "REC ARMED" : "REC OFF");
    break;

  case MK::ControlBrowser: { // the page of the instrument on the routed channel
    const char* name = "no instrument";
    const int id = instrument_page(out_channel, &name);
    if (id >= 0)
      virtual_input_jump_id(id); // -2: the page is open and was redrawn
    char title[16];
    snprintf(title, sizeof title, "Channel %u", out_channel);
    host.send_notify(title, name);
  } break;

  case MK::ControlPresetUp:
  case MK::ControlPresetDown:
    if (!is_follow()) {
      const int step = control == MK::ControlPresetUp ? 1 : 15;
      channel_view = (channel_view - 1 + step) % 16 + 1;
      update_target();
      send_page();
    } else {
      const char* name;
      if (preset_step(control == MK::ControlPresetUp ? -1 : 1, &name))
        host.send_notify(target_name, name);
    }
    break;

  case MK::Control4DPush:  virtual_input_push(ENC_R); break;
  case MK::Control4DLeft:  virtual_input_push(ENC_L); break; // back
  case MK::Control4DRight: virtual_input_push(ENC_R); break;
  case MK::Control4DUp:    virtual_input_turn(ENC_L, 1); break;
  case MK::Control4DDown:  virtual_input_turn(ENC_L, -1); break;

  default:
    break;
  }
}

FLASHMEM static void handle_knob(unsigned knob, int steps)
{
  if (knob >= KNOBS)
    return;

  uint8_t& stored = knob_value[out_channel - 1][knob];
  int value = stored + steps;
  value = value < 0 ? 0 : (value > 127 ? 127 : value);
  if (value == stored)
    return;

  stored = value;
  // to MDT as if it came from the keyboard's Keys cable
  handleControlChange_MIDI_DEVICE_USB_HOST(out_channel, KNOB_MAP[knob].cc, value);
  send_knob_value(knob);
}

FLASHMEM static bool from_keyboard(void)
{
  return keyboard >= 0 && usb_midi_current == keyboard;
}

FLASHMEM bool mykontrol_filter(uint8_t type, uint8_t* channel, uint8_t data1, uint8_t data2)
{
  if (!from_keyboard())
    return true;

  if (midi_usb_devices[keyboard]->getCable() == DAW_CABLE) { // the protocol
    host.on_channel_message(type | ((*channel - 1) & 0x0F), data1, data2);
    return false;
  }

  uint8_t ch = out_channel;
  switch (type) {
  case midi::NoteOn:
    note_channel[data1 & 0x7F] = ch;
    break;
  case midi::NoteOff:
  case midi::AfterTouchPoly:
    ch = note_channel[data1 & 0x7F];
    break;
  default:
    break;
  }
  if (ch >= 1 && ch <= 16)
    *channel = ch;
  return true;
}

FLASHMEM bool mykontrol_sysex(const uint8_t* data, unsigned length)
{
  if (!from_keyboard() || midi_usb_devices[keyboard]->getCable() != DAW_CABLE)
    return false;

  host.on_sysex(data, length);
  return true;
}

FLASHMEM static void scan(void)
{
  int8_t found = -1;
  for (int i = 0; i < MAX_USB_MIDI_DEVICES && found < 0; i++) {
    MIDIDevice* device = midi_usb_devices[i];
    const uint8_t* product = *device ? device->product() : nullptr;
    if (product && strstr((const char*)product, "My Kontrol"))
      found = i;
  }
  if (found != keyboard) {
    host.reset();
    keyboard = found;
#ifdef DEBUG
    LOG.printf("My Kontrol keyboard %s\n", found >= 0 ? "attached" : "detached");
#endif
  }
}

FLASHMEM void mykontrol_loop(void)
{
  const uint32_t now = millis();

  if (!knobs_initialized) {
    for (unsigned channel = 0; channel < 16; channel++)
      for (unsigned i = 0; i < KNOBS; i++)
        knob_value[channel][i] = KNOB_MAP[i].initial;
    host.set_send_handler(send_handler, nullptr);
    knobs_initialized = true;
  }

  if ((int32_t)(now - next_scan_ms) >= 0) {
    next_scan_ms = now + SCAN_MS;
    scan();
  }

  if (keyboard < 0)
    return;

  host.loop();

  MK::Event event;
  while (host.get_event(&event)) {
    switch (event.type) {
    case MK::EventConnected:
    case MK::EventRefresh:
      send_full_state();
      break;

    case MK::EventView:
      update_target();
      send_page();
      break;

    case MK::EventButton:
      if (event.value)
        handle_button(event.control);
      break;

    case MK::EventKnob:
      handle_knob(event.control, event.value);
      break;

    case MK::EventEncoder:
      virtual_input_turn(host.is_shift() ? ENC_L : ENC_R, event.value);
      break;

    default:
      break;
    }
  }

  if (!host.is_connected())
    return;

  if ((int32_t)(now - next_target_ms) >= 0) {
    next_target_ms = now + TARGET_MS;
    update_target();
    if (out_channel != shown_channel || strcmp(target_name, shown_name) != 0)
      send_page();
  }

  const bool running = seq_any_running();
  const bool recording = is_recording();
  const int tempo = (int)(seq_current_bpm() + 0.5f);
  if (running != was_running || recording != was_recording || tempo != shown_tempo) {
    was_running = running;
    was_recording = recording;
    shown_tempo = tempo;
    host.send_transport(running, recording, tempo * 10);
    send_lights();
  }
}

FLASHMEM void mykontrol_bye(void)
{
  if (keyboard >= 0)
    host.bye();
}

FLASHMEM void mykontrol_status(char* text, size_t size)
{
  snprintf(text, size, "mykontrol %s mode=%u out=%u target=%s",
           keyboard < 0 ? "none" : (host.is_connected() ? "connected" : "attached"),
           host.get_mode(), out_channel, target_name);
}

#endif
