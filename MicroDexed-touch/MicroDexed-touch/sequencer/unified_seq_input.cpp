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

namespace {
  bool s_active = false;
  UseqStepInputFn s_stepFn = nullptr;
  // what a sounding note was sent to (the selection may change while it is held)
  struct Held { uint8_t dest; uint8_t sent; uint8_t track; bool viaArp; bool used; };
  Held s_held[128];

  USEQ_FLASHMEM uint8_t selDest() { return useq_track_dest(useqStore.track(useqSel.track)); }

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
  const uint8_t t = useqSel.track;
  const UseqTrack& trk = useqStore.track(t);
  Held& h = s_held[note];
  if (on && vel > 0) {
    if (h.used) useq_input_note(note, 0, false);             // retrigger
    const uint8_t dest = selDest();
    const int16_t tr = useq_dest_is_kit(dest) ? 0 : trk.transpose;   // kits: the note is the sound
    int16_t sent = (int16_t)note + tr;
    if (sent < 0) sent = 0;
    if (sent > 127) sent = 127;
    h = { dest, (uint8_t)sent, t, false, true };
    // play: through the track's arp while running, else directly (thru)
    if (useqEngine.isRunning() && trk.arp.enabled && !useq_dest_is_kit(dest)) {   // kits: no arp, as in the engine
      h.viaArp = true;
      useqEngine.inputNote(t, note, vel, true);
    }
    else {
      useq_firmware_output()->noteOn(dest, (uint8_t)sent, vel);
    }
    // record or step-enter; the Synth Drums only take notes a key of the kit
    // plays (the note still goes out: the kit page lists missed notes)
    const bool recordable = dest != USEQ_INS_SYNTHDRUMS || useq_sdrum_valid(note);
    if (!recordable && useqRecorder.armed()) useq_ui_message(useq_sdrum_name(note));
    if (useqRecorder.armed() && recordable) {
      useqRecorder.setTrack(t);
      if (useqRecorder.recording()) useqRecorder.noteOn(note, vel);
      else if (!useqEngine.isRunning() && s_stepFn) s_stepFn(note, vel, true);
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
  const uint8_t dest = selDest();
  UseqOutput* o = useq_firmware_output();
  const bool rec = useqRecorder.armed() && useqRecorder.recording();
  if (rec) useqRecorder.setTrack(useqSel.track);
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
