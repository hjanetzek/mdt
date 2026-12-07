// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui_tape.cpp : song track editor (TAPE1-4), in the PATT tab
//
//  The song track: each LIVE track keeps its song recordings in its tape
//  segments (layer = TAPE1-4), and the layer mute automation of the song
//  (recorded in a TAPE layer) belongs to it too. This editor shows one LIVE
//  track (L1-L12) over the whole song, 1 to 64 bars at a time:
//    y  48..70   header   L1-12 | zoom 1-64 bars | TAPE layer | play | follow | back
//    y  72..80   ruler    bar numbers, playhead
//    y  82..171  notes    10 pitch rows, keys left, UP / DN right (octave)
//    y 173..206  mutes    the track's loop layers 1-4 over time: grey = plays,
//                         dark = muted, marks: red = mute, green = unmute
//    y 208..214  overview the whole song, the visible window, tap = jump
//    y 216..238  TAPE1-4 / ALL layer bar, or the edit row of a selection
//  Notes: L = time, R = pitch, press R = set / select. A selected note:
//  R = pitch, L = time, edit row DEL < > LEN- LEN+ VEL- VEL+ OK.
//  Mutes: tap a layer row = select the mark there, or set a new one (it
//  switches the layer at that beat); a selected mark: edit row DEL < >
//  LAY- LAY+ M/U TAPE OK.
//
//  TAPE mode (useq_open_tape_track, from NOTES on the LIVE / SONG page):
//  the notes of one of TAPE1-4, its own tape (no LIVE track). The header's
//  first button and the bottom bar switch between TAPE1-4; there is no mute
//  lane (the mutes belong to the LIVE tracks: MUTES on the LIVE / SONG page).
// ============================================================================
#include "config.h"
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_record.h"
#include <stdio.h>

void useq_toggle_play(void);
void useq_track_view_select_tape(uint8_t layer);   // unified_seq_ui_views.cpp

namespace {

  using namespace UseqLayout;

  constexpr uint16_t C_CURSOR = DX_DARKCYAN, C_BTN = GREY3, C_BTNTXT = GREY1;
  const uint16_t kLayerColor[USEQ_NUM_LAYERS] = { COLOR_ARP, COLOR_CHORDS, COLOR_DRUMS, COLOR_PITCHSMP };   // Live Sequencer
  constexpr int16_t HDR_Y = CONTENT_Y;
  // n buttons with 2 px gaps over the full width: spread over W + 2, so all
  // have the same width +-1 px and the last ends at the right border (319)
  USEQ_FLASHMEM inline int16_t spreadX(uint8_t i, uint8_t n) { return (int16_t)((int32_t)i * (W + 2) / n); }
  USEQ_FLASHMEM inline int16_t spreadW(uint8_t i, uint8_t n) { return (int16_t)(spreadX((uint8_t)(i + 1), n) - spreadX(i, n) - 2); }
  // the button at x (a touch in a gap counts for the button left of it)
  USEQ_FLASHMEM inline uint8_t spreadHit(int16_t x, uint8_t n) { return spreadIndex(x, n, 2); }
  // layer bar: TAPE1-4 (62 px, 2 px gaps) and ALL after a 4 px gap, ending at 319 (as in PATT)
  USEQ_FLASHMEM inline int16_t lbX(uint8_t i) { return (int16_t)(i * 64 + (i >= 4 ? 2 : 0)); }
  constexpr uint8_t HDR_N = 6, EDIT_N = 8;
  constexpr int16_t RUL_Y = CONTENT_Y + 24, RUL_H = 9;
  constexpr int16_t NX = 16, SCR_W = 24, NW = W - NX - SCR_W;          // note area 280 px wide
  constexpr int16_t NY = RUL_Y + 10, ROWS = 10, RH = 9, NH = ROWS * RH;
  constexpr int16_t LANE_Y = NY + NH + 2, LROW_H = 8, LANE_H = 4 * LROW_H + 2;   // 4 loop layers
  constexpr int16_t OV_Y = LANE_Y + LANE_H + 2, OV_H = 6;
  constexpr int16_t BAR_Y = 216;
  constexpr uint32_t SEG_STEPS = USEQ_TAPE_SEG_STEPS;
  constexpr uint32_t MAX_STEPS = (uint32_t)USEQ_TAPE_SEGMENTS * USEQ_TAPE_SEG_STEPS;
  const uint16_t kZoomBars[] = { 1, 2, 4, 8, 16, 32, 64 };          // bars on screen (zoom)
  constexpr uint8_t ZOOMS = sizeof(kZoomBars) / sizeof(kZoomBars[0]);

  USEQ_FLASHMEM int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

  class UseqTapeView : public UseqView {
  public:

    const char* label() const override { return PSTR("PATT"); }

    USEQ_FLASHMEM void setTape(int8_t tape) { tape_ = tape < USEQ_NUM_LAYERS ? tape : (int8_t)-1; }
    USEQ_FLASHMEM void enter() override {
      hdrFocus_ = false; sel_ = false; autoSel_ = -1;
      if (tape_ >= 0) { layer_ = newLayer_ = (uint8_t)tape_; mutes_ = false; all_ = false; }
      if (!useq_is_live_track(useqSel.track)) useqSel.track = USEQ_LIVE_FIRST;
      autoRange(); full_ = true; dirty = true;
    }
    USEQ_FLASHMEM void setLayer(uint8_t l) { layer_ = l < USEQ_NUM_LAYERS ? l : (uint8_t)USEQ_NUM_LAYERS; if (l < USEQ_NUM_LAYERS) newLayer_ = l; }
    USEQ_FLASHMEM bool backToMenu() override {
      if (sel_) { sel_ = false; global_edit_state = false; dNotes_ = true; full_ = true; dirty = true; return true; }
      if (autoSel_ >= 0) { autoSel_ = -1; global_edit_state = false; dLane_ = true; full_ = true; dirty = true; return true; }
      if (!hdrFocus_) { hdrFocus_ = true;                            full_ = true; dirty = true; return true; }
      return false;
    }
    USEQ_FLASHMEM void draw(bool full) override {
      if (full || full_) {
        ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
        cache_.clear();
        full_ = false;
        dNotes_ = dRuler_ = dLane_ = true;
        rStart_ = oStart_ = 0xFFFFFFFFUL;              // ruler and overview: all again
        bitsKey_ = 0;
      }
      drawHeader();
      if (dRuler_) { dRuler_ = false; drawRuler(); drawOverview(); }
      if (all_) {                                   // ALL tracks: the mutes of the 12 tracks
        if (dNotes_ || dLane_) { dNotes_ = dLane_ = false; drawAllMutes(); }
      }
      else {
        if (dNotes_) { dNotes_ = false; drawNotes(); }
        if (dLane_) { dLane_ = false; if (tape_ >= 0) drawTapeInfo(); else drawLane(); }
      }
      if (!all_) drawScroll();
      drawBottom();
    }

    // global_edit_state is the one edit flag the gamepad / Anbernic input
    // looks at: a selected note or automation entry is "editing"
    USEQ_FLASHMEM void syncEditState() {
      if (hdrFocus_) return;
      const bool e = sel_ || autoSel_ >= 0;
      if (global_edit_state != e) global_edit_state = e;
    }
    USEQ_FLASHMEM void leave() override {
      if (sel_ || autoSel_ >= 0) global_edit_state = false;
      sel_ = false; autoSel_ = -1;
      if (tape_ >= 0) useq_track_view_select_tape((uint8_t)tape_);   // TRACK shows this TAPE
      tape_ = -1;                                      // next time: as opened
      useq_song_tape_closed();                         // the PATT tab is the pattern editor again
    }

    USEQ_FLASHMEM void periodic() override {
      syncEditState();
      if (!useqEngine.isRunning()) { if (play_ >= 0) { play_ = -1; dRuler_ = true; dirty = true; } return; }
      uint8_t sg, st, tk;
      if (!useqEngine.tapePosition(track(), sg, st, tk)) return;
      const int32_t p = (int32_t)sg * SEG_STEPS + st;
      if (p == play_) return;
      play_ = p;
      dRuler_ = true;
      if (follow_ && (p < (int32_t)start_ || p >= (int32_t)(start_ + vis()))) {   // page along
        start_ = (uint32_t)(p / vis()) * vis();
        dNotes_ = dLane_ = true;
      }
      dirty = true;
    }

    // ---------------------------------------------------------------- encoders
    USEQ_FLASHMEM UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) override {
      const UseqEncResult res = encoderImpl(r, l);
      syncEditState();
      return res;
    }
    // MAM OLEDs / LED ring: a selected note's pitch (edit), else the cursor
    USEQ_FLASHMEM bool hwInfo(UseqHwInfo& h) override {
      h.ring = false;
      char nb[6];
      if (tape_ >= 0) snprintf(h.l1, sizeof h.l1, PSTR("TAPE %u"), (unsigned)(tape_ + 1));
      else snprintf(h.l1, sizeof h.l1, PSTR("TRACK L%u"), (unsigned)(useqSel.track - USEQ_LIVE_FIRST + 1));
      if (hdrFocus_) { strcpy(h.l2, PSTR("HEADER")); return true; }
      if (all_) { snprintf(h.l2, sizeof h.l2, PSTR("TRACK L%u"), (unsigned)(allSel_ + 1)); return true; }
      if (sel_) {
        strcpy(h.l1, PSTR("NOTE"));
        ug_note_name(selNote_.note, nb);
        strlcpy(h.l2, nb, sizeof h.l2);
        h.ring = true; h.v = selNote_.note; h.lo = 0; h.hi = 127;
        return true;
      }
      if (mutes_) { snprintf(h.l2, sizeof h.l2, PSTR("MUTE L%u"), (unsigned)(laneRow_ + 1)); return true; }
      ug_note_name(curPitch_, nb);
      snprintf(h.l2, sizeof h.l2, PSTR("%s S%lu"), nb, (unsigned long)(curStep_ + 1));
      return true;
    }

    USEQ_FLASHMEM UseqEncResult encoderImpl(const EncoderEvents& r, const EncoderEvents& l) {
      const int8_t d = r.turned ? (int8_t)r.dir : 0;
      if (hdrFocus_) {
        if (l.turned) hbtn_ = (uint8_t)clampi(hbtn_ + (int8_t)l.dir, 0, 5);
        if (r.pressed) headerPress(hbtn_);
        if (d > 0) hdrFocus_ = false;
        dirty = true;
        return USEQ_ENC_DONE;
      }
      if (all_) {                                       // ALL: L = time, R = track row, press = open it
        if (l.turned) {
          curStep_ = (uint32_t)clampi((int32_t)curStep_ + (int8_t)l.dir * stepUnit(), 0, MAX_STEPS - 1);
          if (curStep_ < start_ || curStep_ >= start_ + vis()) { start_ = (curStep_ / vis()) * vis(); dRuler_ = dNotes_ = true; }
        }
        if (d) { allSel_ = (uint8_t)clampi((int32_t)allSel_ + d, 0, USEQ_LIVE_TRACKS - 1); dNotes_ = true; }
        if (r.pressed) { useqSel.track = (uint8_t)(USEQ_LIVE_FIRST + allSel_); all_ = false; full_ = true; }
        dirty = true;
        return USEQ_ENC_DONE;
      }
      if (autoSel_ >= 0) {                              // a selected mute mark
        if (l.turned) autoEdit((int8_t)l.dir, 0, false, false);
        if (d) autoEdit(0, d, false, false);
        if (r.pressed) { autoSel_ = -1; dLane_ = true; }
        dirty = true;
        return USEQ_ENC_DONE;
      }
      if (sel_) {
        if (d) changePitch(d);
        if (l.turned) moveTime((int8_t)l.dir);
        if (r.pressed) { sel_ = false; dNotes_ = true; }
        dirty = true;
        return USEQ_ENC_DONE;
      }
      if (mutes_) {                                     // MUTES: the cursor in the mute lane
        const uint32_t oldStep = curStep_;
        const uint8_t oldRow = laneRow_;
        if (d) {                                        // R: another layer row; a mark close by catches the cursor
          laneRow_ = (uint8_t)clampi((int32_t)laneRow_ + d, 0, USEQ_NUM_LAYERS - 1);
          const uint32_t u = (uint32_t)stepUnit() / 2;
          const uint32_t a = curStep_ > u ? curStep_ - u : 0;
          const uint32_t near = snapToMark(a > 0 ? a - 1 : 0, curStep_ + u);
          if (near != curStep_ + u) curStep_ = near;
        }
        if (l.turned) {                                 // L: a cursor step, stopping on a mark on the way
          const int32_t to = clampi((int32_t)curStep_ + (int8_t)l.dir * stepUnit(), 0, MAX_STEPS - 1);
          curStep_ = snapToMark(curStep_, (uint32_t)to);
        }
        if (curStep_ < start_ || curStep_ >= start_ + vis()) {      // a new page: all
          start_ = (uint32_t)(curStep_ / vis()) * vis();
          dRuler_ = dNotes_ = dLane_ = true;
        }
        else if (curStep_ != oldStep || laneRow_ != oldRow) laneCursorMoved(oldStep, oldRow);
        if (r.pressed) markAt(curStep_, laneRow_, false);
        dirty = true;
        return USEQ_ENC_DONE;
      }
      const uint32_t oldStep = curStep_;
      const uint8_t oldPitch = curPitch_;
      bool page = false;
      if (d) {
        curPitch_ = (uint8_t)clampi(curPitch_ - d, 0, 127);   // R clockwise = down, as the piano roll (rlPitch_ - r.dir)
        if (curPitch_ < pLow_) { pLow_ = curPitch_; page = true; }
        if (curPitch_ >= pLow_ + ROWS) { pLow_ = (uint8_t)(curPitch_ - ROWS + 1); page = true; }
      }
      if (l.turned) {
        curStep_ = (uint32_t)clampi((int32_t)curStep_ + (int8_t)l.dir * stepUnit(), 0, MAX_STEPS - 1);
        if (curStep_ < start_ || curStep_ >= start_ + vis()) {
          start_ = (uint32_t)(curStep_ / vis()) * vis();
          dRuler_ = dLane_ = true;
          page = true;
        }
      }
      if (page) dNotes_ = true;                          // new page: all
      else if (oldStep != curStep_ || oldPitch != curPitch_) {   // else only the two cells
        drawCell(oldStep, oldPitch);
        drawCell(curStep_, curPitch_);
      }
      if (curStep_ != oldStep) stepPreview();            // another step: hear it (STEP PREVIEW)
      if (r.pressed) {
        UseqNote n; uint8_t seg;
        if (findAt(curStep_, curPitch_, n, seg)) select(n, seg);
        else insertAt(curStep_, curPitch_);
      }
      dirty = true;
      return USEQ_ENC_DONE;
    }

    // ------------------------------------------------------------------- touch
    USEQ_FLASHMEM void touch(const UseqTouch& t) override {
      touchImpl(t);
      syncEditState();
    }
    USEQ_FLASHMEM void touchImpl(const UseqTouch& t) {
      if (t.y >= BAR_Y) { bottomTouch(t); return; }
      if (!(t.pressed || t.repeat)) return;
      if (t.y < HDR_Y + BUTTON_H) { if (t.pressed) headerPress(spreadHit(t.x, HDR_N)); dirty = true; return; }
      if (t.x >= W - SCR_W && t.y >= NY && t.y < NY + NH) {          // UP / DN: an octave
        const int8_t dir = t.y < NY + NH / 2 ? 1 : -1;
        pLow_ = (uint8_t)clampi(pLow_ + dir * 12, 0, 127 - ROWS + 1);
        curPitch_ = (uint8_t)clampi(curPitch_ + dir * 12, 0, 127);
        dNotes_ = true;
        dirty = true;
        return;
      }
      if (!t.pressed) return;
      if (t.y >= OV_Y - 1 && t.y < OV_Y + OV_H + 2) {               // overview: jump there
        const uint32_t total = totalSteps();
        const uint32_t at = (uint32_t)((int32_t)t.x * (int32_t)total / W);
        start_ = (uint32_t)(at / vis()) * vis();
        dNotes_ = dRuler_ = dLane_ = true;
        dirty = true;
        return;
      }
      if (all_ && t.y >= NY && t.y < LANE_Y + LANE_H) {             // ALL: a track row opens that track
        const int16_t r = (int16_t)((t.y - NY) / ALL_RH);
        if (r >= 0 && r < USEQ_LIVE_TRACKS) {
          useqSel.track = (uint8_t)(USEQ_LIVE_FIRST + r);
          all_ = false;
          full_ = true;                                               // same time window, now with notes
          dirty = true;
        }
        return;
      }
      if (t.y >= LANE_Y && t.y < LANE_Y + LANE_H) { if (tape_ < 0) laneTouch(t.x, t.y); return; }
      if (t.y >= NY && t.y < NY + NH && t.x >= NX && t.x < NX + NW) {
        if (mutes_) { mutes_ = false; dLane_ = true; }   // touching the notes: the encoders edit notes
        const uint32_t step = stepAt(t.x);
        const uint8_t pitch = (uint8_t)clampi(pLow_ + (ROWS - 1 - (t.y - NY) / RH), 0, 127);
        curStep_ = step;
        curPitch_ = pitch;
        UseqNote n; uint8_t seg;
        if (findAt(step, pitch, n, seg)) select(n, seg);
        else { sel_ = false; insertAt(step, pitch); }
        dNotes_ = true;
        dirty = true;
      }
    }

  private:
    // -------------------------------------------------------------- geometry
    uint8_t  zoom_ = 2;                       // 4 bars
    uint32_t start_ = 0;                      // first visible step
    uint8_t  pLow_ = 48, curPitch_ = 60;
    uint32_t curStep_ = 0;
    uint8_t  layer_ = USEQ_NUM_LAYERS;        // ALL
    uint8_t  newLayer_ = 0;                   // with ALL: new notes go here
    bool     follow_ = true;
    bool     hdrFocus_ = false;
    uint8_t  hbtn_ = 0;
    bool     full_ = true, dNotes_ = true, dRuler_ = true, dLane_ = true;
    int32_t  play_ = -1;
    bool     sel_ = false;                    // a selected note
    uint8_t  selSeg_ = 0;
    UseqNote selNote_;
    int16_t  autoSel_ = -1;                   // a selected automation entry
    bool     lbLong_ = false;
    static constexpr uint16_t CI_N = 40;
    UseqDrawCache cache_{ CI_N };             // keys in PSRAM

    int8_t   tape_ = -1;                              // TAPE mode: TAPE1-4 (0..3), -1: a LIVE track
    // the tape being edited: a TAPE's own, or the LIVE track's (older song recordings)
    USEQ_FLASHMEM uint8_t track() const { return tape_ >= 0 ? useq_tape_store((uint8_t)tape_) : useqSel.track; }
    USEQ_FLASHMEM void switchTape(uint8_t n) {
      tape_ = (int8_t)(n & 3);
      layer_ = newLayer_ = (uint8_t)tape_;
      sel_ = false; autoSel_ = -1;
      autoRange(); full_ = true; dirty = true;
    }
    // TAPE mode: in place of the mute lane, what this TAPE is
    // (cached fields: painted only when the text changes)
    USEQ_FLASHMEM void drawTapeInfo() {
      char ins[24], b[48];
      useq_dest_name(useq_tape_dest((uint8_t)tape_), ins);
      snprintf(b, sizeof(b), PSTR("TAPE%d  LINEAR TRACK  %s"), tape_ + 1, ins);
      ug_field(cache_, 30, 0, LANE_Y, W, 13, b, 4, 3, COLOR_SYSTEXT, COLOR_BACKGROUND);
      ug_field(cache_, 31, 0, LANE_Y + 13, W, 13, PSTR("INSTRUMENT: TRACK TAB   MUTES: LIVE/SONG"), 4, 2, GREY2, COLOR_BACKGROUND);
      ug_field(cache_, 32, 0, LANE_Y + 26, W, LANE_H - 26, "", 0, 0, COLOR_BACKGROUND, COLOR_BACKGROUND);
    }
    bool all_ = false;                               // ALL: the mutes of all 12 tracks, read only
    bool mutes_ = false;                             // the encoders edit the mute lane
    uint8_t laneRow_ = 0;                            // MUTES: the loop layer row of the cursor
    uint8_t allSel_ = 0;                             // ALL: the row the encoder points at
    static constexpr int16_t ALL_RH = 10;            // 12 track rows over notes + lane (124 px)

    // ALL: per LIVE track one row of 4 stripes (its loop layers) over the
    // visible time: layer color = plays, dark = muted, white ticks = changes
    // (grey when its TAPE layer is muted or another TAPE layer is shown).
    // Tap a row: that track, with its notes and mute marks to edit.
    USEQ_FLASHMEM void drawAllMutes() {
      const uint32_t t0 = start_ * USEQ_TICKS_PER_STEP, t1 = (start_ + vis()) * USEQ_TICKS_PER_STEP;
      ug_fill(0, NY, W, LANE_Y + LANE_H - NY, COLOR_BACKGROUND);
      for (uint8_t r = 0; r < USEQ_LIVE_TRACKS; r++) {
        const uint8_t trk = (uint8_t)(USEQ_LIVE_FIRST + r);
        const int16_t y = NY + r * ALL_RH;
        char lb[4];
        snprintf(lb, sizeof(lb), PSTR("%u"), r + 1);
        const bool hi = r == allSel_;                  // the encoder's row
        ug_fill(0, y, NX - 1, ALL_RH - 1, hi ? C_CURSOR : COLOR_BACKGROUND);
        ug_text(1, y + 1, lb, hi ? COLOR_SYSTEXT : GREY1, hi ? C_CURSOR : COLOR_BACKGROUND);
        // the state at the left edge, then segment by segment
        uint8_t m = 0;
        uint16_t i = 0;
        for (; i < useqStore.songAutoCount(); i++) {
          const UseqSongAuto& a = useqStore.songAuto(i);
          if (a.tick >= t0) break;
          if (a.track != trk || !autoActive(a)) continue;
          if (a.mute) m |= (uint8_t)(1 << a.layer); else m &= (uint8_t)~(1 << a.layer);
        }
        int16_t x = NX;
        auto fillTo = [&](int16_t xe) {
          for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)
            ug_fill(x, y + 1 + l * 2, xe - x, 2, ((m >> l) & 1) ? GREY4 : kLayerColor[l]);
        };
        uint16_t marks = 0;
        for (; i < useqStore.songAutoCount(); i++) {
          const UseqSongAuto& a = useqStore.songAuto(i);
          if (a.tick >= t1) break;
          if (a.track != trk) continue;
          const int16_t ax = tickX(a.tick);
          if (autoActive(a)) {
            if (ax > x) { fillTo(ax); x = ax; }
            if (a.mute) m |= (uint8_t)(1 << a.layer); else m &= (uint8_t)~(1 << a.layer);
          }
          marks++;
        }
        if (x < NX + NW) fillTo(NX + NW);
        // change ticks on top (after the stripes)
        for (uint16_t k = 0; k < useqStore.songAutoCount() && marks; k++) {
          const UseqSongAuto& a = useqStore.songAuto(k);
          if (a.track != trk || a.tick < t0) continue;
          if (a.tick >= t1) break;
          ug_fill(tickX(a.tick), y, 1, ALL_RH - 1, (autoShown(a) && autoActive(a)) ? COLOR_SYSTEXT : GREY2);
        }
      }
      // bar lines
      for (uint32_t st = ((start_ + 15) / 16) * 16; st < start_ + vis(); st += 16)
        ug_fill(xOf((int32_t)st), NY + USEQ_LIVE_TRACKS * ALL_RH, 1, 2, GREY2);
    }
    USEQ_FLASHMEM uint32_t tapeLen() const { return useqStore.tapeLengthSteps(track()); }
    USEQ_FLASHMEM uint32_t totalSteps() const {
      // the longest song recording of all LIVE tracks, the mutes, at least 4 bars more
      uint32_t t = 0;
      for (uint8_t k = USEQ_LIVE_FIRST; k < USEQ_NUM_TRACKS; k++) { const uint32_t l = useqStore.tapeLengthSteps(k); if (l > t) t = l; }
      for (uint8_t k = 0; k < USEQ_NUM_LAYERS; k++) { const uint32_t l = useqStore.tapeLengthSteps(useq_tape_store(k)); if (l > t) t = l; }   // TAPE1-4
      if (useqStore.songAutoCount()) { const uint32_t a = useqStore.songAutoEnd() / USEQ_TICKS_PER_STEP + 1; if (a > t) t = a; }
      t += 64;
      t = ((t + 15) / 16) * 16;
      return t < 16 ? 16 : (t > MAX_STEPS ? MAX_STEPS : t);
    }
    USEQ_FLASHMEM uint32_t vis() const {
      const uint16_t b = kZoomBars[zoom_ < ZOOMS ? zoom_ : 0];
      return b ? (uint32_t)b * 16 : totalSteps();
    }
    USEQ_FLASHMEM int32_t stepUnit() const { return vis() > 64 ? (int32_t)(vis() / 16) : 1; }   // L: one step / 1/16 screen
    USEQ_FLASHMEM int16_t xOf(int32_t step) const { return (int16_t)(NX + (step - (int32_t)start_) * NW / (int32_t)vis()); }
    USEQ_FLASHMEM uint32_t stepAt(int16_t x) const {
      const uint32_t s = start_ + (uint32_t)((int32_t)(x - NX) * (int32_t)vis() / NW);
      return s >= MAX_STEPS ? MAX_STEPS - 1 : s;
    }
    USEQ_FLASHMEM uint8_t layerMask() const { return layer_ >= USEQ_NUM_LAYERS ? 0x0F : (uint8_t)(1 << layer_); }
    USEQ_FLASHMEM static bool isBlack(uint8_t n) { static const bool b[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 }; return b[n % 12]; }

    // the pitch rows around the notes of the tape
    USEQ_FLASHMEM void autoRange() {
      uint8_t lo = 127, hi = 0;
      for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
        const uint8_t p = useqStore.tapeSegment(track(), sg);
        if (p == USEQ_NONE) continue;
        const UseqNote* n = useqStore.notes(p);
        for (uint16_t i = 0; i < useqStore.noteCount(p); i++) {
          if (!useq_kind_is_note(n[i].kind())) continue;
          if (n[i].note < lo) lo = n[i].note;
          if (n[i].note > hi) hi = n[i].note;
        }
      }
      if (lo > hi) { pLow_ = 54; curPitch_ = 60; return; }          // empty: around C4
      const int16_t span = hi - lo + 1;
      pLow_ = (uint8_t)clampi(span >= ROWS ? lo : lo - (ROWS - span) / 2, 0, 127 - ROWS + 1);
      curPitch_ = (uint8_t)clampi((lo + hi) / 2, pLow_, pLow_ + ROWS - 1);
    }

    // ---------------------------------------------------------------- header
    USEQ_FLASHMEM void headerPress(uint8_t i) {
      switch (i) {
      case 0:                                          // L1 .. L12, then ALL (the mutes of every track)
        if (tape_ >= 0) { switchTape((uint8_t)(tape_ + 1)); return; }   // TAPE mode: TAPE1 .. TAPE4
        if (all_) { all_ = false; useqSel.track = USEQ_LIVE_FIRST; }
        else if (track() == USEQ_NUM_TRACKS - 1) { all_ = true; allSel_ = (uint8_t)(track() - USEQ_LIVE_FIRST); }
        else useqSel.track = (uint8_t)(track() + 1);
        sel_ = false; autoSel_ = -1; if (!all_) autoRange(); full_ = true;   // same time window
        break;
      case 1: {                                        // zoom 1 .. 64 bars, the cursor stays visible
        zoom_ = (uint8_t)((zoom_ + 1) % ZOOMS);
        start_ = (uint32_t)(curStep_ / vis()) * vis();
        dNotes_ = dRuler_ = dLane_ = true;
        break;
      }
      case 2:                                          // the encoders edit NOTES or MUTES
        if (tape_ >= 0) { useq_ui_message(PSTR("TAPE: NOTES ONLY")); break; }
        mutes_ = !mutes_;
        sel_ = false; autoSel_ = -1;
        dNotes_ = dLane_ = true;
        useq_ui_message(mutes_ ? PSTR("R: LAYER  L: TIME  PRESS") : PSTR("R: PITCH  L: TIME  PRESS"));
        break;
      case 3: useq_toggle_play(); break;
      case 4: follow_ = !follow_; break;
      default: useq_ui_goto_tab(USEQ_TAB_LIVE); return;   // back to LIVE (closes the editor)
      }
      dirty = true;
    }

    USEQ_FLASHMEM void drawHeader() {
      for (uint8_t i = 0; i < HDR_N; i++) {
        char b[10];
        bool active = false;
        switch (i) {
        case 0:
          if (tape_ >= 0) snprintf(b, sizeof(b), PSTR("TAPE%d"), tape_ + 1);
          else if (all_) strcpy(b, PSTR("TRK ALL"));
          else snprintf(b, sizeof(b), PSTR("TRK L%u"), track() - USEQ_LIVE_FIRST + 1);
          break;
        case 1: snprintf(b, sizeof(b), "%u BAR%s", (unsigned)(kZoomBars[zoom_ < ZOOMS ? zoom_ : 2] % 100u), zoom_ ? "S" : ""); break;
        case 2: strcpy(b, mutes_ ? "MUTES" : "NOTES"); active = mutes_; break;   // what the encoders edit
        case 3: strcpy(b, useqEngine.isRunning() ? "STOP" : "PLAY"); active = useqEngine.isRunning(); break;
        case 4: strcpy(b, "FOLLOW"); active = follow_; break;
        default: strcpy(b, PSTR("BACK")); break;
        }
        const bool sel = hdrFocus_ && hbtn_ == i;
        ug_field_c(cache_, i, spreadX(i, HDR_N), HDR_Y, spreadW(i, HDR_N), BUTTON_H, b, sel || active ? COLOR_SYSTEXT : C_BTNTXT,
          sel ? C_CURSOR : (active ? (i == 3 ? RED : (i == 2 ? C_CURSOR : MIDDLEGREEN)) : C_BTN));
      }
    }

    // ----------------------------------------------------------------- ruler
    // Drawn in full only when the window (start, zoom) changes. While the
    // song plays only the playhead moves: its old 2 px are given back (with
    // the bar number under them) and the new ones painted.
    uint32_t rStart_ = 0xFFFFFFFFUL, rVis_ = 0;
    int16_t  rPlayX_ = -1;
    USEQ_FLASHMEM uint32_t rulerEvery() const {
      const uint32_t bars = vis() / 16;
      return bars <= 8 ? 1 : (bars <= 16 ? 2 : (bars <= 32 ? 4 : (bars <= 128 ? 16 : 64)));
    }
    // the bar numbers whose text touches x0..x1 (all with x0 = 0, x1 = W)
    USEQ_FLASHMEM void rulerLabels(int16_t x0, int16_t x1) {
      const uint32_t every = rulerEvery();
      char b[12];
      for (uint32_t s = ((start_ + 15) / 16) * 16; s < start_ + vis(); s += 16) {
        const uint32_t bar = s / 16;
        if (bar % every) continue;
        const int16_t x = xOf((int32_t)s);
        snprintf(b, sizeof(b), PSTR("%lu"), (unsigned long)(bar + 1));
        const int16_t xe = (int16_t)(x + 1 + (int16_t)strlen(b) * CW);
        if (xe <= x0 || x + 1 >= x1) continue;
        ug_text(x + 1, RUL_Y, b, GREY1, COLOR_BACKGROUND);
      }
    }
    USEQ_FLASHMEM void drawRuler() {
      const bool window = start_ != rStart_ || vis() != rVis_;
      if (window) {
        rStart_ = start_; rVis_ = vis();
        ug_fill(0, RUL_Y, W, RUL_H, COLOR_BACKGROUND);
        rulerLabels(0, W);
        rPlayX_ = -1;
      }
      const int16_t px = (play_ >= (int32_t)start_ && play_ < (int32_t)(start_ + vis())) ? xOf(play_) : (int16_t)-1;
      if (px == rPlayX_) return;
      if (rPlayX_ >= 0) {                                  // the old playhead: background and text back
        ug_fill(rPlayX_, RUL_Y, 2, RUL_H, COLOR_BACKGROUND);
        rulerLabels(rPlayX_, rPlayX_ + 2);
      }
      if (px >= 0) ug_fill(px, RUL_Y, 2, RUL_H, RED);
      rPlayX_ = px;
    }

    // overview: the whole song, the visible window, the playhead; the same way
    uint32_t oTotal_ = 0, oStart_ = 0xFFFFFFFFUL, oVis_ = 0;
    int16_t  oX0_ = 0, oX1_ = 0, oPlayX_ = -1;
    USEQ_FLASHMEM void drawOverview() {
      const uint32_t total = totalSteps();
      if (total != oTotal_ || start_ != oStart_ || vis() != oVis_) {
        oTotal_ = total; oStart_ = start_; oVis_ = vis();
        int16_t x0 = (int16_t)((int32_t)start_ * W / (int32_t)total), x1 = (int16_t)((int32_t)(start_ + vis()) * W / (int32_t)total);
        if (x1 > W) x1 = W;
        if (x1 <= x0) x1 = x0 + 2;
        oX0_ = x0; oX1_ = x1;
        ug_fill(0, OV_Y, x0, OV_H, GREY4);                 // three pieces, nothing painted twice
        ug_fill(x0, OV_Y, x1 - x0, OV_H, C_CURSOR);
        ug_fill(x1, OV_Y, W - x1, OV_H, GREY4);
        oPlayX_ = -1;
      }
      int16_t px = play_ >= 0 ? (int16_t)(play_ * W / (int32_t)total) : (int16_t)-1;
      if (px > W - 2) px = W - 2;
      if (px == oPlayX_) return;
      if (oPlayX_ >= 0)                                    // give the old 2 px their color back
        for (int16_t x = oPlayX_; x < oPlayX_ + 2; x++)
          ug_fill(x, OV_Y, 1, OV_H, (x >= oX0_ && x < oX1_) ? C_CURSOR : GREY4);
      if (px >= 0) ug_fill(px, OV_Y, 2, OV_H, RED);
      oPlayX_ = px;
    }

    // ----------------------------------------------------------------- notes
    USEQ_FLASHMEM void drawNotes() { drawNotesIn(NX, NX + NW, 0, ROWS - 1); }

    // the notes area, clipped to x cx0..cx1 and rows r0..r1 (row 0 = top);
    // the whole area draws the keys too. A cursor move redraws only the old
    // and the new cell this way, without flicker.
    int16_t clipX0_ = 0, clipX1_ = 0, clipY0_ = 0, clipY1_ = 0;
    USEQ_FLASHMEM void cfill(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
      int16_t x1 = x + w, y1 = y + h;
      if (x < clipX0_) x = clipX0_;
      if (y < clipY0_) y = clipY0_;
      if (x1 > clipX1_) x1 = clipX1_;
      if (y1 > clipY1_) y1 = clipY1_;
      if (x1 > x && y1 > y) ug_fill(x, y, x1 - x, y1 - y, c);
    }
    USEQ_FLASHMEM void cframe(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
      cfill(x, y, w, 1, c); cfill(x, y + h - 1, w, 1, c);
      cfill(x, y, 1, h, c); cfill(x + w - 1, y, 1, h, c);
    }
    // The notes area, painted row by row from left to right: every pixel gets
    // its final color once (background, beat line or note), so nothing is
    // painted over and nothing flickers. Only the cursor frame goes on top.
    struct Span { int16_t x0, x1; uint16_t color; uint8_t row; };
    static constexpr uint16_t MAX_SPANS = 192;
    Span*    spans_ = nullptr;                       // in PSRAM, made on first use
    // background of x0..x1 in one row band (y, h): bg with the beat and bar
    // lines in it (worked out here from the zoom: no tables in RAM)
    USEQ_FLASHMEM void paintGap(int16_t x0, int16_t x1, int16_t y, int16_t h, uint16_t bg) {
      const bool beats = 4 * NW / (int32_t)vis() >= 4;     // else bar lines only
      const uint32_t first = stepAt(x0) & ~3u;              // a beat at or left of x0
      int16_t x = x0;
      for (uint32_t s = first < start_ ? ((start_ + 3) / 4) * 4 : first; s < start_ + vis() && x < x1; s += 4) {
        const bool bar = s % 16 == 0;
        if (!bar && !beats) continue;
        const int16_t bx = xOf((int32_t)s);
        if (bx >= x1) break;
        if (bx < x) continue;
        if (bx > x) cfill(x, y, bx - x, h, bg);
        cfill(bx, y, 1, h, bar ? GREY2 : GREY3);
        x = (int16_t)(bx + 1);
      }
      if (x < x1) cfill(x, y, x1 - x, h, bg);
    }

    USEQ_FLASHMEM void drawNotesIn(int16_t cx0, int16_t cx1, int8_t r0, int8_t r1) {
      if (cx0 < NX) cx0 = NX;
      if (cx1 > NX + NW) cx1 = NX + NW;
      if (r0 < 0) r0 = 0;
      if (r1 > ROWS - 1) r1 = ROWS - 1;
      if (cx1 <= cx0 || r1 < r0) return;
      if (!spans_) spans_ = (Span*)useq_malloc(sizeof(Span) * MAX_SPANS);
      clipX0_ = cx0; clipX1_ = cx1; clipY0_ = NY + r0 * RH; clipY1_ = NY + (r1 + 1) * RH;
      const bool whole = cx0 == NX && cx1 == NX + NW && r0 == 0 && r1 == ROWS - 1;
      // the visible notes as spans (one segment before: notes reaching in)
      uint16_t nsp = 0;
      bool overflow = false;
      const int32_t segFrom = (int32_t)(start_ / SEG_STEPS) - 1, segTo = (int32_t)((start_ + vis() - 1) / SEG_STEPS);
      for (int32_t sg = segFrom < 0 ? 0 : segFrom; sg <= segTo && sg < USEQ_TAPE_SEGMENTS; sg++) {
        const uint8_t p = useqStore.tapeSegment(track(), (uint8_t)sg);
        if (p == USEQ_NONE) continue;
        const UseqNote* n = useqStore.notes(p);
        for (uint16_t i = 0; i < useqStore.noteCount(p); i++) {
          const UseqNote& e = n[i];
          if (!useq_kind_is_note(e.kind())) continue;
          if (e.note < pLow_ || e.note >= pLow_ + ROWS) continue;
          const int8_t row = (int8_t)(ROWS - 1 - (e.note - pLow_));
          if (row < r0 || row > r1) continue;
          const int32_t a = sg * (int32_t)SEG_STEPS + e.step;
          const int32_t len = e.len ? (e.len + USEQ_TICKS_PER_STEP - 1) / USEQ_TICKS_PER_STEP : 1;
          if (a + len <= (int32_t)start_ || a >= (int32_t)(start_ + vis())) continue;
          int16_t x0 = xOf(a), x1 = xOf(a + len);
          if (x0 < NX) x0 = NX;
          if (x1 > NX + NW) x1 = NX + NW;
          if (x1 - x0 < 2) x1 = x0 + 2;
          if (x1 <= cx0 || x0 >= cx1) continue;
          const bool inLayer = (layerMask() >> e.layer()) & 1;
          const bool isSel = sel_ && sg == selSeg_ && useq_note_key(e) == useq_note_key(selNote_);
          const uint16_t col = isSel ? COLOR_SYSTEXT : (inLayer ? kLayerColor[e.layer()] : GREY3);
          if (!spans_ || nsp >= MAX_SPANS) { overflow = true; continue; }
          spans_[nsp++] = { x0, x1, col, (uint8_t)row };
        }
      }
      // rows: left to right, gaps with background and beat lines, notes in their color
      for (int8_t r = r0; r <= r1; r++) {
        const uint8_t pitch = (uint8_t)(pLow_ + ROWS - 1 - r);
        const int16_t y = NY + r * RH;
        const uint16_t bg = isBlack(pitch) ? COLOR_BACKGROUND : GREY4;
        // this row's spans to the end block [first, nsp), then sorted by x
        uint16_t first = nsp;
        for (int16_t i = (int16_t)nsp - 1; i >= 0; i--) {
          if (spans_[i].row != (uint8_t)r) continue;
          first--;
          const Span sp = spans_[i];
          spans_[i] = spans_[first];
          spans_[first] = sp;
        }
        for (uint16_t i = first + 1; i < nsp; i++) {
          const Span sp = spans_[i];
          uint16_t j = i;
          while (j > first && spans_[j - 1].x0 > sp.x0) { spans_[j] = spans_[j - 1]; j--; }
          spans_[j] = sp;
        }
        int16_t x = cx0;
        for (uint16_t i = first; i < nsp; i++) {
          int16_t a = spans_[i].x0 < x ? x : spans_[i].x0;
          const int16_t e = spans_[i].x1 > cx1 ? cx1 : spans_[i].x1;
          if (e <= a) continue;
          if (a > x) paintGap(x, a, y, RH - 1, bg);
          paintGap(a, e, y, 1, bg);                               // the line above the note
          cfill(a, y + 1, e - a, RH - 3, spans_[i].color);
          paintGap(a, e, y + RH - 2, 1, bg);                      // and below it
          x = e;
        }
        if (x < cx1) paintGap(x, cx1, y, RH - 1, bg);
        cfill(cx0, y + RH - 1, cx1 - cx0, 1, COLOR_BACKGROUND);   // the gap between the rows
        nsp = first;                                              // this row's spans are done
        if (whole) drawKeyRow(pitch);                             // the piano keys
      }
      if (overflow) {                                             // very many notes: the rest on top
        const int32_t sgF = segFrom < 0 ? 0 : segFrom;
        for (int32_t sg = sgF; sg <= segTo && sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t p = useqStore.tapeSegment(track(), (uint8_t)sg);
          if (p == USEQ_NONE) continue;
          const UseqNote* n = useqStore.notes(p);
          for (uint16_t i = 0; i < useqStore.noteCount(p); i++) {
            const UseqNote& e = n[i];
            if (!useq_kind_is_note(e.kind()) || e.note < pLow_ || e.note >= pLow_ + ROWS) continue;
            const int32_t a = sg * (int32_t)SEG_STEPS + e.step;
            const int32_t len = e.len ? (e.len + USEQ_TICKS_PER_STEP - 1) / USEQ_TICKS_PER_STEP : 1;
            if (a + len <= (int32_t)start_ || a >= (int32_t)(start_ + vis())) continue;
            int16_t x0 = xOf(a), x1 = xOf(a + len);
            if (x1 - x0 < 2) x1 = x0 + 2;
            const bool inLayer = (layerMask() >> e.layer()) & 1;
            cfill(x0, NY + (ROWS - 1 - (e.note - pLow_)) * RH + 1, x1 - x0, RH - 3, inLayer ? kLayerColor[e.layer()] : GREY3);
          }
        }
      }
      // cursor (in MUTES mode the cursor is in the lane)
      if (!mutes_ && curStep_ >= start_ && curStep_ < start_ + vis() && curPitch_ >= pLow_ && curPitch_ < pLow_ + ROWS) {
        int16_t x0 = xOf((int32_t)curStep_), x1 = xOf((int32_t)curStep_ + 1);
        if (x1 - x0 < 3) x1 = x0 + 3;
        cframe(x0, NY + (ROWS - 1 - (curPitch_ - pLow_)) * RH, x1 - x0, RH, C_CURSOR);
      }
    }

    // one key of the piano keyboard; the cursor pitch is colored (NOTES mode)
    USEQ_FLASHMEM void drawKeyRow(uint8_t pitch) {
      if (pitch < pLow_ || pitch >= pLow_ + ROWS) return;
      ug_piano_key_row(NY + (ROWS - 1 - (pitch - pLow_)) * RH, NX, RH, pitch, !mutes_ && pitch == curPitch_, C_CURSOR);
    }

    // the cell of a cursor position, redrawn alone (old / new position)
    USEQ_FLASHMEM void drawCell(uint32_t step, uint8_t pitch) {
      drawKeyRow(pitch);                              // its key: cursor color on / off
      if (step < start_ || step >= start_ + vis() || pitch < pLow_ || pitch >= pLow_ + ROWS) return;
      int16_t x0 = xOf((int32_t)step), x1 = xOf((int32_t)step + 1);
      if (x1 - x0 < 3) x1 = x0 + 3;
      const int8_t r = (int8_t)(ROWS - 1 - (pitch - pLow_));
      drawNotesIn(x0 - 1, x1 + 1, r, r);
    }

    USEQ_FLASHMEM void drawScroll() {
      ug_field_c(cache_, 8, W - SCR_W, NY, SCR_W, BUTTON_H, PSTR("UP"), C_BTNTXT, C_BTN);
      ug_field_c(cache_, 9, W - SCR_W, NY + NH - BUTTON_H, SCR_W, BUTTON_H, PSTR("DN"), C_BTNTXT, C_BTN);
    }

    // ------------------------------------------------- song automation lane
    // An entry counts (as in the engine) unless its TAPE layer is muted.
    USEQ_FLASHMEM bool autoActive(const UseqSongAuto& a) const {
      return !(a.songLayer && ((useqStore.song().tapeMute >> (a.songLayer - 1)) & 1));
    }
    // the entry belongs to the TAPE layer shown (ALL: every one)
    USEQ_FLASHMEM bool autoShown(const UseqSongAuto& a) const {
      return layer_ >= USEQ_NUM_LAYERS || a.songLayer == layer_ + 1;
    }
    // mute bits of the track's loop layers just before tick (start: all play)
    USEQ_FLASHMEM uint8_t mutesBefore(uint32_t tick) const {
      uint8_t m = 0;
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.tick >= tick) break;
        if (a.track != track() || !autoActive(a)) continue;
        if (a.mute) m |= (uint8_t)(1 << a.layer); else m &= (uint8_t)~(1 << a.layer);
      }
      return m;
    }
    USEQ_FLASHMEM int16_t tickX(uint32_t tick) const {
      const uint32_t t0 = start_ * USEQ_TICKS_PER_STEP, t1 = (start_ + vis()) * USEQ_TICKS_PER_STEP;
      return (int16_t)(NX + (int32_t)(tick - t0) * NW / (int32_t)(t1 - t0));
    }

    USEQ_FLASHMEM void drawLane() { drawLaneIn(0, W); }

    // The mute lane, clipped to x cx0..cx1: nothing is cleared first (each
    // stretch is painted in its color), so a cursor move redraws only the old
    // and the new cursor place without flashing.
    USEQ_FLASHMEM void drawLaneIn(int16_t cx0, int16_t cx1) {
      clipX0_ = cx0 < 0 ? 0 : cx0; clipX1_ = cx1 > W ? W : cx1;
      clipY0_ = LANE_Y; clipY1_ = LANE_Y + LANE_H;
      if (clipX1_ <= clipX0_) return;
      const uint32_t t0 = start_ * USEQ_TICKS_PER_STEP, t1 = (start_ + vis()) * USEQ_TICKS_PER_STEP;
      // layer labels (the cursor's row colored in MUTES mode)
      if (clipX0_ < NX) {
        for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++) {
          const bool hi = mutes_ && l == laneRow_;
          const int16_t y = LANE_Y + 1 + l * LROW_H;
          cfill(0, y - 1, NX - 1, LROW_H, hi ? C_CURSOR : COLOR_BACKGROUND);
          char b[2] = { (char)('1' + l), 0 };
          ug_text(4, y, b, hi ? COLOR_SYSTEXT : kLayerColor[l], hi ? C_CURSOR : COLOR_BACKGROUND);
        }
        cfill(NX - 1, LANE_Y, 1, LANE_H, COLOR_BACKGROUND);
      }
      // the gaps between the rows
      for (uint8_t l = 0; l <= USEQ_NUM_LAYERS; l++) cfill(NX, LANE_Y + l * LROW_H, NW, 1, COLOR_BACKGROUND);
      cfill(NX, LANE_Y + LANE_H - 1, NW, 1, COLOR_BACKGROUND);
      // the state between the changes: grey = plays, dark = muted
      uint8_t m = mutesBefore(t0);
      int16_t x = NX;
      auto fillTo = [&](int16_t xe) {
        for (uint8_t l = 0; l < USEQ_NUM_LAYERS; l++)
          cfill(x, LANE_Y + 1 + l * LROW_H, xe - x, LROW_H - 1, ((m >> l) & 1) ? GREY4 : GREY3);
      };
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.tick < t0 || a.track != track() || !autoActive(a)) continue;
        if (a.tick >= t1) break;
        const int16_t ax = tickX(a.tick);
        if (ax > x) { fillTo(ax); x = ax; }
        if (a.mute) m |= (uint8_t)(1 << a.layer); else m &= (uint8_t)~(1 << a.layer);
      }
      if (x < NX + NW) fillTo(NX + NW);
      cfill(NX + NW, LANE_Y, W - NX - NW, LANE_H, COLOR_BACKGROUND);
      // bar lines
      for (uint32_t st = ((start_ + 15) / 16) * 16; st < start_ + vis(); st += 16)
        cfill(xOf((int32_t)st), LANE_Y, 1, 1, GREY2);
      // the marks (other TAPE layers / muted TAPE layers grey); the one under
      // the cursor (MUTES) white with a frame, the selected one white
      const int16_t hov = hoverAuto();
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.track != track() || a.tick < t0) continue;
        if (a.tick >= t1) break;
        const int16_t ax = tickX(a.tick);
        uint16_t c = a.mute ? RED : MIDDLEGREEN;
        if (!autoShown(a) || !autoActive(a)) c = GREY2;
        if ((int16_t)i == autoSel_ || (int16_t)i == hov) c = COLOR_SYSTEXT;
        cfill(ax, LANE_Y + l2y(a.layer), 3, LROW_H - 2, c);
      }
      // MUTES: the cursor (a frame at its time in its row)
      if (mutes_ && curStep_ >= start_ && curStep_ < start_ + vis())
        cframe(xOf((int32_t)curStep_) - 2, LANE_Y + laneRow_ * LROW_H, 7, LROW_H + 1, hov >= 0 ? COLOR_SYSTEXT : C_CURSOR);
    }

    // the mute mark exactly under the cursor (MUTES mode), -1 if none
    USEQ_FLASHMEM int16_t hoverAuto() const {
      if (!mutes_ || autoSel_ >= 0) return -1;
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.tick / USEQ_TICKS_PER_STEP > curStep_) break;
        if (a.track == track() && a.layer == laneRow_ && a.tick / USEQ_TICKS_PER_STEP == curStep_ && autoShown(a)) return (int16_t)i;
      }
      return -1;
    }

    // the cursor moves from step a to step b (L turn): it stops on the first
    // mute mark of its row on the way (also a mark between two cursor steps
    // when zoomed out), so every mark can be reached and selected
    USEQ_FLASHMEM uint32_t snapToMark(uint32_t from, uint32_t to) const {
      const bool fwd = to > from;
      int32_t best = -1;
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.track != track() || a.layer != laneRow_ || !autoShown(a)) continue;
        const uint32_t st = a.tick / USEQ_TICKS_PER_STEP;
        if (fwd ? (st > from && st <= to) : (st < from && st >= to)) {
          if (best < 0 || (fwd ? st < (uint32_t)best : st > (uint32_t)best)) best = (int32_t)st;
        }
      }
      return best >= 0 ? (uint32_t)best : to;
    }

    // MUTES cursor moved: only the old and the new place are drawn again
    USEQ_FLASHMEM void laneCursorMoved(uint32_t oldStep, uint8_t oldRow) {
      const bool rowChanged = oldRow != laneRow_;
      if (oldStep >= start_ && oldStep < start_ + vis()) { const int16_t x = xOf((int32_t)oldStep); drawLaneIn(x - 3, x + 6); }
      if (curStep_ >= start_ && curStep_ < start_ + vis()) { const int16_t x = xOf((int32_t)curStep_); drawLaneIn(x - 3, x + 6); }
      if (rowChanged) drawLaneIn(0, NX);                 // the row labels
      const int16_t h = hoverAuto();
      if (h >= 0) { const int16_t keep = autoSel_; autoSel_ = h; autoMessage(); autoSel_ = keep; }   // what it is on
    }

    USEQ_FLASHMEM static int16_t l2y(uint8_t layer) { return (int16_t)(1 + (layer & 3) * LROW_H); }

    // index of the entry (after the list changed), -1 if gone
    USEQ_FLASHMEM int16_t findAuto(uint32_t tick, uint8_t layer) const {
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.tick == tick && a.track == track() && a.layer == layer) return (int16_t)i;
      }
      return -1;
    }

    // tap in a layer row: the mark near the finger, or a new one at that beat
    // that switches the layer (muted there -> unmute, else mute)
    USEQ_FLASHMEM void laneTouch(int16_t x, int16_t y) {
      const uint8_t layer = (uint8_t)clampi((y - LANE_Y - 1) / LROW_H, 0, USEQ_NUM_LAYERS - 1);
      if (!mutes_) { mutes_ = true; dNotes_ = true; }  // touching the lane: the encoders edit mutes too
      laneRow_ = layer;
      if (x >= NX && x < NX + NW) curStep_ = stepAt(x);
      markAt(stepAt(x), layer, true, x);
    }

    // the mark near a time in a layer row (touch: within 6 px, encoder: half a
    // beat), else a new one there that switches the layer
    USEQ_FLASHMEM void markAt(uint32_t step, uint8_t layer, bool byTouch, int16_t x = -1) {
      const uint32_t t0 = start_ * USEQ_TICKS_PER_STEP, t1 = (start_ + vis()) * USEQ_TICKS_PER_STEP;
      int16_t best = -1, bestD = 6;
      for (uint16_t i = 0; i < useqStore.songAutoCount(); i++) {
        const UseqSongAuto& a = useqStore.songAuto(i);
        if (a.track != track() || a.layer != layer || a.tick < t0 || a.tick >= t1 || !autoShown(a)) continue;
        int16_t d;
        if (byTouch) { const int16_t ax = tickX(a.tick); d = ax > x ? ax - x : x - ax; }
        else {
          if (a.tick / USEQ_TICKS_PER_STEP != step) continue;      // the encoder: the mark under the cursor
          d = 0;
        }
        if (d < bestD) { bestD = d; best = (int16_t)i; }
      }
      sel_ = false;
      if (best < 0 && step >= start_ && step < start_ + vis()) {   // a new mark (touch: on the beat / bar)
        uint32_t st = step;
        if (byTouch) { const uint32_t snap = vis() > 256 ? 16 : 4; st = (st + snap / 2) / snap * snap; }
        const uint32_t tick = st * USEQ_TICKS_PER_STEP;
        const bool mute = !((mutesBefore(tick + 1) >> layer) & 1);
        const uint8_t sl = layer_ < USEQ_NUM_LAYERS ? (uint8_t)(layer_ + 1) : (uint8_t)(newLayer_ + 1);
        if (!useqStore.addSongAuto(tick, track(), layer, mute, sl)) { useq_ui_message(PSTR("MUTES FULL")); return; }
        best = findAuto(tick, layer);
      }
      autoSel_ = best;
      autoMessage();
      dLane_ = true;
      dirty = true;
    }

    USEQ_FLASHMEM void autoMessage() {
      if (autoSel_ < 0) return;
      const UseqSongAuto& a = useqStore.songAuto((uint16_t)autoSel_);
      char m[32];
      const uint32_t st = a.tick / USEQ_TICKS_PER_STEP;
      // layer 1-4, bar (song max 512 bars + room), beat 1-4, TAPE 0-4: bounded, so it always fits
      snprintf(m, sizeof(m), PSTR("L%u %s %u.%u TAPE%u"), (unsigned)(a.layer & 3) + 1, a.mute ? PSTR("MUTE") : PSTR("ON"),
        (unsigned)((st / 16 + 1) % 10000u), (unsigned)(st % 16 / 4 + 1), (unsigned)(a.songLayer % 10u));
      useq_ui_message(m);
    }

    // a selected mark: moved by d steps, other layer, mute / unmute, TAPE layer
    USEQ_FLASHMEM void autoEdit(int16_t dStep, int8_t dLayer, bool flip, bool nextTape) {
      if (autoSel_ < 0) return;
      UseqSongAuto a = useqStore.songAuto((uint16_t)autoSel_);
      int32_t tick = (int32_t)a.tick + dStep * USEQ_TICKS_PER_STEP;
      if (tick < 0) tick = 0;
      const uint8_t layer = (uint8_t)clampi((int32_t)a.layer + dLayer, 0, USEQ_NUM_LAYERS - 1);
      const bool mute = flip ? !a.mute : a.mute;
      uint8_t sl = a.songLayer;
      if (nextTape) sl = (uint8_t)(sl >= USEQ_NUM_LAYERS ? 1 : sl + 1);
      useqStore.removeSongAutoAt((uint16_t)autoSel_);
      useqStore.addSongAuto((uint32_t)tick, track(), layer, mute, sl);
      autoSel_ = findAuto((uint32_t)tick, layer);
      const uint32_t st = (uint32_t)tick / USEQ_TICKS_PER_STEP;
      if (st < start_ || st >= start_ + vis()) { start_ = (st / vis()) * vis(); dRuler_ = dNotes_ = true; }
      autoMessage();
      dLane_ = true;
    }

    // ---------------------------------------------------- notes: find / edit
    USEQ_FLASHMEM bool findAt(uint32_t step, uint8_t pitch, UseqNote& out, uint8_t& seg) const {
      const int32_t sg0 = (int32_t)(step / SEG_STEPS);
      for (int32_t sg = sg0; sg >= 0 && sg >= sg0 - 1; sg--) {
        const uint8_t p = useqStore.tapeSegment(track(), (uint8_t)sg);
        if (p == USEQ_NONE) continue;
        const UseqNote* n = useqStore.notes(p);
        for (uint16_t i = 0; i < useqStore.noteCount(p); i++) {
          const UseqNote& e = n[i];
          if (!useq_kind_is_note(e.kind()) || e.note != pitch || !((layerMask() >> e.layer()) & 1)) continue;
          const int32_t a = sg * (int32_t)SEG_STEPS + e.step;
          const int32_t len = e.len ? (e.len + USEQ_TICKS_PER_STEP - 1) / USEQ_TICKS_PER_STEP : 1;
          if ((int32_t)step >= a && (int32_t)step < a + len) { out = e; seg = (uint8_t)sg; return true; }
        }
      }
      return false;
    }

    USEQ_FLASHMEM void select(const UseqNote& n, uint8_t seg) {
      sel_ = true;
      selNote_ = n;
      selSeg_ = seg;
      autoSel_ = -1;
      previewNote(n);
      noteMessage();
      dNotes_ = true;
    }

    // audition a note with the sound it plays with: a TAPE's own instrument
    // (as recorded, no transpose), or the LIVE track's
    USEQ_FLASHMEM void previewNote(const UseqNote& n) {
      if (tape_ < 0) { useq_preview(track(), n, useq_note_ms(n)); return; }
      const UseqPreviewSound s{ track(), useq_tape_dest((uint8_t)tape_), (int8_t)-useqStore.track(track()).transpose };
      useq_preview_with(s, n, useq_note_ms(n));
    }

    // The cursor moved to another step (L): the notes starting there sound,
    // as in the pattern editor's piano roll (MORE: STEP PREVIEW). Zoomed out,
    // one cursor move covers several steps: the notes of all of them. Only
    // the layers shown; nothing while a note is selected or mutes are edited.
    USEQ_FLASHMEM void stepPreview() {
      if (sel_ || mutes_ || all_ || !useq_step_preview_allowed()) return;
      useq_preview_stop();                               // fast moves: the last place sounds
      const uint32_t from = curStep_, to = curStep_ + (uint32_t)stepUnit();   // [from, to)
      for (uint32_t sg = from / SEG_STEPS; sg <= (to - 1) / SEG_STEPS && sg < USEQ_TAPE_SEGMENTS; sg++) {
        const uint8_t p = useqStore.tapeSegment(track(), (uint8_t)sg);
        if (p == USEQ_NONE) continue;
        const UseqNote* n = useqStore.notes(p);
        const uint16_t cnt = useqStore.noteCount(p);
        for (uint16_t i = 0; i < cnt; i++) {
          const UseqNote& e = n[i];
          const uint32_t a = sg * SEG_STEPS + e.step;
          if (a < from || a >= to) continue;
          if (!useq_kind_is_note(e.kind()) || !((layerMask() >> e.layer()) & 1)) continue;
          previewNote(e);
        }
      }
    }

    USEQ_FLASHMEM void noteMessage() {
      char nn[5], m[24];
      ug_note_name(selNote_.note, nn);
      snprintf(m, sizeof(m), PSTR("%s V%u L%u"), nn, selNote_.vel, (selNote_.len + USEQ_TICKS_PER_STEP - 1) / USEQ_TICKS_PER_STEP);
      useq_ui_message(m);
    }

    USEQ_FLASHMEM void insertAt(uint32_t step, uint8_t pitch) {
      const uint8_t seg = (uint8_t)(step / SEG_STEPS);
      const uint8_t p = useqStore.tapeEnsureSegment(track(), seg);
      if (p == USEQ_NONE) { useq_ui_message(PSTR("TAPE FULL")); return; }
      const uint8_t layer = layer_ < USEQ_NUM_LAYERS ? layer_ : newLayer_;
      const UseqNote n = useq_make_note((uint8_t)(step % SEG_STEPS), 0, pitch, 100, USEQ_TICKS_PER_STEP, layer);
      if (useqStore.insertNote(p, n) < 0) { useq_ui_message(PSTR("SEGMENT FULL")); return; }
      select(n, seg);
      dRuler_ = true;                                    // the tape may be longer now
    }

    // index of the selected note in its segment (-1 if gone)
    USEQ_FLASHMEM int32_t selIndex(uint8_t& p) const {
      p = useqStore.tapeSegment(track(), selSeg_);
      if (p == USEQ_NONE) return -1;
      return useqStore.findNote(p, selNote_.step, selNote_.tick, selNote_.kind(), selNote_.note, selNote_.layer());
    }

    USEQ_FLASHMEM void deleteSel() {
      uint8_t p;
      const int32_t i = selIndex(p);
      if (i >= 0) useqStore.removeNoteAt(p, (uint16_t)i);
      sel_ = false;
      dNotes_ = true;
    }

    USEQ_FLASHMEM void changePitch(int8_t d) {
      uint8_t p;
      const int32_t i = selIndex(p);
      if (i < 0) { sel_ = false; return; }
      UseqNote n = selNote_;
      n.note = (uint8_t)clampi(n.note + d, 0, 127);
      const int32_t r = useqStore.replaceNoteAt(p, (uint16_t)i, n);
      if (r >= 0) { selNote_ = n; curPitch_ = n.note; }
      if (n.note < pLow_) pLow_ = n.note;
      if (n.note >= pLow_ + ROWS) pLow_ = (uint8_t)(n.note - ROWS + 1);
      previewNote(n);
      noteMessage();
      dNotes_ = true;
    }

    // in time by steps; into another segment when it crosses a boundary
    USEQ_FLASHMEM void moveTime(int8_t d) {
      uint8_t p;
      const int32_t i = selIndex(p);
      if (i < 0) { sel_ = false; return; }
      const int32_t a = (int32_t)selSeg_ * SEG_STEPS + selNote_.step + d;
      if (a < 0 || a >= (int32_t)MAX_STEPS) return;
      UseqNote n = selNote_;
      n.step = (uint8_t)(a % SEG_STEPS);
      const uint8_t seg = (uint8_t)(a / SEG_STEPS);
      if (seg == selSeg_) {
        if (useqStore.replaceNoteAt(p, (uint16_t)i, n) < 0) return;
      }
      else {
        const uint8_t q = useqStore.tapeEnsureSegment(track(), seg);
        if (q == USEQ_NONE || useqStore.insertNote(q, n) < 0) { useq_ui_message(PSTR("TAPE FULL")); return; }
        useqStore.removeNoteAt(p, (uint16_t)i);
        selSeg_ = seg;
      }
      selNote_ = n;
      curStep_ = (uint32_t)a;
      if (curStep_ < start_ || curStep_ >= start_ + vis()) { start_ = (uint32_t)(curStep_ / vis()) * vis(); dRuler_ = dLane_ = true; }
      dNotes_ = true;
    }

    USEQ_FLASHMEM void changeLen(int8_t d) {
      uint8_t p;
      const int32_t i = selIndex(p);
      if (i < 0) { sel_ = false; return; }
      const int32_t len = clampi((int32_t)selNote_.len + d * USEQ_TICKS_PER_STEP, USEQ_TICKS_PER_STEP / 4, 32000);
      if (useqStore.setNoteLength(p, (uint16_t)i, (uint16_t)len)) selNote_.len = (uint16_t)len;
      noteMessage();
      dNotes_ = true;
    }

    USEQ_FLASHMEM void changeVel(int8_t d) {
      uint8_t p;
      const int32_t i = selIndex(p);
      if (i < 0) { sel_ = false; return; }
      const uint8_t v = (uint8_t)clampi((int32_t)selNote_.vel + d * 8, 1, 127);
      if (useqStore.setNoteVelocity(p, (uint16_t)i, v)) selNote_.vel = v;
      noteMessage();
    }

    // ----------------------------------------- bottom: layer bar / edit row
    USEQ_FLASHMEM uint8_t tapeLayerBits() const {
      uint8_t bits = 0;
      for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS && bits != 0x0F; sg++) {
        const uint8_t p = useqStore.tapeSegment(track(), sg);
        if (p == USEQ_NONE) continue;
        const UseqNote* n = useqStore.notes(p);
        for (uint16_t i = 0; i < useqStore.noteCount(p) && bits != 0x0F; i++) bits |= (uint8_t)(1 << n[i].layer());
      }
      return bits;
    }

    bool bottomEdit_ = false;
    uint32_t bitsKey_ = 0;                                // tapes the layer bits were worked out for
    uint8_t  bits_ = 0;
    USEQ_FLASHMEM void drawBottom() {
      const bool edit = sel_ || autoSel_ >= 0;
      if (edit != bottomEdit_) {                          // the other row: clear the area first
        bottomEdit_ = edit;
        ug_fill(0, BAR_Y, W, H - BAR_Y, COLOR_BACKGROUND);
        for (uint8_t k = 0; k < 8; k++) cache_.forget(20 + k);
      }
      if (edit) {                                         // edit row: note or mute mark
        static const char* const ln[8] = { "DEL", "<", ">", "LEN-", "LEN+", "VEL-", "VEL+", "OK" };
        static const char* const la[8] = { "DEL", "<", ">", "LAY-", "LAY+", "M/U", "TAPE", "OK" };
        for (uint8_t i = 0; i < EDIT_N; i++)
          ug_field_c(cache_, 20 + i, spreadX(i, EDIT_N), BAR_Y + 1, spreadW(i, EDIT_N), BUTTON_H, autoSel_ >= 0 ? la[i] : ln[i],
            i == 0 ? COLOR_SYSTEXT : C_BTNTXT, i == 0 ? RED : C_BTN);
        return;
      }
      // which TAPEs / layers have notes: worked out again only when a tape changed
      uint32_t key = 0x811C9DC5UL ^ (uint32_t)(tape_ + 2) ^ ((uint32_t)track() << 8);
      for (uint8_t k = 0; k < (tape_ >= 0 ? USEQ_NUM_LAYERS : 1); k++) {
        const uint8_t tr = tape_ >= 0 ? useq_tape_store(k) : track();
        for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++) {
          const uint8_t p = useqStore.tapeSegment(tr, sg);
          if (p != USEQ_NONE) key = (key ^ (useqStore.version(p) + p * 7919UL + k)) * 16777619UL;
        }
      }
      if (key != bitsKey_ || !bitsKey_) {
        bitsKey_ = key ? key : 1;
        uint8_t bits = 0;
        if (tape_ >= 0) {                                 // TAPE mode: which TAPEs have notes
          for (uint8_t k = 0; k < USEQ_NUM_LAYERS; k++)
            if (useqStore.tapeLengthSteps(useq_tape_store(k)) > 0) bits |= (uint8_t)(1 << k);
        }
        else bits = tapeLayerBits();
        bits_ = bits;
      }
      const uint8_t bits = bits_;
      const uint8_t mutes = useqStore.song().tapeMute;   // TAPE1-4 muted
      for (uint8_t i = 0; i < 5; i++) {
        char b[8];
        uint16_t fg, bg;
        if (i < USEQ_NUM_LAYERS) {
          const bool act = layer_ == i, has = (bits >> i) & 1, muted = (mutes >> i) & 1;
          snprintf(b, sizeof(b), muted ? PSTR("T%u M") : PSTR("TAPE%u"), i + 1);
          if (act) { bg = kLayerColor[i]; fg = COLOR_BACKGROUND; }
          else if (muted) { bg = COLOR_BACKGROUND; fg = GREY2; }
          else if (has) { bg = GREY4; fg = kLayerColor[i]; }
          else { bg = GREY4; fg = GREY3; }
        }
        else {
          strcpy(b, PSTR("ALL"));
          const bool act = layer_ >= USEQ_NUM_LAYERS;
          bg = act ? COLOR_SYSTEXT : GREY4;
          fg = act ? COLOR_BACKGROUND : GREY1;
        }
        ug_field_c(cache_, 20 + i, lbX(i), BAR_Y + 1, 62, BUTTON_H, b, fg, bg);
      }
    }

    USEQ_FLASHMEM void bottomTouch(const UseqTouch& t) {
      if (sel_ || autoSel_ >= 0) {
        if (!(t.pressed || t.repeat)) return;
        const uint8_t i = spreadHit(t.x, EDIT_N);
        if (autoSel_ >= 0) {
          switch (i) {
          case 0: if (t.pressed) { useqStore.removeSongAutoAt((uint16_t)autoSel_); useq_ui_message("MUTE MARK DELETED"); autoSel_ = -1; } break;
          case 1: autoEdit(-1, 0, false, false); break;            // a step earlier (repeats while held)
          case 2: autoEdit(+1, 0, false, false); break;
          case 3: if (t.pressed) autoEdit(0, -1, false, false); break;
          case 4: if (t.pressed) autoEdit(0, +1, false, false); break;
          case 5: if (t.pressed) autoEdit(0, 0, true, false); break;
          case 6: if (t.pressed) autoEdit(0, 0, false, true); break;
          default: if (t.pressed) autoSel_ = -1; break;
          }
          dLane_ = true;
          dirty = true;
          return;
        }
        switch (i) {
        case 0: if (t.pressed) deleteSel(); break;
        case 1: moveTime(-1); break;
        case 2: moveTime(+1); break;
        case 3: changeLen(-1); break;
        case 4: changeLen(+1); break;
        case 5: changeVel(-1); break;
        case 6: changeVel(+1); break;
        default: if (t.pressed) { sel_ = false; dNotes_ = true; } break;
        }
        dirty = true;
        return;
      }
      const uint8_t i = (uint8_t)(t.x / 64);               // ALL starts at 258: 256-257 is its gap
      if (i > 4) return;
      if (t.pressed) { lbLong_ = false; return; }
      if (t.down && !lbLong_ && t.heldMs >= 600 && i < USEQ_NUM_LAYERS) {   // long press: mute / unmute the TAPE layer
        useqStore.song().tapeMute ^= (uint8_t)(1 << i);
        dLane_ = true;
        lbLong_ = true;
        dirty = true;
        return;
      }
      if (t.released && !lbLong_ && tape_ >= 0) {                           // TAPE mode: that TAPE
        if (i < USEQ_NUM_LAYERS) switchTape(i);
        lbLong_ = false;
        return;
      }
      if (t.released && !lbLong_) {                                         // tap: this layer
        layer_ = i < USEQ_NUM_LAYERS ? i : (uint8_t)USEQ_NUM_LAYERS;
        if (layer_ < USEQ_NUM_LAYERS) newLayer_ = layer_;
        dNotes_ = true;
        dirty = true;
      }
      if (t.released) lbLong_ = false;
    }
  };

  UseqTapeView s_tape;

}  // namespace

USEQ_FLASHMEM UseqView* useq_tape_view() { return &s_tape; }
USEQ_FLASHMEM void useq_tape_editor_set_layer(uint8_t layer) { s_tape.setLayer(layer); }
USEQ_FLASHMEM void useq_tape_editor_set_tape(int8_t tape) { s_tape.setTape(tape); }

