/* =====================================================================
 *  midi_cc_mapping.h - MIDI CC -> instrument parameters, auto-learn,
 *  realtime UI feedback and the MIDI MAPPINGS page.
 *
 *  #included once, at the very end of UI.cpp (like the Synth Drums and
 *  Ambient Garden pages): it needs UI.cpp's Editor/UI classes and the
 *  pages' own static helpers (analog synths page, granular, ambient
 *  garden, synth drums page). Nothing else includes it.
 *
 *  The parameter list is in midi_cc_params.h - edit that file to add or
 *  remove parameters.
 *
 *  Entry points (declared in UI.h / UI.cpp):
 *    scc_handle_midi_cc()      from handleControlChangeDevice() (.ino)
 *    mm_learn_note/mm_learn_cc from the MIDI handlers (.ino), MIDI learn
 *    scc_ui_tick()             control rate, from update_analog_synths_activity()
 *    scc_analog_page_enter()   analog synths page (re)built
 *    UI_func_custom_mappings() the MIDI MAPPINGS page
 *    mm_handle_touch()         its touch handler (touch.cpp)
 *    update_midi_learn_button()
 *
 *  Memory (Teensy 4): every function is FLASHMEM, every string literal is
 *  PSTR() (else it is copied to RAM1), the parameter table is PROGMEM, the
 *  two buffers are DMAMEM (RAM2). What stays in RAM1 are a few flags and the
 *  "changed by MIDI" bit mask (about 70 bytes).
 *
 *  Auto-learn: on a supported page put a value into edit mode (push the
 *  encoder) and move a knob on the controller. Supported pages: Analog
 *  Synths, Braids, Granular, Dexed voice page, Dexed Audio, Dexed Setup,
 *  Voice Editor, EPiano, MicroSynth, Drums, Synth Drums, Ambient Garden.
 * ===================================================================== */
#pragma once
#include <stdarg.h>

// 1 = auto-learn only while the selected value is in edit mode (safe: a stray
//     mod wheel / pedal CC can't steal a parameter while you just browse)
// 0 = auto-learn on plain selection
#ifndef SCC_LEARN_NEEDS_EDIT_MODE
#define SCC_LEARN_NEEDS_EDIT_MODE 1
#endif

#define MM_NONE 255

/* =====================================================================
 *  PARAMETER TABLE TYPES
 * ===================================================================== */
enum : uint8_t {           // instruments
  SCC_I_ANALOG = 0, SCC_I_TRIO, SCC_I_BRAIDS, SCC_I_GRANULAR, SCC_I_DEXED, SCC_I_EPIANO,
  SCC_I_MSYNTH, SCC_I_DRUMS, SCC_I_SDRUMS, SCC_I_AMBIENT, SCC_I_MIXER, SCC_I_COUNT
};

enum : uint8_t {           // how a value is reached
  SCC_VT_U8 = 0, SCC_VT_I8, SCC_VT_U16, SCC_VT_INT, SCC_VT_BOOL,   // a variable (ptr, + stride * sub)
  SCC_VT_PRESET_AN, SCC_VT_PRESET_TRIO,                           // analog / trio preset index (ptr)
  SCC_VT_DXVOICE,          // Dexed voice data, arg = address
  SCC_VT_SDKNOB,           // Synth Drums knob, arg = knob
  SCC_VT_SDPARAM,          // Synth Drums key setting, arg = KeyParam
  SCC_VT_AMB,              // Ambient Garden, arg = engine parameter
  SCC_VT_MIXER             // main mixer level, arg = mixer strip (UI.cpp MX_*)
};

enum : uint8_t {           // Dexed: what has to be pushed to the engine (arg of CC_DEXED / CC_DEXED_FX)
  DXA_NONE = 0, DXA_VOLUME, DXA_PAN, DXA_TRANSPOSE, DXA_TUNE, DXA_PORTA, DXA_MONO,
  DXA_CUTOFF, DXA_RESO, DXA_CH_FREQ, DXA_CH_WAVE, DXA_CH_DEPTH, DXA_CH_LEVEL,
  DXA_REVERB, DXA_DELAY1, DXA_DELAY2
};

struct scc_param_t;
typedef void (*scc_apply_fn)(const scc_param_t& p, uint8_t sub, int16_t v);

struct scc_param_t {
  uint8_t id;              // stored in the mappings, see midi_cc_params.h
  uint8_t inst;            // SCC_I_*
  uint8_t vt;              // SCC_VT_*
  uint8_t arg;             // page row / engine index / Dexed update / voice address ...
  int16_t min, max;
  void* ptr;               // the variable (of instance / key / sample 0)
  uint16_t stride;         // bytes from one instance / sample to the next
  char name[12];
  scc_apply_fn apply;      // pushes the new value to the engine (may be NULL)
};

// value type from the field's type (so the parameter list needs no types)
constexpr uint8_t scc_vt_of(const uint8_t*) { return SCC_VT_U8; }
constexpr uint8_t scc_vt_of(const int8_t*) { return SCC_VT_I8; }
constexpr uint8_t scc_vt_of(const uint16_t*) { return SCC_VT_U16; }
constexpr uint8_t scc_vt_of(const int*) { return SCC_VT_INT; }
constexpr uint8_t scc_vt_of(const bool*) { return SCC_VT_BOOL; }

// engine updates (below)
FLASHMEM static void scc_ap_analog(const scc_param_t& p, uint8_t sub, int16_t v);
FLASHMEM static void scc_ap_trio(const scc_param_t& p, uint8_t sub, int16_t v);
FLASHMEM static void scc_ap_braids(const scc_param_t& p, uint8_t sub, int16_t v);
FLASHMEM  void scc_ap_granular(const scc_param_t& p, uint8_t sub, int16_t v);
FLASHMEM static void scc_ap_dexed(const scc_param_t& p, uint8_t sub, int16_t v);
FLASHMEM static void scc_ap_epiano(const scc_param_t& p, uint8_t sub, int16_t v);
FLASHMEM static void scc_ap_msynth(const scc_param_t& p, uint8_t sub, int16_t v);

// the line types of midi_cc_params.h
// TRIO / ANALOG: the field of instance 1 (trio_osc[0].x), instance 2 is one
// struct further (stride); the preset index is one byte per instance
#define CC_ANALOG_PRESET(id, name) { id, SCC_I_ANALOG, SCC_VT_PRESET_AN, 0, 0, 0, (void*)&as_analog_preset_idx[0], 1, name, NULL }
#define CC_TRIO_PRESET(id, name)   { id, SCC_I_TRIO, SCC_VT_PRESET_TRIO, 0, 0, 0, (void*)&as_trio_preset_idx[0], 1, name, NULL }
#define CC_ANALOG(id, name, lo, hi, field) \
  { id, SCC_I_ANALOG, scc_vt_of(&(field)), 0, lo, hi, (void*)&(field), (uint16_t)sizeof(analog_t), name, scc_ap_analog }
#define CC_TRIO(id, name, lo, hi, field) \
  { id, SCC_I_TRIO, scc_vt_of(&(field)), 0, lo, hi, (void*)&(field), (uint16_t)sizeof(trio_t), name, scc_ap_trio }
#define CC_BRAIDS(id, name, lo, hi, field, row) \
  { id, SCC_I_BRAIDS, scc_vt_of(&(field)), row, lo, hi, (void*)&(field), 0, name, scc_ap_braids }
#define CC_GRANULAR(id, name, lo, hi, field, index) \
  { id, SCC_I_GRANULAR, scc_vt_of(&(field)), index, lo, hi, (void*)&(field), 0, name, scc_ap_granular }
#define CC_DEXED(id, name, lo, hi, member, update) \
  { id, SCC_I_DEXED, scc_vt_of(&configuration.dexed[0].member), update, lo, hi, \
    (void*)&configuration.dexed[0].member, (uint16_t)sizeof(dexed_t), name, scc_ap_dexed }
#define CC_DEXED_FX(id, name, lo, hi, array, update) \
  { id, SCC_I_DEXED, scc_vt_of(&configuration.fx.array[0]), update, lo, hi, \
    (void*)&configuration.fx.array[0], (uint16_t)sizeof(configuration.fx.array[0]), name, scc_ap_dexed }
#define CC_DEXED_VOICE(id, name, lo, hi, address) \
  { id, SCC_I_DEXED, SCC_VT_DXVOICE, (uint8_t)(address), lo, hi, NULL, 0, name, NULL }
#define CC_EPIANO(id, name, lo, hi, field, row) \
  { id, SCC_I_EPIANO, scc_vt_of(&(field)), row, lo, hi, (void*)&(field), 0, name, scc_ap_epiano }
#define CC_MSYNTH(id, name, lo, hi, member, row) \
  { id, SCC_I_MSYNTH, scc_vt_of(&microsynth[0].member), row, lo, hi, \
    (void*)&microsynth[0].member, (uint16_t)sizeof(microsynth_t), name, scc_ap_msynth }
#define CC_DRUM(id, name, lo, hi, member) \
  { id, SCC_I_DRUMS, scc_vt_of(&drum_config[0].member), 0, lo, hi, \
    (void*)&drum_config[0].member, (uint16_t)sizeof(drum_config_t), name, NULL }
#define CC_SDRUM_KNOB(id, name, knob) { id, SCC_I_SDRUMS, SCC_VT_SDKNOB, knob, 0, 127, NULL, 0, name, NULL }
#define CC_SDRUM_PARAM(id, name, lo, hi, param) { id, SCC_I_SDRUMS, SCC_VT_SDPARAM, (uint8_t)(param), lo, hi, NULL, 0, name, NULL }
#define CC_AMBIENT(id, name, param) { id, SCC_I_AMBIENT, SCC_VT_AMB, (uint8_t)(param), 0, 0, NULL, 0, name, NULL }
// main mixer level (0..100) of a strip, read / written through the mixer (UI.cpp mx_cc_get / mx_cc_set)
#define CC_MIXER(id, name, strip) { id, SCC_I_MIXER, SCC_VT_MIXER, (uint8_t)(strip), 0, 100, NULL, 0, name, NULL }

#include "midi_cc_params.h"

#define SCC_NUM ((uint8_t)(sizeof(SCC_PARAMS) / sizeof(SCC_PARAMS[0])))
static_assert(sizeof(SCC_PARAMS) / sizeof(SCC_PARAMS[0]) < MM_NONE, "too many parameters (max 254)");

/* =====================================================================
 *  PARAMETER ACCESS
 * ===================================================================== */
static uint32_t scc_dirty[(sizeof(SCC_PARAMS) / sizeof(SCC_PARAMS[0]) + 31) / 32];
static bool     scc_full_redraw = false;          // a preset was loaded by MIDI

FLASHMEM static inline void scc_mark(uint8_t i) { scc_dirty[i >> 5] |= 1UL << (i & 31); }
FLASHMEM static inline bool scc_marked(uint8_t i) { return scc_dirty[i >> 5] & (1UL << (i & 31)); }
FLASHMEM static bool scc_any_marked()
{
  for (uint8_t w = 0; w < sizeof(scc_dirty) / sizeof(scc_dirty[0]); w++)
    if (scc_dirty[w]) return true;
  return false;
}
FLASHMEM static void scc_unmark_all() { memset(scc_dirty, 0, sizeof scc_dirty); }

// table index of a stored id, MM_NONE if the parameter was removed from the list
FLASHMEM static uint8_t scc_index_of_id(uint8_t id)
{
  for (uint8_t i = 0; i < SCC_NUM; i++)
    if (SCC_PARAMS[i].id == id) return i;
  return MM_NONE;
}

// instances / keys / samples an instrument has
FLASHMEM static uint8_t scc_inst_count(uint8_t inst)
{
  switch (inst) {
  case SCC_I_DEXED:  return NUM_DEXED;
  case SCC_I_MSYNTH: return NUM_MICROSYNTH;
  case SCC_I_ANALOG: return NUM_ANALOG_INST;
  case SCC_I_TRIO:   return NUM_TRIO_INST;
  case SCC_I_DRUMS:  return NUM_DRUMSET_CONFIG - 1;
  case SCC_I_SDRUMS: return AudioSynthDrums::kKeys;
  }
  return 1;
}
FLASHMEM static inline uint8_t scc_nsub(uint8_t i) { return scc_inst_count(SCC_PARAMS[i].inst); }

FLASHMEM static int16_t scc_lo(uint8_t i)
{
  const scc_param_t& p = SCC_PARAMS[i];
  if (p.vt == SCC_VT_AMB) return en_param_info(p.arg)->lo;
  if (p.vt == SCC_VT_PRESET_AN || p.vt == SCC_VT_PRESET_TRIO) return 0;
  return p.min;
}
FLASHMEM static int16_t scc_hi(uint8_t i)
{
  const scc_param_t& p = SCC_PARAMS[i];
  if (p.vt == SCC_VT_AMB) return en_param_info(p.arg)->hi;
  if (p.vt == SCC_VT_PRESET_AN) return ANALOG_NPRESETS - 1;
  if (p.vt == SCC_VT_PRESET_TRIO) return TRIO_NPRESETS - 1;
  return p.max;
}

FLASHMEM static inline void* scc_addr(const scc_param_t& p, uint8_t sub)
{
  return (uint8_t*)p.ptr + (uint32_t)p.stride * sub;
}

FLASHMEM static int16_t scc_get(uint8_t i, uint8_t sub)
{
  if (i >= SCC_NUM) return 0;
  const scc_param_t& p = SCC_PARAMS[i];
  if (sub >= scc_inst_count(p.inst)) sub = 0;
  switch (p.vt) {
  case SCC_VT_DXVOICE: return MicroDexed[sub]->getVoiceDataElement(p.arg);
  case SCC_VT_SDKNOB:  return synth_drums().knob(sub, p.arg);
  case SCC_VT_SDPARAM: return synth_drums().keyParam(sub, (AudioSynthDrums::KeyParam)p.arg);
  case SCC_VT_AMB:     return ag_par[p.arg];
  case SCC_VT_MIXER:   return mx_cc_get(p.arg);
  case SCC_VT_I8:     return *(const int8_t*)scc_addr(p, sub);
  case SCC_VT_U16:     return (int16_t)*(const uint16_t*)scc_addr(p, sub);
  case SCC_VT_INT:     return (int16_t)*(const int*)scc_addr(p, sub);
  case SCC_VT_BOOL:    return *(const bool*)scc_addr(p, sub) ? 1 : 0;
  default:             return *(const uint8_t*)scc_addr(p, sub);
  }
}

// "ANALOG CUT", "DX2 CUTOFF", "SMP37 DECAY", "SD3 SNAPPY" ...
FLASHMEM static void scc_name(uint8_t i, uint8_t sub, char* buf, uint8_t len)
{
  if (i >= SCC_NUM) {
    strlcpy(buf, PSTR("-- REMOVED --"), len);
    return;
  }
  const scc_param_t& p = SCC_PARAMS[i];
  char pre[8];
  switch (p.inst) {
  // instance digit as one character (sub is 0 / 1): "ANALOG1", "TRIO2"
  case SCC_I_ANALOG:   strlcpy(pre, PSTR("ANALOG"), sizeof pre); pre[6] = (char)('1' + (sub & 1)); pre[7] = 0; break;
  case SCC_I_TRIO:     strlcpy(pre, PSTR("TRIO"), sizeof pre);   pre[4] = (char)('1' + (sub & 1)); pre[5] = 0; break;
  case SCC_I_BRAIDS:   strlcpy(pre, PSTR("BRAIDS"), sizeof pre); break;
  case SCC_I_GRANULAR: strlcpy(pre, PSTR("GRAN"), sizeof pre); break;
  case SCC_I_DEXED:    snprintf_P(pre, sizeof pre, PSTR("DX%u"), (unsigned)(sub + 1)); break;
  case SCC_I_EPIANO:   strlcpy(pre, PSTR("EP"), sizeof pre); break;
  case SCC_I_MSYNTH:   snprintf_P(pre, sizeof pre, PSTR("MS%u"), (unsigned)(sub + 1)); break;
  case SCC_I_DRUMS:    snprintf_P(pre, sizeof pre, PSTR("SMP%u"), (unsigned)sub); break;
  case SCC_I_SDRUMS:   snprintf_P(pre, sizeof pre, PSTR("SD%u"), (unsigned)(sub + 1)); break;
  case SCC_I_MIXER:    strlcpy(pre, PSTR("MIX"), sizeof pre); break;
  default:            strlcpy(pre, PSTR("AMB"), sizeof pre); break;
  }
  if (p.vt == SCC_VT_SDKNOB && sub < AudioSynthDrums::kKeys) {
    // the knob as the key's model names it
    const char* kn = AudioSynthDrums::knobName(synth_drums().model(sub), p.arg);
    if (kn && kn[0]) {
      char k[12];
      strlcpy(k, kn, sizeof k);
      for (char* c = k; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
      snprintf_P(buf, len, PSTR("%s %s"), pre, k);
      return;
    }
  }
  snprintf_P(buf, len, PSTR("%s %s"), pre, p.name);
}

// the Ambient Garden borrows Braids and Dexed while its page is open: only act there
FLASHMEM static inline bool scc_ambient_open()
{
  return LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_ambient_garden);
}

// write a value, push it to the engine, flag the UI. True if it changed.
FLASHMEM static bool scc_set(uint8_t i, uint8_t sub, int16_t v)
{
  if (i >= SCC_NUM) return false;
  const scc_param_t& p = SCC_PARAMS[i];
  if (sub >= scc_inst_count(p.inst)) return false;
  v = constrain(v, scc_lo(i), scc_hi(i));
  if (scc_get(i, sub) == v) return false;          // CC jitter: no engine update

  switch (p.vt) {
  case SCC_VT_PRESET_AN:
    *(uint8_t*)scc_addr(p, sub) = (uint8_t)v;
    as_apply_analog_preset(sub, (uint8_t)v);
    scc_full_redraw = true;
    return true;
  case SCC_VT_PRESET_TRIO:
    *(uint8_t*)scc_addr(p, sub) = (uint8_t)v;
    as_apply_trio_preset(sub, (uint8_t)v);
    scc_full_redraw = true;
    return true;
  case SCC_VT_DXVOICE:
    MicroDexed[sub]->setVoiceDataElement(p.arg, (uint8_t)v);   // refreshes the voice itself
    break;
  case SCC_VT_SDKNOB: {
    AudioSynthDrums& d = synth_drums();
    const uint8_t model = d.model(sub);
    // knobs the key's model does not use, and the sample slot knob, are left alone
    if (p.arg >= AudioSynthDrums::knobCount(model) || AudioSynthDrums::sampleKnob(model) == (int8_t)p.arg)
      return false;
    d.setKnob(sub, p.arg, (uint8_t)v);
    break;
  }
  case SCC_VT_SDPARAM:
    synth_drums().setKeyParam(sub, (AudioSynthDrums::KeyParam)p.arg, (uint8_t)v);
    break;
  case SCC_VT_AMB:
    if (!scc_ambient_open()) return false;
    ag_set(p.arg, v);
    break;
  case SCC_VT_MIXER:
    if (!mx_cc_set(p.arg, v)) return false;
    break;
  case SCC_VT_I8:   *(int8_t*)scc_addr(p, sub) = (int8_t)v; break;
  case SCC_VT_U16:  *(uint16_t*)scc_addr(p, sub) = (uint16_t)v; break;
  case SCC_VT_INT:  *(int*)scc_addr(p, sub) = v; break;
  case SCC_VT_BOOL: *(bool*)scc_addr(p, sub) = v != 0; break;
  default:          *(uint8_t*)scc_addr(p, sub) = (uint8_t)v; break;
  }
  if (p.apply) p.apply(p, sub, v);
  scc_mark(i);
  return true;
}

// MIDI 0..127 -> parameter range
FLASHMEM static void scc_set_from_cc(uint8_t i, uint8_t sub, uint8_t ccval)
{
  if (i >= SCC_NUM) return;
  const int16_t lo = scc_lo(i), hi = scc_hi(i);
  scc_set(i, sub, lo + (int16_t)(((int32_t)ccval * (hi - lo) + 63) / 127));
}

/* --- engine updates ------------------------------------------------------ */
FLASHMEM static void scc_ap_analog(const scc_param_t&, uint8_t sub, int16_t)
{
  analog_update_instance(sub);
  as_state |= AS_DIRTY_AN;
}

FLASHMEM static void scc_ap_trio(const scc_param_t&, uint8_t sub, int16_t)
{
  trio_update_instance(sub);
  as_state |= AS_DIRTY_TRI;
}

FLASHMEM static void scc_ap_braids(const scc_param_t& p, uint8_t, int16_t)
{
  braids_update_setting(p.arg);
}

FLASHMEM  void scc_ap_granular(const scc_param_t& p, uint8_t, int16_t v)
{
#ifdef GRANULAR
  granular_set_param_value(p.arg, v);
#endif
}

FLASHMEM static void scc_ap_dexed(const scc_param_t& p, uint8_t i, int16_t v)
{
  dexed_t& dx = configuration.dexed[i];
  switch (p.arg) {
  case DXA_VOLUME:
    MicroDexed[i]->setGain(midi_volume_transform(map(v, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127)));
    break;
  case DXA_PAN:
    if (configuration.sys.mono == 0)
      dexed_mono2stereo[i]->panorama(mapfloat(v, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
    break;
  case DXA_TRANSPOSE:
    MicroDexed[i]->setTranspose(v);
    MicroDexed[i]->notesOff();
    break;
  case DXA_TUNE:
    MicroDexed[i]->setMasterTune((int((dx.tune - 100) / 100.0 * 0x4000) << 11) * (1.0 / 12));
    MicroDexed[i]->doRefreshVoice();
    break;
  case DXA_PORTA:
    MicroDexed[i]->setPortamento(dx.portamento_mode, dx.portamento_glissando, dx.portamento_time);
    break;
  case DXA_MONO:
    MicroDexed[i]->setMonoMode(v);
    break;
  case DXA_CUTOFF:
    MicroDexed[i]->setFilterCutoff(mapfloat(v, FILTER_CUTOFF_MIN, FILTER_CUTOFF_MAX, 1.0, 0.0));
    break;
  case DXA_RESO:
    MicroDexed[i]->setFilterResonance(mapfloat(v, FILTER_RESONANCE_MIN, FILTER_RESONANCE_MAX, 1.0, 0.0));
    break;
  case DXA_CH_FREQ:
    chorus_modulator[i]->frequency(v / 20.0);
    break;
  case DXA_CH_WAVE:
    chorus_modulator[i]->begin(v == 1 ? WAVEFORM_SINE : WAVEFORM_TRIANGLE);
    break;
  case DXA_CH_DEPTH:
    chorus_modulator[i]->amplitude(v / 100.0);
    break;
  case DXA_CH_LEVEL:
    dexed_chorus_mixer_r[i].gain(1, mapfloat(v, CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, 0.0, 0.5));
    dexed_chorus_mixer_l[i].gain(1, mapfloat(v, CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, 0.0, 0.5));
    break;
  case DXA_REVERB:
    reverb_mixer_r.gain(i, volume_transform(mapfloat(v, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
    reverb_mixer_l.gain(i, volume_transform(mapfloat(v, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
    break;
  case DXA_DELAY1:
    global_delay_in_mixer[0]->gain(i, mapfloat(v, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));
    break;
  case DXA_DELAY2:
    global_delay_in_mixer[1]->gain(i, mapfloat(v, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));
    break;
  default:
    break;
  }
}

// the same engine calls as update_selective_values_epiano()
FLASHMEM static void scc_ap_epiano(const scc_param_t& p, uint8_t, int16_t)
{
  const epiano_t& e = configuration.epiano;
  const fx_t& fx = configuration.fx;
  switch (p.arg) {
  case 0:  ep.setVolume(mapfloat(e.sound_intensity, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 1.0)); break;
  case 1:  ep_stereo_panorama.panorama(mapfloat(e.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0)); break;
  case 3:  ep.setDecay(mapfloat(e.decay, EP_DECAY_MIN, EP_DECAY_MAX, 0, 1.0)); break;
  case 4:  ep.setRelease(mapfloat(e.release, EP_RELEASE_MIN, EP_RELEASE_MAX, 0, 1.0)); break;
  case 5:  ep.setHardness(mapfloat(e.hardness, EP_HARDNESS_MIN, EP_HARDNESS_MAX, 0, 1.0)); break;
  case 6:  ep.setTreble(mapfloat(e.treble, EP_TREBLE_MIN, EP_TREBLE_MAX, 0, 1.0)); break;
  case 7:  ep.setStereo(mapfloat(e.stereo, EP_STEREO_MIN, EP_STEREO_MAX, 0, 1.0)); break;
  case 8:  ep.setTune(mapfloat(e.tune, EP_TUNE_MIN, EP_TUNE_MAX, 0.0, 1.0)); break;
  case 9:  ep.setDetune(mapfloat(e.detune, EP_DETUNE_MIN, EP_DETUNE_MAX, 0, 1.0)); break;
  case 10: ep.setPolyphony(e.polyphony); break;
  case 11: ep.setVelocitySense(mapfloat(e.velocity_sense, EP_VELOCITY_SENSE_MIN, EP_VELOCITY_SENSE_MAX, 0, 1.0)); break;
  case 12: ep.setOverdrive(mapfloat(e.overdrive, EP_OVERDRIVE_MIN, EP_OVERDRIVE_MAX, 0, 1.0)); break;
  case 13: ep.setPanTremolo(e.pan_tremolo == 0 ? 0.0 : mapfloat(e.pan_tremolo, EP_PAN_TREMOLO_MIN, EP_PAN_TREMOLO_MAX, 0.0, 1.0)); break;
  case 14: ep.setPanLFO(e.pan_lfo == 0 ? 0.0 : mapfloat(e.pan_lfo, EP_PAN_LFO_MIN, EP_PAN_LFO_MAX, 0.0, 1.0)); break;
  case 15: ep_chorus_modulator.frequency(fx.ep_chorus_frequency / 10.0); break;
  case 16: ep_chorus_modulator.begin(fx.ep_chorus_waveform == 1 ? WAVEFORM_SINE : WAVEFORM_TRIANGLE); break;
  case 17: ep_chorus_modulator.amplitude(mapfloat(fx.ep_chorus_depth, EP_CHORUS_DEPTH_MIN, EP_CHORUS_DEPTH_MAX, 0.0, 1.0)); break;
  case 18:
    ep_chorus_mixer_r.gain(1, mapfloat(fx.ep_chorus_level, EP_CHORUS_LEVEL_MIN, EP_CHORUS_LEVEL_MAX, 0.0, 0.5));
    ep_chorus_mixer_l.gain(1, mapfloat(fx.ep_chorus_level, EP_CHORUS_LEVEL_MIN, EP_CHORUS_LEVEL_MAX, 0.0, 0.5));
    break;
  case 19:
    global_delay_in_mixer[0]->gain(7, mapfloat(fx.ep_delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));
    global_delay_in_mixer[0]->gain(8, mapfloat(fx.ep_delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));
    break;
  case 20:
    global_delay_in_mixer[1]->gain(7, mapfloat(fx.ep_delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));
    global_delay_in_mixer[1]->gain(8, mapfloat(fx.ep_delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));
    break;
  case 21:
    reverb_mixer_r.gain(REVERB_MIX_CH_EPIANO, volume_transform(mapfloat(fx.ep_reverb_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
    reverb_mixer_l.gain(REVERB_MIX_CH_EPIANO, volume_transform(mapfloat(fx.ep_reverb_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
    break;
  default:   // transpose: read at every note-on
    break;
  }
}

FLASHMEM static void scc_ap_msynth(const scc_param_t&, uint8_t sub, int16_t)
{
  microsynth_update_all_settings(sub);
}

/* =====================================================================
 *  MAPPING TABLE HELPERS (custom_midi_map[])
 * ===================================================================== */
FLASHMEM static bool mm_slot_used(uint8_t c)
{
  const uint8_t t = custom_midi_map[c].type;
  return t >= MM_TYPE_NOTE_DRUM && t <= MM_TYPE_CC_SYNTH;
}

FLASHMEM static void mm_clear_slot(uint8_t c)
{
  custom_midi_map[c].type = MM_TYPE_EMPTY;
  custom_midi_map[c].channel = 0;
  custom_midi_map[c].in = 0;
  custom_midi_map[c].out = 0;
  custom_midi_map[c].sub = 0;
}

FLASHMEM static uint8_t mm_find_free()
{
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
    if (!mm_slot_used(c)) return c;
  return MM_NONE;
}

FLASHMEM static uint8_t scc_slot_for_param(uint8_t id, uint8_t sub)
{
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
    if (custom_midi_map[c].type == MM_TYPE_CC_SYNTH && custom_midi_map[c].out == id && custom_midi_map[c].sub == sub)
      return c;
  return MM_NONE;
}

// channel 0 in the entry = any input channel
FLASHMEM static uint8_t scc_slot_for_cc(uint8_t ch, uint8_t cc)
{
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++) {
    const custom_midi_map_t& m = custom_midi_map[c];
    if (m.type == MM_TYPE_CC_SYNTH && m.in == cc && (m.channel == 0 || m.channel == ch))
      return c;
  }
  return MM_NONE;
}

// CCs that must never be learned: bank select, MDT remote control (20-31),
// (N)RPN, sequencer start/stop, channel mode messages
FLASHMEM static bool mm_cc_learnable(uint8_t cc)
{
  if (cc == 0 || cc == 32) return false;
  if (cc >= 20 && cc <= 31) return false;
  if (cc >= 96 && cc <= 101) return false;
  if (cc == 115) return false;
  if (cc >= 120) return false;
  return true;
}

/* =====================================================================
 *  STATUS LINE: centre of the bottom help line
 *  Fixed width, so helptext_c() doesn't wipe the left/right help texts.
 *  Written from the MIDI handler, drawn by the control-rate tick.
 * ===================================================================== */
#define MM_STATUS_W 28
static char mm_status_buf[MM_STATUS_W + 1] DMAMEM;   // RAM2: always written before it is read
static bool mm_status_pending = false;
static bool mm_status_visible = false;
static elapsedMillis mm_status_age;

FLASHMEM static void mm_status(const char* fmt, ...)
{
  char tmp[48];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(tmp, sizeof tmp, fmt, ap);
  va_end(ap);
  uint8_t l = strlen(tmp);
  if (l > MM_STATUS_W) l = MM_STATUS_W;
  const uint8_t pad = (MM_STATUS_W - l) / 2;
  memset(mm_status_buf, ' ', MM_STATUS_W);
  memcpy(mm_status_buf + pad, tmp, l);
  mm_status_buf[MM_STATUS_W] = '\0';
  mm_status_pending = true;
}

FLASHMEM static void mm_status_draw_blank()
{
  memset(mm_status_buf, ' ', MM_STATUS_W);
  mm_status_buf[MM_STATUS_W] = '\0';
  helptext_c(mm_status_buf);
  mm_status_pending = false;
  mm_status_visible = false;
}

/* =====================================================================
 *  PAGES: which parameter is selected, and realtime redraw
 * ===================================================================== */
enum : uint8_t {
  PG_NONE = 0, PG_MAPPINGS, PG_ANALOG, PG_BRAIDS, PG_GRANULAR, PG_DX_SELECT, PG_DEXED_ED, PG_DX_VOICE, PG_DX_CUTOFF,
  PG_DX_RESO, PG_EPIANO, PG_MSYNTH, PG_DRUMS, PG_SDRUMS, PG_AMBIENT,
  PG_NI,                         // the new interface (new_ui.h, NEW_INTERFACE)
  PG_MIXER                       // the main mixer (UI.cpp UI_func_mixer)
};

// The Dexed voice page (UI_func_voice_select) numbers its rows itself:
// { page row, parameter id of midi_cc_params.h }. A row whose id was removed
// from the parameter list just can't be mapped any more.
static const uint8_t SCC_DX_SELECT_ROWS[][2] PROGMEM = {
  { 4, 85 },    // VOLUME
  { 5, 87 },    // TRANSP.
  { 6, 86 },    // PAN
  { 12, 99 },   // CHORUS (level)
  { 13, 101 },  // DELAY1
  { 14, 102 },  // DELAY2
  { 15, 100 },  // REVERB
};
#define SCC_DX_SELECT_NROWS (sizeof(SCC_DX_SELECT_ROWS) / sizeof(SCC_DX_SELECT_ROWS[0]))

FLASHMEM static uint8_t scc_dx_select_param(uint8_t row)     // page row -> table index
{
  for (uint8_t r = 0; r < SCC_DX_SELECT_NROWS; r++)
    if (SCC_DX_SELECT_ROWS[r][0] == row) return scc_index_of_id(SCC_DX_SELECT_ROWS[r][1]);
  return MM_NONE;
}

FLASHMEM static uint8_t scc_dx_select_row(uint8_t id)        // parameter id -> page row
{
  for (uint8_t r = 0; r < SCC_DX_SELECT_NROWS; r++)
    if (SCC_DX_SELECT_ROWS[r][1] == id) return SCC_DX_SELECT_ROWS[r][0];
  return MM_NONE;
}

// the voice page's values only (its own loop calls the same at the end)
FLASHMEM static void scc_voice_select_values()
{
  print_voice_settings_in_dexed_voice_select(false, false);
}

// the voice page shows its normal rows (no keyboard, name editor, categories, live mod)
FLASHMEM static inline bool scc_voice_select_plain()
{
  return seq.cycle_touch_element == 0 && !category_mode_active && dexed_live_mod.active_button == 0;
}

#ifdef NEW_INTERFACE
// defined in new_ui.h (included after this file):
//   the SCC parameter the new interface has selected (knob grid of a track's
//   SOUND page); false when the selection is no SCC parameter
bool ni_scc_selection(uint8_t& idx, uint8_t& sub);
//   a message in the new interface's hint line
void ni_scc_msg(const char* m);
#endif

FLASHMEM static uint8_t scc_page()
{
  const uint8_t id = LCDML.FUNC_getID();
#define SCC_PG(fn, pg) if (id == LCDML.OTHER_getIDFromFunction(fn)) return pg
  SCC_PG(UI_func_custom_mappings, PG_MAPPINGS);
  SCC_PG(UI_func_mixer, PG_MIXER);
#ifdef NEW_INTERFACE
  SCC_PG(UI_func_ni_main, PG_NI);
#endif
  SCC_PG(UI_func_analog_synths, PG_ANALOG);
  SCC_PG(UI_func_braids, PG_BRAIDS);
  SCC_PG(UI_func_granular, PG_GRANULAR);
  SCC_PG(UI_func_voice_select, PG_DX_SELECT);
  SCC_PG(UI_func_dexed_audio, PG_DEXED_ED);
  SCC_PG(UI_func_dexed_setup, PG_DEXED_ED);
  SCC_PG(UI_func_voice_editor, PG_DX_VOICE);
  SCC_PG(UI_func_filter_cutoff, PG_DX_CUTOFF);
  SCC_PG(UI_func_filter_resonance, PG_DX_RESO);
  SCC_PG(UI_func_epiano, PG_EPIANO);
  SCC_PG(UI_func_microsynth, PG_MSYNTH);
  SCC_PG(UI_func_drums, PG_DRUMS);
  SCC_PG(UI_func_synth_drums, PG_SDRUMS);
  SCC_PG(UI_func_ambient_garden, PG_AMBIENT);
#undef SCC_PG
  return PG_NONE;
}

// pages whose bottom line is free for the status text
FLASHMEM static bool scc_page_has_status(uint8_t pg)
{
  switch (pg) {
  case PG_MAPPINGS: case PG_DEXED_ED: case PG_GRANULAR: return true;
  case PG_ANALOG:   return !as_is_open();       // the virtual keyboard owns the bottom line
  case PG_DX_SELECT: return scc_voice_select_plain();
  }
  return false;
}

// pages whose centre is taken by long help texts: the status replaces the right help text
FLASHMEM static inline bool scc_status_right(uint8_t pg)
{
  return pg == PG_DX_SELECT;
}

// a page where auto-learn works
FLASHMEM static inline bool scc_page_learns(uint8_t pg)
{
  return pg != PG_NONE && pg != PG_MAPPINGS && pg != PG_DX_CUTOFF && pg != PG_DX_RESO;
}

FLASHMEM static uint8_t scc_find(uint8_t inst, uint8_t vt, uint8_t arg)
{
  for (uint8_t i = 0; i < SCC_NUM; i++)
    if (SCC_PARAMS[i].inst == inst && SCC_PARAMS[i].vt == vt && SCC_PARAMS[i].arg == arg) return i;
  return MM_NONE;
}

// a page row of a legacy page (Braids, EPiano, MicroSynth)
FLASHMEM static uint8_t scc_find_row(uint8_t inst, uint8_t row)
{
  for (uint8_t i = 0; i < SCC_NUM; i++)
    if (SCC_PARAMS[i].inst == inst && SCC_PARAMS[i].ptr != NULL && SCC_PARAMS[i].arg == row) return i;
  return MM_NONE;
}

// the editor value pointer of an editor based page (of instance sub)
FLASHMEM static uint8_t scc_find_ptr(const void* ptr, uint8_t inst_a, uint8_t inst_b = MM_NONE, uint8_t sub = 0)
{
  if (ptr == NULL) return MM_NONE;
  for (uint8_t i = 0; i < SCC_NUM; i++) {
    const scc_param_t& p = SCC_PARAMS[i];
    if (p.ptr && scc_addr(p, sub) == ptr && (p.inst == inst_a || p.inst == inst_b)) return i;
  }
  return MM_NONE;
}

// the main mixer: the parameter of the selected strip. The instrument strips
// take the instrument's own VOLUME / LEVEL (the same mapping as learned on the
// instrument's page), the others the MIXER lines of midi_cc_params.h.
FLASHMEM static bool scc_mixer_selection(uint8_t& idx, uint8_t& sub)
{
  enum : uint8_t {           // ids of midi_cc_params.h (they never change)
    ID_ANALOG_LEVEL = 17, ID_TRIO_LEVEL = 41, ID_BRAIDS_LEVEL = 47, ID_DX_VOLUME = 85,
    ID_EP_VOLUME = 116, ID_MS_VOLUME = 138
  };
  const uint8_t s = mx.sel;
  uint8_t id = MM_NONE;
  sub = 0;
  const mdt_engine* e = (s < ENGINE_COUNT) ? engine_get(s) : NULL;   // strip id: the engine row (UI.cpp)
  switch (e ? e->kind : 0xFF) {
  case ENGINE_DEXED:      id = ID_DX_VOLUME; sub = e->instance; break;
  case ENGINE_EPIANO:     id = ID_EP_VOLUME; break;
  case ENGINE_MICROSYNTH: id = ID_MS_VOLUME; sub = e->instance; break;
  case ENGINE_BRAIDS:     id = ID_BRAIDS_LEVEL; break;
  case ENGINE_TRIO:       id = ID_TRIO_LEVEL; sub = e->instance; break;
  case ENGINE_ANALOG:     id = ID_ANALOG_LEVEL; sub = e->instance; break;
  default:                                             // MIXER lines: arg = the strip
    for (uint8_t i = 0; i < SCC_NUM; i++)
      if (SCC_PARAMS[i].vt == SCC_VT_MIXER && SCC_PARAMS[i].arg == s) { idx = i; return true; }
    break;
  }
  idx = (id == MM_NONE) ? MM_NONE : scc_index_of_id(id);
  return idx != MM_NONE;
}

// the parameter (table index + instance/key/sample) the page has selected
FLASHMEM static bool scc_page_selection(uint8_t pg, uint8_t& idx, uint8_t& sub)
{
  const uint8_t sel = generic_temp_select_menu;
  idx = MM_NONE;
  sub = 0;
  switch (pg) {
  case PG_ANALOG:                     // the instance the page shows
    sub = as_inst;
    idx = scc_find_ptr(ui.selectedValuePtr(), SCC_I_ANALOG, SCC_I_TRIO, sub);
    break;
  case PG_GRANULAR:
    idx = scc_find_ptr(ui.selectedValuePtr(), SCC_I_GRANULAR);
    break;
  case PG_DEXED_ED:
    idx = scc_find_ptr(ui.selectedValuePtr(), SCC_I_DEXED);
    sub = selected_instance_id;
    break;
  case PG_DRUMS:
    idx = scc_find_ptr(ui.selectedValuePtr(), SCC_I_DRUMS);
    sub = activeSample;
    break;
  case PG_DX_SELECT:
    if (scc_voice_select_plain())
      idx = scc_dx_select_param(sel);
    sub = selected_instance_id;
    break;
  case PG_DX_VOICE:
    // UI_func_voice_editor(): 0 instance, 1..19 voice parameters, 20 operator, 21.. operator parameters
    if (sel >= 1 && sel - 1 < num_voice_params)
      idx = scc_find(SCC_I_DEXED, SCC_VT_DXVOICE, sel - 1 + DEXED_VOICE_OFFSET);
    else if (sel >= 2 + num_voice_params)
      idx = scc_find(SCC_I_DEXED, SCC_VT_DXVOICE, sel - 2 - num_voice_params + current_voice_op * num_voice_op_params);
    sub = selected_instance_id;
    break;
  case PG_BRAIDS:
    idx = scc_find_row(SCC_I_BRAIDS, sel);
    break;
  case PG_EPIANO:
    idx = scc_find_row(SCC_I_EPIANO, sel);
    break;
  case PG_MSYNTH:
    idx = scc_find_row(SCC_I_MSYNTH, sel);
    sub = microsynth_selected_instance;
    break;
  case PG_SDRUMS: {
    using namespace synth_page;
    sub = key;
    if (sel >= kFirstKnob && sel < kFirstKnob + knobs) {
      if ((int8_t)(sel - kFirstKnob) != built_sk)           // (the sample row is not a knob)
        idx = scc_find(SCC_I_SDRUMS, SCC_VT_SDKNOB, sel - kFirstKnob);
    }
    else if (sel >= firstParam() && sel - firstParam() < (int)(sizeof(kParams) / sizeof(kParams[0])))
      idx = scc_find(SCC_I_SDRUMS, SCC_VT_SDPARAM, (uint8_t)kParams[sel - firstParam()]);
    break;
  }
  case PG_AMBIENT:
    if (sel < sizeof(AG_EDITOR_PARAM) && AG_EDITOR_PARAM[sel] != 0xFF)
      idx = scc_find(SCC_I_AMBIENT, SCC_VT_AMB, AG_EDITOR_PARAM[sel]);
    break;
#ifdef NEW_INTERFACE
  case PG_NI:
    if (!ni_scc_selection(idx, sub)) { idx = MM_NONE; sub = 0; }
    break;
#endif
  case PG_MIXER:
    if (!scc_mixer_selection(idx, sub)) { idx = MM_NONE; sub = 0; }
    break;
  default:
    break;
  }
  return idx != MM_NONE;
}

// force one row of a legacy page to redraw (menu_item_check() in UI.cpp)
FLASHMEM static void scc_redraw_row(uint8_t row, void (*update)(void))
{
  menu_item_force = row;
  update();
  menu_item_force = -1;
}

// the parameters changed by MIDI: redraw what the current page shows of them
FLASHMEM static void scc_page_redraw(uint8_t pg)
{
  if (!scc_full_redraw && !scc_any_marked())
    return;

  if (pg == PG_ANALOG && scc_full_redraw) {
    ui.draw_editors(true);
    as_state |= AS_DIRTY_AN | AS_DIRTY_TRI;
  }
  else {
    bool all = false, cutoff = false, reso = false;
    for (uint8_t i = 0; i < SCC_NUM; i++) {
      if (!scc_marked(i)) continue;
      const scc_param_t& p = SCC_PARAMS[i];
      switch (pg) {
      case PG_ANALOG:
        if ((p.inst == SCC_I_ANALOG || p.inst == SCC_I_TRIO) && p.ptr) ui.redrawEditorByValue(scc_addr(p, as_inst));
        break;
      case PG_GRANULAR:
        if (p.inst == SCC_I_GRANULAR) ui.redrawEditorByValue(p.ptr);
        break;
      case PG_DRUMS:
        if (p.inst == SCC_I_DRUMS) ui.redrawEditorByValue(p.ptr);
        break;
      case PG_DEXED_ED:
        if (p.inst == SCC_I_DEXED && p.ptr) ui.redrawEditorByValue(p.ptr);
        break;
      case PG_DX_SELECT:
        if (p.inst == SCC_I_DEXED && seq.cycle_touch_element != 2) {   // (2: the voice name editor)
          const uint8_t row = scc_dx_select_row(p.id);
          if (row != MM_NONE) scc_redraw_row(row, scc_voice_select_values);
        }
        break;
      case PG_DX_VOICE:
        if (p.vt == SCC_VT_DXVOICE) all = true;
        break;
      case PG_DX_CUTOFF:
        if (p.inst == SCC_I_DEXED && p.arg == DXA_CUTOFF && p.ptr) cutoff = true;
        break;
      case PG_DX_RESO:
        if (p.inst == SCC_I_DEXED && p.arg == DXA_RESO && p.ptr) reso = true;
        break;
      case PG_SDRUMS:
        if (p.inst == SCC_I_SDRUMS) all = true;
        break;
      case PG_AMBIENT:
        if (p.vt == SCC_VT_AMB)
          for (uint8_t e = 0; e < sizeof(AG_EDITOR_PARAM); e++)
            if (AG_EDITOR_PARAM[e] == p.arg) ui.redrawEditor(e);
        break;
      case PG_BRAIDS:
        if (p.inst == SCC_I_BRAIDS) scc_redraw_row(p.arg, update_selective_values_braids);
        break;
      case PG_EPIANO:
        if (p.inst == SCC_I_EPIANO) scc_redraw_row(p.arg, update_selective_values_epiano);
        break;
      case PG_MSYNTH:
        if (p.inst == SCC_I_MSYNTH) scc_redraw_row(p.arg, update_selective_values_microsynth);
        break;
      default:
        break;
      }
    }
    if (all) ui.draw_editors(true);
    if (cutoff || reso) {          // the single value pages redraw from their loop
      LCDML.OTHER_updateFunc();
      LCDML.loop_menu();
    }
  }
#ifdef GRANULAR
  if (pg == PG_GRANULAR) granular_page_refresh_waveform();
#endif
  scc_full_redraw = false;
  scc_unmark_all();
}

/* =====================================================================
 *  MIDI INPUT - called from handleControlChangeDevice()
 *  returns true if the CC was used (learned or mapped) and must not be
 *  processed any further
 * ===================================================================== */
FLASHMEM bool scc_handle_midi_cc(uint8_t ch, uint8_t cc, uint8_t val)
{
  const uint8_t pg = scc_page();
  char name[24];

  // 1) auto-learn on the page that shows the parameter
  if (scc_page_learns(pg) && (!SCC_LEARN_NEEDS_EDIT_MODE || global_edit_state)) {
    uint8_t i, sub;
    if (!scc_page_selection(pg, i, sub)) {
      mm_status(PSTR("THIS FIELD CAN'T BE MAPPED"));          // the CC is not stolen
    }
    else if (!mm_cc_learnable(cc)) {
      mm_status(PSTR("CC%d IS RESERVED"), cc);
    }
    else {
      const uint8_t id = SCC_PARAMS[i].id;
      uint8_t slot = scc_slot_for_cc(ch, cc);
      if (slot == MM_NONE || custom_midi_map[slot].out != id || custom_midi_map[slot].sub != sub) {
        // one CC per parameter, one parameter per CC
        for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++) {
          const custom_midi_map_t& m = custom_midi_map[c];
          const bool same_param = m.type == MM_TYPE_CC_SYNTH && m.out == id && m.sub == sub;
          const bool same_cc = m.in == cc &&
            ((m.type == MM_TYPE_CC_SYNTH && (m.channel == 0 || m.channel == ch)) || m.type == MM_TYPE_CC_DEXED);
          if (same_param || same_cc)
            mm_clear_slot(c);
        }
        slot = mm_find_free();
        if (slot == MM_NONE) {
          mm_status(PSTR("ALL %d MAPPINGS USED"), NUM_CUSTOM_MIDI_MAPPINGS);
          return true;
        }
        custom_midi_map[slot].type = MM_TYPE_CC_SYNTH;
        custom_midi_map[slot].channel = ch;
        custom_midi_map[slot].in = cc;
        custom_midi_map[slot].out = id;
        custom_midi_map[slot].sub = sub;
        scc_set_from_cc(i, sub, val);
        scc_name(i, sub, name, sizeof name);
        mm_status(PSTR("MAPPED CC%d>%s"), cc, name);
        return true;
      }
    }
  }

  // 2) mapped CC: control the parameter
  const uint8_t slot = scc_slot_for_cc(ch, cc);
  if (slot != MM_NONE) {
    const uint8_t i = scc_index_of_id(custom_midi_map[slot].out);
    const uint8_t sub = custom_midi_map[slot].sub;
    if (i < SCC_NUM) {
      if (SCC_PARAMS[i].vt == SCC_VT_AMB && !scc_ambient_open())
        return true;                                    // the garden only listens while its page is open
      scc_set_from_cc(i, sub, val);
      if (scc_page_has_status(pg)) {
        scc_name(i, sub, name, sizeof name);
        mm_status(PSTR("CC%d %s %d"), cc, name, scc_get(i, sub));
      }
    }
    return true;   // an entry without a (valid) destination still swallows its CC
  }

  // 3) hint
  if (scc_page_learns(pg) && !global_edit_state && mm_cc_learnable(cc))
    mm_status(PSTR("CC%d: EDIT A VALUE TO MAP"), cc);
  return false;
}

/* =====================================================================
 *  CONTROL RATE TICK (pages other than the mappings page)
 * ===================================================================== */
static uint8_t scc_last_pg = PG_NONE;
static uint8_t scc_last_sel = MM_NONE;
static uint8_t scc_last_edit = MM_NONE;
static uint8_t scc_last_sub = MM_NONE;

// the status text was drawn with another length before: helptext_c() cleared the
// whole line, so draw the side texts again
FLASHMEM static void scc_restore_side_texts(uint8_t pg)
{
  if (!(touch_button_back_page() || legacy_touch_button_back_page()))
    helptext_l(back_text);
  if (pg == PG_ANALOG)
    helptext_r(F("EDIT VALUE"));
}

// the status in place of the right help text (scc_status_right()); blank: the page's own help
FLASHMEM static void scc_status_draw_right(uint8_t pg, bool blank)
{
  char t[MM_STATUS_W + 1];
  uint8_t a = 0, b = MM_STATUS_W;
  if (!blank) {
    while (a < b && mm_status_buf[a] == ' ') a++;
    while (b > a && mm_status_buf[b - 1] == ' ') b--;
  }
  memcpy(t, mm_status_buf + a, b - a);
  t[blank ? 0 : b - a] = '\0';
  if (t[0])
    helptext_r(t);
  else if (pg == PG_DX_SELECT)
    print_voice_select_default_help();
}

FLASHMEM static void mm_status_tick(uint8_t pg)
{
  if (mm_status_pending) {
    mm_status_pending = false;
    if (scc_status_right(pg)) {
      scc_status_draw_right(pg, false);
    }
    else {
      const bool wiped = ts.old_helptext_length[2] != MM_STATUS_W;
      helptext_c(mm_status_buf);
      if (wiped && pg != PG_MAPPINGS) scc_restore_side_texts(pg);
    }
    mm_status_visible = true;
    mm_status_age = 0;
  }
  else if (mm_status_visible && mm_status_age > 3000) {
    if (scc_status_right(pg)) {
      mm_status_visible = false;
      scc_status_draw_right(pg, true);
    }
    else
      mm_status_draw_blank();
  }
}

// called by as_build_page() before the left/right help texts are drawn
FLASHMEM void scc_analog_page_enter()
{
  mm_status_draw_blank();
  scc_last_sel = MM_NONE;
  scc_last_edit = MM_NONE;
}

FLASHMEM static void scc_page_tick(uint8_t pg)
{
  scc_page_redraw(pg);

  if (pg != scc_last_pg) {               // a new page drew its own bottom line
    scc_last_pg = pg;
    scc_last_sel = MM_NONE;
    mm_status_visible = false;
  }
  // pages with their own message area (new interface: hint line, mixer: info
  // panel hint bar): the status goes there, not to the classic bottom line
  void (*own_msg)(const char*) = NULL;
#ifdef NEW_INTERFACE
  if (pg == PG_NI) own_msg = ni_scc_msg;
#endif
  if (pg == PG_MIXER) own_msg = mx_show_msg;
  if (own_msg) {
    uint8_t i, sub;
    const bool has = scc_page_selection(pg, i, sub);
    const uint8_t sel = has ? i : MM_NONE;
    if (sel != scc_last_sel || (uint8_t)global_edit_state != scc_last_edit || sub != scc_last_sub) {
      scc_last_sel = sel;
      scc_last_edit = (uint8_t)global_edit_state;
      scc_last_sub = sub;
      if (!mm_status_pending && has && global_edit_state) {
        char name[24];
        scc_name(i, sub, name, sizeof name);
        mm_status(PSTR("MOVE KNOB: %s"), name);
      }
    }
    if (mm_status_pending) {
      mm_status_pending = false;
      uint8_t a = 0, b = MM_STATUS_W;
      while (a < b && mm_status_buf[a] == ' ') a++;
      while (b > a && mm_status_buf[b - 1] == ' ') b--;
      char t[MM_STATUS_W + 1];
      memcpy(t, mm_status_buf + a, b - a);
      t[b - a] = '\0';
      if (t[0]) own_msg(t);
    }
    mm_status_visible = false;
    return;
  }
  if (!scc_page_has_status(pg)) {
    mm_status_pending = false;
    mm_status_visible = false;
    scc_last_sel = MM_NONE;
    return;
  }

  // a hint for the selected value
  uint8_t i, sub;
  const bool has = scc_page_selection(pg, i, sub);
  if (generic_temp_select_menu != scc_last_sel || (uint8_t)global_edit_state != scc_last_edit || sub != scc_last_sub) {
    scc_last_sel = generic_temp_select_menu;
    scc_last_edit = (uint8_t)global_edit_state;
    scc_last_sub = sub;
    if (mm_status_pending) {
      // a message from the MIDI handler (learned / mapped) is waiting: it wins
    }
    else if (has) {
      char name[24];
      scc_name(i, sub, name, sizeof name);
      const uint8_t slot = scc_slot_for_param(SCC_PARAMS[i].id, sub);
      if (global_edit_state)
        mm_status(PSTR("MOVE KNOB: %s"), name);
      else if (slot != MM_NONE)
        mm_status(PSTR("%s = CC%d"), name, custom_midi_map[slot].in);
      else
        mm_status(PSTR(" "));
    }
    else
      mm_status(PSTR(" "));
  }
  mm_status_tick(pg);
}

FLASHMEM static void mm_page_tick();   // below

// from update_analog_synths_activity() (UI.cpp), at control rate
FLASHMEM void scc_ui_tick()
{
  const uint8_t pg = scc_page();
  if (pg == PG_MAPPINGS) {
    scc_last_pg = pg;
    mm_page_tick();
  }
  else
    scc_page_tick(pg);
}

/* =====================================================================
 *  MIDI MAPPINGS PAGE - one list, three sections
 *    1 NOTES > DRUM SOUNDS     (type MM_TYPE_NOTE_DRUM)
 *    2 MIDI CC > PARAMETERS    (MM_TYPE_CC_DEXED + MM_TYPE_CC_SYNTH)
 *    3 MIDI CC > SEQUENCER + REMOTE BUTTONS
 *                              (MM_TYPE_CC_DEXED with an out of
 *                               cc_dest_values_UI_mapping: sequencer
 *                               PLAY/STOP, REC, STOP, panic, cursor, A/B ...)
 *    4 NOTES > UI REMOTE       (MM_TYPE_NOTE_UI, the same destinations)
 *
 *  ENC R turn : select row          | while editing: change field value
 *  ENC R push : ADD row = MIDI learn | entry: edit DEST > (INST) > IN > CH > done
 *  ENC R long : delete entry
 *  touch      : tap row = select, tap a field of the selected row = edit it,
 *               default touch buttons (GRID.X[5]) LEARN / EDIT / +- / DELETE,
 *               scrollbar = page
 * ===================================================================== */
enum : uint8_t { MM_SEC_NOTES = 0, MM_SEC_CC, MM_SEC_CTRL, MM_SEC_UI, MM_SEC_COUNT };
enum : uint8_t { MM_ROW_HEADER = 0, MM_ROW_ENTRY, MM_ROW_ADD };
enum : uint8_t { MM_F_NONE = 0, MM_F_DEST, MM_F_SUB, MM_F_IN, MM_F_CH };

typedef struct { uint8_t kind, section, slot; } mm_row_t;

#define MM_LIST_Y   26
#define MM_ROW_H    10
#define MM_VIS_ROWS 18              // 26 + 18 * 10 = 206, clear of the help line
#define MM_LIST_W   258             // 43 small chars
#define MM_SB_X     261             // scrollbar 261..265, buttons start at GRID.X[5] = 270
#define MM_SB_W     5
#define MM_COLS     43              // text columns of a list row
// default touch buttons: column GRID.X[5], rows GRID.Y[0..4]
// (GRID.Y[5] would reach into the help line)
enum : uint8_t { MM_BTN_LEARN = 0, MM_BTN_EDIT, MM_BTN_UP, MM_BTN_DOWN, MM_BTN_DEL, MM_BTN_COUNT };

static mm_row_t mm_rows[MM_SEC_COUNT * 2 + NUM_CUSTOM_MIDI_MAPPINGS] DMAMEM;   // RAM2: built before use
static uint8_t  mm_row_count = 0;
static uint8_t  mm_sel = 1;
static uint8_t  mm_top = 0;
static uint8_t  mm_field = MM_F_NONE;
static uint8_t  mm_learn_sec = MM_NONE;      // armed MIDI learn: section ...
static uint8_t  mm_learn_slot = MM_NONE;     // ... and entry to re-learn (MM_NONE = new)
static bool     mm_need_rebuild = false;     // set from the MIDI handler
static uint8_t  mm_pending_slot = MM_NONE;   // select this entry after the rebuild
static uint8_t  mm_pending_field = MM_F_NONE;

// index in the sequencer / remote destinations (cc_dest_values_UI_mapping), -1 = none;
// "START" (25) of older mappings did nothing and is PLAY / STOP now
FLASHMEM static int16_t mm_ui_index(uint8_t out)
{
  if (out == 25) out = 200;
  for (uint8_t i = 0; i < sizeof(cc_dest_values_UI_mapping); i++)
    if (cc_dest_values_UI_mapping[i] == out) return i;
  return -1;
}

FLASHMEM static uint8_t mm_section_of(const custom_midi_map_t& m)
{
  switch (m.type) {
  case MM_TYPE_NOTE_DRUM: return MM_SEC_NOTES;
  case MM_TYPE_CC_DEXED:  return mm_ui_index(m.out) >= 0 ? MM_SEC_CTRL : MM_SEC_CC;
  case MM_TYPE_CC_SYNTH:  return MM_SEC_CC;
  case MM_TYPE_NOTE_UI:   return MM_SEC_UI;
  }
  return MM_NONE;
}

// a section of CC inputs (learn: move a knob) or of notes (play a key)
FLASHMEM static inline bool mm_sec_is_cc(uint8_t s) { return s == MM_SEC_CC || s == MM_SEC_CTRL; }

FLASHMEM static uint16_t mm_section_color(uint8_t s)
{
  return s == MM_SEC_NOTES ? COLOR_DRUMS : (s == MM_SEC_CC ? COLOR_INSTR : (s == MM_SEC_CTRL ? MIDDLEGREEN : PINK));
}

FLASHMEM static const char* mm_section_title(uint8_t s)
{
  if (s == MM_SEC_NOTES) return PSTR("NOTES > DRUM SOUNDS");
  if (s == MM_SEC_CC)    return PSTR("MIDI CC > INSTRUMENT PARAMETERS");
  if (s == MM_SEC_CTRL)  return PSTR("MIDI CC > SEQUENCER + REMOTE BUTTONS");
  return PSTR("NOTES > SEQUENCER + REMOTE BUTTONS");
}

FLASHMEM static void mm_build_rows()
{
  mm_row_count = 0;
  for (uint8_t s = 0; s < MM_SEC_COUNT; s++) {
    mm_rows[mm_row_count++] = { MM_ROW_HEADER, s, MM_NONE };
    for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
      if (mm_slot_used(c) && mm_section_of(custom_midi_map[c]) == s)
        mm_rows[mm_row_count++] = { MM_ROW_ENTRY, s, c };
    mm_rows[mm_row_count++] = { MM_ROW_ADD, s, MM_NONE };
  }
}

FLASHMEM static const mm_row_t* mm_cur()
{
  return mm_sel < mm_row_count ? &mm_rows[mm_sel] : NULL;
}

FLASHMEM static bool mm_cur_is_entry()
{
  const mm_row_t* r = mm_cur();
  return r && r->kind == MM_ROW_ENTRY;
}

// clamp selection and never rest on a header
FLASHMEM static void mm_fix_sel()
{
  if (mm_row_count == 0) { mm_sel = 0; return; }
  if (mm_sel >= mm_row_count) mm_sel = mm_row_count - 1;
  if (mm_rows[mm_sel].kind == MM_ROW_HEADER) mm_sel++;   // a header is always followed by a row
}

FLASHMEM static bool mm_ensure_visible()
{
  int16_t top = mm_top;
  if (mm_sel < top + 1) top = mm_sel - 1;                          // keep the header above visible
  if (mm_sel > top + MM_VIS_ROWS - 2) top = mm_sel - MM_VIS_ROWS + 2;
  const int16_t max_top = mm_row_count > MM_VIS_ROWS ? mm_row_count - MM_VIS_ROWS : 0;
  top = constrain(top, 0, max_top);
  if (top != mm_top) {
    mm_top = top;
    return true;
  }
  return false;
}

FLASHMEM static int16_t mm_drum_index(uint8_t note)
{
  for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
    if (drum_config[i].midinote == note) return i;
  return -1;
}

// the parameter of a CC -> instrument entry (MM_NONE: none picked yet / removed)
FLASHMEM static inline uint8_t mm_param_of(const custom_midi_map_t& m)
{
  return m.type == MM_TYPE_CC_SYNTH && m.out != MM_NONE ? scc_index_of_id(m.out) : MM_NONE;
}

// CC section destination list: 0..MAX_CC_DEST-1 = classic CC targets (type 2),
// then all parameters of midi_cc_params.h (type 4). -1 = no destination yet.
FLASHMEM static int16_t mm_cc_dest_index(const custom_midi_map_t& m)
{
  if (m.type == MM_TYPE_CC_SYNTH) {
    const uint8_t i = mm_param_of(m);
    return i < SCC_NUM ? MAX_CC_DEST + i : -1;
  }
  for (uint8_t i = 0; i < MAX_CC_DEST; i++)
    if (cc_dest_values[i] == m.out) return i;
  return -1;
}

FLASHMEM static void mm_cc_dest_apply(custom_midi_map_t& m, int16_t d)
{
  if (d < MAX_CC_DEST) {
    if (m.type != MM_TYPE_CC_DEXED) {
      m.type = MM_TYPE_CC_DEXED;
      m.channel = constrain(configuration.dexed[selected_instance_id].midi_channel, 1, 16);
      m.sub = 0;
    }
    m.out = cc_dest_values[d];
  }
  else {
    if (m.type != MM_TYPE_CC_SYNTH) {
      m.type = MM_TYPE_CC_SYNTH;
      m.channel = 0;   // any input channel
    }
    const uint8_t i = d - MAX_CC_DEST;
    m.out = SCC_PARAMS[i].id;
    if (m.sub >= scc_nsub(i)) m.sub = scc_nsub(i) - 1;
  }
}

FLASHMEM static bool mm_field_available(uint8_t slot, uint8_t f)
{
  const custom_midi_map_t& m = custom_midi_map[slot];
  if (f == MM_F_CH)
    return (m.type == MM_TYPE_CC_DEXED && mm_ui_index(m.out) < 0) || m.type == MM_TYPE_CC_SYNTH;
  if (f == MM_F_SUB) {
    const uint8_t i = mm_param_of(m);
    return i < SCC_NUM && scc_nsub(i) > 1;
  }
  return true;
}

/* --- drawing ------------------------------------------------------------ */
// print text padded / truncated to w chars
FLASHMEM static void mm_seg(uint8_t col, int16_t y, uint8_t w, const char* s, uint16_t fg, uint16_t bg)
{
  char b[46];
  uint8_t i = 0;
  if (w > 45) w = 45;
  for (; i < w && s[i]; i++) b[i] = s[i];
  for (; i < w; i++) b[i] = ' ';
  b[w] = '\0';
  display.setTextColor(fg, bg);
  display.setCursor(col * CHAR_width_small, y);
  display.print(b);
}

FLASHMEM static void mm_entry_texts(uint8_t slot, char* in_t, char* ch_t, char* dst_t, char* val_t)
{
  const custom_midi_map_t& m = custom_midi_map[slot];
  char nn[8];
  val_t[0] = '\0';
  strcpy(ch_t, PSTR("  -"));

  switch (m.type) {
  case MM_TYPE_NOTE_DRUM: {
    getNoteName(nn, m.in);
    sprintf(in_t, PSTR("%3d %s"), m.in, nn);
    sprintf(ch_t, PSTR("%3d"), drum_midi_channel);
    const int16_t i = mm_drum_index(m.out);
    if (i >= 0) snprintf(dst_t, 32, PSTR("%3d %s"), m.out, basename(drum_config[i].name));
    else        snprintf(dst_t, 32, PSTR("%3d ?"), m.out);
    break;
  }
  case MM_TYPE_NOTE_UI: {
    getNoteName(nn, m.in);
    sprintf(in_t, PSTR("%3d %s"), m.in, nn);
    const int16_t i = mm_ui_index(m.out);
    snprintf(dst_t, 32, PSTR("%s"), i >= 0 ? cc_names_UI_mapping[i] : PSTR("?"));
    break;
  }
  case MM_TYPE_CC_DEXED: {
    sprintf(in_t, PSTR("CC %3d"), m.in);
    const int16_t u = mm_ui_index(m.out);
    if (u >= 0) {                                  // sequencer / remote button: any channel
      snprintf(dst_t, 32, PSTR("%s"), cc_names_UI_mapping[u]);
      break;
    }
    sprintf(ch_t, PSTR("%3d"), m.channel);        // target channel
    const int16_t i = mm_cc_dest_index(m);
    snprintf(dst_t, 32, PSTR("%s"), i >= 0 ? cc_names[i] : PSTR("?"));
    break;
  }
  case MM_TYPE_CC_SYNTH:
  default: {
    sprintf(in_t, PSTR("CC %3d"), m.in);
    if (m.channel) sprintf(ch_t, PSTR("%3d"), m.channel);
    else           strcpy(ch_t, PSTR("ANY"));      // input filter
    if (m.out == MM_NONE) {
      strlcpy(dst_t, PSTR("-- TURN TO PICK --"), 32);
      break;
    }
    const uint8_t i = scc_index_of_id(m.out);
    scc_name(i, m.sub, dst_t, 32);
    if (i < SCC_NUM) sprintf(val_t, PSTR("%5d"), scc_get(i, m.sub));
    break;
  }
  }
}

FLASHMEM static uint8_t mm_count_section(uint8_t s)
{
  uint8_t n = 0;
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
    if (mm_slot_used(c) && mm_section_of(custom_midi_map[c]) == s) n++;
  return n;
}

FLASHMEM static void mm_draw_row(uint8_t vis)
{
  const uint8_t r = mm_top + vis;
  const int16_t y = MM_LIST_Y + vis * MM_ROW_H;
  checkWebRemote();
  display.setTextSize(1);

  if (r >= mm_row_count) {
    display.fillRect(0, y, MM_LIST_W, MM_ROW_H, COLOR_BACKGROUND);
    return;
  }
  const mm_row_t row = mm_rows[r];
  const bool sel = (r == mm_sel);
  const uint16_t sc = mm_section_color(row.section);

  if (row.kind == MM_ROW_HEADER) {
    char t[46];
    snprintf(t, sizeof t, PSTR("%d %s"), row.section + 1, mm_section_title(row.section));
    display.fillRect(0, y, MM_LIST_W, MM_ROW_H, GREY3);
    mm_seg(0, y + 1, 35, t, sc, GREY3);
    snprintf(t, sizeof t, PSTR("%2d USED"), mm_count_section(row.section));
    mm_seg(36, y + 1, 7, t, GREY1, GREY3);
    return;
  }

  const uint16_t bg = sel ? (mm_field ? GREY2 : RED) : COLOR_BACKGROUND;
  // The text segments below cover the whole row width (43 columns) and the
  // rows 1..8 of the cell: only the line above and below the text are filled,
  // so a redraw does not blank the row first (no flicker).
  display.fillRect(0, y, MM_LIST_W, 1, bg);
  display.fillRect(0, y + MM_ROW_H - 1, MM_LIST_W, 1, bg);

  if (row.kind == MM_ROW_ADD) {
    const bool armed = seq.midi_learn_active && mm_learn_sec == row.section && mm_learn_slot == MM_NONE;
    const char* t;
    if (armed)
      t = mm_sec_is_cc(row.section) ? PSTR(" >> MOVE A KNOB / FADER NOW <<") : PSTR(" >> PLAY A KEY / PAD NOW <<");
    else if (row.section == MM_SEC_CTRL)
      t = PSTR(" + ADD: PUSH, THEN PRESS A BUTTON (CC)");
    else
      t = mm_sec_is_cc(row.section) ? PSTR(" + ADD: PUSH, THEN MOVE A KNOB") : PSTR(" + ADD: PUSH, THEN PLAY A KEY");
    mm_seg(0, y + 1, MM_COLS, t, sel ? COLOR_SYSTEXT : (armed ? RED : GREY1), bg);
    return;
  }

  // entry:  IN | CH | > | DESTINATION | VALUE
  char in_t[12], ch_t[6], dst_t[32], val_t[8];
  mm_entry_texts(row.slot, in_t, ch_t, dst_t, val_t);
  const bool relearn = seq.midi_learn_active && mm_learn_slot == row.slot;
  const bool ch_edit = mm_field_available(row.slot, MM_F_CH);
  const bool dst_edit = sel && (mm_field == MM_F_DEST || mm_field == MM_F_SUB);
#define MM_FBG(f) ((sel && mm_field == (f)) ? RED : bg)
  mm_seg(0, y + 1, 1, PSTR(""), COLOR_SYSTEXT, bg);
  mm_seg(1, y + 1, 7, relearn ? PSTR(" ???") : in_t, sel ? COLOR_SYSTEXT : (relearn ? RED : sc), MM_FBG(MM_F_IN));
  mm_seg(8, y + 1, 1, PSTR(""), COLOR_SYSTEXT, bg);
  mm_seg(9, y + 1, 3, ch_t, sel ? COLOR_SYSTEXT : (ch_edit ? GREY1 : GREY2), MM_FBG(MM_F_CH));
  mm_seg(12, y + 1, 3, PSTR(" > "), sel ? COLOR_SYSTEXT : GREY2, bg);
  mm_seg(15, y + 1, 23, dst_t, mm_field == MM_F_SUB && sel ? YELLOW : COLOR_SYSTEXT, dst_edit ? RED : bg);
  mm_seg(38, y + 1, 5, val_t, sel ? COLOR_SYSTEXT : GREY1, bg);
#undef MM_FBG
}

// only the VAL column of an entry row (a value changed by MIDI): nothing else
// of the row is touched
FLASHMEM static void mm_draw_row_value(uint8_t vis)
{
  const uint8_t r = mm_top + vis;
  if (r >= mm_row_count || mm_rows[r].kind != MM_ROW_ENTRY) return;
  const custom_midi_map_t& m = custom_midi_map[mm_rows[r].slot];
  const uint8_t i = mm_param_of(m);
  if (i >= SCC_NUM) return;
  const bool sel = (r == mm_sel);
  const uint16_t bg = sel ? (mm_field ? GREY2 : RED) : COLOR_BACKGROUND;
  char val_t[8];
  sprintf(val_t, PSTR("%5d"), scc_get(i, m.sub));
  checkWebRemote();
  display.setTextSize(1);
  mm_seg(38, MM_LIST_Y + vis * MM_ROW_H + 1, 5, val_t, sel ? COLOR_SYSTEXT : GREY1, bg);
}

FLASHMEM static void mm_thumb(int16_t& ty, int16_t& th)
{
  const int16_t h = MM_VIS_ROWS * MM_ROW_H;
  th = h;
  ty = MM_LIST_Y;
  if (mm_row_count > MM_VIS_ROWS) {
    th = (int16_t)(h * MM_VIS_ROWS / mm_row_count);
    if (th < 6) th = 6;
    ty = MM_LIST_Y + (int32_t)(h - th) * mm_top / (mm_row_count - MM_VIS_ROWS);
  }
}

FLASHMEM static void mm_draw_scrollbar()
{
  int16_t ty, th;
  mm_thumb(ty, th);
  checkWebRemote();
  display.fillRect(MM_SB_X, MM_LIST_Y, MM_SB_W, MM_VIS_ROWS * MM_ROW_H, GREY3);
  display.fillRect(MM_SB_X, ty, MM_SB_W, th, GREY1);
}

FLASHMEM static void mm_draw_list()
{
  for (uint8_t v = 0; v < MM_VIS_ROWS; v++)
    mm_draw_row(v);
  mm_draw_scrollbar();
}

FLASHMEM static void mm_draw_row_index(uint8_t r)
{
  if (r >= mm_top && r < mm_top + MM_VIS_ROWS)
    mm_draw_row(r - mm_top);
}

FLASHMEM static void mm_draw_static()
{
  display.setTextSize(1);
  mm_seg(0, 2, 20, PSTR("MIDI MAPPINGS"), COLOR_SYSTEXT, COLOR_BACKGROUND);
  mm_seg(21, 2, 22, seq.smartfilter ? PSTR("SMART FILTER ON!") : PSTR(""), RED, COLOR_BACKGROUND);
  mm_seg(0, 15, MM_COLS, PSTR("  INPUT  CH    DESTINATION              VAL"), GREY2, COLOR_BACKGROUND);
}

FLASHMEM static void mm_draw_button(uint8_t b, const char* label, const char* sub, TouchButton::Color color)
{
  TouchButton::drawButton(GRID.X[5], GRID.Y[b], label, sub, color);
}

FLASHMEM void update_midi_learn_button()
{
  if (LCDML.FUNC_getID() != LCDML.OTHER_getIDFromFunction(UI_func_custom_mappings))
    return;
  const bool entry = mm_cur_is_entry();
  mm_draw_button(MM_BTN_LEARN, PSTR("MIDI"), PSTR("LEARN"),
    seq.midi_learn_active ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
  if (mm_field)
    mm_draw_button(MM_BTN_EDIT, PSTR("NEXT"), PSTR("FIELD"), TouchButton::BUTTON_ACTIVE);
  else
    mm_draw_button(MM_BTN_EDIT, PSTR("EDIT"), PSTR("ENTRY"), entry ? TouchButton::BUTTON_NORMAL : TouchButton::BUTTON_INACTIVE);
  if (mm_field) {
    mm_draw_button(MM_BTN_UP, PSTR("VALUE"), PSTR("+"), TouchButton::BUTTON_ACTIVE);
    mm_draw_button(MM_BTN_DOWN, PSTR("VALUE"), PSTR("-"), TouchButton::BUTTON_ACTIVE);
  }
  else {
    mm_draw_button(MM_BTN_UP, PSTR("ROW"), PSTR("UP"), TouchButton::BUTTON_NORMAL);
    mm_draw_button(MM_BTN_DOWN, PSTR("ROW"), PSTR("DN"), TouchButton::BUTTON_NORMAL);
  }
  mm_draw_button(MM_BTN_DEL, PSTR("DELETE"), PSTR("ENTRY"), entry ? TouchButton::BUTTON_RED : TouchButton::BUTTON_INACTIVE);
}

// right help text + centre hint for the current selection / field
FLASHMEM static void mm_update_help()
{
  const mm_row_t* r = mm_cur();
  if (r == NULL) return;
  if (r->kind == MM_ROW_ADD) {
    helptext_r(F("PUSH=LEARN"));
    if (r->section == MM_SEC_NOTES)
      mm_status(seq.smartfilter ? PSTR("WARNING: SMART FILTER IS ON") : PSTR("DRUM CHANNEL IS %d"), drum_midi_channel);
    else
      mm_status(PSTR(" "));
    return;
  }
  if (r->kind != MM_ROW_ENTRY) return;
  const custom_midi_map_t& m = custom_midi_map[r->slot];
  switch (mm_field) {
  case MM_F_DEST:
    helptext_r(F("TURN=DEST"));
    mm_status(PSTR("TURN: PICK DESTINATION"));
    break;
  case MM_F_SUB: {
    helptext_r(F("TURN=WHICH"));
    const uint8_t i = mm_param_of(m);
    const uint8_t inst = i < SCC_NUM ? SCC_PARAMS[i].inst : MM_NONE;
    mm_status(inst == SCC_I_DRUMS ? PSTR("TURN: PICK THE SAMPLE") : inst == SCC_I_SDRUMS ? PSTR("TURN: PICK THE KEY") : PSTR("TURN: PICK THE INSTANCE"));
    break;
  }
  case MM_F_IN:
    helptext_r(F("TURN=INPUT"));
    mm_status((m.type == MM_TYPE_CC_DEXED || m.type == MM_TYPE_CC_SYNTH) ? PSTR("TURN: INPUT CC NUMBER") : PSTR("TURN: INPUT NOTE"));
    break;
  case MM_F_CH:
    helptext_r(F("TURN=CHANNEL"));
    mm_status(m.type == MM_TYPE_CC_SYNTH ? PSTR("INPUT CHANNEL, ANY = ALL") : PSTR("CH. THE CC IS SENT TO"));
    break;
  default:
    helptext_r(F("PUSH=EDIT"));
    mm_status(PSTR("LONG PUSH = DELETE ENTRY"));
    break;
  }
}

/* --- actions ------------------------------------------------------------ */
FLASHMEM static void mm_select_row(int16_t r)
{
  r = constrain(r, 0, (int16_t)mm_row_count - 1);
  const uint8_t old = mm_sel;
  mm_sel = r;
  mm_fix_sel();
  mm_field = MM_F_NONE;
  if (mm_ensure_visible())
    mm_draw_list();
  else {
    mm_draw_row_index(old);
    mm_draw_row_index(mm_sel);
  }
  update_midi_learn_button();
  mm_update_help();
}

FLASHMEM static void mm_move_sel(int8_t dir)
{
  int16_t s = mm_sel;
  do { s += dir; } while (s >= 0 && s < mm_row_count && mm_rows[s].kind == MM_ROW_HEADER);
  if (s < 0 || s >= mm_row_count) return;
  mm_select_row(s);
}

FLASHMEM static void mm_page(int8_t dir)
{
  mm_select_row((int16_t)mm_sel + dir * (MM_VIS_ROWS - 2));
}

// rebuild the rows (entries added / removed) and select an entry if given
FLASHMEM static void mm_rebuild(uint8_t select_slot, uint8_t field)
{
  const uint8_t old_sel = mm_sel;
  mm_build_rows();
  mm_sel = old_sel;
  mm_field = MM_F_NONE;
  if (select_slot != MM_NONE)
    for (uint8_t r = 0; r < mm_row_count; r++)
      if (mm_rows[r].kind == MM_ROW_ENTRY && mm_rows[r].slot == select_slot) {
        mm_sel = r;
        mm_field = field;
        break;
      }
  mm_fix_sel();
  mm_ensure_visible();
  mm_draw_list();
  update_midi_learn_button();
}

FLASHMEM static void mm_cancel_learn()
{
  seq.midi_learn_active = false;
  mm_learn_sec = MM_NONE;
  mm_learn_slot = MM_NONE;
}

FLASHMEM static void mm_toggle_learn()
{
  const mm_row_t* r = mm_cur();
  if (r == NULL) return;
  if (seq.midi_learn_active) {
    mm_cancel_learn();
    mm_status(PSTR("LEARN CANCELLED"));
  }
  else {
    seq.midi_learn_active = true;
    mm_learn_sec = r->section;
    mm_learn_slot = (r->kind == MM_ROW_ENTRY) ? r->slot : MM_NONE;
    if (r->section == MM_SEC_CTRL)
      mm_status(PSTR("PRESS A BUTTON (CC) NOW"));
    else if (r->section == MM_SEC_CC)
      mm_status(PSTR("MOVE A KNOB / FADER NOW"));
    else if (r->section == MM_SEC_NOTES)
      mm_status(PSTR("PLAY A PAD ON DRUM CH %d"), drum_midi_channel);
    else
      mm_status(PSTR("PLAY THE KEY FOR THIS ACTION"));
  }
  mm_field = MM_F_NONE;
  mm_draw_list();
  update_midi_learn_button();
}

// encoder push / EDIT button
FLASHMEM static void mm_press()
{
  const mm_row_t* r = mm_cur();
  if (r == NULL) return;
  if (r->kind == MM_ROW_ADD) {
    mm_toggle_learn();
    return;
  }
  if (r->kind != MM_ROW_ENTRY) return;
  if (seq.midi_learn_active) {
    mm_cancel_learn();
    mm_draw_list();
  }
  if (mm_field == MM_F_NONE)
    mm_field = MM_F_DEST;
  else
    do {
      mm_field++;
      if (mm_field > MM_F_CH) { mm_field = MM_F_NONE; break; }
    } while (!mm_field_available(r->slot, mm_field));
  mm_draw_row_index(mm_sel);
  update_midi_learn_button();
  mm_update_help();
}

FLASHMEM static void mm_change_value(int8_t dir)
{
  const mm_row_t* r = mm_cur();
  if (r == NULL || r->kind != MM_ROW_ENTRY) return;
  custom_midi_map_t& m = custom_midi_map[r->slot];
  const bool is_cc = (m.type == MM_TYPE_CC_DEXED || m.type == MM_TYPE_CC_SYNTH);

  switch (mm_field) {
  case MM_F_IN:
    m.in = constrain((int16_t)m.in + dir, is_cc ? 1 : 0, is_cc ? 119 : 127);
    for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
      if (c != r->slot && mm_slot_used(c) && custom_midi_map[c].in == m.in &&
        (mm_section_of(custom_midi_map[c]) == r->section ||
          (mm_sec_is_cc(r->section) && mm_sec_is_cc(mm_section_of(custom_midi_map[c]))))) {
        mm_status(PSTR("INPUT %d IS USED TWICE!"), m.in);
        break;
      }
    if (is_cc && !mm_cc_learnable(m.in))
      mm_status(PSTR("CC%d IS RESERVED BY MDT"), m.in);
    break;
  case MM_F_CH:
    if (m.type == MM_TYPE_CC_SYNTH) m.channel = constrain((int16_t)m.channel + dir, 0, 16);
    else                            m.channel = constrain((int16_t)m.channel + dir, 1, 16);
    break;
  case MM_F_SUB: {
    const uint8_t i = mm_param_of(m);
    if (i < SCC_NUM)
      m.sub = constrain((int16_t)m.sub + dir, 0, scc_nsub(i) - 1);
    break;
  }
  case MM_F_DEST:
    if (m.type == MM_TYPE_NOTE_DRUM) {
      int16_t i = mm_drum_index(m.out);
      i = constrain(i < 0 ? 0 : i + dir, 0, NUM_DRUMSET_CONFIG - 2);
      m.out = drum_config[i].midinote;
    }
    else if (m.type == MM_TYPE_NOTE_UI || r->section == MM_SEC_CTRL) {
      // the sequencer / remote buttons: a short list that wraps around
      const int16_t n = (int16_t)sizeof(cc_dest_values_UI_mapping);
      int16_t i = mm_ui_index(m.out);
      i = i < 0 ? 0 : ((i + dir) % n + n) % n;
      m.out = cc_dest_values_UI_mapping[i];
    }
    else {                                         // instrument parameters (not the buttons above)
      int16_t d = mm_cc_dest_index(m);
      const int16_t last = MAX_CC_DEST + SCC_NUM - 1;
      d = d < 0 ? 0 : d + dir;
      while (d >= 0 && d <= last && d < MAX_CC_DEST && mm_ui_index(cc_dest_values[d]) >= 0) d += dir ? dir : 1;
      if (d < 0 || d > last) break;                // at an end: stays
      mm_cc_dest_apply(m, d);
    }
    break;
  default:
    return;
  }
  mm_draw_row_index(mm_sel);
}

FLASHMEM static void mm_delete_selected()
{
  const mm_row_t* r = mm_cur();
  if (r == NULL || r->kind != MM_ROW_ENTRY) return;
  if (mm_learn_slot == r->slot) mm_cancel_learn();
  mm_clear_slot(r->slot);
  mm_rebuild(MM_NONE, MM_F_NONE);
  mm_update_help();
  mm_status(PSTR("ENTRY DELETED"));
}

/* --- MIDI learn, called from the MIDI handlers (MicroDexed-touch.ino) ----
 * Only the table is changed here; the page redraws in mm_page_tick().    */
FLASHMEM static void mm_learn_done(uint8_t slot, bool is_new)
{
  mm_cancel_learn();
  mm_pending_slot = slot;
  mm_pending_field = is_new ? MM_F_DEST : MM_F_NONE;   // new entry: pick the destination right away
  mm_need_rebuild = true;
}

FLASHMEM bool mm_learn_note(uint8_t ch, uint8_t note)
{
  if (!seq.midi_learn_active || mm_learn_sec == MM_NONE || mm_sec_is_cc(mm_learn_sec))
    return false;
  const uint8_t type = (mm_learn_sec == MM_SEC_NOTES) ? MM_TYPE_NOTE_DRUM : MM_TYPE_NOTE_UI;

  if (type == MM_TYPE_NOTE_DRUM && drum_midi_channel != MIDI_CHANNEL_OMNI && ch != drum_midi_channel) {
    mm_status(PSTR("CH%d IGNORED, DRUMS = CH%d"), ch, drum_midi_channel);
    return true;   // stay armed
  }

  uint8_t dup = MM_NONE;
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
    if (custom_midi_map[c].type == type && custom_midi_map[c].in == note) { dup = c; break; }

  uint8_t slot = mm_learn_slot;
  bool is_new = false;
  if (slot == MM_NONE)
    slot = dup;                              // already mapped: edit that entry
  else if (dup != MM_NONE && dup != slot)
    mm_clear_slot(dup);                      // re-learn: no double inputs

  if (slot == MM_NONE) {
    slot = mm_find_free();
    if (slot == MM_NONE) {
      mm_status(PSTR("ALL %d MAPPINGS USED"), NUM_CUSTOM_MIDI_MAPPINGS);
      mm_cancel_learn();
      mm_need_rebuild = true;
      return true;
    }
    is_new = true;
    custom_midi_map[slot].type = type;
    custom_midi_map[slot].sub = 0;
    if (type == MM_TYPE_NOTE_DRUM) {
      custom_midi_map[slot].channel = drum_midi_channel;
      custom_midi_map[slot].out = drum_config[activeSample].midinote;
    }
    else {
      custom_midi_map[slot].channel = 0;
      custom_midi_map[slot].out = cc_dest_values_UI_mapping[0];
    }
  }
  custom_midi_map[slot].in = note;
  mm_learn_done(slot, is_new);
  mm_status(is_new ? PSTR("NOTE %d ADDED, PICK DEST.") : PSTR("NOTE %d LEARNED"), note);
  return true;
}

FLASHMEM bool mm_learn_cc(uint8_t ch, uint8_t cc)
{
  if (!seq.midi_learn_active || !mm_sec_is_cc(mm_learn_sec))
    return false;
  if (!mm_cc_learnable(cc)) {
    mm_status(PSTR("CC%d IS RESERVED, TRY AGAIN"), cc);
    return true;   // stay armed
  }

  uint8_t dup = MM_NONE;
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++) {
    const custom_midi_map_t& m = custom_midi_map[c];
    if (m.in == cc && (m.type == MM_TYPE_CC_DEXED ||
      (m.type == MM_TYPE_CC_SYNTH && (m.channel == 0 || m.channel == ch)))) {
      dup = c;
      break;
    }
  }

  // the CC is already used in the other CC section: it moves to this one
  if (dup != MM_NONE && mm_section_of(custom_midi_map[dup]) != mm_learn_sec && dup != mm_learn_slot) {
    mm_clear_slot(dup);
    dup = MM_NONE;
  }

  uint8_t slot = mm_learn_slot;
  bool is_new = false;
  if (slot == MM_NONE)
    slot = dup;
  else if (dup != MM_NONE && dup != slot)
    mm_clear_slot(dup);

  if (slot == MM_NONE) {
    slot = mm_find_free();
    if (slot == MM_NONE) {
      mm_status(PSTR("ALL %d MAPPINGS USED"), NUM_CUSTOM_MIDI_MAPPINGS);
      mm_cancel_learn();
      mm_need_rebuild = true;
      return true;
    }
    is_new = true;
    custom_midi_map[slot].sub = 0;
    if (mm_learn_sec == MM_SEC_CTRL) {             // sequencer / remote button: PLAY/STOP to start with
      custom_midi_map[slot].type = MM_TYPE_CC_DEXED;
      custom_midi_map[slot].out = 200;             // Seq PLAY/STP
      custom_midi_map[slot].channel = 1;           // (not used for these)
    }
    else {                                         // no destination yet: does nothing until one is picked
      custom_midi_map[slot].type = MM_TYPE_CC_SYNTH;
      custom_midi_map[slot].out = MM_NONE;
      custom_midi_map[slot].channel = ch;
    }
  }
  else if (custom_midi_map[slot].type == MM_TYPE_CC_SYNTH && custom_midi_map[slot].channel != 0)
    custom_midi_map[slot].channel = ch;

  custom_midi_map[slot].in = cc;
  mm_learn_done(slot, is_new);
  mm_status(is_new ? PSTR("CC%d ADDED, PICK DEST.") : PSTR("CC%d LEARNED"), cc);
  return true;
}

/* --- touch (called by handle_touchscreen_custom_mappings in touch.cpp) - */
static uint8_t mm_touch_btn = MM_NONE;     // button held down (for auto repeat)
static elapsedMillis mm_touch_held;

FLASHMEM static void mm_touch_button(uint8_t b)
{
  switch (b) {
  case MM_BTN_LEARN: mm_toggle_learn(); break;
  case MM_BTN_EDIT:  mm_press(); break;
  case MM_BTN_UP:    if (mm_field) mm_change_value(+1); else mm_move_sel(-1); break;
  case MM_BTN_DOWN:  if (mm_field) mm_change_value(-1); else mm_move_sel(+1); break;
  case MM_BTN_DEL:   mm_delete_selected(); break;
  }
}

FLASHMEM void mm_handle_touch()
{
  // default touch buttons - TouchButton::isPressed() fires once per touch
  // (shared debounce in touchbutton.cpp) and re-arms itself on release
  for (uint8_t b = 0; b < MM_BTN_COUNT; b++) {
    if (TouchButton::isPressed(GRID.X[5], GRID.Y[b])) {
      mm_touch_btn = b;
      mm_touch_held = 0;
      mm_touch_button(b);
      return;
    }
  }

  // auto repeat while ROW UP/DN or VALUE +/- is held
  if (mm_touch_btn != MM_NONE) {
    if (numTouchPoints <= 0 ||
      !TouchButton::isInArea(GRID.X[5], GRID.Y[mm_touch_btn], TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y)) {
      mm_touch_btn = MM_NONE;
    }
    else if ((mm_touch_btn == MM_BTN_UP || mm_touch_btn == MM_BTN_DOWN) && mm_touch_held > 400) {
      mm_touch_held = 330;   // -> repeats every 70 ms
      mm_touch_button(mm_touch_btn);
    }
    return;
  }

  const int16_t list_h = MM_VIS_ROWS * MM_ROW_H;

  // scrollbar (with a few px of extra touch room): page up / down
  if (TouchButton::isAreaPressed(MM_LIST_W, MM_LIST_Y, GRID.X[5] - MM_LIST_W, list_h)) {
    int16_t ty, th;
    mm_thumb(ty, th);
    mm_page(ts.p.y < ty + th / 2 ? -1 : +1);
    return;
  }

  // list rows
  if (!TouchButton::isAreaPressed(0, MM_LIST_Y, MM_LIST_W, list_h))
    return;

  const uint8_t r = mm_top + (ts.p.y - MM_LIST_Y) / MM_ROW_H;
  if (r >= mm_row_count || mm_rows[r].kind == MM_ROW_HEADER)
    return;
  if (r != mm_sel) {
    mm_select_row(r);
    return;
  }
  // tap on the selected row
  if (mm_rows[r].kind == MM_ROW_ADD) {
    mm_toggle_learn();
    return;
  }
  const uint8_t col = ts.p.x / CHAR_width_small;
  uint8_t f = (col < 9) ? MM_F_IN : (col < 13) ? MM_F_CH : MM_F_DEST;
  if (!mm_field_available(mm_rows[r].slot, f)) f = MM_F_DEST;
  if (f == MM_F_DEST && mm_field == MM_F_DEST && mm_field_available(mm_rows[r].slot, MM_F_SUB))
    f = MM_F_SUB;                                   // tap the destination again: its instance / key / sample
  else if (mm_field == f)
    f = MM_F_NONE;                                  // tap the active field again = done
  if (seq.midi_learn_active) mm_cancel_learn();
  mm_field = f;
  mm_draw_list();
  update_midi_learn_button();
  mm_update_help();
}

/* --- control-rate tick for the mappings page --------------------------- */
FLASHMEM static void mm_page_tick()
{
  if (mm_need_rebuild) {
    mm_need_rebuild = false;
    mm_rebuild(mm_pending_slot, mm_pending_field);
    mm_pending_slot = MM_NONE;
    mm_pending_field = MM_F_NONE;
    if (mm_field) mm_update_help();
  }
  else if (scc_full_redraw || scc_any_marked()) {
    // realtime values of the instrument rows
    const bool full = scc_full_redraw;
    for (uint8_t v = 0; v < MM_VIS_ROWS && mm_top + v < mm_row_count; v++) {
      const mm_row_t& row = mm_rows[mm_top + v];
      if (row.kind != MM_ROW_ENTRY) continue;
      const uint8_t i = mm_param_of(custom_midi_map[row.slot]);
      if (i < SCC_NUM && (full || scc_marked(i)))
        mm_draw_row_value(v);
    }
    scc_full_redraw = false;
    scc_unmark_all();
  }
  mm_status_tick(PG_MAPPINGS);
}

/* --- the page ------------------------------------------------------------ */
FLASHMEM void UI_func_custom_mappings(uint8_t param)
{
  if (LCDML.FUNC_setup())
  {
    registerTouchHandler(handle_touchscreen_custom_mappings);
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    global_edit_state = false;

    mm_cancel_learn();
    mm_need_rebuild = false;
    mm_pending_slot = MM_NONE;
    mm_field = MM_F_NONE;
    mm_top = 0;
    mm_build_rows();
    mm_sel = 1;           // first row after the first header
    mm_fix_sel();

    mm_status_draw_blank();   // before the side texts (fixed width centre text)
    helptext_l(back_text);
    mm_draw_static();
    mm_draw_list();
    update_midi_learn_button();
    mm_update_help();
  }

  if (LCDML.FUNC_loop())
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.longPressed)
      mm_delete_selected();
    else if (e.pressed)
      mm_press();

    if (e.turned) {
      if (mm_field) mm_change_value((int8_t)e.dir);
      else          mm_move_sel((int8_t)e.dir);
    }
  }

  if (LCDML.FUNC_close())
  {
    unregisterTouchHandler();
    mm_cancel_learn();
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
  }
}
