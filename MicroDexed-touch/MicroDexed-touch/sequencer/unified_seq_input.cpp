// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_input.cpp : notes and controllers played into the sequencer
// ============================================================================
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_input.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_output.h"
#include "sequencer/unified_seq_record.h"
#include "sequencer/unified_seq_tools.h"
#include "sequencer/unified_seq_transport.h"

int8_t useq_ui_track_tab_tape();   // unified_seq_ui.cpp: TRACK tab with a TAPE selected
void useq_recorder_set_tape(int8_t tape);   // unified_seq_record.cpp: record into TAPE1-4 (-1: a track)

namespace {
  bool s_active = false;
  UseqStepInputFn s_stepFn = nullptr;
  // what a sounding note was sent to (the selection may change while it is held)
  struct Held { uint8_t dest; uint8_t sent; uint8_t track; bool viaArp; bool used; };
  Held s_held[128];

  // what the input plays and records: the TAPE in REC state, else the selected
  // track. In TRACK with a TAPE selected (not in REC) the input plays that
  // TAPE's sound to try it, but records nothing.
  // track: for a TAPE its own tape in the store (useq_tape_store), no SONG / LIVE track
  struct Target { uint8_t track; uint8_t dest; int8_t tape; bool rec; };
  USEQ_FLASHMEM Target target() {
    const int8_t l = useq_tape_input_layer();
    if (l >= 0) return { useq_tape_store((uint8_t)l), useq_tape_dest((uint8_t)l), l, true };
    const int8_t tl = useq_ui_track_tab_tape();
    if (tl >= 0 && tl < USEQ_NUM_LAYERS) return { useq_tape_store((uint8_t)tl), useq_tape_dest((uint8_t)tl), tl, false };
    return { useqSel.track, useq_track_dest(useqStore.track(useqSel.track)), -1, true };
  }
  // the recorder records into a TAPE or a track
  USEQ_FLASHMEM void recTarget(const Target& tg) {
    useq_recorder_set_tape(tg.rec ? tg.tape : (int8_t)-1);
    useqRecorder.setTrack(tg.track);
  }

  // keys held right now (for the CHORD view)
  uint32_t s_keyDown[4] = { 0, 0, 0, 0 };
  uint8_t  s_keysVersion = 0;

  // Chord Arranger: notes held in the chord zone
  uint8_t s_chordHeld[8];
  uint8_t s_chordCount = 0;
  char s_chordName[16] = "";

  USEQ_FLASHMEM void chordZoneNote(uint8_t note, bool on) {
    if (on) {
      if (s_chordCount < 8) s_chordHeld[s_chordCount++] = note;
      if (s_chordCount < 3) return;                     // like the old arranger: from 3 notes
      UseqChordInfo c;
      const char* type = nullptr;
      if (!useq_detect_chord(s_chordHeld, s_chordCount, c, &type)) return;
      useqEngine.setChord(c);
      useq_chord_name(c.root, type, s_chordName);
      useq_ui_message(s_chordName);
      if (useqStore.song().chordAutostart && !useqEngine.isRunning()) useq_start(useqSel.row);
    }
    else {
      for (uint8_t i = 0; i < s_chordCount; i++)
        if (s_chordHeld[i] == note) { s_chordHeld[i] = s_chordHeld[--s_chordCount]; break; }
    }                                                   // the chord stays after release
  }

  // Song Arranger: notes of the song zone request parts 1-10
  USEQ_FLASHMEM void songZoneNote(uint8_t part) {
    const UseqSong& sg = useqStore.song();
    if (part >= USEQ_SONG_PARTS || sg.parts[part].startRow == USEQ_NONE) return;
    if (useqEngine.isRunning()) {
      useqEngine.requestPart(part);
    }
    else {
      useqEngine.requestPart(part);
      useq_start(sg.parts[part].startRow);
    }
  }
}  // namespace

USEQ_FLASHMEM const char* useq_input_chord_name() { return useqEngine.chord().active ? s_chordName : ""; }

USEQ_FLASHMEM bool useq_input_key_down(uint8_t note) { return note < 128 && ((s_keyDown[note >> 5] >> (note & 31)) & 1); }
USEQ_FLASHMEM uint8_t useq_input_keys_version() { return s_keysVersion; }

USEQ_FLASHMEM void useq_input_set_active(bool active) {
  if (!active) useq_input_all_off();
  s_active = active;
}

USEQ_FLASHMEM bool useq_input_active() { return s_active; }

USEQ_FLASHMEM void useq_set_step_input(UseqStepInputFn fn) { s_stepFn = fn; }

USEQ_FLASHMEM void useq_input_all_off() {
  for (uint8_t n = 0; n < 128; n++) {
    Held& h = s_held[n];
    if (!h.used) continue;
    if (h.viaArp) useqEngine.inputNote(h.track, n, 0, false);
    else useq_firmware_output()->noteOff(h.dest, h.sent);
    h.used = false;
  }
}

USEQ_FLASHMEM void useq_input_note(uint8_t note, uint8_t vel, bool on) {
  if (note > 127) return;
  {                                                   // key display of the CHORD view
    const uint32_t bit = 1UL << (note & 31);
    const bool down = on && vel > 0;
    if (((s_keyDown[note >> 5] & bit) != 0) != down) {
      if (down) s_keyDown[note >> 5] |= bit; else s_keyDown[note >> 5] &= ~bit;
      s_keysVersion++;
    }
  }
  // keyboard zones of the arrangers (not played, not recorded)
  const UseqSong& sg = useqStore.song();
  if (sg.chordZoneHi > sg.chordZoneLo && note >= sg.chordZoneLo && note <= sg.chordZoneHi) {
    chordZoneNote(note, on && vel > 0);
    return;
  }
  if (sg.songZoneOn && note >= sg.songZoneLo && note < sg.songZoneLo + USEQ_SONG_PARTS) {
    if (on && vel > 0) songZoneNote((uint8_t)(note - sg.songZoneLo));
    return;
  }
  const Target tg = target();
  const uint8_t t = tg.track;
  const UseqTrack& trk = useqStore.track(t);
  Held& h = s_held[note];
  if (on && vel > 0) {
    if (h.used) useq_input_note(note, 0, false);             // retrigger
    const uint8_t dest = tg.dest;
    // kits: the note is the sound; a TAPE plays as recorded (no transpose)
    const int16_t tr = (useq_dest_is_kit(dest) || tg.tape >= 0) ? 0 : trk.transpose;
    int16_t sent = (int16_t)note + tr;
    if (sent < 0) sent = 0;
    if (sent > 127) sent = 127;
    h = { dest, (uint8_t)sent, t, false, true };
    // play: through the track's arp while running, else directly (thru);
    // a TAPE plays its notes as recorded, without the arp
    if (tg.tape < 0 && useqEngine.isRunning() && trk.arp.enabled && !useq_dest_is_kit(dest)) {   // kits: no arp, as in the engine
      h.viaArp = true;
      useqEngine.inputNote(t, note, vel, true);
    }
    else {
      useq_firmware_output()->noteOn(dest, (uint8_t)sent, vel);
    }
    // record or step-enter; the Synth Drums only take notes a key of the kit
    // plays (the note still goes out: the kit page lists missed notes)
    const bool recordable = tg.rec && (dest != USEQ_INS_SYNTHDRUMS || useq_sdrum_valid(note));
    if (tg.rec && !recordable && useqRecorder.armed()) useq_ui_message(useq_sdrum_name(note));
    if (useqRecorder.armed() && recordable) {
      recTarget(tg);
      if (useqRecorder.recording()) useqRecorder.noteOn(note, vel);
      else if (tg.tape < 0 && !useqEngine.isRunning() && s_stepFn) s_stepFn(note, vel, true);   // step entry: tracks
    }
  }
  else {
    if (h.used) {
      if (h.viaArp) useqEngine.inputNote(h.track, note, 0, false);
      else useq_firmware_output()->noteOff(h.dest, h.sent);
      h.used = false;
    }
    if (useqRecorder.armed()) {
      if (useqRecorder.recording()) useqRecorder.noteOff(note);
      else if (!useqEngine.isRunning() && s_stepFn) s_stepFn(note, 0, false);
    }
  }
}

// a note of the Chord Arranger's keyboard zones (taken on every page)
USEQ_FLASHMEM static bool inArrangerZone(uint8_t note) {
  const UseqSong& sg = useqStore.song();
  if (sg.chordZoneHi > sg.chordZoneLo && note >= sg.chordZoneLo && note <= sg.chordZoneHi) return true;
  return sg.songZoneOn && note >= sg.songZoneLo && note < sg.songZoneLo + USEQ_SONG_PARTS;
}

static bool s_kbOverride = false;
USEQ_FLASHMEM void useq_input_set_keyboard_override(bool on) { s_kbOverride = on; }
USEQ_FLASHMEM bool useq_input_keyboard_override() { return s_kbOverride; }

USEQ_FLASHMEM bool useq_input_arranger_note(uint8_t note, uint8_t vel, bool on) {
  if (!s_active || note > 127 || !inArrangerZone(note)) return false;
  useq_input_note(note, vel, on);           // the zones are handled first there
  return true;
}

USEQ_FLASHMEM bool useq_midi_input(uint8_t channel, uint8_t type, uint8_t d1, uint8_t d2) {
  (void)channel;
  if (!s_active) return false;
  // any channel -> the selected track only where that is wanted (LIVE TRK /
  // MTX / KEYS, REC armed, instrument page from LIVE); elsewhere the normal
  // firmware routing by channel, except for the arranger zones
  const bool omni = useq_ui_omni_input();
  const uint8_t kind = type & 0xF0;
  if (!omni && !((kind == 0x90 || kind == 0x80) && inArrangerZone(d1 & 0x7F))) return false;
  const Target tg = target();
  const uint8_t dest = tg.dest;
  UseqOutput* o = useq_firmware_output();
  const bool rec = tg.rec && useqRecorder.armed() && useqRecorder.recording();
  if (rec) recTarget(tg);
  switch (type & 0xF0) {
  case 0x90: useq_input_note(d1 & 0x7F, d2 & 0x7F, d2 > 0); return true;
  case 0x80: useq_input_note(d1 & 0x7F, 0, false); return true;
  case 0xB0:
    o->controlChange(dest, d1 & 0x7F, d2 & 0x7F);
    if (rec) useqRecorder.controlChange(d1 & 0x7F, d2 & 0x7F);
    return true;
  case 0xE0: {
    const int16_t bend = (int16_t)(((d2 & 0x7F) << 7) | (d1 & 0x7F)) - 8192;
    o->pitchBend(dest, bend);
    if (rec) useqRecorder.pitchBend(bend);
    return true;
  }
  case 0xD0:
    o->channelPressure(dest, d1 & 0x7F);
    if (rec) useqRecorder.channelPressure(d1 & 0x7F);
    return true;
  case 0xA0:
    o->polyPressure(dest, d1 & 0x7F, d2 & 0x7F);
    if (rec) useqRecorder.polyPressure(d1 & 0x7F, d2 & 0x7F);
    return true;
  default:
    return false;              // program change, sysex ...: normal routing
  }
}

// ============================================================================
//  TAPE1-4: state, input target, track
// ============================================================================
USEQ_FLASHMEM uint8_t useq_tape_state(uint8_t layer) {
  if (layer >= USEQ_NUM_LAYERS) return USEQ_TAPE_PLAY;
  const UseqSong& s = useqStore.song();
  if (s.tapeRec == layer) return USEQ_TAPE_REC;
  return ((s.tapeMute >> layer) & 1) ? USEQ_TAPE_MUTE : USEQ_TAPE_PLAY;
}

USEQ_FLASHMEM void useq_tape_set_state(uint8_t layer, uint8_t state) {
  if (layer >= USEQ_NUM_LAYERS || state >= USEQ_TAPE_STATES) return;
  UseqSong& s = useqStore.song();
  const bool wasRec = s.tapeRec == layer;
  if (wasRec != (state == USEQ_TAPE_REC)) {
    useq_input_all_off();                       // held notes end on the sound they started on
    useqRecorder.stop();                        // a take ends, the next one goes to the new target
  }
  if (state == USEQ_TAPE_REC) {                 // the recorder records into this TAPE from now on
    useq_recorder_set_tape((int8_t)layer);
    useqRecorder.setTrack(useq_tape_store(layer));
  }
  else if (wasRec) useq_recorder_set_tape(-1);
  const uint8_t bit = (uint8_t)(1 << layer);
  switch (state) {
  case USEQ_TAPE_REC:
    s.tapeRec = layer;                          // the TAPE in REC before plays again
    s.tapeMute &= (uint8_t)~bit;                // recording into a TAPE: hear it
    if (!useqRecorder.armed()) useqRecorder.setArmed(true);
    break;
  case USEQ_TAPE_MUTE:
    if (wasRec) { s.tapeRec = 0xFF; if (useqRecorder.armed()) useqRecorder.setArmed(false); }
    s.tapeMute |= bit;
    break;
  default:
    if (wasRec) { s.tapeRec = 0xFF; if (useqRecorder.armed()) useqRecorder.setArmed(false); }
    s.tapeMute &= (uint8_t)~bit;
    break;
  }
}

USEQ_FLASHMEM int8_t useq_tape_input_layer() {
  const UseqSong& s = useqStore.song();
  if (s.tapeRec >= USEQ_NUM_LAYERS || s.gridMode) return -1;
  if (!useq_is_live_track(useqSel.track)) return -1;     // a SONG track selected: that track
  return (int8_t)s.tapeRec;
}

USEQ_FLASHMEM void useq_tape_rec_sync() {
  UseqSong& s = useqStore.song();
  if (s.tapeRec < USEQ_NUM_LAYERS && !useqRecorder.armed()) {
    s.tapeRec = 0xFF;                         // the TAPE plays again
    useq_recorder_set_tape(-1);
  }
}
