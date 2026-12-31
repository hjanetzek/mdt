// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui_live.cpp : the LIVE tab
//
//  Header (22 px buttons): TRK  MTX  PART  KEYS  + three context buttons
//    TRK   16 track pads: tap = select (the track you play / record into),
//          M / S; bottom row: layer action (MUTE MERGE DEL -CC -PB) + layers 1-4
//    MTX   mute matrix of the 12 LIVE and the 12 SONG (chain) tracks:
//          mutes switch NOW, at the NEXT PATTERN or NEXT ROW;
//          UNMUT / MUTE: all 24 tracks (LIVE and SONG)
//    PART  Song Arranger: 10 parts, tap = select + request; arranger on/off,
//          switch mode, start / end = the row selected in SONG
//    KEYS  on-screen keyboard, 2 octaves, plays and records like MIDI input
//  Encoders: R = move, press = act (TRK: mute, MTX: request, PART: request;
//  MTX: L = a button row up / down),
//  L = solo (TRK); R up past the first item = header, again = tabs.
// ============================================================================
#include "engines.h"
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_tools.h"
#include "sequencer/unified_seq_input.h"
#include "sequencer/unified_seq_record.h"
#include "LCDMenuLib2.h"
#include <ctype.h>
#include "touch.h"
#include "virtualkeyboard.h"
#include "sequencer.h"

extern LCDMenuLib2 LCDML;
extern ts_t ts;
extern uint8_t selected_instance_id;
extern uint8_t microsynth_selected_instance;   // the MicroSynth page shows this one
extern sequencer_t seq;                        // active_multisample: the MultiSample page
// instrument pages of the firmware (UI.cpp)
void UI_func_voice_select(uint8_t param);
void UI_func_epiano(uint8_t param);
void UI_func_microsynth(uint8_t param);
void UI_func_braids(uint8_t param);
void UI_func_MultiSamplePlay(uint8_t param);
void UI_func_slice_editor(uint8_t param);
void UI_func_granular(uint8_t param);
void UI_func_analog_synths(uint8_t param);
void UI_func_drums(uint8_t param);
void UI_func_cv_page(uint8_t param);
void UI_func_midi_channels(uint8_t param);
void UI_func_synth_drums(uint8_t param);
void UI_func_lxr_drums(uint8_t param);
void UI_func_plugins(uint8_t param);
extern uint8_t plugin_page_slot;
extern uint8_t as_inst;   // UI.cpp: the instance the Analog Synths page shows (0, 1)
// TRACK tab with TAPE1-4 selected (unified_seq_ui_views.cpp)
void useq_track_view_select_tape(uint8_t layer);
void useq_track_view_select_track();
// TAPE1-4: the editor on the TAPE's own notes (unified_seq_ui.cpp)
void useq_open_tape_track(uint8_t tape);
#include <stdio.h>

using namespace UseqLayout;

namespace {   // local: all methods are plain functions in flash

  constexpr int16_t HDR_Y = CONTENT_Y, BODY_Y = CONTENT_Y + 24;
  constexpr uint16_t C_CURSOR = DX_DARKCYAN, C_PLAY = MIDDLEGREEN, C_BTN = GREY3, C_BTNTXT = GREY1;
  constexpr uint16_t C_EDIT = RED;                    // a value being edited (as SONG / CHAIN / PATT)

  enum Sub : uint8_t { SUB_TRK = 0, SUB_MTX, SUB_PART, SUB_KEYS, SUB_CHORD, SUB_TAPE, SUB_COUNT };
  enum LayerAct : uint8_t { LA_MUTE = 0, LA_MERGE, LA_DEL, LA_CLRCC, LA_CLRPB, LA_COUNT };
  const char* const kSubNames[SUB_COUNT] = { "TRK", "MTX", "PART", "KEYS", "CHORD", "SONG" };
  const char* const kActNames[LA_COUNT] = { "MUTE", "MERGE", "DEL", "-CC", "-PB" };

  USEQ_FLASHMEM inline int16_t clampi(int32_t v, int32_t lo, int32_t hi) { return (int16_t)(v < lo ? lo : (v > hi ? hi : v)); }


  USEQ_FLASHMEM void destShort(uint8_t dest, char* out) {
    const int8_t e = engine_by_useq_any(dest);   // an internal instrument: the engine table (engines.h)
    if (useq_ins_is_vsc(dest)) strcpy(out, engine_vsc_name((uint8_t)useq_ins_vsc(dest), true));   // upstream's
    else if (e >= 0) strcpy(out, engine_get(e)->short_name);
    else if (dest == USEQ_DEST_CV) strcpy(out, PSTR("CV"));
    else sprintf(out, PSTR("%c%u"), dest >= USEQ_DEST_INT_BASE ? 'I' : (dest >= USEQ_DEST_DIN_BASE ? 'D' : 'U'),
      (dest - USEQ_DEST_USB_BASE) % 16 + 1);
  }

  class UseqLiveView : public UseqView {
  public:

    USEQ_FLASHMEM const char* label() const override { return PSTR("LIVE"); }
    // MIDI of any channel to the selected track: TRK, MTX and KEYS (its keyboard)
    USEQ_FLASHMEM bool routesInput() const { return sub_ == SUB_TRK || sub_ == SUB_MTX || sub_ == SUB_KEYS; }
    USEQ_FLASHMEM uint8_t sub() const { return sub_; }
    // a view chosen from outside the page (useq_open_live()); shown: the
    // LIVE tab is on the screen now (else enter() and draw(true) follow)
    USEQ_FLASHMEM void selectSub(uint8_t i, bool shown) {
      if (i >= SUB_COUNT || i == sub_) return;
      keyOff();
      if (sub_ == SUB_PART) global_edit_state = false;
      sub_ = i;
      if (!shown) return;
      ug_fill(0, BODY_Y, W, H - BODY_Y, COLOR_BACKGROUND);
      cache_.clear();
      gDirty_ = true;
      gBgValid_ = false;
      dirty = true;
    }

    USEQ_FLASHMEM void enter() override {
      useq_ui_enter_part(true);                         // a track of the LIVE part
      if (!all16_) page_ = (uint8_t)((useqSel.track - USEQ_LIVE_FIRST) / PAGE_TRACKS);
      global_edit_state = false;                        // an edit on the tab before ends (as on the other tabs)
      hdrFocus_ = false;
      gDirty_ = true;                                   // the song grid is drawn again
      gBgValid_ = false;
    }
    USEQ_FLASHMEM void leave() override {
      // TRACK shows what was selected here: the TAPE on SONG, else the track
      if (sub_ == SUB_TAPE && !useqStore.song().gridMode) useq_track_view_select_tape(tapeSel_);
      else useq_track_view_select_track();
      keyOff();
      if (chEdit_) { chEdit_ = false; global_edit_state = false; }
      if (sub_ == SUB_PART) global_edit_state = false;   // a PART field being edited
    }

    USEQ_FLASHMEM bool backToMenu() override {
      keyOff();
      if (chEdit_) { chEdit_ = false; global_edit_state = false; dirty = true; return true; }
      if (adOpen_) { adOpen_ = false; clearBody();   return true; }
      if (global_edit_state) { global_edit_state = false; dirty = true; return true; }
      if (!hdrFocus_) {
        hdrFocus_ = true;
        act_ = LA_MUTE;
        clearBody();
        dirty = true;
        return true;
      }
      return false;
    }

    USEQ_FLASHMEM void draw(bool full) override {
      if (full) {
        ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
        cache_.clear();
      }
      drawHeader();
      switch (sub_) {
      case SUB_TRK:  if (adOpen_) drawAutoDlg(); else drawTracks(); break;
      case SUB_MTX:  drawMatrix(); break;
      case SUB_PART: drawParts(); break;
      case SUB_KEYS: drawKeys(full); break;
      case SUB_TAPE: if (useqStore.song().gridMode) drawGrid(full); else drawTape(); break;
      default:       drawChord(); break;
      }
    }

    // global_edit_state is the one edit flag the gamepad / Anbernic input
    // looks at: the CHORD view's zone edit sets it too
    USEQ_FLASHMEM void syncEditState() {
      if (sub_ != SUB_CHORD) { chEdit_ = false; return; }
      if (hdrFocus_) return;
      if (global_edit_state != chEdit_) global_edit_state = chEdit_;
    }

    USEQ_FLASHMEM void periodic() override {
      syncEditState();
      if (useq_ui_active_mask() != lastAct_) { lastAct_ = useq_ui_active_mask(); if (sub_ <= SUB_MTX) dirty = true; }
      if (sub_ == SUB_CHORD && (useq_input_keys_version() != keysSeen_ || strcmp(chordShown_, useq_input_chord_name()) != 0)) dirty = true;
      if (sub_ == SUB_KEYS && savedVkIns_ >= 0 && useqSel.track != keysTrack_) dirty = true;   // track changed: follow it
      if (sub_ == SUB_TAPE && useqStore.song().gridMode && useqEngine.gridRowNow() != gShownRow_) { gDirty_ = true; dirty = true; }
      if (act_ != LA_MUTE && !useqRecorder.armed()) { act_ = LA_MUTE; dirty = true; }   // REC off ends the layer mode
      tapeRecFollow();                                 // REC armed: the selected TAPE records
      if (millis() - lastMs_ < 60) return;
      lastMs_ = millis();
      blink_ = (millis() / 300) & 1;
      if (sub_ != SUB_KEYS) dirty = true;             // states change while playing; the cache keeps it cheap
    }

    // MAM OLEDs / LED ring: PART rows (START / END / CONT), the zones (CHORD, SONG KEYS)
    USEQ_FLASHMEM bool hwInfo(UseqHwInfo& h) override {
      h.ring = false;
      const UseqSong& s = useqStore.song();
      char nb[6];
      snprintf(h.l1, sizeof h.l1, PSTR("TRACK L%u"), (unsigned)(useqSel.track - USEQ_LIVE_FIRST + 1));
      if (hdrFocus_) { strcpy(h.l2, PSTR("HEADER")); return true; }
      switch (sub_) {
      case SUB_TRK:
        if (curRow_ == 0) strcpy(h.l2, PSTR("INSTRUMENT"));
        else snprintf(h.l2, sizeof h.l2, PSTR("LAYER %u"), (unsigned)curRow_);
        return true;
      case SUB_MTX: {
        const uint8_t t = mtxTrack(mtx_);
        if (useq_is_live_track(t)) snprintf(h.l1, sizeof h.l1, PSTR("TRACK L%u"), (unsigned)(t - USEQ_LIVE_FIRST + 1));
        else snprintf(h.l1, sizeof h.l1, PSTR("TRACK %u"), (unsigned)(t + 1));
        strcpy(h.l2, PSTR("PUSH:MUTE"));
        return true;
      }
      case SUB_PART: {
        if (partField_ == PF_KEYS) { strcpy(h.l1, PSTR("SONG KEYS")); strcpy(h.l2, s.songZoneOn ? PSTR("ON") : PSTR("OFF")); return true; }
        if (partField_ == PF_ZONE) {
          strcpy(h.l1, PSTR("SONG ZONE"));
          ug_note_name(s.songZoneLo, nb);
          strlcpy(h.l2, nb, sizeof h.l2);
          h.ring = true; h.v = s.songZoneLo; h.lo = 0; h.hi = 127 - USEQ_SONG_PARTS;
          return true;
        }
        const uint8_t i = partField_ / PF_PER_ROW, k = partField_ % PF_PER_ROW;
        static const char kF[3][6] PROGMEM = { "START", "END", "CONT" };
        snprintf(h.l1, sizeof h.l1, PSTR("%.4s %s"), partName(i), kF[k]);
        const UseqSongPart& p = s.parts[i];
        const uint8_t v = k == PF_START ? p.startRow : (k == PF_END ? p.endRow : p.contRow);
        if (v == USEQ_NONE) strcpy(h.l2, PSTR("---"));
        else snprintf(h.l2, sizeof h.l2, PSTR("ROW %u"), (unsigned)(v + 1));
        const int16_t last = (int16_t)(useqStore.songLength() > 0 ? useqStore.songLength() - 1 : USEQ_SONG_ROWS - 1);
        h.ring = true;
        h.v = v == USEQ_NONE ? -1 : v;
        h.lo = k == PF_CONT ? -1 : 0;
        h.hi = k == PF_CONT ? USEQ_SONG_ROWS - 1 : last;
        return true;
      }
      case SUB_CHORD:
        if (chSel_ < 3) {
          static const char kZ[3][11] PROGMEM = { "CHORD LOW", "CHORD HIGH", "SONG ZONE" };
          strcpy(h.l1, kZ[chSel_]);
          const bool chordOff = s.chordZoneHi <= s.chordZoneLo;
          if (chSel_ < 2 && chordOff) { strcpy(h.l2, PSTR("OFF")); return true; }
          if (chSel_ == 2 && !s.songZoneOn) { strcpy(h.l2, PSTR("OFF")); return true; }
          const uint8_t n = chSel_ == 0 ? s.chordZoneLo : (chSel_ == 1 ? s.chordZoneHi : s.songZoneLo);
          ug_note_name(n, nb);
          strlcpy(h.l2, nb, sizeof h.l2);
          h.ring = true; h.v = n; h.lo = 0; h.hi = chSel_ == 2 ? 127 - USEQ_SONG_PARTS : 127;
        }
        else {
          snprintf(h.l1, sizeof h.l1, PSTR("HARM L%u"), (unsigned)(chSel_ - 2));
          strcpy(h.l2, PSTR("PUSH:NEXT"));
        }
        return true;
      case SUB_TAPE:
        snprintf(h.l2, sizeof h.l2, PSTR("TAPE %u"), (unsigned)(tapeSel_ + 1));
        return true;
      default:
        strcpy(h.l2, PSTR("KEYS"));
        return true;
      }
    }

    USEQ_FLASHMEM UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) override {
      if (hdrFocus_) {
        if (l.turned) { hbtn_ = (uint8_t)clampi((int32_t)hbtn_ + (int8_t)l.dir, 0, HDR_N - 1); dirty = true; }
        if (r.pressed) headerPress(hbtn_);
        if (r.turned && (int8_t)r.dir > 0) { hdrFocus_ = false; dirty = true; }
        return USEQ_ENC_DONE;
      }
      const int8_t d = r.turned ? (int8_t)r.dir : 0;
      switch (sub_) {
      case SUB_TRK:
        if (adOpen_) {
          if (d) { adPass_ = (uint16_t)clampi((int32_t)adPass_ + d, 0, (int32_t)adPasses() - 1); adArmed_ = -1; }
          if (r.pressed) { adOpen_ = false; clearBody(); }
          break;
        }
        if (d) {
          curRow_ = (uint8_t)clampi((int32_t)curRow_ + d, 0, USEQ_NUM_LAYERS);
        }
        if (l.turned) {
          const uint8_t oldPage = page_;
          selectTrack((uint8_t)(USEQ_LIVE_FIRST + (useqSel.track - USEQ_LIVE_FIRST + (int8_t)l.dir + USEQ_LIVE_TRACKS) % USEQ_LIVE_TRACKS));
          if (page_ != oldPage) clearBody();
        }
        if (r.pressed) {
          if (curRow_ == 0) openInstrumentPage(useqSel.track);
          else layerAction(useqSel.track, (uint8_t)(curRow_ - 1));
        }
        break;
      case SUB_MTX:
        if (d) mtx_ = (uint8_t)clampi((int32_t)mtx_ + d, 0, MTX_N - 1);
        if (l.turned) mtx_ = (uint8_t)clampi((int32_t)mtx_ + (int8_t)l.dir * MTX_COLS, 0, MTX_N - 1);
        if (d || l.turned) { mtxFrame_ = true; mtxActing_ = false; }   // moving: the cursor shows
        if (r.pressed) { toggleMute(mtxTrack(mtx_), muteWhen_); mtxFrame_ = mtxActing_ = true; }
        break;
      case SUB_PART:
        partEncoder(r, l);
        break;
      case SUB_CHORD:
        chordEncoder(r, l);
        break;
      case SUB_TAPE:
        if (useqStore.song().gridMode) { gridEncoder(r, l); break; }
        // R = TAPE (REC armed: the REC moves with it), press = PLAY <-> MUTE
        if (d) { tapeSel_ = (uint8_t)clampi((int32_t)tapeSel_ + d, 0, USEQ_NUM_LAYERS - 1); tapeRecFollow(); }
        if (r.pressed) toggleTapeMute(tapeSel_);
        break;
      default:
        break;
      }
      syncEditState();
      dirty = true;
      return USEQ_ENC_DONE;
    }

    USEQ_FLASHMEM void touch(const UseqTouch& t) override {
      if (sub_ == SUB_KEYS && (t.y >= BODY_Y || !t.pressed)) { keysTouch(); return; }
      if (sub_ == SUB_TRK && adOpen_ && t.y >= BODY_Y) { if (t.pressed || t.repeat) autoDlgTouch(t); return; }
      if (sub_ == SUB_TRK && !t.pressed) { tracksTouch(t); return; }
      if (!t.pressed) return;
      if (t.y < BODY_Y) {
        const uint8_t b = headerHit(t.x);
        if (b != 0xFF) { hdrFocus_ = false; headerPress(b); }
        dirty = true;
        return;
      }
      hdrFocus_ = false;
      switch (sub_) {
      case SUB_TRK:  tracksTouch(t); break;
      case SUB_MTX:  matrixTouch(t); break;
      case SUB_PART: partsTouch(t); break;
      case SUB_CHORD: chordTouch(t); break;
      case SUB_TAPE:  if (useqStore.song().gridMode) gridTouch(t); else tapeTouch(t); break;
      default: break;
      }
      syncEditState();
      dirty = true;
    }

  private:
    static constexpr uint16_t CI_N = 300;
    // MTX: 6 x 4 buttons, the 12 LIVE tracks (rows 1-2) above the 12 SONG
    // tracks (rows 3-4), each block under a caption line.
    // CHORD HARMONIZE: 2 x 6 buttons
    static constexpr uint8_t MTX_COLS = 6, MTX_N = USEQ_LIVE_TRACKS + USEQ_SONG_TRACKS;
    static constexpr int16_t MTX_CAP_H = 9;                                  // caption line
    static constexpr int16_t MTX_H = (H - BODY_Y - 2 * MTX_CAP_H) / 4;       // 37 px per button row
    static constexpr int16_t MTX_LIVE_Y = BODY_Y + MTX_CAP_H;
    static constexpr int16_t MTX_SONG_CAP_Y = MTX_LIVE_Y + 2 * MTX_H;
    static constexpr int16_t MTX_SONG_Y = MTX_SONG_CAP_Y + MTX_CAP_H;
    // matrix index: 0-11 LIVE tracks, 12-23 SONG tracks
    USEQ_FLASHMEM static uint8_t mtxTrack(uint8_t i) {
      return i < USEQ_LIVE_TRACKS ? (uint8_t)(USEQ_LIVE_FIRST + i) : (uint8_t)(i - USEQ_LIVE_TRACKS);
    }
    // 6 columns as LIVE TRK with 6 tracks: even 2 px gaps, ending at the right border
    USEQ_FLASHMEM static int16_t mtxX(uint8_t col) { return COLS6.x(col); }
    USEQ_FLASHMEM static int16_t mtxW(uint8_t col) { return COLS6.w(col); }
    static_assert(COLS6.n == MTX_COLS, "MTX columns");
    USEQ_FLASHMEM static int16_t mtxY(uint8_t i) {
      const uint8_t r = (uint8_t)((i % USEQ_LIVE_TRACKS) / MTX_COLS);
      return (int16_t)((i < USEQ_LIVE_TRACKS ? MTX_LIVE_Y : MTX_SONG_Y) + r * MTX_H);
    }
    static constexpr uint16_t TAPE_LAYER_COLOR = DARKGREEN;   // TAPE1-4 playing (content, not muted): dark green
    static constexpr uint8_t HARM_COLS = USEQ_LIVE_TRACKS / 2;
    static constexpr int16_t CH_ZONE_STEP = 108;              // CHORD: zone width 104 + 4 px gap
    static_assert(2 * CH_ZONE_STEP + 104 == W, "CHORD zones end at the right border");
    static_assert(COLS6.n == HARM_COLS, "CHORD harmonize columns (as MTX)");
    UseqDrawCache cache_{ CI_N };              // keys in PSRAM
    uint8_t sub_ = SUB_TRK, hbtn_ = 0, mtx_ = 0, part_ = 0;
    // MTX cursor frame: shown while moving with the encoder and while the
    // requested mute / unmute waits; cleared when the switch is done
    bool mtxFrame_ = false, mtxActing_ = false;
    bool hdrFocus_ = false, blink_ = false;
    uint8_t act_ = LA_MUTE, muteWhen_ = USEQ_MUTE_NEXT_PATTERN;
    uint32_t lastMs_ = 0;
    uint32_t lastAct_ = 0;

    // ---- header: 6 view buttons + 3 context buttons over the full width ----
    // (35 px each: labels of at most 5 characters)
    static constexpr uint8_t HDR_N = SUB_COUNT + 3;
    // what each header position shows (left to right): the views closest to
    // the Live Sequencer first, the 3 context buttons, then PART and CHORD
    // (song arranger and chord arranger) at the far right. Items: a view
    // (SUB_*), or SUB_COUNT + context button 0..2.
    static constexpr uint8_t kHdrItem[HDR_N] = { SUB_TRK, SUB_MTX, SUB_KEYS, SUB_TAPE,
      SUB_COUNT + 0, SUB_COUNT + 1, SUB_COUNT + 2, SUB_PART, SUB_CHORD };
    // spread over W + 2 (one gap more): equal widths +-1 px, the last ends at 319
    USEQ_FLASHMEM int16_t hx(uint8_t i) const { return (int16_t)((int32_t)i * (W + 2) / HDR_N); }
    USEQ_FLASHMEM int16_t hw(uint8_t i) const { return (int16_t)(hx(i + 1) - hx(i) - 2); }
    USEQ_FLASHMEM uint8_t headerHit(int16_t x) const {
      for (uint8_t i = 0; i < HDR_N; i++) if (x >= hx(i) && x < hx(i) + hw(i)) return i;
      return 0xFF;
    }
    USEQ_FLASHMEM void contextLabel(uint8_t i, char* b, bool& active) const {
      active = false;
      const UseqSong& s = useqStore.song();
      b[0] = 0;
      switch (sub_) {
      case SUB_TRK:
        if (i == 0) strcpy(b, all16_ ? "" : (page_ ? PSTR("7-12") : PSTR("1-6")));
        else if (i == 1) strcpy(b, all16_ ? PSTR("x6") : PSTR("x12"));
        else { strcpy(b, PSTR("-AUTO")); active = adOpen_; }
        break;
      case SUB_MTX:
        if (i == 0) { static const char* const w[3] = { "NOW", "PATT", "ROW" }; strcpy(b, w[muteWhen_ % 3]); active = true; }
        else if (i == 1) strcpy(b, PSTR("UNMUT"));
        else strcpy(b, PSTR("MUTE"));
        break;
      case SUB_PART:
        if (i == 0) { strcpy(b, PSTR("ARR")); active = s.arranger; }
        else if (i == 1) strcpy(b, s.partSwitch == USEQ_PARTSW_NEXT_ROW ? PSTR("@ROW") : PSTR("@END"));
        else strcpy(b, PSTR("CLEAR"));
        break;
      case SUB_CHORD:
        if (i == 0) { strcpy(b, PSTR("AUTO")); active = s.chordAutostart; }
        else if (i == 1) { strcpy(b, PSTR("SONG")); active = s.songZoneOn; }
        else strcpy(b, PSTR("CLEAR"));
        break;
      case SUB_TAPE:                               // SONG: song track (TAPE1-4) or song grid
        if (i == 0) { strcpy(b, s.gridMode ? PSTR("GRID") : PSTR("TAPE")); active = true; }
        else if (s.gridMode) b[0] = 0;
        else if (i == 1) b[0] = 0;                // REC / PLAY / MUTE: on the TAPE buttons
        else { strcpy(b, PSTR("CLEAR")); active = tapeConfirm_ >= 0; }
        break;
      default:
        break;                                    // the keyboard has its own buttons
      }
    }
    USEQ_FLASHMEM void drawHeader() {
      for (uint8_t i = 0; i < HDR_N; i++) {
        char b[10];
        bool active = false;
        const uint8_t it = kHdrItem[i];
        if (it < SUB_COUNT) { strcpy(b, kSubNames[it]); active = it == sub_; }
        else contextLabel(it - SUB_COUNT, b, active);
        const bool sel = hdrFocus_ && hbtn_ == i;
        uint16_t bg = sel ? C_CURSOR : (active ? C_PLAY : C_BTN);
        ug_field_c(cache_, i, hx(i), HDR_Y, hw(i), BUTTON_H, b, sel || active ? COLOR_SYSTEXT : C_BTNTXT, bg);
      }
    }
    USEQ_FLASHMEM void headerPress(uint8_t pos) {        // pos: header position (touch, encoder)
      const uint8_t i = kHdrItem[pos < HDR_N ? pos : 0];
      if (i < SUB_COUNT) {
        if (i != sub_) { keyOff(); if (sub_ == SUB_PART) global_edit_state = false; sub_ = i; ug_fill(0, BODY_Y, W, H - BODY_Y, COLOR_BACKGROUND); cache_.clear(); gDirty_ = true; gBgValid_ = false; }
        dirty = true;
        return;
      }
      const uint8_t c = i - SUB_COUNT;
      UseqSong& s = useqStore.song();
      switch (sub_) {
      case SUB_TRK:
        if (c == 0) { if (!all16_ && !adOpen_) { page_ ^= 1; clearBody(); } }
        else if (c == 1) { if (!adOpen_) { all16_ = !all16_; clearBody(); } }
        else { adOpen_ = !adOpen_; adArmed_ = -1; clearBody(); }      // clear mute automation
        break;
      case SUB_MTX:
        if (c == 0) muteWhen_ = (uint8_t)((muteWhen_ + 1) % 3);
        else {                                     // all 24 tracks: LIVE and SONG
          for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) useqEngine.requestMute(t, c == 2, muteWhen_);
          useq_ui_message(c == 2 ? PSTR("ALL TRACKS: MUTE") : PSTR("ALL TRACKS: UNMUTE"));
        }
        break;
      case SUB_PART:
        if (c == 0) s.arranger = !s.arranger;
        else if (c == 1) s.partSwitch = s.partSwitch == USEQ_PARTSW_NEXT_ROW ? USEQ_PARTSW_PART_END : USEQ_PARTSW_NEXT_ROW;
        else { s.parts[part_] = UseqSongPart(); useq_ui_message(PSTR("PART CLEARED")); }
        break;
      case SUB_CHORD:
        if (c == 0) s.chordAutostart = !s.chordAutostart;
        else if (c == 1) { s.songZoneOn = !s.songZoneOn; zonesChanged(); }
        else { useqEngine.clearChord(); useq_ui_message(PSTR("CHORD CLEARED")); }
        break;
      case SUB_TAPE:
        if (c == 0) {                              // the song: song track (TAPE1-4) or song grid
          s.gridMode = !s.gridMode;
          useqEngine.gridChanged();
          useqStore.songAutoChanged();             // the layers follow the other mode at once
          useq_ui_message(s.gridMode ? PSTR("SONG GRID") : PSTR("SONG TRACK (TAPE1-4)"));
          gDirty_ = true;
          clearBody();
          break;
        }
        if (s.gridMode || c == 1) break;           // (the TAPE buttons set REC / PLAY / MUTE)
        else {                                     // a second press within 3 s clears
          if (tapeConfirm_ == tapeSel_ && millis() - tapeConfirmMs_ < 3000) { tapeClear(tapeSel_, true); tapeConfirm_ = -1; }
          else { tapeConfirm_ = tapeSel_; tapeConfirmMs_ = millis(); useq_ui_message(PSTR("PRESS AGAIN")); }
        }
        tapeStatsMs_ = 0;
        break;
      default:
        break;
      }
      dirty = true;
    }

    // ---- CHORD: Chord Arranger (graphical, after the original page) ----
    //  current chord | zone values | zone labels + bars | keyboard 0-95 | HARMONIZE per track
    static constexpr int16_t CH_NAME_Y = BODY_Y + 2, CH_VAL_Y = BODY_Y + 22, CH_LBL_Y = BODY_Y + 47;
    static constexpr int16_t CH_BAR_Y = BODY_Y + 56, CH_KB_Y = BODY_Y + 62, CH_KB_H = 24, CH_BK_H = 14;
    static constexpr int16_t CH_KB_X = 20, CH_HARM_Y = BODY_Y + 92, CH_INFO_Y = CH_HARM_Y + 48;
    static constexpr uint16_t CI_CH_NAME = 10, CI_CH_VAL = 11, CI_CH_ZONE = 20, CI_CH_KEY = 22, CI_CH_HARM = 118, CI_CH_INFO = 134;
    uint8_t chSel_ = 0;                      // 0 chord low, 1 chord high, 2 song start, 3-18 tracks
    bool    chEdit_ = false;
    uint8_t keysSeen_ = 0;
    char    chordShown_[16] = "?";

    USEQ_FLASHMEM static bool isBlack(uint8_t n) { static const bool b[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 }; return b[n % 12]; }
    // white keys 4 px with 1 px gap; black keys 3 px over the gap
    USEQ_FLASHMEM static int16_t keyX(uint8_t n) {
      static const uint8_t wi[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
      const int16_t x = CH_KB_X + ((n / 12) * 7 + wi[n % 12]) * 5;
      return isBlack(n) ? (int16_t)(x + 3) : x;
    }
    USEQ_FLASHMEM void zonesChanged() { cache_.forget(CI_CH_ZONE); cache_.forget(CI_CH_ZONE + 1); dirty = true; }
    USEQ_FLASHMEM uint8_t zoneOf(uint8_t n) const {      // 1 chord, 2 song, 0 live
      const UseqSong& s = useqStore.song();
      if (s.chordZoneHi > s.chordZoneLo && n >= s.chordZoneLo && n <= s.chordZoneHi) return 1;
      if (s.songZoneOn && n >= s.songZoneLo && n < s.songZoneLo + USEQ_SONG_PARTS) return 2;
      return 0;
    }

    USEQ_FLASHMEM void drawChord() {
      const UseqSong& s = useqStore.song();
      refreshHasData();
      // current chord, large
      const char* name = useq_input_chord_name();
      if (strcmp(chordShown_, name) != 0) {
        strncpy(chordShown_, name, sizeof(chordShown_) - 1);
        chordShown_[sizeof(chordShown_) - 1] = 0;
        ug_fill(0, CH_NAME_Y, W, 18, COLOR_BACKGROUND);
        char up[20];
        uint8_t k = 0;
        for (; name[k] && k < 19; k++) up[k] = (char)toupper(name[k]);
        up[k] = 0;
        ug_text2(4, CH_NAME_Y + 1, k ? up : PSTR("NO CHORD"), k ? COLOR_SYSTEXT : GREY2, COLOR_BACKGROUND);
      }
      // zone values: - LO + - HI + - SG +
      char v[3][8];
      char n1[5];
      if (s.chordZoneHi > s.chordZoneLo) { ug_note_name(s.chordZoneLo, n1); snprintf(v[0], 8, PSTR("LO %s"), n1); ug_note_name(s.chordZoneHi, n1); snprintf(v[1], 8, PSTR("HI %s"), n1); }
      else { strcpy(v[0], PSTR("LO --")); strcpy(v[1], PSTR("HI --")); }
      if (s.songZoneOn) { ug_note_name(s.songZoneLo, n1); snprintf(v[2], 8, PSTR("SG %s"), n1); }
      else strcpy(v[2], PSTR("SG --"));
      // 3 zones of 104 px (- 32, value 36, + 32, 2 px gaps), 4 px between the
      // zones: the last + ends at the right border (3 x 104 + 2 x 4 = 320)
      for (uint8_t z = 0; z < 3; z++) {
        const bool sel = !hdrFocus_ && chSel_ == z;
        const uint16_t zc = z < 2 ? DARKGREEN : COLOR_ARP;
        const int16_t zx = (int16_t)(z * CH_ZONE_STEP);
        ug_field_c(cache_, CI_CH_VAL + z * 3, zx, CH_VAL_Y, 32, BUTTON_H, "-", C_BTNTXT, C_BTN);
        ug_field_c(cache_, CI_CH_VAL + z * 3 + 1, zx + 34, CH_VAL_Y, 36, BUTTON_H, v[z], COLOR_SYSTEXT,
          sel ? (chEdit_ ? RED : C_CURSOR) : zc);
        ug_field_c(cache_, CI_CH_VAL + z * 3 + 2, zx + 72, CH_VAL_Y, 32, BUTTON_H, "+", C_BTNTXT, C_BTN);
      }
      // zone labels and bars (only when the zones change)
      const uint32_t zk = ((uint32_t)s.chordZoneLo << 24) | ((uint32_t)s.chordZoneHi << 16) | ((uint32_t)s.songZoneLo << 8) | s.songZoneOn;
      if (cache_.changed(CI_CH_ZONE, zk)) {
        ug_fill(0, CH_LBL_Y, W, CH_KB_Y - CH_LBL_Y, COLOR_BACKGROUND);
        if (s.chordZoneHi > s.chordZoneLo) {
          const int16_t x0 = keyX(s.chordZoneLo), x1 = keyX(s.chordZoneHi > 95 ? 95 : s.chordZoneHi) + 4;
          ug_fill(x0, CH_BAR_Y, x1 - x0, 4, DARKGREEN);
          ug_text(x0, CH_LBL_Y, PSTR("CHORD"), DARKGREEN, COLOR_BACKGROUND);
        }
        if (s.songZoneOn && s.songZoneLo <= 95) {
          const uint8_t hi = s.songZoneLo + USEQ_SONG_PARTS - 1 > 95 ? 95 : s.songZoneLo + USEQ_SONG_PARTS - 1;
          const int16_t x0 = keyX(s.songZoneLo), x1 = keyX(hi) + 4;
          ug_fill(x0, CH_BAR_Y, x1 - x0, 4, COLOR_ARP);
          ug_text(x0, CH_LBL_Y, PSTR("SONG"), COLOR_ARP, COLOR_BACKGROUND);
        }
        for (uint8_t n = 0; n < 96; n++) cache_.forget(CI_CH_KEY + n);   // key colors follow the zones
      }
      // keyboard: only keys whose look changed; held keys red
      keysSeen_ = useq_input_keys_version();
      for (uint8_t pass = 0; pass < 2; pass++) {                // white keys first, black keys over them
        for (uint8_t n = 0; n < 96; n++) {
          const bool blk = isBlack(n);
          if ((pass == 0) == blk) continue;
          const bool down = useq_input_key_down(n);
          const uint8_t z = zoneOf(n);
          uint16_t c = blk ? (z == 1 ? DARKGREEN : (z == 2 ? 0x8200 : GREY3)) : (z == 1 ? 0x07E0 : (z == 2 ? COLOR_ARP : GREY1));
          if (down) c = RED;
          if (!cache_.changed(CI_CH_KEY + n, c)) continue;
          if (blk) ug_fill(keyX(n), CH_KB_Y, 3, CH_BK_H, c);
          else {
            ug_fill(keyX(n), CH_KB_Y, 4, CH_KB_H, c);
            if (n % 12 != 4 && n % 12 != 11 && n + 1 < 96) cache_.forget(CI_CH_KEY + n + 1);   // the black key over it
            if (n % 12 != 0 && n % 12 != 5 && n > 0) cache_.forget(CI_CH_KEY + n - 1);
          }
        }
      }
      // HARMONIZE per track
      static const char* const hn[USEQ_HARM_COUNT] = { "OFF", "TRN", "MEL", "BAS", "RT" };
      for (uint8_t i = 0; i < USEQ_LIVE_TRACKS; i++) {           // the LIVE part, numbered 1-12
        const uint8_t t = (uint8_t)(USEQ_LIVE_FIRST + i);
        const uint8_t m = useqStore.track(t).harmonize % USEQ_HARM_COUNT;
        const bool sel = !hdrFocus_ && chSel_ == i + 3;
        char b[10];
        snprintf(b, sizeof(b), PSTR("%u %s"), i + 1, hn[m]);
        uint16_t bg = m ? C_PLAY : (hasData_[t] ? C_BTN : GREY4);
        if (sel) bg = chEdit_ ? RED : C_CURSOR;
        ug_field_c(cache_, CI_CH_HARM + i, COLS6.x(i % HARM_COLS), CH_HARM_Y + (i / HARM_COLS) * 24, COLS6.w(i % HARM_COLS), BUTTON_H, b,
          m || sel ? COLOR_SYSTEXT : (hasData_[t] ? C_BTNTXT : GREY2), bg);
      }
      const char* info = chSel_ < 2 ? PSTR("CHORD ZONE: KEYS HERE SET THE CHORD") : (chSel_ == 2 ? PSTR("SONG ZONE: 10 KEYS = SONG PARTS 1-10")
        : PSTR("TAP: OFF TRANSFORM MELODY BASS ROOT"));
      ug_field(cache_, CI_CH_INFO, 0, CH_INFO_Y, W, H - CH_INFO_Y, info, 2, 3, GREY2, COLOR_BACKGROUND);
    }

    USEQ_FLASHMEM void changeZone(uint8_t z, int16_t d) {
      UseqSong& s = useqStore.song();
      if (z == 0) {
        if (s.chordZoneHi <= s.chordZoneLo) { s.chordZoneLo = 24; s.chordZoneHi = 47; }   // switch on: C1-B2
        else s.chordZoneLo = (uint8_t)clampi((int32_t)s.chordZoneLo + d, 0, s.chordZoneHi - 1);
      }
      else if (z == 1) {
        if (s.chordZoneHi <= s.chordZoneLo) { s.chordZoneLo = 24; s.chordZoneHi = 47; }
        else {
          const int32_t hi = (int32_t)s.chordZoneHi + d;
          if (hi <= s.chordZoneLo) { s.chordZoneHi = 0; s.chordZoneLo = 0; }             // below the start: off
          else s.chordZoneHi = (uint8_t)clampi(hi, 0, 127);
        }
      }
      else {
        if (!s.songZoneOn) s.songZoneOn = 1;
        else s.songZoneLo = (uint8_t)clampi((int32_t)s.songZoneLo + d, 0, 127 - USEQ_SONG_PARTS);
      }
      zonesChanged();
    }
    USEQ_FLASHMEM void cycleHarm(uint8_t t, int8_t d) {
      UseqTrack& trk = useqStore.track(t);
      trk.harmonize = (uint8_t)((trk.harmonize + (d > 0 ? 1 : USEQ_HARM_COUNT - 1)) % USEQ_HARM_COUNT);
    }
    USEQ_FLASHMEM void chordEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      if (r.pressed) {
        if (chSel_ >= 3) cycleHarm((uint8_t)(USEQ_LIVE_FIRST + chSel_ - 3), +1);
        else chEdit_ = !chEdit_;
      }
      if (chEdit_ && chSel_ < 3) {
        if (r.turned) changeZone(chSel_, (int8_t)r.dir);
        if (l.turned) changeZone(chSel_, (int8_t)l.dir * 12);
        return;
      }
      if (r.turned) {
        chSel_ = (uint8_t)clampi((int32_t)chSel_ + (int8_t)r.dir, 0, 2 + USEQ_LIVE_TRACKS);
      }
      if (l.turned && chSel_ >= 3) cycleHarm((uint8_t)(USEQ_LIVE_FIRST + chSel_ - 3), (int8_t)l.dir);
    }
    USEQ_FLASHMEM void chordTouch(const UseqTouch& t) {
      if (t.y >= CH_VAL_Y && t.y < CH_VAL_Y + BUTTON_H) {
        // - 0..31, value 34..69, + 72..103 (a touch in a gap: the nearer button)
        const uint8_t z = (uint8_t)(t.x / CH_ZONE_STEP);
        const int16_t rel = (int16_t)(t.x % CH_ZONE_STEP);
        const uint8_t part = rel < 33 ? 0 : (rel < 71 ? 1 : 2);
        if (z > 2) return;
        chSel_ = z;
        if (part == 0) changeZone(z, -1);
        else if (part >= 2) changeZone(z, +1);
        else chEdit_ = !chEdit_;
        return;
      }
      if (t.y >= CH_HARM_Y && t.y < CH_HARM_Y + 48) {
        const uint8_t col = COLS6.index(t.x), row = (uint8_t)((t.y - CH_HARM_Y) / 24);
        if (col >= HARM_COLS || row > 1) return;
        const uint8_t tr = (uint8_t)(row * HARM_COLS + col);
        chSel_ = (uint8_t)(tr + 3);
        chEdit_ = false;
        cycleHarm((uint8_t)(USEQ_LIVE_FIRST + tr), +1);
      }
    }

    // ---- TRK: track buttons + 4 layer rows (Live Sequencer style) ----
    //  one row of track buttons with the 4 layer rows below, column by column:
    //  8 tracks (pages 1-8 / 9-16): columns 40 px, 16 tracks: columns 20 px
    bool    all16_ = false;
    uint8_t page_ = 0, curRow_ = 0;          // curRow_: 0 track buttons, 1-4 layers
    int16_t pressTrack_ = -1;                // track button held by touch
    bool    longDone_ = false;
    uint8_t lcPat_[USEQ_NUM_TRACKS], lcBits_[USEQ_NUM_TRACKS];
    uint32_t lcVer_[USEQ_NUM_TRACKS];

    static constexpr int16_t TB_Y = BODY_Y, TB_H8 = 34, LY_Y8 = BODY_Y + 36, LY_H8 = 26, MODE_Y = LY_Y8 + 4 * LY_H8 + 2;

    USEQ_FLASHMEM void clearBody() { ug_fill(0, BODY_Y, W, H - BODY_Y, COLOR_BACKGROUND); cache_.clear(); gBgValid_ = false; dirty = true; }
    // 12 tracks: 6 per page (51 / 52 px) or all 12 (24 / 25 px), even 2 px gaps:
    // both end exactly at the right border (UseqCols)
    static constexpr uint8_t PAGE_TRACKS = USEQ_LIVE_TRACKS / 2;
    USEQ_FLASHMEM uint8_t firstTrack() const { return (uint8_t)(USEQ_LIVE_FIRST + (all16_ ? 0 : page_ * PAGE_TRACKS)); }
    USEQ_FLASHMEM const UseqCols& cols() const { return all16_ ? COLS12 : COLS6; }
    USEQ_FLASHMEM uint8_t shownTracks() const { return all16_ ? (uint8_t)USEQ_LIVE_TRACKS : PAGE_TRACKS; }
    static_assert(COLS12.n == USEQ_LIVE_TRACKS && COLS6.n == PAGE_TRACKS, "LIVE TRK columns");

    // layers of the track's current pattern that contain events (cached by version)
    USEQ_FLASHMEM uint8_t layerContent(uint8_t t) {
      if (useqStore.track(t).mode == USEQ_TRACK_TAPE) {   // the song layers of the whole tape
        uint32_t v = 0x9E3779B9UL;                         // versions of all segments: cache key
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t sp = useqStore.tapeSegment(t, sg);
          if (sp != USEQ_NONE) v = v * 31 + useqStore.version(sp) + sp;
        }
        if (lcPat_[t] == 0xFE && lcVer_[t] == v) return lcBits_[t];
        uint8_t bits = 0;
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS && bits != 0x0F; sg++) {
          const uint8_t sp = useqStore.tapeSegment(t, sg);
          if (sp == USEQ_NONE) continue;
          const UseqNote* n = useqStore.notes(sp);
          for (uint16_t i = 0; i < useqStore.noteCount(sp) && bits != 0x0F; i++) bits |= (uint8_t)(1 << n[i].layer());
        }
        lcPat_[t] = 0xFE; lcVer_[t] = v; lcBits_[t] = bits;
        return bits;
      }
      const uint8_t p = targetPatternOf(t);
      if (p == USEQ_NONE) return 0;
      const uint32_t v = useqStore.version(p);
      if (lcPat_[t] == p && lcVer_[t] == v) return lcBits_[t];
      uint8_t bits = 0;
      const UseqNote* n = useqStore.notes(p);
      for (uint16_t i = 0; i < useqStore.noteCount(p) && bits != 0x0F; i++) bits |= (uint8_t)(1 << n[i].layer());
      lcPat_[t] = p; lcVer_[t] = v; lcBits_[t] = bits;
      return bits;
    }

    // tracks with any data (chains with notes in the song, or a tape); refreshed every 0.5 s
    bool     hasData_[USEQ_NUM_TRACKS] = { false };
    uint32_t dataMs_ = 0;
    USEQ_FLASHMEM void refreshHasData() {
      if (dataMs_ && millis() - dataMs_ < 500) return;
      dataMs_ = millis();
      const uint16_t rows = useqStore.songLength();
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
        const UseqTrack& tk = useqStore.track(t);
        // a LIVE track can hold older song recordings in its tape (imported
        // Live Sequencer song, played in song mode, muted by TAPE1-4)
        songRec_[t] = tk.mode == USEQ_TRACK_LIVE && useqStore.tapeLengthSteps(t) > 0;
        bool d = (tk.mode == USEQ_TRACK_TAPE && useqStore.tapeLengthSteps(t) > 0) || songRec_[t] ||
          (tk.mode == USEQ_TRACK_LIVE && tk.livePattern != USEQ_NONE && !useqStore.isPatternEmpty(tk.livePattern));
        if (tk.mode != USEQ_TRACK_PATTERN) { hasData_[t] = d; continue; }   // not in the song grid
        for (uint16_t r = 0; r < rows && !d; r++) {
          const uint8_t c = useqStore.songCell((uint8_t)r, t);
          if (c == USEQ_NONE) continue;
          for (uint8_t k = 0; k < useqStore.chainLength(c) && !d; k++)
            d = !useqStore.isPatternEmpty(useqStore.chain(c).slot[k].pattern);
        }
        hasData_[t] = d;
      }
    }
    bool songRec_[USEQ_NUM_TRACKS] = { false };   // LIVE track with song recordings (see refreshHasData)
    // line 2 of a track button: the last played note / drum, changed only by MIDI events
    uint8_t actSeen_[USEQ_NUM_TRACKS] = { 0 };
    char    noteLine_[USEQ_NUM_TRACKS][6] = { { 0 } };
    USEQ_FLASHMEM void refreshNotes() {
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
        const uint8_t a = useq_ui_note_on_count(t);      // note-ons only
        if (a == actSeen_[t]) continue;
        actSeen_[t] = a;
        useq_ui_last_note_label(t, noteLine_[t]);
        noteLine_[t][3] = 0;
      }
    }
    // exactly as ui_livesequencer.cpp: the selected track is green (HIGHLIGHTED),
    // red with REC armed and blinking red / green while a take records; all
    // other tracks cyan (ACTIVE)
    USEQ_FLASHMEM void trackColors(uint8_t t, bool sel, uint16_t& fg, uint16_t& bg) const {
      (void)t;
      fg = COLOR_SYSTEXT;
      if (sel) {
        if (!useqRecorder.armed()) bg = MIDDLEGREEN;
        else if (useqRecorder.takeActive() && ((millis() / 270) & 1)) bg = MIDDLEGREEN;
        else bg = RED;
        return;
      }
      bg = DX_DARKCYAN;
    }

    USEQ_FLASHMEM void drawTracks() {
      refreshHasData();
      refreshNotes();
      const uint8_t first = firstTrack(), count = shownTracks();
      // three lines: number / instrument / last played note (changes only with MIDI events)
      static constexpr int16_t LH[3] = { 11, 11, TB_H8 - 22 };
      for (uint8_t i = 0; i < count; i++) {
        const uint8_t t = first + i;
        char num[10], ins[6];
        const bool tape = useqStore.track(t).mode == USEQ_TRACK_TAPE;      // a song (TAPE) track
        if (tape) snprintf(num, sizeof(num), all16_ ? PSTR("%uT") : PSTR("%u TAPE"), t - USEQ_LIVE_FIRST + 1);
        else if (songRec_[t]) snprintf(num, sizeof(num), all16_ ? PSTR("%uS") : PSTR("%u S"), t - USEQ_LIVE_FIRST + 1);   // + song recordings
        else snprintf(num, sizeof(num), PSTR("%u"), t - USEQ_LIVE_FIRST + 1);         // LIVE tracks 1-12
        destShort(useq_track_dest(useqStore.track(t)), ins);           // 3 letters fit in both views
        uint16_t fg, bg;
        trackColors(t, t == useqSel.track, fg, bg);
        const int16_t x = cols().x(i), w = cols().w(i);
        const char* lines[3] = { num, ins, noteLine_[t] };
        int16_t y = TB_Y;
        for (uint8_t k = 0; k < 3; k++) {
          ug_field(cache_, 10 + i * 3 + k, x, y, w, LH[k], lines[k],
            (w - (int16_t)strlen(lines[k]) * CW) / 2 > 0 ? (w - (int16_t)strlen(lines[k]) * CW) / 2 : 0,
            k == 0 ? 2 : 1, fg, bg);
          y += LH[k];
        }
      }
      // layer cells
      for (uint8_t i = 0; i < count; i++) {
        const uint8_t t = first + i;
        const UseqTrack& trk = useqStore.track(t);
        const uint8_t mutes = trk.layerMute | (useq_running() ? useqEngine.autoLayerMutes(t) : 0);
        const uint8_t content = layerContent(t);
        for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {
          const bool songTrk = trk.mode == USEQ_TRACK_PATTERN;     // SONG tracks have no layers
          const bool muted = (mutes >> l) & 1, has = !songTrk && ((content >> l) & 1);
          const bool cur = !hdrFocus_ && curRow_ == l + 1 && t == useqSel.track && !songTrk;
          // Live Sequencer look: empty = dark, content = cyan, content muted = grey
          const bool tapeTrk = trk.mode == USEQ_TRACK_TAPE;         // song layers: their own color
          uint16_t bg = !has ? GREY4 : (muted ? GREY3 : (tapeTrk ? TAPE_LAYER_COLOR : DX_DARKCYAN));
          uint16_t fg = !has ? GREY4 : (muted ? GREY2 : COLOR_SYSTEXT);
          const bool edit = act_ != LA_MUTE && t == useqSel.track;   // layer edit: only the selected track
          if (has && edit) {                                      // handleLayerEditButtonColor()
            bg = act_ == LA_MERGE ? MIDDLEGREEN : (act_ == LA_DEL ? RED : (act_ == LA_CLRCC ? PINK : COLOR_PITCHSMP));
            fg = COLOR_SYSTEXT;
          }
          if (cur) { bg = C_PLAY; fg = COLOR_SYSTEXT; }          // encoder cursor
          char b[8];
          if (has && edit && !all16_) {                           // drawLayerButton() labels
            if (act_ == LA_MERGE) snprintf(b, sizeof(b), l ? PSTR("MRG ^") : PSTR("L%u"), l + 1);
            else if (act_ == LA_DEL) strcpy(b, PSTR("DEL x"));
            else strcpy(b, act_ == LA_CLRCC ? PSTR("CLR CC") : PSTR("CLR PB"));
          }
          else if (has || cur) snprintf(b, sizeof(b), tapeTrk ? (all16_ ? PSTR("T%u") : PSTR("TAPE%u")) : PSTR("L%u"), l + 1);
          else b[0] = 0;                                         // empty: no label
          if (songTrk && l == 0 && hasData_[t]) { strcpy(b, all16_ ? "S" : PSTR("SONG")); fg = GREY2; }
          // label field, and a 3 px note indicator at the right border (ui_livesequencer.cpp:
          // a white bar from the bottom, 6 px per sounding note, the rest in the button color)
          const int16_t cx = cols().x(i), cy = LY_Y8 + l * LY_H8, cw = cols().w(i), ch = LY_H8 - 2;
          ug_field_c(cache_, 60 + i * 4 + l, cx, cy, cw - 3, ch, (all16_ && b[0] && !tapeTrk) ? b + 1 : b, fg, bg);
          const uint8_t nn = has ? useq_ui_layer_notes(t, l) : 0;
          int16_t bar = (int16_t)(nn * 6);
          if (bar > ch) bar = ch;
          if (cache_.changed(140 + i * 4 + l, ((uint32_t)bar << 16) | bg)) {
            ug_fill(cx + cw - 3, cy, 3, ch - bar, bg);
            if (bar) ug_fill(cx + cw - 3, cy + ch - bar, 3, bar, COLOR_SYSTEXT);
          }
        }
      }
      // help line: what the next tap does
      const char* help;
      char tapeHelp[48];
      const int8_t tl = useq_tape_input_layer();
      if (tl >= 0) {                                 // the input goes to a TAPE, not this track
        snprintf(tapeHelp, sizeof(tapeHelp), PSTR("INPUT: TAPE%u (SONG)  REC OFF: TRACKS"), tl + 1);
        help = tapeHelp;
      }
      else if (!useqRecorder.armed() && useqSel.track < USEQ_NUM_TRACKS && songRec_[useqSel.track]) {
        snprintf(tapeHelp, sizeof(tapeHelp), useqStore.song().tapeMute == 0x0F
          ? PSTR("S: TAPE REC (TAPE1-4 MUTED)  TAP HERE: EDIT") : PSTR("S: TAPE REC PLAYS  TAP HERE: EDIT"));
        help = tapeHelp;
      }
      else if (!useqRecorder.armed()) help = PSTR("TAP SELECTED TRACK: INSTRUMENT  HOLD: EDITOR");
      else if (act_ == LA_MUTE) help = useqRecorder.takeActive() ? PSTR("TAP SELECTED TRACK: DISCARD TAKE")
        : PSTR("TAP SELECTED TRACK: LAYER MODE");
      else help = PSTR("TAP A LAYER OF THE SELECTED TRACK");
      ug_field(cache_, 130, 0, MODE_Y, W, H - MODE_Y, help, 2, 6, act_ == LA_MUTE ? GREY2 : COLOR_SYSTEXT, COLOR_BACKGROUND);
    }

    // ---- clear mute automation (LIVE part): ALL / the selected track / one pass ----
    bool     adOpen_ = false;
    int8_t   adArmed_ = -1;                 // the action waiting for its second tap
    uint16_t adPass_ = 0;
    USEQ_FLASHMEM uint32_t adPassTicks() const {          // one song pattern of the selected track
      const uint8_t p = targetPatternOf(useqSel.track);
      const uint32_t steps = p != USEQ_NONE ? useqStore.header(p).length : useqStore.song().liveDefaultLen;
      return (steps ? steps : 16) * USEQ_TICKS_PER_STEP;
    }
    USEQ_FLASHMEM uint16_t adPasses() const {
      const uint32_t n = useqStore.songAutoEnd() / adPassTicks() + 1;
      return (uint16_t)(n > 999 ? 999 : n);
    }
    USEQ_FLASHMEM uint16_t adCount(uint8_t what) const {  // 0 all, 1 track, 2 pass
      uint16_t n = 0;
      const uint32_t from = adPass_ * adPassTicks(), to = from + adPassTicks();
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (!useq_is_live_track(a.track)) continue;
        if (what >= 1 && a.track != useqSel.track) continue;
        if (what == 2 && (a.tick < from || a.tick >= to)) continue;
        n++;
      }
      return n;
    }
    static constexpr int16_t AD_Y = BODY_Y + 28, AD_H = 30;
    USEQ_FLASHMEM void drawAutoDlg() {
      char b[44];
      ug_field(cache_, 10, 0, BODY_Y + 4, W, 10, PSTR("CLEAR MUTE AUTOMATION (LIVE PART)"), 4, 1, COLOR_SYSTEXT, COLOR_BACKGROUND);
      ug_field(cache_, 11, 0, BODY_Y + 15, W, 10, PSTR("TAP TWICE TO CLEAR, ENTRIES IN BRACKETS"), 4, 1, GREY2, COLOR_BACKGROUND);
      const uint8_t lt = (uint8_t)(useqSel.track - USEQ_LIVE_FIRST + 1);
      for (uint8_t i = 0; i < 3; i++) {
        const bool armed = adArmed_ == i;
        if (armed) snprintf(b, sizeof(b), PSTR("TAP AGAIN: CLEAR (%u)"), adCount(i));
        else if (i == 0) snprintf(b, sizeof(b), PSTR("ALL LIVE TRACKS (%u)"), adCount(0));
        else if (i == 1) snprintf(b, sizeof(b), PSTR("TRACK L%u (%u)"), lt, adCount(1));
        else snprintf(b, sizeof(b), PSTR("L%u PASS %u/%u (%u)"), lt, adPass_ + 1, adPasses(), adCount(2));
        const int16_t x = i == 2 ? 46 : 0, w = i == 2 ? W - 92 : W;
        ug_field_c(cache_, 12 + i, x, AD_Y + i * (AD_H + 4), w, AD_H, b, COLOR_SYSTEXT, armed ? RED : C_BTN);
      }
      ug_field_c(cache_, 15, 0, AD_Y + 2 * (AD_H + 4), 44, AD_H, "-", C_BTNTXT, C_BTN);
      ug_field_c(cache_, 16, W - 44, AD_Y + 2 * (AD_H + 4), 44, AD_H, "+", C_BTNTXT, C_BTN);
      ug_field_c(cache_, 17, 0, AD_Y + 3 * (AD_H + 4) + 4, W, AD_H, PSTR("CLOSE"), C_BTNTXT, C_BTN);
    }
    USEQ_FLASHMEM void autoDlgTouch(const UseqTouch& t) {
      const int16_t row = (int16_t)((t.y - AD_Y) / (AD_H + 4));
      if (t.y < AD_Y || row < 0) return;
      if (row == 3) { if (t.pressed) { adOpen_ = false; clearBody(); } return; }
      if (row == 2 && (t.x < 44 || t.x >= W - 44)) {      // pass - / +
        adPass_ = (uint16_t)clampi((int32_t)adPass_ + (t.x < 44 ? -1 : 1), 0, (int32_t)adPasses() - 1);
        adArmed_ = -1;
        dirty = true;
        return;
      }
      if (row > 2 || !t.pressed) return;
      if (adArmed_ != row) { adArmed_ = (int8_t)row; dirty = true; return; }   // first tap: arm
      uint16_t n = 0;                                     // second tap: clear
      if (row == 0) {
        for (uint8_t k = USEQ_LIVE_FIRST; k < USEQ_NUM_TRACKS; k++) n += useqStore.clearSongAutoRange(k, 0, 0xFFFFFFFFUL);
      }
      else if (row == 1) {
        n = useqStore.clearSongAutoRange(useqSel.track, 0, 0xFFFFFFFFUL);
      }
      else {
        const uint32_t from = adPass_ * adPassTicks();
        n = useqStore.clearSongAutoRange(useqSel.track, from, from + adPassTicks());
      }
      char m[24];
      snprintf(m, sizeof(m), PSTR("%u MUTES CLEARED"), n);
      useq_ui_message(m);
      adArmed_ = -1;
      dirty = true;
    }

    // which track button / layer cell is at x,y (-1 none); layer -1 = track button
    USEQ_FLASHMEM bool trkHit(int16_t x, int16_t y, int8_t& track, int8_t& layer) const {
      track = -1; layer = -1;
      const int8_t i = cols().at(x);                    // -1 in a gap
      if (i < 0 || i >= shownTracks()) return false;
      if (y >= TB_Y && y < TB_Y + TB_H8) { track = (int8_t)(firstTrack() + i); return true; }
      if (y >= LY_Y8 && y < LY_Y8 + 4 * LY_H8) { track = (int8_t)(firstTrack() + i); layer = (int8_t)((y - LY_Y8) / LY_H8); return true; }
      return false;
    }


    USEQ_FLASHMEM void selectTrack(uint8_t t) {
      if (t != useqSel.track) act_ = LA_MUTE;              // the layer mode belongs to the selected track
      useqSel.track = t;
      if (!all16_) page_ = (uint8_t)((t - USEQ_LIVE_FIRST) / PAGE_TRACKS);
    }

    // the instrument page of the firmware for this track's instrument
    USEQ_FLASHMEM void openInstrumentPage(uint8_t t) {
      const uint8_t d = useq_track_dest(useqStore.track(t));
      // as ui_livesequencer.cpp openScreen(): leaving that page comes back here,
      // and MIDI input keeps playing / recording the track meanwhile
      LCDML.FUNC_setGBAToLastFunc();
      useq_ui_keep_input_while_away();
      if (d == USEQ_DEST_CV) { LCDML.OTHER_jumpToFunc(UI_func_cv_page); return; }
      // an internal instrument: its page from the engine table (engines.h), with
      // the instance the page shows; else external MIDI
      const int8_t e = engine_by_useq(d);
      const engine_page_fn page = e >= 0 ? engine_page(e) : NULL;
      LCDML.OTHER_jumpToFunc(page ? page : UI_func_midi_channels);
    }

    // the editor that fits the track's pattern
    USEQ_FLASHMEM void openEditor(uint8_t t) {
      const uint8_t p = targetPatternOf(t);
      // a LIVE track whose notes come only from its tape recording (an old
      // Live Sequencer song recording): show that, so the notes can be found
      if ((p == USEQ_NONE || useqStore.isPatternEmpty(p)) && t < USEQ_NUM_TRACKS && songRec_[t]) { openTapeRec(t); return; }
      if (p == USEQ_NONE) { useq_ui_message(PSTR("NO PATTERN ON TRACK")); return; }
      useq_patt_open(t, p);
    }
    // the song track editor (PATT tab) on this LIVE track's tape recording,
    // at the first TAPE layer that holds notes: notes can be edited / deleted
    // there (the whole recording: TRACK tab, CLEAR TAPE)
    USEQ_FLASHMEM void openTapeRec(uint8_t t) {
      if (t != useqSel.track) selectTrack(t);
      uint8_t used = 0;
      for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS && used != 0x0F; sg++) {
        const uint8_t sp = useqStore.tapeSegment(t, sg);
        if (sp == USEQ_NONE) continue;
        const UseqNote* n = useqStore.notes(sp);
        for (uint16_t i = 0; i < useqStore.noteCount(sp); i++) used |= (uint8_t)(1 << n[i].layer());
      }
      uint8_t l = 0;
      while (l < USEQ_NUM_LAYERS - 1 && !((used >> l) & 1)) l++;
      useq_open_song_tape(l);
    }

    // the pattern a layer action works on: the playing one, else the first of
    // the track's chain in the selected song row (USEQ_NONE if the track has none)
    USEQ_FLASHMEM uint8_t targetPatternOf(uint8_t t) const {
      const UseqTrack& trk = useqStore.track(t);
      if (trk.mode == USEQ_TRACK_LIVE)                     // LIVE: always its static pattern
        return (trk.livePattern != USEQ_NONE && useqStore.patternIsLive(trk.livePattern)) ? trk.livePattern : (uint8_t)USEQ_NONE;
      const UseqTrackPos p = useqEngine.trackPos(t);
      if (useq_running() && p.pattern != USEQ_NONE) return p.pattern;
      const uint8_t c = useqStore.songCell(useqSel.row, t);
      if (c != USEQ_NONE && useqStore.chainLength(c)) return useqStore.chain(c).slot[0].pattern;
      return t == useqSel.track ? useqSel.pattern : (uint8_t)USEQ_NONE;
    }
    USEQ_FLASHMEM void layerAction(uint8_t t, uint8_t l) {
      UseqTrack& trk = useqStore.track(t);
      if (trk.mode == USEQ_TRACK_PATTERN) { useq_ui_message(PSTR("SONG TRACK: 1 LAYER")); return; }   // layers: LIVE / TAPE
      if (act_ == LA_MUTE) {
        if (useqRecorder.armed() && useq_running() && useqEngine.playMode() == USEQ_PLAY_SONG) {
          // recorded into the song (Live Sequencer song mutes)
          const bool nowMuted = ((trk.layerMute | useqEngine.autoLayerMutes(t)) >> l) & 1;
          const uint8_t tr = useqStore.song().tapeRec;   // recorded into that TAPE layer
          if (useqStore.addSongAuto(useqEngine.songTick(), t, l, !nowMuted, tr < USEQ_NUM_LAYERS ? (uint8_t)(tr + 1) : 0))
            useq_ui_message(nowMuted ? PSTR("UNMUTE RECORDED") : PSTR("MUTE RECORDED"));
          else
            useq_ui_message(PSTR("AUTOMATION FULL"));
          return;
        }
        trk.layerMute ^= (uint8_t)(1 << l);
        return;
      }
      const uint8_t mask = (uint8_t)(1 << l);
      if (trk.mode == USEQ_TRACK_TAPE) {                  // a song (TAPE) track: every segment of the tape
        if (act_ == LA_MERGE && l == 0) { useq_ui_message(PSTR("LAYER 1: NO MERGE")); return; }
        int32_t total = 0;
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t sp = useqStore.tapeSegment(t, sg);
          if (sp == USEQ_NONE) continue;
          int32_t r;
          if (act_ == LA_MERGE) r = useq_tool_remove_layer(useqStore, sp, l, true);
          else if (act_ == LA_DEL) r = useq_tool_remove_layer(useqStore, sp, l, false);
          else r = useq_tool_clear_kinds(useqStore, sp, act_ == LA_CLRCC ? (1 << USEQ_KIND_CC) : (1 << USEQ_KIND_PITCHBEND), mask);
          if (r > 0) total += r;
        }
        if (act_ == LA_MERGE || act_ == LA_DEL) trk.layerMute = useq_layer_mutes_after_remove(trk.layerMute, l);
        char m[24];
        snprintf(m, sizeof(m), PSTR("TAPE %ld EV"), (long)total);   // all segments: no UNDO
        useq_ui_message(m);
        act_ = LA_MUTE;
        return;
      }
      const uint8_t p = targetPatternOf(t);
      if (p == USEQ_NONE) { useq_ui_message(PSTR("NO PATTERN ON TRACK")); return; }
      useqStore.snapshot(p);
      int32_t n = 0;
      switch (act_) {
        // as the Live Sequencer: MERGE into the layer below, DELETE; upper layers move down
      case LA_MERGE:
        if (l == 0) { useq_ui_message(PSTR("LAYER 1: NO MERGE")); return; }
        n = useq_tool_remove_layer(useqStore, p, l, true);
        trk.layerMute = useq_layer_mutes_after_remove(trk.layerMute, l);
        break;
      case LA_DEL:
        n = useq_tool_remove_layer(useqStore, p, l, false);
        trk.layerMute = useq_layer_mutes_after_remove(trk.layerMute, l);
        break;
      case LA_CLRCC: n = useq_tool_clear_kinds(useqStore, p, 1 << USEQ_KIND_CC, mask); break;
      default:       n = useq_tool_clear_kinds(useqStore, p, 1 << USEQ_KIND_PITCHBEND, mask); break;
      }
      char m[24];
      snprintf(m, sizeof(m), PSTR("P%u: %ld EVENTS"), p, (long)(n < 0 ? 0 : n));
      useq_ui_message(m);
      act_ = LA_MUTE;                                       // as the original: one action, then MUTE again
    }
    // track button: tap = select, tap on the selected track = instrument page,
    // long press = editor. Layer cell: the layer mode.
    USEQ_FLASHMEM void tracksTouch(const UseqTouch& t) {
      int8_t tr, ly;
      if (t.pressed) {
        longDone_ = false;
        pressTrack_ = -1;
        // the help line of a track with a tape recording: open it
        if (t.y >= MODE_Y && !useqRecorder.armed() && useq_tape_input_layer() < 0 &&
          useqSel.track < USEQ_NUM_TRACKS && songRec_[useqSel.track]) { openTapeRec(useqSel.track); return; }
        if (!trkHit(t.x, t.y, tr, ly)) return;
        if (ly >= 0) {                                      // touch: no encoder cursor
          curRow_ = 0;
          if (act_ == LA_MUTE) layerAction((uint8_t)tr, (uint8_t)ly);
          else if (useqRecorder.armed() && tr == (int8_t)useqSel.track) layerAction((uint8_t)tr, (uint8_t)ly);
          dirty = true;                                     // other tracks: nothing (as the original)
          return;
        }
        pressTrack_ = tr;
        return;
      }
      if (pressTrack_ < 0) return;
      if (t.down && !longDone_ && t.heldMs >= 600) {           // long press: editor
        longDone_ = true;
        selectTrack((uint8_t)pressTrack_);
        openEditor((uint8_t)pressTrack_);
        pressTrack_ = -1;
        return;
      }
      if (t.released && !longDone_) {
        const uint8_t tr2 = (uint8_t)pressTrack_;
        pressTrack_ = -1;
        curRow_ = 0;
        if (tr2 != useqSel.track) { selectTrack(tr2); dirty = true; }
        else if (useqRecorder.armed()) {                   // onTrackButtonPressed() while recording
          if (useqRecorder.takeActive()) {
            if (useqRecorder.discardTake()) useq_ui_message(PSTR("TAKE DISCARDED"));
          }
          else {
            act_ = (uint8_t)((act_ + 1) % LA_COUNT);        // MUTE MERGE DEL CLR CC CLR PB
            useq_ui_message(kActNames[act_]);
          }
          dirty = true;
        }
        else openInstrumentPage(tr2);
      }
    }

    USEQ_FLASHMEM void toggleMute(uint8_t t, uint8_t when) {
      const bool muted = useqStore.track(t).flags & USEQ_TRK_MUTE;
      useqEngine.requestMute(t, !muted, when);
    }

    // ---- MTX: 6 x 4, LIVE 1-12 above SONG 1-12 ----
    USEQ_FLASHMEM void drawMatrix() {
      refreshHasData();
      refreshNotes();
      // captions (cache 90, 91)
      ug_field(cache_, 90, 0, BODY_Y, W, MTX_CAP_H, PSTR("LIVE TRACKS"), 2, 1, GREY2, COLOR_BACKGROUND);
      ug_field(cache_, 91, 0, MTX_SONG_CAP_Y, W, MTX_CAP_H, PSTR("SONG TRACKS (CHAINS)"), 2, 1, GREY2, COLOR_BACKGROUND);
      if (mtxActing_ && !useqEngine.mutePending(mtxTrack(mtx_))) mtxFrame_ = mtxActing_ = false;   // switched: frame off
      const int16_t lh = (MTX_H - 2) / 2;
      for (uint8_t i = 0; i < MTX_N; i++) {
        const uint8_t t = mtxTrack(i);
        if (t >= USEQ_NUM_TRACKS) continue;
        const uint8_t col = (uint8_t)(i % MTX_COLS);
        const int16_t x = mtxX(col), y = mtxY(i), w = mtxW(col);
        const UseqTrack& trk = useqStore.track(t);
        const bool m = trk.flags & USEQ_TRK_MUTE, pend = useqEngine.mutePending(t), cur = i == mtx_ && !hdrFocus_ && mtxFrame_;
        char d[6], b[14];
        destShort(useq_track_dest(trk), d);
        snprintf(b, sizeof(b), PSTR("%u %s"), (unsigned)(i % USEQ_LIVE_TRACKS) + 1, d);
        uint16_t bg = m ? RED : (hasData_[t] ? C_PLAY : GREY4);
        if (pend) bg = blink_ ? C_CURSOR : GREY3;
        const uint16_t fg = (!m && !pend && !hasData_[t]) ? GREY2 : COLOR_SYSTEXT;
        // fields 10-57 (2 per button), cursor state 60-83
        // Cursor: a 2 px frame around the button. While the button has the
        // cursor its two text fields are drawn inset by 2 px, so a new note /
        // instrument (the fields redraw on every change) never paints over
        // the frame. A change of cursor or colour redraws fields, then frame.
        const bool frameChanged = cache_.changed(60 + i, (uint32_t)cur | ((uint32_t)bg << 1));
        if (frameChanged) {                                   // geometry / colour changed: draw again
          cache_.forget(10 + i * 2);
          cache_.forget(11 + i * 2);
          if (!cur) ug_fill(x, y, w, 2 * lh, bg);              // no cursor (any more): erase the frame
        }
        if (cur) {
          ug_field_c(cache_, 10 + i * 2, x + 2, y + 2, w - 4, lh - 2, b, fg, bg);              // inside the frame
          ug_field_c(cache_, 11 + i * 2, x + 2, y + lh, w - 4, lh - 2, noteLine_[t], fg, bg);
        }
        else {
          ug_field_c(cache_, 10 + i * 2, x, y, w, lh, b, fg, bg);                  // track and instrument
          ug_field_c(cache_, 11 + i * 2, x, y + lh, w, lh, noteLine_[t], fg, bg);  // last note, only on MIDI events
        }
        if (frameChanged && cur) {                            // after the fields
          ug_frame(x, y, w, 2 * lh, COLOR_SYSTEXT);
          ug_frame(x + 1, y + 1, w - 2, 2 * lh - 2, COLOR_SYSTEXT);
        }
      }
    }
    USEQ_FLASHMEM void matrixTouch(const UseqTouch& t) {
      int16_t base;
      uint8_t first;
      if (t.y >= MTX_LIVE_Y && t.y < MTX_LIVE_Y + 2 * MTX_H) { base = MTX_LIVE_Y; first = 0; }
      else if (t.y >= MTX_SONG_Y && t.y < MTX_SONG_Y + 2 * MTX_H) { base = MTX_SONG_Y; first = USEQ_LIVE_TRACKS; }
      else return;                                         // a caption line
      const uint8_t col = COLS6.index(t.x), row = (uint8_t)((t.y - base) / MTX_H);
      if (col >= MTX_COLS || row > 1) return;
      const uint8_t i = (uint8_t)(first + row * MTX_COLS + col);
      if (i >= MTX_N || mtxTrack(i) >= USEQ_NUM_TRACKS) return;
      mtx_ = i;
      toggleMute(mtxTrack(mtx_), muteWhen_);
      mtxFrame_ = mtxActing_ = true;                          // until the switch is done
    }

    // ---- PART: the Song Arranger (as the old Song Arranger page) ----
    // 10 parts of the SONG tab: START..END rows, CONT = the row where the song
    // goes on after the part (-- = the part loops), KEY = its key of the Song
    // Arranger keyboard zone (ZONE: 10 keys from the zone's first key). With
    // ARR on: tap a part's name (or its key) = play it next (it blinks until
    // it starts: at the part end, or at the next row with @ROW).
    // Fields: select = tap / R turn (L: up / down); - + change the selected
    // field (also R turn while editing, press R = edit on / off).
    static constexpr int16_t PT_Y = BODY_Y + 11, PT_H = 13, PT_BTN_Y = PT_Y + USEQ_SONG_PARTS * PT_H + 2;
    static constexpr int16_t PX_NUM = 0, PX_NAME = 14, PX_START = 70, PX_END = 112, PX_CONT = 154, PX_KEY = 196, PX_STATE = 242;
    static constexpr uint8_t PF_START = 0, PF_END = 1, PF_CONT = 2, PF_PER_ROW = 3;
    static constexpr uint8_t PF_KEYS = USEQ_SONG_PARTS * PF_PER_ROW, PF_ZONE = PF_KEYS + 1, PF_COUNT = PF_ZONE + 1;
    uint8_t partField_ = 0;                        // the selected field

    USEQ_FLASHMEM const char* partName(uint8_t i) const {
      static const char* const def[USEQ_SONG_PARTS] = { "INTRO", "VERSE1", "VERSE2", "VERSE3", "CHORUS",
        "BRIDGE", "SOLO", "OUTRO", "BREAK", "CUSTOM" };
      const UseqSongPart& p = useqStore.song().parts[i];
      return p.name[0] ? p.name : def[i];
    }
    USEQ_FLASHMEM uint16_t partColor(uint8_t i) const {
      static const uint16_t c[USEQ_SONG_PARTS] = { COLOR_INSTR, COLOR_CHORDS, COLOR_ARP, COLOR_DRUMS, COLOR_PITCHSMP,
        DX_DARKCYAN, GREEN, YELLOW, PINK, DARKGREEN };
      return c[i % USEQ_SONG_PARTS];
    }
    USEQ_FLASHMEM uint8_t* partValue(uint8_t f) {
      if (f >= PF_KEYS) return nullptr;
      UseqSongPart& p = useqStore.song().parts[f / PF_PER_ROW];
      switch (f % PF_PER_ROW) {
      case PF_START: return &p.startRow;
      case PF_END:   return &p.endRow;
      default:       return &p.contRow;
      }
    }
    USEQ_FLASHMEM void partFieldBg(uint8_t f, uint16_t& fg, uint16_t& bg, uint16_t normalBg) const {
      const bool sel = !hdrFocus_ && partField_ == f;
      const uint16_t glow = (sel && !global_edit_state) ? useq_glow_bg() : 0;
      bg = sel ? (global_edit_state ? C_EDIT : (glow ? glow : C_CURSOR)) : normalBg;
      fg = glow ? COLOR_BACKGROUND : (sel ? COLOR_SYSTEXT : fg);
    }

    USEQ_FLASHMEM void drawParts() {
      const UseqSong& s = useqStore.song();
      {                                              // column captions, at the columns
        static const int16_t cx[6] = { PX_NAME, PX_START, PX_END, PX_CONT, PX_KEY, PX_STATE };
        static const char* const cn[6] = { "NAME", "START", "END", "CONT", "KEY", "STATE" };
        for (uint8_t k = 0; k < 6; k++)
          ug_field(cache_, (uint16_t)(84 + k), cx[k], BODY_Y, (k < 5 ? cx[k + 1] : W) - cx[k], 10, cn[k], k ? 4 : 2, 1, GREY2, COLOR_BACKGROUND);
      }
      char b[24];
      for (uint8_t i = 0; i < USEQ_SONG_PARTS; i++) {
        const UseqSongPart& p = s.parts[i];
        const int16_t y = PT_Y + i * PT_H;
        const bool used = p.startRow != USEQ_NONE;
        const uint16_t ci = (uint16_t)(10 + i * 7);
        // number in the part's color, name
        snprintf(b, sizeof(b), PSTR("%u"), (i + 1) % 10);
        ug_field(cache_, ci, PX_NUM, y, PX_NAME - 2, PT_H - 1, b, 3, 2, COLOR_BACKGROUND, used ? partColor(i) : GREY3);
        ug_field(cache_, ci + 1, PX_NAME, y, PX_START - PX_NAME - 2, PT_H - 1, partName(i), 2, 2, used ? COLOR_SYSTEXT : GREY2, C_BTN);
        // START / END / CONT
        for (uint8_t k = 0; k < PF_PER_ROW; k++) {
          const uint8_t v = k == PF_START ? p.startRow : (k == PF_END ? p.endRow : p.contRow);
          if (v == USEQ_NONE) strcpy(b, k == PF_CONT && used ? PSTR("LOOP") : PSTR("--"));
          else snprintf(b, sizeof(b), PSTR("%3u"), v + 1);
          uint16_t fg = used || k == PF_START ? COLOR_SYSTEXT : GREY2, bg;
          partFieldBg((uint8_t)(i * PF_PER_ROW + k), fg, bg, COLOR_BACKGROUND);
          const int16_t x = k == PF_START ? PX_START : (k == PF_END ? PX_END : PX_CONT);
          ug_field(cache_, ci + 2 + k, x, y, 40, PT_H - 1, b, 4, 2, fg, bg);
        }
        // KEY: the note of the Song Arranger zone that starts it
        char n[6];
        ug_note_name((uint8_t)(s.songZoneLo + i), n);
        ug_field(cache_, ci + 5, PX_KEY, y, 44, PT_H - 1, s.songZoneOn ? n : "-", 4, 2, s.songZoneOn ? GREY1 : GREY3, COLOR_BACKGROUND);
        // STATE: PLAY (the playing part), NEXT (requested, blinking)
        const bool playing = useq_running() && s.arranger && useqEngine.currentPart() == i;
        const bool next = useqEngine.requestedPart() == i;
        const char* st = playing ? PSTR("PLAY") : (next ? PSTR("NEXT") : "");
        const uint16_t sbg = playing ? C_PLAY : (next ? (blink_ ? C_CURSOR : GREY3) : COLOR_BACKGROUND);
        ug_field(cache_, ci + 6, PX_STATE, y, W - PX_STATE, PT_H - 1, st, 6, 2, COLOR_SYSTEXT, sbg);
      }
      // bottom: the keyboard zone, - +
      uint16_t fg = COLOR_SYSTEXT, bg;
      partFieldBg(PF_KEYS, fg, bg, s.songZoneOn ? C_PLAY : C_BTN);
      ug_field_c(cache_, 80, 0, PT_BTN_Y, 78, 24, s.songZoneOn ? PSTR("KEYS ON") : PSTR("KEYS OFF"), fg, bg);
      char n0[6], n1[6];
      ug_note_name(s.songZoneLo, n0);
      ug_note_name((uint8_t)(s.songZoneLo + USEQ_SONG_PARTS - 1), n1);
      snprintf(b, sizeof(b), PSTR("ZONE %s-%s"), n0, n1);
      fg = C_BTNTXT;
      partFieldBg(PF_ZONE, fg, bg, C_BTN);
      ug_field_c(cache_, 81, 80, PT_BTN_Y, 118, 24, b, fg, bg);
      ug_field_c(cache_, 82, 200, PT_BTN_Y, 58, 24, "-", C_BTNTXT, C_BTN);
      ug_field_c(cache_, 83, 260, PT_BTN_Y, 60, 24, "+", C_BTNTXT, C_BTN);
    }

    // change a field: rows 1..255 (START / END / CONT), CONT below 1 = LOOP
    USEQ_FLASHMEM void partChange(int16_t d) {
      UseqSong& s = useqStore.song();
      if (partField_ == PF_KEYS) { s.songZoneOn = !s.songZoneOn; zonesChanged(); return; }
      if (partField_ == PF_ZONE) {
        s.songZoneLo = (uint8_t)clampi((int32_t)s.songZoneLo + d, 0, 127 - USEQ_SONG_PARTS);
        zonesChanged();
        return;
      }
      const uint8_t i = partField_ / PF_PER_ROW, k = partField_ % PF_PER_ROW;
      UseqSongPart& p = s.parts[i];
      uint8_t* v = partValue(partField_);
      const int16_t last = (int16_t)(useqStore.songLength() > 0 ? useqStore.songLength() - 1 : 0);
      if (k == PF_CONT) {
        int16_t x = *v == USEQ_NONE ? -1 : *v;
        x = (int16_t)clampi(x + d, -1, USEQ_SONG_ROWS - 1);
        *v = x < 0 ? USEQ_NONE : (uint8_t)x;
        return;
      }
      if (*v == USEQ_NONE) *v = (uint8_t)clampi(useqSel.row, 0, USEQ_SONG_ROWS - 1);   // a new part: the SONG row
      else *v = (uint8_t)clampi((int32_t)*v + d, 0, last > 0 ? last : USEQ_SONG_ROWS - 1);
      if (p.startRow == USEQ_NONE) p.startRow = p.endRow;
      if (p.endRow == USEQ_NONE || p.endRow < p.startRow) {
        if (k == PF_START) p.endRow = p.startRow; else p.startRow = p.endRow;
      }
    }

    USEQ_FLASHMEM void partEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      const int8_t d = r.turned ? (int8_t)r.dir : 0;
      if (global_edit_state) {
        if (d) partChange(d);
        if (l.turned) partChange((int8_t)l.dir * 10);
        if (r.pressed) global_edit_state = false;
        return;
      }
      // R = rows (the parts, then KEYS / ZONE below), L = the fields in a row
      if (d) {
        if (partField_ < PF_KEYS) {
          const int16_t f = (int16_t)partField_ + d * PF_PER_ROW;
          if (f >= PF_KEYS) partField_ = PF_KEYS;                 // below the last part: KEYS / ZONE
          else if (f >= 0) partField_ = (uint8_t)f;
        }
        else if (d < 0)                                          // KEYS / ZONE up: the last part's row
          partField_ = (uint8_t)((USEQ_SONG_PARTS - 1) * PF_PER_ROW + (partField_ - PF_KEYS));
      }
      if (l.turned) {
        if (partField_ < PF_KEYS) {
          const uint8_t row = partField_ / PF_PER_ROW;
          const int16_t col = clampi((int32_t)(partField_ % PF_PER_ROW) + (int8_t)l.dir, 0, PF_PER_ROW - 1);
          partField_ = (uint8_t)(row * PF_PER_ROW + col);
        }
        else partField_ = (uint8_t)clampi((int32_t)partField_ + (int8_t)l.dir, PF_KEYS, PF_COUNT - 1);
      }
      if (r.pressed) {
        if (partField_ == PF_KEYS) partChange(1);
        else global_edit_state = true;
      }
      part_ = (uint8_t)(partField_ < PF_KEYS ? partField_ / PF_PER_ROW : part_);
    }

    USEQ_FLASHMEM void partsTouch(const UseqTouch& t) {
      UseqSong& s = useqStore.song();
      if (t.y >= PT_BTN_Y) {                            // KEYS / ZONE / - / +
        if (t.x < 80) { partField_ = PF_KEYS; partChange(1); }
        else if (t.x < 200) {
          if (partField_ == PF_ZONE) global_edit_state = !global_edit_state;
          partField_ = PF_ZONE;
        }
        else partChange(t.x < 260 ? -1 : +1);
        return;
      }
      if (t.y < PT_Y) return;
      const uint8_t i = (uint8_t)((t.y - PT_Y) / PT_H);
      if (i >= USEQ_SONG_PARTS) return;
      part_ = i;
      if (t.x < PX_START || t.x >= PX_STATE) {          // number / name / state: play the part next
        if (s.parts[i].startRow == USEQ_NONE) { useq_ui_message(PSTR("SET ITS START FIRST")); return; }
        if (!s.arranger) useq_ui_message(PSTR("ARR IS OFF"));
        useqEngine.requestPart(i);
        return;
      }
      if (t.x >= PX_KEY) return;
      const uint8_t k = t.x < PX_END ? PF_START : (t.x < PX_CONT ? PF_END : PF_CONT);
      const uint8_t f = (uint8_t)(i * PF_PER_ROW + k);
      if (partField_ == f) global_edit_state = !global_edit_state;   // the selected field: edit on / off
      else { partField_ = f; global_edit_state = false; }
    }

    // ---- TAPE: the song track, its 4 layers shown as TAPE1-4 ----
    // The Live Sequencer's song track: song recordings (notes of any LIVE
    // track, kept in that track's tape segments, layer = TAPE layer) and the
    // layer mute automation recorded in that song layer. A TAPE layer plays in
    // SONG mode beside the loops; muted, its notes and its mute automation
    // stop. Tap a TAPE button (or R press): mute / unmute; -AUTO: clear its
    // mute automation; CLEAR (twice): clear it completely.
    uint8_t  tapeSel_ = 0;
    int8_t   tapeConfirm_ = -1;
    uint32_t tapeConfirmMs_ = 0;
    uint32_t tapeStatsMs_ = 0, tapeKey_ = 0;
    uint16_t tapeNotes_[USEQ_NUM_LAYERS] = { 0 }, tapeAuto_[USEQ_NUM_LAYERS] = { 0 };
    uint16_t tapeOld_[USEQ_NUM_LAYERS] = { 0 };          // song recordings of imported projects (LIVE tracks' tapes)
    // activity of TAPE1-4, as the LIVE tracks' layer cells: note-ons seen,
    // one-shot drums shown 100 ms, the last note played
    uint8_t  tOnSeen_[USEQ_NUM_LAYERS] = { 0 };
    uint32_t tShotUntil_[USEQ_NUM_LAYERS] = { 0 };
    char     tNote_[USEQ_NUM_LAYERS][6] = { { 0 } };
    // notes of TAPE n sounding now (at least 1 for a new note-on or a one-shot)
    USEQ_FLASHMEM uint8_t tapeActivity(uint8_t n) {
      bool pulse = false;
      const uint8_t on = useqEngine.tapeNoteOnCount(n);
      if (on != tOnSeen_[n]) {                           // only note-ons count
        tOnSeen_[n] = on;
        const uint8_t note = useqEngine.tapeLastNote(n);
        const uint8_t d = useq_tape_dest(n);
        if (useqEngine.tapeLastOneShot(n)) tShotUntil_[n] = millis() + 100;
        else pulse = true;
        if (d == USEQ_INS_DRUM) {                        // drums: the sound's short name
          const char* name = useq_drum_name(note);
          uint8_t k = 0;
          if (name) for (; k < 3 && name[k]; k++) tNote_[n][k] = name[k];
          tNote_[n][k] = 0;
          if (!k) ug_note_name(note, tNote_[n]);
        }
        else ug_note_name(note, tNote_[n]);
      }
      uint8_t nn = useqEngine.tapeHeld(n);
      if (!nn && (pulse || (int32_t)(tShotUntil_[n] - millis()) > 0)) nn = 1;
      return nn;
    }
    uint16_t tapeTracks_[USEQ_NUM_LAYERS] = { 0 };       // bit per LIVE track with notes
    uint32_t tapeEnd_[USEQ_NUM_LAYERS] = { 0 };          // last step with content

    USEQ_FLASHMEM void tapeStats() {
      if (tapeStatsMs_ && millis() - tapeStatsMs_ < 500) return;
      tapeStatsMs_ = millis();
      uint32_t key = useqStore.songAutoVersion() * 2654435761UL;
      for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
        if (t >= USEQ_NUM_LAYERS && t < USEQ_LIVE_FIRST) continue;   // the tapes of TAPE1-4 and of the LIVE tracks
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t p = useqStore.tapeSegment(t, sg);
          if (p != USEQ_NONE) key = key * 31 + useqStore.version(p) + p;
        }
      }
      if (key == tapeKey_) return;
      tapeKey_ = key;
      for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) { tapeNotes_[l] = tapeAuto_[l] = tapeTracks_[l] = tapeOld_[l] = 0; tapeEnd_[l] = 0; }
      for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)            // the TAPE's own tape
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t p = useqStore.tapeSegment(useq_tape_store(l), sg);
          if (p == USEQ_NONE) continue;
          const UseqNote* n = useqStore.notes(p);
          const uint16_t c = useqStore.noteCount(p);
          tapeNotes_[l] = (uint16_t)(tapeNotes_[l] + c > 65535 ? 65535 : tapeNotes_[l] + c);
          for (uint16_t i = 0; i < c; i++) {
            const uint32_t st = (uint32_t)sg * USEQ_TAPE_SEG_STEPS + n[i].step;
            if (st > tapeEnd_[l]) tapeEnd_[l] = st;
          }
        }
      for (uint8_t t = USEQ_LIVE_FIRST; t < USEQ_NUM_TRACKS; t++) {
        if (useqStore.track(t).mode != USEQ_TRACK_LIVE) continue;
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t p = useqStore.tapeSegment(t, sg);
          if (p == USEQ_NONE) continue;
          const UseqNote* n = useqStore.notes(p);
          for (uint16_t i = 0; i < useqStore.noteCount(p); i++) {
            const uint8_t l = n[i].layer();
            if (tapeOld_[l] < 65535) tapeOld_[l]++;              // not the TAPE's own notes
            tapeTracks_[l] |= (uint16_t)(1u << (t - USEQ_LIVE_FIRST));
            const uint32_t st = (uint32_t)sg * USEQ_TAPE_SEG_STEPS + n[i].step;
            if (st > tapeEnd_[l]) tapeEnd_[l] = st;
          }
        }
      }
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.songLayer >= 1 && a.songLayer <= USEQ_NUM_LAYERS) {
          const uint8_t l = (uint8_t)(a.songLayer - 1);
          if (tapeAuto_[l] < 65535) tapeAuto_[l]++;
          const uint32_t st = a.tick / USEQ_TICKS_PER_STEP;
          if (st > tapeEnd_[l]) tapeEnd_[l] = st;
        }
      }
    }

    // TAPE1-4: four linear tracks of their own (no SONG / LIVE track is used).
    // Per TAPE (column), each row its own button:
    //   TAPEn / state    tap = PLAY <-> MUTE; REC only with the REC button:
    //                    while it is armed the selected TAPE records (a tap
    //                    selects), with its own instrument
    //   NOTES n / BAR n  tap = edit the TAPE's notes
    //   MUTES n          tap = the LIVE tracks' layer mutes recorded in it
    //   INS / name       tap = its instrument in TRACK (a large button, as NOTES)
    static constexpr int16_t TP_NOTES = 37, TP_MUTES = 66, TP_INS = 80, TP_END = 108;
    USEQ_FLASHMEM void drawTape() {
      tapeStats();
      if (tapeConfirm_ >= 0 && millis() - tapeConfirmMs_ >= 3000) tapeConfirm_ = -1;
      // 4 even columns (COLS4: 77 px, 4 px gaps, the last ends at the right border)
      const bool recNow = useqRecorder.recording();
      for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {
        const int16_t x = COLS4.x(l), cw = COLS4.w(l);
        const bool sel = !hdrFocus_ && tapeSel_ == l;
        const uint8_t st = useq_tape_state(l);
        const bool has = tapeNotes_[l] || tapeAuto_[l] || tapeOld_[l];
        char n1[8], n2[12];
        snprintf(n1, sizeof(n1), PSTR("TAPE%u"), l + 1);
        uint16_t bg;
        if (st == USEQ_TAPE_REC) {
          const bool armed = useqRecorder.armed();
          strcpy(n2, !armed ? PSTR("REC OFF") : (recNow ? PSTR("RECORDING") : PSTR("REC")));
          bg = !armed ? 0x6000 : ((recNow && blink_) ? MIDDLEGREEN : RED);
        }
        else if (st == USEQ_TAPE_MUTE) { strcpy(n2, PSTR("MUTED")); bg = GREY3; }
        else if (has && tNote_[l][0]) { snprintf(n2, sizeof(n2), PSTR("PLAYS %s"), tNote_[l]); bg = TAPE_LAYER_COLOR; }
        else { strcpy(n2, has ? PSTR("PLAYS") : PSTR("EMPTY")); bg = has ? TAPE_LAYER_COLOR : GREY4; }
        const uint16_t fg = (has || sel || st == USEQ_TAPE_REC) ? COLOR_SYSTEXT : GREY2;
        // the button: TAPEn over the full width; the status line leaves 3 px
        // at its right edge for the note indicator of the LIVE tracks' layer
        // cells (a white bar from the bottom, 6 px per sounding note)
        const int16_t bw = cw - 3, BH = 17, BY = TB_Y + 17;
        ug_field_c(cache_, 10 + l * 8, x, TB_Y, cw, 17, n1, COLOR_SYSTEXT, sel ? C_CURSOR : bg);
        ug_field_c(cache_, 11 + l * 8, x, BY, bw, BH, n2, fg, bg);
        const uint8_t nn = tapeActivity(l);
        int16_t bar = (int16_t)(nn * 6);
        if (bar > BH) bar = BH;
        if (cache_.changed(52 + l, ((uint32_t)bar << 16) | bg)) {
          ug_fill(x + bw, BY, 3, BH - bar, bg);
          if (bar) ug_fill(x + bw, BY + BH - bar, 3, bar, COLOR_SYSTEXT);
        }
        char b[20];
        // NOTES: one button of two lines (the TAPE's own notes and its length)
        const uint16_t nfg = tapeNotes_[l] ? COLOR_SYSTEXT : GREY1;
        snprintf(b, sizeof(b), PSTR("NOTES %u"), tapeNotes_[l]);
        ug_field_c(cache_, 12 + l * 8, x, TB_Y + TP_NOTES, cw, 14, b, nfg, DX_DARKCYAN);
        if (tapeNotes_[l]) snprintf(b, sizeof(b), PSTR("BAR %lu"), (unsigned long)(tapeEnd_[l] / 16 + 1));
        else strcpy(b, PSTR("EDIT"));
        ug_field_c(cache_, 13 + l * 8, x, TB_Y + TP_NOTES + 14, cw, 13, b, nfg, DX_DARKCYAN);
        // MUTES: a grey button of its own
        snprintf(b, sizeof(b), PSTR("MUTES %u"), tapeAuto_[l]);
        ug_field_c(cache_, 14 + l * 8, x, TB_Y + TP_MUTES + 1, cw, 12, b, tapeAuto_[l] ? COLOR_SYSTEXT : C_BTNTXT, C_BTN);
        // INS: the instrument, a large button of two lines (as NOTES)
        char ins[24];
        useq_dest_name(useq_tape_dest(l), ins);
        ins[12] = 0;                                      // fits the column
        ug_field_c(cache_, 15 + l * 8, x, TB_Y + TP_INS + 1, cw, 14, PSTR("INS"), COLOR_SYSTEXT, DX_DARKCYAN);
        ug_field_c(cache_, 16 + l * 8, x, TB_Y + TP_INS + 15, cw, TP_END - TP_INS - 15, ins, COLOR_SYSTEXT, DX_DARKCYAN);
      }
      ug_field(cache_, 50, 0, TB_Y + TP_END + 4, W, 12,
        useqRecorder.armed() ? PSTR("REC: THE SELECTED TAPE RECORDS") : PSTR("TAP TAPE: PLAY / MUTE   REC: REC BUTTON"),
        2, 2, GREY2, COLOR_BACKGROUND);
      ug_field(cache_, 51, 0, TB_Y + TP_END + 18, W, 12,
        tapeConfirm_ >= 0 ? PSTR("CLEAR: PRESS AGAIN") : PSTR("NOTES: EDIT  MUTES: LIVE LAYERS  INS: SOUND"), 2, 2,
        tapeConfirm_ >= 0 ? RED : GREY2, COLOR_BACKGROUND);
    }

    // a TAPE button: PLAY <-> MUTE (REC is only set by the REC button)
    USEQ_FLASHMEM void toggleTapeMute(uint8_t l) {
      const uint8_t st = useq_tape_state(l);
      if (st == USEQ_TAPE_REC) { useq_ui_message(PSTR("RECORDING: REC BUTTON")); return; }
      const uint8_t next = st == USEQ_TAPE_MUTE ? USEQ_TAPE_PLAY : USEQ_TAPE_MUTE;
      useq_tape_set_state(l, next);
      char m[24];
      snprintf(m, sizeof(m), PSTR("TAPE%u: %s"), l + 1, next == USEQ_TAPE_MUTE ? PSTR("MUTED") : PSTR("PLAYS"));
      useq_ui_message(m);
      tapeStatsMs_ = 0;
      dirty = true;
    }

    // REC armed with LIVE / SONG (TAPE) open: the selected TAPE is the one in
    // REC (it moves with the selection); REC off is handled in useq_loop()
    USEQ_FLASHMEM void tapeRecFollow() {
      if (sub_ != SUB_TAPE || useqStore.song().gridMode || !useqRecorder.armed()) return;
      if (useqStore.song().tapeRec == tapeSel_) return;
      useq_tape_set_state(tapeSel_, USEQ_TAPE_REC);
      tapeStatsMs_ = 0;
      dirty = true;
    }

    USEQ_FLASHMEM void tapeTouch(const UseqTouch& t) {
      const uint8_t l = COLS4.index(t.x);                         // a touch in a gap: its neighbour
      if (l >= USEQ_NUM_LAYERS || t.y >= TB_Y + TP_END) return;
      tapeSel_ = l;
      const int16_t y = (int16_t)(t.y - TB_Y);
      if (y < 36) {                                              // the TAPE button
        if (useqRecorder.armed()) { tapeRecFollow(); dirty = true; return; }   // REC armed: select it (it records)
        toggleTapeMute(l);                                       // else PLAY <-> MUTE
        return;
      }
      if (y >= TP_NOTES && y < TP_MUTES) { useq_open_tape_track(l); return; }   // the TAPE's own notes
      if (y >= TP_MUTES && y < TP_INS) { useq_open_song_tape(l); return; }      // the LIVE tracks' layer mutes
      if (y >= TP_INS && y < TP_END) {                            // its instrument: the TAPE in TRACK
        useq_track_view_select_tape(l);
        useq_ui_goto_tab(USEQ_TAB_TRACK);
        return;
      }
    }

    // notes too (all): the layer's notes in every LIVE track's tape, and its mutes
    USEQ_FLASHMEM void tapeClear(uint8_t l, bool notes) {
      useqStore.clearSongTapeLayer(l, notes);                 // mutes, older recordings in the LIVE tracks
      if (notes) useqStore.clearTape(useq_tape_store(l));      // the TAPE's own notes
      char m[20];
      snprintf(m, sizeof(m), notes ? PSTR("TAPE%u CLEARED") : PSTR("TAPE%u MUTES CLEARED"), l + 1);
      useq_ui_message(m);
      tapeStatsMs_ = 0;
      dirty = true;
    }

    // ---- SONG / GRID: the Live Sequencer's song grid editor ----
    // Rows of gridBars bars (the loop length); per LIVE track (columns 1-12)
    // the layers that play in that row: digits 1-4 (bright = plays, grey =
    // off; only layers with notes are shown). Tap a cell / turn R (L = rows)
    // to select; the buttons below work on the selected cell / row, as in the
    // old grid editor; SHIFT gives the block / row functions.
    // 12 cells of 25 px from x 19: the frame of the last cell ends at the right border (319)
    static constexpr int16_t GD_Y = BODY_Y + 9, GD_X = 19, GD_CW = 25, GD_CH = 22;
    static_assert(GD_X + USEQ_LIVE_TRACKS * GD_CW == W - 1, "grid ends at the right border");
    static constexpr uint8_t GD_ROWS = 4;
    static constexpr int16_t GB_Y1 = GD_Y + GD_ROWS * GD_CH + 2, GB_Y2 = GB_Y1 + 34, GB_H = 32;
    uint8_t  gRow_ = 0, gTrk_ = 0, gTop_ = 0;
    bool     gShift_ = false, gDirty_ = true;
    int16_t  gShownRow_ = -2;
    uint16_t gCellBg_[GD_ROWS][USEQ_LIVE_TRACKS];   // background drawn in each visible cell
    bool     gBgValid_ = false;
    int8_t   gConfirm_ = -1;               // button waiting for its second press
    uint32_t gConfirmMs_ = 0;

    // the 2 x 6 buttons below: the 6 columns of LIVE TRK / MTX (COLS6)
    USEQ_FLASHMEM int16_t gbX(uint8_t i) const { return COLS6.x(i); }
    USEQ_FLASHMEM int16_t gbW(uint8_t i) const { return COLS6.w(i); }
    USEQ_FLASHMEM uint8_t& cell(uint8_t row, uint8_t trk) { return useqStore.song().grid[row][trk]; }
    USEQ_FLASHMEM uint8_t content(uint8_t trk) { return layerContent((uint8_t)(USEQ_LIVE_FIRST + trk)); }
    USEQ_FLASHMEM void gridEdited() { useqEngine.gridChanged(); gDirty_ = true; dirty = true; }

    USEQ_FLASHMEM void gButton(uint8_t i, int16_t y, const char* l1, const char* l2, uint16_t fg, uint16_t bg) {
      const uint16_t ci = (uint16_t)(260 + i * 2);
      ug_field_c(cache_, ci, gbX(i % 6), y, gbW(i % 6), GB_H / 2, l1, fg, bg);
      ug_field_c(cache_, ci + 1, gbX(i % 6), y + GB_H / 2, gbW(i % 6), GB_H - GB_H / 2, l2, fg, bg);
    }

    USEQ_FLASHMEM void drawGrid(bool full) {
      if (gConfirm_ >= 0 && millis() - gConfirmMs_ > 2000) { gConfirm_ = -1; gDirty_ = true; }
      if (!full && !gDirty_) return;
      if (full) gBgValid_ = false;
      gDirty_ = false;
      const UseqSong& s = useqStore.song();
      const int16_t play = useqEngine.gridRowNow();
      gShownRow_ = play;
      if (gRow_ < gTop_) gTop_ = gRow_;
      if (gRow_ >= gTop_ + GD_ROWS) gTop_ = (uint8_t)(gRow_ - GD_ROWS + 1);
      char b[8];
      for (uint8_t t = 0; t < USEQ_LIVE_TRACKS; t++) {               // track numbers
        snprintf(b, sizeof(b), PSTR("%u"), t + 1);
        ug_field_c(cache_, 10 + t, GD_X + t * GD_CW, BODY_Y, GD_CW, 9, b, t == gTrk_ ? COLOR_SYSTEXT : GREY2, COLOR_BACKGROUND);
      }
      for (uint8_t r = 0; r < GD_ROWS; r++) {
        const uint8_t row = (uint8_t)(gTop_ + r);
        const int16_t y = GD_Y + r * GD_CH;
        snprintf(b, sizeof(b), PSTR("%02u"), row + 1);
        const bool inLoop = row >= s.gridStart && row <= s.gridEnd;   // the rows that play (START..END)
        const uint16_t lc = row == play ? RED : (inLoop ? DX_DARKCYAN : COLOR_SYSTEXT);
        ug_field(cache_, 30 + r, 0, y, GD_X - 1, GD_CH, b, 2, 7, lc, COLOR_BACKGROUND);
        const uint16_t cbg = inLoop ? DX_DARKCYAN : COLOR_BACKGROUND;
        for (uint8_t t = 0; t < USEQ_LIVE_TRACKS; t++) {
          const int16_t x = GD_X + t * GD_CW;
          const uint8_t bits = s.grid[row][t], has = content(t);
          // grey frames first; the playing cells and the cursor are framed
          // after all cells (a neighbour's frame shares their edges)
          ug_frame(x, y, GD_CW + 1, GD_CH + 1, GREY3);
          if (!gBgValid_ || gCellBg_[r][t] != cbg) {             // background changed: fill, digits again
            ug_fill(x + 1, y + 1, GD_CW - 1, GD_CH - 1, cbg);
            gCellBg_[r][t] = cbg;
            for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) cache_.forget((uint16_t)(60 + (r * USEQ_LIVE_TRACKS + t) * 4 + l));
          }
          for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {
            char d[2] = { 0, 0 };
            if ((has >> l) & 1) d[0] = (char)('1' + l);
            const bool on = (bits >> l) & 1;
            ug_field(cache_, (uint16_t)(60 + (r * USEQ_LIVE_TRACKS + t) * 4 + l),
              x + 3 + (l & 1) * 11, y + 2 + (l >> 1) * 10, 9, 9, d, 2, 1, on ? COLOR_SYSTEXT : GREY3, cbg);
          }
        }
      }
      for (uint8_t r = 0; r < GD_ROWS; r++) {                        // playing row: green frames
        const uint8_t row = (uint8_t)(gTop_ + r);
        if (row != play) continue;
        for (uint8_t t = 0; t < USEQ_LIVE_TRACKS; t++)
          if (s.grid[row][t] & content(t)) ug_frame(GD_X + t * GD_CW, GD_Y + r * GD_CH, GD_CW + 1, GD_CH + 1, GREEN);
      }
      if (gRow_ >= gTop_ && gRow_ < gTop_ + GD_ROWS)                  // the cursor: red, on top
        ug_frame(GD_X + gTrk_ * GD_CW, GD_Y + (gRow_ - gTop_) * GD_CH, GD_CW + 1, GD_CH + 1, RED);
      gBgValid_ = true;
      // buttons, row 1 (SHIFT: block / row functions)
      const uint8_t c = cell(gRow_, gTrk_), has = content(gTrk_);
      auto conf = [&](uint8_t i) { return gConfirm_ == (int8_t)i; };
      if (!gShift_) {
        gButton(0, GB_Y1, c ? PSTR("CLEAR") : PSTR("FILL"), PSTR("CELL"), COLOR_SYSTEXT, c ? RED : C_BTN);
        gButton(1, GB_Y1, PSTR("FROM"), PSTR("ABOVE"), gRow_ ? C_BTNTXT : GREY2, C_BTN);
        gButton(2, GB_Y1, PSTR("INSERT"), PSTR("ROW"), C_BTNTXT, C_BTN);
        gButton(3, GB_Y1, conf(3) ? PSTR("SURE?") : PSTR("REMOVE"), PSTR("ROW"), COLOR_SYSTEXT, RED);
        snprintf(b, sizeof(b), PSTR("%02u"), s.gridStart + 1);
        gButton(4, GB_Y1, PSTR("START"), b, C_BTNTXT, C_BTN);
        snprintf(b, sizeof(b), PSTR("%02u"), s.gridEnd + 1);
        gButton(5, GB_Y1, s.gridLoop ? PSTR("LOOP") : PSTR("END"), b, C_BTNTXT, C_BTN);
      }
      else {
        gButton(0, GB_Y1, PSTR("COPY"), PSTR("BLOCK"), C_BTNTXT, C_BTN);
        gButton(1, GB_Y1, conf(1) ? PSTR("SURE?") : PSTR("CLEAR"), PSTR("BLOCK"), COLOR_SYSTEXT, RED);
        gButton(2, GB_Y1, conf(2) ? PSTR("SURE?") : PSTR("CLEAR"), PSTR("ROW"), COLOR_SYSTEXT, RED);
        gButton(3, GB_Y1, conf(3) ? PSTR("SURE?") : PSTR("FROM"), PSTR("MUTES"), C_BTNTXT, C_BTN);
        gButton(4, GB_Y1, conf(4) ? PSTR("SURE?") : PSTR("TO"), PSTR("MUTES"), C_BTNTXT, C_BTN);
        if (s.gridBars) snprintf(b, sizeof(b), PSTR("%u"), s.gridBars); else strcpy(b, PSTR("AUTO"));
        gButton(5, GB_Y1, PSTR("BARS"), b, C_BTNTXT, C_BTN);
      }
      // row 2: layers, SHIFT, PLAY
      for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {
        snprintf(b, sizeof(b), PSTR("%u"), l + 1);
        const bool avail = (has >> l) & 1, on = (c >> l) & 1;
        gButton((uint8_t)(6 + l), GB_Y2, PSTR("LAYER"), b, avail ? (on ? COLOR_SYSTEXT : C_BTNTXT) : GREY2,
          avail ? (on ? C_PLAY : C_BTN) : GREY4);
      }
      gButton(10, GB_Y2, PSTR("SHIFT"), "", gShift_ ? COLOR_SYSTEXT : C_BTNTXT, gShift_ ? C_CURSOR : C_BTN);
      const bool run = useq_running();
      gButton(11, GB_Y2, PSTR("PLAY"), run ? PSTR("STOP") : PSTR("START"), COLOR_SYSTEXT, run ? RED : C_BTN);
    }

    USEQ_FLASHMEM bool gConfirmed(uint8_t i) {           // a second press within 2 s
      if (gConfirm_ == (int8_t)i && millis() - gConfirmMs_ <= 2000) { gConfirm_ = -1; return true; }
      gConfirm_ = (int8_t)i;
      gConfirmMs_ = millis();
      gDirty_ = true;
      return false;
    }

    USEQ_FLASHMEM void gridButton(uint8_t i) {
      UseqSong& s = useqStore.song();
      if (i != gConfirm_) gConfirm_ = -1;
      const uint8_t has = content(gTrk_);
      if (i >= 6 && i < 10) {                              // LAYER 1-4
        const uint8_t l = (uint8_t)(i - 6);
        if ((has >> l) & 1) { cell(gRow_, gTrk_) ^= (uint8_t)(1 << l); gridEdited(); }
        return;
      }
      if (i == 10) { gShift_ = !gShift_; gConfirm_ = -1; gDirty_ = true; dirty = true; return; }
      if (i == 11) {
        if (useq_running()) useq_stop();
        else useq_start(0);
        gDirty_ = true;
        return;
      }
      if (!gShift_) {
        switch (i) {
        case 0: cell(gRow_, gTrk_) = cell(gRow_, gTrk_) ? 0 : (uint8_t)(has ? has : 0x0F); break;   // FILL / CLEAR CELL
        case 1: if (gRow_) cell(gRow_, gTrk_) = cell(gRow_ - 1, gTrk_); break;                   // FROM ABOVE
        case 2:                                                                                   // INSERT ROW
          memmove(s.grid[gRow_ + 1], s.grid[gRow_], (size_t)(USEQ_GRID_ROWS - 1 - gRow_) * USEQ_LIVE_TRACKS);
          memset(s.grid[gRow_], 0, USEQ_LIVE_TRACKS);
          if (s.gridEnd >= gRow_ && s.gridEnd < USEQ_GRID_ROWS - 1) s.gridEnd++;
          break;
        case 3:                                                                                   // REMOVE ROW
          if (!gConfirmed(3)) { dirty = true; return; }
          memmove(s.grid[gRow_], s.grid[gRow_ + 1], (size_t)(USEQ_GRID_ROWS - 1 - gRow_) * USEQ_LIVE_TRACKS);
          memset(s.grid[USEQ_GRID_ROWS - 1], 0, USEQ_LIVE_TRACKS);
          if (s.gridEnd > gRow_ && s.gridEnd > s.gridStart) s.gridEnd--;
          break;
        case 4: s.gridStart = gRow_; if (s.gridEnd < gRow_) s.gridEnd = gRow_; break;              // START
        case 5:                                                                                   // END / LOOP
          if (s.gridEnd != gRow_) { s.gridEnd = gRow_; if (s.gridStart > gRow_) s.gridStart = gRow_; }
          else s.gridLoop = !s.gridLoop;
          break;
        default: break;
        }
        gridEdited();
        return;
      }
      switch (i) {                                         // SHIFT
      case 0: {                                            // COPY BLOCK: START..END to the selected row
        const uint8_t n = (uint8_t)(s.gridEnd - s.gridStart + 1);
        if (gRow_ + n > USEQ_GRID_ROWS || (gRow_ <= s.gridEnd && gRow_ + n > s.gridStart)) { useq_ui_message(PSTR("NO ROOM HERE")); return; }
        memmove(s.grid[gRow_], s.grid[s.gridStart], (size_t)n * USEQ_LIVE_TRACKS);
        useq_ui_message(PSTR("BLOCK COPIED"));
        break;
      }
      case 1:                                              // CLEAR BLOCK
        if (!gConfirmed(1)) { dirty = true; return; }
        for (uint8_t r = s.gridStart; r <= s.gridEnd; r++) memset(s.grid[r], 0, USEQ_LIVE_TRACKS);
        break;
      case 2:                                              // CLEAR ROW
        if (!gConfirmed(2)) { dirty = true; return; }
        memset(s.grid[gRow_], 0, USEQ_LIVE_TRACKS);
        break;
      case 3:                                              // FROM MUTES: the row = the layers playing now
        if (!gConfirmed(3)) { dirty = true; return; }
        for (uint8_t t = 0; t < USEQ_LIVE_TRACKS; t++)
          s.grid[gRow_][t] = (uint8_t)(content(t) & ~useqStore.track((uint8_t)(USEQ_LIVE_FIRST + t)).layerMute & 0x0F);
        break;
      case 4:                                              // TO MUTES: the LIVE tracks' layer mutes = the row
        if (!gConfirmed(4)) { dirty = true; return; }
        for (uint8_t t = 0; t < USEQ_LIVE_TRACKS; t++)
          useqStore.track((uint8_t)(USEQ_LIVE_FIRST + t)).layerMute = (uint8_t)(~s.grid[gRow_][t] & 0x0F);
        break;
      case 5: s.gridBars = (uint8_t)(s.gridBars == 0 ? 1 : (s.gridBars >= 8 ? 0 : s.gridBars * 2)); break;   // BARS AUTO 1 2 4 8
      default: break;
      }
      gridEdited();
    }

    USEQ_FLASHMEM void gridEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      // as the SONG tab: R = rows (up / down), L = tracks (left / right)
      if (r.turned) { gRow_ = (uint8_t)clampi((int32_t)gRow_ + (int8_t)r.dir, 0, USEQ_GRID_ROWS - 1); gDirty_ = true; }
      if (l.turned) { gTrk_ = (uint8_t)clampi((int32_t)gTrk_ + (int8_t)l.dir, 0, USEQ_LIVE_TRACKS - 1); gDirty_ = true; }
      if (r.pressed) gridButton(0);                        // FILL / CLEAR CELL
    }

    USEQ_FLASHMEM void gridTouch(const UseqTouch& t) {
      if (t.y >= GD_Y && t.y < GD_Y + GD_ROWS * GD_CH && t.x >= GD_X) {
        const uint8_t tr = (uint8_t)((t.x - GD_X) / GD_CW);
        if (tr < USEQ_LIVE_TRACKS) { gTrk_ = tr; gRow_ = (uint8_t)(gTop_ + (t.y - GD_Y) / GD_CH); gDirty_ = true; }
        return;
      }
      if (t.y >= GD_Y + GD_ROWS * GD_CH && t.y < GB_Y1) return;
      if (t.y >= GB_Y1) {
        const uint8_t col = COLS6.index(t.x);
        gridButton((uint8_t)((t.y >= GB_Y2 ? 6 : 0) + col));
      }
    }

    // ---- KEYS: the firmware's virtual keyboard, complete ----
    // Drawn with all its parts (octave and instrument buttons, name, keys or
    // drum pads). It follows the selected track: its instrument is the
    // track's (pads for drums, keys otherwise) and its notes go through
    // useq_midi_input() to the track, played and recorded like a MIDI
    // keyboard. Selecting another track follows again. When the user picks
    // another instrument with the keyboard's own buttons, it plays that
    // instrument directly (not recorded) until the track changes or KEYS is
    // left. Its setting is restored when leaving KEYS.
    int16_t savedVkIns_ = -1;
    uint8_t keysTrack_ = 0xFF;          // the track the keyboard follows
    // the keyboard's own instrument for the track; plain-note modes only (the
    // MultiSamplePlayer and CV modes send special notes). 0xFF: none fits -> keys
    // with our own name over the keyboard's name area.
    USEQ_FLASHMEM static uint8_t vkFor(uint8_t dest) {
      switch (dest) {
      case USEQ_INS_DRUM: return VK_DRUMS;
      case USEQ_INS_DX1: return VK_DEXED0;
      case USEQ_INS_DX2: return VK_DEXED1;
      case USEQ_INS_DX3: return VK_DEXED2;
      case USEQ_INS_DX4: return VK_DEXED3;
      case USEQ_INS_EPIANO: return VK_EPIANO;
      case USEQ_INS_MSYNTH1: return VK_MICROSYNTH0;
      case USEQ_INS_MSYNTH2: return VK_MICROSYNTH1;
      case USEQ_INS_BRAIDS: return VK_BRAIDS;
      case USEQ_INS_GRANULAR: return VK_GRANULAR;
      case USEQ_INS_TRIO: return VK_TRIO;
      case USEQ_INS_TRIO2: return VK_TRIO2;
      case USEQ_INS_ANALOG: return VK_ANALOG;
      case USEQ_INS_ANALOG2: return VK_ANALOG2;
      case USEQ_INS_SYNTHDRUMS: return VK_SYNTHDRUMS;
      default: return 0xFF;
      }
    }
    USEQ_FLASHMEM uint8_t vkInstrumentFor(uint8_t t) const {
      const uint8_t v = vkFor(useq_track_dest(useqStore.track(t)));
      return v == 0xFF ? (uint8_t)VK_DEXED0 : v;
    }
    USEQ_FLASHMEM void drawOwnKeyboardName() {          // where the keyboard prints its instrument name
      const uint8_t d = useq_track_dest(useqStore.track(useqSel.track));
      if (vkFor(d) != 0xFF || ts.virtual_keyboard_instrument != VK_DEXED0) return;   // only the fallback
      char n[10];
      useq_dest_name(d, n);
      ug_fill(18 * CW, 16 * CH, 7 * 12, 16, COLOR_BACKGROUND);
      ug_text2(18 * CW, 16 * CH, n, COLOR_SYSTEXT, COLOR_BACKGROUND);
    }
    // the keyboard takes the selected track's instrument and follows it
    USEQ_FLASHMEM void keysFollowTrack() {
      keysTrack_ = useqSel.track;
      ts.virtual_keyboard_instrument = vkInstrumentFor(useqSel.track);
      useq_input_set_keyboard_override(false);
      keysDirty_ = true;
    }
    USEQ_FLASHMEM void drawKeys(bool full) {
      if (savedVkIns_ < 0) {                                       // entering KEYS
        savedVkIns_ = ts.virtual_keyboard_instrument;
        keysFollowTrack();
        full = true;
      }
      else if (useqSel.track != keysTrack_) {                      // another track: follow it
        handleTouchVirtualKeyboard();                             // release keys of the old one
        keysFollowTrack();
        full = true;
      }
      if (!full && !keysDirty_) return;
      keysDirty_ = false;
      ts.previous_virtual_keyboard_display_mode = 99;            // everything, also after a mode change
      drawVirtualKeyboard(VK_DRAW_ALL);
      drawOwnKeyboardName();
    }
    USEQ_FLASHMEM void keysTouch() {
      const uint8_t before = ts.virtual_keyboard_instrument;
      handleTouchVirtualKeyboard();
      if (ts.virtual_keyboard_instrument != before) {             // its instrument buttons: redraw all
        // back on the track's instrument: follow the track again, else
        // the keyboard plays the chosen instrument on its own
        useq_input_set_keyboard_override(ts.virtual_keyboard_instrument != vkInstrumentFor(useqSel.track));
        keysDirty_ = true;
        dirty = true;
      }
    }
    USEQ_FLASHMEM void keyOff() {                                 // leaving KEYS
      if (savedVkIns_ >= 0) {
        handleTouchVirtualKeyboard();                             // no finger: releases held keys
        ts.virtual_keyboard_instrument = (uint8_t)savedVkIns_;
        savedVkIns_ = -1;
        keysTrack_ = 0xFF;
        useq_input_set_keyboard_override(false);
      }
    }
    bool keysDirty_ = false;
  };

  UseqLiveView s_live;

}  // namespace

USEQ_FLASHMEM UseqView* useq_live_view() { return &s_live; }
USEQ_FLASHMEM bool useq_live_routes_input() { return s_live.routesInput(); }
USEQ_FLASHMEM uint8_t useq_live_mode() { return s_live.sub(); }
USEQ_FLASHMEM void useq_live_select_mode(uint8_t mode, bool shown) { s_live.selectSub(mode, shown); }
