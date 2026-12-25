// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui_views.cpp : tab views of the shell (phase 3)
//
//    SONG   song editor                            (unified_seq_ui_song.cpp)
//    CHAIN  chain editor                           (unified_seq_ui_song.cpp)
//    PATT   pattern editors                        (unified_seq_ui_patt.cpp)
//    LIVE   unified_seq_ui_live.cpp
//    TRACK  track setup incl. TAPE mode and arp    (complete)
//    MORE   BPM, clock, demo song, clear, memory   (more settings later)
// ============================================================================
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_io.h"
#include "sequencer/unified_seq_record.h"
#include "sequencer/unified_seq_tools.h"
#include "sequencer/unified_seq_input.h"
#include "drums.h"
#include "engines.h"
#include <stdio.h>

extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];

using namespace UseqLayout;

// ---- Chord Arranger ----
USEQ_FLASHMEM static void fmtHarm(int16_t v, char* b) {
  static const char* const n[USEQ_HARM_COUNT] = { "OFF", "TRANSFORM", "MELODY", "BASS", "ROOT" };
  strcpy(b, n[v < USEQ_HARM_COUNT ? v : 0]);
}

USEQ_FLASHMEM static UseqTrack& selTrack() { return useqStore.track(useqSel.track); }
USEQ_FLASHMEM static void refreshSel() { useqEngine.refreshTrack(useqSel.track); }

// ============================================================================
//  TRACK setup (list)
// ============================================================================
USEQ_FLASHMEM static void fmtOnOff(int16_t v, char* b) { strcpy(b, v ? PSTR("ON") : PSTR("OFF")); }
// TRACK: 1-12 SONG, L1-L12 LIVE, then TAPE1-4: the song track, four linear
// tracks with their own state, track (holding the notes) and instrument
static int8_t s_tapeSel = -1;                       // TAPE1-4 selected (0..3), -1: a real track
USEQ_FLASHMEM static bool tapeSel() { return s_tapeSel >= 0; }
USEQ_FLASHMEM static bool notTape() { return s_tapeSel < 0; }
USEQ_FLASHMEM static void fmtTrack(int16_t v, char* b) {
  if (v >= USEQ_NUM_TRACKS) sprintf(b, PSTR("TAPE%d  LINEAR"), v - USEQ_NUM_TRACKS + 1);
  else if (useq_is_live_track((uint8_t)v)) sprintf(b, PSTR("L%d  LIVE"), v - USEQ_LIVE_FIRST + 1);
  else sprintf(b, PSTR("%d  SONG"), v + 1);
}
USEQ_FLASHMEM static void fmtMode(int16_t v, char* b) {
  strcpy(b, v == USEQ_TRACK_TAPE ? PSTR("TAPE (LINEAR)") : (v == USEQ_TRACK_LIVE ? PSTR("LIVE (4 LAYERS)") : PSTR("SONG (CHAINS)")));
}
USEQ_FLASHMEM static void fmtDevice(int16_t v, char* b) { strcpy(b, useq_device_name((uint8_t)v)); }
// INSTRUMENT editors: the value is the position in useq_ins_list (the order
// of the lists: synths, drums, samples), the track stores the instrument code
USEQ_FLASHMEM static void fmtInstr(int16_t v, char* b) {
  strcpy(b, useq_instrument_name(v >= 0 && v < USEQ_INS_NUM ? useq_ins_list[v] : (uint8_t)USEQ_INS_DX1));
}
USEQ_FLASHMEM static int16_t insPos(uint8_t code) { const int8_t p = useq_ins_pos(code); return p < 0 ? 0 : p; }
USEQ_FLASHMEM static uint8_t insCode(int16_t pos) { return (pos >= 0 && pos < USEQ_INS_NUM) ? useq_ins_list[pos] : (uint8_t)USEQ_INS_DX1; }
// turning skips the engines left out of the setup (engines.h): v is the
// editor's old position +- its step (clamped), on in that direction to the
// next one in the setup; none up to the end: the last one before it, else
// old (the editors clamp). A track aimed at a left-out one keeps it until turned.
USEQ_FLASHMEM static int16_t insStep(int16_t old, int16_t v) {
  if (v == old) return v;
  const int16_t d = v > old ? 1 : -1;
  for (int16_t p = v; p >= 0 && p < USEQ_INS_NUM; p += d)
    if (!engine_useq_left_out(useq_ins_list[p])) return p;
  for (int16_t p = v - d; p != old; p -= d)
    if (!engine_useq_left_out(useq_ins_list[p])) return p;
  return old;
}
USEQ_FLASHMEM static void fmtQuant(int16_t v, char* b) { strcpy(b, useq_quantize_name((uint8_t)v)); }
USEQ_FLASHMEM static void fmtVel(int16_t v, char* b) { if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("AS PLAYED")); }
USEQ_FLASHMEM static void fmtSigned(int16_t v, char* b) { sprintf(b, PSTR("%+d"), v); }
USEQ_FLASHMEM static void fmtPercent(int16_t v, char* b) { sprintf(b, PSTR("%d %%"), v); }
USEQ_FLASHMEM static void fmtLayers(int16_t v, char* b) {
  for (uint8_t l = 0; l < 4; l++) b[l] = ((v >> l) & 1) ? '-' : (char)('1' + l);
  b[4] = 0;
  strcat(b, PSTR("  (- = MUTED)"));
}
USEQ_FLASHMEM static void fmtArpMode(int16_t v, char* b) { strcpy(b, useq_arp_mode_name((uint8_t)v)); }
USEQ_FLASHMEM static void fmtZeroAll(int16_t v, char* b) { if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("ALL")); }
USEQ_FLASHMEM static void fmtZeroOff(int16_t v, char* b) { if (v) sprintf(b, PSTR("%d / 16"), v); else strcpy(b, PSTR("OFF")); }
USEQ_FLASHMEM static void fmtArpVel(int16_t v, char* b) { if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("FROM NOTES")); }

USEQ_FLASHMEM static bool isInternal() { return notTape() && selTrack().device == USEQ_DEV_INTERNAL; }
USEQ_FLASHMEM static bool isMidi() { return notTape() && selTrack().device != USEQ_DEV_INTERNAL && selTrack().device != USEQ_DEV_CV; }
USEQ_FLASHMEM static bool isTape() { return notTape() && selTrack().mode == USEQ_TRACK_TAPE; }
// a kit (drum samples, slices, Synth Drums): the note picks the sound, so the
// arpeggiator, harmonizing and chords do not apply and their settings are hidden
USEQ_FLASHMEM static bool kitTrack() { return useq_dest_is_kit(useq_track_dest(selTrack())); }
USEQ_FLASHMEM static bool melodic() { return notTape() && !kitTrack(); }
USEQ_FLASHMEM static bool arpOn() { return melodic() && selTrack().arp.enabled; }

// functions of the table kTrackItems (named, so they can live in flash)
USEQ_FLASHMEM static int16_t useq_kTrackItems_0() { return s_tapeSel >= 0 ? (int16_t)(USEQ_NUM_TRACKS + s_tapeSel) : (int16_t)useqSel.track; }
USEQ_FLASHMEM static void useq_kTrackItems_1(int16_t v) {
  if (v >= USEQ_NUM_TRACKS) { s_tapeSel = (int8_t)(v - USEQ_NUM_TRACKS); return; }
  s_tapeSel = -1;
  useqSel.track = (uint8_t)v;
}
USEQ_FLASHMEM static int16_t useq_kTrackItems_2() { return (int16_t)selTrack().mode; }
USEQ_FLASHMEM static void useq_kTrackItems_3(int16_t v) {
  // fixed: SONG part SONG, LIVE part LIVE (linear recording: TAPE1-4)
  v = useq_is_live_track(useqSel.track) ? USEQ_TRACK_LIVE : USEQ_TRACK_PATTERN;
  selTrack().mode = (uint8_t)v;
  if (v == USEQ_TRACK_LIVE) useqStore.liveEnsurePattern(useqSel.track);   // its static pattern
  useqEngine.refreshTrack(useqSel.track);
}
// PATTERN LENGTH: LIVE track = its live pattern (polyrhythm per track);
// SONG track = patterns created when recording into an empty song cell
//USEQ_FLASHMEM static bool lenVisible() { return selTrack().mode != USEQ_TRACK_TAPE; }
USEQ_FLASHMEM static bool lenVisible() { return notTape() && selTrack().mode == USEQ_TRACK_LIVE; }
// USEQ_FLASHMEM static int16_t getLiveLen() {
//   if (selTrack().mode != USEQ_TRACK_LIVE) return (int16_t)selTrack().newLen;
//   const uint8_t p = selTrack().livePattern;
//   return p != USEQ_NONE ? (int16_t)useqStore.header(p).length : (int16_t)useqStore.song().liveDefaultLen;
// }
// USEQ_FLASHMEM static void setLiveLen(int16_t v) {
//   if (selTrack().mode != USEQ_TRACK_LIVE) { selTrack().newLen = (uint8_t)v; return; }
//   const uint8_t p = useqStore.liveEnsurePattern(useqSel.track);
//   if (p != USEQ_NONE) useqStore.setLength(p, (uint8_t)v);
//   useqStore.song().liveDefaultLen = (uint8_t)v;                          // also for new LIVE tracks
// }

USEQ_FLASHMEM static int16_t getLiveLen() {
  const uint8_t p = selTrack().livePattern;
  return p != USEQ_NONE ? (int16_t)useqStore.header(p).length : (int16_t)useqStore.song().liveDefaultLen;
}
USEQ_FLASHMEM static void setLiveLen(int16_t v) {
  const uint8_t p = useqStore.liveEnsurePattern(useqSel.track);
  if (p != USEQ_NONE) useqStore.setLength(p, (uint8_t)v);
  useqStore.song().liveDefaultLen = (uint8_t)v;
}

USEQ_FLASHMEM static void fmtLiveLen(int16_t v, char* b) {
  if (v % 16 == 0) sprintf(b, PSTR("%d (%d BAR%s)"), v, v / 16, v == 16 ? "" : "S");
  else sprintf(b, PSTR("%d STEPS"), v);
}
USEQ_FLASHMEM static int16_t useq_kTrackItems_4() { return (int16_t)selTrack().device; }
USEQ_FLASHMEM static void useq_kTrackItems_5(int16_t v) { selTrack().device = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_6() { return insPos(selTrack().instrument); }
USEQ_FLASHMEM static void useq_kTrackItems_7(int16_t v) { selTrack().instrument = insCode(insStep(insPos(selTrack().instrument), v)); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_8() { return (int16_t)selTrack().channel; }
USEQ_FLASHMEM static void useq_kTrackItems_9(int16_t v) { selTrack().channel = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_10() { return (int16_t)selTrack().harmonize; }
USEQ_FLASHMEM static void useq_kTrackItems_11(int16_t v) { selTrack().harmonize = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_12() { return (int16_t)selTrack().transpose; }
USEQ_FLASHMEM static void useq_kTrackItems_13(int16_t v) { selTrack().transpose = (int8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_14() { return (int16_t)selTrack().velocity; }
USEQ_FLASHMEM static void useq_kTrackItems_15(int16_t v) { selTrack().velocity = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_16() { return (int16_t)selTrack().swing; }
USEQ_FLASHMEM static void useq_kTrackItems_17(int16_t v) { selTrack().swing = (int8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_18() { return (int16_t)selTrack().quantize; }
USEQ_FLASHMEM static void useq_kTrackItems_19(int16_t v) { selTrack().quantize = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_20() { return (int16_t)((selTrack().flags & USEQ_TRK_MUTE) ? 1 : 0); }
USEQ_FLASHMEM static void useq_kTrackItems_21(int16_t v) { if (v) selTrack().flags |= USEQ_TRK_MUTE; else selTrack().flags &= ~USEQ_TRK_MUTE; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_22() { return (int16_t)((selTrack().flags & USEQ_TRK_SOLO) ? 1 : 0); }
USEQ_FLASHMEM static void useq_kTrackItems_23(int16_t v) { if (v) selTrack().flags |= USEQ_TRK_SOLO; else selTrack().flags &= ~USEQ_TRK_SOLO; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_24() { return (int16_t)selTrack().layerMute; }
USEQ_FLASHMEM static void useq_kTrackItems_25(int16_t v) { selTrack().layerMute = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kTrackItems_26() { return (int16_t)selTrack().arp.enabled; }
USEQ_FLASHMEM static void useq_kTrackItems_27(int16_t v) { selTrack().arp.enabled = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_28() { return (int16_t)selTrack().arp.mode; }
USEQ_FLASHMEM static void useq_kTrackItems_29(int16_t v) { selTrack().arp.mode = (uint8_t)v; refreshSel(); }
// ARP RATE in musical order: 1/128 (appended to the rate list) comes first
static const uint8_t kArpRateOrder[] = { USEQ_Q_128, USEQ_Q_64, USEQ_Q_32, USEQ_Q_16T, USEQ_Q_16, USEQ_Q_8T, USEQ_Q_8, USEQ_Q_4 };
static constexpr int16_t ARP_RATES = sizeof(kArpRateOrder);
USEQ_FLASHMEM static int16_t useq_kTrackItems_30() {
  for (int16_t i = 0; i < ARP_RATES; i++) if (kArpRateOrder[i] == selTrack().arp.rate) return i;
  return 4;                                       // 1/16
}
USEQ_FLASHMEM static void useq_kTrackItems_31(int16_t v) {
  selTrack().arp.rate = kArpRateOrder[v < 0 ? 0 : (v >= ARP_RATES ? ARP_RATES - 1 : v)];
  refreshSel();
}
USEQ_FLASHMEM static void fmtArpRate(int16_t v, char* b) {
  strcpy(b, useq_quantize_name(kArpRateOrder[v < 0 ? 0 : (v >= ARP_RATES ? ARP_RATES - 1 : v)]));
}
USEQ_FLASHMEM static int16_t useq_kTrackItems_fadeGet() { return (int16_t)selTrack().arp.fade; }
USEQ_FLASHMEM static void useq_kTrackItems_fadeSet(int16_t v) { selTrack().arp.fade = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_32() { return (int16_t)selTrack().arp.octaves; }
USEQ_FLASHMEM static void useq_kTrackItems_33(int16_t v) { selTrack().arp.octaves = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_34() { return (int16_t)selTrack().arp.octShift; }
USEQ_FLASHMEM static void useq_kTrackItems_35(int16_t v) { selTrack().arp.octShift = (int8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_36() { return (int16_t)selTrack().arp.gate; }
USEQ_FLASHMEM static void useq_kTrackItems_37(int16_t v) { selTrack().arp.gate = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_38() { return (int16_t)selTrack().arp.steps; }
USEQ_FLASHMEM static void useq_kTrackItems_39(int16_t v) { selTrack().arp.steps = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_40() { return (int16_t)selTrack().arp.maxNotes; }
USEQ_FLASHMEM static void useq_kTrackItems_41(int16_t v) { selTrack().arp.maxNotes = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_42() { return (int16_t)selTrack().arp.euclid; }
USEQ_FLASHMEM static void useq_kTrackItems_43(int16_t v) { selTrack().arp.euclid = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_44() { return (int16_t)selTrack().arp.euclidOffs; }
USEQ_FLASHMEM static void useq_kTrackItems_45(int16_t v) { selTrack().arp.euclidOffs = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_46() { return (int16_t)selTrack().arp.velocity; }
USEQ_FLASHMEM static void useq_kTrackItems_47(int16_t v) { selTrack().arp.velocity = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_48() { return (int16_t)selTrack().arp.noteRepeat; }
USEQ_FLASHMEM static void useq_kTrackItems_49(int16_t v) { selTrack().arp.noteRepeat = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_50() { return (int16_t)selTrack().arp.swing; }
USEQ_FLASHMEM static void useq_kTrackItems_51(int16_t v) { selTrack().arp.swing = (int8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_52() { return (int16_t)selTrack().arp.latch; }
USEQ_FLASHMEM static void useq_kTrackItems_53(int16_t v) { selTrack().arp.latch = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static int16_t useq_kTrackItems_54() { return (int16_t)selTrack().arp.freerun; }
USEQ_FLASHMEM static void useq_kTrackItems_55(int16_t v) { selTrack().arp.freerun = (uint8_t)v; refreshSel(); }
USEQ_FLASHMEM static void useq_kTrackItems_56() { useqStore.clearTape(useqSel.track); useq_ui_message(PSTR("TAPE CLEARED")); }

// CHORD VOICES: notes per chord on this track (0 = as entered in each chord)
USEQ_FLASHMEM static int16_t chordVoicesGet() { return (int16_t)selTrack().chordVoices; }
USEQ_FLASHMEM static void chordVoicesSet(int16_t v) { selTrack().chordVoices = (uint8_t)v; }
USEQ_FLASHMEM static void fmtChordVoices(int16_t v, char* b) { if (v) sprintf(b, PSTR("%d"), v); else strcpy(b, PSTR("AS ENTERED")); }

// ---- TAPE1-4 (the song track): four linear tracks with their own setup ----
// the LIVE / SONG page opens TRACK with a TAPE selected
// TRACK follows the selection of the page you come from: a TAPE selected on
// LIVE / SONG (or open in the TAPE editor) shows that TAPE, a track selected
// anywhere else shows that track.
static uint8_t s_tapeSelTrack = 0xFF;               // useqSel.track when the TAPE was selected
USEQ_FLASHMEM void useq_track_view_select_tape(uint8_t layer) {
  if (layer >= USEQ_NUM_LAYERS) return;
  s_tapeSel = (int8_t)layer;
  s_tapeSelTrack = useqSel.track;
}
USEQ_FLASHMEM void useq_track_view_select_track() { s_tapeSel = -1; }
USEQ_FLASHMEM int8_t useq_track_view_tape() { return s_tapeSel; }
USEQ_FLASHMEM static UseqTapeCfg& tapeCfg() { return useqTapeCfg[s_tapeSel & 3]; }
// STATE: PLAY (0) / MUTE (1); REC is set by the REC button only (shown here)
USEQ_FLASHMEM static int16_t tapeStateGet() { return useq_tape_state((uint8_t)s_tapeSel) == USEQ_TAPE_MUTE ? 1 : 0; }
USEQ_FLASHMEM static void tapeStateSet(int16_t v) {
  if (useq_tape_state((uint8_t)s_tapeSel) == USEQ_TAPE_REC) { useq_ui_message(PSTR("RECORDING: REC BUTTON")); return; }
  useq_tape_set_state((uint8_t)s_tapeSel, v ? USEQ_TAPE_MUTE : USEQ_TAPE_PLAY);
}
USEQ_FLASHMEM static void fmtTapeState(int16_t v, char* b) {
  if (useq_tape_state((uint8_t)s_tapeSel) == USEQ_TAPE_REC) strcpy(b, PSTR("REC (REC BUTTON)"));
  else strcpy(b, v ? PSTR("MUTE") : PSTR("PLAY"));
}
USEQ_FLASHMEM static bool tapeInternal() { return tapeSel() && tapeCfg().device == USEQ_DEV_INTERNAL; }
USEQ_FLASHMEM static bool tapeMidi() { return tapeSel() && tapeCfg().device != USEQ_DEV_INTERNAL && tapeCfg().device != USEQ_DEV_CV; }
USEQ_FLASHMEM static int16_t tapeQGet() { return (int16_t)tapeCfg().quantize; }
USEQ_FLASHMEM static void tapeQSet(int16_t v) { tapeCfg().quantize = (uint8_t)v; }
USEQ_FLASHMEM static int16_t tapeDevGet() { return (int16_t)tapeCfg().device; }
USEQ_FLASHMEM static void tapeDevSet(int16_t v) { useq_input_all_off(); tapeCfg().device = (uint8_t)v; }
USEQ_FLASHMEM static int16_t tapeInsGet() { return insPos(tapeCfg().instrument); }
USEQ_FLASHMEM static void tapeInsSet(int16_t v) { useq_input_all_off(); tapeCfg().instrument = insCode(insStep(insPos(tapeCfg().instrument), v)); }
USEQ_FLASHMEM static int16_t tapeChGet() { return (int16_t)tapeCfg().channel; }
USEQ_FLASHMEM static void tapeChSet(int16_t v) { useq_input_all_off(); tapeCfg().channel = (uint8_t)v; }
USEQ_FLASHMEM static void tapeClearMutes() {
  char m[24];
  snprintf(m, sizeof(m), PSTR("%u MUTES CLEARED"), useqStore.clearSongTapeLayer((uint8_t)s_tapeSel, false));
  useq_ui_message(m);
}
void useq_open_tape_track(uint8_t tape);    // unified_seq_ui.cpp
USEQ_FLASHMEM static void tapeEdit() { useq_open_tape_track((uint8_t)s_tapeSel); }
USEQ_FLASHMEM static void tapeClearAll() {
  useqStore.clearSongTapeLayer((uint8_t)s_tapeSel, true);
  useqStore.clearTape(useq_tape_store((uint8_t)s_tapeSel));   // its own notes
  useq_ui_message(PSTR("TAPE CLEARED"));
}

static const UseqListItem kTrackItems[] PROGMEM = {
  { "TRACK", useq_kTrackItems_0, useq_kTrackItems_1,
    0, USEQ_NUM_TRACKS + USEQ_NUM_LAYERS - 1, 4, fmtTrack, nullptr, false, nullptr },
  { "STATE", tapeStateGet, tapeStateSet,
    0, 1, 1, fmtTapeState, nullptr, false, tapeSel },
  { "DEVICE", tapeDevGet, tapeDevSet,
    0, USEQ_DEV_CV, 1, fmtDevice, nullptr, false, tapeSel },
  { "INSTRUMENT", tapeInsGet, tapeInsSet,
    0, USEQ_INS_NUM - 1, 4, fmtInstr, nullptr, false, tapeInternal },
  { "MIDI CHANNEL", tapeChGet, tapeChSet,
    1, 16, 4, nullptr, nullptr, false, tapeMidi },
  { "REC QUANTIZE", tapeQGet, tapeQSet,
    0, USEQ_Q_4, 1, fmtQuant, nullptr, false, tapeSel },
  { "EDIT NOTES", nullptr, nullptr, 0, 0, 0, nullptr, tapeEdit, false, tapeSel },
  { "CLEAR MUTES", nullptr, nullptr, 0, 0, 0, nullptr, tapeClearMutes, true, tapeSel },
  { "CLEAR TAPE", nullptr, nullptr, 0, 0, 0, nullptr, tapeClearAll, true, tapeSel },
  { "MODE", useq_kTrackItems_2, useq_kTrackItems_3,
    0, 2, 1, fmtMode, nullptr, false, notTape },
  { "LIVE PAT LEN", getLiveLen, setLiveLen,
    1, USEQ_MAX_STEPS, 16, fmtLiveLen, nullptr, false, lenVisible },
  { "DEVICE", useq_kTrackItems_4, useq_kTrackItems_5,
    0, USEQ_DEV_CV, 1, fmtDevice, nullptr, false, notTape },
  { "INSTRUMENT", useq_kTrackItems_6, useq_kTrackItems_7,
    0, USEQ_INS_NUM - 1, 4, fmtInstr, nullptr, false, isInternal },
  { "MIDI CHANNEL", useq_kTrackItems_8, useq_kTrackItems_9,
    1, 16, 4, nullptr, nullptr, false, isMidi },
  { "HARMONIZE", useq_kTrackItems_10, useq_kTrackItems_11,
    0, USEQ_HARM_COUNT - 1, 1, fmtHarm, nullptr, false, melodic },
  { "TRANSPOSE", useq_kTrackItems_12, useq_kTrackItems_13,
    -48, 48, 12, fmtSigned, nullptr, false, notTape },
  { "VELOCITY", useq_kTrackItems_14, useq_kTrackItems_15,
    0, 127, 10, fmtVel, nullptr, false, notTape },
  { "CHORD / ARP VEL", useq_kTrackItems_46, useq_kTrackItems_47,
    0, 127, 10, fmtArpVel, nullptr, false, melodic },
  { "CHORD VOICES", chordVoicesGet, chordVoicesSet,
    0, 8, 1, fmtChordVoices, nullptr, false, melodic },
  { "SWING", useq_kTrackItems_16, useq_kTrackItems_17,
    -50, 50, 10, fmtSigned, nullptr, false, notTape },
  { "REC QUANTIZE", useq_kTrackItems_18, useq_kTrackItems_19,
    0, USEQ_Q_4, 1, fmtQuant, nullptr, false, notTape },
  { "MUTE", useq_kTrackItems_20,
    useq_kTrackItems_21,
    0, 1, 1, fmtOnOff, nullptr, false, notTape },
  { "SOLO", useq_kTrackItems_22,
    useq_kTrackItems_23,
    0, 1, 1, fmtOnOff, nullptr, false, notTape },
  { "LAYERS", useq_kTrackItems_24, useq_kTrackItems_25,
    0, 15, 1, fmtLayers, nullptr, false, notTape },
  { "ARPEGGIATOR", useq_kTrackItems_26, useq_kTrackItems_27,
    0, 1, 1, fmtOnOff, nullptr, false, melodic },
  { "  ARP MODE", useq_kTrackItems_28, useq_kTrackItems_29,
    0, USEQ_ARP_COUNT - 1, 1, fmtArpMode, nullptr, false, arpOn },
  { "  ARP RATE", useq_kTrackItems_30, useq_kTrackItems_31,
    0, ARP_RATES - 1, 1, fmtArpRate, nullptr, false, arpOn },
  { "  ARP OCTAVES", useq_kTrackItems_32, useq_kTrackItems_33,
    1, 4, 1, nullptr, nullptr, false, arpOn },
  { "  ARP OCT SHIFT", useq_kTrackItems_34, useq_kTrackItems_35,
    -2, 2, 1, fmtSigned, nullptr, false, arpOn },
  { "  ARP GATE", useq_kTrackItems_36, useq_kTrackItems_37,
    5, 200, 10, fmtPercent, nullptr, false, arpOn },
  { "  ARP STEPS", useq_kTrackItems_38, useq_kTrackItems_39,
    0, 64, 4, fmtZeroAll, nullptr, false, arpOn },
  { "  ARP MAX NOTES", useq_kTrackItems_40, useq_kTrackItems_41,
    0, 64, 4, fmtZeroAll, nullptr, false, arpOn },
  { "  ARP EUCLID", useq_kTrackItems_42, useq_kTrackItems_43,
    0, 16, 4, fmtZeroOff, nullptr, false, arpOn },
  { "  ARP EUCL. OFFS", useq_kTrackItems_44, useq_kTrackItems_45,
    0, 15, 4, nullptr, nullptr, false, arpOn },
  { "  ARP FADE OUT", useq_kTrackItems_fadeGet, useq_kTrackItems_fadeSet,
    0, 1, 1, fmtOnOff, nullptr, false, arpOn },
  { "  ARP NOTE REPEAT", useq_kTrackItems_48, useq_kTrackItems_49,
    0, 8, 1, nullptr, nullptr, false, arpOn },
  { "  ARP SWING", useq_kTrackItems_50, useq_kTrackItems_51,
    0, 50, 10, fmtPercent, nullptr, false, arpOn },
  { "  ARP LATCH", useq_kTrackItems_52, useq_kTrackItems_53,
    0, 1, 1, fmtOnOff, nullptr, false, arpOn },
  { "  ARP FREERUN", useq_kTrackItems_54, useq_kTrackItems_55,
    0, 1, 1, fmtOnOff, nullptr, false, arpOn },
  { "CLEAR TAPE", nullptr, nullptr, 0, 0, 0, nullptr,
    useq_kTrackItems_56, true, isTape },
};

// TRACK SETUP with the euclidean circle of the old arpeggiator page. It is
// shown while the cursor is on an ARP setting (bottom right, 4 px above the
// separator line); the value fields end left of it then, so the rows never
// paint over it. It is drawn once on entering the ARP settings and cleared
// once on leaving them; EUCLID / EUCL. OFFS redraw the outer ring, the
// playing slot only moves one dot of the inner ring.
//   outer ring: the 16 grid slots, red = plays (EUCL. OFFS turns it)
//   inner ring: the slot that played last (red = hit, white = skipped)
namespace {
  class UseqTrackView : public UseqListView {
  public:
    using UseqListView::UseqListView;

    USEQ_FLASHMEM void enter() override {
      circleOn_ = false;
      if (s_tapeSel >= 0 && useqSel.track != s_tapeSelTrack) s_tapeSel = -1;   // another track selected since
      UseqListView::enter();
    }

    USEQ_FLASHMEM void draw(bool full) override {
      const bool want = inArp();
      if (want != circleOn_) { circleOn_ = want; full = true; }   // on / off: rows in their new width
      UseqListView::draw(full);
      if (!want) return;
      const UseqArpConfig& a = useqStore.track(useqSel.track).arp;
      if (full || a.euclid != shownK_ || a.euclidOffs != shownOffs_) drawCircle();
    }

    USEQ_FLASHMEM void periodic() override {
      UseqListView::periodic();
      if (inArp() != circleOn_) { dirty = true; return; }
      if (!circleOn_) return;
      // EUCLID / EUCL. OFFS changed: the list redraws only the row, so the
      // outer ring is drawn again here (also while stopped)
      const UseqArpConfig& a = useqStore.track(useqSel.track).arp;
      if (a.euclid != shownK_ || a.euclidOffs != shownOffs_) { drawCircle(); return; }
      const int16_t pos = useqEngine.arpEuclidPos(useqSel.track);
      if (pos != shownPos_) {                          // only the two dots of the inner ring
        drawInner(shownPos_, false);
        drawInner(pos, true);
        shownPos_ = pos;
      }
    }

  protected:
    USEQ_FLASHMEM int16_t valueWidth() const override {
      return circleOn_ ? (int16_t)(CX - R_OUT - D_OUT - 4 - VALUE_X) : (int16_t)(UseqLayout::W - VALUE_X);
    }

  private:
    // bottom right: the outer dots end 4 px above the separator line
    static constexpr int16_t R_OUT = 32, R_IN = 21, D_OUT = 4, D_IN = 3;
    static constexpr int16_t CX = UseqLayout::W - 5 - R_OUT - D_OUT;
    static constexpr int16_t CY = UseqLayout::H - BAR_H - 4 - R_OUT - D_OUT;
    bool    circleOn_ = false;
    uint8_t shownK_ = 0xFF, shownOffs_ = 0xFF;
    int16_t shownPos_ = -1;

    // the cursor is on one of the ARP settings (shown while the arp is on)
    USEQ_FLASHMEM bool inArp() const {
      return useqStore.track(useqSel.track).arp.enabled && strncmp(items_[cursor_].label, PSTR("  ARP"), 5) == 0;
    }

    // slot i (0 = top, clockwise) of a ring: x / y of its dot
    USEQ_FLASHMEM static void dotPos(uint8_t i, int16_t r, int16_t& x, int16_t& y) {
      static const int8_t kSin[16] = { 0, 49, 90, 118, 127, 118, 90, 49, 0, -49, -90, -118, -127, -118, -90, -49 };
      x = (int16_t)(CX + (int32_t)r * kSin[i] / 127);
      y = (int16_t)(CY - (int32_t)r * kSin[(i + 4) & 15] / 127);
    }

    // the same test as UseqEngine::euclidHit(); EUCLID 0 / 16 = every slot
    USEQ_FLASHMEM bool hit(uint8_t i) const {
      const UseqArpConfig& a = useqStore.track(useqSel.track).arp;
      if (a.euclid == 0 || a.euclid >= 16) return true;
      return ((((i + a.euclidOffs) % 16) * a.euclid) % 16) < a.euclid;
    }

    USEQ_FLASHMEM void drawInner(int16_t i, bool on) {
      if (i < 0 || i > 15) return;
      int16_t x, y;
      dotPos((uint8_t)i, R_IN, x, y);
      ug_circle(x, y, D_IN, on ? (hit((uint8_t)i) ? RED : COLOR_SYSTEXT) : GREY4);
    }

    USEQ_FLASHMEM void drawCircle() {
      const UseqArpConfig& a = useqStore.track(useqSel.track).arp;
      shownPos_ = useqEngine.arpEuclidPos(useqSel.track);
      for (uint8_t i = 0; i < 16; i++) {
        int16_t x, y;
        dotPos(i, R_OUT, x, y);
        ug_circle(x, y, D_OUT, hit(i) ? RED : GREY3);
        drawInner(i, (int16_t)i == shownPos_);
      }
      shownK_ = a.euclid;
      shownOffs_ = a.euclidOffs;
    }
  };
}

static UseqTrackView s_trackView("TRACK", "TRACK SETUP", kTrackItems,
  sizeof(kTrackItems) / sizeof(kTrackItems[0]));

// ============================================================================
//  MORE: settings, demo, memory
// ============================================================================
USEQ_FLASHMEM static uint8_t useq_find_drum(uint8_t drumClass, uint8_t fallback) {
  for (uint16_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
    if (drum_config[i].drum_class == drumClass) return drum_config[i].midinote;
  return fallback;
}

// A small song to hear the engine before the editors exist
USEQ_FLASHMEM static void useq_build_demo() {
  useq_stop();
  UseqStore& s = useqStore;
  s.clearAll();
  useq_patt_forget_preview();

  s.track(0).instrument = USEQ_INS_DRUM;
  s.track(1).instrument = USEQ_INS_DX1;
  s.track(2).instrument = USEQ_INS_DX2;
  s.track(3).instrument = USEQ_INS_EPIANO;
  s.track(3).arp.enabled = 1;
  s.track(3).arp.mode = USEQ_ARP_UPDOWN;
  s.track(3).arp.rate = USEQ_Q_16;
  s.track(3).arp.octaves = 2;
  s.track(3).arp.gate = 60;

  const uint8_t kick = useq_find_drum(1, 36), snare = useq_find_drum(2, 38), hat = useq_find_drum(3, 42);

  // P00 beat, P04 fill
  for (uint8_t st = 0; st < 16; st += 4) s.insertNote(0, useq_make_note(st, 0, kick, 110, 6));
  s.insertNote(0, useq_make_note(4, 0, snare, 100, 6));
  s.insertNote(0, useq_make_note(12, 0, snare, 100, 6));
  for (uint8_t st = 2; st < 16; st += 4) s.insertNote(0, useq_make_note(st, 0, hat, 80, 6));
  s.copyPattern(0, 4);
  s.insertNote(4, useq_make_note(10, 0, kick, 100, 6));
  s.insertNote(4, useq_make_note(14, 0, snare, 90, 6));
  s.insertNote(4, useq_make_note(15, 0, snare, 110, 6));
  s.header(0).viewHint = s.header(4).viewHint = USEQ_VIEW_DRUM;

  // P01 bass line (A minor)
  const uint8_t bass[][2] = { { 0, 33 }, { 3, 33 }, { 6, 45 }, { 8, 33 }, { 11, 36 }, { 14, 38 } };
  for (auto& b : bass) s.insertNote(1, useq_make_note(b[0], 0, b[1], 100, 14));

  // P02 chords: Am, F; with reverb on the first step
  s.insertNote(2, useq_make_note(0, 0, 57, 80, 7 * 24, 0, USEQ_KIND_CHORD, useq_chord_aux(USEQ_CHORD_MINOR, 4)));
  s.insertNote(2, useq_make_note(8, 0, 53, 80, 7 * 24, 0, USEQ_KIND_CHORD, useq_chord_aux(USEQ_CHORD_MAJOR, 4)));
  s.addFx(2, 0, USEQ_FX_REV, 40);
  s.header(2).viewHint = USEQ_VIEW_CHORD;

  // P03 arp source: one long chord
  s.insertNote(3, useq_make_note(0, 0, 69, 90, 15 * 24, 0, USEQ_KIND_CHORD, useq_chord_aux(USEQ_CHORD_MIN7, 4)));

  s.setChainSlot(0, 0, 0); s.setChainSlot(0, 1, 0); s.setChainSlot(0, 2, 0); s.setChainSlot(0, 3, 4);
  s.setChainSlot(1, 0, 1); s.setChainSlot(1, 1, 1, -4);
  s.setChainSlot(2, 0, 2);
  s.setChainSlot(3, 0, 3);

  s.setSongCell(0, 0, 0); s.setSongCell(0, 1, 1); s.setSongCell(0, 2, 2);
  s.setSongCell(1, 0, 0); s.setSongCell(1, 1, 1); s.setSongCell(1, 2, 2); s.setSongCell(1, 3, 3);

  useqSel = UseqSelection();
  useqSel.track = 1;
  useqSel.pattern = 1;
  useqSel.chain = 1;
  useq_ui_message(PSTR("DEMO LOADED"));
  useq_ui_full_redraw();
}

// ---- recording and metronome ----
static int16_t s_metroMode = UseqEngine::METRO_REC, s_metroVol = 100;

USEQ_FLASHMEM static void applyMetronome() {
  useqEngine.setMetronome((uint8_t)s_metroMode, useq_drum_note_of_class(3, 42), useq_drum_note_of_class(1, 36),
    (uint8_t)s_metroVol);
}
USEQ_FLASHMEM static void fmtCountIn(int16_t v, char* b) { if (v) sprintf(b, PSTR("%d BAR%s"), v, v > 1 ? "S" : ""); else strcpy(b, PSTR("OFF")); }
USEQ_FLASHMEM static void fmtAdvance(int16_t v, char* b) { strcpy(b, v ? PSTR("NEXT STEP") : PSTR("KEEP")); }
USEQ_FLASHMEM static void fmtMetro(int16_t v, char* b) {
  static const char* const n[] = { "OFF", "ON", "WHEN RECORDING" };
  strcpy(b, n[v < 3 ? v : 0]);
}

// ---- save / load / import ----
#ifndef PERFORMANCE_NUM_MIN
#define PERFORMANCE_NUM_MIN 0
#endif
#ifndef PERFORMANCE_NUM_MAX
#define PERFORMANCE_NUM_MAX 99
#endif
static int16_t s_perf = 0;
static int16_t s_perfCached = -1;           // performance whose name is cached
static int16_t s_importSounds = 1;

// the firmware's performance loader, exactly as the Load Performance page
// uses it (UI.cpp): instrument settings (voices, E-Piano, MicroSynth,
// Braids, samples, effects, MIDI channels) as selected in the Load
// Performance options, Dexed bank-select state cleared, warning on
// duplicate MIDI channels. The old sequencer data it loads goes into the
// old structures and is not used by the new sequencer.
extern bool load_performance_and_check_midi(uint8_t perf);

// "12 MY SONG *": number, name of the performance, * = a project of the new
// sequencer is saved there. Read from the SD card only when the number changes.
USEQ_FLASHMEM static void fmtPerf(int16_t v, char* b) {
  static char name[13];
  static bool saved = false;
  if (v != s_perfCached) {
    s_perfCached = v;
    useq_performance_name(*useq_sd_io(), (uint8_t)v, name, sizeof(name));
    saved = useq_saved_exists(*useq_sd_io(), (uint8_t)v);
  }
  snprintf(b, 24, PSTR("%d %s%s"), v, name[0] ? name : "-", saved ? PSTR(" *") : "");
}


USEQ_FLASHMEM static void useq_ui_import() {
  useq_stop();
  if (s_importSounds) load_performance_and_check_midi((uint8_t)s_perf);
  UseqImportReport rep;
  if (!useq_import_old(*useq_sd_io(), useqStore, (uint8_t)s_perf, rep)) {
    useq_ui_message(PSTR("NO OLD SEQ DATA"));
    return;
  }
  useq_patt_forget_preview();
  if (rep.bpm > 0) useq_set_bpm(rep.bpm);
  // the old clock setting: 0 internal, 1 MIDI slave, 2 MIDI master
  useq_set_clock_mode(rep.clock == 1 ? USEQ_CLOCK_SLAVE : (rep.clock == 2 ? USEQ_CLOCK_MASTER : USEQ_CLOCK_INTERNAL));
  useqSel = UseqSelection();
  char m[24];
  const uint8_t n = rep.lsdjTracks + rep.liveTracks + rep.tapeTracks;
  if (rep.skipped) snprintf(m, sizeof(m), PSTR("%u TRK, %u SKIPPED"), n, rep.skipped);
  else snprintf(m, sizeof(m), PSTR("IMPORTED %u TRACKS"), n);
  useq_ui_message(m);
  useq_ui_full_redraw();
}

// ---- the 5 previous saves of this performance's project ----
// Every save keeps the one before it (useq1.bak = the previous one ..
// useq5.bak). No clock: they are told apart by the save number, which counts
// the saves of the project.
extern config_t configuration;
static int16_t s_backup = 1;
static int16_t s_backupCached = -1;
static uint32_t s_backupNo = 0;
static bool s_backupThere = false;
USEQ_FLASHMEM static uint8_t curPerf() { return configuration.sys.performance_number; }
USEQ_FLASHMEM static void fmtBackup(int16_t v, char* b) {
  static uint32_t seenSave = 0;
  static uint8_t seenPerf = 0xFF;
  if (v != s_backupCached || seenSave != useq_save_number() || seenPerf != curPerf()) {   // SD read only on a change
    s_backupCached = v;
    seenSave = useq_save_number();
    seenPerf = curPerf();
    s_backupThere = useq_backup_info(*useq_sd_io(), curPerf(), (uint8_t)v, s_backupNo);
  }
  if (!s_backupThere) snprintf(b, 24, PSTR("%u BACK  (NONE)"), (unsigned)(v % 10));
  else if (s_backupNo) snprintf(b, 24, PSTR("%u BACK  SAVE #%u"), (unsigned)(v % 10), (unsigned)(s_backupNo % 100000u));   // fits
  else snprintf(b, 24, PSTR("%u BACK  (OLDER)"), (unsigned)(v % 10));
}
USEQ_FLASHMEM static void fmtSaveNo(int16_t, char* b) {
  if (useq_save_number()) sprintf(b, PSTR("#%lu  PERF %u"), (unsigned long)useq_save_number(), curPerf());
  else sprintf(b, PSTR("NOT SAVED  PERF %u"), curPerf());
}
USEQ_FLASHMEM static int16_t backupGet() { return s_backup; }
USEQ_FLASHMEM static void backupSet(int16_t v) { s_backup = v; }
USEQ_FLASHMEM static int16_t saveNoGet() { return (int16_t)(useq_save_number() & 0x7FFF); }
USEQ_FLASHMEM static void useq_ui_restore() {
  useq_stop();
  if (!useq_restore_backup(*useq_sd_io(), useqStore, useqEngine, curPerf(), (uint8_t)s_backup)) {
    useq_ui_message(PSTR("NO SUCH SAVE"));
    return;
  }
  useq_patt_forget_preview();
  useqSel = UseqSelection();
  s_backupCached = -1;
  useq_ui_message(PSTR("RESTORED: SAVE PERF TO KEEP"));
  useq_ui_full_redraw();
}

USEQ_FLASHMEM static void fmtBpm(int16_t v, char* b) { sprintf(b, PSTR("%d"), v); }
USEQ_FLASHMEM static void fmtClock(int16_t v, char* b) {
  static const char* const n[] = { "INTERNAL", "MIDI MASTER", "MIDI SLAVE" };
  strcpy(b, n[v < 3 ? v : 0]);
}
USEQ_FLASHMEM static void fmtNotes(int16_t, char* b) {
  sprintf(b, PSTR("%lu / %lu"), (unsigned long)useqStore.totalNotes(), (unsigned long)useqStore.noteBudget());
}
USEQ_FLASHMEM static void fmtFx(int16_t, char* b) { sprintf(b, PSTR("%lu"), (unsigned long)useqStore.totalFx()); }

// functions of the table kMoreItems (named, so they can live in flash)
USEQ_FLASHMEM static int16_t useq_kMoreItems_0() { return (int16_t)(useq_get_bpm() + 0.5f); }
USEQ_FLASHMEM static void useq_kMoreItems_1(int16_t v) { useq_set_bpm((float)v); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_2() { return (int16_t)useqEngine.clockMode(); }
USEQ_FLASHMEM static void useq_kMoreItems_3(int16_t v) { useq_set_clock_mode((UseqClockMode)v); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_12() { return (int16_t)useqStore.songAutoCount(); }
USEQ_FLASHMEM static void useq_kMoreItems_13(int16_t v, char* b) { sprintf(b, PSTR("%d ENTRIES"), v); }
USEQ_FLASHMEM static void useq_kMoreItems_14() { useqStore.clearSongAuto(); useq_ui_message(PSTR("SONG MUTES CLEARED")); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_21() { return (int16_t)useqRecorder.cfg.countInBars; }
USEQ_FLASHMEM static void useq_kMoreItems_22(int16_t v) { useqRecorder.cfg.countInBars = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kMoreItems_23() { return (int16_t)useqRecorder.cfg.recordControllers; }
USEQ_FLASHMEM static void useq_kMoreItems_24(int16_t v) { useqRecorder.cfg.recordControllers = (uint8_t)v; }
USEQ_FLASHMEM static int16_t useq_kMoreItems_25() { return (int16_t)useqRecorder.cfg.stepAdvance; }
USEQ_FLASHMEM static void useq_kMoreItems_26(int16_t v) { useqRecorder.cfg.stepAdvance = (uint8_t)v; }
// STEP PREVIEW: the pattern editor plays the step under the cursor (sys.json)
USEQ_FLASHMEM static int16_t stepPreviewGet() { return (int16_t)useq_step_preview_mode; }
USEQ_FLASHMEM static void stepPreviewSet(int16_t v) {
  if ((uint8_t)v == useq_step_preview_mode) return;
  useq_step_preview_mode = (uint8_t)v;
  useq_step_preview_mode_changed();              // saved to sys.json a moment later
  if (!useq_step_preview_allowed()) useq_preview_stop();
}
USEQ_FLASHMEM static void fmtStepPreview(int16_t v, char* b) {
  static const char* const n[USEQ_STEP_PREVIEW_COUNT] = { "OFF", "WHEN STOPPED", "ALWAYS" };
  strcpy(b, n[v >= 0 && v < USEQ_STEP_PREVIEW_COUNT ? v : 0]);
}
USEQ_FLASHMEM static int16_t useq_kMoreItems_27() { return s_metroMode; }
USEQ_FLASHMEM static void useq_kMoreItems_28(int16_t v) { s_metroMode = v; applyMetronome(); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_29() { return s_metroVol; }
USEQ_FLASHMEM static void useq_kMoreItems_30(int16_t v) { s_metroVol = v; applyMetronome(); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_31() { return s_perf; }
USEQ_FLASHMEM static void useq_kMoreItems_32(int16_t v) { s_perf = v; }
USEQ_FLASHMEM static int16_t useq_kMoreItems_33() { return s_importSounds; }
USEQ_FLASHMEM static void useq_kMoreItems_34(int16_t v) { s_importSounds = v; }
USEQ_FLASHMEM static void useq_kMoreItems_35() { useq_stop(); useqStore.clearAll(); useq_patt_forget_preview(); useqSel = UseqSelection(); useq_ui_message("CLEARED"); useq_ui_full_redraw(); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_36() { return (int16_t)(useqStore.totalNotes() & 0x7FFF); }
USEQ_FLASHMEM static int16_t useq_kMoreItems_37() { return (int16_t)(useqStore.totalFx() & 0x7FFF); }

static const UseqListItem kMoreItems[] PROGMEM = {
  { "BPM", useq_kMoreItems_0, useq_kMoreItems_1,
    20, 300, 10, fmtBpm, nullptr, false, nullptr },
  { "CLOCK", useq_kMoreItems_2, useq_kMoreItems_3,
    0, 2, 1, fmtClock, nullptr, false, nullptr },
  { "CLEAR SONG MUTES", useq_kMoreItems_12, nullptr, 0, 0, 0,
    useq_kMoreItems_13,
    useq_kMoreItems_14, true, nullptr },
  { "COUNT-IN", useq_kMoreItems_21, useq_kMoreItems_22,
    0, 2, 1, fmtCountIn, nullptr, false, nullptr },
  { "REC CONTROLLERS", useq_kMoreItems_23,
    useq_kMoreItems_24, 0, 1, 1, fmtOnOff, nullptr, false, nullptr },
  { "STEP REC ADVANCE", useq_kMoreItems_25,
    useq_kMoreItems_26, 0, 1, 1, fmtAdvance, nullptr, false, nullptr },
  { "STEP PREVIEW", stepPreviewGet, stepPreviewSet,
    0, USEQ_STEP_PREVIEW_COUNT - 1, 1, fmtStepPreview, nullptr, false, nullptr },
  { "METRONOME", useq_kMoreItems_27, useq_kMoreItems_28,
    0, 2, 1, fmtMetro, nullptr, false, nullptr },
  { "METRO VOLUME", useq_kMoreItems_29, useq_kMoreItems_30,
    10, 127, 10, nullptr, nullptr, false, nullptr },
  { "IMPORT FROM PERF", useq_kMoreItems_31, useq_kMoreItems_32,
    PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX, 10, fmtPerf, nullptr, false, nullptr },
  { "  IMPORT OLD SEQUENCERS", nullptr, nullptr, 0, 0, 0, nullptr, useq_ui_import, true, nullptr },
  { "  IMPORT LOADS SOUNDS", useq_kMoreItems_33, useq_kMoreItems_34,
    0, 1, 1, fmtOnOff, nullptr, false, nullptr },
  { "LOAD DEMO SONG", nullptr, nullptr, 0, 0, 0, nullptr, useq_build_demo, true, nullptr },
  { "PROJECT SAVE", saveNoGet, nullptr, 0, 0, 0, fmtSaveNo, nullptr, false, nullptr },
  { "PREVIOUS SAVE", backupGet, backupSet, 1, USEQ_BACKUPS, 1, fmtBackup, nullptr, false, nullptr },
  { "  RESTORE IT", nullptr, nullptr, 0, 0, 0, nullptr, useq_ui_restore, true, nullptr },
  { "CLEAR PROJECT", nullptr, nullptr, 0, 0, 0, nullptr,
    useq_kMoreItems_35,
    true, nullptr },
  { "NOTES IN USE", useq_kMoreItems_36, nullptr, 0, 0, 0, fmtNotes, nullptr, false, nullptr },
  { "STEP FX IN USE", useq_kMoreItems_37, nullptr, 0, 0, 0, fmtFx, nullptr, false, nullptr },
};

static UseqListView s_moreView("MORE", "SETTINGS", kMoreItems, sizeof(kMoreItems) / sizeof(kMoreItems[0]));

// ============================================================================
//  Views of this file (the tab table is in unified_seq_ui.cpp)
// ============================================================================
USEQ_FLASHMEM UseqView* useq_track_view() { return &s_trackView; }
USEQ_FLASHMEM UseqView* useq_more_view() { return &s_moreView; }
