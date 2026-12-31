// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui_patt.cpp : the PATT tab - pattern editors
//
//  Header (touch buttons, 22 px):
//    PAT  TRACK  LEN  VIEW  LAYER  OPT  PLAY  TOOLS  UNDO
//  The sound comes from the TRACK (its instrument), the pattern style only
//  chooses the editor and the kind of notes entered (TYPE button in TRK).
//  Views (VIEW):
//    TRK   tracker: up to 3 notes and 2 FX per row are shown, "+n" opens
//          the step editor with every event and FX of that step
//    GRID  drum grid (drum pattern: one row per drum sound) or note grid
//    ROLL  piano roll with a controller lane (pitch bend, pressure, any CC)
//  Info bar: the cell under the cursor, key detection, where the pattern
//  is used.
//
//  Encoders everywhere: R = up/down, L = left/right, press R = edit / act.
//  While editing: R = value, L = value in big steps.
//  Colors (live sequencer): dark cyan = cursor, red = editing,
//  green = playing.
// ============================================================================
#include "engines.h"
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_record.h"
#include "sequencer/unified_seq_input.h"
#include "sequencer/unified_seq_tools.h"
#include "touch.h"
#include "touchbutton.h"
#include "virtualkeyboard.h"
#include <stdio.h>

extern ts_t ts;
#include <ctype.h>
extern bool global_edit_state;
using namespace UseqLayout;

namespace {

  // ---------------------------------------------------------------------------
  //  Layout
  // ---------------------------------------------------------------------------
  constexpr int16_t HDR_Y = CONTENT_Y;              // 48
  constexpr int16_t HDR_H = 24;
  constexpr int16_t BODY_Y = HDR_Y + HDR_H;          // 72
  constexpr int16_t INFO_H = 12;
  constexpr int16_t INFO_Y = H - INFO_H;             // 228
  constexpr int16_t BODY_H = INFO_Y - BODY_Y;        // 156

  constexpr uint16_t C_CURSOR = DX_DARKCYAN;
  constexpr uint16_t C_EDIT = RED;
  constexpr uint16_t C_PLAY = MIDDLEGREEN;
  constexpr uint16_t C_ROW = GREY4;               // row of the cursor
  constexpr uint16_t C_BTN = GREY3;
  constexpr uint16_t C_BTNTXT = GREY1;

  // layer colors of the Live Sequencer (ui_liveseq_pianoroll.cpp layerColors)
  // layer colors; COLOR_PITCHSMP is only for pitched samples (as the old editors)
  const uint16_t kLayerColor[USEQ_NUM_LAYERS] = { COLOR_ARP, COLOR_CHORDS, COLOR_DRUMS, COLOR_INSTR };

  enum Sub : uint8_t { SUB_TRK = 0, SUB_GRID, SUB_ROLL, SUB_COUNT };
  const char* const kSubNames[SUB_COUNT] = { "TRK", "GRID", "ROLL" };

  // Fields the header can contain. Which of them are actually present in the
  // current mode is decided by hdrFieldW() / hdrVisible(); every field keeps
  // its own ID so headerLines() / headerPress() / headerChange() stay simple.
  enum HField : uint8_t {
    HF_PAT = 0,     // pattern number (all modes)
    HF_TRACK,       // preview instrument of the pattern (auto / by hand), R: sound, L: track
    HF_LEN,         // pattern length (all modes)
    HF_VIEW,        // editor: TRK / GRID / ROLL (all modes)
    HF_LAYER,       // LIVE patterns only: L1..L4 / L ALL
    HF_MOD,         // mode-specific field:
    //   TRK:  CLEAR    (SONG and LIVE)
    //   GRID: PAGE     (all / 16 steps)
    //   ROLL: GRID     (quantize grid)
    HF_PLAY,        // PLAY / STOP (all modes)
    HF_TOOLS,       // TOOLS (all modes)
    HF_UNDO,        // UNDO (all modes)
    HF_COUNT
  };
  // Per-field widths: HF_PAT is wider to show "P042*" (pattern number + LIVE marker).
  // kHdrX[f] is the left edge of field f; kHdrX[HF_COUNT] is the right edge.
  // Total: 314 px, fits the 320 px display with 6 px to spare.
  // Header layout. HF_OPT is kept for GRID (ALL / 16 steps) and ROLL (grid),
  // but is narrower now. In TRK mode its only job was the (removed) follow
  // toggle, so it stays but has no effect there. HF_CLR clears the current
  // tracker step (see headerPress).
  // Each mode has its own layout. Fields that are in a mode keep the same
  // column in every mode they appear in, so muscle memory carries over:
  //   PAT    0..34   (34)
  //   TRACK 34..84   (50)
  //   LEN   84..112  (28)
  //   VIEW 112..142  (30)
  //   LAYER 142..174 (32)   only in LIVE patterns
  //   MOD   174..234 (60)   TRK: CLEAR, GRID: PAGE, ROLL: GRID
  //   PLAY  234..262 (28)   (274 in the LIVE-TRK layout, see below)
  //   TOOLS 262..292 (30)   (294 in the LIVE-TRK layout)
  //   UNDO  292..320 (28)   (318 in the LIVE-TRK layout)
  //
  // In LIVE-TRK the CLEAR button sits where MOD sits, and PLAY/TOOLS/UNDO
  // are the same width but start 40 px later to leave room for the
  // layer button's own gap:
  //   CLEAR 174..234, PLAY 274..302, TOOLS 294..324? -> not used, see below.
  //
  // Concretely, for every mode:

  // SONG, TRK    PAT TRACK LEN VIEW CLEAR PLAY TOOLS UNDO         (8 fields)
  static constexpr int16_t kHdrSongTrk[HF_COUNT + 1] = {
    0, 34, 84, 112, 142, 174, 234, 262, 292, 320
  };
  // SONG, GRID   PAT TRACK LEN VIEW PAGE  PLAY TOOLS UNDO         (8 fields)
  static constexpr int16_t kHdrSongGrid[HF_COUNT + 1] = {
    0, 34, 84, 112, 142, 174, 234, 262, 292, 320
  };
  // SONG, ROLL   PAT TRACK LEN VIEW GRID  PLAY TOOLS UNDO         (8 fields)
  static constexpr int16_t kHdrSongRoll[HF_COUNT + 1] = {
    0, 34, 84, 112, 142, 174, 234, 262, 292, 320
  };
  // LIVE, TRK    PAT TRACK LEN VIEW LAYER CLEAR PLAY TOOLS UNDO    (9 fields)
  static constexpr int16_t kHdrLiveTrk[HF_COUNT + 1] = {
    0, 34, 84, 112, 142, 174, 234, 262, 292, 320
  };
  // LIVE, GRID   PAT TRACK LEN VIEW LAYER PAGE  PLAY TOOLS UNDO    (9 fields)
  static constexpr int16_t kHdrLiveGrid[HF_COUNT + 1] = {
    0, 34, 84, 112, 142, 174, 234, 262, 292, 320
  };
  // LIVE, ROLL   PAT TRACK LEN VIEW LAYER GRID  PLAY TOOLS UNDO    (9 fields)
  static constexpr int16_t kHdrLiveRoll[HF_COUNT + 1] = {
    0, 34, 84, 112, 142, 174, 234, 262, 292, 320
  };
  //inline int16_t hdrFieldW(uint8_t f) { return kHdrX[f + 1] - kHdrX[f]; }

  const char* const kFxLong[USEQ_FX_COUNT] = {
    "NONE", "REVERB SEND", "DELAY 1 SEND", "DELAY 2 SEND", "CHORUS", "PANORAMA", "VOLUME",
    "TRANSPOSE", "GATE LENGTH", "HOLD", "ARP STOP", "ARP STYLE", "ARP SPEED", "ARP LENGTH",
    "ARP MAX NOTES", "ARP OCTAVE", "ARP VELOCITY", "ARP EUCLID", "ARP EUCL.OFFSET", "ARP RESET",
    "VOICE +1", "VOICE -1", "VOICE", "BANK", "POOL", "VOICE RESET", "INSTRUMENT"
  };

  // ---------------------------------------------------------------------------
  //  Small helpers
  // ---------------------------------------------------------------------------
  USEQ_FLASHMEM inline int16_t clampi(int32_t v, int32_t lo, int32_t hi) { return (int16_t)(v < lo ? lo : (v > hi ? hi : v)); }

  USEQ_FLASHMEM uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
  }

  // velocity: dark green .. bright green
  USEQ_FLASHMEM uint16_t velColor(uint8_t vel) {
    const uint8_t g = (uint8_t)(70 + (uint16_t)vel * 185 / 127);
    return rgb565(0, g, (uint8_t)(g / 4));
  }

  // a color dimmed by velocity: 35 % at velocity 1 .. 100 % at 127
  USEQ_FLASHMEM uint16_t velShade(uint16_t c, uint8_t vel) {
    const uint16_t f = (uint16_t)(90 + (uint16_t)vel * 165 / 127);   // 90..255
    const uint16_t r = (uint16_t)(((c >> 11) & 0x1F) * f / 255);
    const uint16_t g = (uint16_t)(((c >> 5) & 0x3F) * f / 255);
    const uint16_t b = (uint16_t)((c & 0x1F) * f / 255);
    return (uint16_t)((r << 11) | (g << 5) | b);
  }

  USEQ_FLASHMEM void drumShort(uint8_t note, char* out, uint8_t n) {
    const char* name = useq_drum_name(note);
    uint8_t i = 0;
    for (; i < n && name[i]; i++) out[i] = (char)toupper((unsigned char)name[i]);
    if (i == 0) { ug_note_name(note, out); return; }
    for (; i < n; i++) out[i] = ' ';
    out[n] = 0;
  }

  USEQ_FLASHMEM void destShort(uint8_t dest, char* out) {
    const int8_t e = engine_by_useq_any(dest);   // an internal instrument: the engine table (engines.h)
    if (useq_ins_is_vsc(dest)) strcpy(out, engine_vsc_name((uint8_t)useq_ins_vsc(dest), true));   // upstream's
    else if (e >= 0) strcpy(out, engine_get(e)->short_name);
    else if (dest >= USEQ_DEST_USB_BASE && dest < USEQ_DEST_USB_BASE + 16) sprintf(out, PSTR("U%u"), dest - USEQ_DEST_USB_BASE + 1);
    else if (dest >= USEQ_DEST_DIN_BASE && dest < USEQ_DEST_DIN_BASE + 16) sprintf(out, PSTR("D%u"), dest - USEQ_DEST_DIN_BASE + 1);
    else if (dest >= USEQ_DEST_INT_BASE && dest < USEQ_DEST_INT_BASE + 16) sprintf(out, PSTR("I%u"), dest - USEQ_DEST_INT_BASE + 1);
    else strcpy(out, PSTR("CV"));
  }

  USEQ_FLASHMEM bool cmdAllowed(uint8_t style, uint8_t cmd) {
    if (cmd >= USEQ_FX_COUNT) return false;
    const bool arp = cmd >= USEQ_FX_ARP_STOP && cmd <= USEQ_FX_ARP_RESET;
    const bool voice = cmd >= USEQ_FX_VOICE_UP && cmd <= USEQ_FX_VOICE_CLR;
    if (useq_view_is_hits(style)) return !arp && !voice;
    if (style == USEQ_VIEW_INST || style == USEQ_VIEW_SLICE) return !arp;
    return true;
  }

  USEQ_FLASHMEM void fxValueText(uint8_t cmd, uint8_t val, char* out) {
    switch (cmd) {
    case USEQ_FX_TRN:       sprintf(out, "%+d", (int)val - 48); break;
    case USEQ_FX_PAN:       sprintf(out, "%+d", (int)val - 64); break;
    case USEQ_FX_VOICE_SEL: sprintf(out, "%u", val + 1); break;
    case USEQ_FX_ARP_OCT:   sprintf(out, "%+d", (int)val - 2); break;
    case USEQ_FX_INS:       useq_dest_name(val, out); break;
    case USEQ_FX_VOICE_UP: case USEQ_FX_VOICE_DN: case USEQ_FX_VOICE_CLR: out[0] = 0; break;
    default:                sprintf(out, PSTR("%u"), val); break;
    }
  }

}  // namespace

namespace {   // local: all methods are plain functions in flash

  // ============================================================================
  //  The view
  // ============================================================================
  // piano roll: what one edit step changes
  enum RlEditKind : uint8_t { RK_POS = 0, RK_LEN, RK_PITCH, RK_VEL, RK_LAYER, RK_DEL };

  class UseqPattView : public UseqView {
  public:
    USEQ_FLASHMEM const char* label() const override { return PSTR("PATT"); }
    void enter() override;
    void leave() override;
    bool backToMenu() override {
      if (tools_) { tools_ = false;  dFull_ = true; dirty = true; return true; }
      if (detail_) { detail_ = false; dFull_ = true; dirty = true; return true; }
      if (global_edit_state) {
        leaveEdit();                             // tracker / grid / roll edit ends
        dBody_ = dInfo_ = true;                  // repaint the active subview
        dirty = true;
        return true;
      }
      if (rlEdit_) { rlEdit_ = rlSel_ = false; dBody_ = dInfo_ = true; dirty = true; return true; }
      if (rlLaneEdit_) { rlLaneEdit_ = false;      dBody_ = dInfo_ = true; dirty = true; return true; }
      if (rlLaneLabel_) { rlLaneLabel_ = false;     dBody_ = dInfo_ = true; dirty = true; return true; }
      if (!hdrFocus_) {
        hdrFocus_ = true;
        hfield_ = HF_PAT;
        dHeader_ = dBody_ = dInfo_ = true;      // dBody_: clear current-row highlight
        dirty = true;
        return true;
      }
      return false;
    }
    void draw(bool full) override;
    void periodic() override;
    UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) override;
    void touch(const UseqTouch& t) override;
    bool hwInfo(UseqHwInfo& h) override;          // MAM OLEDs / LED ring
    void hwEditValue(UseqHwInfo& h) const;     // the edited value (hwInfo)
    // on-screen keyboard (KEYS, top right) in TRK and ROLL: the editor uses the
    // upper part, the firmware's virtual keyboard the lower part. Its notes go
    // through useq_midi_input(): with REC armed and stopped they are step
    // recorded at the cursor, else they play the keyboard's instrument.
    int8_t keyboardState() const override { return kbAllowed() ? (kb_ ? 1 : 0) : -1; }
    void toggleKeyboard() override;
    USEQ_FLASHMEM bool kbAllowed() const { return !tools_ && !detail_ && sub_ != SUB_GRID; }
    void kbOff();
    void touchImpl(const UseqTouch& t);
    // global_edit_state is the one edit flag the gamepad / Anbernic input
    // looks at: the roll's own edit modes (note MOVE / LENGTH / VELOCITY,
    // lane value) keep it in step, see syncEditState()
    void syncEditState();
    void leaveEdit();                  // ends the edit of the current subview

    // a new project: the hand-picked preview instruments are forgotten
    USEQ_FLASHMEM void forgetPreviewChoices() { psForgetAll(); }

    // APC Mini (apc.cpp): the tracker cursor
    USEQ_FLASHMEM uint8_t apcStep() const { return trkStep_; }
    USEQ_FLASHMEM void apcSetStep(uint8_t s) {
      if (s >= len()) return;
      trkStep_ = s;
      dBody_ = dInfo_ = true;
      dirty = true;
    }

    // tools menu needs these
    USEQ_FLASHMEM uint8_t pat() const { return useqSel.pattern; }
    USEQ_FLASHMEM uint8_t layerMask() const { return layer_ >= USEQ_NUM_LAYERS ? 0x0F : (uint8_t)(1 << layer_); }
    // LIVE / TAPE patterns have 4 layers: a layer bar at the bottom, the views end above it

    static constexpr int16_t LAYERBAR_Y = 216;
    USEQ_FLASHMEM bool layeredNow() const { return useqStore.patternIsLive(useqSel.pattern); }
    // the editor ends above the keyboard's buttons (GRID.Y[3])
    static constexpr int16_t KB_TOP = 125;
    bool    kb_ = false;
    int16_t kbSavedIns_ = -1;
    USEQ_FLASHMEM uint8_t trkRows() const {
      if (kb_) return (uint8_t)((KB_TOP - TRK_Y) / TRK_ROW_H);
      return layeredNow() ? (uint8_t)(TRK_ROWS - 1) : TRK_ROWS;
    }
    USEQ_FLASHMEM uint8_t grVis() const { return layeredNow() ? (uint8_t)(GR_VIS - 1) : GR_VIS; }
    USEQ_FLASHMEM int16_t grVelY() const { return (int16_t)(GR_Y + grVis() * GR_ROW_H + 2); }
    USEQ_FLASHMEM int16_t rlLH() const {
      const int16_t bottom = editingNow() ? VBAR_Y : (layeredNow() ? LAYERBAR_Y : INFO_Y);   // above the value bar
      return (int16_t)(bottom - RL_LY - 1);
    }
    USEQ_FLASHMEM int16_t bodyBottom() const { return layeredNow() ? LAYERBAR_Y : INFO_Y; }

    void drawLayerBar();
    bool layerBarTouch(const UseqTouch& t);
    bool lbLong_ = false;
    bool lbHidden_ = true;
    uint8_t lbPat_ = 0xFF, lbBits_ = 0;
    uint32_t lbVer_ = 0;
    USEQ_FLASHMEM uint8_t insLayer() const { return layer_ >= USEQ_NUM_LAYERS ? 0 : layer_; }
    UseqNote insertProto(uint8_t step) const;
    void closeTools();
    void stepInput(uint8_t note, uint8_t vel, bool on);
    void openFor(uint8_t track, uint8_t pattern);
    USEQ_FLASHMEM void afterBulkEdit() { dBody_ = dInfo_ = dHeader_ = true; prevPat_ = 0xFF; }
    // the content type of the pattern on screen: TYPE (TRK) and TOOLS do the same
    void setContentType(uint8_t st);

  private:

    USEQ_FLASHMEM static bool patLayered(uint8_t p) { return useqStore.patternIsLive(p); }   // LIVE only
    // notes of a chord as the track that plays this pattern plays them
    // (CHORD VOICES, else the chord's own; the track of the preview sound)
    USEQ_FLASHMEM uint8_t chordVoicesOf(uint8_t aux) const { return useq_chord_voices(psTrack_, aux); }

    // ---- preview sound (HF_TRACK) ---------------------------------------------
    // Which instrument a pattern sounds with:
    //   LIVE pattern:        the instrument of its LIVE track
    //   TAPE segment:        the instrument of its tape track
    //   DRUM / SLICE type:   always the drum samples / the slices
    //   INST / CHORD (SONG): the first chain that holds the pattern, the first
    //                        song track that plays that chain -> its instrument
    //                        (and the chain slot's transpose)
    //   not in the song:     the selected track ("TRK n?")
    // The chain / song search runs over a few frames, the button shows SEARCH.
    // R on the field (edit mode) picks an instrument by hand, until the
    // pattern changes; L picks the track.
    enum : uint8_t { PS_DONE = 0, PS_CHAINS, PS_SONG };
    enum : uint8_t { PSRC_SONG = 0, PSRC_LIVE, PSRC_TAPE, PSRC_TYPE, PSRC_NOTFOUND, PSRC_PICK };
    uint8_t psState_ = PS_DONE;
    uint8_t psSrc_ = PSRC_NOTFOUND;
    uint8_t psTrack_ = 0;            // whose settings apply (transpose, chord voices)
    int8_t  psTr_ = 0;               // transpose of the chain slot
    uint8_t psTypeDest_ = USEQ_INS_DRUM;
    int16_t psManual_ = -1;          // instrument picked by hand, -1 = automatic
    // the hand-picked preview instrument of every pattern (0xFF = automatic),
    // kept while the firmware runs, so each pattern keeps its own choice.
    // In PSRAM, allocated on first use; without it the choice lasts until
    // the pattern changes.
    uint8_t* psMem_ = nullptr;
    bool     psMemTried_ = false;
    USEQ_FLASHMEM uint8_t* psMem() {
      if (!psMem_ && !psMemTried_) {
        psMemTried_ = true;
        psMem_ = (uint8_t*)useq_malloc(USEQ_NUM_PATTERNS);
        if (psMem_) memset(psMem_, 0xFF, USEQ_NUM_PATTERNS);
      }
      return psMem_;
    }
    USEQ_FLASHMEM void psRemember(uint8_t p, int16_t v) {
      uint8_t* m = psMem();
      if (m && p < USEQ_NUM_PATTERNS) m[p] = v < 0 ? 0xFF : (uint8_t)v;
    }
    USEQ_FLASHMEM void psForgetAll() {
      if (psMem_) memset(psMem_, 0xFF, USEQ_NUM_PATTERNS);
      psManual_ = -1;
      prevPat_ = 0xFF;                   // resolved again when the editor shows next
    }
    USEQ_FLASHMEM int16_t psRecall(uint8_t p) {
      uint8_t* m = psMem();
      if (!m || p >= USEQ_NUM_PATTERNS || !useq_ins_valid(m[p])) return -1;
      return m[p];
    }
    uint16_t psChain_ = 0, psRow_ = 0;
    uint8_t psCand_ = USEQ_NONE;     // chain found, its song track is searched
    int8_t  psCandTr_ = 0;
    void psStart();                  // the pattern changed: find its instrument
    void psStep();                   // one part of the search (periodic)
    void psDone(uint8_t src, uint8_t track, int8_t tr);
    void psPick(uint8_t track);      // L on the field: this track
    void psManualStep(int8_t d);     // R on the field: instrument by hand
    UseqPreviewSound sound() const;  // what auditions play through
    UseqPreviewSound stepSound(uint8_t step) const;   // + the step's INS / TRN FX
    void trackLabel(uint8_t t, char* out, bool unsure) const;

    // ---- step preview: the step the cursor moves to is played ----------------
    uint32_t spKey_ = 0xFFFFFFFFUL;  // cursor place played last
    uint8_t  spPat_ = USEQ_NONE;
    void stepPreviewCheck();         // periodic: cursor moved -> play
    void previewStepAll(uint8_t step);
    void previewStepNote(uint8_t step, int32_t idx);


    // ---- header layout ------------------------------------------------------
      // Every mode shows exactly the fields that are useful for that mode.
      // SONG / CHAIN patterns have no layers, so HF_LAYER is skipped and HF_MOD
      // widens to fill the space. LIVE patterns show HF_LAYER plus a narrower
      // HF_MOD. PAT, TRACK, LEN, VIEW, PLAY, TOOLS, UNDO never move.
    USEQ_FLASHMEM bool hdrLive() const { return patLayered(pat()); }

    USEQ_FLASHMEM bool hdrVisible(uint8_t f) const {
      switch (f) {
      case HF_PAT: case HF_TRACK: case HF_LEN: case HF_VIEW:
      case HF_PLAY: case HF_TOOLS: case HF_UNDO:
      case HF_MOD:
        return true;
      case HF_LAYER:
        return hdrLive();
      default:
        return false;
      }
    }

    USEQ_FLASHMEM int16_t hdrX(uint8_t f) const {
      const bool live = hdrLive();
      switch (f) {
      case HF_PAT:   return 0;
      case HF_TRACK: return 36;
      case HF_LEN:   return live ? 80 : 86;
      case HF_VIEW:  return live ? 110 : 118;
      case HF_LAYER: return 154;                 // LIVE only
      case HF_MOD:   return live ? 184 : 166;
      case HF_PLAY:  return live ? 224 : 216;
      case HF_TOOLS: return live ? 256 : 250;
      case HF_UNDO:  return live ? 290 : 286;    // UNDO ends exactly at x = 320
      default:       return 0;
      }
    }

    USEQ_FLASHMEM int16_t hdrFieldW(uint8_t f) const {
      const bool live = hdrLive();
      switch (f) {
      case HF_PAT:   return 36;
      case HF_TRACK: return live ? 44 : 50;
      case HF_LEN:   return live ? 30 : 32;
        // pitch incl. the 2 px gap; the last field (UNDO) is drawn to x = 320
      case HF_VIEW:  return live ? 44 : 48;
      case HF_LAYER: return 30;                  // LIVE only
      case HF_MOD:   return live ? 40 : 50;
      case HF_PLAY:  return live ? 32 : 34;
      case HF_TOOLS: return live ? 34 : 36;
      case HF_UNDO:  return W - hdrX(HF_UNDO) + 2;
      default:       return 0;
      }
    }

    // ---- common ----
    USEQ_FLASHMEM uint8_t len() const { return useqStore.header(pat()).length; }
    USEQ_FLASHMEM uint8_t style() const { return useqStore.header(pat()).viewHint; }
    // hits of a kit (DRUM samples or SDRUM synth drums): sound names instead of pitches
    USEQ_FLASHMEM bool    drumStyle() const { return useq_view_is_hits(style()); }
    USEQ_FLASHMEM bool    sdrumStyle() const { return style() == USEQ_VIEW_SDRUM; }
    // the drum grid's "+ROW" (any drum note can get a row); a synth drum grid
    // always shows every key of the kit
    USEQ_FLASHMEM bool    grAddRow() const { return style() == USEQ_VIEW_DRUM; }
    // the list of sounds of a hits pattern: the drum set (DRUM) or the kit's keys (SDRUM)
    USEQ_FLASHMEM int16_t sndIndex(uint8_t key) const { return sdrumStyle() ? useq_sdrum_index(key) : useq_sample_index(key); }
    USEQ_FLASHMEM int16_t sndStep(int16_t i, int8_t d) const { return sdrumStyle() ? useq_sdrum_step(i, d) : useq_sample_step(i, d); }
    USEQ_FLASHMEM uint8_t sndKey(int16_t i) const { return sdrumStyle() ? useq_sdrum_note(i) : useq_sample_key(i); }
    USEQ_FLASHMEM const char* sndName(uint8_t note) const { return sdrumStyle() ? useq_sdrum_name(note) : useq_drum_name(note); }
    // short name in exactly n characters (padded)
    USEQ_FLASHMEM void sndShort(uint8_t note, char* out, uint8_t n) const {
      if (!sdrumStyle()) { drumShort(note, out, n); return; }
      char t[4];
      useq_sdrum_short(note, t);
      uint8_t i = 0;
      for (; i < n && t[i]; i++) out[i] = t[i];
      for (; i < n; i++) out[i] = ' ';
      out[n] = 0;
    }
    // the drum new hits get: a SDRUM pattern only takes a note a key plays
    USEQ_FLASHMEM uint8_t insHit() const {
      if (sdrumStyle() && !useq_sdrum_valid(insDrum_)) return useq_sdrum_first_note();
      return insDrum_;
    }
    int16_t playStep() const;
    USEQ_FLASHMEM void    snapshot() { useqStore.snapshot(pat()); }
    USEQ_FLASHMEM void    audition(const UseqNote& n) { useq_preview_with(sound(), n); }
    void    checkPatternChanged();
    void    autoStyle(uint8_t p);

    // header
    void drawHeader();
    void drawHeaderField(uint8_t f);
    void headerLines(uint8_t f, char* l1, char* l2) const;    // the two text lines of a header button
    void headerChange(uint8_t f, int16_t d);
    void headerPress(uint8_t f);
    void changeSelTrack(int8_t d);   // L on TRACK (edit mode): the selected track
    UseqEncResult headerEncoder(const EncoderEvents& r, const EncoderEvents& l);

    // info bar
    void drawInfo();
    void infoText(char* b, size_t n);
    void defaultInfo(char* b, size_t n);

    // tracker
    struct StepView {
      int32_t  note[3];        // index of shown note-like events, -1 = empty
      uint8_t  notes;          // all note-like events of the step (filtered)
      uint8_t  other;          // controllers and automation (filtered)
      int32_t  fx[2];
      uint8_t  fxCount;
    };
    void stepView(uint8_t step, StepView& v) const;
    void trkDraw(bool full);
    void trkDrawRow(uint8_t step);
    void trkDrawCaption();
    void trkScroll();
    UseqEncResult trkEncoder(const EncoderEvents& r, const EncoderEvents& l);
    void trkTouch(const UseqTouch& t);
    void trkPress();
    void trkEditDelta(int16_t d, bool coarse);
    void trkLeaveEdit();
    int32_t findTarget() const;
    bool rlPlaceFree(const UseqNote& n, int32_t self) const;
    void trkInfo(char* b, size_t n);

    // preview panel (tracker)
    void prvDrawNotes();
    void prvDrawMarkers();

    // step detail editor
    struct DetRow { uint8_t type; int32_t idx; UseqNote key; uint8_t fxSlot; };
    enum : uint8_t { DR_EVENT = 0, DR_FX, DR_ADD_NOTE, DR_ADD_CC, DR_ADD_PB, DR_ADD_FX };
    void detOpen(uint8_t step);
    void detBuild();
    void detDraw(bool full);
    void detDrawRow(uint8_t vis);
    uint8_t detFieldCount(const DetRow& r) const;
    void detFieldRect(const DetRow& r, uint8_t f, int16_t& x, int16_t& w) const;
    void detFieldText(const DetRow& r, uint8_t f, char* b) const;
    void detPress();
    void detDelta(int16_t d, bool coarse);
    void detRefind();
    UseqEncResult detEncoder(const EncoderEvents& r, const EncoderEvents& l);
    void detTouch(const UseqTouch& t);
    void detInfo(char* b, size_t n);

    // grid
    void grRowsBuild();
    USEQ_FLASHMEM uint8_t grRowCount() const { return grRows_; }
    USEQ_FLASHMEM uint8_t grRowNote(uint8_t row) const { return grNotes_[row]; }
    void grDraw(bool full);
    void grDrawCell(uint8_t visRow, uint8_t col);
    void grDrawLabel(uint8_t visRow);
    void grDrawVel();
    void grDrawRuler();
    bool grCell(uint8_t note, uint8_t step, uint8_t& vel, bool& offGrid, bool& tail) const;
    void grToggle(uint8_t rowIdx, uint8_t step);
    void grMoveRowNote(uint8_t rowIdx, int16_t d);
    UseqEncResult grEncoder(const EncoderEvents& r, const EncoderEvents& l);
    void grTouch(const UseqTouch& t);
    void grInfo(char* b, size_t n);

    // roll
    void rlInitView();
    uint32_t rlViewLen() const;
    uint16_t rlGrid() const;
    int16_t rlX(int32_t tick) const;
    int16_t rlY(uint8_t pitch) const;
    USEQ_FLASHMEM uint8_t rlRows() const { return kb_ ? (uint8_t)((KB_TOP - RL_NY) / RL_RH) : (uint8_t)(RL_NH / RL_RH); }
    USEQ_FLASHMEM int16_t rlNH() const { return (int16_t)(rlRows() * RL_RH); }
    void rlDraw(bool full);
    void rlDrawNotes();
    void rlDrawKeys();
    void rlDrawRuler();
    void rlDrawLane();
    int32_t rlNoteAt(int32_t tick, uint8_t pitch) const;
    void rlEnsureVisible();
    void rlLaneSet(int32_t tick, int16_t value);
    int32_t rlLaneFind(int32_t tick) const;
    int16_t rlLaneValueAt(int32_t idx) const;
    bool rlLaneMatches(const UseqNote& n) const;
    bool rlLaneMatchesCtl(const UseqNote& n, uint8_t ctl) const;
    uint8_t rlLaneCtl() const;     // what the lane shows (VEL while a note's velocity is edited)
    UseqEncResult rlEncoder(const EncoderEvents& r, const EncoderEvents& l);
    void rlTouch(const UseqTouch& t);
    void rlInfo(char* b, size_t n);

    // ---- state ----
    uint8_t sub_ = SUB_TRK;
    uint8_t layer_ = USEQ_NUM_LAYERS;     // = ALL
    bool    follow_ = true;
    bool    hdrFocus_ = false;
    uint8_t hfield_ = HF_PAT;
    bool    tools_ = false;
    bool    detail_ = false;

    bool dHeader_ = true, dBody_ = true, dInfo_ = true;

    uint8_t  prevPat_ = 0xFF;
    uint32_t prevVer_ = 0;
    int16_t  prevPlay_ = -2;
    uint8_t  prevLen_ = 0;
    bool     prevRunning_ = false;

    // insert buffer (last used values, like MDTracker)
    uint8_t insNote_ = 60, insVel_ = 100, insDrum_ = 36, insChord_ = 0;
    int16_t insPitched_ = -1;        // DRUM: new notes are this pitched sample (-1: the drum insDrum_)
    uint8_t insPitch_ = 60;          // ... at this pitch
    uint8_t insFxCmd_ = USEQ_FX_REV;
    uint16_t fxHintAt_ = 0xFFFF;     // cursor place whose FX name was shown last

    // tracker
    static constexpr uint8_t TRK_ROWS = 14;
    static constexpr int16_t TRK_ROW_H = 10;
    static constexpr int16_t TRK_Y = BODY_Y + 9;
    static constexpr int16_t PRV_X = 250;    // the tracker rows end at 247
    static constexpr int16_t TRK_SB_Y = 216 - 24;            // (old UP / DN place)
    // right column of TRK: TYPE (the content type of the pattern on screen,
    // as the old editors), below it the preview of the whole pattern
    static constexpr int16_t TT_Y = BODY_Y, TT_Y2 = BODY_Y + BUTTON_H + 2;
    USEQ_FLASHMEM int16_t prvY0() const { return (int16_t)(TT_Y2 + BUTTON_H + 8); }   // below TYPE and - +
    USEQ_FLASHMEM int16_t prvY1() const { return kb_ ? (int16_t)(KB_TOP - 2) : (int16_t)(216 - 2); }
    USEQ_FLASHMEM bool typeButton2() const { return false; }   // only TYPE (as the old editors)
    void trkDrawTypeButtons();
    void trkTypeButton(uint8_t b);
    uint8_t trkStep_ = 0, trkTop_ = 0;
    int8_t  trkCol_ = 0;           // -1 step, 0..5 notes, 6..9 fx, 10 more
    bool    delMark_ = false;
    UseqNote tgt_{};               // note being edited (identified by its key)
    uint8_t tgtFxSlot_ = 0;
    int16_t prvCursor_ = -1, prvPlay_ = -1;
    uint32_t prvFrame_ = 0;          // frame geometry: border is (re)drawn only when this changes
    uint8_t prvLo_ = 0, prvHi_ = 127;

    // step detail
    static constexpr uint8_t DET_MAX = 48;
    static constexpr int16_t DET_ROW_H = 13;
    static constexpr int16_t DET_Y = BODY_Y + 24;
    DetRow  det_[DET_MAX];
    uint8_t detCount_ = 0, detStep_ = 0, detRow_ = 0, detTop_ = 0, detField_ = 0;

    // grid
    static constexpr uint8_t GR_VIS = 8;
    static constexpr int16_t GR_ROW_H = 16;
    static constexpr int16_t GR_X = 32;
    static constexpr int16_t GR_CW = 18;      // widest cell (16 steps)
    bool grZoomAll_ = true;                   // whole pattern (pages of 64) or pages of 16
    uint8_t grCols() const {
      const uint8_t l = len();
      if (!grZoomAll_ || l <= 16) return 16;
      return l <= 64 ? l : 64;
    }
    int16_t grCw() const { const int16_t c = (int16_t)((W - GR_X - SCR_W) / grCols()); return c > GR_CW ? GR_CW : c; }
    uint8_t grPages() const { return (uint8_t)((len() + grCols() - 1) / grCols()); }
    uint8_t grStart() const { return (uint8_t)(grBar_ * grCols()); }
    static constexpr int16_t GR_Y = BODY_Y + 9;
    static constexpr int16_t GR_VEL_Y = GR_Y + GR_VIS * GR_ROW_H + 2;
    uint8_t grNotes_[24];
    uint8_t grRows_ = 0;
    uint8_t grExtra_[8];
    uint8_t grExtraN_ = 0;
    uint8_t grLow_ = 48;           // note grid: lowest visible note
    uint8_t grLowFor_ = USEQ_NONE; // pattern grLow_ was centered for (only once per pattern)
    uint8_t grBar_ = 0, grCol_ = 0, grRow_ = 0, grTop_ = 0;   // grBar_ = page
    // grid cache layout (after CI_BODY): labels 0-7, cells 8.. (64 per row), ruler groups, velocity
    static constexpr uint16_t GRC_CELL = 8, GRC_RULER = 8 + 8 * 64, GRC_VEL = GRC_RULER + 20;
    int8_t  grX_ = 0;              // -1 = row label
    uint8_t grVel_ = 100;
    // Drum grid rows: a drum note (0..127), or 210 + n = the pitched sample n
    // (as its drum set entry): its hits are PITCHED_DRUM events. The slider
    // under the grid is PITCH for such a row: the pitch of the hit under the
    // cursor, else of new hits.
    uint8_t grSoundRow_ = 0;           // the sound row chosen last (for the slider)
    USEQ_FLASHMEM static bool isPitchedKey(uint8_t key) { return key >= 210; }
    USEQ_FLASHMEM bool pitchedSlider() const { return drumStyle() && grSoundRow_ < grRows_ && isPitchedKey(grNotes_[grSoundRow_]); }
    // a hit of the sound key (drum note or 210 + pitched sample)
    USEQ_FLASHMEM UseqNote grHit(uint8_t key, uint8_t step) const {
      if (isPitchedKey(key))
        return useq_make_note(step, 0, insPitch_, grVel_, USEQ_TICKS_PER_STEP, insLayer(), USEQ_KIND_PITCHED_DRUM, (uint8_t)(key - 210));
      return useq_make_note(step, 0, key, grVel_, USEQ_TICKS_PER_STEP, insLayer());
    }
    USEQ_FLASHMEM static bool grMatches(const UseqNote& e, uint8_t key) {
      if (isPitchedKey(key)) return e.kind() == USEQ_KIND_PITCHED_DRUM && e.aux == key - 210;
      return (e.kind() == USEQ_KIND_NOTE || e.kind() == USEQ_KIND_CHORD) && e.note == key;
    }
    int32_t grPitchedHitAt() const;    // index of the hit under the cursor in the slider's row, -1
    void    grSetPitch(int16_t v, bool rel);
    int32_t grVelHitAt() const;        // the hit under the cursor whose velocity the slider shows, -1: new hits
    void    grSetVel(int16_t v, bool rel);
    int16_t  grShownCw_ = 0;           // cell width on the screen
    uint32_t grVelUndo_ = 0xFFFFFFFF;  // the hit UNDO already has the old velocity of
    // virtual rows below the note rows: [ADD ROW (drums)] VELOCITY

    // roll
    static constexpr int16_t RL_KB = 16;
    static constexpr int16_t RL_NX = RL_KB;
    static constexpr int16_t SCR_W = 24;                 // scroll button column (GRID, ROLL)
    static constexpr int16_t RL_NW = W - RL_KB - SCR_W;
    static constexpr int16_t RL_RULER_Y = BODY_Y;         // ruler numbers (bar 1, 2, 3 ...)
    static constexpr int16_t RL_INDIC_Y = RL_RULER_Y + 10;   // playhead / cursor indicator strip
    static constexpr int16_t RL_INDIC_H = 4;              // height of the indicator strip
    static constexpr int16_t RL_NY = RL_INDIC_Y + RL_INDIC_H; // notes start below the strip
    static constexpr int16_t RL_RH = 8;
    static constexpr int16_t RL_NH = 13 * RL_RH;          // 104
    static constexpr int16_t RL_LY = RL_NY + RL_NH + 2;   // lane
    static constexpr int16_t RL_LH = INFO_Y - RL_LY - 1;

    uint8_t  rlZoom_ = 1;          // 0..3 = 1,2,4,8 bars
    uint8_t  rlQ_ = USEQ_Q_16;
    int32_t  rlStart_ = 0;         // first visible tick
    int32_t  rlTick_ = 0;          // cursor tick
    bool     rlKb_ = false;        // cursor in the keyboard column
    uint8_t  rlPitch_ = 60;
    uint8_t  rlLow_ = 54;          // lowest visible pitch
    bool     rlEdit_ = false;
    uint8_t  rlField_ = 0;         // edit: 0 MOVE (R pitch, L time) 1 LENGTH 2 VELOCITY
    bool     rlSel_ = false;       // tgt_ holds the selected note
    bool     rlLane_ = false;      // cursor in the controller lane
    bool     rlLaneLabel_ = false;
    bool     rlLaneEdit_ = false;
    uint8_t  rlCtl_ = 1;           // 0..119 CC, 200 pitch bend, 201 pressure
    int32_t  rlLastDrawTick_ = -1;
    bool     rlDragging_ = false;

    // tools overlay
    UseqListView* toolsView_ = nullptr;

    // step recording: keys held together go to the same step
    uint8_t stepHeld_ = 0;
    bool    trackAct_ = false;

    // touch value bar while a value is edited:  --  -  +  ++  OK
    static constexpr int16_t VBAR_Y = H - 24;
    static constexpr uint16_t CI_VBAR = 600;
    bool barShown_ = false;
    // UP / DN touch buttons of the current view (scroll by a screen, repeat while held)
    struct ScrollRects { int16_t ux, uy, uw, dx, dy, dw; bool any; };
    void scrollRects(ScrollRects& r) const;
    void drawScrollButtons();
    bool scrollTouch(const UseqTouch& t);
    void scrollBy(int8_t dir);
    static constexpr uint16_t CI_SCROLL = 610;
    bool editingNow() const;
    void updateBar();
    bool barTouch(const UseqTouch& t);
    // what the bar shows: the edited value, 4 buttons (L-, R-, R+, L+), DEL (roll), next / OK
    struct BarSpec { const char* field; const char* lab[4]; bool del; const char* next; };
    void barSpec(BarSpec& b) const;
    void detBarSpec(BarSpec& b) const;     // step editor: label of the edited field

    // what is on screen (redraw only changed fields)
    //   0-8 header, 9 info, 10 caption, 11.. tracker rows / grid / step editor
    static constexpr uint16_t CI_HDR = 0, CI_INFO = 9, CI_CAP = 10, CI_BODY = 17;   // caption: 7 fields
    static constexpr uint16_t CI_HDR2 = 620, CI_TT = CI_HDR2 + HF_COUNT, CI_N = CI_TT + 4;   // header line 2, TYPE buttons
    UseqDrawCache cache_{ CI_N };              // keys in PSRAM
    bool dFull_ = false;           // body layout changed: clear and redraw all
    uint32_t prvKey_ = 0;
    bool rlEnsureVisibleChanged();
    void rlDrawBand(uint8_t pitch);
    void rlDrawRulerNumbers();
    int16_t rlCurX_ = -1, rlPlayX_ = -1;
    void rlDrawKeyRow(uint8_t pitch);
    void rlCursorMoved(uint8_t oldPitch);
    void rlEditKind(uint8_t kind, int16_t d);
  };

}  // namespace

static UseqPattView s_patt;
USEQ_FLASHMEM UseqView* useq_patt_view() { return &s_patt; }

// ---------------------------------------------------------------------------
//  APC Mini bridge (apc.cpp): the pad grid shows and edits the pattern of the
//  editor, 16 steps at a time around the tracker cursor
// ---------------------------------------------------------------------------
USEQ_FLASHMEM void    useq_patt_forget_preview() { s_patt.forgetPreviewChoices(); }
USEQ_FLASHMEM uint8_t useq_patt_cursor_step() { return s_patt.apcStep(); }
USEQ_FLASHMEM void    useq_patt_set_cursor_step(uint8_t step) { s_patt.apcSetStep(step); }
USEQ_FLASHMEM uint8_t useq_patt_layer_mask() { return s_patt.layerMask(); }
USEQ_FLASHMEM uint8_t useq_patt_insert_layer() { return s_patt.insLayer(); }

// ============================================================================
//  Common
// ============================================================================


USEQ_FLASHMEM UseqNote UseqPattView::insertProto(uint8_t step) const {
  if (drumStyle()) {
    if (insPitched_ >= 0 && !sdrumStyle())            // a pitched sample (old: vel 210 + n, plays at velocity 90)
      return useq_make_note(step, 0, insPitch_, 90, USEQ_TICKS_PER_STEP, insLayer(), USEQ_KIND_PITCHED_DRUM, (uint8_t)insPitched_);
    return useq_make_note(step, 0, insHit(), insVel_, USEQ_TICKS_PER_STEP, insLayer());
  }
  if (style() == USEQ_VIEW_CHORD)
    return useq_make_note(step, 0, insNote_, insVel_, USEQ_TICKS_PER_STEP, insLayer(), USEQ_KIND_CHORD,
      insChord_ ? insChord_ : useq_chord_aux(USEQ_CHORD_MAJOR, 3));
  return useq_make_note(step, 0, insNote_, insVel_, USEQ_TICKS_PER_STEP, insLayer());
}

USEQ_FLASHMEM int16_t UseqPattView::playStep() const {
  if (!useq_running()) return -1;
  const UseqTrackPos p = useqEngine.trackPos(useqSel.track);
  if (p.pattern == pat()) return p.step;
  for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++) {
    const UseqTrackPos q = useqEngine.trackPos(t);
    if (q.pattern == pat()) return q.step;
  }
  return -1;
}

// a LIVE track is always edited on its live pattern
USEQ_FLASHMEM static void syncLivePattern() {
  if (useqStore.track(useqSel.track).mode != USEQ_TRACK_LIVE) return;
  const uint8_t p = useqStore.liveEnsurePattern(useqSel.track);
  if (p != USEQ_NONE) useqSel.pattern = p;
  useqEngine.refreshTrack(useqSel.track);
}

USEQ_FLASHMEM void UseqPattView::checkPatternChanged() {
  const uint8_t p = pat();
  const uint32_t v = useqStore.version(p);
  if (p != prevPat_) {
    const bool oldLayered = (prevPat_ != 0xFF) && patLayered(prevPat_);
    const bool newLayered = patLayered(p);
    const bool wasDetail = detail_;
    if (!newLayered) layer_ = USEQ_NUM_LAYERS;     // SONG patterns: one layer, no filter
    autoStyle(p);
    // Only a real layout change needs a full repaint: the layer bar appearing
    // or disappearing, or leaving the step editor. A different pattern only
    // changes the content of individual fields, which the per-field cache
    // redraws by itself; everything else stays untouched.
    if (oldLayered != newLayered || wasDetail) {
      cache_.clear();
      dFull_ = true;
    }
    prevPat_ = p;
    prevVer_ = useqStore.version(p);
    prevLen_ = len();
    global_edit_state = false;
    detail_ = false;
    grExtraN_ = 0;
    grRowsBuild();
    rlInitView();
    if (trkStep_ >= USEQ_MAX_STEPS) trkStep_ = 0;
    psStart();                      // the instrument of this pattern (SEARCH on the TRACK button)
    dHeader_ = dBody_ = dInfo_ = true;
    return;
  }
  if (v != prevVer_) {           // changed (here, by recording, by another page)
    prevVer_ = v;
    if (sub_ == SUB_GRID && !global_edit_state) grRowsBuild();
    if (len() != prevLen_) { prevLen_ = len(); dHeader_ = true; }
    dHeader_ = dBody_ = dInfo_ = true;   // HF_MOD (CLEAR colour) depends on step contents
  }
}

static UseqListView* pattToolsView();
static void pattStepInput(uint8_t note, uint8_t vel, bool on);

// an empty pattern takes its style from the instrument of the track
// The content type is one value per pattern (its header's viewHint), set with
// TYPE or by the import. Only an empty pattern that still has the default
// type (INST) gets the type of the track's instrument (a drum track: DRUM).
USEQ_FLASHMEM void UseqPattView::autoStyle(uint8_t p) {
  if (!useqStore.isPatternEmpty(p) || useqStore.patternIsTape(p)) return;
  if (useqStore.header(p).viewHint != USEQ_VIEW_INST) return;   // a type was set: kept
  const UseqTrack& trk = useqStore.track(useqSel.track);
  uint8_t st = USEQ_VIEW_INST;
  if (trk.device == USEQ_DEV_INTERNAL && trk.instrument == USEQ_INS_DRUM) st = USEQ_VIEW_DRUM;
  if (trk.device == USEQ_DEV_INTERNAL && trk.instrument == USEQ_INS_SLICES) st = USEQ_VIEW_SLICE;
  if (trk.device == USEQ_DEV_INTERNAL && trk.instrument == USEQ_INS_SYNTHDRUMS) st = USEQ_VIEW_SDRUM;
  if (st == USEQ_VIEW_INST) return;
  useqStore.header(p).viewHint = st;
  useqStore.touch(p);
}

USEQ_FLASHMEM void UseqPattView::enter() {
  syncLivePattern();
  useq_set_step_input(pattStepInput);
  stepHeld_ = 0;
  toolsView_ = pattToolsView();
  prevPat_ = 0xFF;
  prevPlay_ = -2;
  tools_ = false;
  detail_ = false;
  hdrFocus_ = false;
  global_edit_state = false;
  checkPatternChanged();
}

// the keyboard's own instrument for the track (as the LIVE tab's KEYS)
static uint8_t pattVkFor(uint8_t dest) {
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
  default: return VK_DEXED0;
  }
}

USEQ_FLASHMEM void UseqPattView::toggleKeyboard() {
  if (!kbAllowed()) return;
  if (kb_) kbOff();
  else {
    kb_ = true;
    kbSavedIns_ = ts.virtual_keyboard_instrument;          // restored when the keyboard closes
    ts.virtual_keyboard_instrument = pattVkFor(sound().dest);   // the pattern's preview instrument
    if (global_edit_state) leaveEdit();                    // the value bar is not shown with the keyboard
  }
  if (sub_ == SUB_ROLL) rlEnsureVisibleChanged();          // fewer / more note rows: the cursor stays visible
  dFull_ = true;
  dirty = true;
}

USEQ_FLASHMEM void UseqPattView::kbOff() {
  if (!kb_) return;
  handleTouchVirtualKeyboard();                            // no finger: releases held keys
  if (kbSavedIns_ >= 0) ts.virtual_keyboard_instrument = (uint8_t)kbSavedIns_;
  kbSavedIns_ = -1;
  kb_ = false;
  dFull_ = true;
  dirty = true;
}

USEQ_FLASHMEM void UseqPattView::leave() {
  kbOff();
  useq_set_step_input(nullptr);
  if (global_edit_state) leaveEdit();
  useq_preview_stop();
}


USEQ_FLASHMEM void UseqPattView::draw(bool full) {
  if (tools_) {
    toolsView_->draw(full);
    return;
  }
  if (kb_ && !kbAllowed()) { kbOff(); full = true; }   // GRID / step editor / tools: no keyboard
  if (dFull_) { dFull_ = false; full = true; }
  if (full) {
    ug_fill(0, CONTENT_Y, W, CONTENT_H, COLOR_BACKGROUND);
    cache_.clear();
    prvKey_ = 0;
    prvFrame_ = 0;                 // the frame pixels were erased: force prvDrawNotes() to redraw them
    dHeader_ = dBody_ = dInfo_ = true;
  }
  if (dHeader_) { dHeader_ = false; drawHeader(); }
  if (dBody_) {
    dBody_ = false;
    if (detail_) detDraw(full);
    else if (sub_ == SUB_TRK) trkDraw(full);
    else if (sub_ == SUB_GRID) grDraw(full);
    else rlDraw(full);
  }
  if (dInfo_) { dInfo_ = false; drawInfo(); }
  drawScrollButtons();
  drawLayerBar();
  updateBar();
  if (kb_ && full) {                                 // the keyboard, complete, after a full redraw
    ts.previous_virtual_keyboard_display_mode = 99;
    drawVirtualKeyboard(VK_DRAW_ALL);
  }
}

// ============================================================================
//  UP / DN touch buttons
// ============================================================================
USEQ_FLASHMEM void UseqPattView::scrollRects(ScrollRects& r) const {
  r.any = true;
  if (detail_) {                                      // title row, right
    r.ux = W - 48; r.uy = BODY_Y; r.uw = 22; r.dx = W - 24; r.dy = BODY_Y; r.dw = 24;
  }
  else if (sub_ == SUB_TRK) {                       // TRK: no UP / DN (the TYPE buttons are there)
    r.any = false;
  }
  else if (sub_ == SUB_GRID) {                      // right column: top row / bottom row
    r.ux = W - SCR_W; r.uy = GR_Y; r.uw = SCR_W; r.dx = W - SCR_W; r.dy = GR_Y + grVis() * GR_ROW_H - BUTTON_H; r.dw = SCR_W;
  }
  else {                                            // right column beside the notes
    r.ux = W - SCR_W; r.uy = RL_NY; r.uw = SCR_W; r.dx = W - SCR_W; r.dy = RL_NY + rlNH() - BUTTON_H; r.dw = SCR_W;
  }
}

// ============================================================================
//  Layer bar (LIVE / TAPE patterns): L1 L2 L3 L4 ALL in the Live Sequencer's
//  layer colors (ui_liveseq_pianoroll.cpp). Tap: edit that layer (all tools
//  follow), long press: mute / unmute it.
// ============================================================================

// layer bar: L1-L4 (62 px, 2 px gaps) and ALL (62 px) after a 4 px gap: the
// 5 buttons end at the right border (4 x 62 + 3 x 2 + 4 + 62 = 320)
USEQ_FLASHMEM static int16_t lbX(uint8_t i) { return (int16_t)(i * 64 + (i >= 4 ? 2 : 0)); }
static_assert(4 * 64 + 2 + 62 == W, "layer bar ends at the right border");

USEQ_FLASHMEM void UseqPattView::drawLayerBar() {
  if (kb_ || !layeredNow() || tools_ || barShown_ || editingNow()) { lbHidden_ = true; return; }
  if (lbHidden_) {                                     // shown again: draw everything
    for (uint8_t i = 0; i < 5; i++) cache_.forget(CI_SCROLL + 2 + i);
    ug_fill(0, LAYERBAR_Y, W, H - LAYERBAR_Y, COLOR_BACKGROUND);
    lbHidden_ = false;
  }
  const uint8_t p = pat();
  const uint32_t v = useqStore.version(p);
  if (p != lbPat_ || v != lbVer_) {                    // layers with content (cached per version)
    lbPat_ = p; lbVer_ = v; lbBits_ = 0;
    const UseqNote* n = useqStore.notes(p);
    for (uint16_t i = 0; i < useqStore.noteCount(p) && lbBits_ != 0x0F; i++) lbBits_ |= (uint8_t)(1 << n[i].layer());
  }
  const uint8_t mutes = useqStore.track(useqSel.track).layerMute;
  for (uint8_t i = 0; i < 5; i++) {
    char b[8];
    uint16_t fg, bg;
    if (i < USEQ_NUM_LAYERS) {
      const bool act = layer_ == i, has = (lbBits_ >> i) & 1, muted = (mutes >> i) & 1;
      snprintf(b, sizeof(b), muted ? PSTR("L%u M") : PSTR("L%u"), i + 1);
      if (act) { bg = kLayerColor[i]; fg = COLOR_BACKGROUND; }           // active: filled
      else if (muted) { bg = COLOR_BACKGROUND; fg = GREY2; }              // muted: dimmed
      else if (has) { bg = GREY4; fg = kLayerColor[i]; }                  // content: its color
      else { bg = GREY4; fg = GREY3; }                                    // empty
    }
    else {
      strcpy(b, PSTR("ALL"));
      const bool act = layer_ >= USEQ_NUM_LAYERS;
      bg = act ? COLOR_SYSTEXT : GREY4;
      fg = act ? COLOR_BACKGROUND : GREY1;
    }
    ug_field_c(cache_, CI_SCROLL + 2 + i, lbX(i), LAYERBAR_Y + 1, 62, BUTTON_H, b, fg, bg);
  }
}

USEQ_FLASHMEM bool UseqPattView::layerBarTouch(const UseqTouch& t) {
  if (!layeredNow() || tools_ || barShown_ || editingNow()) return false;
  if (t.y < LAYERBAR_Y) { if (t.released) lbLong_ = false; return false; }
  const uint8_t i = (uint8_t)(t.x / 64);             // ALL starts at 258: 256-257 is its gap
  if (i > 4) return true;
  if (t.pressed) { lbLong_ = false; return true; }
  if (t.down && !lbLong_ && t.heldMs >= 600 && i < USEQ_NUM_LAYERS) {   // long press: mute / unmute
    useqStore.track(useqSel.track).layerMute ^= (uint8_t)(1 << i);
    useq_ui_message(((useqStore.track(useqSel.track).layerMute >> i) & 1) ? PSTR("LAYER MUTED") : PSTR("LAYER ON"));
    lbLong_ = true;
    dirty = true;
    return true;
  }
  if (t.released && !lbLong_) {                                         // tap: edit this layer
    layer_ = i < USEQ_NUM_LAYERS ? i : (uint8_t)USEQ_NUM_LAYERS;
    if (sub_ == SUB_GRID) grRowsBuild();
    dBody_ = dHeader_ = true;
    dirty = true;
  }
  if (t.released) lbLong_ = false;
  return true;
}

USEQ_FLASHMEM void UseqPattView::drawScrollButtons() {
  if (tools_ || barShown_) return;
  if (kb_ && sub_ == SUB_ROLL && rlNH() < 2 * BUTTON_H + 2) return;   // too low beside the keyboard
  ScrollRects r;
  scrollRects(r);
  if (!r.any) return;
  ug_field_c(cache_, CI_SCROLL, r.ux, r.uy, r.uw, BUTTON_H, PSTR("UP"), C_BTNTXT, C_BTN);
  ug_field_c(cache_, CI_SCROLL + 1, r.dx, r.dy, r.dw, BUTTON_H, PSTR("DN"), C_BTNTXT, C_BTN);
}

USEQ_FLASHMEM void UseqPattView::scrollBy(int8_t dir) {
  if (detail_) {
    const uint8_t rows = (uint8_t)((bodyBottom() - DET_Y) / DET_ROW_H);
    detRow_ = (uint8_t)clampi((int32_t)detRow_ + dir * rows, 0, detCount_ ? detCount_ - 1 : 0);
    global_edit_state = false;
  }
  else if (sub_ == SUB_TRK) {
    if (global_edit_state) trkLeaveEdit();
    trkStep_ = (uint8_t)clampi((int32_t)trkStep_ + dir * trkRows(), 0, len() - 1);
    trkScroll();
  }
  else if (sub_ == SUB_GRID) {
    if (grX_ < 0) global_edit_state = false;
    if (drumStyle()) {
      // Drum grid: rows are grNotes_[]; a page is grVis() rows.
      const int16_t dataRows = (int16_t)(grRows_ + (grAddRow() ? 1 : 0));   // + ADD ROW (DRUM)
      const int16_t lastTop = dataRows > grVis() ? dataRows - grVis() : 0;
      grTop_ = (uint8_t)clampi((int32_t)grTop_ + dir * grVis(), 0, lastTop);
      grRow_ = (uint8_t)clampi((int32_t)grRow_ + dir * grVis(), grTop_, grTop_ + grVis() - 1);
    }
    else {
      // Note grid: rows come from grLow_; a page is grVis() semitones.
      const uint8_t maxLow = (uint8_t)(127 - grVis() + 1);
      grLow_ = (uint8_t)clampi((int32_t)grLow_ - dir * grVis(), 0, maxLow);
      grRowsBuild();
      grRow_ = (uint8_t)clampi(grRow_, 0, grVis() - 1);
    }
  }
  else {
    rlEdit_ = rlSel_ = false;
    rlLane_ = rlKb_ = false;
    rlPitch_ = (uint8_t)clampi((int32_t)rlPitch_ - dir * 12, 0, 127);   // UP = higher notes
    rlEnsureVisible();
  }
  hdrFocus_ = false;
  dBody_ = dInfo_ = dHeader_ = true;
  dirty = true;
}

USEQ_FLASHMEM bool UseqPattView::scrollTouch(const UseqTouch& t) {
  if (tools_ || barShown_ || !(t.pressed || t.repeat)) return false;
  ScrollRects r;
  scrollRects(r);
  if (!r.any) return false;
  if (useq_hit(t, r.ux, r.uy, r.uw, BUTTON_H)) { scrollBy(-1); return true; }
  if (useq_hit(t, r.dx, r.dy, r.dw, BUTTON_H)) { scrollBy(+1); return true; }
  return false;
}

USEQ_FLASHMEM bool UseqPattView::editingNow() const {
  if (global_edit_state) return true;
  if (detail_) return global_edit_state;
  if (sub_ == SUB_TRK) return global_edit_state;
  if (sub_ == SUB_GRID) return global_edit_state;
  return rlEdit_ || rlLaneEdit_;
}

USEQ_FLASHMEM void UseqPattView::barSpec(BarSpec& b) const {
  static const char* const k10[4] = { "-10", "-1", "+1", "+10" };
  static const char* const kOct[4] = { "-OCT", "-1", "+1", "+OCT" };
  auto set = [&](const char* f, const char* const* l) { b.field = f; for (uint8_t i = 0; i < 4; i++) b.lab[i] = l[i]; };
  b.del = false;
  b.next = PSTR("OK");
  if (hdrFocus_ && global_edit_state) {
    static const char* const k16[4] = { "-16", "-1", "+1", "+16" };
    static const char* const kStep[4] = { "<", "<", ">", ">" };
    static const char* const kSnd[4] = { "<TRK", "<SND", "SND>", "TRK>" };
    if (hfield_ == HF_MOD) set(PSTR("GRID"), kStep);       // ROLL grid: one value per step
    else if (hfield_ == HF_TRACK) set(PSTR("SOUND"), kSnd);  // R: preview instrument, L: track
    else set(hfield_ == HF_LEN ? PSTR("LENGTH") : PSTR("PATTERN"), hfield_ == HF_LEN ? k16 : k10);
  }
  else if (detail_) {
    detBarSpec(b);
  }
  else if (sub_ == SUB_TRK) {
    static const char* const kFx[4] = { "<<", "<", ">", ">>" };
    static const char* const kChord[4] = { "-VOI", "<TYP", "TYP>", "+VOI" };
    static const char* const kSmp[4] = { "<", "<", ">", ">" };
    const uint8_t kind = tgt_.kind();
    if (trkCol_ < 6 && (trkCol_ & 1) == 0) {
      if (kind == USEQ_KIND_PITCHED_DRUM || drumStyle()) set(sdrumStyle() ? PSTR("SOUND") : PSTR("SAMPLE"), kSmp);   // the sound list
      else set(PSTR("NOTE"), kOct);
    }
    else if (trkCol_ < 6) {
      if (kind == USEQ_KIND_CHORD) set(PSTR("CHORD"), kChord);          // type, and voices (L / outer buttons)
      else if (kind == USEQ_KIND_PITCHED_DRUM) set(PSTR("PITCH"), kOct);
      else set(PSTR("VALUE"), k10);
    }
    else if ((trkCol_ & 1) == 0) set(PSTR("FX"), kFx);
    else set(PSTR("FX VAL"), k10);
  }
  else if (sub_ == SUB_GRID) {
    static const char* const kSnd[4] = { "<<", "<", ">", ">>" };    // the sound list, not semitones
    set(PSTR("SOUND"), kSnd);
  }
  else if (rlLaneEdit_) {
    set(PSTR("VALUE"), k10);
  }
  else {                                          // piano roll note
    static const char* const kMove[4] = { "<", "DOWN", "UP", ">" };   // R- = lower, R+ = higher
    static const char* const kLen[4] = { "-4", "-1", "+1", "+4" };
    if (rlField_ == 0) { set(PSTR("MOVE"), kMove); b.next = PSTR("LEN>"); }
    else if (rlField_ == 1) { set(PSTR("LENGTH"), kLen); b.next = PSTR("VEL>"); }
    else { set(PSTR("VELOCITY"), k10); b.next = PSTR("DONE"); }
    b.del = true;
  }
}

// bar: [value name] [4 buttons] [DEL] [next / OK], 7 slots of 46 px
static constexpr int16_t VB_SLOT = 46;

USEQ_FLASHMEM void UseqPattView::updateBar() {
  if (kb_) { barShown_ = false; return; }            // the keyboard is there (edit with the encoders)
  if (editingNow()) {
    if (!barShown_) {                               // the whole area first: nothing of the help text stays
      ug_fill(0, VBAR_Y, W, H - VBAR_Y, COLOR_BACKGROUND);
      for (uint8_t i = 0; i < 7; i++) cache_.forget(CI_VBAR + i);
    }
    if (sub_ == SUB_ROLL && !detail_)               // the roll draws its rows directly: always repaint the bar
      for (uint8_t i = 0; i < 7; i++) cache_.forget(CI_VBAR + i);
    BarSpec bs;
    barSpec(bs);
    ug_field_c(cache_, CI_VBAR, 0, VBAR_Y, VB_SLOT - 2, BUTTON_H, bs.field, C_EDIT, COLOR_BACKGROUND);
    for (uint8_t i = 0; i < 4; i++)
      ug_field_c(cache_, CI_VBAR + 1 + i, (i + 1) * VB_SLOT, VBAR_Y, VB_SLOT - 2, BUTTON_H, bs.lab[i], COLOR_SYSTEXT, C_BTN);
    ug_field_c(cache_, CI_VBAR + 5, 5 * VB_SLOT, VBAR_Y, VB_SLOT - 2, BUTTON_H, bs.del ? PSTR("DEL") : "",
      COLOR_SYSTEXT, bs.del ? RED : COLOR_BACKGROUND);
    ug_field_c(cache_, CI_VBAR + 6, 6 * VB_SLOT, VBAR_Y, W - 6 * VB_SLOT, BUTTON_H, bs.next, COLOR_SYSTEXT, C_EDIT);
    barShown_ = true;
  }
  else if (barShown_) {
    barShown_ = false;
    ug_fill(0, VBAR_Y, W, H - VBAR_Y, COLOR_BACKGROUND);
    // only the fields that were under the bar are drawn again
    for (uint8_t i = 0; i < 7; i++) cache_.forget(CI_VBAR + i);
    cache_.forget(CI_INFO);
    for (uint16_t i = CI_BODY + 12 * 12; i < CI_BODY + 14 * 12; i++) cache_.forget(i);   // tracker rows 13, 14
    for (uint16_t i = CI_BODY + 9 * 8; i < CI_BODY + 10 * 8; i++) cache_.forget(i);      // step editor row 10
    cache_.forget(CI_BODY + GRC_VEL);                                                     // grid velocity
    if (sub_ == SUB_ROLL && !detail_) rlDrawLane();
    dBody_ = dInfo_ = true;
    dirty = true;
  }
}

// the bar sends the same events as the encoders: slots 1-4 = L-, R-, R+, L+,
// DEL deletes the note (roll), the last slot = press
USEQ_FLASHMEM bool UseqPattView::barTouch(const UseqTouch& t) {
  if (!barShown_ || t.y < VBAR_Y) return false;
  const uint8_t slot = (uint8_t)(t.x / VB_SLOT);
  if (slot == 0) return true;                       // the name of the value
  if (!(t.pressed || (t.repeat && slot <= 4))) return true;
  EncoderEvents e{}, none{};
  if (slot >= 6) {
    e.pressed = true;
    encoder(e, none);
  }
  else if (slot == 5) {
    BarSpec bs;
    barSpec(bs);
    if (bs.del) { rlEditKind(RK_DEL, 0); dInfo_ = true; }
  }
  else {
    e.turned = true;
    e.dir = (slot == 1 || slot == 2) ? TURN_UP : TURN_DN;
    if (slot == 1 || slot == 4) encoder(none, e);
    else encoder(e, none);
  }
  return true;
}

USEQ_FLASHMEM void UseqPattView::periodic() {
  syncEditState();
  if (!tools_) {                                   // TRACK button: MIDI activity flash
    const bool act = useq_ui_track_active(psTrack_);
    if (act != trackAct_) { trackAct_ = act; drawHeaderField(HF_TRACK); }
  }
  if (tools_) {
    toolsView_->periodic();
    if (toolsView_->dirty) { toolsView_->dirty = false; toolsView_->draw(false); }
    return;
  }
  checkPatternChanged();
  if (psState_ != PS_DONE) psStep();               // instrument search (SEARCH on the TRACK button)
  stepPreviewCheck();                              // the cursor moved to another step: play it
  // GLOW: the cursor cell of the tracker / the step editor pulses
  if (!hdrFocus_ && !global_edit_state && useq_glow_due(2)) {
    if (detail_) detDrawRow(detRow_);
    else if (sub_ == SUB_TRK) trkDrawRow(trkStep_);
  }

  const bool running = useq_running();
  if (running != prevRunning_) {
    prevRunning_ = running;
    dHeader_ = true;
    if (running) follow_ = true;                   // GRID: the page follows again
  }

  const int16_t ps = playStep();
  if (ps != prevPlay_) {
    const int16_t old = prevPlay_;
    prevPlay_ = ps;
    if (!detail_) {
      if (sub_ == SUB_TRK) {
        // if (follow_ && ps >= 0 && !global_edit_state && !hdrFocus_) {
        //   const uint8_t top = trkTop_;
        //   if (ps < trkTop_ || ps >= trkTop_ + trkRows()) trkTop_ = (uint8_t)((ps / trkRows()) * trkRows());
        //   if (top != trkTop_) dBody_ = true;
        // }
        if (!dBody_) {
          if (old >= trkTop_ && old < trkTop_ + trkRows()) trkDrawRow((uint8_t)old);
          if (ps >= trkTop_ && ps < trkTop_ + trkRows()) trkDrawRow((uint8_t)ps);
          prvDrawMarkers();
        }
      }
      else if (sub_ == SUB_GRID) {
        if (follow_ && ps >= 0 && !hdrFocus_ && (uint8_t)(ps / grCols()) != grBar_) {
          grBar_ = (uint8_t)(ps / grCols());
          dBody_ = dHeader_ = true;                // the page number
        }
        else {                                   // the old and the new playhead column
          const uint8_t start = grStart(), cols = grCols();
          const int16_t cols2[2] = { old, ps };
          for (const int16_t st : cols2) {
            if (st < start || st >= start + cols) continue;
            for (uint8_t v = 0; v < grVis(); v++) grDrawCell(v, (uint8_t)(st - start));
          }
        }
      }
      else {
        rlDrawRuler();
      }
    }
  }
  if (dHeader_ || dBody_ || dInfo_ || dFull_) dirty = true;
}

USEQ_FLASHMEM UseqEncResult UseqPattView::encoder(const EncoderEvents& r, const EncoderEvents& l) {
  if (tools_) {
    if (toolsView_->encoder(r, l) == USEQ_ENC_TO_TABS) closeTools();
    if (toolsView_->dirty && tools_) { toolsView_->dirty = false; toolsView_->draw(false); }
    return USEQ_ENC_DONE;
  }
  UseqEncResult res = USEQ_ENC_DONE;
  if (hdrFocus_) res = headerEncoder(r, l);
  else if (detail_) res = detEncoder(r, l);
  else if (sub_ == SUB_TRK) res = trkEncoder(r, l);
  else if (sub_ == SUB_GRID) res = grEncoder(r, l);
  else res = rlEncoder(r, l);
  syncEditState();
  dirty = dHeader_ || dBody_ || dInfo_ || dFull_;
  return res;
}

// The piano roll has its own edit modes (rlEdit_: MOVE / LENGTH / VELOCITY of
// a note, rlLaneEdit_: a lane value or the lane controller). global_edit_state
// follows them, so the gamepad and the Anbernic keys see "editing" exactly as
// in the tracker and the grid.
USEQ_FLASHMEM void UseqPattView::syncEditState() {
  if (tools_ || hdrFocus_ || detail_ || sub_ != SUB_ROLL) return;
  const bool e = rlEdit_ || rlLaneEdit_;
  if (global_edit_state != e) {
    global_edit_state = e;
    dInfo_ = true;
  }
}

USEQ_FLASHMEM void UseqPattView::leaveEdit() {
  if (sub_ == SUB_TRK && !detail_) { trkLeaveEdit(); return; }
  if (sub_ == SUB_ROLL && !detail_) {
    rlEdit_ = rlSel_ = false;
    rlLaneEdit_ = false;
  }
  global_edit_state = false;
}

USEQ_FLASHMEM void UseqPattView::touch(const UseqTouch& t) {
  touchImpl(t);
  syncEditState();
}

USEQ_FLASHMEM void UseqPattView::touchImpl(const UseqTouch& t) {
  if (tools_) {
    toolsView_->touch(t);
    if (toolsView_->dirty && tools_) { toolsView_->dirty = false; toolsView_->draw(false); }
    return;
  }
  if (kb_ && t.startY >= KB_TOP) {                   // the keyboard (its buttons, keys, pads)
    const uint8_t before = ts.virtual_keyboard_instrument;
    handleTouchVirtualKeyboard();
    if (ts.virtual_keyboard_instrument != before) drawVirtualKeyboard(VK_DRAW_ALL);
    return;
  }
  if (barTouch(t)) { dirty = true; return; }
  if (scrollTouch(t)) return;
  if (layerBarTouch(t)) return;
  if (t.pressed && t.y < BODY_Y) {
    uint8_t f = HF_COUNT;
    for (uint8_t i = 0; i < HF_COUNT; i++) {
      if (!hdrVisible(i)) continue;
      const int16_t x = hdrX(i), w = hdrFieldW(i);
      if (t.x >= x && t.x < x + w - 2) { f = i; break; }
    }
    if (f < HF_COUNT) {
      const uint8_t old = hfield_;
      if (global_edit_state) leaveEdit();
      hdrFocus_ = true;
      hfield_ = f;
      global_edit_state = false;
      drawHeaderField(old);
      // value fields: PAT, LEN and TRACK (preview sound) go into edit mode on a tap
      if (f == HF_PAT || f == HF_LEN || f == HF_TRACK) { global_edit_state = true; drawHeaderField(f); }
      else if (f == HF_MOD && sub_ == SUB_ROLL) headerChange(f, +1);   // GRID: a tap steps it (wraps)
      else headerPress(f);
      dInfo_ = true;
    }
    dirty = true;
    return;
  }
  if (t.y >= INFO_Y) return;
  if (t.pressed && hdrFocus_) {
    hdrFocus_ = false;
    global_edit_state = false;
    dHeader_ = true;
  }
  if (detail_) detTouch(t);
  else if (sub_ == SUB_TRK) trkTouch(t);
  else if (sub_ == SUB_GRID) grTouch(t);
  else rlTouch(t);
  dirty = true;
}


// Header buttons have two text lines (as the SONG and CHAIN bars): what the
// field is, and its value / action
USEQ_FLASHMEM void UseqPattView::headerLines(uint8_t f, char* l1, char* l2) const {
  l1[0] = l2[0] = 0;
  const uint8_t p = pat();
  switch (f) {
  case HF_PAT:
    strcpy(l1, PSTR("PATT"));
    if (useqStore.patternIsLive(p) && useq_is_live_track(useqSel.track)) sprintf(l2, PSTR("L%02u*"), useqSel.track - USEQ_LIVE_FIRST + 1);
    else sprintf(l2, PSTR("%02u%s"), p, useqStore.patternIsTape(p) ? "T" : "");
    break;
  case HF_TRACK:                                  // the preview instrument of this pattern
    if (psState_ != PS_DONE) { strcpy(l1, PSTR("SEARCH")); strcpy(l2, PSTR("...")); break; }
    if (psManual_ >= 0) strcpy(l1, PSTR("MANUAL"));
    else if (psSrc_ == PSRC_TYPE) strcpy(l1, psTypeDest_ == USEQ_INS_SLICES ? PSTR("SLICE") : (psTypeDest_ == USEQ_INS_SYNTHDRUMS ? PSTR("SDRUM") : PSTR("DRUMS")));
    else trackLabel(psTrack_, l1, psSrc_ == PSRC_NOTFOUND);
    destShort(sound().dest, l2);
    break;
  case HF_LEN:   strcpy(l1, "LEN"); sprintf(l2, "%u", len()); break;
  case HF_VIEW:  strcpy(l1, "VIEW"); strcpy(l2, kSubNames[sub_]); break;
  case HF_LAYER:                                  // LIVE patterns only
    strcpy(l1, PSTR("LYR"));                            // 28 px wide: 4 characters
    if (layer_ >= USEQ_NUM_LAYERS) strcpy(l2, PSTR("ALL"));
    else sprintf(l2, PSTR("%u"), layer_ + 1);
    break;
  case HF_MOD:
    if (sub_ == SUB_TRK) { strcpy(l1, PSTR("CLEAR")); strcpy(l2, PSTR("STEP")); }
    else if (sub_ == SUB_GRID) {
      // SHOW ALL (up to 64 steps at once) or PAGE n/m (16 steps); a longer ALL has pages too
      strcpy(l1, grZoomAll_ || len() <= 16 ? PSTR("SHOW") : PSTR("PAGE"));
      if (grPages() < 2) strcpy(l2, PSTR("ALL"));
      else sprintf(l2, grZoomAll_ ? PSTR("64 %u/%u") : PSTR("%u/%u"), grBar_ + 1, grPages());
    }
    else { strcpy(l1, PSTR("GRID")); strcpy(l2, useq_quantize_name(rlQ_)); }
    break;
  case HF_PLAY: {
    const bool mine = useq_running() && useqEngine.playMode() == USEQ_PLAY_PATTERN;
    strcpy(l1, mine ? PSTR("STOP") : PSTR("PLAY"));
    strcpy(l2, PSTR("PATT"));
    break;
  }
  case HF_TOOLS: strcpy(l1, "TOOLS"); strcpy(l2, "..."); break;
  case HF_UNDO:  strcpy(l1, "UNDO"); strcpy(l2, "EDIT"); break;
  default: break;
  }
}

USEQ_FLASHMEM void UseqPattView::drawHeaderField(uint8_t f) {
  if (!hdrVisible(f)) return;
  char b[12], b2[12];
  headerLines(f, b, b2);
  const bool sel = hdrFocus_ && hfield_ == f;
  uint16_t bg = sel ? (global_edit_state ? C_EDIT : C_CURSOR) : C_BTN;
  uint16_t fg = sel ? COLOR_SYSTEXT : C_BTNTXT;

  if (f == HF_PLAY && useq_running() && useqEngine.playMode() == USEQ_PLAY_PATTERN && !sel) {
    bg = RED;
    fg = COLOR_SYSTEXT;
  }
  if (f == HF_UNDO && !useqStore.canUndo() && !sel) fg = GREY2;
  if (f == HF_MOD && !sel) {
    if (sub_ == SUB_TRK) {
      // CLEAR: red when there is something in this step, grey when empty.
      bool canClear = false;
      const UseqNote* n = useqStore.notes(pat());
      const uint16_t cnt = useqStore.noteCount(pat());
      for (uint16_t i = 0; i < cnt && !canClear; i++)
        if (n[i].step == trkStep_) canClear = true;
      uint16_t ff;
      if (!canClear && useqStore.stepFx(pat(), trkStep_, ff) > 0) canClear = true;
      fg = canClear ? RED : GREY1;
    }
    else if (sub_ == SUB_GRID && len() <= 16) fg = GREY2;      // all steps fit: nothing to switch
  }
  if (f == HF_TRACK && !sel && useq_ui_track_active(psTrack_)) { bg = RED; fg = COLOR_SYSTEXT; }
  const int16_t h1 = BUTTON_H / 2;
  ug_field_c(cache_, CI_HDR + f, hdrX(f), HDR_Y, hdrFieldW(f) - 2, h1, b, fg, bg);
  ug_field_c(cache_, CI_HDR2 + f, hdrX(f), HDR_Y + h1, hdrFieldW(f) - 2, BUTTON_H - h1, b2, fg, bg);
}

USEQ_FLASHMEM void UseqPattView::drawHeader() {
  for (uint8_t f = 0; f < HF_COUNT; f++) drawHeaderField(f);
}

USEQ_FLASHMEM void UseqPattView::headerChange(uint8_t f, int16_t d) {
  switch (f) {
  case HF_PAT: {
    // One list: the SONG patterns 00..99 (LIVE / TAPE patterns skipped), then
    // the loops of the 12 LIVE tracks (L1..L12). A LIVE entry selects its
    // track; back to a SONG pattern selects the SONG track used last.
    const int16_t N = USEQ_USER_PATTERNS + USEQ_LIVE_TRACKS;
    const bool wasEditing = global_edit_state;   // keep the field in edit mode
    int16_t pos = useq_is_live_track(useqSel.track) ? (int16_t)(USEQ_USER_PATTERNS + useqSel.track - USEQ_LIVE_FIRST)
      : (int16_t)(pat() < USEQ_USER_PATTERNS ? pat() : 0);
    const int8_t  step = d > 0 ? 1 : -1;
    const int16_t mag = d > 0 ? d : -d;         // R = 1, L = 10
    for (int16_t n = 0; n < mag; n++) {
      for (int16_t tries = 0; tries < N; tries++) {
        pos += step;
        if (pos < 0) pos = N - 1;                // wrap around
        if (pos >= N) pos = 0;
        if (pos >= USEQ_USER_PATTERNS || !useqStore.patternIsHidden((uint8_t)pos)) break;
      }
    }
    if (pos >= USEQ_USER_PATTERNS) {             // a LIVE loop: its track
      useq_ui_enter_part(true);
      useqSel.track = (uint8_t)(USEQ_LIVE_FIRST + pos - USEQ_USER_PATTERNS);
      useq_ui_enter_part(true);                  // remembered as the LIVE track
      if (useqStore.track(useqSel.track).mode != USEQ_TRACK_LIVE) useqStore.track(useqSel.track).mode = USEQ_TRACK_LIVE;
      syncLivePattern();
    }
    else {
      if (useq_is_live_track(useqSel.track)) useq_ui_enter_part(false);   // the SONG track used last
      useqSel.pattern = (uint8_t)pos;
    }
    checkPatternChanged();
    autoStyle(pat());
    if (sub_ == SUB_GRID) grRowsBuild();
    dHeader_ = dBody_ = true;
    global_edit_state = wasEditing;              // stay in edit mode across the step
    break;
  }
  case HF_TRACK:                       // R (and the inner bar buttons): the preview instrument
    psManualStep(d > 0 ? 1 : -1);
    break;
  case HF_LEN:
    if (useqStore.patternIsTape(pat())) { useq_ui_message(PSTR("TAPE: FIXED")); break; }
    useqStore.setLength(pat(), (uint8_t)clampi((int32_t)len() + d, 1, USEQ_MAX_STEPS));
    dBody_ = true;
    break;
  case HF_VIEW:
    sub_ = (uint8_t)((sub_ + (d > 0 ? 1 : SUB_COUNT - 1)) % SUB_COUNT);
    detail_ = false;
    if (sub_ == SUB_GRID) grRowsBuild();
    if (sub_ == SUB_ROLL) rlInitView();
    dFull_ = true;
    break;
  case HF_LAYER:                        // reached only in LIVE patterns
    layer_ = (uint8_t)((layer_ + (d > 0 ? 1 : USEQ_NUM_LAYERS)) % (USEQ_NUM_LAYERS + 1));
    if (sub_ == SUB_GRID) grRowsBuild();
    dBody_ = true;
    break;
  case HF_MOD:
    // The mode-specific field only reacts to the encoder in ROLL.
    if (sub_ == SUB_ROLL) {                          // grid 1/64 .. 1/4, wraps around
      int16_t q = (int16_t)rlQ_ + (d > 0 ? 1 : -1);
      if (q > USEQ_Q_4) q = USEQ_Q_64;
      if (q < USEQ_Q_64) q = USEQ_Q_4;
      rlQ_ = (uint8_t)q;
      dBody_ = true;                                 // the roll's grid lines follow
    }
    break;
  default:
    break;
  }
  drawHeaderField(f);
  dInfo_ = true;
}

// L on the TRACK field (edit mode): the selected track. Its instrument is used
// for the preview from then on (until the pattern changes).
USEQ_FLASHMEM void UseqPattView::changeSelTrack(int8_t d) {
  const uint8_t before = pat();
  useqSel.track = (uint8_t)clampi((int32_t)useqSel.track + (d > 0 ? 1 : -1), 0, USEQ_NUM_TRACKS - 1);
  if (useqStore.track(useqSel.track).mode == USEQ_TRACK_TAPE) {   // PATT shows the tape editor now
    useq_tape_view()->enter();
    useq_ui_full_redraw();
    return;
  }
  // If the new track is LIVE, move the selection to its own pattern.
  // In the other direction (LIVE -> SONG), useqSel.pattern may still be
  // a LIVE pattern. That is fine: the SONG pattern layout simply hides
  // HF_LAYER, and the pattern number field is writable again.
  syncLivePattern();
  checkPatternChanged();               // a LIVE track: its pattern, resolved again
  if (pat() == before) psPick(useqSel.track);
  autoStyle(pat());
  if (sub_ == SUB_GRID) grRowsBuild();
  drawHeaderField(HF_TRACK);
  dBody_ = dInfo_ = true;
}

// ============================================================================
//  Preview sound: which instrument the pattern on screen sounds with
// ============================================================================
USEQ_FLASHMEM void UseqPattView::trackLabel(uint8_t t, char* out, bool unsure) const {
  if (useq_is_live_track(t)) sprintf(out, PSTR("LIVE%u%s"), t - USEQ_LIVE_FIRST + 1, unsure ? "?" : "");
  else sprintf(out, unsure ? PSTR("TRK%u?") : PSTR("TRK %u"), t + 1);
}

USEQ_FLASHMEM void UseqPattView::psDone(uint8_t src, uint8_t track, int8_t tr) {
  psState_ = PS_DONE;
  psSrc_ = src;
  psTrack_ = track < USEQ_NUM_TRACKS ? track : 0;
  psTr_ = tr;
  dHeader_ = dInfo_ = true;             // drawn with the next frame (the field cache: only TRACK changes)
  dirty = true;
}

USEQ_FLASHMEM void UseqPattView::psStart() {
  const uint8_t p = pat();
  psManual_ = psRecall(p);              // its own hand-picked instrument, else automatic
  psTr_ = 0;
  psTrack_ = useqSel.track;             // until the search has a result
  psCand_ = USEQ_NONE;
  spPat_ = USEQ_NONE;                   // the new pattern's cursor place is not "moved to"

  // LIVE pattern: its LIVE track (normally the selected one)
  if (useqStore.patternIsLive(p)) {
    if (useqStore.track(useqSel.track).livePattern == p) { psDone(PSRC_LIVE, useqSel.track, 0); return; }
    for (uint8_t t = USEQ_LIVE_FIRST; t < USEQ_NUM_TRACKS; t++)
      if (useqStore.track(t).livePattern == p) { psDone(PSRC_LIVE, t, 0); return; }
    psDone(PSRC_NOTFOUND, useqSel.track, 0);
    return;
  }
  // TAPE segment: its tape track
  if (useqStore.patternIsTape(p)) {
    for (uint8_t t = 0; t < USEQ_NUM_TRACKS; t++)
      for (uint8_t sg = 0; sg < USEQ_TAPE_SEGMENTS; sg++)
        if (useqStore.tapeSegment(t, sg) == p) { psDone(PSRC_TAPE, t, 0); return; }
    psDone(PSRC_NOTFOUND, useqSel.track, 0);
    return;
  }
  // SONG pattern with DRUM / SLICE content: always the samples
  const uint8_t st = style();
  if (st == USEQ_VIEW_DRUM || st == USEQ_VIEW_SLICE || st == USEQ_VIEW_SDRUM) {
    psTypeDest_ = st == USEQ_VIEW_SLICE ? USEQ_INS_SLICES : (st == USEQ_VIEW_SDRUM ? USEQ_INS_SYNTHDRUMS : USEQ_INS_DRUM);
    psDone(PSRC_TYPE, useqSel.track, 0);
    return;
  }
  // INST / CHORD (or LIVE type) SONG pattern: chain -> song track
  psState_ = PS_CHAINS;
  psChain_ = 0;
  dHeader_ = true;                                    // SEARCH
  dirty = true;
}

// One part of the search per frame, so the editor stays responsive and the
// button shows SEARCH while it runs.
USEQ_FLASHMEM void UseqPattView::psStep() {
  const uint8_t p = pat();
  if (psState_ == PS_CHAINS) {
    // the first chain (lowest number) that holds the pattern
    for (uint8_t n = 0; n < 48 && psChain_ < USEQ_NUM_CHAINS; n++, psChain_++) {
      const uint8_t c = (uint8_t)psChain_;
      const uint8_t cl = useqStore.chainLength(c);
      const UseqChain& ch = useqStore.chain(c);
      for (uint8_t sl = 0; sl < cl; sl++) {
        if (ch.slot[sl].pattern != p) continue;
        psCand_ = c;
        psCandTr_ = ch.slot[sl].transpose;
        psChain_++;                                   // a later chain is next if this one is not in the song
        psState_ = PS_SONG;
        psRow_ = 0;
        return;
      }
    }
    if (psChain_ >= USEQ_NUM_CHAINS) psDone(PSRC_NOTFOUND, useqSel.track, 0);   // in no chain
    return;
  }
  if (psState_ == PS_SONG) {
    // the first song row (top down, tracks left to right) that plays the chain
    const uint16_t rows = useqStore.songLength();
    for (uint8_t n = 0; n < 64 && psRow_ < rows; n++, psRow_++) {
      for (uint8_t t = 0; t < USEQ_SONG_TRACKS; t++) {
        if (useqStore.songCell((uint8_t)psRow_, t) != psCand_) continue;
        psDone(PSRC_SONG, t, psCandTr_);
        return;
      }
    }
    if (psRow_ >= rows) psState_ = PS_CHAINS;         // the chain is not in the song: the next chain
  }
}

USEQ_FLASHMEM void UseqPattView::psPick(uint8_t track) {
  psManual_ = -1;                       // the track's instrument now: no hand-picked one
  psRemember(pat(), -1);
  psDone(PSRC_PICK, track, 0);
}

// AUTO (-1), then the internal instruments in list order (useq_ins_list); wraps;
// skips the engines left out of the setup (engines.h)
USEQ_FLASHMEM void UseqPattView::psManualStep(int8_t d) {
  int16_t pos = psManual_ < 0 ? -1 : useq_ins_pos((uint8_t)psManual_);   // -1 = AUTO
  for (uint8_t n = 0; n <= USEQ_INS_NUM; n++) {
    pos += d;
    if (pos < -1) pos = USEQ_INS_NUM - 1;
    if (pos >= USEQ_INS_NUM) pos = -1;
    if (pos < 0 || !engine_useq_left_out(useq_ins_list[pos])) break;
  }
  const int16_t v = pos < 0 ? -1 : (int16_t)useq_ins_list[pos];
  psManual_ = v;
  psRemember(pat(), v);                 // this pattern keeps it (AUTO forgets it)
  if (v < 0) useq_ui_message(PSTR("PREVIEW: AUTOMATIC"));
  drawHeaderField(HF_TRACK);
  dInfo_ = true;
  if (useq_step_preview_allowed() && !detail_ && sub_ != SUB_GRID) {   // hear the new sound
    useq_preview_stop();
    previewStepAll(sub_ == SUB_ROLL ? (uint8_t)(rlTick_ / USEQ_TICKS_PER_STEP) : trkStep_);
  }
}

USEQ_FLASHMEM UseqPreviewSound UseqPattView::sound() const {
  UseqPreviewSound s{ psTrack_, 0, psTr_ };
  if (psManual_ >= 0) s.dest = (uint8_t)psManual_;
  else if (psSrc_ == PSRC_TYPE && psState_ == PS_DONE) s.dest = psTypeDest_;
  else s.dest = useq_track_dest(useqStore.track(psTrack_));   // live: the track's current setting
  return s;
}

// the sound of one step: FX of the step (the track's own, not targeted)
// change it as in the engine: INS = another instrument, TRN = transpose
USEQ_FLASHMEM UseqPreviewSound UseqPattView::stepSound(uint8_t step) const {
  UseqPreviewSound s = sound();
  uint16_t first;
  const uint8_t cnt = useqStore.stepFx(pat(), step, first);
  const UseqFx* f = useqStore.fx(pat());
  for (uint16_t i = first; i < first + cnt; i++) {
    if (f[i].target != USEQ_FX_TARGET_TRACK) continue;
    if (f[i].cmd == USEQ_FX_INS && psManual_ < 0 && psSrc_ != PSRC_TYPE) s.dest = f[i].val;
    else if (f[i].cmd == USEQ_FX_TRN) s.transpose = (int8_t)clampi((int32_t)s.transpose + (int32_t)f[i].val - 48, -96, 96);
  }
  return s;
}

// every sounding event of a step (the layers shown), chords in full
USEQ_FLASHMEM void UseqPattView::previewStepAll(uint8_t step) {
  const UseqPreviewSound snd = stepSound(step);
  const uint8_t mask = layerMask();
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), step, first);
  const UseqNote* n = useqStore.notes(pat());
  for (uint16_t i = first; i < first + cnt; i++) {
    if (!((mask >> n[i].layer()) & 1) || !useq_kind_is_note(n[i].kind())) continue;
    useq_preview_with(snd, n[i], useq_note_ms(n[i]));
  }
}

// one event (the note under the tracker cursor), a chord in full
USEQ_FLASHMEM void UseqPattView::previewStepNote(uint8_t step, int32_t idx) {
  if (idx < 0 || idx >= (int32_t)useqStore.noteCount(pat())) return;
  const UseqNote& n = useqStore.notes(pat())[idx];
  if (!useq_kind_is_note(n.kind())) return;
  useq_preview_with(stepSound(step), n, useq_note_ms(n));
}

// The cursor moved to another place: play it (MORE: STEP PREVIEW).
//   TRK:  on a note / its velocity only that note; on the step, the FX or
//         the "+n" column every sound of the step
//   ROLL: every sound of the step the cursor moved to
// Moving inside the same place, editing, the header, the step editor and
// the grid play nothing.
USEQ_FLASHMEM void UseqPattView::stepPreviewCheck() {
  const uint8_t p = pat();
  if (detail_ || sub_ == SUB_GRID) { spPat_ = USEQ_NONE; return; }   // back from there: no move
  if (hdrFocus_) { spKey_ = 0xFFFFFFFFUL; return; }    // back in the rows: that row plays
  uint32_t key;
  uint8_t step;
  int8_t group = -1;                                    // TRK: shown note 0..2, -1 = all
  bool silent = false;
  if (sub_ == SUB_TRK) {
    step = trkStep_;
    if (trkCol_ >= 0 && trkCol_ < 6) group = (int8_t)(trkCol_ / 2);
    silent = trkCol_ > 10;                              // the TYPE button column
    key = ((uint32_t)step << 4) | (uint32_t)(group < 0 ? 15 : group);
  }
  else {
    step = (uint8_t)(rlTick_ / USEQ_TICKS_PER_STEP);
    key = 0x10000UL | step;
  }
  key |= (uint32_t)sub_ << 24;
  if (p != spPat_) { spPat_ = p; spKey_ = key; return; }      // another pattern / back from GRID: not a move
  if (key == spKey_) return;
  const uint32_t old = spKey_;
  spKey_ = key;
  if (old != 0xFFFFFFFFUL && ((old >> 24) & 0xFF) != sub_) return;   // the view changed: not a move
  if (silent || global_edit_state || rlEdit_ || rlLaneEdit_) return;  // editing auditions by itself
  if (!useq_step_preview_allowed()) return;
  if (step >= len()) return;
  useq_preview_stop();                                  // fast moves: the last place sounds, not a pile
  if (group >= 0) {
    StepView v;
    stepView(step, v);
    previewStepNote(step, v.note[group]);
  }
  else previewStepAll(step);
}

USEQ_FLASHMEM void UseqPattView::headerPress(uint8_t f) {
  switch (f) {
  case HF_PLAY:
    // STOP only while a pattern plays (as the button says); the song playing: this pattern instead
    if (useq_running() && useqEngine.playMode() == USEQ_PLAY_PATTERN) useq_stop();
    else {
      if (useq_running()) useq_stop();
      useq_start_pattern(useqSel.track, pat());
    }
    dHeader_ = true;
    break;
  case HF_TOOLS:
    hdrFocus_ = false;
    tools_ = true;
    toolsView_->enter();
    toolsView_->draw(true);
    return;
  case HF_MOD:
    if (sub_ == SUB_TRK) {
      // CLEAR: remove every note, controller and FX of the step.
      StepView v;
      stepView(trkStep_, v);
      if (v.notes == 0 && v.other == 0 && v.fxCount == 0) { useq_ui_message(PSTR("STEP EMPTY")); break; }
      useqStore.snapshot(pat());
      useqStore.removeNotes(pat(), trkStep_, trkStep_, 0x0F);
      useqStore.clearFx(pat(), trkStep_, trkStep_);
      useq_ui_message(PSTR("STEP CLEARED"));
      prevVer_ = useqStore.version(pat());
      // the action is on the step: the cursor row stays highlighted
      hdrFocus_ = false;
      global_edit_state = false;
      dBody_ = dInfo_ = dHeader_ = true;
    }
    else if (sub_ == SUB_GRID) {
      // ALL <-> pages of 16 steps; the cursor stays on its step
      if (len() <= 16) { useq_ui_message(PSTR("ALL STEPS ARE SHOWN")); break; }
      const uint8_t step = (uint8_t)(grStart() + (grX_ < 0 ? 0 : grX_));
      grZoomAll_ = !grZoomAll_;
      grBar_ = (uint8_t)(step / grCols());
      if (grX_ >= 0) grX_ = (int8_t)(step % grCols());
      follow_ = true;                                  // the page follows the playhead (paging by hand stops it)
      dFull_ = dHeader_ = dInfo_ = true;
    }
    else {
      // ROLL: the grid value is edited with the encoders (R turn), as the
      // other value fields; a tap steps it (touch handler)
      global_edit_state = !global_edit_state;
      drawHeaderField(HF_MOD);
    }
    break;
  case HF_UNDO:
    if (useqStore.undoPattern() != USEQ_NONE) {
      useqSel.pattern = useqStore.undoPattern();
      useqStore.undo();
      useq_ui_message(PSTR("UNDO"));
      afterBulkEdit();
    }
    break;
  case HF_VIEW:
  case HF_LAYER:
    //case HF_MOD:
    headerChange(f, +1);     // touch / press steps the value
    break;
  default:
    global_edit_state = !global_edit_state;
    drawHeaderField(f);
    break;
  }
}

USEQ_FLASHMEM UseqEncResult UseqPattView::headerEncoder(const EncoderEvents& r, const EncoderEvents& l) {
  if (r.pressed) headerPress(hfield_);
  if (tools_) return USEQ_ENC_DONE;
  if (global_edit_state) {
    if (r.turned) headerChange(hfield_, (int8_t)r.dir);
    if (l.turned) {
      if (hfield_ == HF_TRACK) changeSelTrack((int8_t)l.dir);       // R: instrument, L: track
      else headerChange(hfield_, (int8_t)l.dir * (hfield_ == HF_LEN ? 16 : 10));
    }
    return USEQ_ENC_DONE;
  }
  if (l.turned) {
    const uint8_t old = hfield_;
    int16_t n = (int16_t)hfield_;
    do {
      n = clampi(n + (int8_t)l.dir, 0, HF_COUNT - 1);
    } while (!hdrVisible((uint8_t)n) && n > 0 && n < HF_COUNT - 1);
    if (hdrVisible((uint8_t)n)) hfield_ = (uint8_t)n;
    drawHeaderField(old);
    drawHeaderField(hfield_);
    dInfo_ = true;
  }
  if (r.turned && (int8_t)r.dir > 0) {          // R down: into the editor
    hdrFocus_ = false;
    drawHeaderField(hfield_);
    if (sub_ == SUB_ROLL && !detail_) rlCursorMoved(rlPitch_);
    else dBody_ = true;
    dInfo_ = true;
  }
  return USEQ_ENC_DONE;
}

// ============================================================================
//  Info bar
// ============================================================================
USEQ_FLASHMEM void UseqPattView::defaultInfo(char* b, size_t n) {
  uint8_t root, scale;
  char key[16] = "";
  if (useq_detect_key(useqStore, pat(), root, scale)) {
    char nn[4];
    ug_note_name(root + 12, nn);
    nn[2] = 0;
    if (nn[1] == '-') nn[1] = 0;
    snprintf(key, sizeof(key), PSTR("KEY %s %s"), nn, scale == USEQ_SCALE_MINOR ? PSTR("MIN") : PSTR("MAJ"));
  }
  uint8_t ch[3];
  const uint8_t used = useq_pattern_usage(useqStore, pat(), ch, 3);
  char use[24];
  if (useqStore.patternIsTape(pat())) strcpy(use, PSTR("TAPE SEGMENT"));
  else if (!used) strcpy(use, PSTR("NOT IN A CHAIN"));
  else if (used == 1) snprintf(use, sizeof(use), PSTR("IN CHAIN %u"), ch[0]);
  else snprintf(use, sizeof(use), PSTR("IN %u CHAINS"), used);
  const uint16_t beyond = useq_events_beyond_length(useqStore, pat());
  // the sound comes from the track: warn if style and instrument do not fit
  const UseqTrack& trk = useqStore.track(useqSel.track);
  const bool drumTrack = trk.device == USEQ_DEV_INTERNAL && trk.instrument == USEQ_INS_DRUM;
  const bool sdTrack = trk.device == USEQ_DEV_INTERNAL && trk.instrument == USEQ_INS_SYNTHDRUMS;
  const bool fits = style() == USEQ_VIEW_DRUM ? drumTrack : (sdrumStyle() ? sdTrack : !(drumTrack || sdTrack));
  if (!fits && !useqStore.isPatternEmpty(pat())) {
    char d[10];
    useq_dest_name(useq_track_dest(trk), d);
    const bool live = useq_is_live_track(useqSel.track);
    snprintf(b, n, PSTR("TRACK %s%u PLAYS %s  (TRK VIEW: TYPE)"), live ? "L" : "",
      (unsigned)(live ? useqSel.track - USEQ_LIVE_FIRST : useqSel.track) + 1, d);
    return;
  }
  snprintf(b, n, PSTR("EV %u  %s  %s%s"), useqStore.noteCount(pat()), key, use, beyond ? PSTR("  LEN!") : "");
}

USEQ_FLASHMEM void UseqPattView::infoText(char* b, size_t n) {
  if (hdrFocus_) {
    static const char* const h[HF_COUNT] = {
      /* HF_PAT   */ "PATTERN NUMBER",
      /* HF_TRACK */ "PREVIEW SOUND (R)  TRACK (L)",
      /* HF_LEN   */ "PATTERN LENGTH IN STEPS",
      /* HF_VIEW  */ "EDITOR: TRACKER / GRID / PIANO ROLL",
      /* HF_LAYER */ "EDIT LAYER 1-4 OR ALL (LIVE PATTERN)",
      /* HF_MOD   */ "TRK: CLEAR STEP   GRID: ALL/16   ROLL: GRID",
      /* HF_PLAY  */ "LOOP THIS PATTERN ON THE TRACK",
      /* HF_TOOLS */ "TRANSPOSE QUANTIZE FILL GENERATE ...",
      /* HF_UNDO  */ "UNDO THE LAST EDIT"
    };
    snprintf(b, n, PSTR("%s"), h[hfield_]);
    return;
  }
  if (detail_) { detInfo(b, n); return; }
  if (sub_ == SUB_TRK) trkInfo(b, n);   // step column shows the pattern summary
  else if (sub_ == SUB_GRID) grInfo(b, n);
  else rlInfo(b, n);
}

// MAM OLEDs / LED ring:
//   header:   the field's two lines as on its button; PATT and LEN on the ring
//   editing:  the edited value's name (as the value bar) and the step
//   else:     the editor (TRK / GRID / ROLL), pattern and step
USEQ_FLASHMEM bool UseqPattView::hwInfo(UseqHwInfo& h) {
  h.ring = false;
  if (tools_) { strcpy(h.l1, PSTR("TOOLS")); snprintf(h.l2, sizeof h.l2, PSTR("PATT %02u"), (unsigned)pat()); return true; }
  if (hdrFocus_) {
    char a[12], b[12];
    headerLines(hfield_, a, b);
    strlcpy(h.l1, a, sizeof h.l1);
    strlcpy(h.l2, b, sizeof h.l2);
    if (hfield_ == HF_PAT) { h.ring = true; h.v = pat(); h.lo = 0; h.hi = USEQ_NUM_PATTERNS - 1; }
    else if (hfield_ == HF_LEN) { h.ring = true; h.v = len(); h.lo = 1; h.hi = USEQ_MAX_STEPS; }
    return true;
  }
  if (editingNow() && !kb_) {
    BarSpec bs;
    bs.field = "";
    barSpec(bs);
    strlcpy(h.l1, bs.field ? bs.field : "", sizeof h.l1);
  }
  else snprintf(h.l1, sizeof h.l1, PSTR("%s P%02u"), kSubNames[sub_], (unsigned)pat());
  if (detail_) strcpy(h.l2, PSTR("STEP EDIT"));
  else snprintf(h.l2, sizeof h.l2, PSTR("STEP %02u"), (unsigned)(trkStep_ + 1));
  if (editingNow() && !kb_ && !detail_) hwEditValue(h);
  return true;
}

// the value being edited, for the OLED and the LED ring: a note's pitch or
// velocity, an FX value (tracker), the selected note's pitch / velocity (roll).
// Sounds from a list (drum samples, chord types, FX commands) have no ring.
USEQ_FLASHMEM void UseqPattView::hwEditValue(UseqHwInfo& h) const {
  char nb[6];
  if (sub_ == SUB_TRK && trkCol_ >= 0 && trkCol_ < 6) {
    const int32_t idx = findTarget();
    if (idx < 0) return;
    const UseqNote& n = useqStore.notes(pat())[idx];
    const bool second = trkCol_ & 1;
    if (n.kind() == USEQ_KIND_PITCHED_DRUM) {
      if (!second) return;                                   // the sample
      ug_note_name(n.note, nb);
      strlcpy(h.l2, nb, sizeof h.l2);
      h.ring = true; h.v = n.note; h.lo = 12; h.hi = 108;
      return;
    }
    if (!second) {
      if (drumStyle() && n.kind() == USEQ_KIND_NOTE) {        // the drum sample: its name
        strlcpy(h.l2, sndName(n.note), sizeof h.l2);
        return;
      }
      ug_note_name(n.note, nb);
      strlcpy(h.l2, nb, sizeof h.l2);
      h.ring = true; h.v = n.note; h.lo = 0; h.hi = 127;
      return;
    }
    if (n.kind() == USEQ_KIND_CHORD) return;                 // chord type / voices
    snprintf(h.l2, sizeof h.l2, PSTR("VEL %u"), (unsigned)n.vel);
    h.ring = true; h.v = n.vel; h.lo = 1; h.hi = 127;
    return;
  }
  if (sub_ == SUB_TRK && trkCol_ >= 6 && trkCol_ < 10 && ((trkCol_ - 6) & 1)) {   // an FX value
    const int32_t fi = useqStore.findFx(pat(), trkStep_, tgtFxSlot_);
    if (fi < 0) return;
    const UseqFx& f = useqStore.fx(pat())[fi];
    if (f.cmd >= USEQ_FX_COUNT) return;
    snprintf(h.l2, sizeof h.l2, PSTR("%u"), (unsigned)f.val);
    h.ring = useq_fx_param_max[f.cmd] > 0;
    h.v = f.val; h.lo = 0; h.hi = useq_fx_param_max[f.cmd];
    return;
  }
  if (sub_ == SUB_ROLL && rlSel_ && rlEdit_) {
    if (rlField_ == 0) {                                     // MOVE: the pitch (R)
      ug_note_name(tgt_.note, nb);
      strlcpy(h.l2, nb, sizeof h.l2);
      h.ring = true; h.v = tgt_.note; h.lo = 0; h.hi = 127;
    }
    else if (rlField_ == 2) {                                // VELOCITY
      snprintf(h.l2, sizeof h.l2, PSTR("VEL %u"), (unsigned)tgt_.vel);
      h.ring = true; h.v = tgt_.vel; h.lo = 1; h.hi = 127;
    }
  }
}

USEQ_FLASHMEM void UseqPattView::drawInfo() {
  if (kb_) return;                                   // the keyboard is there
  if (barShown_ || editingNow()) return;
  if (layeredNow()) return;
  char b[96];                    // was: char b[64];
  infoText(b, sizeof(b));
  ug_field(cache_, CI_INFO, 0, INFO_Y, W, INFO_H, b, 3, 2, GREY1, GREY4);
}

// ============================================================================
//  Tracker
// ============================================================================
namespace {
  // fields of a tracker row, tiling it without gaps (0..247):
  // step | note vel x3 | fx cmd val x2 | more   (column -1 .. 10)
  // 3 px between note and velocity, 6 px between the groups
  const int16_t kTrkX[12] = { 0, 20, 44, 65, 89, 110, 134, 155, 173, 194, 212, 233 };
  const int16_t kTrkW[12] = { 20, 24, 21, 24, 21, 24, 21, 18, 21, 18, 21, 14 };
  const int16_t kTrkTx[12] = { 0, 6, 3, 6, 3, 6, 3, 6, 3, 6, 3, 2 };     // text offset in the field
  inline int16_t trkTx(int8_t col) { return kTrkTx[col + 1]; }
  inline int16_t trkX(int8_t col) { return kTrkX[col + 1]; }
  USEQ_FLASHMEM inline int16_t trkW(int8_t col) { return kTrkW[col + 1]; }
}

USEQ_FLASHMEM void UseqPattView::stepView(uint8_t step, StepView& v) const {
  v.note[0] = v.note[1] = v.note[2] = -1;
  v.fx[0] = v.fx[1] = -1;
  v.notes = v.other = 0;
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), step, first);
  const UseqNote* n = useqStore.notes(pat());
  const uint8_t mask = layerMask();
  for (uint16_t i = first; i < first + cnt; i++) {
    if (!((mask >> n[i].layer()) & 1)) continue;
    if (useq_kind_is_note(n[i].kind())) {
      if (v.notes < 3) v.note[v.notes] = i;
      v.notes++;
    }
    else {
      v.other++;
    }
  }
  uint16_t ff;
  v.fxCount = useqStore.stepFx(pat(), step, ff);
  for (uint8_t s = 0; s < 2 && s < v.fxCount; s++) v.fx[s] = ff + s;
}

// no other note with the same step, tick, kind, pitch and layer (the store
// keeps one such note: moving onto it would replace it)
USEQ_FLASHMEM bool UseqPattView::rlPlaceFree(const UseqNote& n, int32_t self) const {
  const int32_t o = useqStore.findNote(pat(), n.step, n.tick, n.kind(), n.note, n.layer());
  return o < 0 || o == self;
}

USEQ_FLASHMEM int32_t UseqPattView::findTarget() const {
  return useqStore.findNote(pat(), tgt_.step, tgt_.tick, tgt_.kind(), tgt_.note, tgt_.layer());
}

USEQ_FLASHMEM // caption: one field per column group, at the same x as the columns
USEQ_FLASHMEM void UseqPattView::trkDrawCaption() {
  static const char* const lab[7] = { "STP", "NOTE 1", "NOTE 2", "NOTE 3", "FX 1", "FX 2", "+" };
  static const int8_t first[7] = { -1, 0, 2, 4, 6, 8, 10 };      // first column of each group
  static const int8_t last[7] = { -1, 1, 3, 5, 7, 9, 10 };
  for (uint8_t g = 0; g < 7; g++) {
    const int16_t x = trkX(first[g]), w = trkX(last[g]) + trkW(last[g]) - x;
    ug_field(cache_, CI_CAP + g, x, BODY_Y, w, 9, lab[g], trkTx(first[g]), 1, GREY2, COLOR_BACKGROUND);
  }
}

USEQ_FLASHMEM void UseqPattView::trkDrawRow(uint8_t step) {
  if (step < trkTop_ || step >= trkTop_ + trkRows()) return;
  const uint8_t vis = step - trkTop_;
  if ((barShown_ || editingNow()) && TRK_Y + (vis + 1) * TRK_ROW_H > VBAR_Y) return;   // under the value bar
  const uint16_t ci = CI_BODY + vis * 12;
  const int16_t y = TRK_Y + vis * TRK_ROW_H;
  const bool curRow = step == trkStep_ && !hdrFocus_;
  const bool beyond = step >= len();
  const uint16_t rbg = curRow ? C_ROW : COLOR_BACKGROUND;

  StepView v;
  stepView(step, v);
  const UseqNote* n = useqStore.notes(pat());
  const uint16_t dim = beyond ? GREY3 : GREY1;

  // GLOW: the cursor cell (not being edited) on a pulsing grey, dark text
  const uint16_t glow = (curRow && !global_edit_state) ? useq_glow_bg() : 0;
  auto cellBg = [&](int8_t col) -> uint16_t {
    if (!curRow || col != trkCol_) return rbg;
    return global_edit_state ? C_EDIT : (glow ? glow : C_CURSOR);
    };
  auto field = [&](int8_t col, const char* text, uint16_t fg, uint16_t bg) {
    ug_field(cache_, ci + col + 1, trkX(col), y, trkW(col), TRK_ROW_H, text, trkTx(col), 1,
      (glow && bg == glow) ? COLOR_BACKGROUND : (bg != rbg && bg != C_PLAY ? COLOR_SYSTEXT : fg), bg);
    };

  // step number, green when playing
  char b[8];
  const bool playing = step == prevPlay_;
  snprintf(b, sizeof(b), PSTR("%3u"), step + 1);
  field(-1, b, beyond ? GREY3 : (playing ? COLOR_SYSTEXT : GREY2), playing ? C_PLAY : cellBg(-1));

  for (uint8_t s = 0; s < 3; s++) {
    char a[8], vb[8];
    uint16_t fa = GREY3, fb = GREY3;
    if (v.note[s] >= 0) {
      const UseqNote& e = n[v.note[s]];
      const bool editingThis = global_edit_state && curRow && trkCol_ / 2 == s && trkCol_ < 6;
      fa = fb = dim;
      if (e.tick && !beyond) fa = fb = YELLOW;             // off the grid
      switch (e.kind()) {
      case USEQ_KIND_CHORD:
        ug_note_name(e.note, a);
        strncpy(vb, useq_chord_names[useq_chord_type(e.aux) % USEQ_CHORD_COUNT], 3);
        vb[3] = 0;
        break;
      case USEQ_KIND_PITCHED_DRUM: {                   // the sample (3 letters), its pitch instead of a velocity
        const char* nm = useq_pitched_name(e.aux);
        uint8_t k = 0;
        for (; k < 3 && nm[k]; k++) a[k] = (char)toupper((unsigned char)nm[k]);
        for (; k < 3; k++) a[k] = ' ';
        a[3] = 0;
        ug_note_name(e.note, vb);
        if (!beyond) fa = fb = COLOR_PITCHSMP;
        break;
      }
      default:
        if (drumStyle()) sndShort(e.note, a, 3);    // 3 letters (synth drums: BD, SD ...); the full name shows
                                                    // in the status line while editing it
        else ug_note_name(e.note, a);
        snprintf(vb, sizeof(vb), PSTR("%3u"), e.vel);
        break;
      }
      if (editingThis && delMark_) { strcpy(a, PSTR("DEL")); fa = COLOR_SYSTEXT; }
    }
    else {
      strcpy(a, PSTR("---"));
      strcpy(vb, PSTR("  -"));
    }
    field((int8_t)(s * 2), a, fa, cellBg((int8_t)(s * 2)));
    field((int8_t)(s * 2 + 1), vb, fb, cellBg((int8_t)(s * 2 + 1)));
  }

  const UseqFx* fx = useqStore.fx(pat());
  for (uint8_t s = 0; s < 2; s++) {
    char a[4], vb[8];
    uint16_t fg = GREY3;
    if (v.fx[s] >= 0) {
      const UseqFx& f = fx[v.fx[s]];
      strncpy(a, useq_fx_names[f.cmd < USEQ_FX_COUNT ? f.cmd : 0], 3);
      a[2] = 0;
      char vt[12];
      fxValueText(f.cmd, f.val, vt);
      vt[3] = 0;
      snprintf(vb, sizeof(vb), PSTR("%3.3s"), vt);
      fg = beyond ? GREY3 : COLOR_CHORDS;
    }
    else {
      strcpy(a, PSTR("--"));
      strcpy(vb, PSTR("  -"));
    }
    field((int8_t)(6 + s * 2), a, fg, cellBg((int8_t)(6 + s * 2)));
    field((int8_t)(7 + s * 2), vb, fg, cellBg((int8_t)(7 + s * 2)));
  }

  // more: hidden notes, controllers, FX
  const uint8_t hidden = (uint8_t)((v.notes > 3 ? v.notes - 3 : 0) + v.other + (v.fxCount > 2 ? v.fxCount - 2 : 0));
  if (hidden) snprintf(b, sizeof(b), PSTR("+%u"), hidden > 99 ? 99 : hidden);
  else strcpy(b, PSTR(" ."));
  field(10, b, hidden ? COLOR_ARP : GREY3, cellBg(10));
  if (step == trkStep_) drawHeaderField(HF_MOD);   // CLEAR colour depends on this step's content
}

USEQ_FLASHMEM void UseqPattView::trkScroll() {
  const uint8_t rows = editingNow() ? trkRows() - 2 : trkRows();   // keep the row above the value bar
  if (trkStep_ < trkTop_) trkTop_ = trkStep_;
  if (trkStep_ >= trkTop_ + rows) trkTop_ = trkStep_ - rows + 1;
}

USEQ_FLASHMEM void UseqPattView::trkDraw(bool full) {
  (void)full;
  trkScroll();
  trkDrawCaption();
  for (uint8_t i = 0; i < trkRows(); i++) trkDrawRow(trkTop_ + i);
  // preview: only when content, length, layers, style or the cursor step changed
  uint32_t k = useq_hash_u32(pat(), useqStore.version(pat()));
  k = useq_hash_u32(k, ((uint32_t)len() << 16) | ((uint32_t)layerMask() << 8) | style());
  k = useq_hash_u32(k, (uint32_t)trkStep_);
  if (k != prvKey_) { prvKey_ = k; prvDrawNotes(); }
  prvDrawMarkers();
  trkDrawTypeButtons();
  // the cursor on an FX cell: what the FX is, in words, in the status line
  // (the cells only have room for 2 letters)
  const uint16_t at = (uint16_t)(trkStep_ * 16 + (trkCol_ + 1));
  if (at != fxHintAt_) {
    fxHintAt_ = at;
    if (trkCol_ >= 6 && trkCol_ < 10) {
      const int32_t fi = useqStore.findFx(pat(), trkStep_, (uint8_t)((trkCol_ - 6) / 2));
      if (fi >= 0) {
        const UseqFx& f = useqStore.fx(pat())[fi];
        useq_ui_message(kFxLong[f.cmd < USEQ_FX_COUNT ? f.cmd : 0]);
      }
      else useq_ui_message(PSTR("NO FX"));
    }
  }
}

// TYPE: the content type of the pattern decides how notes are entered and
// shown (as the old sequencer's content type): DRUM (drum sounds, pitched
// samples), INST (notes), CHORD (chords; on an arp track they feed the arp),
// SLICE, SDRUM (the Synth Drums kit's keys); a LIVE pattern: LIVE (layers)
// or CHORD / DRUM / SDRUM.
USEQ_FLASHMEM void UseqPattView::trkDrawTypeButtons() {
  static const char* const names[USEQ_VIEW_COUNT] = { "DRUM", "INST", "CHORD", "SLICE", "LIVE", "SDRUM" };
  const uint8_t st = style();
  const bool sel1 = !hdrFocus_ && trkCol_ == 11;
  const int16_t x = PRV_X, w = W - PRV_X;
  ug_field_c(cache_, CI_TT, x, TT_Y, w, BUTTON_H / 2, PSTR("TYPE"), sel1 ? COLOR_SYSTEXT : C_BTNTXT, sel1 ? C_CURSOR : C_BTN);

  // ug_field_c(cache_, CI_TT + 1, x, TT_Y + BUTTON_H / 2, w, BUTTON_H - BUTTON_H / 2, names[st < 5 ? st : 1],
  //   COLOR_SYSTEXT, sel1 ? C_CURSOR : (st == USEQ_VIEW_CHORD ? COLOR_CHORDS : (st == USEQ_VIEW_DRUM ? COLOR_DRUMS : C_BTN)));

  // ug_field_c(cache_, CI_TT + 1, x, TT_Y + BUTTON_H / 2, w, BUTTON_H - BUTTON_H / 2,
  //          names[st < 5 ? st : 1],
  //          (!sel1 && st == USEQ_VIEW_DRUM) ? COLOR_BACKGROUND : COLOR_SYSTEXT,
  //          sel1 ? C_CURSOR : (st == USEQ_VIEW_CHORD ? COLOR_CHORDS
  //                            : (st == USEQ_VIEW_DRUM ? COLOR_DRUMS : C_BTN)));

  ug_field_c(cache_, CI_TT + 1, x, TT_Y + BUTTON_H / 2, w, BUTTON_H - BUTTON_H / 2,
           names[st < USEQ_VIEW_COUNT ? st : 1],
           (!sel1 && useq_view_is_hits(st)) ? COLOR_BACKGROUND : COLOR_SYSTEXT,
           sel1                     ? C_CURSOR
           : useq_view_is_hits(st)  ? COLOR_DRUMS
           : st == USEQ_VIEW_CHORD  ? COLOR_CHORDS
           : st == USEQ_VIEW_INST   ? COLOR_INSTR
           : st == USEQ_VIEW_SLICE  ? DARKGREEN
           :                          C_BTN);



  // - + : previous / next pattern by touch
  const int16_t hw = w / 2;
  ug_field_c(cache_, CI_TT + 2, x, TT_Y2, hw - 1, BUTTON_H, "-", C_BTNTXT, C_BTN);
  ug_field_c(cache_, CI_TT + 3, x + hw + 1, TT_Y2, w - hw - 1, BUTTON_H, "+", C_BTNTXT, C_BTN);
}

USEQ_FLASHMEM void UseqPattView::trkTypeButton(uint8_t b) {
  UseqPatternHeader& h = useqStore.header(pat());
  if (b == 0) {                                         // TYPE: the next content type
    uint8_t st = h.viewHint;
    // SONG: DRUM INST CHORD SLICE SDRUM;  LIVE: LIVE CHORD DRUM SDRUM
    static const uint8_t songNext[USEQ_VIEW_COUNT] = {
      USEQ_VIEW_INST, USEQ_VIEW_CHORD, USEQ_VIEW_SLICE, USEQ_VIEW_SDRUM, USEQ_VIEW_DRUM, USEQ_VIEW_DRUM };
    static const uint8_t liveNext[USEQ_VIEW_COUNT] = {
      USEQ_VIEW_SDRUM, USEQ_VIEW_LIVE, USEQ_VIEW_DRUM, USEQ_VIEW_LIVE, USEQ_VIEW_CHORD, USEQ_VIEW_LIVE };
    if (st >= USEQ_VIEW_COUNT) st = USEQ_VIEW_INST;
    st = useqStore.patternIsLive(pat()) ? liveNext[st] : songNext[st];
    setContentType(st);
  }
}

USEQ_FLASHMEM void UseqPattView::setContentType(uint8_t st) {
  UseqPatternHeader& h = useqStore.header(pat());
  h.viewHint = st;
  useqStore.touch(pat());
  insPitched_ = -1;                                   // new notes: as the type says
  if (st == USEQ_VIEW_SDRUM) insDrum_ = insHit();     // a sound of the kit
  grExtraN_ = 0;                                      // the drum grid's extra rows belong to the old type
  static const char* const msg[USEQ_VIEW_COUNT] = { "DRUM: SOUNDS, PITCHED SAMPLES", "INST: NOTES", "CHORD: CHORDS (ARP TRACK: ARP)",
    "SLICE: SLICES", "LIVE: LAYERS", "SDRUM: SYNTH DRUM KIT" };
  useq_ui_message(msg[st < USEQ_VIEW_COUNT ? st : 1]);
  afterBulkEdit();                                    // all that depends on the type is set up again
  psStart();                                          // DRUM / SLICE: samples, else the track's instrument
  prvKey_ = 0;
  dirty = true;
}

// ---- preview panel: the whole pattern at a glance (like MDTracker) --------
USEQ_FLASHMEM void UseqPattView::prvDrawNotes() {
  const int16_t x0 = PRV_X, w = W - PRV_X, y0 = prvY0(), h = prvY1() - y0;
  if (h < 12) return;                               // no room (the on-screen keyboard): no preview
  // Clear the interior only. The 1 px frame at x0 / x0+w-1 / y0 / y0+h-1 is
  // not touched by the step column or the notes (all of them stay inside
  // y0+1 .. y0+h-2), so stepping through the pattern no longer flashes the
  // border. The frame is (re)drawn only when the box geometry changes, or
  // after a full redraw (which resets prvFrame_ in draw()).
  ug_fill(x0 + 1, y0 + 1, w - 2, h - 2, COLOR_BACKGROUND);
  const uint32_t frameKey = ((uint32_t)(uint16_t)x0 << 20) ^ ((uint32_t)(uint16_t)y0 << 10) ^
    ((uint32_t)(uint16_t)w << 5) ^ (uint32_t)(uint16_t)h;
  if (prvFrame_ != frameKey) {
    ug_frame(x0, y0, w, h, GREY3);
    prvFrame_ = frameKey;
  }
  const uint8_t l = len();

  // current step: the whole step column in cyan, notes are drawn on top
  if (trkStep_ < l) {
    auto xOfStep = [&](int16_t s) { return (int16_t)(x0 + 1 + (int32_t)s * (w - 2) / l); };
    int16_t cx0 = xOfStep((int16_t)trkStep_);
    int16_t cx1 = xOfStep((int16_t)(trkStep_ + 1));
    if (cx1 <= cx0) cx1 = cx0 + 2;
    if (cx0 < x0 + 1) cx0 = x0 + 1;
    if (cx1 > x0 + w - 1) cx1 = x0 + w - 1;
    if (cx1 > cx0) ug_fill(cx0, y0 + 1, cx1 - cx0, h - 2, C_CURSOR);
  }

  const UseqNote* n = useqStore.notes(pat());
  const uint16_t cnt = useqStore.noteCount(pat());
  const uint8_t mask = layerMask();

  // pitch rows: drum pattern = one row per drum sound, else the used range
  uint8_t rowsNote[16];
  uint8_t rows = 0;
  if (drumStyle()) {
    for (uint16_t i = 0; i < cnt && rows < 16; i++) {
      if (n[i].kind() != USEQ_KIND_NOTE) continue;
      bool found = false;
      for (uint8_t r = 0; r < rows; r++) if (rowsNote[r] == n[i].note) { found = true; break; }
      if (!found) rowsNote[rows++] = n[i].note;
    }
  }
  if (!useq_pitch_range(useqStore, pat(), prvLo_, prvHi_)) { prvLo_ = 60; prvHi_ = 72; }
  if (prvHi_ - prvLo_ < 12) {
    const int16_t mid = (prvLo_ + prvHi_) / 2;
    int16_t lo = mid - 6;
    if (lo < 0) lo = 0;
    if (lo > 115) lo = 115;
    prvLo_ = (uint8_t)lo;
    prvHi_ = (uint8_t)(lo + 12);
  }

  for (uint16_t i = 0; i < cnt; i++) {
    const UseqNote& e = n[i];
    if (e.step >= l || !useq_kind_is_note(e.kind()) || !((mask >> e.layer()) & 1)) continue;
    const int16_t x = x0 + 1 + (int16_t)((int32_t)e.step * (w - 2) / l);
    int16_t y;
    if (drumStyle() && rows) {
      uint8_t r = 0;
      while (r < rows && rowsNote[r] != e.note) r++;
      if (r >= rows) continue;
      y = y0 + 2 + (int16_t)((int32_t)r * (h - 6) / (rows > 1 ? rows - 1 : 1));
      ug_fill(x, y, 2, 3, velColor(e.vel));
    }
    else {
      if (e.note < prvLo_ || e.note > prvHi_) continue;
      y = y0 + h - 3 - (int16_t)((int32_t)(e.note - prvLo_) * (h - 6) / (prvHi_ - prvLo_));
      if (y < y0 + 1) y = y0 + 1;
      if (y > y0 + h - 3) y = y0 + h - 3;
      int16_t wl = (int16_t)((int32_t)(e.len ? e.len : USEQ_TICKS_PER_STEP) * (w - 2) / (l * USEQ_TICKS_PER_STEP));
      if (wl < 2) wl = 2;
      if (x + wl > x0 + w - 1) wl = x0 + w - 1 - x;
      if (e.kind() == USEQ_KIND_CHORD) {             // the chord's other notes in grey (a preview)
        const uint8_t type = useq_chord_type(e.aux) % USEQ_CHORD_COUNT;
        for (uint8_t j = 1; j < chordVoicesOf(e.aux); j++) {
          const int16_t cn = (int16_t)e.note + useq_chord_intervals[type][j];
          if (cn < prvLo_ || cn > prvHi_) continue;
          int16_t cy = y0 + h - 3 - (int16_t)((int32_t)(cn - prvLo_) * (h - 6) / (prvHi_ - prvLo_));
          if (cy < y0 + 1) cy = y0 + 1;
          ug_fill(x, cy, wl, 2, GREY3);
        }
      }
      ug_fill(x, y, wl, 2, e.kind() == USEQ_KIND_PITCHED_DRUM ? COLOR_PITCHSMP : kLayerColor[e.layer()]);
    }
  }
  prvPlay_ = -1;    // playhead only; the cursor column is part of the box fill
}

USEQ_FLASHMEM void UseqPattView::prvDrawMarkers() {
  // The current step is drawn as a cyan column by prvDrawNotes().
  // Here only the playhead, on the strip above the box.
  if (prvY1() - prvY0() < 12) return;               // no preview (the on-screen keyboard)
  const int16_t x0 = PRV_X, w = W - PRV_X;
  const uint8_t l = len();
  auto xOf = [&](int16_t s) { return (int16_t)(x0 + 1 + (int32_t)s * (w - 2) / l); };
  if (prevPlay_ == prvPlay_) return;
  if (prvPlay_ >= 0 && prvPlay_ < l)   ug_fill(xOf(prvPlay_), prvY0() - 6, 2, 4, COLOR_BACKGROUND);
  if (prevPlay_ >= 0 && prevPlay_ < l) ug_fill(xOf(prevPlay_), prvY0() - 6, 2, 4, C_PLAY);
  prvPlay_ = prevPlay_;
}

// ---- editing ---------------------------------------------------------------
USEQ_FLASHMEM void UseqPattView::trkPress() {
  if (global_edit_state) { trkLeaveEdit(); return; }
  StepView v;
  stepView(trkStep_, v);
  if (trkCol_ < 0) {                                 // step column: audition (always, also when STEP PREVIEW is off)
    previewStepAll(trkStep_);
    return;
  }
  if (trkCol_ == 10) { detOpen(trkStep_); return; }
  if (trkCol_ == 11) { trkTypeButton(0); return; }

  if (trkCol_ < 6) {
    const uint8_t slot = (uint8_t)(trkCol_ / 2);
    int32_t idx = v.note[slot];
    if (idx < 0) {
      if (slot > (v.notes < 3 ? v.notes : 3)) { useq_ui_message(PSTR("FILL NOTE 1 FIRST")); return; }
      snapshot();
      UseqNote n = insertProto(trkStep_);
      if (slot > 0 && v.note[slot - 1] >= 0 && !drumStyle()) {   // next note above the last one
        const int16_t up = (int16_t)useqStore.notes(pat())[v.note[slot - 1]].note + 4;
        n.note = (uint8_t)clampi(up, 0, 127);
      }
      idx = useqStore.insertNote(pat(), n, USEQ_DUP_KEEP);
      if (idx < 0) { useq_ui_message(PSTR("PATTERN FULL")); return; }
      tgt_ = useqStore.notes(pat())[idx];
      audition(tgt_);
    }
    else {
      snapshot();
      tgt_ = useqStore.notes(pat())[idx];
      audition(tgt_);
    }
    delMark_ = false;
    global_edit_state = true;
  }
  else {
    const uint8_t slot = (uint8_t)((trkCol_ - 6) / 2);
    if (v.fx[slot] < 0) {
      if (slot != v.fxCount) { useq_ui_message(PSTR("FILL FX 1 FIRST")); return; }
      snapshot();
      uint8_t cmd = insFxCmd_;
      if (!cmdAllowed(style(), cmd)) cmd = USEQ_FX_REV;
      if (useqStore.addFx(pat(), trkStep_, cmd, useq_fx_param_default[cmd]) < 0) { useq_ui_message(PSTR("FX FULL")); return; }
    }
    else {
      snapshot();
    }
    tgtFxSlot_ = slot;
    global_edit_state = true;
  }
  trkDrawRow(trkStep_);
  dInfo_ = true;
}

USEQ_FLASHMEM void UseqPattView::trkLeaveEdit() {
  if (global_edit_state && trkCol_ >= 0 && trkCol_ < 6 && delMark_) {
    const int32_t idx = findTarget();
    if (idx >= 0) useqStore.removeNoteAt(pat(), (uint16_t)idx);
  }
  global_edit_state = false;
  delMark_ = false;
  prevVer_ = useqStore.version(pat());   // our own edit, rows drawn below
  trkDrawRow(trkStep_);
  prvDrawNotes();
  prvDrawMarkers();
  dInfo_ = true;
}

namespace { uint8_t stepDest(uint8_t t, int8_t d, uint8_t first); }   // (below)

USEQ_FLASHMEM void UseqPattView::trkEditDelta(int16_t d, bool coarse) {
  if (trkCol_ < 6) {
    const int32_t idx = findTarget();
    if (idx < 0) { global_edit_state = false; dBody_ = true; return; }
    UseqNote n = useqStore.notes(pat())[idx];
    const bool second = trkCol_ & 1;
    // Drum patterns as MDTracker: the note column is the SAMPLE, one list of
    // the drum set in its order (the pitched samples, midinote 210+, first);
    // the second column is the velocity, for a pitched sample its PITCH
    // (it has no velocity). Old data: a pitched sample = vel 210 + n.
    const bool drumLike = drumStyle() || n.kind() == USEQ_KIND_PITCHED_DRUM;
    if (!second && drumLike && (n.kind() == USEQ_KIND_NOTE || n.kind() == USEQ_KIND_PITCHED_DRUM)) {
      if (delMark_) { if (d > 0) delMark_ = false; trkDrawRow(trkStep_); return; }
      const uint8_t key = n.kind() == USEQ_KIND_PITCHED_DRUM ? (uint8_t)(210 + n.aux) : n.note;
      int16_t i = sndIndex(key);
      bool moved = false;
      for (int16_t k = 0; k < (coarse ? 8 : 1); k++) {
        const int16_t j = sndStep(i, d > 0 ? 1 : -1);
        if (j < 0) break;
        i = j;
        moved = true;
      }
      if (!moved && d < 0 && i >= 0) { delMark_ = true; trkDrawRow(trkStep_); dInfo_ = true; return; }   // before the first: DEL
      if (i < 0 || !moved) return;
      const uint8_t to = sndKey(i);
      UseqNote m;
      if (to >= 210 && !sdrumStyle()) {                                   // a pitched sample: its pitch (kept / the last one)
        const uint8_t pitch = n.kind() == USEQ_KIND_PITCHED_DRUM ? n.note : insPitch_;
        m = useq_make_note(n.step, n.tick, pitch, 90, n.len, n.layer(), USEQ_KIND_PITCHED_DRUM, (uint8_t)(to - 210));
        insPitched_ = to - 210;
        insPitch_ = pitch;
      }
      else {                                             // a drum: its velocity (kept / the last one)
        m = useq_make_note(n.step, n.tick, to, n.kind() == USEQ_KIND_NOTE ? n.vel : insVel_, n.len, n.layer());
        insDrum_ = to;
        insPitched_ = -1;
      }
      const int32_t ni = useqStore.replaceNoteAt(pat(), (uint16_t)idx, m);
      if (ni < 0) return;
      tgt_ = m;
      const char* nm = sndName(to);
      useq_ui_message(nm[0] ? nm : PSTR("NO SAMPLE"));
      audition(tgt_);
      prevVer_ = useqStore.version(pat());
      dBody_ = dInfo_ = true;
      return;
    }
    if (second && n.kind() == USEQ_KIND_PITCHED_DRUM) {    // the pitch of the pitched sample (12..108)
      UseqNote m = n;
      m.note = (uint8_t)clampi((int32_t)n.note + d * (coarse ? 12 : 1), 12, 108);
      if (m.note == n.note) return;
      const int32_t ni = useqStore.replaceNoteAt(pat(), (uint16_t)idx, m);
      if (ni < 0) return;
      insPitch_ = m.note;
      tgt_ = m;
      {
        char nb[6];
        ug_note_name(m.note, nb);
        useq_ui_message(nb);
      }
      audition(tgt_);
      prevVer_ = useqStore.version(pat());
      dBody_ = dInfo_ = true;
      return;
    }
    if (!second) {                                         // pitch
      if (delMark_) { if (d > 0) delMark_ = false; trkDrawRow(trkStep_); return; }
      int16_t nn = (int16_t)n.note + d * (coarse ? 12 : 1);
      if (nn < 0 && d < 0) { delMark_ = true; trkDrawRow(trkStep_); dInfo_ = true; return; }
      n.note = (uint8_t)clampi(nn, 0, 127);
      const int32_t ni = useqStore.replaceNoteAt(pat(), (uint16_t)idx, n);
      if (ni < 0) return;
      tgt_ = n;
      if (n.kind() == USEQ_KIND_NOTE) {
        if (drumStyle()) {
          insDrum_ = n.note;
          insPitched_ = -1;                              // new notes: this drum
          const char* nm = sndName(n.note);              // the long sound name in the status line
          useq_ui_message(nm[0] ? nm : PSTR("NO SAMPLE"));
        }
        else insNote_ = n.note;
      }
      if (n.kind() == USEQ_KIND_CHORD) insNote_ = n.note;
      // the note may have moved to another column: follow it
      StepView v;
      stepView(trkStep_, v);
      for (uint8_t s = 0; s < 3; s++) if (v.note[s] == ni) trkCol_ = (int8_t)(s * 2);
    }
    else if (n.kind() == USEQ_KIND_CHORD) {               // chord type / size
      uint8_t type = useq_chord_type(n.aux), cnt = useq_chord_count(n.aux);
      if (coarse) cnt = (uint8_t)clampi((int32_t)cnt + (d > 0 ? 1 : -1), 1, 8);
      else type = (uint8_t)((type + (d > 0 ? 1 : USEQ_CHORD_COUNT - 1)) % USEQ_CHORD_COUNT);
      n.aux = useq_chord_aux(type, cnt);
      useqStore.setNoteAux(pat(), (uint16_t)idx, n.aux);
      insChord_ = n.aux;
      tgt_ = n;
      {                                                  // the chord in words (the cell shows only its type)
        char m[24];
        const uint8_t tv = useqStore.track(psTrack_).chordVoices;   // the track that plays the pattern
        if (tv) snprintf(m, sizeof(m), PSTR("%s TRACK:%u VOI"), useq_chord_names[type % USEQ_CHORD_COUNT], tv);
        else snprintf(m, sizeof(m), PSTR("%s %u VOICES"), useq_chord_names[type % USEQ_CHORD_COUNT], cnt);
        useq_ui_message(m);
      }
    }
    else {                                                // velocity
      n.vel = (uint8_t)clampi((int32_t)n.vel + d * (coarse ? 10 : 1), 1, 127);
      useqStore.setNoteVelocity(pat(), (uint16_t)idx, n.vel);
      insVel_ = n.vel;
      tgt_ = n;
    }
    audition(tgt_);
  }
  else {
    const int32_t fi = useqStore.findFx(pat(), trkStep_, tgtFxSlot_);
    if (fi < 0) { global_edit_state = false; dBody_ = true; return; }
    const UseqFx f = useqStore.fx(pat())[fi];
    if (((trkCol_ - 6) & 1) == 0) {                         // command
      int16_t c = f.cmd;
      do {
        c = (int16_t)((c + (d > 0 ? 1 : USEQ_FX_COUNT - 1)) % USEQ_FX_COUNT);
      } while (c != USEQ_FX_NONE && !cmdAllowed(style(), (uint8_t)c));
      useqStore.setFx(pat(), trkStep_, tgtFxSlot_, (uint8_t)c, useq_fx_param_default[c], f.target);
      if (c == USEQ_FX_NONE) { global_edit_state = false; dBody_ = true; dInfo_ = true; useq_ui_message(PSTR("FX REMOVED")); return; }
      insFxCmd_ = (uint8_t)c;
      useq_ui_message(kFxLong[c]);                        // the FX in words (the cell: 2 letters)
    }
    else {                                                // value (FX INS: the instruments in the lists' order, MIDI ports, CV)
      const int16_t v = f.cmd == USEQ_FX_INS ? stepDest(f.val, (int8_t)d, 1)
        : clampi((int32_t)f.val + d * (coarse ? 10 : 1), 0, useq_fx_param_max[f.cmd]);
      useqStore.setFx(pat(), trkStep_, tgtFxSlot_, f.cmd, (uint8_t)v, f.target);
      useq_ui_message(kFxLong[f.cmd < USEQ_FX_COUNT ? f.cmd : 0]);
    }
  }
  prevVer_ = useqStore.version(pat());
  dBody_ = true;      // trkDraw() will notice the new version / step and redraw the preview
  dInfo_ = true;
}

USEQ_FLASHMEM UseqEncResult UseqPattView::trkEncoder(const EncoderEvents& r, const EncoderEvents& l) {
  if (r.pressed) trkPress();
  if (detail_) return USEQ_ENC_DONE;
  if (global_edit_state) {
    if (r.turned) trkEditDelta((int8_t)r.dir, false);
    if (l.turned) trkEditDelta((int8_t)l.dir, true);
    return USEQ_ENC_DONE;
  }
  if (r.turned) {
    trkStep_ = (uint8_t)clampi((int32_t)trkStep_ + (int8_t)r.dir, 0, USEQ_MAX_STEPS - 1);
    trkScroll();
    dBody_ = dInfo_ = true;
  }
  if (l.turned) {
    const int8_t oldCol = trkCol_;
    trkCol_ = (int8_t)clampi((int32_t)trkCol_ + (int8_t)l.dir, -1, typeButton2() ? 12 : 11);   // 11 TYPE, 12 CHORD / PITCHED
    trkDrawRow(trkStep_);
    if (oldCol >= 11 || trkCol_ >= 11) trkDrawTypeButtons();   // the cursor on / off the buttons
    dInfo_ = true;
  }
  return USEQ_ENC_DONE;
}

USEQ_FLASHMEM void UseqPattView::trkTouch(const UseqTouch& t) {
  // - + : the previous / next pattern (as the PAT field; repeats while held)
  if (t.x >= PRV_X && t.y >= TT_Y2 && t.y < TT_Y2 + BUTTON_H && (t.pressed || t.repeat)) {
    const bool wasEditing = global_edit_state;
    headerChange(HF_PAT, t.x < PRV_X + (W - PRV_X) / 2 ? -1 : +1);
    global_edit_state = wasEditing;
    dHeader_ = dBody_ = dInfo_ = true;
    prvKey_ = 0;
    return;
  }
  if (!t.pressed) return;
  if (t.x >= PRV_X && t.y < TT_Y + BUTTON_H) { trkTypeButton(0); return; }              // TYPE
  if (t.x >= PRV_X && t.y >= prvY0() - 6 && t.y < prvY1()) {                            // preview: jump to that step
    const int32_t s = (int32_t)(t.x - PRV_X) * len() / (W - PRV_X);
    if (global_edit_state) trkLeaveEdit();
    trkStep_ = (uint8_t)clampi(s, 0, len() - 1);
    dBody_ = dInfo_ = true;
    return;
  }
  if (t.y < TRK_Y) return;
  const uint8_t step = (uint8_t)(trkTop_ + (t.y - TRK_Y) / TRK_ROW_H);
  if (step >= trkTop_ + trkRows()) return;
  int8_t col = -1;
  for (int8_t c = -1; c < 11; c++)
    if (t.x >= trkX(c) && t.x < trkX(c) + trkW(c)) col = c;
  if (step == trkStep_ && col == trkCol_) {   // second tap on the cell: edit / done
    trkPress();
    return;
  }
  if (global_edit_state) trkLeaveEdit();
  trkStep_ = step;
  trkCol_ = col;
  dBody_ = dInfo_ = true;    // preview follows the new step
}

USEQ_FLASHMEM void UseqPattView::trkInfo(char* b, size_t n) {
  StepView v;
  stepView(trkStep_, v);
  if (trkCol_ < 0) {              // step column: pattern summary (key, usage)
    defaultInfo(b, n);
    return;
  }
  if (trkCol_ == 10) {
    snprintf(b, n, PSTR("STEP %u: %u NOTES %u CTRL %u FX  PRESS: ALL"), trkStep_ + 1, v.notes, v.other, v.fxCount);
    return;
  }
  if (trkCol_ == 11) { snprintf(b, n, PSTR("CONTENT TYPE OF P%02u  PRESS: NEXT"), pat()); return; }

  if (trkCol_ < 6) {
    const int32_t idx = global_edit_state ? findTarget() : v.note[trkCol_ / 2];
    if (idx < 0) {
      if (trkStep_ >= len()) { snprintf(b, n, PSTR("BEYOND LENGTH (%u)"), len()); return; }
      char nn[8];
      if (drumStyle()) snprintf(b, n, PSTR("EMPTY  PRESS: NEW %s"), sndName(insHit()));
      else { ug_note_name(insNote_, nn); snprintf(b, n, PSTR("EMPTY  PRESS: NEW NOTE %s"), nn); }
      return;
    }
    if (delMark_) { snprintf(b, n, PSTR("PRESS: DELETE   TURN UP: KEEP")); return; }
    const UseqNote& e = useqStore.notes(pat())[idx];
    char nn[8];
    ug_note_name(e.note, nn);
    const unsigned lenSteps10 = (unsigned)(e.len * 10u / USEQ_TICKS_PER_STEP);
    switch (e.kind()) {
    case USEQ_KIND_CHORD:
      snprintf(b, n, PSTR("%s %s x%u  VEL %u  LEN %u.%u  L%u"), nn, useq_chord_names[useq_chord_type(e.aux) % USEQ_CHORD_COUNT],
        useq_chord_count(e.aux), e.vel, lenSteps10 / 10, lenSteps10 % 10, e.layer() + 1);
      break;
    case USEQ_KIND_PITCHED_DRUM:
      snprintf(b, n, PSTR("%s  PITCH %s  VEL %u"), useq_pitched_name(e.aux), nn, e.vel);
      break;
    default:
      if (drumStyle()) snprintf(b, n, PSTR("%s  VEL %u  TICK %u  L%u"), sndName(e.note), e.vel, e.tick, e.layer() + 1);
      else if (e.len == USEQ_LEN_LATCH) snprintf(b, n, PSTR("%s  VEL %u  LATCH  TICK %u  L%u"), nn, e.vel, e.tick, e.layer() + 1);
      else snprintf(b, n, PSTR("%s  VEL %u  LEN %u.%u  TICK %u  L%u"), nn, e.vel, lenSteps10 / 10, lenSteps10 % 10, e.tick, e.layer() + 1);
      break;
    }
    return;
  }
  const uint8_t slot = (uint8_t)((trkCol_ - 6) / 2);
  if (v.fx[slot] < 0) {
    snprintf(b, n, PSTR("NO FX  PRESS: NEW %s"), kFxLong[cmdAllowed(style(), insFxCmd_) ? insFxCmd_ : (uint8_t)USEQ_FX_REV]);
    return;
  }
  const UseqFx& f = useqStore.fx(pat())[v.fx[slot]];
  char vt[12];
  fxValueText(f.cmd, f.val, vt);
  char tg[10] = "TRACK";
  if (f.target != USEQ_FX_TARGET_TRACK) useq_dest_name(f.target, tg);
  snprintf(b, n, PSTR("%s %s  ON %s"), kFxLong[f.cmd < USEQ_FX_COUNT ? f.cmd : 0], vt, tg);
}

// ============================================================================
//  Step editor: every event and FX of one step (live recordings, chords,
//  controllers, many FX), opened from the "+" column of the tracker
// ============================================================================
namespace {
  enum DetField : uint8_t {
    FI_NONE = 0, FI_NOTE, FI_VEL, FI_LEN, FI_TICK, FI_LAYER, FI_DEL, FI_CHTYPE, FI_SAMPLE,
    FI_CC, FI_VALUE, FI_PB, FI_AUTO, FI_FXCMD, FI_FXVAL, FI_FXTGT, FI_FXUP, FI_ADD
  };
  constexpr uint8_t DET_SLOTS = 6;
  // slot fields tile the row: label | 5 value fields | gap | DEL
  const int16_t kDetX[DET_SLOTS] = { 32, 68, 104, 152, 188, 278 };
  const int16_t kDetW[DET_SLOTS] = { 36, 36, 48, 36, 26, 42 };
  constexpr int16_t DET_GAP_X = 214, DET_GAP_W = 64;
  const uint8_t kDetFields[USEQ_KIND_COUNT + 1][DET_SLOTS] = {
    { FI_NOTE,  FI_VEL,    FI_LEN,    FI_TICK,  FI_LAYER, FI_DEL },   // NOTE
    { FI_NOTE,  FI_CHTYPE, FI_LEN,    FI_TICK,  FI_LAYER, FI_DEL },   // CHORD
    { FI_NOTE,  FI_VEL,    FI_SAMPLE, FI_TICK,  FI_LAYER, FI_DEL },   // PITCHED DRUM
    { FI_CC,    FI_VALUE,  FI_NONE,   FI_TICK,  FI_LAYER, FI_DEL },   // CC
    { FI_PB,    FI_NONE,   FI_NONE,   FI_TICK,  FI_LAYER, FI_DEL },   // PITCH BEND
    { FI_NONE,  FI_VALUE,  FI_NONE,   FI_TICK,  FI_LAYER, FI_DEL },   // PRESSURE
    { FI_NOTE,  FI_VALUE,  FI_NONE,   FI_TICK,  FI_LAYER, FI_DEL },   // POLY PRESSURE
    { FI_AUTO,  FI_VALUE,  FI_NONE,   FI_TICK,  FI_LAYER, FI_DEL },   // AUTOMATION
    { FI_FXCMD, FI_FXVAL,  FI_FXTGT,  FI_FXUP,  FI_NONE,  FI_DEL },   // FX row
  };
  const char* const kKindLabel[USEQ_KIND_COUNT] = { "NOTE", "CHRD", "PDRM", "CC", "BEND", "PRES", "PPRS", "AUTO" };

  // The order: TRACK, the internal instruments (list order), USB 1-16,
  // DIN 1-16, INT 1-16, CV. Positions are worked out (no table in RAM).
  static constexpr uint8_t DEST_ORDER_N = 1 + USEQ_INS_NUM + (USEQ_DEST_CV - USEQ_DEST_USB_BASE) + 1;
  USEQ_FLASHMEM uint8_t destAt(uint8_t pos) {
    if (pos == 0) return USEQ_FX_TARGET_TRACK;
    if (pos <= USEQ_INS_NUM) return useq_ins_list[pos - 1];
    return (uint8_t)(USEQ_DEST_USB_BASE + (pos - 1 - USEQ_INS_NUM));   // .. CV last
  }
  USEQ_FLASHMEM uint8_t destPos(uint8_t t) {
    if (t == USEQ_FX_TARGET_TRACK) return 0;
    const int8_t p = useq_ins_pos(t);
    if (p >= 0) return (uint8_t)(1 + p);
    if (t >= USEQ_DEST_USB_BASE && t <= USEQ_DEST_CV) return (uint8_t)(1 + USEQ_INS_NUM + (t - USEQ_DEST_USB_BASE));
    return 0;
  }
  // the next one in that order (first = 0: with TRACK, 1: without)
  USEQ_FLASHMEM uint8_t stepDest(uint8_t t, int8_t d, uint8_t first) {
    const uint8_t n = (uint8_t)(DEST_ORDER_N - first);
    uint8_t pos = (uint8_t)(destPos(t) - (destPos(t) >= first ? first : 0));
    if (pos >= n) pos = 0;
    return destAt((uint8_t)(first + (pos + (d > 0 ? 1 : n - 1)) % n));
  }
  USEQ_FLASHMEM uint8_t nextTarget(uint8_t t, int8_t d) { return stepDest(t, d, 0); }
}  // namespace

USEQ_FLASHMEM void UseqPattView::detOpen(uint8_t step) {
  detail_ = true;
  detStep_ = step;
  detRow_ = 0;
  detTop_ = 0;
  detField_ = 0;
  global_edit_state = false;
  detBuild();
  dFull_ = true;
}

USEQ_FLASHMEM void UseqPattView::detBuild() {
  detCount_ = 0;
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), detStep_, first);
  const UseqNote* n = useqStore.notes(pat());
  const uint8_t mask = layerMask();
  for (uint16_t i = first; i < first + cnt && detCount_ < DET_MAX - 8; i++) {
    if (!((mask >> n[i].layer()) & 1)) continue;
    det_[detCount_++] = { DR_EVENT, (int32_t)i, n[i], 0 };
  }
  uint16_t ff;
  const uint8_t fc = useqStore.stepFx(pat(), detStep_, ff);
  for (uint8_t s = 0; s < fc; s++) det_[detCount_++] = { DR_FX, (int32_t)(ff + s), UseqNote{}, s };
  det_[detCount_++] = { DR_ADD_NOTE, -1, UseqNote{}, 0 };
  det_[detCount_++] = { DR_ADD_CC, -1, UseqNote{}, 0 };
  det_[detCount_++] = { DR_ADD_PB, -1, UseqNote{}, 0 };
  det_[detCount_++] = { DR_ADD_FX, -1, UseqNote{}, 0 };
  if (detRow_ >= detCount_) detRow_ = detCount_ - 1;
}

USEQ_FLASHMEM void UseqPattView::detRefind() {
  const DetRow cur = det_[detRow_];
  detBuild();
  for (uint8_t i = 0; i < detCount_; i++) {
    const DetRow& r = det_[i];
    if (cur.type == DR_EVENT && r.type == DR_EVENT && useq_note_key(r.key) == useq_note_key(cur.key)) { detRow_ = i; return; }
    if (cur.type == DR_FX && r.type == DR_FX && r.fxSlot == cur.fxSlot) { detRow_ = i; return; }
  }
}

USEQ_FLASHMEM uint8_t UseqPattView::detFieldCount(const DetRow& r) const {
  return r.type >= DR_ADD_NOTE ? 1 : DET_SLOTS;
}

USEQ_FLASHMEM static uint8_t detFieldId(const UseqNote& key, uint8_t type, uint8_t slot) {
  if (type >= 2) return FI_ADD;                 // add rows
  if (type == 1) return kDetFields[USEQ_KIND_COUNT][slot];
  return kDetFields[key.kind()][slot];
}

// bottom bar of the step editor: name and steps of the field being edited
USEQ_FLASHMEM void UseqPattView::detBarSpec(BarSpec& b) const {
  static const char* const k10[4] = { "-10", "-1", "+1", "+10" };
  static const char* const kOct[4] = { "-OCT", "-1", "+1", "+OCT" };
  static const char* const k1[4] = { "-1", "-1", "+1", "+1" };
  static const char* const kLen[4] = { "-STEP", "-1", "+1", "+STEP" };
  static const char* const kPb[4] = { "-1024", "-64", "+64", "+1024" };
  static const char* const kChord[4] = { "-NOTES", "<", ">", "+NOTES" };
  static const char* const kSel[4] = { "<", "<", ">", ">" };
  auto set = [&](const char* f, const char* const* l) { b.field = f; for (uint8_t i = 0; i < 4; i++) b.lab[i] = l[i]; };
  const DetRow& r = det_[detRow_];
  switch (detFieldId(r.key, r.type, detField_)) {
  case FI_NOTE:   set("NOTE", kOct); break;
  case FI_VEL:    set("VELOC", k10); break;
  case FI_LEN:    set("LENGTH", kLen); break;
  case FI_TICK:   set("TICK", k1); break;
  case FI_LAYER:  set("LAYER", k1); break;
  case FI_SAMPLE: set("SAMPLE", k1); break;
  case FI_CC:     set("CC", k10); break;
  case FI_PB:     set("BEND", kPb); break;
  case FI_CHTYPE: set("CHORD", kChord); break;
  case FI_FXCMD:  set("FX", kSel); break;
  case FI_FXVAL:  set("FX VAL", k10); break;
  case FI_FXTGT:  set("TARGET", kSel); break;
  case FI_AUTO:   set("AUTO", kSel); break;
  default:        set(PSTR("VALUE"), k10); break;
  }
}

USEQ_FLASHMEM void UseqPattView::detFieldRect(const DetRow& r, uint8_t f, int16_t& x, int16_t& w) const {
  if (r.type >= DR_ADD_NOTE) { x = 32; w = W - 32; return; }
  x = kDetX[f];
  w = kDetW[f];
}

USEQ_FLASHMEM void UseqPattView::detFieldText(const DetRow& r, uint8_t f, char* b) const {
  b[0] = 0;
  if (r.type >= DR_ADD_NOTE) {
    static const char* const a[] = { "+ NOTE", "+ CONTROLLER", "+ PITCH BEND", "+ FX" };
    strcpy(b, a[r.type - DR_ADD_NOTE]);
    return;
  }
  const uint8_t id = detFieldId(r.key, r.type, f);
  if (r.type == DR_FX) {
    const UseqFx& x = useqStore.fx(pat())[r.idx];
    switch (id) {
    case FI_FXCMD: strcpy(b, useq_fx_names[x.cmd < USEQ_FX_COUNT ? x.cmd : 0]); break;
    case FI_FXVAL: fxValueText(x.cmd, x.val, b); b[5] = 0; break;
    case FI_FXTGT: if (x.target == USEQ_FX_TARGET_TRACK) strcpy(b, "TRACK"); else useq_dest_name(x.target, b); b[7] = 0; break;
    case FI_FXUP:  strcpy(b, x.slot ? "UP" : "--"); break;
    case FI_DEL:   strcpy(b, "DEL"); break;
    default: break;
    }
    return;
  }
  const UseqNote& e = useqStore.notes(pat())[r.idx];
  switch (id) {
  case FI_NOTE:   if (drumStyle() && e.kind() == USEQ_KIND_NOTE) sndShort(e.note, b, 5); else ug_note_name(e.note, b); break;
  case FI_VEL:    sprintf(b, "V%u", e.vel); break;
  case FI_VALUE:  sprintf(b, "=%u", e.vel); break;
  case FI_LEN:    if (e.len == USEQ_LEN_LATCH) strcpy(b, "LATCH"); else sprintf(b, "L%u", e.len); break;
  case FI_TICK:   sprintf(b, "T%u", e.tick); break;
  case FI_LAYER:  sprintf(b, "L%u", e.layer() + 1); break;
  case FI_DEL:    strcpy(b, "DEL"); break;
  case FI_CHTYPE: sprintf(b, "%s%u", useq_chord_names[useq_chord_type(e.aux) % USEQ_CHORD_COUNT], useq_chord_count(e.aux)); b[5] = 0; break;
  case FI_SAMPLE: { const char* nm = useq_pitched_name(e.aux); uint8_t k = 0; for (; k < 5 && nm[k]; k++) b[k] = (char)toupper((unsigned char)nm[k]); b[k] = 0; if (!k) sprintf(b, "S%u", e.aux); break; }
  case FI_CC:     sprintf(b, "CC%u", e.note); break;
  case FI_PB:     sprintf(b, "%+d", useq_pitchbend_value(e)); break;
  case FI_AUTO:   strcpy(b, e.note == USEQ_AUTO_TRACK_MUTE ? "TMUTE" : "LMUTE"); break;
  default: break;
  }
}

USEQ_FLASHMEM void UseqPattView::detDrawRow(uint8_t vis) {
  const uint8_t rows = (uint8_t)((bodyBottom() - DET_Y) / DET_ROW_H);
  if (vis < detTop_ || vis >= detTop_ + rows) return;
  const uint8_t slot = vis - detTop_;
  const uint16_t ci = CI_BODY + slot * 8;
  const int16_t y = DET_Y + slot * DET_ROW_H;
  if ((barShown_ || editingNow()) && y + DET_ROW_H > VBAR_Y) return;   // under the value bar
  if (vis >= detCount_) {                      // empty line
    ug_field(cache_, ci, 0, y, W, DET_ROW_H, "", 0, 0, COLOR_BACKGROUND, COLOR_BACKGROUND);
    for (uint8_t k = 1; k < 8; k++) cache_.forget(ci + k);
    return;
  }
  const DetRow& r = det_[vis];
  const bool cur = vis == detRow_;
  const uint16_t rbg = cur ? C_ROW : COLOR_BACKGROUND;
  char lab[8] = "";
  uint16_t lc = GREY1;
  if (r.type == DR_EVENT) {
    const UseqNote& e = useqStore.notes(pat())[r.idx];
    strcpy(lab, kKindLabel[e.kind()]);
    lc = e.kind() == USEQ_KIND_PITCHED_DRUM ? COLOR_PITCHSMP : kLayerColor[e.layer()];
  }
  else if (r.type == DR_FX) {
    snprintf(lab, sizeof(lab), PSTR("FX%u"), r.fxSlot + 1);
    lc = COLOR_CHORDS;
  }
  ug_field(cache_, ci, 0, y, 32, DET_ROW_H, lab, 3, 3, lc, rbg);
  if (r.type >= DR_ADD_NOTE) {
    char b[16];
    detFieldText(r, 0, b);
    const bool sel = cur && detField_ == 0;
    ug_field(cache_, ci + 1, 32, y, W - 32, DET_ROW_H, b, 2, 3, sel ? COLOR_SYSTEXT : GREY2,
      sel ? (global_edit_state ? C_EDIT : C_CURSOR) : rbg);
    for (uint8_t k = 2; k < 8; k++) cache_.forget(ci + k);
    return;
  }
  const bool pitchedRow = r.type == DR_EVENT && useqStore.notes(pat())[r.idx].kind() == USEQ_KIND_PITCHED_DRUM;
  for (uint8_t f = 0; f < DET_SLOTS; f++) {
    char b[16] = "";
    const bool none = detFieldId(r.key, r.type, f) == FI_NONE;
    if (!none) detFieldText(r, f, b);
    const bool sel = cur && f == detField_ && !none;
    const uint16_t glow = (sel && !global_edit_state) ? useq_glow_bg() : 0;   // GLOW: the cursor field
    const uint16_t bg = sel ? (global_edit_state ? C_EDIT : (glow ? glow : C_CURSOR)) : rbg;
    ug_field(cache_, ci + 1 + f, kDetX[f], y, kDetW[f], DET_ROW_H, b, 2, 3,
      glow ? COLOR_BACKGROUND : (sel ? COLOR_SYSTEXT : (pitchedRow ? COLOR_PITCHSMP : GREY1)), bg);
  }
  ug_field(cache_, ci + 7, DET_GAP_X, y, DET_GAP_W, DET_ROW_H, "", 0, 0, rbg, rbg);
}

USEQ_FLASHMEM void UseqPattView::detDraw(bool full) {
  uint16_t ff;
  const uint8_t fx = useqStore.stepFx(pat(), detStep_, ff);
  const uint8_t ev = detCount_ > 4 ? (uint8_t)(detCount_ - 4 - fx) : 0;
  char t[40];
  snprintf(t, sizeof(t), PSTR("STEP %u   %u EVENTS   %u FX"), detStep_ + 1, ev, fx);
  ug_field_c(cache_, CI_BODY + 90, 0, BODY_Y, 60, BUTTON_H, PSTR("BACK"), C_BTNTXT, C_BTN);
  ug_field(cache_, CI_BODY + 91, 62, BODY_Y, W - 62 - 50, BUTTON_H, t, 6, 7, GREY1, COLOR_BACKGROUND);
  (void)full;
  const uint8_t rows = (uint8_t)((bodyBottom() - DET_Y) / DET_ROW_H);
  if (detRow_ < detTop_) detTop_ = detRow_;
  if (detRow_ >= detTop_ + rows) detTop_ = detRow_ - rows + 1;
  for (uint8_t v = detTop_; v < detTop_ + rows; v++) detDrawRow(v);
}

USEQ_FLASHMEM void UseqPattView::detPress() {
  DetRow& r = det_[detRow_];
  if (r.type >= DR_ADD_NOTE) {
    snapshot();
    UseqNote n{};
    int32_t res = -1;
    switch (r.type) {
    case DR_ADD_NOTE:
      n = insertProto(detStep_);
      while (useqStore.findNote(pat(), n.step, n.tick, n.kind(), n.note, n.layer()) >= 0 && n.note < 127) n.note++;
      res = useqStore.insertNote(pat(), n, USEQ_DUP_KEEP);
      audition(n);
      break;
    case DR_ADD_CC:
      n = useq_make_note(detStep_, 0, 1, 64, 0, insLayer(), USEQ_KIND_CC);
      while (useqStore.findNote(pat(), n.step, n.tick, n.kind(), n.note, n.layer()) >= 0 && n.tick < 23) n.tick++;
      res = useqStore.insertNote(pat(), n, USEQ_DUP_KEEP);
      break;
    case DR_ADD_PB:
      n = useq_make_pitchbend(detStep_, 0, 0, insLayer());
      while (useqStore.findNote(pat(), n.step, n.tick, n.kind(), 0, n.layer()) >= 0 && n.tick < 23) n.tick++;
      res = useqStore.insertNote(pat(), n, USEQ_DUP_KEEP);
      break;
    default: {
      uint8_t cmd = cmdAllowed(style(), insFxCmd_) ? insFxCmd_ : (uint8_t)USEQ_FX_REV;
      const int32_t s = useqStore.addFx(pat(), detStep_, cmd, useq_fx_param_default[cmd]);
      if (s < 0) { useq_ui_message(PSTR("FX FULL")); return; }
      detBuild();
      for (uint8_t i = 0; i < detCount_; i++) if (det_[i].type == DR_FX && det_[i].fxSlot == s) detRow_ = i;
      detField_ = 0;
      dBody_ = dInfo_ = true;
      return;
    }
    }
    if (res < 0) { useq_ui_message(PSTR("CANNOT ADD")); return; }
    detBuild();
    for (uint8_t i = 0; i < detCount_; i++)
      if (det_[i].type == DR_EVENT && useq_note_key(det_[i].key) == useq_note_key(n)) detRow_ = i;
    detField_ = 0;
    dBody_ = dInfo_ = true;
    return;
  }

  const uint8_t id = detFieldId(r.key, r.type, detField_);
  if (id == FI_DEL) {
    snapshot();
    if (r.type == DR_EVENT) useqStore.removeNoteAt(pat(), (uint16_t)r.idx);
    else useqStore.removeFx(pat(), detStep_, r.fxSlot);
    detBuild();
    global_edit_state = false;
    dBody_ = dInfo_ = true;
    return;
  }
  if (id == FI_FXUP) {
    if (r.fxSlot > 0) {
      snapshot();
      useqStore.moveFx(pat(), detStep_, r.fxSlot, -1);
      r.fxSlot--;
      detRefind();
      dBody_ = dInfo_ = true;
    }
    return;
  }
  if (!global_edit_state) snapshot();
  global_edit_state = !global_edit_state;
  detDrawRow(detRow_);
  dInfo_ = true;
}

USEQ_FLASHMEM void UseqPattView::detDelta(int16_t d, bool coarse) {
  DetRow& r = det_[detRow_];
  const uint8_t id = detFieldId(r.key, r.type, detField_);
  if (r.type == DR_FX) {
    const UseqFx f = useqStore.fx(pat())[r.idx];
    if (id == FI_FXCMD) {
      int16_t c = f.cmd;
      do { c = (int16_t)((c + (d > 0 ? 1 : USEQ_FX_COUNT - 1)) % USEQ_FX_COUNT); } while (c != USEQ_FX_NONE && !cmdAllowed(style(), (uint8_t)c));
      useqStore.setFx(pat(), detStep_, r.fxSlot, (uint8_t)c, useq_fx_param_default[c], f.target);
      if (c == USEQ_FX_NONE) { global_edit_state = false; detBuild(); dBody_ = true; dInfo_ = true; return; }
      insFxCmd_ = (uint8_t)c;
    }
    else if (id == FI_FXVAL) {
      // FX INS: the instruments in the order of the lists, then MIDI ports, CV
      const uint8_t v = f.cmd == USEQ_FX_INS ? stepDest(f.val, (int8_t)d, 1)
        : (uint8_t)clampi((int32_t)f.val + d * (coarse ? 10 : 1), 0, useq_fx_param_max[f.cmd]);
      useqStore.setFx(pat(), detStep_, r.fxSlot, f.cmd, v, f.target);
    }
    else if (id == FI_FXTGT) {
      useqStore.setFx(pat(), detStep_, r.fxSlot, f.cmd, f.val, nextTarget(f.target, (int8_t)d));
    }
    detRefind();
    detDrawRow(detRow_);
    dInfo_ = true;
    return;
  }

  UseqNote n = useqStore.notes(pat())[r.idx];
  switch (id) {
  case FI_NOTE:
    if (sdrumStyle() && n.kind() == USEQ_KIND_NOTE) {   // synth drums: only the kit's sounds
      int16_t i = useq_sdrum_index(n.note);
      for (int16_t k = 0; k < (coarse ? 4 : 1); k++) {
        const int16_t j = useq_sdrum_step(i, d > 0 ? 1 : -1);
        if (j < 0) break;
        i = j;
      }
      if (i >= 0) { n.note = useq_sdrum_note(i); useq_ui_message(useq_sdrum_name(n.note)); }
    }
    else n.note = (uint8_t)clampi((int32_t)n.note + d * (coarse ? 12 : 1), 0, 127);
    break;
  case FI_VEL:    n.vel = (uint8_t)clampi((int32_t)n.vel + d * (coarse ? 10 : 1), 1, 127); break;
  case FI_VALUE:  n.vel = (uint8_t)clampi((int32_t)n.vel + d * (coarse ? 10 : 1), 0, 127); break;
  case FI_LEN:    n.len = (uint16_t)clampi((int32_t)n.len + d * (coarse ? USEQ_TICKS_PER_STEP : 1), 0, 32000); break;
  case FI_TICK:   n.tick = (uint8_t)clampi((int32_t)n.tick + d, 0, USEQ_TICKS_PER_STEP - 1); break;
  case FI_LAYER:  n.setLayer((uint8_t)clampi((int32_t)n.layer() + d, 0, USEQ_NUM_LAYERS - 1)); break;
  case FI_SAMPLE: {                                  // the next pitched sample
    const int16_t k = useq_pitched_next(n.aux, d > 0 ? 1 : -1);
    if (k >= 0) { n.aux = (uint8_t)k; useq_ui_message(useq_pitched_name((uint8_t)k)); }
    break;
  }
  case FI_CC:     n.note = (uint8_t)clampi((int32_t)n.note + d * (coarse ? 10 : 1), 0, 127); break;
  case FI_AUTO:   n.note = n.note == USEQ_AUTO_LAYER_MUTES ? USEQ_AUTO_TRACK_MUTE : USEQ_AUTO_LAYER_MUTES; break;
  case FI_CHTYPE: {
    uint8_t type = useq_chord_type(n.aux), cnt = useq_chord_count(n.aux);
    if (coarse) cnt = (uint8_t)clampi((int32_t)cnt + (d > 0 ? 1 : -1), 1, 8);
    else type = (uint8_t)((type + (d > 0 ? 1 : USEQ_CHORD_COUNT - 1)) % USEQ_CHORD_COUNT);
    n.aux = useq_chord_aux(type, cnt);
    break;
  }
  case FI_PB: {
    const int16_t v = clampi((int32_t)useq_pitchbend_value(n) + d * (coarse ? 1024 : 64), -8192, 8191);
    const UseqNote pb = useq_make_pitchbend(n.step, n.tick, v, n.layer());
    n.vel = pb.vel;
    n.aux = pb.aux;
    break;
  }
  default: return;
  }
  const int32_t ni = useqStore.replaceNoteAt(pat(), (uint16_t)r.idx, n);
  if (ni < 0) return;
  r.key = n;
  if (useq_kind_is_note(n.kind())) audition(n);
  detRefind();
  dBody_ = true;      // order may have changed
  dInfo_ = true;
}

USEQ_FLASHMEM UseqEncResult UseqPattView::detEncoder(const EncoderEvents& r, const EncoderEvents& l) {
  if (r.pressed) detPress();
  if (global_edit_state) {
    if (r.turned) detDelta((int8_t)r.dir, false);
    if (l.turned) detDelta((int8_t)l.dir, true);
    return USEQ_ENC_DONE;
  }
  if (r.turned) {
    const int16_t nr = (int16_t)detRow_ + (int8_t)r.dir;
    if (nr < 0) {                       // above the first row: back to the editor
      detail_ = false;
      dFull_ = true;
      return USEQ_ENC_DONE;
    }
    const uint8_t old = detRow_;
    detRow_ = (uint8_t)clampi(nr, 0, detCount_ - 1);
    if (detField_ >= detFieldCount(det_[detRow_])) detField_ = 0;
    while (det_[detRow_].type < DR_ADD_NOTE && detFieldId(det_[detRow_].key, det_[detRow_].type, detField_) == FI_NONE)
      detField_++;
    const uint8_t top = detTop_;
    detDraw(false);
    if (top == detTop_) { detDrawRow(old); detDrawRow(detRow_); }
    dInfo_ = true;
  }
  if (l.turned) {
    const DetRow& row = det_[detRow_];
    int16_t f = detField_;
    do {
      f += (int8_t)l.dir;
    } while (f >= 0 && f < detFieldCount(row) && row.type < DR_ADD_NOTE &&
      detFieldId(row.key, row.type, (uint8_t)f) == FI_NONE);
    if (f >= 0 && f < detFieldCount(row)) {
      detField_ = (uint8_t)f;
      detDrawRow(detRow_);
      dInfo_ = true;
    }
  }
  return USEQ_ENC_DONE;
}

USEQ_FLASHMEM void UseqPattView::detTouch(const UseqTouch& t) {
  if (!t.pressed) return;
  if (t.y < DET_Y) {
    if (t.x < 60) { detail_ = false; dFull_ = true; }
    return;
  }
  const uint8_t vis = (uint8_t)(detTop_ + (t.y - DET_Y) / DET_ROW_H);
  if (vis >= detCount_) return;
  const DetRow& row = det_[vis];
  uint8_t field = 0;
  for (uint8_t f = 0; f < detFieldCount(row); f++) {
    int16_t x, w;
    detFieldRect(row, f, x, w);
    if (t.x >= x - 3 && t.x < x + w + 3) field = f;
  }
  if (vis == detRow_ && field == detField_) { detPress(); return; }
  const uint8_t old = detRow_;
  detRow_ = vis;
  detField_ = field;
  global_edit_state = false;
  detDrawRow(old);
  detDrawRow(detRow_);
  dInfo_ = true;
}

USEQ_FLASHMEM void UseqPattView::detInfo(char* b, size_t n) {
  const DetRow& r = det_[detRow_];
  if (r.type >= DR_ADD_NOTE) { snprintf(b, n, PSTR("PRESS: ADD TO STEP %u"), detStep_ + 1); return; }
  static const char* const names[] = {
    "", "NOTE (L: OCTAVE)", "VELOCITY", "LENGTH IN TICKS (24 = 1 STEP, 0 = LATCH)", "TICK INSIDE THE STEP (0-23)",
    "LAYER", "PRESS: DELETE", "CHORD TYPE (L: NUMBER OF NOTES)", "PITCHED SAMPLE", "CONTROLLER NUMBER",
    "VALUE", "PITCH BEND", "AUTOMATION TYPE", "FX COMMAND", "FX VALUE", "FX TARGET INSTRUMENT",
    "PRESS: EXECUTE EARLIER", ""
  };
  const uint8_t id = detFieldId(r.key, r.type, detField_);
  if (r.type == DR_FX && id == FI_FXCMD) {
    const UseqFx& f = useqStore.fx(pat())[r.idx];
    snprintf(b, n, PSTR("FX: %s"), kFxLong[f.cmd < USEQ_FX_COUNT ? f.cmd : 0]);
    return;
  }
  if (r.type == DR_EVENT && id == FI_NOTE && drumStyle()) {
    snprintf(b, n, PSTR("%s"), sndName(useqStore.notes(pat())[r.idx].note));
    return;
  }
  snprintf(b, n, PSTR("%s"), names[id < 18 ? id : 0]);
}

// ============================================================================
//  Grid: drum pattern = one row per drum sound, other patterns = note rows
//  Rows below the notes: [+ ROW (drums)] and the velocity for new notes.
// ============================================================================
USEQ_FLASHMEM void UseqPattView::grRowsBuild() {
  grRows_ = 0;
  if (sdrumStyle()) {
    // synth drums: one row per key of the kit, in key order (kick at the top);
    // hits of notes no key plays are not shown here (TRK shows them as "?nn")
    for (int16_t k = useq_sdrum_step(-1, 1); k >= 0 && grRows_ < 24; k = useq_sdrum_step(k, 1))
      grNotes_[grRows_++] = useq_sdrum_note(k);
  }
  else if (drumStyle()) {
    const UseqNote* n = useqStore.notes(pat());
    const uint16_t cnt = useqStore.noteCount(pat());
    auto add = [&](uint8_t note) {
      for (uint8_t i = 0; i < grRows_; i++) if (grNotes_[i] == note) return;
      if (grRows_ < 24) grNotes_[grRows_++] = note;
      };
    for (uint16_t i = 0; i < cnt; i++) {
      if (!((layerMask() >> n[i].layer()) & 1)) continue;
      if (n[i].kind() == USEQ_KIND_NOTE) add(n[i].note);
      else if (n[i].kind() == USEQ_KIND_PITCHED_DRUM && n[i].aux <= 45) add((uint8_t)(210 + n[i].aux));   // pitched sample rows
    }
    for (uint8_t i = 0; i < grExtraN_; i++) add(grExtra_[i]);
    if (grRows_ == 0)                      // empty pattern: kick, snare, hihat, clap, ride, crash
      for (uint8_t c = 1; c <= 6; c++) add(useq_drum_note_of_class(c, 35 + c));
    // sort: lowest note at the top (like the old drum editor)
    for (uint8_t i = 1; i < grRows_; i++)
      for (uint8_t j = i; j > 0 && grNotes_[j - 1] > grNotes_[j]; j--) {
        const uint8_t t = grNotes_[j]; grNotes_[j] = grNotes_[j - 1]; grNotes_[j - 1] = t;
      }
  }
  else {
    // center on the notes only when a pattern is opened, not on every
 // rebuild (scrolling, editing) - that undid every scroll step
    if (grLowFor_ != pat()) {
      grLowFor_ = pat();
      uint8_t lo, hi;
      if (useq_pitch_range(useqStore, pat(), lo, hi)) grLow_ = (uint8_t)clampi(((int)lo + hi) / 2 - 4, 0, 128 - grVis());
    }
    grRows_ = grVis();
    for (uint8_t i = 0; i < grVis(); i++) grNotes_[i] = (uint8_t)(grLow_ + grVis() - 1 - i);
  }
  const uint8_t last = grRows_ + (grAddRow() ? 1 : 0);   // + ROW (DRUM), then VEL
  if (grRow_ > last) grRow_ = last;
}

USEQ_FLASHMEM bool UseqPattView::grCell(uint8_t note, uint8_t step, uint8_t& vel, bool& offGrid, bool& tail) const {
  (void)tail;
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), step, first);
  const UseqNote* n = useqStore.notes(pat());
  bool found = false;
  vel = 0;
  offGrid = false;
  for (uint16_t i = first; i < first + cnt; i++) {
    if (!grMatches(n[i], note)) continue;
    if (!((layerMask() >> n[i].layer()) & 1)) continue;
    found = true;
    if (n[i].vel > vel) vel = n[i].vel;
    if (n[i].tick) offGrid = true;
  }
  return found;
}

// grid cache layout: CI_BODY + 0..7 labels, 8..135 cells, 136..151 ruler, 152 velocity
// step numbers in groups that fit their text (4 steps, or a bar when cells are narrow);
// the playhead is shown in the grid itself
USEQ_FLASHMEM void UseqPattView::grDrawRuler() {
  const int16_t cw = grCw();
  const uint8_t cols = grCols(), group = (cw * 4 >= 14) ? 4 : 16;
  const uint8_t l = len();
  for (uint8_t g = 0; g * group < cols && g < 20; g++) {
    const uint16_t step = grStart() + g * group;
    char b[4] = "";
    if (step < l) snprintf(b, sizeof(b), PSTR("%u"), step + 1);
    const uint8_t n = (uint8_t)((g + 1) * group > cols ? cols - g * group : group);
    ug_field(cache_, CI_BODY + GRC_RULER + g, GR_X + g * group * cw, BODY_Y, n * cw, 8, b, 1, 0, GREY2, COLOR_BACKGROUND);
  }
}

USEQ_FLASHMEM void UseqPattView::grDrawLabel(uint8_t vis) {
  const uint8_t row = grTop_ + vis;
  const int16_t y = GR_Y + vis * GR_ROW_H;
  const bool cur = row == grRow_ && grX_ < 0 && !hdrFocus_;
  const uint16_t bg = cur ? (global_edit_state ? C_EDIT : C_CURSOR) : C_BTN;
  char b[8];
  if (row < grRows_) {
    if (drumStyle() && isPitchedKey(grNotes_[row])) {           // a pitched sample: its name
      const char* nm = useq_pitched_name((uint8_t)(grNotes_[row] - 210));
      uint8_t k = 0;
      for (; k < 5 && nm[k]; k++) b[k] = (char)toupper((unsigned char)nm[k]);
      b[k] = 0;
    }
    else if (drumStyle()) sndShort(grNotes_[row], b, 5);
    else ug_note_name(grNotes_[row], b);
  }
  else if (row == grRows_ && grAddRow()) {
    strcpy(b, PSTR("+ROW"));
  }
  else {
    ug_field(cache_, CI_BODY + vis, 0, y, GR_X - 1, GR_ROW_H - 1, "", 0, 0, COLOR_BACKGROUND, COLOR_BACKGROUND);
    return;
  }
  const bool pitchedRow = row < grRows_ && drumStyle() && isPitchedKey(grNotes_[row]);
  ug_field(cache_, CI_BODY + vis, 0, y, GR_X - 1, GR_ROW_H - 1, b, 1, 4, cur ? COLOR_SYSTEXT : (pitchedRow ? COLOR_PITCHSMP : C_BTNTXT), bg);
}

USEQ_FLASHMEM void UseqPattView::grDrawCell(uint8_t vis, uint8_t col) {
  const uint8_t row = grTop_ + vis;
  const int16_t cw = grCw();
  const int16_t x = GR_X + col * cw, y = GR_Y + vis * GR_ROW_H;
  uint16_t bg = COLOR_BACKGROUND;
  bool on = false, off = false, tail = false, cursor = false;
  if (row < grRows_) {
    const uint16_t step = grStart() + col;
    const bool beyond = step >= len();
    uint8_t vel = 0;
    on = !beyond && grCell(grNotes_[row], (uint8_t)step, vel, off, tail);
    bg = beyond ? COLOR_BACKGROUND : ((col / 4) & 1 ? GREY4 : GREY3);
    if (on) bg = isPitchedKey(grNotes_[row]) ? COLOR_PITCHSMP : velColor(vel);   // pitched samples: their color
    cursor = row == grRow_ && (int8_t)col == grX_ && !hdrFocus_;
  }
  // playhead: empty cells of the playing column dark green
  const bool playCol = row < grRows_ && prevPlay_ >= 0 && (uint16_t)prevPlay_ == (uint16_t)(grStart() + col) && !on;
  if (playCol) bg = DARKGREEN;
  // redraw only if the look of the cell changed
  const uint32_t key = (uint32_t)bg | ((uint32_t)(on && off) << 16) | ((uint32_t)cursor << 17) | ((uint32_t)cw << 18);
  if (!cache_.changed(CI_BODY + GRC_CELL + vis * 64 + col, key)) return;
  if (cursor && cw < 8) {                         // narrow cells: the cursor fills the cell
    ug_fill(x, y, cw - 1, GR_ROW_H - 1, on ? bg : C_CURSOR);
    if (on) { ug_fill(x, y, cw - 1, 2, C_CURSOR); ug_fill(x, y + GR_ROW_H - 3, cw - 1, 2, C_CURSOR); }
    return;
  }
  ug_fill(x, y, cw - 1, GR_ROW_H - 1, bg);
  if (on && off && cw >= 8) ug_fill(x + cw - 5, y + 1, 3, 3, YELLOW);   // off the grid
  if (cursor) {
    ug_frame(x, y, cw - 1, GR_ROW_H - 1, C_CURSOR);
    ug_frame(x + 1, y + 1, cw - 3, GR_ROW_H - 3, C_CURSOR);
  }
}

USEQ_FLASHMEM void UseqPattView::grDrawVel() {
  const int16_t y = grVelY();
  if (barShown_ || editingNow()) return;      // under the value bar
  const bool cur = grRow_ == grRows_ + (grAddRow() ? 1 : 0) && !hdrFocus_;
  if (pitchedSlider()) {                        // PITCH: the hit under the cursor, else new hits
    const int32_t hi = grPitchedHitAt();
    const uint8_t p = hi >= 0 ? useqStore.notes(pat())[hi].note : insPitch_;
    if (!cache_.changed(CI_BODY + GRC_VEL, 0x10000UL | (uint32_t)p | ((uint32_t)cur << 8) | ((uint32_t)(hi >= 0) << 9))) return;
    ug_box(0, y, GR_X - 1, INFO_Y - y - 1, PSTR("PIT"), cur ? COLOR_SYSTEXT : C_BTNTXT, cur ? C_CURSOR : C_BTN);
    const int16_t sx = GR_X, sw = W - GR_X - 30;
    const int16_t fw = (int16_t)((int32_t)p * sw / 127);
    ug_fill(sx, y + 4, fw, 7, COLOR_PITCHSMP);
    ug_fill(sx + fw, y + 4, sw - fw, 7, GREY3);
    char nb[6];
    ug_note_name(p, nb);
    ug_textf(W - 26, y + 4, hi >= 0 ? COLOR_SYSTEXT : GREY1, COLOR_BACKGROUND, PSTR("%-4s"), nb);
    return;
  }
  const int32_t vh = grVelHitAt();              // VEL: the hit under the cursor, else new hits
  const uint8_t vel = vh >= 0 ? useqStore.notes(pat())[vh].vel : grVel_;
  if (!cache_.changed(CI_BODY + GRC_VEL, (uint32_t)vel | ((uint32_t)cur << 8) | ((uint32_t)(vh >= 0) << 9))) return;
  ug_box(0, y, GR_X - 1, INFO_Y - y - 1, PSTR("VEL"), cur ? COLOR_SYSTEXT : C_BTNTXT, cur ? C_CURSOR : C_BTN);
  const int16_t sx = GR_X, sw = W - GR_X - 30;
  const int16_t fw = (int16_t)((int32_t)vel * sw / 127);
  ug_fill(sx, y + 4, fw, 7, velColor(vel));
  ug_fill(sx + fw, y + 4, sw - fw, 7, GREY3);
  ug_textf(W - 26, y + 4, vh >= 0 ? COLOR_SYSTEXT : GREY1, COLOR_BACKGROUND, PSTR("%3u"), vel);
}

USEQ_FLASHMEM void UseqPattView::grDraw(bool full) {
  if (grBar_ >= grPages()) grBar_ = 0;
  if (full) grShownCw_ = grCw();                    // (the area is clear)
  if (grShownCw_ != grCw()) {                       // another length: nothing of the old cells stays
    grShownCw_ = grCw();
    ug_fill(GR_X, BODY_Y, W - GR_X - SCR_W, grVelY() - BODY_Y, COLOR_BACKGROUND);
    for (uint8_t g = 0; g < 20; g++) cache_.forget(CI_BODY + GRC_RULER + g);
  }
  grDrawRuler();
  const uint8_t dataRows = grRows_ + (grAddRow() ? 1 : 0);
  if (grRow_ < dataRows) {
    if (grRow_ < grTop_) grTop_ = grRow_;
    if (grRow_ >= grTop_ + grVis()) grTop_ = grRow_ - grVis() + 1;
  }
  for (uint8_t v = 0; v < grVis(); v++) {
    grDrawLabel(v);
    for (uint8_t c = 0; c < grCols(); c++) grDrawCell(v, c);
  }
  grDrawVel();
}

// the hit of the slider's pitched row in the cursor column (-1: none)
USEQ_FLASHMEM int32_t UseqPattView::grPitchedHitAt() const {
  if (!pitchedSlider() || grX_ < 0) return -1;
  const uint8_t key = grNotes_[grSoundRow_], step = (uint8_t)(grStart() + grX_);
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), step, first);
  for (uint16_t i = first; i < first + cnt; i++)
    if (grMatches(useqStore.notes(pat())[i], key)) return i;
  return -1;
}

USEQ_FLASHMEM int32_t UseqPattView::grVelHitAt() const {
  const uint8_t row = grRow_ < grRows_ ? grRow_ : grSoundRow_;      // on the VEL row: the row it came from
  if (pitchedSlider() || grX_ < 0 || row >= grRows_ || isPitchedKey(grNotes_[row])) return -1;
  const uint16_t step = (uint16_t)(grStart() + grX_);
  if (step >= len()) return -1;
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), (uint8_t)step, first);
  const UseqNote* n = useqStore.notes(pat());
  int32_t best = -1;                                                // as the cell: the loudest
  for (uint16_t i = first; i < first + cnt; i++)
    if (grMatches(n[i], grNotes_[row]) && ((layerMask() >> n[i].layer()) & 1) && (best < 0 || n[i].vel > n[best].vel)) best = i;
  return best;
}

// VEL slider: the hit under the cursor (and new hits) by v (rel) or to v
USEQ_FLASHMEM void UseqPattView::grSetVel(int16_t v, bool rel) {
  const int32_t hi = grVelHitAt();
  const uint8_t cur = hi >= 0 ? useqStore.notes(pat())[hi].vel : grVel_;
  grVel_ = (uint8_t)clampi(rel ? (int32_t)cur + v : v, 1, 127);
  if (hi < 0 || grVel_ == cur) return;
  const uint32_t key = useq_note_key(useqStore.notes(pat())[hi]);
  if (key != grVelUndo_) { snapshot(); grVelUndo_ = key; }          // one UNDO for the whole change
  useqStore.setNoteVelocity(pat(), (uint16_t)hi, grVel_);
  prevVer_ = useqStore.version(pat());
  dBody_ = dInfo_ = true;                                           // the cell's color
}

// PITCH slider: the hit under the cursor (else new hits) by d (rel) or to v
USEQ_FLASHMEM void UseqPattView::grSetPitch(int16_t v, bool rel) {
  const int32_t hi = grPitchedHitAt();
  const uint8_t cur = hi >= 0 ? useqStore.notes(pat())[hi].note : insPitch_;
  const uint8_t p = (uint8_t)clampi(rel ? (int32_t)cur + v : v, 0, 127);
  insPitch_ = p;
  if (hi >= 0 && p != cur) {
    UseqNote m = useqStore.notes(pat())[hi];
    m.note = p;
    if (useqStore.replaceNoteAt(pat(), (uint16_t)hi, m) >= 0) { audition(m); prevVer_ = useqStore.version(pat()); }
  }
  char nb[6];
  ug_note_name(p, nb);
  useq_ui_message(nb);
}

USEQ_FLASHMEM void UseqPattView::grToggle(uint8_t row, uint8_t step) {
  if (row >= grRows_ || step >= len()) return;
  const uint8_t note = grNotes_[row];
  snapshot();
  grVelUndo_ = 0xFFFFFFFF;
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), step, first);
  bool removed = false;
  for (int32_t i = (int32_t)first + cnt - 1; i >= (int32_t)first; i--) {
    const UseqNote& e = useqStore.notes(pat())[i];
    if (grMatches(e, note) && ((layerMask() >> e.layer()) & 1)) {
      useqStore.removeNoteAt(pat(), (uint16_t)i);
      removed = true;
    }
  }
  if (!removed) {
    const UseqNote n = grHit(note, step);
    if (useqStore.insertNote(pat(), n) < 0) { useq_ui_message(PSTR("PATTERN FULL")); return; }
    audition(n);
    if (!drumStyle()) insNote_ = note;
    else if (isPitchedKey(note)) insPitched_ = note - 210;
    else { insDrum_ = note; insPitched_ = -1; }
  }
  prevVer_ = useqStore.version(pat());
  if (row >= grTop_ && row < grTop_ + grVis() && step / grCols() == grBar_) grDrawCell(row - grTop_, step % grCols());
  grDrawVel();                           // the slider shows the hit under the cursor
  dInfo_ = true;
}

USEQ_FLASHMEM void UseqPattView::grMoveRowNote(uint8_t row, int16_t d) {
  if (row >= grRows_) return;
  const uint8_t from = grNotes_[row];
  // the row's sound: the sample list (drum set order, pitched samples first),
  // as the TRK note column; a note grid: the note
  uint8_t to;
  if (drumStyle()) {
    int16_t i = sndIndex(from);
    for (int16_t k = 0; k < (d > 1 || d < -1 ? (sdrumStyle() ? 4 : 8) : 1); k++) {
      const int16_t j = sndStep(i, d > 0 ? 1 : -1);
      if (j < 0) break;
      i = j;
    }
    if (i < 0) return;
    to = sndKey(i);
  }
  else to = (uint8_t)clampi((int32_t)from + d, 0, 127);
  if (to == from) return;
  const uint16_t cnt = useqStore.noteCount(pat());
  if (cnt) {
    UseqNote* buf = (UseqNote*)useq_malloc(sizeof(UseqNote) * cnt);
    if (!buf) return;
    memcpy(buf, useqStore.notes(pat()), sizeof(UseqNote) * cnt);
    for (uint16_t i = 0; i < cnt; i++) {
      UseqNote& e = buf[i];
      if (!grMatches(e, from) || !((layerMask() >> e.layer()) & 1)) continue;
      if (isPitchedKey(to)) {                        // -> a pitched sample (pitch kept / the last one)
        const uint8_t pitch = isPitchedKey(from) ? e.note : insPitch_;
        e = useq_make_note(e.step, e.tick, pitch, e.vel, e.len, e.layer(), USEQ_KIND_PITCHED_DRUM, (uint8_t)(to - 210));
      }
      else e = useq_make_note(e.step, e.tick, to, e.vel, e.len, e.layer());   // -> a drum
    }
    useqStore.replaceNotes(pat(), buf, cnt);
    useq_free(buf);
  }
  if (isPitchedKey(to)) useq_ui_message(useq_pitched_name((uint8_t)(to - 210)));
  else if (drumStyle()) useq_ui_message(sndName(to));
  bool inExtra = false;
  for (uint8_t i = 0; i < grExtraN_; i++) if (grExtra_[i] == from) { grExtra_[i] = to; inExtra = true; }
  if (!inExtra && grExtraN_ < 8) grExtra_[grExtraN_++] = to;   // keep the row while it is empty
  grRowsBuild();
  for (uint8_t i = 0; i < grRows_; i++) if (grNotes_[i] == to) grRow_ = i;
  if (isPitchedKey(to)) insPitched_ = to - 210; else { insDrum_ = to; insPitched_ = -1; }
  grSoundRow_ = grRow_;
  audition(grHit(to, 0));
  prevVer_ = useqStore.version(pat());
  dBody_ = dInfo_ = true;
}

USEQ_FLASHMEM UseqEncResult UseqPattView::grEncoder(const EncoderEvents& r, const EncoderEvents& l) {
  const uint8_t addRow = grAddRow() ? grRows_ : 0xFF;
  const uint8_t velRow = grRows_ + (grAddRow() ? 1 : 0);

  if (r.pressed) {
    if (grRow_ == velRow) {
      // nothing to press
    }
    else if (grRow_ == addRow) {
      if (grExtraN_ < 8) {
        uint8_t note = insDrum_;
        bool used = true;
        while (used && note < 127) {
          used = false;
          for (uint8_t i = 0; i < grRows_; i++) if (grNotes_[i] == note) { used = true; note++; break; }
        }
        grExtra_[grExtraN_++] = note;
        grRowsBuild();
        for (uint8_t i = 0; i < grRows_; i++) if (grNotes_[i] == note) grRow_ = i;
        grX_ = -1;
        global_edit_state = true;
        dBody_ = dInfo_ = true;
      }
    }
    else if (grX_ < 0) {
      if (drumStyle()) { global_edit_state = !global_edit_state; if (global_edit_state) snapshot(); }
      else audition(grHit(grNotes_[grRow_], 0));
      dBody_ = dInfo_ = true;
    }
    else {
      grToggle(grRow_, (uint8_t)(grStart() + grX_));
    }
  }

  if (global_edit_state) {
    if (r.turned) grMoveRowNote(grRow_, (int8_t)r.dir);
    if (l.turned) grMoveRowNote(grRow_, (int8_t)l.dir * 12);
    return USEQ_ENC_DONE;
  }

  if (grRow_ == velRow && l.turned) {
    if (pitchedSlider()) grSetPitch((int8_t)l.dir, true);
    else grSetVel((int16_t)((int8_t)l.dir * 5), true);
    grDrawVel();
    return USEQ_ENC_DONE;
  }

  if (r.turned) {
    const int8_t d = (int8_t)r.dir;
    if (d < 0 && grRow_ == 0) {
      if (!drumStyle()) {                       // note grid: show higher pitches
        if (grLow_ + grVis() <= 127) {
          grLow_++;
          grRowsBuild();
          dBody_ = dInfo_ = true;
          return USEQ_ENC_DONE;
        }
      }
      // drum grid: nothing above row 0, cursor stays
    }
    if (d > 0 && !drumStyle() && grRow_ == grVis() - 1 && grLow_ > 0) {
      grLow_--;                                 // note grid: show lower pitches
      grRowsBuild();
      dBody_ = dInfo_ = true;
      return USEQ_ENC_DONE;
    }
    grRow_ = (uint8_t)clampi((int32_t)grRow_ + d, 0, velRow);
    if (grRow_ < grRows_) grSoundRow_ = grRow_;
    dBody_ = dInfo_ = true;
  }
  if (l.turned) {
    int16_t x = grX_ + (int8_t)l.dir;
    const int16_t last = (int16_t)grCols() - 1;
    if (x > last) {
      if (grBar_ + 1 < grPages()) { grBar_++; x = 0; follow_ = false; dHeader_ = true; }
      else x = last;
    }
    else if (x < -1) {
      if (grBar_ > 0) { grBar_--; x = last; follow_ = false; dHeader_ = true; }
      else x = -1;
    }
    grX_ = (int8_t)x;
    dBody_ = dInfo_ = true;
  }
  return USEQ_ENC_DONE;
}

USEQ_FLASHMEM void UseqPattView::grTouch(const UseqTouch& t) {
  if (t.y >= grVelY()) {                 // velocity slider (drag)
    if (t.x >= GR_X && t.down) {
      const uint8_t v = (uint8_t)clampi((int32_t)(t.x - GR_X) * 127 / (W - GR_X - 30), 1, 127);
      if (pitchedSlider()) grSetPitch(v, false);
      else {
        if (t.pressed) grVelUndo_ = 0xFFFFFFFF;          // a new drag: its own UNDO
        grSetVel(v, false);
      }
      grDrawVel();
    }
    return;
  }
  if (!t.pressed) return;
  if (t.y < GR_Y) {                      // ruler: previous / next page
    const uint8_t pages = grPages();
    grBar_ = (uint8_t)((grBar_ + (t.x < W / 2 ? pages - 1 : 1)) % pages);
    follow_ = false;
    dBody_ = dHeader_ = dInfo_ = true;
    return;
  }
  const uint8_t vis = (uint8_t)((t.y - GR_Y) / GR_ROW_H);
  if (vis >= grVis()) return;
  const uint8_t row = grTop_ + vis;
  global_edit_state = false;
  if (t.x < GR_X) {
    grX_ = -1;
    grRow_ = row;
    if (row < grRows_) grSoundRow_ = row;   // the slider follows the sound row
    if (row == grRows_ && drumStyle()) {
      EncoderEvents e{};
      e.pressed = true;
      grEncoder(e, EncoderEvents{});      // same as pressing on + ROW
      return;
    }
    if (row < grRows_) audition(grHit(grNotes_[row], 0));
    dBody_ = dInfo_ = true;
    return;
  }
  if (t.x >= W - SCR_W) return;                          // scroll column
  const uint8_t col = (uint8_t)((t.x - GR_X) / grCw());
  if (col >= grCols() || row >= grRows_) return;
  const uint8_t oldRow = grRow_;
  const int8_t oldX = grX_;
  grRow_ = row;
  if (row < grRows_) grSoundRow_ = row;   // the slider follows the sound row
  grX_ = (int8_t)col;
  if (oldRow >= grTop_ && oldRow < grTop_ + grVis() && oldX >= 0) grDrawCell(oldRow - grTop_, (uint8_t)oldX);
  if (oldX < 0) dBody_ = true;
  grToggle(row, (uint8_t)(grStart() + col));
}

USEQ_FLASHMEM void UseqPattView::grInfo(char* b, size_t n) {
  const uint8_t velRow = grRows_ + (grAddRow() ? 1 : 0);
  const uint8_t bars = (uint8_t)((len() + 15) / 16);
  if (grRow_ == velRow) { snprintf(b, n, grVelHitAt() >= 0 ? PSTR("VELOCITY OF THE HIT AT THE CURSOR  (L: CHANGE)") : PSTR("VELOCITY FOR NEW NOTES  (L: CHANGE)")); return; }
  if (grAddRow() && grRow_ == grRows_) { snprintf(b, n, PSTR("PRESS: ADD A DRUM ROW")); return; }
  const uint8_t note = grNotes_[grRow_];
  char nn[8];
  ug_note_name(note, nn);
  const char* name = drumStyle() ? sndName(note) : nn;
  if (grX_ < 0) {
    if (drumStyle()) snprintf(b, n, PSTR("%s  %s"), name, global_edit_state ? PSTR("R/L: CHANGE SOUND") : PSTR("PRESS: CHANGE SOUND"));
    else snprintf(b, n, PSTR("%s  PRESS: LISTEN"), name);
    return;
  }
  const uint8_t step = (uint8_t)(grStart() + grX_);
  uint8_t vel;
  bool off, tail;
  if (step < len() && grCell(note, step, vel, off, tail))
    snprintf(b, n, PSTR("BAR %u/%u  STEP %u  %s  VEL %u%s"), step / 16 + 1, bars, step + 1, name, vel, off ? PSTR(" OFFGRID") : "");
  else
    snprintf(b, n, PSTR("BAR %u/%u  STEP %u  %s  PRESS: SET"), step / 16 + 1, bars, step + 1, name);
}

// ============================================================================
//  Piano roll with a controller lane (pitch bend, pressure, any CC)
//    cursor in the notes:   L = time (grid), R = pitch, press = select / add
//    note selected (edit):  L = field POS LEN PITCH VEL LAYER DEL, R = value
//    keyboard column (L left of the start): R up = header, R down = lane,
//                           press = zoom
//    lane:  L = time, R up = back to the notes, press = edit value;
//           left of the start = controller choice
//    touch: tap = add / select, drag a selected note = move,
//           drag in the lane = draw values, tap the ruler = zoom
// ============================================================================
namespace {
  const char* const kRlFields[3] = { "MOVE", "LENGTH", "VELOCITY" };
  constexpr uint8_t CTL_PB = 200, CTL_AT = 201, CTL_VEL = 202;   // VEL: note velocities

  // encoder acceleration for 0..127 values: the faster R turns, the bigger the step
  USEQ_FLASHMEM int8_t valueAccel() {
    static uint32_t last = 0;
    const uint32_t now = millis(), dt = now - last;
    last = now;
    if (dt < 30) return 8;
    if (dt < 60) return 4;
    if (dt < 120) return 2;
    return 1;
  }
}

USEQ_FLASHMEM void UseqPattView::rlInitView() {
  const uint8_t bars = (uint8_t)((len() + 15) / 16);
  rlZoom_ = bars <= 1 ? 0 : (bars <= 2 ? 1 : (bars <= 4 ? 2 : 3));
  rlStart_ = 0;
  rlTick_ = 0;
  rlKb_ = false;
  rlSel_ = rlEdit_ = rlLane_ = rlLaneEdit_ = rlLaneLabel_ = false;
  uint8_t lo, hi;
  if (useq_pitch_range(useqStore, pat(), lo, hi)) rlPitch_ = (uint8_t)(((int)lo + hi) / 2);
  rlLow_ = (uint8_t)clampi((int32_t)rlPitch_ - rlRows() / 2, 0, 127 - rlRows() + 1);
  // lane: the first controller found in the pattern, else note velocity
  rlCtl_ = CTL_VEL;
  const UseqNote* n = useqStore.notes(pat());
  for (uint16_t i = 0; i < useqStore.noteCount(pat()); i++) {
    const uint8_t k = n[i].kind();
    if (k == USEQ_KIND_PITCHBEND) { rlCtl_ = CTL_PB; break; }
    if (k == USEQ_KIND_CC) { rlCtl_ = n[i].note; break; }
    if (k == USEQ_KIND_CHAN_PRESSURE) { rlCtl_ = CTL_AT; break; }
  }
}

USEQ_FLASHMEM uint32_t UseqPattView::rlViewLen() const { return (uint32_t)(1u << rlZoom_) * 16u * USEQ_TICKS_PER_STEP; }
USEQ_FLASHMEM uint16_t UseqPattView::rlGrid() const {
  const uint8_t q = useq_quantize_ticks[rlQ_ < USEQ_Q_COUNT ? rlQ_ : (uint8_t)USEQ_Q_16];
  return q ? q : 3;
}
USEQ_FLASHMEM int16_t UseqPattView::rlX(int32_t t) const {
  return (int16_t)(RL_NX + (int32_t)((int64_t)(t - rlStart_) * RL_NW / (int32_t)rlViewLen()));
}
USEQ_FLASHMEM int16_t UseqPattView::rlY(uint8_t p) const {
  return (int16_t)(RL_NY + ((int16_t)rlLow_ + rlRows() - 1 - p) * RL_RH);
}

USEQ_FLASHMEM void UseqPattView::rlEnsureVisible() {
  if (rlEnsureVisibleChanged()) dBody_ = true;
}

USEQ_FLASHMEM bool UseqPattView::rlEnsureVisibleChanged() {
  const int32_t vl = (int32_t)rlViewLen();
  bool changed = false;
  if (rlTick_ < rlStart_) { rlStart_ = (rlTick_ / vl) * vl; changed = true; }
  if (rlTick_ >= rlStart_ + vl) { rlStart_ = (rlTick_ / vl) * vl; changed = true; }
  if (rlPitch_ < rlLow_) { rlLow_ = rlPitch_; changed = true; }
  if (rlPitch_ > rlLow_ + rlRows() - 1) { rlLow_ = (uint8_t)(rlPitch_ - rlRows() + 1); changed = true; }
  return changed;
}

// numbers only on a full redraw; cursor and playhead are small markers that
// are moved (old one erased, new one drawn)
USEQ_FLASHMEM void UseqPattView::rlDrawRuler() {
  // The ruler numbers live in RL_RULER_Y..RL_INDIC_Y-1. The playhead and the
  // cursor are drawn in the small dedicated strip RL_INDIC_Y..RL_INDIC_Y+RL_INDIC_H-1
  // so they never overwrite the bar numbers (1, 2, 3, 4 ...).
  const int16_t cx = rlX(rlTick_);
  int16_t px = -1;
  if (prevPlay_ >= 0) {
    const int32_t pt = (int32_t)prevPlay_ * USEQ_TICKS_PER_STEP;
    if (pt >= rlStart_ && pt < rlStart_ + (int32_t)rlViewLen()) px = rlX(pt);
  }
  if (cx == rlCurX_ && px == rlPlayX_) return;
  // erase only the indicator strip cells that changed
  if (rlCurX_ >= 0) ug_fill(rlCurX_, RL_INDIC_Y, 3, RL_INDIC_H, COLOR_BACKGROUND);
  if (rlPlayX_ >= 0) ug_fill(rlPlayX_, RL_INDIC_Y, 3, RL_INDIC_H, COLOR_BACKGROUND);
  if (px >= 0) ug_fill(px, RL_INDIC_Y, 3, RL_INDIC_H, C_PLAY);
  ug_fill(cx, RL_INDIC_Y, 3, RL_INDIC_H, C_EDIT);   // cursor is red (see change 3)
  rlCurX_ = cx;
  rlPlayX_ = px;
}

USEQ_FLASHMEM void UseqPattView::rlDrawRulerNumbers() {
  // the whole ruler + indicator strip area
  ug_fill(0, RL_RULER_Y, W, RL_NY - RL_RULER_Y, COLOR_BACKGROUND);
  const int32_t vl = (int32_t)rlViewLen();
  const int32_t bar = 16 * USEQ_TICKS_PER_STEP;
  for (int32_t t = (rlStart_ / bar) * bar; t < rlStart_ + vl; t += bar) {
    if (t < rlStart_) continue;
    ug_textf(rlX(t) + 4, RL_RULER_Y, GREY2, COLOR_BACKGROUND, PSTR("%u"), (unsigned)(t / bar + 1));   // next to the marker
  }
  rlCurX_ = rlPlayX_ = -1;
  rlDrawRuler();
}

// A real piano keyboard, drawn row by row (one pitch at a time, so a single
// row can be redrawn): 7 white keys of equal height per octave (12 rows),
// separated by dark lines; black keys as shorter dark keys on their row,
// starting at the left (the back of the keys). The cursor pitch is colored.
// a real piano keyboard (ug_piano_key_row): the cursor pitch is colored
USEQ_FLASHMEM void UseqPattView::rlDrawKeyRow(uint8_t p) {
  if (p < rlLow_ || p > rlLow_ + rlRows() - 1) return;
  ug_piano_key_row(rlY(p), RL_KB, RL_RH, p, p == rlPitch_ && !rlLane_, rlKb_ ? C_EDIT : C_CURSOR);
}

USEQ_FLASHMEM void UseqPattView::rlDrawKeys() {
  for (uint8_t r = 0; r < rlRows(); r++) rlDrawKeyRow((uint8_t)(rlLow_ + r));
}

// one pitch row as a clean cell grid: dark grey rows for white keys, black
// for black keys, 1 px gap between rows; a line per step when the steps are
// wide enough, brighter beat / bar lines; notes in their layer color
USEQ_FLASHMEM void UseqPattView::rlDrawBand(uint8_t pitch) {
  static const bool black[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
  if (pitch < rlLow_ || pitch > rlLow_ + rlRows() - 1) return;
  const int32_t vl = (int32_t)rlViewLen();
  const int32_t endT = (int32_t)len() * USEQ_TICKS_PER_STEP;
  const int16_t y = rlY(pitch), h = RL_RH - 1;
  const bool curRow = pitch == rlPitch_ && !rlLane_;
  const uint16_t rowBg = curRow ? GREY3 : (black[pitch % 12] ? COLOR_BACKGROUND : GREY4);
  ug_fill(RL_NX, y, RL_NW, h, rowBg);
  ug_fill(RL_NX, y + h, RL_NW, 1, COLOR_BACKGROUND);               // gap between the rows
  if (endT < rlStart_ + vl) {                                       // behind the pattern end
    const int16_t ex = endT > rlStart_ ? rlX(endT) : RL_NX;
    ug_fill(ex, y, RL_NX + RL_NW - ex, h, COLOR_BACKGROUND);
  }
  const int32_t stepT = USEQ_TICKS_PER_STEP;
  const bool stepLines = (rlX(stepT) - rlX(0)) >= 6;
  for (int32_t t = (rlStart_ / stepT) * stepT; t < rlStart_ + vl && t < endT; t += stepT) {
    if (t < rlStart_) continue;
    const bool bar = (t % (16 * stepT)) == 0, beat = (t % (4 * stepT)) == 0;
    if (!bar && !beat && !stepLines) continue;
    ug_vline(rlX(t), y, h, bar ? GREY2 : (beat ? GREY3 : COLOR_BACKGROUND));
  }

  const UseqNote* n = useqStore.notes(pat());
  const uint16_t cnt = useqStore.noteCount(pat());
  const uint8_t mask = layerMask();
  const uint32_t selKey = rlSel_ ? useq_note_key(tgt_) : 0xFFFFFFFF;
  uint16_t selIdx = 0xFFFF;                     // index of the selected note, drawn last
  // first pass: everything except the selected note
  for (uint16_t i = 0; i < cnt; i++) {
    const UseqNote& e = n[i];
    if (!useq_kind_is_note(e.kind()) || !((mask >> e.layer()) & 1)) continue;
    const bool isSel = useq_note_key(e) == selKey;
    if (isSel) { selIdx = i; continue; }
    bool hit = e.note == pitch, extra = false;      // extra: a chord note above the root (preview, grey)
    if (!hit && e.kind() == USEQ_KIND_CHORD) {
      const uint8_t type = useq_chord_type(e.aux) % USEQ_CHORD_COUNT;
      for (uint8_t j = 1; j < chordVoicesOf(e.aux) && !hit; j++)
        hit = extra = (int16_t)e.note + useq_chord_intervals[type][j] == pitch;
    }
    if (!hit) continue;
    const int32_t st = (int32_t)e.step * USEQ_TICKS_PER_STEP + e.tick;
    const int32_t l = e.len ? e.len : (endT - st);
    if (st >= rlStart_ + vl || st + l <= rlStart_) continue;
    const int16_t x0 = rlX(st < rlStart_ ? rlStart_ : st);
    int16_t x1 = rlX(st + l > rlStart_ + vl ? rlStart_ + vl : st + l) - 1;
    if (x1 - x0 < 2) x1 = x0 + 2;
    ug_fill(x0, y, x1 - x0, h, extra ? GREY3 : velShade(e.kind() == USEQ_KIND_PITCHED_DRUM ? COLOR_PITCHSMP : kLayerColor[e.layer()], e.vel));
  }
  // second pass: the selected note on top, in red
    // second pass: the selected note on top, in red
  if (selIdx != 0xFFFF) {
    const UseqNote& e = n[selIdx];
    bool hit = e.note == pitch, extra = false;
    if (!hit && e.kind() == USEQ_KIND_CHORD) {
      const uint8_t type = useq_chord_type(e.aux) % USEQ_CHORD_COUNT;
      for (uint8_t j = 1; j < chordVoicesOf(e.aux) && !hit; j++)
        hit = extra = (int16_t)e.note + useq_chord_intervals[type][j] == pitch;
    }
    if (hit) {
      const int32_t st = (int32_t)e.step * USEQ_TICKS_PER_STEP + e.tick;
      const int32_t l = e.len ? e.len : (endT - st);
      if (st < rlStart_ + vl && st + l > rlStart_) {
        const int16_t x0 = rlX(st < rlStart_ ? rlStart_ : st);
        int16_t x1 = rlX(st + l > rlStart_ + vl ? rlStart_ + vl : st + l) - 1;
        if (x1 - x0 < 2) x1 = x0 + 2;
        ug_fill(x0, y, x1 - x0, h, extra ? GREY2 : velShade(C_EDIT, e.vel));   // the root red, its chord notes grey
      }
    }
  }
  // Cursor cell, only when no note is selected. With a note selected the
  // red fill of the note is the cursor: drawing a frame around it would
  // obscure the red and add nothing.
  if (curRow && !rlKb_ && !rlSel_) {
    const int16_t x = rlX(rlTick_);
    int16_t w = rlX(rlTick_ + rlGrid()) - x;
    if (w < 3) w = 3;
    ug_frame(x, y, w, h, C_EDIT);                      // 1 px red frame
    if (w > 3 && h > 3) ug_frame(x + 1, y + 1, w - 2, h - 2, C_EDIT);  // 2 px total
  }
}

USEQ_FLASHMEM void UseqPattView::rlDrawNotes() {
  for (uint8_t r = 0; r < rlRows(); r++) rlDrawBand((uint8_t)(rlLow_ + r));
}

// cursor moved without scrolling: only the rows involved
USEQ_FLASHMEM void UseqPattView::rlCursorMoved(uint8_t oldPitch) {
  rlDrawBand(oldPitch);
  rlDrawKeyRow(oldPitch);
  if (oldPitch != rlPitch_) { rlDrawBand(rlPitch_); rlDrawKeyRow(rlPitch_); }
  rlDrawRuler();
}

USEQ_FLASHMEM uint8_t UseqPattView::rlLaneCtl() const {
  return (rlEdit_ && rlSel_ && rlField_ == 2) ? CTL_VEL : rlCtl_;
}

USEQ_FLASHMEM bool UseqPattView::rlLaneMatchesCtl(const UseqNote& e, uint8_t ctl) const {
  if (!((layerMask() >> e.layer()) & 1)) return false;
  if (ctl == CTL_VEL) return useq_kind_is_note(e.kind());
  if (ctl == CTL_PB) return e.kind() == USEQ_KIND_PITCHBEND;
  if (ctl == CTL_AT) return e.kind() == USEQ_KIND_CHAN_PRESSURE;
  return e.kind() == USEQ_KIND_CC && e.note == ctl;
}

USEQ_FLASHMEM bool UseqPattView::rlLaneMatches(const UseqNote& e) const {
  return rlLaneMatchesCtl(e, rlCtl_);
}

USEQ_FLASHMEM int16_t UseqPattView::rlLaneValueAt(int32_t idx) const {
  const UseqNote& e = useqStore.notes(pat())[idx];
  return rlCtl_ == CTL_PB ? useq_pitchbend_value(e) : e.vel;
}

USEQ_FLASHMEM int32_t UseqPattView::rlLaneFind(int32_t tick) const {
  if (rlCtl_ == CTL_VEL) {                 // a note starting in the cursor cell
    const int32_t endT = (int32_t)len() * USEQ_TICKS_PER_STEP;
    const int32_t t1 = tick + rlGrid() > endT ? endT : tick + rlGrid();
    const UseqNote* n = useqStore.notes(pat());
    for (int32_t sp = tick / USEQ_TICKS_PER_STEP; sp <= (t1 - 1) / USEQ_TICKS_PER_STEP && sp < USEQ_MAX_STEPS; sp++) {
      uint16_t first;
      const uint16_t cnt = useqStore.stepNotes(pat(), (uint8_t)sp, first);
      for (uint16_t i = first; i < first + cnt; i++) {
        const int32_t s = (int32_t)n[i].step * USEQ_TICKS_PER_STEP + n[i].tick;
        if (s >= tick && s < t1 && rlLaneMatches(n[i])) return i;
      }
    }
    return -1;
  }
  const uint8_t step = (uint8_t)(tick / USEQ_TICKS_PER_STEP), tk = (uint8_t)(tick % USEQ_TICKS_PER_STEP);
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(pat(), step, first);
  const UseqNote* n = useqStore.notes(pat());
  for (uint16_t i = first; i < first + cnt; i++)
    if (n[i].tick == tk && rlLaneMatches(n[i])) return i;
  return -1;
}

USEQ_FLASHMEM void UseqPattView::rlLaneSet(int32_t tick, int16_t v) {
  if (tick < 0 || tick >= (int32_t)len() * USEQ_TICKS_PER_STEP) return;
  const uint8_t step = (uint8_t)(tick / USEQ_TICKS_PER_STEP), tk = (uint8_t)(tick % USEQ_TICKS_PER_STEP);
  if (rlCtl_ == CTL_VEL) {                 // velocity of the notes starting in the cell
    const uint8_t vel = (uint8_t)clampi(v, 1, 127);
    const int32_t t1 = tick + rlGrid();
    const UseqNote* n = useqStore.notes(pat());
    for (int32_t sp = tick / USEQ_TICKS_PER_STEP; sp <= (t1 - 1) / USEQ_TICKS_PER_STEP && sp < len(); sp++) {
      uint16_t first;
      const uint16_t cnt = useqStore.stepNotes(pat(), (uint8_t)sp, first);
      for (uint16_t i = first; i < first + cnt; i++) {
        const int32_t s = (int32_t)n[i].step * USEQ_TICKS_PER_STEP + n[i].tick;
        if (s >= tick && s < t1 && rlLaneMatches(n[i]) && n[i].vel != vel) useqStore.setNoteVelocity(pat(), i, vel);
      }
    }
    prevVer_ = useqStore.version(pat());
    rlDrawNotes();                         // the note colors follow the velocity
    return;
  }
  UseqNote n;
  if (rlCtl_ == CTL_PB) n = useq_make_pitchbend(step, tk, clampi(v, -8192, 8191), insLayer());
  else if (rlCtl_ == CTL_AT) n = useq_make_note(step, tk, 0, (uint8_t)clampi(v, 0, 127), 0, insLayer(), USEQ_KIND_CHAN_PRESSURE);
  else n = useq_make_note(step, tk, rlCtl_, (uint8_t)clampi(v, 0, 127), 0, insLayer(), USEQ_KIND_CC);
  useqStore.insertNote(pat(), n, USEQ_DUP_REPLACE);
  prevVer_ = useqStore.version(pat());
}

USEQ_FLASHMEM void UseqPattView::rlDrawLane() {
  if (kb_) return;                                   // the keyboard is there
  // header value edit (PAT / LEN): the lane stays as it is; a roll edit of
  // its own (note, lane value) sets global_edit_state too and draws it
  if (global_edit_state && !rlLane_ && !rlEdit_ && !rlLaneEdit_) return;
  const bool focus = rlLane_;
  const uint8_t ctl = rlLaneCtl();           // VEL while a note's velocity is edited
  const int16_t lh = rlLH();
  ug_fill(RL_NX, RL_LY, RL_NW, lh, GREY4);
  ug_fill(0, RL_LY + lh, RL_NX + RL_NW, 1, COLOR_BACKGROUND);   // row under the lane
  // The label box is RL_KB - 1 = 15 px wide: two small-font characters fit.
  // "PB", "AT" and "VL" fit on one line; CCs use two lines "CC" / "<number>".
  char lab1[3] = { 0, 0, 0 };
  char lab2[4] = { 0, 0, 0 };
  if (ctl == CTL_VEL) strcpy(lab1, PSTR("VL"));
  else if (ctl == CTL_PB) strcpy(lab1, PSTR("PB"));
  else if (ctl == CTL_AT) strcpy(lab1, PSTR("AT"));
  else {
    strcpy(lab1, PSTR("CC"));
    if (ctl > 99) snprintf(lab2, sizeof(lab2), PSTR("%02u"), ctl % 100);  // display only
    else snprintf(lab2, sizeof(lab2), PSTR("%u"), ctl);
  }
  const bool labSel = focus && rlLaneLabel_;
  const uint16_t lbg = labSel ? (rlLaneEdit_ ? C_EDIT : C_CURSOR) : C_BTN;
  const uint16_t lfg = labSel ? COLOR_SYSTEXT : C_BTNTXT;
  ug_fill(0, RL_LY, RL_KB - 1, lh, lbg);
  if (lab2[0]) {
    ug_text(1, RL_LY + lh / 2 - 8, lab1, lfg, lbg);
    ug_text(1, RL_LY + lh / 2 + 1, lab2, lfg, lbg);
  }
  else {
    ug_text(1, RL_LY + lh / 2 - 4, lab1, lfg, lbg);
  }
  if (ctl == CTL_PB) ug_hline(RL_NX, RL_LY + lh / 2, RL_NW, GREY3);

  const int32_t vl = (int32_t)rlViewLen();
  const UseqNote* n = useqStore.notes(pat());
  const uint16_t cnt = useqStore.noteCount(pat());
  const uint32_t selKey = rlSel_ ? useq_note_key(tgt_) : 0xFFFFFFFF;
  int16_t selX = -1, selH = 0;               // the selected note's bar, drawn last
  for (uint16_t i = 0; i < cnt; i++) {
    const UseqNote& e = n[i];
    if (!rlLaneMatchesCtl(e, ctl)) continue;
    const int32_t t = (int32_t)e.step * USEQ_TICKS_PER_STEP + e.tick;
    if (t < rlStart_ || t >= rlStart_ + vl) continue;
    const int16_t x = rlX(t);
    if (ctl == CTL_PB) {
      const int16_t mid = RL_LY + lh / 2;
      const int16_t h = (int16_t)((int32_t)useq_pitchbend_value(e) * (lh / 2 - 1) / 8192);
      if (h >= 0) ug_fill(x, mid - h, 2, h + 1, kLayerColor[e.layer()]);
      else ug_fill(x, mid, 2, -h + 1, kLayerColor[e.layer()]);
    }
    else {
      const int16_t h = (int16_t)((int32_t)e.vel * (lh - (ctl == CTL_VEL ? 5 : 2)) / 127);
      if (ctl == CTL_VEL && useq_note_key(e) == selKey) { selX = x; selH = h; continue; }
      ug_fill(x, RL_LY + lh - 1 - h, 2, h + 1, kLayerColor[e.layer()]);
    }
  }
  if (selX >= 0) ug_fill(selX, RL_LY + lh - 1 - selH, 3, selH + 1, C_EDIT);   // the edited note: red, on top
  // cursor: marker in a strip above the values
  ug_fill(RL_NX, RL_LY, RL_NW, 3, GREY4);
  if (focus && !rlLaneLabel_) ug_fill(rlX(rlTick_), RL_LY, 3, 3, rlLaneEdit_ ? C_EDIT : C_CURSOR);
}

USEQ_FLASHMEM void UseqPattView::rlDraw(bool full) {
  (void)full;
  rlEnsureVisible();
  rlDrawRulerNumbers();
  rlDrawKeys();
  rlDrawNotes();
  if (!kb_) ug_fill(0, RL_NY + RL_NH, W, RL_LY - RL_NY - RL_NH, COLOR_BACKGROUND);
  rlDrawLane();
}

USEQ_FLASHMEM int32_t UseqPattView::rlNoteAt(int32_t tick, uint8_t pitch) const {
  const UseqNote* n = useqStore.notes(pat());
  const uint16_t cnt = useqStore.noteCount(pat());
  const int32_t g = rlGrid();
  int32_t covering = -1;
  for (uint16_t i = 0; i < cnt; i++) {
    const UseqNote& e = n[i];
    if (!useq_kind_is_note(e.kind()) || e.note != pitch || !((layerMask() >> e.layer()) & 1)) continue;
    const int32_t s = (int32_t)e.step * USEQ_TICKS_PER_STEP + e.tick;
    if (s >= tick && s < tick + g) return i;                // starts in the cursor cell
    const int32_t l = e.len ? e.len : USEQ_TICKS_PER_STEP;
    if (s < tick && s + l > tick) covering = i;             // reaches into it
  }
  return covering;
}

// one change of the selected note: position, length, pitch, velocity, layer or delete
USEQ_FLASHMEM void UseqPattView::rlEditKind(uint8_t kind, int16_t d) {
  const int32_t idx = findTarget();
  if (idx < 0) { rlEdit_ = rlSel_ = false; dBody_ = dInfo_ = true; return; }
  UseqNote n = useqStore.notes(pat())[idx];
  const int32_t g = rlGrid();
  //if (kind == RK_VEL && n.vel <= 1 && d < 0) kind = RK_DEL;   // below 1: delete (as in the tracker)
  // A moved note jumps over notes of the same pitch (and layer) at the same
  // time: two such notes cannot exist, and replacing would erase the other.
  // Where no free place is left in that direction, the note stays.
  switch (kind) {
  case RK_POS: {
    const int32_t endT = (int32_t)len() * USEQ_TICKS_PER_STEP;
    int32_t s = (int32_t)n.step * USEQ_TICKS_PER_STEP + n.tick;
    const int8_t dir = d > 0 ? 1 : -1;
    int32_t step = d * g;
    for (;;) {
      const int32_t c = s + step;
      if (c < 0 || c >= endT) return;            // nothing free: stays
      n.step = (uint8_t)(c / USEQ_TICKS_PER_STEP);
      n.tick = (uint8_t)(c % USEQ_TICKS_PER_STEP);
      if (rlPlaceFree(n, idx)) { s = c; break; }
      step += dir * g;                            // occupied: jump over it
    }
    rlTick_ = s;
    break;
  }
  case RK_LEN: {
    int32_t l = (n.len ? n.len : g) + d * g;
    n.len = (uint16_t)clampi(l, 1, 32000);
    break;
  }
  case RK_PITCH: {
    const int8_t dir = d > 0 ? 1 : -1;
    int32_t c = (int32_t)n.note + d;
    for (;;) {
      if (c < 0 || c > 127) return;               // nothing free: stays
      n.note = (uint8_t)c;
      if (rlPlaceFree(n, idx)) break;
      c += dir;                                   // occupied: jump over it
    }
    rlPitch_ = n.note;
    break;
  }
    case RK_VEL: {
    const uint8_t v = (uint8_t)clampi((int32_t)n.vel + d, 1, 127);
    if (v == n.vel) return;                     // at 1 or 127: nothing to change
    n.vel = v;
    insVel_ = v;
    break;
  }
  case RK_LAYER: n.setLayer((uint8_t)clampi((int32_t)n.layer() + d, 0, USEQ_NUM_LAYERS - 1)); break;
  default:
    useqStore.removeNoteAt(pat(), (uint16_t)idx);
    rlEdit_ = rlSel_ = false;
    prevVer_ = useqStore.version(pat());
    if (n.kind() == USEQ_KIND_CHORD) dBody_ = true;
    else rlDrawBand(n.note);
    dInfo_ = true;
    return;
  }
  const uint8_t oldPitch = useqStore.notes(pat())[idx].note;
  if (useqStore.replaceNoteAt(pat(), (uint16_t)idx, n) < 0) return;
  tgt_ = n;
  if (kind == RK_PITCH || kind == RK_VEL) audition(n);
  prevVer_ = useqStore.version(pat());
  if (rlEnsureVisibleChanged() || n.kind() == USEQ_KIND_CHORD) dBody_ = true;
  else rlCursorMoved(oldPitch);       // old and new row of the note
  if (kind == RK_VEL) rlDrawLane();   // the velocity bar of the note
  dInfo_ = true;
}


USEQ_FLASHMEM UseqEncResult UseqPattView::rlEncoder(const EncoderEvents& r, const EncoderEvents& l) {
  const int32_t endT = (int32_t)len() * USEQ_TICKS_PER_STEP;
  const int32_t g = rlGrid();

  // ---- controller lane ----
  if (rlLane_) {
    if (r.pressed) {
      rlLaneEdit_ = !rlLaneEdit_;
      if (rlLaneEdit_ && !rlLaneLabel_ && rlCtl_ == CTL_VEL && rlLaneFind(rlTick_) < 0) {
        rlLaneEdit_ = false;                          // velocity: only where a note starts
        useq_ui_message(PSTR("NO NOTE HERE"));
      }
      else if (rlLaneEdit_ && !rlLaneLabel_) {
        snapshot();
        if (rlLaneFind(rlTick_) < 0) {                // start from the value before the cursor
          int16_t v = (rlCtl_ == CTL_PB) ? 0 : 64;
          const UseqNote* n = useqStore.notes(pat());
          for (uint16_t i = 0; i < useqStore.noteCount(pat()); i++) {
            const int32_t t = (int32_t)n[i].step * USEQ_TICKS_PER_STEP + n[i].tick;
            if (t > rlTick_) break;
            if (rlLaneMatches(n[i])) v = rlLaneValueAt(i);
          }
          rlLaneSet(rlTick_, v);
        }
      }
      dBody_ = dInfo_ = true;
    }
    if (rlLaneEdit_) {
      if (rlLaneLabel_) {
        const int8_t d = (int8_t)(r.turned ? r.dir : (l.turned ? l.dir : 0));
        if (d) {
          // -3 VEL, -2 PB, -1 AT, 0..119 CC
          int16_t c = (rlCtl_ == CTL_VEL) ? -3 : (rlCtl_ == CTL_PB) ? -2 : (rlCtl_ == CTL_AT ? -1 : rlCtl_);
          c += d * (l.turned ? 10 : 1);
          if (c > 119) c = -3;
          if (c < -3) c = 119;
          rlCtl_ = (c == -3) ? CTL_VEL : (c == -2) ? CTL_PB : (c == -1 ? (uint8_t)CTL_AT : (uint8_t)c);
          dBody_ = dInfo_ = true;
        }
      }
      else {
        const int32_t idx = rlLaneFind(rlTick_);
        if (idx >= 0) {
          const bool pb = rlCtl_ == CTL_PB;
          int32_t v = rlLaneValueAt(idx);
          if (r.turned) v += (int8_t)r.dir * (pb ? 64 : valueAccel());
          if (l.turned) v += (int8_t)l.dir * (pb ? 1024 : 10);
          rlLaneSet(rlTick_, (int16_t)v);
          dBody_ = dInfo_ = true;
        }
      }
      return USEQ_ENC_DONE;
    }
    if (l.turned) {
      if (rlLaneLabel_) {
        if ((int8_t)l.dir > 0) rlLaneLabel_ = false;
      }
      else {
        const int32_t t = rlTick_ + (int8_t)l.dir * g;
        if (t < 0) rlLaneLabel_ = true;
        else rlTick_ = clampi(t, 0, endT - 1);
      }
      if (rlEnsureVisibleChanged()) dBody_ = true;
      else { rlDrawLane(); rlDrawRuler(); }
      dInfo_ = true;
    }
    if (r.turned && (int8_t)r.dir < 0) {
      rlLane_ = rlLaneLabel_ = false;
      dBody_ = dInfo_ = true;
    }
    return USEQ_ENC_DONE;
  }

  // ---- keyboard column ----
  if (rlKb_) {
    if (r.pressed) {
      rlZoom_ = (uint8_t)((rlZoom_ + 1) % 4);
      rlStart_ = 0;
      dBody_ = dInfo_ = true;
    }
    if (r.turned && (int8_t)r.dir > 0) {        // R down: into the lane (no header jump)
      rlLane_ = true; rlLaneLabel_ = false; rlKb_ = false;
      rlCursorMoved(rlPitch_);
      rlDrawLane();
    }
    if (l.turned && (int8_t)l.dir > 0) { rlKb_ = false; rlCursorMoved(rlPitch_); dInfo_ = true; }
    return USEQ_ENC_DONE;
  }

  // ---- notes ----
  if (r.pressed) {
    if (rlEdit_) {
      if (++rlField_ > 2) rlEdit_ = rlSel_ = false;    // MOVE -> LENGTH -> VELOCITY -> done
    }
    else {
      snapshot();
      const int32_t idx = rlNoteAt(rlTick_, rlPitch_);
      if (idx >= 0) {
        tgt_ = useqStore.notes(pat())[idx];
        rlField_ = 0;
      }
      else {
        const UseqNote n = useq_make_note((uint8_t)(rlTick_ / USEQ_TICKS_PER_STEP), (uint8_t)(rlTick_ % USEQ_TICKS_PER_STEP),
          rlPitch_, insVel_, (uint16_t)g, insLayer());
        if (useqStore.insertNote(pat(), n) < 0) { useq_ui_message(PSTR("PATTERN FULL")); return USEQ_ENC_DONE; }
        tgt_ = n;
        rlField_ = 0;
        prevVer_ = useqStore.version(pat());
      }
      audition(tgt_);
      rlSel_ = rlEdit_ = true;
    }
    if (tgt_.kind() == USEQ_KIND_CHORD) dBody_ = true;
    else rlCursorMoved(tgt_.note);
    rlDrawLane();                                     // VEL lane while the velocity is edited
    dInfo_ = true;
  }
  if (rlEdit_) {
    if (rlField_ == 0) {
      // MOVE is an edit (global_edit_state is set): R changes the pitch like
      // a value, + = higher, as the tracker's note column. The gamepad and the
      // Anbernic keys reverse UP / DOWN while editing, so UP moves the note up.
      if (r.turned) rlEditKind(RK_PITCH, (int8_t)r.dir);
      if (l.turned) rlEditKind(RK_POS, (int8_t)l.dir);
    }
    else {
      const uint8_t kind = rlField_ == 1 ? RK_LEN : RK_VEL;
      if (r.turned) rlEditKind(kind, (int8_t)r.dir * (kind == RK_VEL ? valueAccel() : 1));
      if (l.turned) rlEditKind(kind, (int8_t)l.dir * (kind == RK_LEN ? 4 : 10));
    }
    dInfo_ = true;
    return USEQ_ENC_DONE;
  }
  if (l.turned || r.turned) {
    const uint8_t oldPitch = rlPitch_;
    if (l.turned) {
      const int32_t t = rlTick_ + (int8_t)l.dir * g;
      if (t < 0) rlKb_ = true;
      else rlTick_ = clampi(t, 0, endT - 1);
    }
    if (r.turned) rlPitch_ = (uint8_t)clampi((int32_t)rlPitch_ - (int8_t)r.dir, 0, 127);
    if (rlEnsureVisibleChanged()) dBody_ = true;
    else rlCursorMoved(oldPitch);
    dInfo_ = true;
  }
  return USEQ_ENC_DONE;
}

USEQ_FLASHMEM void UseqPattView::rlTouch(const UseqTouch& t) {
  if (t.pressed && t.x >= W - SCR_W && t.y >= RL_NY) return;   // scroll column
  const int32_t vl = (int32_t)rlViewLen();
  const int32_t endT = (int32_t)len() * USEQ_TICKS_PER_STEP;
  const int32_t g = rlGrid();
  auto tickAt = [&](int16_t x) {
    int32_t tk = rlStart_ + (int32_t)(x - RL_NX) * vl / RL_NW;
    tk = (tk / g) * g;
    return (int32_t)clampi(tk, 0, endT - 1);
    };
  if (t.released) {
    if (rlDragging_ && rlSel_) {
      rlTick_ = (int32_t)tgt_.step * USEQ_TICKS_PER_STEP + tgt_.tick;
      dBody_ = true;
    }
    rlDragging_ = false;
    rlLastDrawTick_ = -1;
    return;
  }

  // ruler: zoom
  if (t.pressed && t.y < RL_NY) {
    rlZoom_ = (uint8_t)((rlZoom_ + 1) % 4);
    rlStart_ = (rlTick_ / (int32_t)rlViewLen()) * (int32_t)rlViewLen();
    dBody_ = dInfo_ = true;
    return;
  }

  if (t.startY >= RL_LY && rlEdit_ && rlSel_ && rlField_ == 2) {
    // velocity of the selected note is edited: the lane sets it (drag up / down)
    if (!t.down || t.x < RL_KB) return;
    const int32_t idx = findTarget();
    if (idx < 0) return;
    const int16_t lh = rlLH();
    const int16_t yy = clampi(t.y, RL_LY, RL_LY + lh - 1);
    const int16_t v = clampi((int32_t)(RL_LY + lh - 1 - yy) * 127 / (lh - 5), 1, 127);
    const int16_t d = (int16_t)(v - useqStore.notes(pat())[idx].vel);
    if (d) rlEditKind(RK_VEL, d);
    return;
  }

  // lane
  if (t.startY >= RL_LY) {
    if (t.x < RL_KB) {
      if (t.pressed) {          // cycle VEL, PB, AT and the CCs used most often
        static const uint8_t cyc[] = { CTL_VEL, CTL_PB, CTL_AT, 1, 2, 7, 10, 11, 64, 5, 65, 74 };
        uint8_t i = 0;
        while (i < sizeof(cyc) && cyc[i] != rlCtl_) i++;
        rlCtl_ = cyc[(i + 1) % sizeof(cyc)];
        rlLane_ = true;
        rlLaneLabel_ = true;
        dBody_ = dInfo_ = true;
      }
      return;
    }
    if (!t.down) return;
    if (t.pressed) snapshot();
    const int32_t tk = tickAt(t.x);
    if (tk == rlLastDrawTick_ && !t.pressed) return;
    rlLastDrawTick_ = tk;
    const int16_t yy = clampi(t.y, RL_LY, RL_LY + rlLH() - 1);
    int16_t v;
    if (rlCtl_ == CTL_PB) v = (int16_t)((int32_t)(RL_LY + rlLH() / 2 - yy) * 8192 / (rlLH() / 2));
    else if (rlCtl_ == CTL_VEL) v = (int16_t)((int32_t)(RL_LY + rlLH() - 1 - yy) * 127 / (rlLH() - 5));
    else v = (int16_t)((int32_t)(RL_LY + rlLH() - 1 - yy) * 127 / (rlLH() - 1));
    rlLane_ = true;
    rlLaneLabel_ = false;
    rlTick_ = tk;
    rlLaneSet(tk, v);
    rlDrawLane();
    dInfo_ = true;
    return;
  }

  if (t.startY < RL_NY || t.startY >= RL_NY + rlNH()) return;
  const int16_t yy = clampi(t.y, RL_NY, RL_NY + rlNH() - 1);
  const uint8_t pitch = (uint8_t)clampi((int32_t)rlLow_ + rlRows() - 1 - (yy - RL_NY) / RL_RH, 0, 127);

  // keyboard: listen
  if (t.x < RL_KB) {
    if (t.pressed) {
      rlPitch_ = pitch;
      audition(useq_make_note(0, 0, pitch, insVel_, USEQ_TICKS_PER_STEP));
      dBody_ = dInfo_ = true;
    }
    return;
  }

  const int32_t tk = tickAt(t.x);
  if (t.pressed) {
    rlLane_ = rlKb_ = false;
    snapshot();
    const int32_t idx = rlNoteAt(tk, pitch);
    if (idx >= 0) {
      tgt_ = useqStore.notes(pat())[idx];
      rlField_ = 0;
      rlDragging_ = true;
    }
    else {
      const UseqNote n = useq_make_note((uint8_t)(tk / USEQ_TICKS_PER_STEP), (uint8_t)(tk % USEQ_TICKS_PER_STEP),
        pitch, insVel_, (uint16_t)g, insLayer());
      if (useqStore.insertNote(pat(), n) < 0) { useq_ui_message(PSTR("PATTERN FULL")); return; }
      tgt_ = n;
      rlField_ = 1;
      rlDragging_ = false;
      prevVer_ = useqStore.version(pat());
    }
    rlTick_ = (int32_t)tgt_.step * USEQ_TICKS_PER_STEP + tgt_.tick;
    rlPitch_ = tgt_.note;
    rlSel_ = rlEdit_ = true;
    audition(tgt_);
    dBody_ = dInfo_ = true;
    return;
  }
  // drag the selected note
  if (rlDragging_ && t.down && rlSel_) {
    const int32_t idx = findTarget();
    if (idx < 0) { rlDragging_ = false; return; }
    UseqNote n = useqStore.notes(pat())[idx];
    const int32_t cur = (int32_t)n.step * USEQ_TICKS_PER_STEP + n.tick;
    // rlTick_ holds the start at touch-down; move by the finger distance
    const int32_t nt = clampi(rlTick_ + (tk - tickAt(t.startX)), 0, endT - 1);
    if (nt == cur && pitch == n.note) return;
    n.step = (uint8_t)(nt / USEQ_TICKS_PER_STEP);
    n.tick = (uint8_t)(nt % USEQ_TICKS_PER_STEP);
    const bool pitchChanged = pitch != n.note;
    n.note = pitch;
    if (!rlPlaceFree(n, idx)) return;            // another note there: not erased, the note waits
    if (useqStore.replaceNoteAt(pat(), (uint16_t)idx, n) < 0) return;
    tgt_ = n;
    rlPitch_ = pitch;
    if (pitchChanged) audition(n);
    prevVer_ = useqStore.version(pat());
    dBody_ = dInfo_ = true;
  }
}

USEQ_FLASHMEM void UseqPattView::rlInfo(char* b, size_t n) {
  const unsigned bar = (unsigned)(rlTick_ / (16 * USEQ_TICKS_PER_STEP)) + 1;
  const unsigned step = (unsigned)(rlTick_ / USEQ_TICKS_PER_STEP) + 1;
  const unsigned tick = (unsigned)(rlTick_ % USEQ_TICKS_PER_STEP);
  if (rlKb_) { snprintf(b, n, PSTR("R DOWN: LANE  L: NOTES  PRESS: ZOOM %u BAR"), 1u << rlZoom_); return; }
  if (rlLane_) {
    // lane has focus: controller name, value, hint
    char ctl[10];
    if (rlCtl_ == CTL_VEL) strcpy(ctl, PSTR("VELOCITY"));
    else if (rlCtl_ == CTL_PB) strcpy(ctl, PSTR("BEND"));
    else if (rlCtl_ == CTL_AT) strcpy(ctl, PSTR("PRESSURE"));
    else sprintf(ctl, PSTR("CC %u"), rlCtl_);
    if (rlLaneLabel_) { snprintf(b, n, PSTR("LANE %s  PRESS: CHOOSE CONTROLLER"), ctl); return; }
    const int32_t idx = rlLaneFind(rlTick_);
    if (idx >= 0) snprintf(b, n, PSTR("%s  STEP %u T%u  VALUE %d%s"), ctl, step, tick, rlLaneValueAt(idx), rlLaneEdit_ ? PSTR("  R/L: VALUE") : "");
    else if (rlCtl_ == CTL_VEL) snprintf(b, n, PSTR("%s  STEP %u  NO NOTE STARTS HERE"), ctl, step);
    else snprintf(b, n, PSTR("%s  STEP %u T%u  PRESS: SET VALUE"), ctl, step, tick);
    return;
  }
  // not in the lane: append the current lane controller as a short suffix,
  // so its number stays readable even when the label box shows "CC / 64".
  char lane[14] = { 0 };
  if (rlCtl_ == CTL_VEL) strcpy(lane, PSTR("  LANE VEL"));
  else if (rlCtl_ == CTL_PB) strcpy(lane, PSTR("  LANE PB"));
  else if (rlCtl_ == CTL_AT) strcpy(lane, PSTR("  LANE AT"));
  else snprintf(lane, sizeof(lane), PSTR("  LANE CC%u"), rlCtl_);

  char nn[8];
  ug_note_name(rlPitch_, nn);
  if (rlEdit_) {
    const int32_t idx = findTarget();
    if (idx < 0) { b[0] = 0; return; }
    const UseqNote& e = useqStore.notes(pat())[idx];
    char nn2[5];
    ug_note_name(e.note, nn2);
    snprintf(b, n, PSTR("%s %s  STEP %u.%u  LEN %u  VEL %u%s"), kRlFields[rlField_ < 3 ? rlField_ : 0], nn2,
      e.step + 1, e.tick, e.len, e.vel, lane);
    return;
  }
  const int32_t idx = rlNoteAt(rlTick_, rlPitch_);
  if (idx >= 0) {
    const UseqNote& e = useqStore.notes(pat())[idx];
    snprintf(b, n, PSTR("BAR %u STEP %u  %s VEL %u LEN %u  PRESS: EDIT%s"), bar, step, nn, e.vel, e.len, lane);
  }
  else {
    snprintf(b, n, PSTR("BAR %u STEP %u T%u  %s  PRESS: ADD%s"), bar, step, tick, nn, lane);
  }
}

// ============================================================================
//  Tools (MDTracker menu + live sequencer layer tools + probabilities)
// ============================================================================
namespace {
  int16_t  s_trn = 12, s_qgrid = USEQ_Q_16, s_qstr = 100, s_root = 0, s_scale = USEQ_SCALE_MINOR;
  int16_t  s_rot = 1, s_every = 4, s_hum = 3, s_len = 24, s_swap = 1;
  int16_t  s_genStyle = USEQ_GEN_BASS, s_genOct = 2, s_genDens = 3, s_genSeed = 1;

  USEQ_FLASHMEM uint8_t P() { return useqSel.pattern; }

  USEQ_FLASHMEM void done(int32_t r, const char* what) {
    char b[24];
    if (r < 0) snprintf(b, sizeof(b), PSTR("%s FAILED"), what);
    else snprintf(b, sizeof(b), PSTR("%s %ld"), what, (long)r);
    useq_ui_message(b);
    s_patt.afterBulkEdit();
    s_patt.closeTools();
  }

  USEQ_FLASHMEM void fmtSigned(int16_t v, char* b) { sprintf(b, PSTR("%+d"), v); }
  USEQ_FLASHMEM void fmtQ(int16_t v, char* b) { strcpy(b, useq_quantize_name((uint8_t)v)); }
  USEQ_FLASHMEM void fmtPct(int16_t v, char* b) { sprintf(b, PSTR("%d %%"), v); }
  USEQ_FLASHMEM void fmtRoot(int16_t v, char* b) { ug_note_name((uint8_t)(v + 12), b); b[2] = 0; if (b[1] == '-') b[1] = 0; }
  USEQ_FLASHMEM void fmtScale(int16_t v, char* b) { strcpy(b, useq_scale_names[v]); }
  USEQ_FLASHMEM void fmtSteps(int16_t v, char* b) { sprintf(b, PSTR("%+d STEPS"), v); }
  USEQ_FLASHMEM void fmtEvery(int16_t v, char* b) { sprintf(b, PSTR("%d STEPS"), v); }
  USEQ_FLASHMEM void fmtTicks(int16_t v, char* b) { sprintf(b, PSTR("%d (%d.%d STEPS)"), v, v / 24, (v % 24) * 10 / 24); }
  USEQ_FLASHMEM void fmtPat(int16_t v, char* b) { sprintf(b, PSTR("PATTERN %d"), v); }
  USEQ_FLASHMEM void fmtGenStyle(int16_t v, char* b) { strcpy(b, useq_gen_style_names[v < USEQ_GEN_COUNT ? v : 0]); }
  USEQ_FLASHMEM void fmtSrc(int16_t, char* b) { if (useqStore.clipFrom() == USEQ_NONE) strcpy(b, PSTR("COPY FIRST")); else if (useqStore.patternIsLive(useqStore.clipFrom())) strcpy(b, PSTR("COPY OF LIVE")); else sprintf(b, PSTR("COPY OF %u"), useqStore.clipFrom()); }

  const uint8_t KIND_NOTES = (1 << USEQ_KIND_NOTE) | (1 << USEQ_KIND_CHORD) | (1 << USEQ_KIND_PITCHED_DRUM);
  const uint8_t KIND_CTRL = (1 << USEQ_KIND_CC) | (1 << USEQ_KIND_PITCHBEND) | (1 << USEQ_KIND_CHAN_PRESSURE) |
    (1 << USEQ_KIND_POLY_PRESSURE);

  // functions of the table kTools (named, so they can live in flash)
  USEQ_FLASHMEM static void useq_kTools_0() { s_patt.closeTools(); }
  USEQ_FLASHMEM static void useq_kTools_3() { useq_ui_message(useqStore.copyToClip(P()) ? PSTR("COPIED") : PSTR("COPY FAILED")); s_patt.closeTools(); }
  USEQ_FLASHMEM static int16_t useq_kTools_4() { return (int16_t)useqStore.clipFrom(); }
    USEQ_FLASHMEM static void useq_kTools_5() {
    if (useqStore.clipFrom() == USEQ_NONE) { useq_ui_message(PSTR("COPY A PATTERN FIRST")); return; }
    useqStore.snapshot(P());
    done(useqStore.pasteClip(P()) ? 1 : -1, PSTR("PASTED"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_6() { return s_swap; }
  USEQ_FLASHMEM static void useq_kTools_7(int16_t v) { s_swap = v; }
  USEQ_FLASHMEM static void useq_kTools_8() { done(useqStore.swapPatterns(P(), (uint8_t)s_swap) ? 1 : -1, PSTR("SWAPPED")); }
  USEQ_FLASHMEM static void useq_kTools_9() { useqStore.snapshot(P()); done(useqStore.clearPattern(P()) ? 1 : -1, PSTR("CLEARED")); }
  USEQ_FLASHMEM static void useq_kTools_10() { useqStore.snapshot(P()); done(useq_tool_clear_kinds(useqStore, P(), KIND_NOTES, s_patt.layerMask()), PSTR("REMOVED")); }
  // bridges between the SONG and the LIVE part
  static int16_t s_loadSrc = 0;
  USEQ_FLASHMEM static bool isLivePat() { return useqStore.patternIsLive(P()); }
  USEQ_FLASHMEM static bool isLiveTrackSel() { return useqStore.track(useqSel.track).mode == USEQ_TRACK_LIVE; }
  USEQ_FLASHMEM static void toolBounce() {
    const uint8_t q = useqStore.findFreePattern();
    if (q == USEQ_NONE) { useq_ui_message(PSTR("NO FREE PATTERN")); return; }
    const uint8_t audible = (uint8_t)(~useqStore.track(useqSel.track).layerMute & 0x0F);
    const int32_t n = useq_tool_bounce(useqStore, P(), q, audible);
    char m[24];
    if (n < 0) strcpy(m, PSTR("BOUNCE FAILED")); else snprintf(m, sizeof(m), PSTR("NEW P%u: %ld EV"), q, (long)n);
    useq_ui_message(m);
  }
  USEQ_FLASHMEM static int16_t getLoadSrc() { return s_loadSrc; }
  USEQ_FLASHMEM static void setLoadSrc(int16_t v) {             // only normal patterns
    const int8_t d = v > s_loadSrc ? 1 : -1;
    int16_t p = v;
    while (p >= 0 && p < USEQ_USER_PATTERNS && useqStore.patternIsHidden((uint8_t)p)) p += d;
    if (p >= 0 && p < USEQ_USER_PATTERNS) s_loadSrc = p;
  }
  USEQ_FLASHMEM static void toolLoadIntoLive() {
    const uint8_t lp = useqStore.liveEnsurePattern(useqSel.track);
    if (lp == USEQ_NONE || useqStore.patternIsHidden((uint8_t)s_loadSrc)) { useq_ui_message(PSTR("NOT POSSIBLE")); return; }
    useqStore.snapshot(lp);
    done(useq_tool_load_into_layer(useqStore, (uint8_t)s_loadSrc, lp, 0), PSTR("LOADED"));
  }

  USEQ_FLASHMEM static void toolRemoveDuplicates() {    // double triggered / copied notes: one note each
    useqStore.snapshot(P());
    done(useq_tool_remove_duplicates(useqStore, P(), s_patt.layerMask(), 3), PSTR("MERGED"));
  }
  USEQ_FLASHMEM static void useq_kTools_11() { useqStore.snapshot(P()); done(useq_tool_clear_kinds(useqStore, P(), KIND_CTRL, s_patt.layerMask()), PSTR("REMOVED")); }
  USEQ_FLASHMEM static void useq_kTools_12() { useqStore.snapshot(P()); done(useqStore.clearFx(P(), 0, USEQ_MAX_STEPS - 1), PSTR("REMOVED")); }
  USEQ_FLASHMEM static int16_t useq_kTools_13() { return s_trn; }
  USEQ_FLASHMEM static void useq_kTools_14(int16_t v) { s_trn = v; }
  USEQ_FLASHMEM static void useq_kTools_15() { useqStore.snapshot(P()); done(useq_tool_transpose(useqStore, P(), (int8_t)s_trn, s_patt.layerMask()), PSTR("TRANSPOSED")); }
  USEQ_FLASHMEM static int16_t useq_kTools_16() { return s_qgrid; }
  USEQ_FLASHMEM static void useq_kTools_17(int16_t v) { s_qgrid = v; }
  USEQ_FLASHMEM static void useq_kTools_18() {
    useqStore.snapshot(P());
    done(useq_tool_quantize(useqStore, P(), useq_quantize_ticks[s_qgrid], (uint8_t)s_qstr, s_patt.layerMask()), PSTR("MOVED"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_19() { return s_qstr; }
  USEQ_FLASHMEM static void useq_kTools_20(int16_t v) { s_qstr = v; }
  USEQ_FLASHMEM static int16_t useq_kTools_21() { return s_root; }
  USEQ_FLASHMEM static void useq_kTools_22(int16_t v) { s_root = v; }
  USEQ_FLASHMEM static int16_t useq_kTools_23() { return s_scale; }
  USEQ_FLASHMEM static void useq_kTools_24(int16_t v) { s_scale = v; }
  USEQ_FLASHMEM static void useq_kTools_25() {
    useqStore.snapshot(P());
    done(useq_tool_scale_quantize(useqStore, P(), (uint8_t)s_root, (uint8_t)s_scale, s_patt.layerMask()), PSTR("CHANGED"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_26() { return s_genStyle; }
  USEQ_FLASHMEM static void useq_kTools_27(int16_t v) { s_genStyle = v; }
  USEQ_FLASHMEM static void useq_kTools_28() {
    useqStore.snapshot(P());
    done(useq_tool_generate(useqStore, P(), (uint8_t)s_root, (uint8_t)s_scale, (uint8_t)s_genOct, (uint8_t)s_genStyle,
      (uint8_t)s_genDens, (uint32_t)s_genSeed * 7919u, s_patt.insLayer()), PSTR("GENERATED"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_29() { return s_genOct; }
  USEQ_FLASHMEM static void useq_kTools_30(int16_t v) { s_genOct = v; }
  USEQ_FLASHMEM static int16_t useq_kTools_31() { return s_genDens; }
  USEQ_FLASHMEM static void useq_kTools_32(int16_t v) { s_genDens = v; }
  USEQ_FLASHMEM static int16_t useq_kTools_33() { return s_genSeed; }
  USEQ_FLASHMEM static void useq_kTools_34(int16_t v) { s_genSeed = v; }
  USEQ_FLASHMEM static void useq_kTools_35() {
    uint8_t r, sc; if (useq_detect_key(useqStore, P(), r, sc)) { s_root = r; s_scale = sc; useq_ui_message(PSTR("KEY SET")); }
    else useq_ui_message(PSTR("NO NOTES"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_36() { return s_rot; }
  USEQ_FLASHMEM static void useq_kTools_37(int16_t v) { s_rot = v; }
  USEQ_FLASHMEM static void useq_kTools_38() { useqStore.snapshot(P()); done(useq_tool_rotate(useqStore, P(), s_rot, s_patt.layerMask()), PSTR("MOVED")); }
  USEQ_FLASHMEM static void useq_kTools_39() { useqStore.snapshot(P()); done(useq_tool_reverse(useqStore, P(), s_patt.layerMask()), PSTR("REVERSED")); }
  USEQ_FLASHMEM static void useq_kTools_40() { useqStore.snapshot(P()); done(useq_tool_double(useqStore, P()), PSTR("DOUBLED")); }
  USEQ_FLASHMEM static int16_t useq_kTools_41() { return s_every; }
  USEQ_FLASHMEM static void useq_kTools_42(int16_t v) { s_every = v; }
  USEQ_FLASHMEM static void useq_kTools_43() { useqStore.snapshot(P()); done(useq_tool_fill(useqStore, P(), s_patt.insertProto(0), (uint8_t)s_every, 0), PSTR("ADDED")); }
  USEQ_FLASHMEM static int16_t useq_kTools_44() { return s_hum; }
  USEQ_FLASHMEM static void useq_kTools_45(int16_t v) { s_hum = v; }
  USEQ_FLASHMEM static void useq_kTools_46() {
    useqStore.snapshot(P());
    done(useq_tool_humanize(useqStore, P(), (uint8_t)s_hum, (uint8_t)(s_hum * 2), s_patt.layerMask(), millis()), PSTR("CHANGED"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_47() { return s_len; }
  USEQ_FLASHMEM static void useq_kTools_48(int16_t v) { s_len = v; }
  USEQ_FLASHMEM static void useq_kTools_49() { useqStore.snapshot(P()); done(useq_tool_set_length(useqStore, P(), (uint16_t)s_len, s_patt.layerMask()), PSTR("CHANGED")); }
  USEQ_FLASHMEM static void useq_kTools_50() { useqStore.snapshot(P()); done(useq_tool_thin_controllers(useqStore, P(), s_patt.layerMask()), PSTR("REMOVED")); }
  USEQ_FLASHMEM static void useq_kTools_51() {
    useqStore.snapshot(P()); int32_t n = 0;
    for (uint8_t l = 1; l < USEQ_NUM_LAYERS; l++) n += useq_tool_move_layer(useqStore, P(), l, 0);
    done(n, PSTR("MERGED"));
  }
  USEQ_FLASHMEM static int16_t useq_kTools_52() { return (int16_t)useqStore.header(P()).chance; }
  USEQ_FLASHMEM static void useq_kTools_53(int16_t v) { useqStore.header(P()).chance = (uint8_t)v; useqStore.touch(P()); }
  USEQ_FLASHMEM static int16_t useq_kTools_54() { return (int16_t)useqStore.header(P()).velVar; }
  USEQ_FLASHMEM static void useq_kTools_55(int16_t v) { useqStore.header(P()).velVar = (uint8_t)v; useqStore.touch(P()); }

  const UseqListItem kTools[] PROGMEM = {
    { "CLOSE", nullptr, nullptr, 0, 0, 0, nullptr, useq_kTools_0, false, nullptr },
    { "COPY PATTERN", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_3, false, nullptr },
    { "PASTE PATTERN", useq_kTools_4, nullptr, 0, 0, 0, fmtSrc,
      useq_kTools_5, true, nullptr },
    { "SWAP WITH", useq_kTools_6, useq_kTools_7, 0, USEQ_USER_PATTERNS - 1, 10, fmtPat,
      useq_kTools_8, true, nullptr },
    { "CLEAR PATTERN", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_9, true, nullptr },
    { "CLEAR NOTES", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_10, true, nullptr },
    { "CLEAR CONTROLLERS", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_11, true, nullptr },
    { "REMOVE DUPLICATES", nullptr, nullptr, 0, 0, 0, nullptr,
      toolRemoveDuplicates, false, nullptr },
    { "LIVE > NEW PATTERN", nullptr, nullptr, 0, 0, 0, nullptr,
      toolBounce, false, isLivePat },
    { "LOAD P INTO LAYER 1", getLoadSrc, setLoadSrc, 0, USEQ_USER_PATTERNS - 1, 10, fmtPat,
      toolLoadIntoLive, true, isLiveTrackSel },
    { "CLEAR FX", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_12, true, nullptr },
    { "TRANSPOSE", useq_kTools_13, useq_kTools_14, -36, 36, 12, fmtSigned,
      useq_kTools_15, false, nullptr },
    { "QUANTIZE TIME", useq_kTools_16, useq_kTools_17, 1, USEQ_Q_4, 1, fmtQ,
      useq_kTools_18, false, nullptr },
    { "  STRENGTH", useq_kTools_19, useq_kTools_20, 10, 100, 10, fmtPct, nullptr, false, nullptr },
    { "SCALE ROOT", useq_kTools_21, useq_kTools_22, 0, 11, 1, fmtRoot, nullptr, false, nullptr },
    { "SCALE", useq_kTools_23, useq_kTools_24, 0, USEQ_SCALE_COUNT - 1, 1, fmtScale, nullptr, false, nullptr },
    { "SCALE QUANTIZE", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_25, false, nullptr },
    { "GENERATE", useq_kTools_26, useq_kTools_27, 0, USEQ_GEN_COUNT - 1, 1, fmtGenStyle,
      useq_kTools_28, false, nullptr },
    { "  GEN OCTAVE", useq_kTools_29, useq_kTools_30, 0, 7, 1, nullptr, nullptr, false, nullptr },
    { "  GEN DENSITY", useq_kTools_31, useq_kTools_32, 1, 5, 1, nullptr, nullptr, false, nullptr },
    { "  GEN SEED", useq_kTools_33, useq_kTools_34, 1, 999, 10, nullptr, nullptr, false, nullptr },
    { "USE DETECTED KEY", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_35, false, nullptr },
    { "ROTATE", useq_kTools_36, useq_kTools_37, -16, 16, 4, fmtSteps,
      useq_kTools_38, false, nullptr },
    { "REVERSE", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_39, false, nullptr },
    { "DOUBLE LENGTH", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_40, false, nullptr },
    { "FILL EVERY", useq_kTools_41, useq_kTools_42, 1, 16, 4, fmtEvery,
      useq_kTools_43, false, nullptr },
    { "HUMANIZE", useq_kTools_44, useq_kTools_45, 1, 12, 2, nullptr,
      useq_kTools_46, false, nullptr },
    { "SET NOTE LENGTH", useq_kTools_47, useq_kTools_48, 1, 384, 24, fmtTicks,
      useq_kTools_49, false, nullptr },
    { "THIN CONTROLLERS", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_50, false, nullptr },
    { "MERGE LAYERS TO 1", nullptr, nullptr, 0, 0, 0, nullptr,
      useq_kTools_51, true, nullptr },
    { "CHANCE", useq_kTools_52,
      useq_kTools_53, 0, 100, 10, fmtPct, nullptr, false, nullptr },
    { "VELOCITY VARIATION", useq_kTools_54,
      useq_kTools_55, 0, 64, 8, nullptr, nullptr, false, nullptr },
  };

  UseqListView s_toolsView("PATT", "PATTERN TOOLS", kTools, sizeof(kTools) / sizeof(kTools[0]));
}  // namespace

USEQ_FLASHMEM static UseqListView* pattToolsView() { return &s_toolsView; }

// ============================================================================
//  Step recording (REC armed, sequencer stopped)
// ============================================================================
USEQ_FLASHMEM static void pattStepInput(uint8_t note, uint8_t vel, bool on) { s_patt.stepInput(note, vel, on); }

// from the LIVE tab: the track's pattern in the editor that fits its style
USEQ_FLASHMEM void UseqPattView::openFor(uint8_t track, uint8_t pattern) {
  useqSel.track = track;
  useqSel.pattern = pattern;
  prevPat_ = 0xFF;                     // resolved again (its instrument), also for the same pattern
  tools_ = false;
  detail_ = false;
  hdrFocus_ = false;
  const uint8_t st = useqStore.header(pattern).viewHint;
  sub_ = useq_view_is_hits(st) ? SUB_GRID : ((st == USEQ_VIEW_LIVE || st == USEQ_VIEW_CHORD) ? SUB_ROLL : SUB_TRK);
  if (sub_ == SUB_GRID) grRowsBuild();
  if (sub_ == SUB_ROLL) rlInitView();
  dFull_ = true;
}

USEQ_FLASHMEM void useq_patt_open(uint8_t track, uint8_t pattern) {
  s_patt.openFor(track, pattern);
  useq_ui_goto_tab(USEQ_TAB_PATT);
}

USEQ_FLASHMEM void UseqPattView::stepInput(uint8_t note, uint8_t vel, bool on) {
  if (tools_ || detail_) return;
  const uint8_t l = len();
  if (on) {
    if (stepHeld_ == 0) snapshot();
    stepHeld_++;
    UseqNote n;
    uint8_t step, tick = 0, ln = USEQ_TICKS_PER_STEP;
    if (sub_ == SUB_ROLL) {
      step = (uint8_t)(rlTick_ / USEQ_TICKS_PER_STEP);
      tick = (uint8_t)(rlTick_ % USEQ_TICKS_PER_STEP);
      ln = (uint8_t)rlGrid();
    }
    else {
      step = sub_ == SUB_GRID ? (uint8_t)(grStart() + (grX_ < 0 ? 0 : grX_)) : trkStep_;
      if (step >= l) return;
    }
    // the content type decides what a played key becomes (as MDTracker):
    //   DRUM + a pitched sample chosen (keys, not the drum pads): that sample at the key's pitch
    //   CHORD: a chord on the key (the chord type of the last chord, MAJOR at first)
    //   else: the note
    if (sdrumStyle() && !useq_sdrum_valid(note)) {      // synth drums: only a note a key plays
      useq_ui_message(useq_sdrum_name(note));
      return;                                       // (stepHeld_ counts the key: its release still advances)
    }
    if (drumStyle() && !sdrumStyle() && insPitched_ >= 0 && ts.virtual_keyboard_instrument != VK_DRUMS) {
      n = useq_make_note(step, tick, note, vel, ln, insLayer(), USEQ_KIND_PITCHED_DRUM, (uint8_t)insPitched_);
      insPitch_ = note;
    }
    else if (style() == USEQ_VIEW_CHORD)
      n = useq_make_note(step, tick, note, vel, ln, insLayer(), USEQ_KIND_CHORD, insChord_ ? insChord_ : useq_chord_aux(USEQ_CHORD_MAJOR, 3));
    else
      n = useq_make_note(step, tick, note, vel, ln, insLayer());
    if (useqStore.insertNote(pat(), n, USEQ_DUP_KEEP_LOUDER) < 0) { useq_ui_message(PSTR("PATTERN FULL")); return; }
    if (drumStyle()) { if (n.kind() == USEQ_KIND_NOTE) { insDrum_ = note; insPitched_ = -1; } }
    else insNote_ = note;
    insVel_ = vel;
    if (sub_ == SUB_GRID) grRowsBuild();
  }
  else {
    if (stepHeld_) stepHeld_--;
    if (stepHeld_ || !useqRecorder.cfg.stepAdvance) return;
    // all keys released: next step
    if (sub_ == SUB_TRK) {
      trkStep_ = (uint8_t)((trkStep_ + 1) % l);
      trkScroll();
    }
    else if (sub_ == SUB_GRID) {
      int16_t x = grX_ < 0 ? 0 : grX_ + 1;
      if (x >= grCols()) { x = 0; grBar_ = (uint8_t)((grBar_ + 1) % grPages()); follow_ = false; dHeader_ = true; }
      grX_ = (int8_t)x;
    }
    else {
      rlTick_ += rlGrid();
      if (rlTick_ >= (int32_t)l * USEQ_TICKS_PER_STEP) rlTick_ = 0;
      rlEnsureVisible();
    }
  }
  dBody_ = dInfo_ = true;
  dirty = true;
}

USEQ_FLASHMEM void UseqPattView::closeTools() {
  if (!tools_) return;
  tools_ = false;
  draw(true);
}

