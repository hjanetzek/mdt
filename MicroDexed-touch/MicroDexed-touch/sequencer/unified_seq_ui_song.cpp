// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui_song.cpp : SONG and CHAIN tabs
//
//  SONG   rows x 16 tracks, each cell holds a chain number
//         header: PLAY  LOOP-S  LOOP-E  NO-LOOP  INS  DEL  COPY  PASTE  CHAIN
//  CHAIN  up to 16 slots: pattern, transpose, repeats, slot length
//         header: CHAIN  PLAY  NEW  CLONE  INS  DEL  COPY  PASTE  PATT
//
//  Encoders: R = up/down, L = left/right, press R = edit / toggle.
//  While editing: R = value, L = value in big steps, press = done.
//  Touch: tap = select, tap again = edit; bottom bar - + EDIT.
//  Tape tracks have no song cells (shown as ..).
//
//  Track mutes (SONG): the track number / note line above the grid.
//    tap = mute / unmute the track at once (MUTE shown in the note line,
//    the track's chain numbers dimmed). Encoder: R up past row 1 = the mute
//    row (L = track, press R = mute / unmute), R up again = header.
//    Mutes requested on LIVE > MTX at PATT / ROW blink until they switch.
// ============================================================================
#include "sequencer/unified_seq_config.h"
extern bool global_edit_state;
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_tools.h"
#include <stdio.h>

using namespace UseqLayout;

bool useq_ui_start_song_at(uint8_t recRow, uint8_t startRow);   // unified_seq_ui.cpp

namespace {

  constexpr int16_t HDR_Y = CONTENT_Y;           // 48
  constexpr int16_t BODY_Y = HDR_Y + 24;          // 72
  constexpr int16_t BAR_Y = H - 24;              // 216
  constexpr uint8_t HB_N = 9;                    // header buttons, spread over the full width (CHAIN: 9, SONG: 10)
  // n buttons with 2 px gaps over the full width: spread over W + 2 (one gap
  // more), so every button gets the same width +-1 px and the last one ends
  // at the right border (319). 9: 0 35 71 107 143 178 214 250 286
  USEQ_FLASHMEM inline int16_t hbX(uint8_t i, uint8_t n = HB_N) { return (int16_t)((int32_t)i * (W + 2) / n); }
  USEQ_FLASHMEM inline int16_t hbW(uint8_t i, uint8_t n = HB_N) { return hbX(i + 1, n) - hbX(i, n) - 2; }
  // the button at x (a touch in a gap counts for the button left of it)
  USEQ_FLASHMEM inline uint8_t hbHit(int16_t x, uint8_t n = HB_N) { return x < 0 ? 0xFF : spreadIndex(x, n, 2); }

  constexpr uint16_t C_CURSOR = DX_DARKCYAN;
  constexpr uint16_t C_EDIT = RED;
  constexpr uint16_t C_PLAY = MIDDLEGREEN;
  constexpr uint16_t C_BTN = GREY3;
  constexpr uint16_t C_BTNTXT = GREY1;

  USEQ_FLASHMEM inline int16_t clampi(int32_t v, int32_t lo, int32_t hi) { return (int16_t)(v < lo ? lo : (v > hi ? hi : v)); }

  // a header button with two text lines (5 characters each); uses the cache
  // slots idx and idx + 1
  USEQ_FLASHMEM void drawHeaderButton2(UseqDrawCache& c, uint16_t idx, uint8_t i, const char* l1, const char* l2,
    bool sel, bool edit, bool active, bool enabled = true, uint8_t n = HB_N) {
    uint16_t bg = C_BTN, fg = enabled ? C_BTNTXT : GREY2;
    if (active) { bg = RED; fg = COLOR_SYSTEXT; }
    if (sel) { bg = edit ? C_EDIT : C_CURSOR; fg = COLOR_SYSTEXT; }
    const int16_t x = hbX(i, n), w = hbW(i, n), h1 = BUTTON_H / 2;
    ug_field_c(c, idx, x, HDR_Y, w, h1, l1, fg, bg);
    ug_field_c(c, idx + 1, x, HDR_Y + h1, w, BUTTON_H - h1, l2, fg, bg);
  }

  // bottom bar: two info lines on the left, - + and EDIT/DONE on the right
  constexpr int16_t BB_MINUS_X = 196, BB_PLUS_X = 238, BB_EDIT_X = 280, BB_BTN_W = 40;   // - + EDIT: 40 px, 2 px gaps, EDIT ends at 319
  constexpr int16_t BB_UP_X = 108, BB_DN_X = 152, BB_SCR_W = 42;     // page up / down

  USEQ_FLASHMEM void drawBottomBar(UseqDrawCache& c, uint16_t idx, const char* line1, const char* line2,
    bool canChange, bool editing, const char* editLabel = nullptr) {
    ug_field(c, idx + 0, 0, BAR_Y + 2, BB_UP_X - 4, 10, line1, 2, 1, GREY1, COLOR_BACKGROUND);
    ug_field(c, idx + 1, 0, BAR_Y + 12, BB_UP_X - 4, 10, line2, 2, 1, GREY2, COLOR_BACKGROUND);
    ug_field_c(c, idx + 5, BB_UP_X, BAR_Y + 1, BB_SCR_W, BUTTON_H, PSTR("UP"), C_BTNTXT, C_BTN);
    ug_field_c(c, idx + 6, BB_DN_X, BAR_Y + 1, BB_SCR_W, BUTTON_H, PSTR("DN"), C_BTNTXT, C_BTN);
    ug_field_c(c, idx + 2, BB_MINUS_X, BAR_Y + 1, BB_BTN_W, BUTTON_H, "-", canChange ? C_BTNTXT : GREY2, canChange ? C_BTN : GREY4);
    ug_field_c(c, idx + 3, BB_PLUS_X, BAR_Y + 1, BB_BTN_W, BUTTON_H, "+", canChange ? C_BTNTXT : GREY2, canChange ? C_BTN : GREY4);
    ug_field_c(c, idx + 4, BB_EDIT_X, BAR_Y + 1, W - BB_EDIT_X, BUTTON_H, editLabel ? editLabel : (editing ? PSTR("DONE") : PSTR("EDIT")),
      COLOR_SYSTEXT, editing ? C_EDIT : C_BTN);
  }

  // static parts of the bottom bar (only on a full redraw)
  USEQ_FLASHMEM void drawBottomBarFrame() {
    ug_hline(0, BAR_Y, BB_UP_X - 4, GREY3);
    ug_fill(0, BAR_Y + 1, BB_UP_X - 4, 1, COLOR_BACKGROUND);
  }

  // 0 none, 1 minus, 2 plus, 3 edit, 4 up, 5 down
  USEQ_FLASHMEM uint8_t bottomBarHit(const UseqTouch& t) {
    if (t.y < BAR_Y) return 0;
    if (t.x >= BB_EDIT_X) return 3;
    if (t.x >= BB_PLUS_X) return 2;
    if (t.x >= BB_MINUS_X) return 1;
    if (t.x >= BB_DN_X && t.x < BB_DN_X + BB_SCR_W) return 5;   // page down
    if (t.x >= BB_UP_X && t.x < BB_UP_X + BB_SCR_W) return 4;   // page up
    return 0;
  }

}  // namespace

namespace {   // local: all methods are plain functions in flash

  // ============================================================================
  //  SONG
  // ============================================================================
  class UseqSongView : public UseqView {
  public:
    bool backToMenu() override {
      if (global_edit_state) { global_edit_state = false; dAll(); return true; }
      if (!hdrFocus_) { hdrFocus_ = true; trkFocus_ = false; dAll(); return true; }
      return false;
    }
    USEQ_FLASHMEM const char* label() const override { return PSTR("SONG"); }

    USEQ_FLASHMEM void enter() override { useq_ui_enter_part(false); global_edit_state = false; hdrFocus_ = false; trkFocus_ = false; delRow_ = -1; dAll(); }

    USEQ_FLASHMEM void draw(bool full) override {
      if (full) {
        ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
        cache_.clear();
        drawBottomBarFrame();
        dAll();
      }
      if (dHeader_) { dHeader_ = false; drawHeader(); }
      if (dGrid_) { dGrid_ = false; drawGrid(); }
      if (dBar_) { dBar_ = false; drawBar(); }
    }

    USEQ_FLASHMEM void periodic() override {
      if (delRow_ >= 0 && millis() - delMs_ > 3000) { delRow_ = -1; dHeader_ = true; }                // DEL ROW: SURE? is over
      if (!hdrFocus_ && !trkFocus_ && !global_edit_state && useq_glow_due(1)) drawRow(useqSel.row);   // GLOW: the cursor cell
      {                                                                    // track mutes (also set on LIVE > MTX / TRACK)
        uint32_t mk = 0;
        bool anyPend = false;
        for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) {
          if (useqStore.track(t).flags & USEQ_TRK_MUTE) mk |= 1UL << t;
          if (useqEngine.mutePending(t)) { mk |= 1UL << (t + 12); anyPend = true; }
        }
        if (anyPend && ((millis() / 300) & 1)) mk |= 1UL << 24;           // pending: blink
        if (mk != muteKey_) { muteKey_ = mk; dGrid_ = dBar_ = true; }
      }
      const uint16_t am = (uint16_t)(useq_ui_active_mask() & 0x0FFF);   // the SONG part
      if (am != actMask_) { actMask_ = am; dGrid_ = true; dirty = true; }   // cache: only changed numbers
      for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++)                       // a new note on a track
        if (useq_ui_note_on_count(t) != noteSeen_[t]) { noteSeen_[t] = useq_ui_note_on_count(t); drawNote(t); }
      const bool running = useq_running();
      const int16_t row = running && !useqEngine.tapeOnly() ? useqEngine.row() : -1;
      if (row != playRow_ || running != running_) {
        const int16_t old = playRow_;
        playRow_ = row;
        if (running != running_) { running_ = running; dHeader_ = true; dGrid_ = true; }   // notes: shown / cleared
        if (row >= 0 && !global_edit_state && !hdrFocus_ && (row < top_ || row >= top_ + ROWS)) {
          top_ = (uint8_t)(row > 2 ? row - 2 : 0);
          dGrid_ = true;
        }
        else {
          if (old >= 0) drawRow((uint8_t)old);
          if (row >= 0) drawRow((uint8_t)row);
        }
        dBar_ = true;
      }
      if (dHeader_ || dGrid_ || dBar_) dirty = true;
    }

    // MAM OLEDs / LED ring: the cell's chain (ring: -1 = empty .. last chain)
    USEQ_FLASHMEM bool hwInfo(UseqHwInfo& h) override {
      h.ring = false;
      const uint8_t t = useqSel.track;
      if (hdrFocus_) {
        static const char kHdr[HB_COUNT][11] PROGMEM = { "PLAY SONG", "LOOP START", "LOOP END", "NO LOOP", "INS ROW",
          "DEL ROW", "COPY ROWS", "PASTE ROWS", "NEW CHAIN", "CLONE CHN" };
        strcpy(h.l1, PSTR("SONG"));
        strlcpy(h.l2, kHdr[hbtn_ < HB_COUNT ? hbtn_ : 0], sizeof h.l2);
        return true;
      }
      if (trkFocus_) {
        snprintf(h.l1, sizeof h.l1, PSTR("TRACK %u"), (unsigned)(t + 1));
        strcpy(h.l2, isMuted(t) ? PSTR("MUTED") : PSTR("PLAYS"));
        return true;
      }
      {
        // l1 holds 11 characters: rows 100..255 drop the space ("ROW123TRK24")
        char l1[16];
        const unsigned row = (unsigned)useqSel.row + 1, trk = (unsigned)t + 1;
        if (row < 100)
          snprintf(l1, sizeof l1, PSTR("ROW%u TRK%u"), row, trk);
        else
          snprintf(l1, sizeof l1, PSTR("ROW%uTRK%u"), row, trk);
        strlcpy(h.l1, l1, sizeof h.l1);
      }
      if (isTape(t)) { strlcpy(h.l2, offGridMsg(t), sizeof h.l2); return true; }
      const uint8_t c = useqStore.songCell(useqSel.row, t);
      if (c == USEQ_NONE) strcpy(h.l2, PSTR("---"));
      else snprintf(h.l2, sizeof h.l2, PSTR("CHAIN %02u"), (unsigned)c);
      h.ring = true;
      h.v = c == USEQ_NONE ? -1 : c;
      h.lo = -1;
      h.hi = USEQ_NUM_CHAINS - 1;
      return true;
    }

    USEQ_FLASHMEM UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) override {
      UseqEncResult res = USEQ_ENC_DONE;
      if (hdrFocus_) res = headerEncoder(r, l);
      else if (trkFocus_) res = muteRowEncoder(r, l);
      else res = gridEncoder(r, l);
      if (dHeader_ || dGrid_ || dBar_) dirty = true;
      return res;
    }

    USEQ_FLASHMEM void touch(const UseqTouch& t) override {
      if (t.y >= BAR_Y) {
        if (!(t.pressed || t.repeat)) return;
        const uint8_t h = bottomBarHit(t);
        if (h == 3 && t.pressed) press();
        else if ((h == 1 || h == 2) && global_edit_state) change(h == 1 ? -1 : 1);
        else if ((h == 4 || h == 5) && (t.pressed || t.repeat)) pageBy(h == 4 ? -1 : 1);
        dirty = true;
        return;
      }
      if (!t.pressed) return;
      if (t.y < BODY_Y) {
                const uint8_t b = hbHit(t.x, HB_COUNT);
        if (b < HB_COUNT) {
          if (global_edit_state) global_edit_state = false;
          hdrFocus_ = true;
          hbtn_ = b;
          action(b);
          dAll();
        }
        dirty = true;
        return;
      }
      if (t.y < GRID_Y) {                         // track number / note line: mute / unmute
        if (t.x < COL_X) return;
        const uint8_t trk = (uint8_t)((t.x - COL_X) / COL_W);
        if (trk >= USEQ_SONG_TRACKS) return;
        if (global_edit_state) global_edit_state = false;
        hdrFocus_ = false;
        trkFocus_ = true;
        select(useqSel.row, trk);
        toggleMute(trk);
        dirty = true;
        return;
      }
      const uint8_t row = (uint8_t)(top_ + (t.y - GRID_Y) / ROW_H);
      if (row >= top_ + ROWS || t.x < COL_X) return;
      const uint8_t trk = (uint8_t)((t.x - COL_X) / COL_W);
      if (trk >= USEQ_SONG_TRACKS) return;
      hdrFocus_ = false;
      trkFocus_ = false;
      if (row == useqSel.row && trk == useqSel.track) {
        press();
      }
      else {
        global_edit_state = false;
        select(row, trk);
      }
      dirty = true;
    }

  private:
    static constexpr uint8_t ROWS = 9;
    static constexpr int16_t ROW_H = 13;
    // track numbers, then the note / drum each track plays (as the old song
    // page), then the song rows
    static constexpr int16_t NOTE_Y = BODY_Y + 9, NOTE_H = 10;
    static constexpr int16_t GRID_Y = NOTE_Y + NOTE_H;
    static constexpr int16_t COL_X = 20;
    static constexpr int16_t COL_W = 25;          // 12 tracks: 20 + 12 x 25 = 320, the last column ends at the right border
    static_assert(COL_X + USEQ_SONG_TRACKS * COL_W == W, "SONG grid ends at the right border");

    // 10 buttons, 30 px each: labels of at most 5 characters
    enum : uint8_t { HB_PLAY = 0, HB_LOOPS, HB_LOOPE, HB_NOLOOP, HB_INS, HB_DEL, HB_COPY, HB_PASTE, HB_NEW, HB_CLONE, HB_COUNT };

    uint8_t top_ = 0;
    bool    hdrFocus_ = false;
    bool    trkFocus_ = false;           // the mute row (track numbers) has the cursor
    uint32_t muteKey_ = 0xFFFFFFFF;      // mute / pending / blink state last drawn
    uint8_t hbtn_ = HB_PLAY;
    int16_t playRow_ = -1;
    bool    running_ = false;
    bool    dHeader_ = true, dGrid_ = true, dBar_ = true;
    uint8_t lastChain_[USEQ_SONG_TRACKS] = { 0 };
    uint16_t actMask_ = 0;
    uint8_t noteSeen_[USEQ_SONG_TRACKS] = { 0 };   // useq_ui_note_on_count() last drawn

    // what is on screen: header 0-8, track numbers 9-24, rows 25.., bar 205-209
    // header: 2 cache slots per button (two text lines)
    static constexpr uint16_t CI_HDR = 0, CI_TRK = CI_HDR + 2 * 10, CI_ROW = CI_TRK + 16, CI_ROWLEN = 18;
    static constexpr uint16_t CI_BAR = CI_ROW + ROWS * CI_ROWLEN, CI_NOTE = CI_BAR + 7, CI_N = CI_NOTE + USEQ_SONG_TRACKS;
    UseqDrawCache cache_{ CI_N };              // keys in PSRAM

    // clipboard: rows of 16 cells
    static constexpr uint8_t CLIP_MAX = 32;
    uint8_t clip_[CLIP_MAX][USEQ_SONG_TRACKS];
    uint8_t clipRows_ = 0;
    int16_t mark_ = -1;              // COPY: first press marks, second copies
    int16_t delRow_ = -1;            // DEL ROW: the row waiting for the second press (it has no UNDO)
    uint32_t delMs_ = 0;

    USEQ_FLASHMEM void dAll() { dHeader_ = dGrid_ = dBar_ = true; dirty = true; }

    // ---- track mutes ----
    USEQ_FLASHMEM bool isMuted(uint8_t t) const { return useqStore.track(t).flags & USEQ_TRK_MUTE; }
    USEQ_FLASHMEM void toggleMute(uint8_t t) {
      if (t >= USEQ_SONG_TRACKS) return;
      const bool m = !isMuted(t);
      useqEngine.requestMute(t, m, USEQ_MUTE_NOW);   // on this page: at once
      char b[20];
      snprintf(b, sizeof(b), PSTR("T%u %s"), t + 1, m ? PSTR("MUTED") : PSTR("PLAYS"));
      useq_ui_message(b);
      dGrid_ = dBar_ = true;
    }

    // the mute row: L = track, press R = mute / unmute, R down = grid, R up = header
    USEQ_FLASHMEM UseqEncResult muteRowEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      if (r.pressed) toggleMute(useqSel.track);
      if (l.turned) {
        const uint8_t t = (uint8_t)clampi((int32_t)useqSel.track + (int8_t)l.dir, 0, USEQ_SONG_TRACKS - 1);
        if (t != useqSel.track) select(useqSel.row, t);
      }
      if (r.turned) {
        trkFocus_ = false;
        if ((int8_t)r.dir < 0) hdrFocus_ = true;
        dHeader_ = dGrid_ = dBar_ = true;
      }
      return USEQ_ENC_DONE;
    }
    // TAPE and LIVE tracks are not in the song grid (their columns are locked)
    USEQ_FLASHMEM bool isTape(uint8_t t) const { return useqStore.track(t).mode != USEQ_TRACK_PATTERN; }
    USEQ_FLASHMEM const char* offGridMsg(uint8_t t) const { return useqStore.track(t).mode == USEQ_TRACK_LIVE ? PSTR("LIVE TRACK") : PSTR("TAPE TRACK"); }

    // UP / DN: a screen of rows
    USEQ_FLASHMEM void pageBy(int8_t d) {
      global_edit_state = false;
      hdrFocus_ = false;
      trkFocus_ = false;
      select((uint8_t)clampi((int32_t)useqSel.row + d * ROWS, 0, USEQ_SONG_ROWS - 1), useqSel.track);
      dHeader_ = dBar_ = true;
    }

    USEQ_FLASHMEM void select(uint8_t row, uint8_t trk) {
      const uint8_t oldRow = useqSel.row;
      useqSel.row = row;
      useqSel.track = trk;
      const uint8_t c = useqStore.songCell(row, trk);
      if (c != USEQ_NONE) useqSel.chain = c;
      (void)oldRow;
      if (row < top_) top_ = row;
      if (row >= top_ + ROWS) top_ = row - ROWS + 1;
      dGrid_ = true;                 // the cache redraws only the changed cells
      dBar_ = true;
      dHeader_ = true;               // CLONE: enabled on a cell with a chain
    }

    // ---- header ----
    USEQ_FLASHMEM void drawHeader() {
      const UseqSong& s = useqStore.song();
      static const char* const l1[HB_COUNT] = { "PLAY", "LOOP", "LOOP", "NO", "INS", "DEL", "COPY", "PASTE", "NEW", "CLONE" };
      static const char* const l2[HB_COUNT] = { "SONG", "START", "END", "LOOP", "ROW", "ROW", "ROWS", "ROWS", "CHAIN", "CHAIN" };
      for (uint8_t i = 0; i < HB_COUNT; i++) {
        const char* a1 = l1[i];
        const char* a2 = l2[i];
        bool active = false, enabled = true;
        if (i == HB_PLAY) {                     // PLAY ROW / PLAY LOOP: says where it starts
          if (useq_running()) { a1 = PSTR("STOP"); a2 = ""; active = true; }
          else a2 = s.loopStart != USEQ_NONE ? PSTR("LOOP") : PSTR("ROW");
        }
        if (i == HB_COPY && mark_ >= 0) { a2 = PSTR("HERE"); active = true; }   // marked: the last row next
        if (i == HB_DEL && delRow_ >= 0 && delRow_ == useqSel.row) { a1 = PSTR("SURE?"); active = true; }
        if (i == HB_PASTE) enabled = clipRows_ > 0;
        if (i == HB_NOLOOP) enabled = s.loopStart != USEQ_NONE || s.loopEnd != USEQ_NONE;
        if (i == HB_CLONE) enabled = !isTape(useqSel.track) && useqStore.songCell(useqSel.row, useqSel.track) != USEQ_NONE;
        drawHeaderButton2(cache_, CI_HDR + 2 * i, i, a1, a2, hdrFocus_ && hbtn_ == i, i == HB_DEL && active, active, enabled, HB_COUNT);
      }
    }

    // a new empty chain in the selected cell (also replacing the cell's chain)
    USEQ_FLASHMEM uint8_t newChainHere() {
      const uint8_t c = useqStore.findFreeChain();
      if (c == USEQ_NONE) { useq_ui_message(PSTR("NO FREE CHAIN")); return USEQ_NONE; }
      useqStore.setSongCell(useqSel.row, useqSel.track, c);
      lastChain_[useqSel.track] = c;
      return c;
    }

    // a copy of the cell's chain with its own copies of the patterns: a
    // variation that does not change the original where else it is used
    USEQ_FLASHMEM uint8_t cloneChainHere() {
      const uint8_t src = useqStore.songCell(useqSel.row, useqSel.track);
      if (src == USEQ_NONE) return newChainHere();
      const uint8_t c = useqStore.findFreeChain();
      if (c == USEQ_NONE) { useq_ui_message(PSTR("NO FREE CHAIN")); return USEQ_NONE; }
      const UseqChain orig = useqStore.chain(src);
      uint8_t from[USEQ_CHAIN_SLOTS], to[USEQ_CHAIN_SLOTS];   // a pattern used twice is copied once
      uint8_t mapped = 0;
      for (uint8_t i = 0; i < USEQ_CHAIN_SLOTS; i++) {
        const UseqChainSlot& sl = orig.slot[i];
        if (sl.pattern == USEQ_NONE) break;
        uint8_t np = USEQ_NONE;
        for (uint8_t k = 0; k < mapped; k++) if (from[k] == sl.pattern) np = to[k];
        if (np == USEQ_NONE) {
          np = useqStore.findFreePattern();
          if (np == USEQ_NONE || !useqStore.copyPattern(sl.pattern, np)) {
            useq_ui_message(PSTR("NO FREE PATTERN"));
            useqStore.clearChain(c);                             // nothing half done
            for (uint8_t k = 0; k < mapped; k++) useqStore.clearPattern(to[k]);
            return USEQ_NONE;
          }
          from[mapped] = sl.pattern;
          to[mapped++] = np;
        }
        useqStore.setChainSlot(c, i, np, sl.transpose, sl.layerMask, sl.repeat);
      }
      useqStore.setSongCell(useqSel.row, useqSel.track, c);
      lastChain_[useqSel.track] = c;
      return c;
    }

    USEQ_FLASHMEM void action(uint8_t b) {
      UseqSong& s = useqStore.song();
      const uint8_t row = useqSel.row;
      if (b != HB_DEL) delRow_ = -1;
      switch (b) {
      case HB_PLAY:                             // the selected row, or the loop start if a loop is set
        if (useq_running()) useq_stop();
        else {
          const uint8_t from = s.loopStart != USEQ_NONE ? s.loopStart : row;
          if (!useq_ui_start_song_at(row, from) && !useq_running()) useq_ui_message(PSTR("SONG IS EMPTY"));
        }
        break;
      case HB_LOOPS:
        s.loopStart = row;
        if (s.loopEnd != USEQ_NONE && s.loopEnd < row) s.loopEnd = row;
        useq_ui_message(PSTR("LOOP START"));
        break;
      case HB_LOOPE:
        s.loopEnd = row;
        if (s.loopStart == USEQ_NONE || s.loopStart > row) s.loopStart = row;
        useq_ui_message(PSTR("LOOP END"));
        break;
      case HB_NOLOOP:
        s.loopStart = s.loopEnd = USEQ_NONE;
        useq_ui_message(PSTR("NO LOOP"));
        break;
      case HB_INS:
        useqStore.insertSongRow(row);
        if (s.loopStart != USEQ_NONE && s.loopStart >= row && s.loopStart < USEQ_SONG_ROWS - 1) s.loopStart++;
        if (s.loopEnd != USEQ_NONE && s.loopEnd >= row && s.loopEnd < USEQ_SONG_ROWS - 1) s.loopEnd++;
        break;
      case HB_DEL:                              // all tracks, no UNDO: a second press within 3 s
        if (delRow_ != row || millis() - delMs_ > 3000) {
          delRow_ = row;
          delMs_ = millis();
          useq_ui_message(PSTR("PRESS AGAIN: DELETE ROW"));
          break;
        }
        delRow_ = -1;
        useqStore.deleteSongRow(row);
        if (s.loopStart != USEQ_NONE && s.loopStart > row) s.loopStart--;
        if (s.loopEnd != USEQ_NONE && s.loopEnd > row) s.loopEnd--;
        break;
      case HB_COPY:
        if (mark_ < 0) {
          mark_ = row;
          useq_ui_message(PSTR("GO TO LAST ROW"));
        }
        else {
          const uint8_t a = (uint8_t)(mark_ < row ? mark_ : row), z = (uint8_t)(mark_ < row ? row : mark_);
          clipRows_ = (uint8_t)((z - a + 1) > CLIP_MAX ? CLIP_MAX : (z - a + 1));
          for (uint8_t i = 0; i < clipRows_; i++)
            for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) clip_[i][t] = useqStore.songCell((uint8_t)(a + i), t);
          mark_ = -1;
          char m[20];
          snprintf(m, sizeof(m), PSTR("%u ROWS COPIED"), clipRows_);
          useq_ui_message(m);
        }
        break;
      case HB_PASTE:
        for (uint8_t i = 0; i < clipRows_ && row + i < USEQ_SONG_ROWS; i++)
          for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++)
            if (!isTape(t)) useqStore.setSongCell((uint8_t)(row + i), t, clip_[i][t]);
        if (clipRows_) useq_ui_message(PSTR("PASTED"));
        break;
      case HB_NEW:
      case HB_CLONE: {
        if (isTape(useqSel.track)) { useq_ui_message(offGridMsg(useqSel.track)); break; }
        const uint8_t c = b == HB_NEW ? newChainHere() : cloneChainHere();
        if (c == USEQ_NONE) break;
        useq_ui_message(b == HB_NEW ? PSTR("NEW CHAIN") : PSTR("CHAIN CLONED"));
        useqSel.chain = c;
        useq_ui_goto_tab(USEQ_TAB_CHAIN);
        return;
      }
      default: break;
      }
      dAll();
    }

    USEQ_FLASHMEM UseqEncResult headerEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      if (r.pressed) action(hbtn_);
      if (l.turned) {
        hbtn_ = (uint8_t)clampi((int32_t)hbtn_ + (int8_t)l.dir, 0, HB_COUNT - 1);
        dHeader_ = dBar_ = true;
      }
      if (r.turned && (int8_t)r.dir > 0) {
        hdrFocus_ = false;
        trkFocus_ = true;                      // the mute row first, then the grid
        dHeader_ = dGrid_ = dBar_ = true;
      }
      return USEQ_ENC_DONE;
    }

    // ---- grid: every cell is a cached field ----
    USEQ_FLASHMEM void drawRow(uint8_t row) {
      if (row < top_ || row >= top_ + ROWS) return;
      const uint8_t vis = row - top_;
      const uint16_t ci = CI_ROW + vis * CI_ROWLEN;
      const int16_t y = GRID_Y + vis * ROW_H;
      const UseqSong& s = useqStore.song();
      const bool playing = row == playRow_;
      const bool inLoop = s.loopStart != USEQ_NONE && row >= s.loopStart &&
        row <= (s.loopEnd == USEQ_NONE ? USEQ_SONG_ROWS - 1 : s.loopEnd);
      const bool selRow = row == useqSel.row && !hdrFocus_ && !trkFocus_;
      const uint16_t nbg = playing ? C_PLAY : COLOR_BACKGROUND;
      char b[8];
      ug_field(cache_, ci, 0, y, 2, ROW_H, "", 0, 0, COLOR_BACKGROUND, inLoop ? RED : nbg);   // loop range
      snprintf(b, sizeof(b), PSTR("%3u"), row + 1);
      ug_field(cache_, ci + 1, 2, y, COL_X - 2, ROW_H, b, 0, 3, selRow ? COLOR_SYSTEXT : GREY2, nbg);
      for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) {
        const uint8_t c = useqStore.songCell(row, t);
        const bool cur = selRow && t == useqSel.track;
        // every 2nd track (2, 4, 6 ...) in a very dark grey: half of GREY4
        // (RGB565 halved per channel), darker on every display variant
        constexpr uint16_t COL_DARK = (uint16_t)((GREY4 >> 1) & 0x7BEF);
        uint16_t bg = (t & 1) ? COL_DARK : COLOR_BACKGROUND;
        if (playing) bg = (t & 1) ? DARKGREEN : C_PLAY;
        const uint16_t glow = (cur && !global_edit_state) ? useq_glow_bg() : 0;   // GLOW: the cursor pulses
        if (cur) bg = global_edit_state ? C_EDIT : (glow ? glow : C_CURSOR);
        uint16_t fg = COLOR_SYSTEXT;
        int16_t tdx = 0;
        if (isTape(t)) { strcpy(b, useqStore.track(t).mode == USEQ_TRACK_LIVE ? PSTR("LV") : PSTR("TP")); fg = GREY3; tdx = 3; }
        else if (c == USEQ_NONE) { strcpy(b, PSTR("--")); fg = cur ? COLOR_SYSTEXT : GREY3; tdx = 3; }
        else {
          snprintf(b, sizeof(b), PSTR("%3u"), c);
          if (!cur && useqStore.chainLength(c) == 0) fg = RED;  // warning: chain without patterns
          else if (!cur && isMuted(t)) fg = GREY2;              // a muted track: dimmed
        }
        if (glow) fg = COLOR_BACKGROUND;
        ug_field(cache_, ci + 2 + t, COL_X + t * COL_W, y, COL_W, ROW_H, b, tdx, 3, fg, bg);
      }
    }

    USEQ_FLASHMEM void drawGrid() {
      for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) {
        const bool tape = isTape(t);
        const bool cur = t == useqSel.track;
        char b[4];
        if (tape) strcpy(b, useqStore.track(t).mode == USEQ_TRACK_LIVE ? PSTR("LV") : PSTR("TP"));
        else snprintf(b, sizeof(b), PSTR("%2u"), t + 1);
        const bool act = (actMask_ >> t) & 1;          // MIDI activity: red flash
        const bool focus = cur && trkFocus_;          // the mute row cursor
        uint16_t fg = act || cur ? COLOR_SYSTEXT : (tape ? COLOR_ARP : GREY2);
        uint16_t bg = act ? RED : COLOR_BACKGROUND;
        if (focus) { fg = COLOR_SYSTEXT; bg = C_CURSOR; }
        ug_field(cache_, CI_TRK + t, COL_X + t * COL_W, BODY_Y, COL_W, NOTE_Y - BODY_Y, b, 3, 1, fg, bg);
      }
      if (useqSel.row < top_) top_ = useqSel.row;
      if (useqSel.row >= top_ + ROWS) top_ = useqSel.row - ROWS + 1;
      for (uint8_t i = 0; i < ROWS; i++) drawRow(top_ + i);
      drawNotes();
    }

    // the note (note name) or drum (short sample name) each track played last;
    // while the song plays, blank when stopped
    // A muted track shows MUTE (red) instead of the note; a mute waiting for
    // its pattern end / row (set on LIVE > MTX) blinks
    USEQ_FLASHMEM void drawNote(uint8_t t) {
      char b[8] = "";
      const bool muted = isMuted(t), pend = useqEngine.mutePending(t);
      const bool blink = (muteKey_ >> 24) & 1;
      uint16_t fg, bg;
      if (muted || pend) {
        strcpy(b, PSTR("MUTE"));
        fg = COLOR_SYSTEXT;
        bg = pend ? (blink ? C_CURSOR : GREY3) : RED;
      }
      else {
        if (useq_running() && useq_ui_note_on_count(t)) useq_ui_last_note_label(t, b);
        const bool act = (actMask_ >> t) & 1;
        fg = act ? COLOR_SYSTEXT : GREY1;
        bg = act ? DX_DARKCYAN : COLOR_BACKGROUND;
      }
      if (trkFocus_ && t == useqSel.track && !muted && !pend) bg = C_CURSOR;   // cursor over both lines
      ug_field(cache_, CI_NOTE + t, COL_X + t * COL_W, NOTE_Y, COL_W, NOTE_H, b, (muted || pend) ? 0 : 2, 1, fg, bg);   // MUTE: 4 x 6 px
    }
    USEQ_FLASHMEM void drawNotes() {
      for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) { noteSeen_[t] = useq_ui_note_on_count(t); drawNote(t); }
    }

    USEQ_FLASHMEM void drawBar() {
      char a[40], b[40];
      const uint8_t row = useqSel.row, t = useqSel.track;
      const uint8_t c = useqStore.songCell(row, t);
      if (hdrFocus_) {
        static const char* const h[HB_COUNT] = {
          "", "LOOP START HERE", "LOOP END HERE", "PLAY WHOLE SONG",      // 17 chars fit
          "INSERT EMPTY ROW", "DELETE THIS ROW", "MARK FIRST, LAST", "PASTE ROWS HERE",
          "NEW EMPTY CHAIN", "COPY CHAIN+PATTS" };
        if (hbtn_ == HB_PLAY)
          snprintf(a, sizeof(a), PSTR("%s"), useqStore.song().loopStart != USEQ_NONE ? PSTR("PLAY FROM LOOP") : PSTR("PLAY FROM ROW"));
        else snprintf(a, sizeof(a), PSTR("%s"), h[hbtn_]);
        snprintf(b, sizeof(b), PSTR("SONG: %u ROWS"), useqStore.songLength());
      }
      else if (trkFocus_) {
        snprintf(a, sizeof(a), PSTR("T%u: %s"), t + 1, useqEngine.mutePending(t) ? PSTR("PENDING") : (isMuted(t) ? PSTR("MUTED") : PSTR("PLAYS")));
        snprintf(b, sizeof(b), PSTR("R PUSH: (UN)MUTE"));   // 17 chars fit
        drawBottomBar(cache_, CI_BAR, a, b, false, false, isMuted(t) ? PSTR("UNMUT") : PSTR("MUTE"));
        return;
      }
      else if (isTape(t)) {
        snprintf(a, sizeof(a), PSTR("T%u: TAPE TRACK"), t + 1);
        snprintf(b, sizeof(b), PSTR("NO SONG GRID"));
      }
      else {
        if (c == USEQ_NONE) snprintf(a, sizeof(a), PSTR("R%u T%u: EMPTY"), row + 1, t + 1);
        else snprintf(a, sizeof(a), PSTR("R%u T%u: CHAIN %u"), row + 1, t + 1, c);
        const uint16_t rl = useqEngine.lengthOfRow(row);
        if (c != USEQ_NONE)
          snprintf(b, sizeof(b), PSTR("%u SL, %u STEPS"), useqStore.chainLength(c), rl);
        else
          snprintf(b, sizeof(b), PSTR("ROW: %u STEPS"), rl);
      }
      drawBottomBar(cache_, CI_BAR, a, b, global_edit_state, global_edit_state);
    }

    USEQ_FLASHMEM void press() {
      if (hdrFocus_) { action(hbtn_); return; }
      if (trkFocus_) { toggleMute(useqSel.track); return; }
      const uint8_t row = useqSel.row, t = useqSel.track;
      if (isTape(t)) { useq_ui_message(offGridMsg(t)); return; }
      if (!global_edit_state && useqStore.songCell(row, t) == USEQ_NONE) {
        // start with the chain above in this track, or a free one
        uint8_t c = USEQ_NONE;
        for (int16_t r = row - 1; r >= 0 && c == USEQ_NONE; r--) c = useqStore.songCell((uint8_t)r, t);
        if (c == USEQ_NONE) c = lastChain_[t];
        useqStore.setSongCell(row, t, c);
        useqSel.chain = c;
      }
      global_edit_state = !global_edit_state;
      drawRow(row);
      dBar_ = true;
    }

    USEQ_FLASHMEM void change(int16_t d) {
      const uint8_t row = useqSel.row, t = useqSel.track;
      int16_t c = useqStore.songCell(row, t);
      if (c == USEQ_NONE) c = -1;
      // big steps stop at chain 0; one step below it empties the cell
      c = clampi((int32_t)c + d, d < -1 && c > 0 ? 0 : -1, USEQ_NUM_CHAINS - 1);
      useqStore.setSongCell(row, t, c < 0 ? (uint8_t)USEQ_NONE : (uint8_t)c);
      if (c >= 0) { useqSel.chain = (uint8_t)c; lastChain_[t] = (uint8_t)c; }
      drawRow(row);
      dBar_ = true;
    }

    USEQ_FLASHMEM UseqEncResult gridEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      if (r.pressed) press();
      if (global_edit_state) {
        if (r.turned) change((int8_t)r.dir);
        if (l.turned) change((int8_t)l.dir * 10);
        return USEQ_ENC_DONE;
      }
      if (r.turned) {
        if ((int8_t)r.dir < 0 && useqSel.row == 0) {          // up past row 1: the mute row
          trkFocus_ = true;
          dHeader_ = dGrid_ = dBar_ = true;
          return USEQ_ENC_DONE;
        }
        select((uint8_t)clampi((int32_t)useqSel.row + (int8_t)r.dir, 0, USEQ_SONG_ROWS - 1), useqSel.track);
      }
      if (l.turned) {
        const uint8_t t = (uint8_t)clampi((int32_t)useqSel.track + (int8_t)l.dir, 0, USEQ_SONG_TRACKS - 1);
        if (t != useqSel.track) {
          select(useqSel.row, t);
          dGrid_ = true;
        }
      }
      return USEQ_ENC_DONE;
    }
  };

  // ============================================================================
  //  CHAIN
  // ============================================================================

  class UseqChainView : public UseqView {
  public:
    USEQ_FLASHMEM const char* label() const override { return PSTR("CHAIN"); }
    // ENC_L: an edit ends first, then the focus goes to the chain bar (chain
    // number, PLAY, NEW ...), only from there to the tabs (as in SONG)
    bool backToMenu() override {
      if (global_edit_state) { global_edit_state = false; dAll(); dirty = true; return true; }
      if (!hdrFocus_) { hdrFocus_ = true; hbtn_ = HB_CHAIN; dAll(); dirty = true; return true; }
      return false;
    }

    USEQ_FLASHMEM void enter() override { useq_ui_enter_part(false); global_edit_state = false; hdrFocus_ = false; dAll(); }

    USEQ_FLASHMEM void draw(bool full) override {
      if (full) {
        ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
        cache_.clear();
        // Column caption. Chain slots can only reference SONG patterns (one
        // layer), so there are no layer columns. The freed space is used by a
        // per-slot SLOT column (length in steps = pattern.length x repeats).
        // STP still shows the raw pattern length, so the factor used for the
        // SLOT column remains visible.
        ug_text(2, BODY_Y + 1, PSTR("SL    PAT  TRSP   REP   SLOT STP"), GREY2, COLOR_BACKGROUND); //phtodo
        drawBottomBarFrame();
        dAll();
      }
      if (dHeader_) { dHeader_ = false; drawHeader(); }
      if (dRows_) { dRows_ = false; drawRows(); }
      if (dBar_) { dBar_ = false; drawBar(); }
    }

    USEQ_FLASHMEM void periodic() override {
      if (!hdrFocus_ && !global_edit_state && useq_glow_due(1)) drawRow(slot_);   // GLOW: the cursor field
      // activity of the tracks that play the chain on screen
      bool act = false;
      if (useq_running())
        for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++)
          if (useqEngine.trackPos(t).chain == useqSel.chain && useq_ui_track_active(t)) act = true;
      if (act != chainAct_) { chainAct_ = act; dRows_ = true; dirty = true; }
      int16_t ps = -1;
      if (useq_running()) {
        const UseqTrackPos p = useqEngine.trackPos(useqSel.track);
        if (p.chain == useqSel.chain) ps = p.slot;
        else for (uint8_t t = 0; t < USEQ_SONG_TRACKS && ps < 0; t++) {
          const UseqTrackPos q = useqEngine.trackPos(t);
          if (q.chain == useqSel.chain) ps = q.slot;
        }
      }
      const bool running = useq_running();
      if (ps != playSlot_ || running != running_) {
        const int16_t old = playSlot_;
        playSlot_ = ps;
        if (running != running_) { running_ = running; dHeader_ = true; }
        if (old >= 0) drawRow((uint8_t)old);
        if (ps >= 0) drawRow((uint8_t)ps);
      }
      if (dHeader_ || dRows_ || dBar_) dirty = true;
    }

    // MAM OLEDs / LED ring: the chain number (bar), a slot's PAT / TRSP / REP
    USEQ_FLASHMEM bool hwInfo(UseqHwInfo& h) override {
      h.ring = false;
      if (hdrFocus_) {
        static const char kHdr[HB_COUNT][11] PROGMEM = { "CHAIN", "PLAY", "NEW", "CLONE", "INS SLOT",
          "DEL SLOT", "COPY", "PASTE", "PATTERN" };
        strlcpy(h.l1, kHdr[hbtn_ < HB_COUNT ? hbtn_ : 0], sizeof h.l1);
        snprintf(h.l2, sizeof h.l2, PSTR("CHAIN %02u"), (unsigned)C());
        if (hbtn_ == HB_CHAIN) { h.ring = true; h.v = C(); h.lo = 0; h.hi = USEQ_NUM_CHAINS - 1; }
        return true;
      }
      if (slot_ >= len()) {
        snprintf(h.l1, sizeof h.l1, PSTR("SLOT %u"), (unsigned)(slot_ + 1));
        strcpy(h.l2, slot_ == len() ? PSTR("PUSH:NEW") : PSTR("---"));
        return true;
      }
      const UseqChainSlot& x = cs(slot_);
      static const char kCol[COLS][5] PROGMEM = { "PAT", "TRSP", "REP", "SLOT" };
      snprintf(h.l1, sizeof h.l1, PSTR("S%u %.4s"), (unsigned)(slot_ + 1), kCol[col_ < COLS ? col_ : 0]);   // names: 4 characters at most
      switch (col_) {
      case C_PAT:
        snprintf(h.l2, sizeof h.l2, PSTR("P%02u"), (unsigned)x.pattern);
        h.ring = true; h.v = x.pattern; h.lo = 0; h.hi = USEQ_USER_PATTERNS - 1;
        break;
      case C_TRSP:
        snprintf(h.l2, sizeof h.l2, PSTR("%+d"), (int)x.transpose);
        h.ring = true; h.v = x.transpose; h.lo = -48; h.hi = 48;
        break;
      case C_REP:
        snprintf(h.l2, sizeof h.l2, PSTR("%u"), (unsigned)x.repeat);
        h.ring = true; h.v = x.repeat; h.lo = 0; h.hi = 15;
        break;
      default:
        snprintf(h.l2, sizeof h.l2, PSTR("%u STEPS"), (unsigned)(useqStore.header(x.pattern).length * (x.repeat + 1)));
        break;
      }
      return true;
    }

    USEQ_FLASHMEM UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) override {
      UseqEncResult res = hdrFocus_ ? headerEncoder(r, l) : rowsEncoder(r, l);
      if (dHeader_ || dRows_ || dBar_) dirty = true;
      return res;
    }

    USEQ_FLASHMEM void touch(const UseqTouch& t) override {
      if (t.y >= BAR_Y) {
        if (!(t.pressed || t.repeat)) return;
        const uint8_t h = bottomBarHit(t);
        if (h == 3 && t.pressed) press();
        else if ((h == 1 || h == 2) && global_edit_state) change(h == 1 ? -1 : 1);
        else if ((h == 4 || h == 5) && (t.pressed || t.repeat)) {      // UP / DN: a screen of slots
          global_edit_state = false;
          hdrFocus_ = false;
          slot_ = (uint8_t)clampi((int32_t)slot_ + (h == 4 ? -VIS : VIS), 0, USEQ_CHAIN_SLOTS - 1);
          dRows_ = dBar_ = dHeader_ = true;
        }
        dirty = true;
        return;
      }
      if (!t.pressed) return;
      if (t.y < BODY_Y) {
                const uint8_t b = hbHit(t.x);
        if (b < HB_COUNT) {
          global_edit_state = false;
          hdrFocus_ = true;
          hbtn_ = b;
          if (b == HB_CHAIN) global_edit_state = true;      // number: change with - + or encoders
          else action(b);
          dAll();
        }
        dirty = true;
        return;
      }
      if (t.y < ROWS_Y) return;
      const uint8_t slot = (uint8_t)(top_ + (t.y - ROWS_Y) / ROW_H);
      if (slot >= top_ + VIS || slot >= USEQ_CHAIN_SLOTS) return;
      int8_t col = -1;
      for (int8_t c = 0; c < COLS; c++) if (t.x >= kColX[c] && t.x < kColX[c] + kColW[c]) col = c;
      if (col < 0) return;
      hdrFocus_ = false;
      if (slot == slot_ && col == col_) {
        press();
      }
      else {
        global_edit_state = false;
        const uint8_t old = slot_;
        slot_ = slot;
        col_ = (uint8_t)col;
        drawRow(old);
        drawRow(slot_);
        dBar_ = dHeader_ = true;
      }
      dirty = true;
    }

  private:
    static constexpr uint8_t VIS = 8;
    static constexpr int16_t ROW_H = 17;
    static constexpr int16_t ROWS_Y = BODY_Y + 10;
    // Chain slots can only reference SONG patterns (UseqStore::setChainSlot
    // rejects LIVE and TAPE patterns). A SONG pattern has one layer, so the
    // chain editor has no layer columns. The freed space is used by the
    // per-slot SLOT column (length in steps = pattern.length x repeats).
    enum : uint8_t { C_PAT = 0, C_TRSP, C_REP, C_LEN, COLS };
    // the fields of a row tile it without gaps
   //phtodo

    static constexpr int16_t kColX[COLS] = { 24, 68, 106, 142 };
    static constexpr int16_t kColW[COLS] = { 42, 36, 34, 22 };
    static constexpr int16_t STP_X = 180 - 12, PRV_X = 210;

    enum : uint8_t { HB_CHAIN = 0, HB_PLAY, HB_NEW, HB_CLONE, HB_INS, HB_DEL, HB_COPY, HB_PASTE, HB_PATT, HB_COUNT };

    uint8_t slot_ = 0, top_ = 0, col_ = C_PAT;
    bool    hdrFocus_ = false;
    uint8_t hbtn_ = HB_CHAIN;
    int16_t playSlot_ = -1;
    bool    chainAct_ = false;
    bool    running_ = false;
    bool    dHeader_ = true, dRows_ = true, dBar_ = true;
    UseqChain clip_;
    bool    hasClip_ = false;
    uint8_t lastPattern_ = 0;

    // what is on screen: header 0-8, rows 9.. (10 fields each), bar
    // header: 2 cache slots per button (two text lines)
    static constexpr uint16_t CI_HDR = 0, CI_ROW = CI_HDR + 2 * 9, CI_ROWLEN = 10;
    static constexpr uint16_t CI_BAR = CI_ROW + VIS * CI_ROWLEN, CI_N = CI_BAR + 7;
    UseqDrawCache cache_{ CI_N };              // keys in PSRAM

    USEQ_FLASHMEM void dAll() { dHeader_ = dRows_ = dBar_ = true; dirty = true; }
    USEQ_FLASHMEM uint8_t C() const { return useqSel.chain; }
    USEQ_FLASHMEM uint8_t len() const { return useqStore.chainLength(C()); }
    USEQ_FLASHMEM const UseqChainSlot& cs(uint8_t s) const { return useqStore.chain(C()).slot[s]; }

    // ---- header ----
    USEQ_FLASHMEM void drawHeader() {
      static const char* const l1[HB_COUNT] = { "CHAIN", "PLAY", "NEW", "CLONE", "INS", "DEL", "COPY", "PASTE", "EDIT" };
      static const char* const l2[HB_COUNT] = { "", "PATT", "PATT", "PATT", "SLOT", "SLOT", "CHAIN", "CHAIN", "PATT" };
      char cl[6];
      snprintf(cl, sizeof(cl), PSTR("%u"), C());
      const bool mine = useq_running() && useqEngine.playMode() == USEQ_PLAY_PATTERN;
      for (uint8_t i = 0; i < HB_COUNT; i++) {
        const char* a1 = l1[i];
        const char* a2 = i == HB_CHAIN ? cl : l2[i];
        bool active = false, enabled = true;
        if (i == HB_PLAY && mine) { a1 = PSTR("STOP"); active = true; }
        if (i == HB_PASTE) enabled = hasClip_;
        if ((i == HB_CLONE || i == HB_DEL || i == HB_PATT) && slot_ >= len()) enabled = false;
        drawHeaderButton2(cache_, CI_HDR + 2 * i, i, a1, a2, hdrFocus_ && hbtn_ == i, hdrFocus_ && hbtn_ == i && global_edit_state, active, enabled);
      }
    }

    USEQ_FLASHMEM uint8_t newPattern() {
      const uint8_t p = useqStore.findFreePattern();
      if (p == USEQ_NONE) useq_ui_message(PSTR("NO FREE PATTERN"));
      return p;
    }

    USEQ_FLASHMEM void action(uint8_t b) {
      const uint8_t c = C();
      switch (b) {
      case HB_CHAIN:
        global_edit_state = !global_edit_state;
        break;
      case HB_PLAY:
        // STOP only while a pattern plays (as the button says); the song playing: this pattern instead
        if (useq_running() && useqEngine.playMode() == USEQ_PLAY_PATTERN) useq_stop();
        else if (slot_ < len()) {
          if (useq_running()) useq_stop();
          useq_start_pattern(useqSel.track, cs(slot_).pattern);
        }
        else useq_ui_message(PSTR("NO PATTERN IN THIS SLOT"));
        break;
      case HB_NEW: {                     // fresh pattern: append or replace the slot's pattern
        const uint8_t p = newPattern();
        if (p == USEQ_NONE) break;
        if (slot_ >= len()) {
          slot_ = len();
          if (!useqStore.setChainSlot(c, slot_, p)) { useq_ui_message(PSTR("CHAIN FULL")); break; }
        }
        else {
          UseqChainSlot s = cs(slot_);
          useqStore.setChainSlot(c, slot_, p, s.transpose, s.layerMask, s.repeat);
        }
        {                                // the content type of the track's instrument
          const uint8_t ins = useqStore.track(useqSel.track).instrument;
          useqStore.header(p).viewHint = ins == USEQ_INS_DRUM ? USEQ_VIEW_DRUM
            : (ins == USEQ_INS_SYNTHDRUMS ? USEQ_VIEW_SDRUM : USEQ_VIEW_INST);
        }
        lastPattern_ = p;
        useqSel.pattern = p;
        useq_ui_message(PSTR("NEW PATTERN"));
        break;
      }
      case HB_CLONE: {                   // a copy of the slot's pattern, only for this slot
        if (slot_ >= len()) break;
        const uint8_t p = newPattern();
        if (p == USEQ_NONE) break;
        const UseqChainSlot s = cs(slot_);
        useqStore.copyPattern(s.pattern, p);
        useqStore.setChainSlot(c, slot_, p, s.transpose, s.layerMask, s.repeat);
        useqSel.pattern = p;
        useq_ui_message(PSTR("CLONED"));
        break;
      }
      case HB_INS:
        if (!useqStore.insertChainSlot(c, slot_ < len() ? slot_ : len(), slot_ < len() ? cs(slot_).pattern : lastPattern_))
          useq_ui_message(PSTR("CHAIN FULL"));
        break;
      case HB_DEL:
        if (slot_ < len()) useqStore.clearChainSlot(c, slot_);
        break;
      case HB_COPY:
        clip_ = useqStore.chain(c);
        hasClip_ = true;
        useq_ui_message(PSTR("CHAIN COPIED"));
        break;
      case HB_PASTE:
        if (hasClip_) {
          UseqLock lock;
          useqStore.chain(c) = clip_;
          useq_ui_message(PSTR("PASTED"));
        }
        break;
      case HB_PATT:
        if (slot_ < len()) {
          useqSel.pattern = cs(slot_).pattern;
          useq_ui_goto_tab(USEQ_TAB_PATT);
          return;
        }
        break;
      default: break;
      }
      // NEW / CLONE / INS / DEL / PASTE act on the slot: the cursor goes back
      // to the slot rows, so the changed slot is shown with the cursor
      if (b == HB_NEW || b == HB_CLONE || b == HB_INS || b == HB_DEL || b == HB_PASTE) {
        hdrFocus_ = false;
        global_edit_state = false;
      }
      dAll();
    }

    USEQ_FLASHMEM UseqEncResult headerEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      // chain number in edit: R = next / previous chain, L = 10 at a time,
      // press = done
      if (hbtn_ == HB_CHAIN && global_edit_state) {
        if (r.pressed) { global_edit_state = false; dAll(); return USEQ_ENC_DONE; }
        if (r.turned) change((int8_t)r.dir);
        if (l.turned) change((int8_t)l.dir * 10);
        return USEQ_ENC_DONE;
      }
      if (r.pressed) action(hbtn_);
      if (l.turned) {
        hbtn_ = (uint8_t)clampi((int32_t)hbtn_ + (int8_t)l.dir, 0, HB_COUNT - 1);
        dHeader_ = dBar_ = true;
      }
      if (r.turned && (int8_t)r.dir > 0) {
        hdrFocus_ = false;
        dHeader_ = dRows_ = dBar_ = true;      // was: dHeader_ = dGrid_ = dBar_ = true;
      }
      return USEQ_ENC_DONE;
    }

    // ---- rows: each column is a cached field ----
    USEQ_FLASHMEM void drawPreview(uint8_t s, int16_t y) {
      const int16_t w = W - PRV_X, h = ROW_H - 3; //phtodo
      ug_fill(PRV_X, y, W - PRV_X, ROW_H - 1, COLOR_BACKGROUND);
      ug_fill(PRV_X, y + 1, w, h, GREY4);
      if (s >= len()) return;
      const uint8_t p = cs(s).pattern;
      const UseqNote* n = useqStore.notes(p);
      const uint16_t cnt = useqStore.noteCount(p);
      const uint8_t l = useqStore.header(p).length;
      uint8_t lo, hi;
      if (!useq_pitch_range(useqStore, p, lo, hi)) return;
      if (hi - lo < 6) {                               // at least 6 semitones, around the middle
        int16_t l2 = (lo + hi) / 2 - 3;
        if (l2 < 0) l2 = 0;
        if (l2 > 121) l2 = 121;
        lo = (uint8_t)l2;
        hi = (uint8_t)(l2 + 6);
      }
      for (uint16_t i = 0; i < cnt; i++) {
        if (!useq_kind_is_note(n[i].kind()) || n[i].step >= l) continue;
        const int16_t x = PRV_X + (int16_t)((int32_t)n[i].step * (w - 2) / l);
        if (n[i].note < lo || n[i].note > hi) continue;
        int16_t yy = y + 1 + h - 2 - (int16_t)((int32_t)(n[i].note - lo) * (h - 3) / (hi - lo));
        if (yy < y + 1) yy = y + 1;                     // never outside the row
        if (yy > y + h - 1) yy = y + h - 1;
        ug_fill(x, yy, 2, 2, COLOR_PITCHSMP);
      }
    }

    USEQ_FLASHMEM void drawRow(uint8_t s) {
      if (s < top_ || s >= top_ + VIS) return;
      const uint8_t vis = s - top_;
      const uint16_t ci = CI_ROW + vis * CI_ROWLEN;
      const int16_t y = ROWS_Y + vis * ROW_H, h = ROW_H - 1;
      const bool used = s < len();
      const bool next = s == len();                  // the slot where a new pattern goes
      const bool curRow = s == slot_ && !hdrFocus_;
      const bool playing = s == playSlot_;
      const uint16_t rbg = curRow ? GREY4 : COLOR_BACKGROUND;
      char b[10];
      snprintf(b, sizeof(b), PSTR("%2u"), s + 1);
      const bool act = playing && chainAct_;            // MIDI activity of this chain: red flash
      ug_field(cache_, ci, 0, y, kColX[0], h, b, 3, 4, act ? COLOR_SYSTEXT : (used ? GREY1 : GREY3),
        act ? RED : (playing ? C_PLAY : rbg));
      for (uint8_t c = 0; c < COLS; c++) {
        const bool cur = curRow && c == col_;
        uint16_t fg = used ? COLOR_SYSTEXT : GREY3;
        const uint16_t glow = (cur && !global_edit_state) ? useq_glow_bg() : 0;   // GLOW: the cursor pulses
        uint16_t bg = cur ? (global_edit_state ? C_EDIT : (glow ? glow : C_CURSOR)) : rbg;
        if (glow) fg = COLOR_BACKGROUND;
        b[0] = 0;
        if (!used) {
          if (c == C_PAT && next) strcpy(b, PSTR("---"));
        }
        else {
          const UseqChainSlot& x = cs(s);
          switch (c) {
          case C_PAT:  snprintf(b, sizeof(b), "%3u", x.pattern); break;
          case C_TRSP: snprintf(b, sizeof(b), "%+d", x.transpose); break;
          case C_REP:  snprintf(b, sizeof(b), "x%u", x.repeat + 1); break;
          case C_LEN:  // slot length in steps: pattern length x repeats. Derived, not editable.
            snprintf(b, sizeof(b), PSTR("%u"), (unsigned)useqStore.header(x.pattern).length * (x.repeat + 1));
            if (!cur) fg = GREY2;
            break;
          }
        }
        ug_field(cache_, ci + 1 + c, kColX[c], y, kColW[c], h, b, 3, 4, glow ? COLOR_BACKGROUND : (cur ? COLOR_SYSTEXT : fg), bg);
      }
      // STP: raw pattern length in steps (factor used by the SLOT column)
      if (used) snprintf(b, sizeof(b), PSTR("%3u"), useqStore.header(cs(s).pattern).length);
      else b[0] = 0;
      //ug_field(cache_, ci + 8, STP_X, y, PRV_X - STP_X, h, b, 2, 4, GREY2, rbg);
      ug_field(cache_, ci + 8, STP_X, y, PRV_X - STP_X - 2, h, b, 2, 4, GREY2, rbg);
      // preview: only when the pattern or its content changed
      uint32_t key = used ? useq_hash_u32(cs(s).pattern, useqStore.version(cs(s).pattern)) : 0xFFFF0000UL;
      key = useq_hash_u32(key, (uint32_t)y);
      if (cache_.changed(ci + 9, key)) drawPreview(s, y);
    }

    USEQ_FLASHMEM void drawRows() {
      if (slot_ < top_) top_ = slot_;
      if (slot_ >= top_ + VIS) top_ = slot_ - VIS + 1;
      for (uint8_t i = 0; i < VIS; i++) drawRow(top_ + i);
    }

    USEQ_FLASHMEM void drawBar() {
      char a[40], b[40];
      const uint8_t c = C();
      uint16_t steps = 0;
      for (uint8_t s = 0; s < len(); s++) steps += (uint16_t)useqStore.header(cs(s).pattern).length * (cs(s).repeat + 1);
      if (hdrFocus_) {
        static const char* const h[HB_COUNT] = {
          "CHAIN NUMBER", "LOOP SLOT PATTERN", "NEW EMPTY PATTERN",                  // 17 chars fit
          "OWN PATTERN COPY", "INSERT A SLOT", "DELETE THIS SLOT", "COPY WHOLE CHAIN",
          "PASTE CHAIN HERE", "EDIT SLOT PATTERN" };
        snprintf(a, sizeof(a), PSTR("%s"), h[hbtn_]);
      }
      else if (col_ == C_LEN && slot_ < len()) {
        const UseqChainSlot& x = cs(slot_);
        const uint16_t pl = useqStore.header(x.pattern).length;
        snprintf(a, sizeof(a), PSTR("SLOT LENGTH: %u x %u = %u"), pl, x.repeat + 1, pl * (x.repeat + 1));
      }
      else if (slot_ < len()) {
        const UseqChainSlot& x = cs(slot_);
        static const char* const st[USEQ_VIEW_COUNT] = { "DRUM", "INST", "CHORD", "SLICE", "LIVE", "SDRUM" };
        const uint8_t vh = useqStore.header(x.pattern).viewHint;
        snprintf(a, sizeof(a), PSTR("S%u P%u %s %uEV"), slot_ + 1, x.pattern, st[vh < USEQ_VIEW_COUNT ? vh : 1],
          useqStore.noteCount(x.pattern));
      }
      else if (slot_ == len()) {
        snprintf(a, sizeof(a), PSTR("PRESS = PATTERN"));
      }
      else {
        snprintf(a, sizeof(a), PSTR("SLOTS IN TURN"));
      }
      if (useqStore.chainInUse(c)) snprintf(b, sizeof(b), PSTR("C%u: %uSL %uST"), c, len(), steps);
      else snprintf(b, sizeof(b), PSTR("C%u: NOT IN SONG"), c);
      const bool canChange = global_edit_state && (hdrFocus_ || col_ == C_PAT || col_ == C_TRSP || col_ == C_REP);
      drawBottomBar(cache_, CI_BAR, a, b, canChange, global_edit_state);
    }

    USEQ_FLASHMEM void press() {
      if (hdrFocus_) { action(hbtn_); return; }
      const uint8_t c = C();
      if (slot_ > len()) { useq_ui_message(PSTR("FILL SLOTS IN ORDER")); return; }
      if (col_ == C_LEN) return;                   // SLOT length is derived, not editable
      if (slot_ == len()) {                        // first edit of the next slot: last used pattern
        if (col_ != C_PAT) return;
        if (!useqStore.setChainSlot(c, slot_, lastPattern_)) { useq_ui_message(PSTR("CHAIN FULL")); return; }
      }
      global_edit_state = !global_edit_state;
      drawRow(slot_);
      dBar_ = dHeader_ = true;
    }

    USEQ_FLASHMEM void change(int16_t d) {
      const uint8_t c = C();
      if (hdrFocus_ && hbtn_ == HB_CHAIN) {
        useqSel.chain = (uint8_t)clampi((int32_t)c + d, 0, USEQ_NUM_CHAINS - 1);
        slot_ = 0;
        dAll();
        return;
      }
      if (slot_ >= len()) return;
      UseqChainSlot x = cs(slot_);
      switch (col_) {
      case C_PAT: {
        int16_t p = x.pattern;                   // stops at the first / last one (DEL SLOT removes a slot)
        const int8_t step = d > 0 ? 1 : -1;
        for (int16_t n = 0; n < (d > 0 ? d : -d); n++) {
          int16_t q = p;
          do { q += step; } while (q >= 0 && q < USEQ_USER_PATTERNS && useqStore.patternIsHidden((uint8_t)q));
          if (q < 0 || q >= USEQ_USER_PATTERNS) break;
          p = q;
        }
        x.pattern = (uint8_t)p;
        lastPattern_ = x.pattern;
        useqSel.pattern = x.pattern;
        break;
      }
      case C_TRSP: x.transpose = (int8_t)clampi((int32_t)x.transpose + d, -48, 48); break;
      case C_REP:  x.repeat = (uint8_t)clampi((int32_t)x.repeat + d, 0, 15); break;
      case C_LEN:  return;                       // SLOT length is derived, not editable
      default:     return;
      }
      useqStore.setChainSlot(c, slot_, x.pattern, x.transpose, x.layerMask, x.repeat);
      drawRow(slot_);
      dBar_ = true;
    }

    USEQ_FLASHMEM UseqEncResult rowsEncoder(const EncoderEvents& r, const EncoderEvents& l) {
      if (r.pressed) press();
      if (global_edit_state) {
        if (r.turned) change((int8_t)r.dir);
        if (l.turned) change((int8_t)l.dir * (col_ == C_TRSP ? 12 : 10));
        return USEQ_ENC_DONE;
      }
      if (r.turned) {
        slot_ = (uint8_t)clampi((int32_t)slot_ + (int8_t)r.dir, 0, USEQ_CHAIN_SLOTS - 1);
        dRows_ = dBar_ = dHeader_ = true;
      }
      if (l.turned) {
        col_ = (uint8_t)clampi((int32_t)col_ + (int8_t)l.dir, 0, COLS - 1);
        drawRow(slot_);
        dBar_ = true;
      }
      return USEQ_ENC_DONE;
    }
  };

}  // namespace


constexpr int16_t UseqChainView::kColX[UseqChainView::COLS];
constexpr int16_t UseqChainView::kColW[UseqChainView::COLS];

static UseqSongView  s_song;
static UseqChainView s_chain;
USEQ_FLASHMEM UseqView* useq_song_view() { return &s_song; }
USEQ_FLASHMEM UseqView* useq_chain_view() { return &s_chain; }

