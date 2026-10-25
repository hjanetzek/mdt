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
#include "LCDMenuLib2.h"
#include "microsynth.h"
#include "braids.h"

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

static bool isPage(LCDML_FuncPtr_pu8 func)
{
  return LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(func);
}

// The instrument the current page edits, like the on-screen keyboard's
// preselection (virtual_keyboard_smart_preselect_mode): its MIDI channel
// (0 = omni, 17 = off) and a short name; -1 if the page edits none.
extern "C" int circle_follow_target(const char** name)
{
  if (isPage(UI_func_voice_select)) {
    static const char* const names[] = { "DX1", "DX2", "DX3", "DX4" };
    *name = names[selected_instance_id & 3];
    return configuration.dexed[selected_instance_id].midi_channel;
  }
  if (isPage(UI_func_microsynth)) {
    *name = microsynth_selected_instance ? "MS2" : "MS1";
    return microsynth[microsynth_selected_instance].midi_channel;
  }
  if (isPage(UI_func_braids)) {
    *name = "BRAIDS";
    return braids_osc.midi_channel;
  }
  if (isPage(UI_func_epiano)) {
    *name = "EPIANO";
    return configuration.epiano.midi_channel;
  }
  if (isPage(UI_func_drums)) {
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
      *name = "DRUMS";
      return drum_midi_channel;
    case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
      *name = dexed_names[dest - USEQ_INS_DX1];
      return configuration.dexed[dest - USEQ_INS_DX1].midi_channel;
    case USEQ_INS_MSYNTH1: case USEQ_INS_MSYNTH2:
      *name = dest == USEQ_INS_MSYNTH2 ? "MS2" : "MS1";
      return microsynth[dest - USEQ_INS_MSYNTH1].midi_channel;
    case USEQ_INS_BRAIDS:
      *name = "BRAIDS";
      return braids_osc.midi_channel;
    case USEQ_INS_EPIANO:
      *name = "EPIANO";
      return configuration.epiano.midi_channel;
    default:
      break;
    }
  }
  return -1;
}

// Next (dir 1) or previous (-1) voice of the selected Dexed instance, across
// banks like the voice select page; its name in *name. 0 if not possible.
extern "C" int circle_preset_step(int dir, const char** name)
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
  if (isPage(UI_func_voice_select))
    LCDML.OTHER_updateFunc();
  *name = g_voice_name[selected_instance_id];
  return 1;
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
