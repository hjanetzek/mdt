// ============================================================================
//  MIDI file player: the instruments its 16 channels can play (included by UI.cpp)
//
//  Notes go to exactly one instrument through its virtual device
//  (MIDI_DEVICE_INSTRUMENT, config.h), as in the sequencer: the instruments'
//  own MIDI channels do not matter and may be OFF, OMNI or shared.
// ============================================================================

#include "synth_drums/synth_drums_glue.h"        // the kit's name

struct SmfInstrument { uint8_t id; char code[3]; char name[11]; };       // MIDI_INST_*, 2 letters for the page

// in the order of the selection. Names of at most 10 characters: they are shown in the large font
static const SmfInstrument SMF_INSTRUMENTS[] PROGMEM = {
  { MIDI_INST_DEXED + 0, "D1", "DEXED 1" }, { MIDI_INST_DEXED + 1, "D2", "DEXED 2" },
#if NUM_DEXED > 2
  { MIDI_INST_DEXED + 2, "D3", "DEXED 3" },
#endif
#if NUM_DEXED > 3
  { MIDI_INST_DEXED + 3, "D4", "DEXED 4" },
#endif
  { MIDI_INST_EPIANO, "EP", "E.PIANO" },
  { MIDI_INST_MSYNTH + 0, "M1", "MSYNTH 1" }, { MIDI_INST_MSYNTH + 1, "M2", "MSYNTH 2" },
  { MIDI_INST_BRAIDS, "BR", "BRAIDS" },
  { MIDI_INST_TRIO, "T1", "TRIO 1" }, { MIDI_INST_TRIO2, "T2", "TRIO 2" },
  { MIDI_INST_ANALOG, "A1", "ANALOG 1" }, { MIDI_INST_ANALOG2, "A2", "ANALOG 2" },
  { MIDI_INST_DRUMS, "DR", "DRUMS" }, { MIDI_INST_SYNTH_DRUMS, "SY", "SYN DRUMS" },
#if defined COMPILE_FOR_PSRAM
  { MIDI_INST_MSP + 0, "S1", "MULTISMP 1" }, { MIDI_INST_MSP + 1, "S2", "MULTISMP 2" },
  { MIDI_INST_SLICES, "SL", "SLICES" },
#endif
#ifdef GRANULAR
  { MIDI_INST_GRANULAR, "GR", "GRANULAR" },
#endif
#ifdef VSC_ANY                                   // (names: vsc_mdt_name(); what the build has not is skipped)
  { MIDI_INST_VSC + VSC_ID_REFACE_CP, "CP", "" }, { MIDI_INST_VSC + VSC_ID_JUNO6, "J6", "" },
  { MIDI_INST_VSC + VSC_ID_MINIMOOG, "MM", "" }, { MIDI_INST_VSC + VSC_ID_SOLINA, "SO", "" },
  { MIDI_INST_VSC + VSC_ID_OBX, "OX", "" }, { MIDI_INST_VSC + VSC_ID_PROPHETVS, "VS", "" },
  { MIDI_INST_VSC + VSC_ID_MELLOTRON, "MT", "" }, { MIDI_INST_VSC + VSC_ID_MKS20, "MK", "" },
  { MIDI_INST_VSC + VSC_ID_JV880, "JW", "" }, { MIDI_INST_VSC + VSC_ID_D50, "LA", "" },
  { MIDI_INST_VSC + VSC_ID_M1, "MO", "" },
  { MIDI_INST_VSC + VSC_ID_CM32L, "C1", "CN-32L 1" }, { MIDI_INST_VSC + VSC_ID_CM32L_2, "C2", "CN-32L 2" },
  { MIDI_INST_VSC + VSC_ID_CM32L_3, "C3", "CN-32L 3" }, { MIDI_INST_VSC + VSC_ID_CM32L_4, "C4", "CN-32L 4" },
#endif
};
constexpr uint8_t SMF_INSTRUMENT_COUNT = sizeof(SMF_INSTRUMENTS) / sizeof(SMF_INSTRUMENTS[0]);

uint8_t smf_track_inst[16] = {                   // MIDI_INST_* per channel; channel 10 = drums
  0, 0, 0, 0, 0, 0, 0, 0, 0, MIDI_INST_DRUMS, 0, 0, 0, 0, 0, 0
};
DMAMEM static uint32_t smf_sounding[16][4];      // the notes that the player holds, one bit each

FLASHMEM static bool smf_inst_built(uint8_t id)
{
#ifdef VSC_ANY
  if (id >= MIDI_INST_VSC) return VSC_BUILT(id - MIDI_INST_VSC);
#endif
  return true;
}

FLASHMEM static uint8_t smf_inst_index(uint8_t id)
{
  for (uint8_t i = 0; i < SMF_INSTRUMENT_COUNT; i++)
    if (pgm_read_byte(&SMF_INSTRUMENTS[i].id) == id) return i;
  return 0;
}

FLASHMEM static void smf_inst_code(uint8_t id, char* out)            // 2 characters
{
  strcpy_P(out, SMF_INSTRUMENTS[smf_inst_index(id)].code);
}

FLASHMEM static void smf_inst_name(uint8_t id, char* out, size_t n)
{
#ifdef VSC_ANY
  if (id >= MIDI_INST_VSC && !SMF_INSTRUMENTS[smf_inst_index(id)].name[0]) {
    strlcpy(out, vsc_mdt_name(id - MIDI_INST_VSC), n);
    return;
  }
#endif
  strlcpy(out, SMF_INSTRUMENTS[smf_inst_index(id)].name, n);
}

// the sound that this instrument plays now ("" if it has no name)
FLASHMEM static void smf_inst_sound(uint8_t id, char* out, size_t n)
{
  out[0] = '\0';
  if (id < NUM_DEXED) {
    uint8_t i = 0;                               // (not getName(): that one writes the name into the synth)
    for (; i < 10 && i + 1u < n; i++) {
      const char c = MicroDexed[id]->getVoiceDataElement(DEXED_VOICE_OFFSET + DEXED_NAME + i);
      out[i] = c >= 32 && c < 127 ? c : ' ';
    }
    out[i] = '\0';
  }
  else if (id == MIDI_INST_BRAIDS) strlcpy(out, braids_osc.name, n);
  else if (id == MIDI_INST_TRIO || id == MIDI_INST_TRIO2) strlcpy(out, trio_osc[id == MIDI_INST_TRIO2].name, n);
  else if (id == MIDI_INST_ANALOG || id == MIDI_INST_ANALOG2) strlcpy(out, analog_osc[id == MIDI_INST_ANALOG2].name, n);
  else if (id == MIDI_INST_SYNTH_DRUMS) strlcpy(out, synth_drums_kit_name, n);
  else if (id == MIDI_INST_DRUMS) strlcpy(out, "GM DRUM MAP", n);
#if defined COMPILE_FOR_PSRAM
  else if (id == MIDI_INST_MSP || id == MIDI_INST_MSP + 1) strlcpy(out, msp[id - MIDI_INST_MSP].name, n);
#endif
#ifdef VSC_ANY
  else if (id >= MIDI_INST_VSC) vsc_mdt_program_name(id - MIDI_INST_VSC, out, n);
#endif
}

// what a note of the file is for this instrument: the drums have their own keys; 255: none
FLASHMEM static uint8_t smf_inst_note(uint8_t id, uint8_t note)
{
  if (id != MIDI_INST_DRUMS) return note;
  return note >= 35 && note < 35 + sizeof(smf_gm_mapping) ? smf_gm_mapping[note - 35] : 255;
}

FLASHMEM static void smf_play_note(uint8_t ch, uint8_t note, uint8_t velocity)          // velocity 0: note off
{
  const uint8_t id = smf_track_inst[ch], n = smf_inst_note(id, note & 127);
  if (n == 255) return;
  const uint32_t bit = 1UL << (note & 31);
  uint32_t& held = smf_sounding[ch][(note & 127) >> 5];
  if (velocity) {
    held |= bit;
    handleNoteOn(1, n, velocity, MIDI_DEVICE_INSTRUMENT(id));       // (a targeted note: the channel is ignored)
  }
  else {
    held &= ~bit;
    handleNoteOff(1, n, 0, MIDI_DEVICE_INSTRUMENT(id));
  }
}

// ends what a channel holds: before it changes its instrument, is muted, or the song stops
FLASHMEM static void smf_release(uint8_t ch)
{
  for (uint8_t n = 0; n < 128; n++)
    if (smf_sounding[ch][n >> 5] >> (n & 31) & 1) smf_play_note(ch, n, 0);
}

FLASHMEM static void smf_release_all()
{
  for (uint8_t ch = 0; ch < 16; ch++) smf_release(ch);
}

FLASHMEM static void smf_set_track_on(uint8_t ch, bool on)
{
  if (!on) smf_release(ch);
  smf_track_state[ch] = on;
}

// the next / previous instruments of the list that this build has
FLASHMEM static void smf_step_instrument(uint8_t ch, int steps)
{
  smf_release(ch);
  int i = smf_inst_index(smf_track_inst[ch]);
  const int8_t d = steps < 0 ? -1 : 1;
  for (steps = abs(steps); steps > 0; steps--) {
    int k = i + d;
    while (k >= 0 && k < SMF_INSTRUMENT_COUNT && !smf_inst_built(pgm_read_byte(&SMF_INSTRUMENTS[k].id))) k += d;
    if (k < 0 || k >= SMF_INSTRUMENT_COUNT) break;
    i = k;
  }
  smf_track_inst[ch] = pgm_read_byte(&SMF_INSTRUMENTS[i].id);
}
