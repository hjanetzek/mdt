// Hooks for external controllers in the Circle port (MDT_CIRCLE):
// port/app/mdt/mdtnicontrol.cpp asks which instrument the current page
// edits, starts/stops the sequencer and looks up pages to jump to.
#ifdef MDT_CIRCLE

#include "config.h"
#include "UI.h"
#include "sequencer.h"
#include "sequencer/unified_seq_engine.h"   // useq_track_dest()
#include "sequencer/unified_seq_store.h"    // useqStore
#include "sequencer/unified_seq_ui.h"       // useqSel
#include "sequencer/unified_seq_record.h"   // useqRecorder
#include "MIDI.h"                       // MIDI_CHANNEL_OMNI
#include "LCDMenuLib2.h"
#include "microsynth.h"
#include "braids.h"
#include <SD.h>

extern LCDMenuLib2 LCDML;
extern sequencer_t seq;
extern config_t configuration;
extern uint8_t selected_instance_id;
extern uint8_t microsynth_selected_instance;
extern microsynth_t microsynth[NUM_MICROSYNTH];
extern braids_t braids_osc;
extern uint8_t drum_midi_channel;
extern void handleStart(void);
extern void handleStop(void);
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
extern bool load_sd_samples_json(uint8_t number);
extern void update_selective_values_epiano();
extern void UI_update_instance_icons();
extern uint8_t activeSample;

// the kind of instrument circle_follow_target() found last
enum { TargetDexed, TargetMicrosynth, TargetBraids, TargetEPiano, TargetDrums, TargetOther };
static int target_kind = TargetDexed;

static bool isPage(LCDML_FuncPtr_pu8 func)
{
  return LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(func);
}

// The instrument the current page edits, like the on-screen keyboard's
// preselection (virtual_keyboard_smart_preselect_mode): its MIDI channel
// (0 = omni, 17 = off) and a short name; -1 if the page edits none.
extern "C" int circle_follow_target(const char** name)
{
  const int last_kind = target_kind;
  target_kind = TargetOther;
  if (isPage(UI_func_voice_select)) {
    target_kind = TargetDexed;
    static const char* const names[] = { "DX1", "DX2", "DX3", "DX4" };
    *name = names[selected_instance_id & 3];
    return configuration.dexed[selected_instance_id].midi_channel;
  }
  if (isPage(UI_func_microsynth)) {
    target_kind = TargetMicrosynth;
    *name = microsynth_selected_instance ? "MS2" : "MS1";
    return microsynth[microsynth_selected_instance].midi_channel;
  }
  if (isPage(UI_func_braids)) {
    target_kind = TargetBraids;
    *name = "BRAIDS";
    return braids_osc.midi_channel;
  }
  if (isPage(UI_func_epiano)) {
    target_kind = TargetEPiano;
    *name = "EPIANO";
    return configuration.epiano.midi_channel;
  }
  if (isPage(UI_func_drums)) {
    target_kind = TargetDrums;
    *name = "DRUMS";
    return drum_midi_channel;
  }
  if (isPage(UI_func_unified_sequencer)) {
    // the unified sequencer (all tabs): the instrument of the selected
    // track; other instruments and MIDI outputs: none
    static const char* const dexed_names[] = { "DX1", "DX2", "DX3", "DX4" };
    const uint8_t dest = useq_track_dest(useqStore.track(useqSel.track));
    switch (dest) {
    case USEQ_INS_DRUM:
      target_kind = TargetDrums;
      *name = "DRUMS";
      return drum_midi_channel;
    case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
      target_kind = TargetDexed;
      *name = dexed_names[dest - USEQ_INS_DX1];
      return configuration.dexed[dest - USEQ_INS_DX1].midi_channel;
    case USEQ_INS_MSYNTH1: case USEQ_INS_MSYNTH2:
      target_kind = TargetMicrosynth;
      *name = dest == USEQ_INS_MSYNTH2 ? "MS2" : "MS1";
      return microsynth[dest - USEQ_INS_MSYNTH1].midi_channel;
    case USEQ_INS_BRAIDS:
      target_kind = TargetBraids;
      *name = "BRAIDS";
      return braids_osc.midi_channel;
    case USEQ_INS_EPIANO:
      target_kind = TargetEPiano;
      *name = "EPIANO";
      return configuration.epiano.midi_channel;
    default:
      break;
    }
  }
  target_kind = last_kind;
  return -1;
}

// the target before any instrument page was shown: Dexed instance 1, as
// circle_follow_target() reports it on the voice select page
extern "C" int circle_default_target(const char** name)
{
  target_kind = TargetDexed;
  *name = "DX1";
  return configuration.dexed[0].midi_channel;
}

// redraw an instrument page that is open, after its settings or selected
// instance changed (jumping to the open page does nothing)
static void redraw_page(void)
{
  if (isPage(UI_func_voice_select)) {
    print_voice_settings_in_dexed_voice_select(true, true);
    UI_update_instance_icons();
    printLiveModButtons();
    drawVoiceNameButton();
  } else if (isPage(UI_func_microsynth) || isPage(UI_func_braids) || isPage(UI_func_epiano)) {
    generic_full_draw_required = true;
    if (isPage(UI_func_microsynth))
      update_selective_values_microsynth();
    else if (isPage(UI_func_braids))
      update_selective_values_braids();
    else
      update_selective_values_epiano();
    generic_full_draw_required = false;
  } else if (isPage(UI_func_drums)) {
    const uint8_t sample = activeSample;
    activeSample = sample ? 0 : 1;       // selectSample() redraws on a change
    selectSample(sample);
  }
}

// does /PERFORMANCE/n/<name>.json exist
static bool performance_file_exists(int n, const char* name)
{
  char filename[64];
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, n, name);
  AudioNoInterrupts();
  const bool exists = SD.exists(filename);
  AudioInterrupts();
  return exists;
}

// next performance slot from *slot in direction dir that has the file, -1 if none
static int next_performance_with(int* slot, int dir, const char* name)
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

static const char* performance_label(int n)
{
  static char label[48];
  get_sd_performance_name_json(n);
  snprintf(label, sizeof(label), "P%02d %s", n, seq.name_temp);
  return label;
}

// next (dir 1) or previous (-1) voice of the selected Dexed instance, across
// banks like the voice select page
static int dexed_step(int dir, const char** name)
{
  auto& dexed = configuration.dexed[selected_instance_id];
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
  load_sd_voice(dexed.pool, dexed.bank, dexed.voice, selected_instance_id);
  reset_live_modifiers();
  redraw_page();
  *name = g_voice_name[selected_instance_id];
  return 1;
}

// the next existing braids preset (/BRAIDS/pbNN.json)
static int braids_step(int dir, const char** name)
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
static int microsynth_step(int dir, const char** name)
{
  static int slot[NUM_MICROSYNTH] = { -1, -1 };
  const uint8_t instance = microsynth_selected_instance;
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
static int epiano_step(int dir, const char** name)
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

// drum kit: custom samples, drum settings and note mapping of the next
// performance that has drum settings (loading samples takes a moment)
static int drums_step(int dir, const char** name)
{
  static int slot = -1;
  const int n = next_performance_with(&slot, dir, DRUMS_CONFIG_NAME);
  if (n < 0)
    return 0;
  if (performance_file_exists(n, SAMPLES_CONFIG_NAME))
    load_sd_samples_json(n);
  load_sd_drumsettings_json(n);
  if (performance_file_exists(n, DRUMS_MAPPING_NAME))
    load_sd_drummappings_json(n);
  redraw_page();
  *name = performance_label(n);
  return 1;
}

// next (dir 1) or previous (-1) preset of the instrument circle_follow_target()
// found last; its name in *name. 0 if not possible.
extern "C" int circle_preset_step(int dir, const char** name)
{
  switch (target_kind) {
  case TargetDexed:      return dexed_step(dir, name);
  case TargetMicrosynth: return microsynth_step(dir, name);
  case TargetBraids:     return braids_step(dir, name);
  case TargetEPiano:     return epiano_step(dir, name);
  case TargetDrums:      return drums_step(dir, name);
  default:               return 0;
  }
}

// The page of an instrument on MIDI channel 1..16 (exact match, omni
// instruments only if none matches); repeated calls for the same channel
// cycle through all of them. Selects the instance (Dexed, microsynth) and
// returns the page's LCDML id and the instrument's name; -2 if the page is
// open already (it is redrawn), -1 if there is no instrument.
extern "C" int circle_instrument_page(int channel, const char** name)
{
  struct Instrument { uint8_t channel; LCDML_FuncPtr_pu8 page; int instance; const char* name; };
  static const char* const dexed_names[] = { "DX1", "DX2", "DX3", "DX4" };
  Instrument list[NUM_DEXED + NUM_MICROSYNTH + 3];
  int count = 0;
  for (int i = 0; i < NUM_DEXED; i++)
    list[count++] = { configuration.dexed[i].midi_channel, UI_func_voice_select, i, dexed_names[i & 3] };
  for (int i = 0; i < NUM_MICROSYNTH; i++)
    list[count++] = { microsynth[i].midi_channel, UI_func_microsynth, i, i ? "MS2" : "MS1" };
  list[count++] = { braids_osc.midi_channel, UI_func_braids, 0, "BRAIDS" };
  list[count++] = { configuration.epiano.midi_channel, UI_func_epiano, 0, "EPIANO" };
  list[count++] = { drum_midi_channel, UI_func_drums, 0, "DRUMS" };

  int matches[sizeof list / sizeof list[0]];
  int nmatches = 0;
  for (int pass = 0; pass < 2 && nmatches == 0; pass++)
    for (int i = 0; i < count; i++)
      if (list[i].channel == (pass == 0 ? channel : MIDI_CHANNEL_OMNI))
        matches[nmatches++] = i;
  if (nmatches == 0)
    return -1;

  static int last_channel = -1;
  static int next = 0;
  if (channel != last_channel)
    next = 0;
  last_channel = channel;
  const Instrument& found = list[matches[next++ % nmatches]];

  if (found.page == UI_func_voice_select)
    selected_instance_id = found.instance;
  else if (found.page == UI_func_microsynth)
    microsynth_selected_instance = found.instance;
  *name = found.name;
  if (isPage(found.page)) {
    redraw_page();     // already open: show the selected instance
    return -2;
  }
  return LCDML.OTHER_getIDFromFunction(found.page);
}

// 0: start/stop, 1: stop
extern "C" void circle_transport(int command)
{
  if (command == 0 && !seq_any_running())
    handleStart();
  else if (seq_any_running())
    handleStop();
}

extern "C" int circle_is_running(void)
{
  return seq_any_running();
}

extern "C" int circle_tempo(void)
{
  return (int)(seq_current_bpm() + 0.5f);
}

extern "C" int circle_is_recording(void)
{
  return useqRecorder.armed();
}

// LCDML id of a page by name, -1 if unknown
extern "C" int circle_page_id(const char* page)
{
  static const struct { const char* name; LCDML_FuncPtr_pu8 func; } pages[] = {
    { "livesequencer", UI_func_unified_sequencer },
    { "mixer", UI_func_mixer },
    { "mutematrix", UI_func_unified_sequencer },
    { "drums", UI_func_drums },
    { "epiano", UI_func_epiano },
    { "microsynth", UI_func_microsynth },
    { "braids", UI_func_braids },
    { "patterneditor", UI_func_unified_sequencer },
  };
  for (const auto& p : pages)
    if (strcmp(p.name, page) == 0)
      return LCDML.OTHER_getIDFromFunction(p.func);
  return -1;
}

#endif
