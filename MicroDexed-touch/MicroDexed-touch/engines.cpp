/*
   MicroDexed-touch: the synth engines (engines.h, port/ENGINES_PLAN.md).
*/
#include "config.h"
#include <Audio.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "virtualkeyboard.h"
#include "engines.h"
#include "sequencer/unified_seq_types.h"
#include "sequencer.h"
#include "synth_dexed.h"
#include "microsynth.h"
#include "braids.h"
#include "drums.h"
#include "dexed_sd.h"
#include "synth_drums/synth_drums_glue.h"
#include "lxr_drums/lxrdrums.h"
#include "plugins/plugins.h"
#include "sequencer/unified_seq_output.h"
#include "analog/trio.h"
#include "analog/analog.h"
#include "granular.h"
#include "mixer_strips.h"
#include "vsc_ids.h"
#include <midi_Defs.h>  // MIDI_CHANNEL_OMNI

extern config_t configuration;
extern microsynth_t microsynth[NUM_MICROSYNTH];
extern braids_t braids_osc;
extern multisample_t msp[NUM_MULTISAMPLES];
extern trio_t trio_osc[NUM_TRIO_INST];
extern analog_t analog_osc[NUM_ANALOG_INST];
extern uint8_t drum_midi_channel;
extern uint8_t slices_midi_channel;
#ifdef GRANULAR
extern granular_params_t granular_params;
#endif

// the pages and the selections they show
extern void UI_func_voice_select(uint8_t param);
extern void UI_func_epiano(uint8_t param);
extern void UI_func_microsynth(uint8_t param);
extern void UI_func_braids(uint8_t param);
extern void UI_func_MultiSamplePlay(uint8_t param);
extern void UI_func_slice_editor(uint8_t param);
extern void UI_func_granular(uint8_t param);
extern void UI_func_analog_synths(uint8_t param);
extern void UI_func_drums(uint8_t param);
extern void UI_func_synth_drums(uint8_t param);
extern void UI_func_lxr_drums(uint8_t param);
extern void UI_func_plugins(uint8_t param);
extern uint8_t selected_instance_id;
extern uint8_t microsynth_selected_instance;
extern uint8_t as_inst;
extern uint8_t plugin_page_slot;
extern sequencer_t seq;

#ifndef MIDI_CHANNEL_ABSENT
#define MIDI_CHANNEL_ABSENT 0xFF
#endif

namespace {

// the names in flash (const data without PROGMEM is RAM1 on the Teensy)
#define ENGINE_NAMES(id, label, name, short_name) \
  const char id##_l[] PROGMEM = label; \
  const char id##_n[] PROGMEM = name; \
  const char id##_s[] PROGMEM = short_name;
ENGINE_NAMES(dx1, "DEXED INST #1", "DEXED 1", "DX1")
ENGINE_NAMES(dx2, "DEXED INST #2", "DEXED 2", "DX2")
ENGINE_NAMES(dx3, "DEXED INST #3", "DEXED 3", "DX3")
ENGINE_NAMES(dx4, "DEXED INST #4", "DEXED 4", "DX4")
ENGINE_NAMES(grn, "GRANULAR SYNTH", "GRANULAR", "GRN")
ENGINE_NAMES(ep, "MDA EPIANO", "E-PIANO", "EP")
ENGINE_NAMES(tr1, "TRIO SYNTH #1", "TRIO 1", "TR1")
ENGINE_NAMES(tr2, "TRIO SYNTH #2", "TRIO 2", "TR2")
ENGINE_NAMES(an1, "ANALOG SYNTH #1", "ANALOG 1", "AN1")
ENGINE_NAMES(an2, "ANALOG SYNTH #2", "ANALOG 2", "AN2")
ENGINE_NAMES(ms1, "MICROSYNTH #1", "MSYNTH 1", "MS1")
ENGINE_NAMES(ms2, "MICROSYNTH #2", "MSYNTH 2", "MS2")
ENGINE_NAMES(brd, "BRAIDS SYNTH", "BRAIDS", "BRD")
ENGINE_NAMES(mp1, "MULTISAMPLE #1", "MSP 1", "MP1")
ENGINE_NAMES(mp2, "MULTISAMPLE #2", "MSP 2", "MP2")
ENGINE_NAMES(drm, "DRUMS / SAMPLES", "DRUMS", "DRM")
ENGINE_NAMES(slc, "DRUM SLICES", "SLICES", "SLC")
ENGINE_NAMES(sdr, "SYNTH DRUMS", "SYNTHDR", "SDR")
ENGINE_NAMES(lxd, "LXR DRUMS", "LXR DRUM", "LXD")
ENGINE_NAMES(lxn, "LXR NOTE", "LXR NOTE", "LXR")
ENGINE_NAMES(pl1, "SYNTH PLUGIN #1", "PLUGIN 1", "PL1")
ENGINE_NAMES(pl2, "SYNTH PLUGIN #2", "PLUGIN 2", "PL2")
ENGINE_NAMES(pl3, "SYNTH PLUGIN #3", "PLUGIN 3", "PL3")
ENGINE_NAMES(pl4, "SYNTH PLUGIN #4", "PLUGIN 4", "PL4")
ENGINE_NAMES(pl5, "SYNTH PLUGIN #5", "PLUGIN 5", "PL5")
ENGINE_NAMES(pl6, "SYNTH PLUGIN #6", "PLUGIN 6", "PL6")
ENGINE_NAMES(pl7, "SYNTH PLUGIN #7", "PLUGIN 7", "PL7")
ENGINE_NAMES(pl8, "SYNTH PLUGIN #8", "PLUGIN 8", "PL8")

#define ENGINE_ROW(id, kind, instance, useq, midi_inst) \
  { kind, instance, (uint8_t)(useq), (uint8_t)(midi_inst), id##_l, id##_n, id##_s }

// the MIDI channels page's order (its rows, UI.cpp)
const mdt_engine engines[ENGINE_COUNT] PROGMEM = {
  ENGINE_ROW(dx1, ENGINE_DEXED, 0, USEQ_INS_DX1, MIDI_INST_DEXED + 0),
  ENGINE_ROW(dx2, ENGINE_DEXED, 1, USEQ_INS_DX2, MIDI_INST_DEXED + 1),
  ENGINE_ROW(dx3, ENGINE_DEXED, 2, USEQ_INS_DX3, MIDI_INST_DEXED + 2),
  ENGINE_ROW(dx4, ENGINE_DEXED, 3, USEQ_INS_DX4, MIDI_INST_DEXED + 3),
  ENGINE_ROW(grn, ENGINE_GRANULAR, 0, USEQ_INS_GRANULAR, MIDI_INST_GRANULAR),
  ENGINE_ROW(ep, ENGINE_EPIANO, 0, USEQ_INS_EPIANO, MIDI_INST_EPIANO),
  ENGINE_ROW(tr1, ENGINE_TRIO, 0, USEQ_INS_TRIO, MIDI_INST_TRIO),
  ENGINE_ROW(tr2, ENGINE_TRIO, 1, USEQ_INS_TRIO2, MIDI_INST_TRIO2),
  ENGINE_ROW(an1, ENGINE_ANALOG, 0, USEQ_INS_ANALOG, MIDI_INST_ANALOG),
  ENGINE_ROW(an2, ENGINE_ANALOG, 1, USEQ_INS_ANALOG2, MIDI_INST_ANALOG2),
  ENGINE_ROW(ms1, ENGINE_MICROSYNTH, 0, USEQ_INS_MSYNTH1, MIDI_INST_MSYNTH + 0),
  ENGINE_ROW(ms2, ENGINE_MICROSYNTH, 1, USEQ_INS_MSYNTH2, MIDI_INST_MSYNTH + 1),
  ENGINE_ROW(brd, ENGINE_BRAIDS, 0, USEQ_INS_BRAIDS, MIDI_INST_BRAIDS),
  ENGINE_ROW(mp1, ENGINE_MULTISAMPLE, 0, USEQ_INS_MSP1, MIDI_INST_MSP + 0),
  ENGINE_ROW(mp2, ENGINE_MULTISAMPLE, 1, USEQ_INS_MSP2, MIDI_INST_MSP + 1),
  ENGINE_ROW(drm, ENGINE_DRUMS, 0, USEQ_INS_DRUM, MIDI_INST_DRUMS),
  ENGINE_ROW(slc, ENGINE_SLICES, 0, USEQ_INS_SLICES, MIDI_INST_SLICES),
  ENGINE_ROW(sdr, ENGINE_SYNTHDRUMS, 0, USEQ_INS_SYNTHDRUMS, MIDI_INST_SYNTH_DRUMS),
  ENGINE_ROW(lxd, ENGINE_LXR_DRUMS, 0, ENGINE_NO_USEQ, MIDI_INST_LXR_DRUMS),
  ENGINE_ROW(lxn, ENGINE_LXR_NOTE, 0, USEQ_INS_LXRDRUMS, MIDI_INST_LXR_NOTE),
  ENGINE_ROW(pl1, ENGINE_PLUGIN, 0, USEQ_INS_PLUGIN + 0, MIDI_INST_PLUGIN + 0),
  ENGINE_ROW(pl2, ENGINE_PLUGIN, 1, USEQ_INS_PLUGIN + 1, MIDI_INST_PLUGIN + 1),
  // the slots beyond the first two (absent while NUM_PLUGIN_SLOTS is smaller)
  ENGINE_ROW(pl3, ENGINE_PLUGIN, 2, USEQ_INS_PLUGIN + 2, MIDI_INST_PLUGIN + 2),
  ENGINE_ROW(pl4, ENGINE_PLUGIN, 3, USEQ_INS_PLUGIN + 3, MIDI_INST_PLUGIN + 3),
  ENGINE_ROW(pl5, ENGINE_PLUGIN, 4, USEQ_INS_PLUGIN + 4, MIDI_INST_PLUGIN + 4),
  ENGINE_ROW(pl6, ENGINE_PLUGIN, 5, USEQ_INS_PLUGIN + 5, MIDI_INST_PLUGIN + 5),
  ENGINE_ROW(pl7, ENGINE_PLUGIN, 6, USEQ_INS_PLUGIN + 6, MIDI_INST_PLUGIN + 6),
  ENGINE_ROW(pl8, ENGINE_PLUGIN, 7, USEQ_INS_PLUGIN + 7, MIDI_INST_PLUGIN + 7),
};

static_assert(ENGINE_ROW_PL1 == 20 && ENGINE_ROW_LXN == 19 && ENGINE_ROW_SDR == 17 && ENGINE_ROW_BRD == 12
              && ENGINE_ROW_TR1 == 6 && ENGINE_ROW_AN2 == 9, "EngineRow (engines.h) as the table");

// the routing order (engine_route()): the order the MIDI handlers have always
// given the engines a note (the drums, slices and multisamples share the
// sample voices; the LXR Drums' drum channel, note voice and the drums' LXR
// entries share the LXR voices)
const uint8_t route[ENGINE_COUNT] PROGMEM = {
  17, 18, 19, 20, 21,      // before the MIDI out: SDR, LXD, LXR, PL1, PL2,
  22, 23, 24, 25, 26, 27,  // PL3..PL8,
  12,                      // BRD
  13, 14,                  // MP1, MP2
  0, 1, 2, 3,              // DX1..DX4
  10, 11,                  // MS1, MS2
  15, 16,                  // DRM, SLC
  5,                       // EP
  6, 7, 8, 9,              // TR1, TR2, AN1, AN2
  4,                       // GRN
};

// the channel variable of an instance (NULL: absent)
FLASHMEM uint8_t* channel_ptr(const mdt_engine& e)
{
  switch (e.kind) {
    case ENGINE_DEXED: return e.instance < NUM_DEXED ? &configuration.dexed[e.instance].midi_channel : NULL;
#ifdef GRANULAR
    case ENGINE_GRANULAR: return &granular_params.midi_channel;
#endif
    case ENGINE_EPIANO: return &configuration.epiano.midi_channel;
    case ENGINE_TRIO: return &trio_osc[e.instance].midi_channel;
    case ENGINE_ANALOG: return &analog_osc[e.instance].midi_channel;
    case ENGINE_MICROSYNTH: return &microsynth[e.instance].midi_channel;
    case ENGINE_BRAIDS: return &braids_osc.midi_channel;
    case ENGINE_MULTISAMPLE: return &msp[e.instance].midi_channel;
    case ENGINE_DRUMS: return &drum_midi_channel;
    case ENGINE_SLICES: return &slices_midi_channel;
    case ENGINE_SYNTHDRUMS: return &synth_drums_midi_channel;
#ifdef LXR_DRUMS
    case ENGINE_LXR_DRUMS: return &lxrdrums_midi_channel;
    case ENGINE_LXR_NOTE: return &lxrdrums_note_midi_channel;
#endif
#ifdef SYNTH_PLUGINS
    case ENGINE_PLUGIN: return e.instance < NUM_PLUGIN_SLOTS ? &plugin_slot[e.instance].midi_channel : NULL;
#endif
    default: return NULL;
  }
}
}  // namespace

FLASHMEM uint8_t engine_count(void)
{
  return ENGINE_COUNT;
}

FLASHMEM const mdt_engine* engine_get(uint8_t index)
{
  return index < ENGINE_COUNT ? &engines[index] : NULL;
}

FLASHMEM bool engine_present(uint8_t index)
{
  return index < ENGINE_COUNT && channel_ptr(engines[index]) != NULL;
}

// upstream's VintageSynthCollection engines (vsc_ids.h): their plugins here,
// their names in the sequencer's lists
namespace {
const char vsc_names[VSC_NUM_ENGINES][4] PROGMEM = {
  "CP", "J6", "MD", "SM", "OB", "VS", "MT", "RD", "JV", "D5", "M1", "C1", "C2", "C3", "C4"
};
// the engine's plugin: its name in the registry, if this tree has it
FLASHMEM bool vsc_has_plugin(uint8_t vsc_id)
{
  switch (vsc_id) {
    case VSC_ID_JUNO6: case VSC_ID_MINIMOOG: case VSC_ID_SOLINA: case VSC_ID_OBX: case VSC_ID_MELLOTRON:
      return true;
    default:
      return false;
  }
}
}  // namespace

FLASHMEM const char* engine_vsc_plugin(uint8_t vsc_id)
{
  return vsc_id < VSC_NUM_ENGINES && vsc_has_plugin(vsc_id) ? vsc_names[vsc_id] : NULL;
}

FLASHMEM int8_t engine_vsc_row(uint8_t vsc_id)
{
#ifdef SYNTH_PLUGINS
  const char* name = engine_vsc_plugin(vsc_id);
  if (!name)
    return -1;
  for (uint8_t s = 0; s < NUM_PLUGIN_SLOTS; s++) {
    const mdt_plugin_desc* d = plugin_slot[s].desc;
    if (d && strcmp(d->name, name) == 0)
      return (int8_t)(ENGINE_ROW_PL1 + s);
  }
#endif
  (void)vsc_id;
  return -1;
}

FLASHMEM const char* engine_vsc_name(uint8_t vsc_id, bool short_name)
{
  static char text[9];
  if (vsc_id >= VSC_NUM_ENGINES)
    return "?";
  snprintf(text, sizeof text, short_name ? "V%s" : "VINT %s", vsc_names[vsc_id]);
  return text;
}

FLASHMEM uint8_t engine_midi_target(uint8_t midi_inst)
{
  if (midi_inst < MIDI_INST_VSC || midi_inst > MIDI_INST_VSC_LAST)
    return midi_inst;
  const int8_t row = engine_vsc_row(midi_inst - MIDI_INST_VSC);
  return row >= 0 ? engines[row].midi_inst : (uint8_t)MIDI_INST_SILENT;
}

FLASHMEM int8_t engine_by_useq(uint8_t useq)
{
  if (useq == ENGINE_NO_USEQ)
    return -1;
  if (useq_ins_is_vsc(useq))
    return engine_vsc_row(useq - USEQ_INS_VSC);
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    if (engines[i].useq == useq)
      return engine_present(i) ? (int8_t)i : -1;
  return -1;
}

FLASHMEM int8_t engine_by_useq_any(uint8_t useq)
{
  if (useq == ENGINE_NO_USEQ)
    return -1;
  if (useq_ins_is_vsc(useq))
    return engine_vsc_row(useq - USEQ_INS_VSC);
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    if (engines[i].useq == useq)
      return (int8_t)i;
  return -1;
}

FLASHMEM int8_t engine_by_midi_inst(uint8_t midi_inst)
{
  if (midi_inst >= MIDI_INST_VSC && midi_inst <= MIDI_INST_VSC_LAST)
    return engine_vsc_row(midi_inst - MIDI_INST_VSC);
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    if (engines[i].midi_inst == midi_inst)
      return engine_present(i) ? (int8_t)i : -1;
  return -1;
}

FLASHMEM uint8_t engine_channel(uint8_t index)
{
  const uint8_t* p = index < ENGINE_COUNT ? channel_ptr(engines[index]) : NULL;
  return p ? *p : MIDI_CHANNEL_ABSENT;
}

extern void engine_release(uint8_t index);  // MicroDexed-touch.ino: sustain and notes off

FLASHMEM void engine_set_channel(uint8_t index, uint8_t channel)
{
  uint8_t* p = index < ENGINE_COUNT ? channel_ptr(engines[index]) : NULL;
  if (!p)
    return;
  if (*p != channel)
    engine_release(index);  // the note-offs would arrive on the old channel: notes held now would hang
  *p = channel;
}

// the engines left out of the setup, a bit per row (0: all enabled)
namespace {
static_assert(ENGINE_COUNT <= 32, "a bit per engine");
uint32_t engines_out = 0;
}

FLASHMEM bool engine_enabled(uint8_t index)
{
  if (index >= ENGINE_COUNT)
    return false;
#ifdef SYNTH_PLUGINS
  const mdt_engine& e = engines[index];
  if (e.kind == ENGINE_PLUGIN)
    return e.instance < NUM_PLUGIN_SLOTS && plugin_slot[e.instance].desc != NULL;
#endif
  return !(engines_out & (1ul << index));
}

FLASHMEM bool engine_set_enabled(uint8_t index, bool on)
{
  if (index >= ENGINE_COUNT || engines[index].kind == ENGINE_PLUGIN)
    return false;
#ifdef SYNTH_PLUGINS
  if (on && !engine_enabled(index) && mixer_strip_engine_user(index) != STRIP_NONE)
    return false;  // a plugin slot uses its mixer strip: that slot emptied first (engine_strip_user())
#endif
  if (!on && engine_enabled(index))
    engine_release(index);  // before it stops getting CCs: a held pedal, hanging notes
  if (on)
    engines_out &= ~(1ul << index);
  else
    engines_out |= 1ul << index;
  return true;
}

FLASHMEM int8_t engine_strip_user(uint8_t index)
{
#ifdef SYNTH_PLUGINS
  const uint8_t slot = mixer_strip_engine_user(index);
  return slot == STRIP_NONE ? -1 : (int8_t)slot;
#else
  return -1;
#endif
}

FLASHMEM bool engine_left_out(uint8_t index)
{
  return engine_present(index) && !engine_enabled(index);
}

FLASHMEM bool engine_useq_left_out(uint8_t useq)
{
  const int8_t i = engine_by_useq(useq);
  return i >= 0 && !engine_enabled(i);
}

FLASHMEM void engines_enable_all(void)
{
  engines_out = 0;
}

FLASHMEM int8_t engine_by_short_name(const char* short_name)
{
  for (uint8_t i = 0; short_name && i < ENGINE_COUNT; i++)
    if (strcmp(engines[i].short_name, short_name) == 0)
      return (int8_t)i;
  return -1;
}

FLASHMEM bool engine_on_channel(uint8_t index, uint8_t inChannel)
{
  const uint8_t channel = engine_channel(index);
  if (channel == MIDI_CHANNEL_ABSENT)
    return false;
  const mdt_engine& e = engines[index];
  switch (e.kind) {
    // MicroSynth: hanging notes when playing notes manually with OMNI, the
    // note-off issue not fixed for now
    case ENGINE_MICROSYNTH: case ENGINE_SLICES: case ENGINE_GRANULAR:
      return channel == inChannel;
    case ENGINE_SYNTHDRUMS:
      return channel != MIDI_CHANNEL_OFF && (channel == MIDI_CHANNEL_OMNI || channel == inChannel);
#ifdef SYNTH_PLUGINS
    case ENGINE_PLUGIN:
      return plugin_on_channel(e.instance, inChannel);
#endif
    default:
      return channel == MIDI_CHANNEL_OMNI || channel == inChannel;
  }
}

FLASHMEM bool engine_cc_on_channel(uint8_t index, uint8_t inChannel)
{
  if (index < ENGINE_COUNT && engines[index].kind == ENGINE_LXR_DRUMS)
    return engine_channel(index) == inChannel;
  return engine_on_channel(index, inChannel);
}

FLASHMEM bool engine_takes_omni(uint8_t index)
{
  if (index >= ENGINE_COUNT)
    return false;
  switch (engines[index].kind) {
    case ENGINE_MICROSYNTH: case ENGINE_SLICES: case ENGINE_GRANULAR:  // as engine_on_channel()
      return false;
    default:
      return true;
  }
}

FLASHMEM uint8_t engine_channel_group(uint8_t index)
{
  const uint8_t channel = engine_channel(index);
  if (channel >= 1 && channel <= 16)
    return channel;
  return channel == MIDI_CHANNEL_OMNI ? 17 : 0;
}

FLASHMEM uint8_t engine_level_row(uint8_t index)
{
  if (index >= ENGINE_COUNT)
    return index;
  switch (engines[index].kind) {
    case ENGINE_SLICES: return ENGINE_ROW_DRM;   // the drum voices, drum_mixer: seq.drums_volume
    case ENGINE_LXR_NOTE: return ENGINE_ROW_LXD; // lxrdrums_level
    default: return index;
  }
}

FLASHMEM uint8_t engine_route(uint8_t k)
{
  return k < ENGINE_COUNT ? route[k] : 0;
}

FLASHMEM engine_page_fn engine_page(uint8_t index)
{
  if (!engine_present(index))
    return NULL;
  const mdt_engine& e = engines[index];
  switch (e.kind) {
    case ENGINE_DEXED: selected_instance_id = e.instance; return UI_func_voice_select;
    case ENGINE_GRANULAR: return UI_func_granular;
    case ENGINE_EPIANO: return UI_func_epiano;
    case ENGINE_TRIO: case ENGINE_ANALOG: as_inst = e.instance; return UI_func_analog_synths;  // the page shows that instance
    case ENGINE_MICROSYNTH: microsynth_selected_instance = e.instance; return UI_func_microsynth;
    case ENGINE_BRAIDS: return UI_func_braids;
    case ENGINE_MULTISAMPLE: seq.active_multisample = e.instance; return UI_func_MultiSamplePlay;
    case ENGINE_DRUMS: return UI_func_drums;
    case ENGINE_SLICES: return UI_func_slice_editor;
    case ENGINE_SYNTHDRUMS: return UI_func_synth_drums;
    case ENGINE_LXR_DRUMS: case ENGINE_LXR_NOTE: return UI_func_lxr_drums;
#ifdef SYNTH_PLUGINS
    case ENGINE_PLUGIN: plugin_page_slot = e.instance; return UI_func_plugins;
#endif
    default: return NULL;
  }
}

// the test aid's counters (RAM2 on the Teensy: not cleared at boot there,
// "engines clear" first)
namespace {
DMAMEM uint16_t engine_messages[ENGINE_MSG_KINDS][ENGINE_COUNT];

FLASHMEM bool cmd_word(const char*& s, const char* w)
{
  while (*s == ' ')
    s++;
  const size_t n = strlen(w);
  if (strncmp(s, w, n) != 0 || (s[n] != '\0' && s[n] != ' '))
    return false;
  s += n;
  return true;
}

FLASHMEM bool cmd_number(const char*& s, long& v)
{
  char* end;
  v = strtol(s, &end, 10);
  if (end == s)
    return false;
  s = end;
  return true;
}

// "hit=DX1,EP DX1=1 EP=1": the engines with a count ("hit=-": none)
FLASHMEM void messages_reply(uint8_t message, char* reply, size_t size)
{
  size_t n = snprintf(reply, size, PSTR("hit="));
  bool any = false;
  for (uint8_t i = 0; i < ENGINE_COUNT && n < size; i++)
    if (engine_messages[message][i]) {
      n += snprintf(reply + n, size - n, PSTR("%s%s"), any ? "," : "", engines[i].short_name);
      any = true;
    }
  if (!any && n < size)
    n += snprintf(reply + n, size - n, PSTR("-"));
  for (uint8_t i = 0; i < ENGINE_COUNT && n < size; i++)
    if (engine_messages[message][i])
      n += snprintf(reply + n, size - n, PSTR(" %s=%u"), engines[i].short_name, engine_messages[message][i]);
}
}  // namespace

FLASHMEM void engine_count_message(uint8_t message, int8_t index)
{
  if (message < ENGINE_MSG_KINDS && index >= 0 && index < ENGINE_COUNT)
    engine_messages[message][index]++;
}

extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleControlChangeDevice(byte inChannel, byte inCtrl, byte inValue, byte device);

// "engines": all, SHORT=CHANNEL each ("-": absent); "engines I": that one in
// full; "engines notes|offs|ccs [clear]": the messages each engine got;
// "engines clear": all counters; "engines channel I CH"; "engines on CH N V
// [DEV]", "off CH N [DEV]", "cc CH C V [DEV]": a message as from device DEV
// (0: MIDI input, 32 + MidiInstrument: the sequencer's for one engine); in the
// listing "-out": left out of the setup; "engines enable|disable I"; "engines
// save|load N": engines.json; "engines perf save|load N": the performance;
// "engines seq on DEST N V", "seq off DEST N": the sequencer's output;
// "engines vk": the on-screen keyboard's instrument order
FLASHMEM void engines_command(const char* args, char* reply, size_t size)
{
  static const char m_notes[] PROGMEM = "notes", m_offs[] PROGMEM = "offs", m_ccs[] PROGMEM = "ccs";
  static const char* const messages[ENGINE_MSG_KINDS] PROGMEM = { m_notes, m_offs, m_ccs };  // (flash, not RAM1)
  for (uint8_t m = 0; m < ENGINE_MSG_KINDS; m++)
    if (cmd_word(args, messages[m])) {
      if (cmd_word(args, PSTR("clear"))) {
        memset(engine_messages[m], 0, sizeof engine_messages[m]);
        snprintf(reply, size, PSTR("ok"));
      } else
        messages_reply(m, reply, size);
      return;
    }
  long a, b, c, d = 0;
  if (cmd_word(args, PSTR("clear"))) {
    memset(engine_messages, 0, sizeof engine_messages);
    snprintf(reply, size, PSTR("ok"));
    return;
  }
  if (cmd_word(args, PSTR("channel")) && cmd_number(args, a) && cmd_number(args, b)) {
    if (a < 0 || a >= ENGINE_COUNT || !engine_present(a))
      snprintf(reply, size, PSTR("error=no engine %ld"), a);
    else {
      engine_set_channel(a, b);
      snprintf(reply, size, PSTR("channel=%u"), engine_channel(a));
    }
    return;
  }
  if (cmd_word(args, PSTR("vk"))) {  // the on-screen keyboard's instrument order
    vk_order_command(reply, size);
    return;
  }
  if (cmd_word(args, PSTR("master"))) {  // the master mixer's peak since the last read (0..100)
    extern AudioAnalyzePeak master_peak_l, master_peak_r;
    const float l = master_peak_l.read(), r = master_peak_r.read();
    snprintf(reply, size, PSTR("master=%d"), (int)((l > r ? l : r) * 100 + 0.5f));
    return;
  }
#ifdef SYNTH_PLUGINS
  if (cmd_word(args, PSTR("strips")) || cmd_word(args, PSTR("strip"))) {
    mixer_strips_command(args, reply, size);
    return;
  }
#endif
  const bool enable = cmd_word(args, PSTR("enable"));
  if ((enable || cmd_word(args, PSTR("disable"))) && cmd_number(args, a)) {
    if (a >= 0 && a < ENGINE_COUNT && enable && engine_strip_user(a) >= 0 && !engine_enabled(a))
      snprintf(reply, size, PSTR("error=strip used by %s"), engines[ENGINE_ROW_PL1 + engine_strip_user(a)].short_name);
    else if (a < 0 || a >= ENGINE_COUNT || !engine_set_enabled(a, enable))
      snprintf(reply, size, PSTR("error=not settable %ld"), a);
    else
      snprintf(reply, size, PSTR("enabled=%u"), engine_enabled(a) ? 1 : 0);
    return;
  }
  if (cmd_word(args, PSTR("save")) && cmd_number(args, a)) {
    snprintf(reply, size, PSTR("saved=%u"), save_sd_engines_json(a) ? 1 : 0);
    return;
  }
  if (cmd_word(args, PSTR("load")) && cmd_number(args, a)) {  // no engines.json: all enabled, loaded=0
    snprintf(reply, size, PSTR("loaded=%u"), load_sd_engines_json(a) ? 1 : 0);
    return;
  }
  if (cmd_word(args, PSTR("perf"))) {  // the whole performance (engines.json first when loaded)
    if (cmd_word(args, PSTR("save")) && cmd_number(args, a))
      snprintf(reply, size, PSTR("saved=%u"), save_sd_performance_json(a) ? 1 : 0);
    else if (cmd_word(args, PSTR("load")) && cmd_number(args, a))
      snprintf(reply, size, PSTR("loaded=%u"), load_sd_performance_json(a) ? 1 : 0);
    else
      snprintf(reply, size, PSTR("error=perf save N | perf load N"));
    return;
  }
  if (cmd_word(args, PSTR("seq"))) {  // the sequencer's output to a destination (UseqInstrument)
    if (cmd_word(args, PSTR("on")) && cmd_number(args, a) && cmd_number(args, b) && cmd_number(args, c)) {
      useq_firmware_output()->noteOn(a, b, c);
      snprintf(reply, size, PSTR("ok"));
    } else if (cmd_word(args, PSTR("off")) && cmd_number(args, a) && cmd_number(args, b)) {
      useq_firmware_output()->noteOff(a, b);
      snprintf(reply, size, PSTR("ok"));
    } else
      snprintf(reply, size, PSTR("error=seq on DEST N V | seq off DEST N"));
    return;
  }
  if (cmd_word(args, PSTR("on")) && cmd_number(args, a) && cmd_number(args, b) && cmd_number(args, c)) {
    cmd_number(args, d);
    handleNoteOn(a, b, c, d);
    snprintf(reply, size, PSTR("ok"));
    return;
  }
  if (cmd_word(args, PSTR("off")) && cmd_number(args, a) && cmd_number(args, b)) {
    cmd_number(args, d);
    handleNoteOff(a, b, 0, d);
    snprintf(reply, size, PSTR("ok"));
    return;
  }
  if (cmd_word(args, PSTR("cc")) && cmd_number(args, a) && cmd_number(args, b) && cmd_number(args, c)) {
    cmd_number(args, d);
    handleControlChangeDevice(a, b, c, d);
    snprintf(reply, size, PSTR("ok"));
    return;
  }
  while (*args == ' ')
    args++;
  char* end;
  const long one = strtol(args, &end, 10);
  if (end == args) {
    size_t n = snprintf(reply, size, PSTR("count=%u"), ENGINE_COUNT);
    for (uint8_t i = 0; i < ENGINE_COUNT && n < size; i++) {
      if (engine_present(i))
        n += snprintf(reply + n, size - n, PSTR(" %s=%u%s"), engines[i].short_name, engine_channel(i),
                      engine_enabled(i) ? "" : PSTR("-out"));
      else
        n += snprintf(reply + n, size - n, PSTR(" %s=-"), engines[i].short_name);
    }
    return;
  }
  if (one < 0 || one >= ENGINE_COUNT) {
    snprintf(reply, size, PSTR("error=no engine %ld"), one);
    return;
  }
  const mdt_engine& e = engines[one];
  snprintf(reply, size, PSTR("index=%ld present=%u enabled=%u kind=%u instance=%u useq=%u midi_inst=%u channel=%u name=%s short=%s label=%s"),
           one, engine_present(one) ? 1 : 0, engine_enabled(one) ? 1 : 0, e.kind, e.instance, e.useq, e.midi_inst,
           engine_channel(one), e.name, e.short_name, e.label);
}

// test aid "dexed" (engines.h): one Dexed instance's voice parts and notes
FLASHMEM void dexed_command(const char* args, char* reply, size_t size)
{
  long i, a, b;
  const bool split = cmd_word(args, PSTR("split")), note = !split && cmd_word(args, PSTR("note"));
  const bool data = !split && !note && cmd_word(args, PSTR("data")), init = !split && !note && !data && cmd_word(args, PSTR("init"));
  const bool engine = !split && !note && !data && !init && cmd_word(args, PSTR("engine"));
  if (!cmd_number(args, i) || i < 0 || i >= NUM_DEXED || !MicroDexed[i]) {
    snprintf(reply, size, PSTR("error: dexed [I|split I on|off|reverse|note I N V|data I ADDR V|init I|engine I msfa|mki|opl] (I < %u)"), NUM_DEXED);
    return;
  }
  AudioSynthDexed& d = *MicroDexed[i];
  if (split) {  // the voice parts: on, off (getSamples(), as before), reverse
    if (cmd_word(args, PSTR("on")))
      d.set_split(AudioSynthDexed::SPLIT_ON);
    else if (cmd_word(args, PSTR("off")))
      d.set_split(AudioSynthDexed::SPLIT_OFF);
    else if (cmd_word(args, PSTR("reverse")))
      d.set_split(AudioSynthDexed::SPLIT_REVERSE);
    else {
      snprintf(reply, size, PSTR("error: dexed split I on|off|reverse"));
      return;
    }
  } else if (note) {  // note N, velocity V (0: off), with the audio held off
    if (!cmd_number(args, a) || !cmd_number(args, b)) {
      snprintf(reply, size, PSTR("error: dexed note I N V"));
      return;
    }
    AudioNoInterrupts();
    if (b > 0)
      d.keydown(a, b);
    else
      d.keyup(a);
    AudioInterrupts();
  } else if (data) {  // a voice parameter (Dexed's address), refreshed at the next block
    if (!cmd_number(args, a) || !cmd_number(args, b) || a < 0 || a >= NUM_VOICE_PARAMETERS) {
      snprintf(reply, size, PSTR("error: dexed data I ADDR V"));
      return;
    }
    AudioNoInterrupts();
    d.setVoiceDataElement(a, b);
    AudioInterrupts();
  } else if (init) {  // the init voice (notes off)
    AudioNoInterrupts();
    d.loadInitVoice();
    AudioInterrupts();
  } else if (engine) {  // the FM engine of this instance (the System menu sets all; notes off)
    uint8_t t;
    if (cmd_word(args, PSTR("msfa")))
      t = MSFA;
    else if (cmd_word(args, PSTR("mki")))
      t = MKI;
    else if (cmd_word(args, PSTR("opl")))
      t = OPL;
    else {
      snprintf(reply, size, PSTR("error: dexed engine I msfa|mki|opl"));
      return;
    }
    AudioNoInterrupts();
    d.setEngineType(t);
    AudioInterrupts();
  }
  // status: split mode, the last block's parts / the polyphony, live voices, guard hits
  static const char* const split_names[] = { "on", "off", "reverse" };
  static const char* const engine_names[] = { "msfa", "mki", "opl" };
  unsigned live = 0;
  AudioNoInterrupts();
  for (uint8_t v = 0; v < d.getMaxNotes(); v++)
    live += d.voices[v].live ? 1 : 0;
  const unsigned parts = d.parts();
  const unsigned long guard = d.guard_hits(), xrun = d.getXRun();
  AudioInterrupts();
  const uint8_t et = d.getEngineType();
  snprintf(reply, size, PSTR("dexed=%ld split=%s parts=%u/%u live=%u guard=%lu xrun=%lu engine=%s"),
           i, split_names[d.split()], parts, d.getMaxNotes(), live, guard, xrun, et <= OPL ? engine_names[et] : "?");
}
