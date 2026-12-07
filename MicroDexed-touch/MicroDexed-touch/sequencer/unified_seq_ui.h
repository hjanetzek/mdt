// ============================================================================
//  MicroDexed-touch - Unified Sequencer
//  unified_seq_ui.h : UI shell API shared by all tab views
//
//  Screen (320 x 240, also used on the 5" panel):
//    y   0..23   status bar   PLAY REC | BPM, position, selection | EXIT
//    y  24..47   tab strip    SONG CHAIN PATT LIVE TRACK MORE
//    y  48..239  content      the active tab view
//  All touch buttons are at least 24 px high (tab height).
//
//  Encoders (ENC_L short press always leaves the page, firmware rule):
//    tabs focused:     turn R or L = change tab, press R = into the view
//    content focused:  the view decides; turning R above the first row
//                      gives the focus back to the tabs
// ============================================================================
#pragma once
#include "sequencer/unified_seq_config.h"
#include "sequencer/unified_seq_engine.h"
#include "sequencer/unified_seq_transport.h"
extern bool global_edit_state;

// ---------------------------------------------------------------------------
//  Layout
// ---------------------------------------------------------------------------
namespace UseqLayout {
  constexpr int16_t W = 320;
  constexpr int16_t H = 240;
  constexpr int16_t STATUS_H = 24;
  constexpr int16_t TABS_Y = 24;
  constexpr int16_t TABS_H = 24;
  constexpr int16_t CONTENT_Y = 48;
  constexpr int16_t CONTENT_H = H - CONTENT_Y;   // 192
  constexpr int16_t BUTTON_H = 22;                // touch buttons: tab height
  constexpr int16_t CW = 6;                       // small font cell
  constexpr int16_t CH = 8;
  // -------------------------------------------------------------------------
  //  Columns of buttons over the full width (0..319) with even gaps
  //  n buttons, all gaps g px. The width is spread over W + g (one gap more):
  //  when it does not divide evenly, some buttons are 1 px wider than the
  //  others (spread over the row), and the last one ends at the right border.
  //  Drawing and touch use the same x() / w().
  // -------------------------------------------------------------------------
  // the button at px for n buttons spread over W + g (x(i) = i * (W + g) / n):
  // the last i with x(i) <= px, so a touch in a gap counts for the button left of it
  constexpr uint8_t spreadIndex(int16_t px, uint8_t n, int16_t g) {
    return px <= 0 ? 0 : (px >= W ? (uint8_t)(n - 1)
      : (uint8_t)((((int32_t)px + 1) * n + W + g - 1) / (W + g) - 1));
  }

  struct UseqCols {
    uint8_t n;
    int16_t g;
    constexpr int16_t x(uint8_t i) const { return (int16_t)((int32_t)i * (W + g) / n); }
    constexpr int16_t w(uint8_t i) const { return (int16_t)(x((uint8_t)(i + 1)) - x(i) - g); }
    constexpr int16_t right() const { return (int16_t)(x((uint8_t)(n - 1)) + w((uint8_t)(n - 1))); }   // must be W
    // the button at px (a touch in a gap counts for the button left of it)
    constexpr uint8_t index(int16_t px) const { return spreadIndex(px, n, g); }
    // the button at px, -1 in a gap
    constexpr int8_t at(int16_t px) const { return px < x(index(px)) + w(index(px)) ? (int8_t)index(px) : (int8_t)-1; }
  };
  constexpr UseqCols COLS12 = { 12, 2 };   // 24 / 25 px (ten of 25, two of 24), gaps 2
  constexpr UseqCols COLS6 = { 6, 2 };     // 51 / 52 px (four of 52, two of 51), gaps 2
  constexpr UseqCols COLS4 = { 4, 4 };     // 77 px each, gaps 4
  static_assert(COLS12.right() == W && COLS6.right() == W && COLS4.right() == W, "columns must end at the right border");
}

// ---------------------------------------------------------------------------
//  Drawing helpers (small font 6x8 unless noted)
// ---------------------------------------------------------------------------
void ug_fill(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c);
void ug_frame(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c);
void ug_circle(int16_t x, int16_t y, int16_t r, uint16_t c);          // filled
void ug_hline(int16_t x, int16_t y, int16_t w, uint16_t c);
void ug_vline(int16_t x, int16_t y, int16_t h, uint16_t c);
void ug_text(int16_t x, int16_t y, const char* s, uint16_t fg, uint16_t bg);
void ug_textf(int16_t x, int16_t y, uint16_t fg, uint16_t bg, const char* fmt, ...);
void ug_text2(int16_t x, int16_t y, const char* s, uint16_t fg, uint16_t bg);   // size 2
// filled box with centered label
void ug_box(int16_t x, int16_t y, int16_t w, int16_t h, const char* label, uint16_t fg, uint16_t bg);

// ---------------------------------------------------------------------------
//  Redraw only what changed
//  A UseqDrawCache remembers a key (hash of text, colors, position) per
//  screen field. ug_field() draws a field only when its key changed, and
//  draws the text over its own background first, then only the space
//  around it - so changed fields do not flash and unchanged ones are not
//  touched at all.
// ---------------------------------------------------------------------------
// The keys live in PSRAM and are allocated on the first draw (never before
// setup(), never in RAM1). If that allocation fails the cache is simply off:
// every field is drawn, nothing breaks.
class UseqDrawCache {
public:
  explicit UseqDrawCache(uint16_t n) : n_(n) {}
  void clear() { if (k_) for (uint16_t i = 0; i < n_; i++) k_[i] = 0xFFFFFFFFUL; }
  void forget(uint16_t i) { if (k_ && i < n_) k_[i] = 0xFFFFFFFFUL; }
  bool changed(uint16_t i, uint32_t key) {
    if (!k_ && !triedAlloc_) {
      triedAlloc_ = true;
      k_ = (uint32_t*)useq_malloc(sizeof(uint32_t) * n_);
      clear();
    }
    if (!k_ || i >= n_) return true;
    if (k_[i] == key) return false;
    k_[i] = key;
    return true;
  }
private:
  uint32_t* k_ = nullptr;
  uint16_t  n_;
  bool      triedAlloc_ = false;
};

uint32_t useq_hash(const char* s, uint32_t h = 2166136261UL);
uint32_t useq_hash_u32(uint32_t h, uint32_t v);

// field w x h at x,y with text at offset (tdx, tdy); text is clipped to the field
void ug_field(UseqDrawCache& c, uint16_t idx, int16_t x, int16_t y, int16_t w, int16_t h,
  const char* text, int16_t tdx, int16_t tdy, uint16_t fg, uint16_t bg);
// same, text centered
void ug_field_c(UseqDrawCache& c, uint16_t idx, int16_t x, int16_t y, int16_t w, int16_t h,
  const char* text, uint16_t fg, uint16_t bg);

// MIDI activity, like the Live Sequencer: a layer is active from its note-on
// to its note-off; one-shot drums (no note-off) show 100 ms after the note-on;
// a note shorter than one refresh still shows once. Note-offs never start a
// highlight.
bool     useq_ui_track_active(uint8_t track);
uint8_t  useq_ui_active_layers(uint8_t track);  // bit per layer
uint8_t  useq_ui_layer_notes(uint8_t track, uint8_t layer);   // notes sounding (indicator height)
uint32_t useq_ui_active_mask();                // bit per track (24 tracks)
// the selected track per part: SONG / CHAIN select a SONG track (1-12), LIVE
// a LIVE track (13-24); the last one of each part is remembered
void useq_ui_enter_part(bool live);
uint8_t  useq_ui_note_on_count(uint8_t track); // changes with every note-on
// short label of a track's last note: drum name (3 chars) or note name
void useq_ui_last_note_label(uint8_t track, char* out);

// GLOW (as the firmware's menus): the background of a selected value that is
// not being edited pulses grey (text dark on it). useq_glow_bg() = the color
// now, 0 without GLOW; useq_glow_due() = time to redraw the cursor (~15 / s,
// one timer per caller id)
uint16_t useq_glow_bg();
bool     useq_glow_due(uint8_t id);

// One row of a vertical piano keyboard (piano roll key column), drawn alone so
// a single row can be redrawn: 7 white keys of equal height per octave over
// its 12 rows (dark borders), black keys shorter (6 of 15 px) from the left,
// "C3" on the C keys; cur colors the key in curColor. x = 0, width w (incl.
// a 1 px gap to the grid), row height rh.
void ug_piano_key_row(int16_t y, int16_t w, int16_t rh, uint8_t pitch, bool cur, uint16_t curColor);

// note name "C#4" (3 chars + 0), "---" for none
void ug_note_name(uint8_t note, char* out);

// Names used by several views
const char* useq_instrument_name(uint8_t ins);       // UseqInstrument
const char* useq_device_name(uint8_t dev);           // UseqDevice
const char* useq_quantize_name(uint8_t q);           // UseqQuantize
const char* useq_arp_mode_name(uint8_t m);           // UseqArpMode
void        useq_dest_name(uint8_t dest, char* out); // instrument code, 7 chars max

// ---------------------------------------------------------------------------
//  Audition while editing (main loop). Plays an event through the track's
//  destination and releases it after 'ms'.
// ---------------------------------------------------------------------------
void useq_preview(uint8_t track, const UseqNote& n, uint16_t ms = 300);
void useq_preview_step(uint8_t track, uint8_t pattern, uint8_t step, uint8_t layerMask);
void useq_preview_stop();

// The sound of a preview: the track whose settings apply (transpose, CHORD
// VOICES, CHORD / ARP VEL), the destination that sounds (it may differ from
// the track's own: the pattern editor's preview instrument) and an extra
// transpose (the chain slot's transpose, a TRN FX of the step).
// A chord plays all its notes as the engine plays them: CHORD VOICES of the
// track, else the chord's own count, at CHORD / ARP VEL if that is set.
struct UseqPreviewSound {
  uint8_t track;
  uint8_t dest;
  int8_t  transpose;
};
void useq_preview_with(const UseqPreviewSound& s, const UseqNote& n, uint16_t ms = 300);
// notes of a chord as the track plays them (CHORD VOICES, else the chord's own)
uint8_t useq_chord_voices(uint8_t track, uint8_t aux);
// gate of a note in ms at the current tempo (for previews), 'fallback' for latched notes
uint16_t useq_note_ms(const UseqNote& n, uint16_t fallback = 300);

// ---------------------------------------------------------------------------
//  Step preview: the pattern editor (TRK, ROLL) plays the step the cursor
//  moves to. MORE: STEP PREVIEW. Kept in sys.json (dexed_sd.cpp).
// ---------------------------------------------------------------------------
enum UseqStepPreview : uint8_t {
  USEQ_STEP_PREVIEW_OFF = 0,       // never
  USEQ_STEP_PREVIEW_IDLE = 1,      // only while the sequencer is stopped
  USEQ_STEP_PREVIEW_ALWAYS = 2,    // also while it plays
  USEQ_STEP_PREVIEW_COUNT
};
extern uint8_t useq_step_preview_mode;
bool useq_step_preview_allowed();
// after a change: sys.json is written a moment later (not on every encoder step)
void useq_step_preview_mode_changed();

// Drum sample name for a drum note ("" if none), from the drum set
const char* useq_drum_name(uint8_t note);
// its one-letter short name of the drum set ('K', 'S' ...), 0 if none
char        useq_drum_shortname(uint8_t note);
// Pitched samples: the drum set entries with midinote 210 + n play the sample
// n at a pitch (PITCHED_DRUM: aux = n, note = pitch), as the old sequencer
// (vel 210..217). Name of n ("" if n is no pitched sample); the next pitched
// sample from n in direction d (-1 when none).
const char* useq_pitched_name(uint8_t n);
int16_t     useq_pitched_next(int16_t n, int8_t d);
// The sample list of drum patterns, as MDTracker's activeSample: the drum set
// entries in their order (the pitched samples, midinote 210 + n, come first),
// entries without a midinote skipped. A "key" is an entry's midinote: a drum
// note (< 128) or 210 + n for the pitched sample n.
int16_t     useq_sample_index(uint8_t key);         // entry of a key, -1 if none
int16_t     useq_sample_step(int16_t index, int8_t d);   // the next entry (-1: none)
uint8_t     useq_sample_key(int16_t index);         // its midinote (key)
// First drum note of a drum class (1 kick, 2 snare, 3 hihat ...), or fallback
uint8_t     useq_drum_note_of_class(uint8_t drumClass, uint8_t fallback);

// Synth Drums kit (content type SDRUM). A key is played by its MIDI note, so a
// pattern stores the note; a note is valid while a key of the kit plays it.
// The list of sounds is the kit's keys in their order; a key whose note an
// earlier key already has is skipped (both sound together anyway).
bool        useq_sdrum_valid(uint8_t note);
int16_t     useq_sdrum_index(uint8_t note);              // its key, -1 if none
int16_t     useq_sdrum_step(int16_t index, int8_t d);    // the next key in the list (-1: none)
uint8_t     useq_sdrum_note(int16_t index);              // the key's note
uint8_t     useq_sdrum_first_note();                     // the first key's note
uint8_t     useq_sdrum_count();                          // keys in the list
// Short name of a note, 3 characters + 0: "BD", "SD", "CH", "OH" ... (the
// default kit's keys while they keep their model, else the model: "XS", "9B");
// two keys with the same short name get their key number ("HH3"). A note no
// key plays: "?" and its number ("?61").
void        useq_sdrum_short(uint8_t note, char* out);
// Long name for the status line: "KEY 1 KICK  BD", "NOT IN THE KIT (61)"
const char* useq_sdrum_name(uint8_t note);

// ---------------------------------------------------------------------------
//  Touch (edge detection done by the shell)
// ---------------------------------------------------------------------------
struct UseqTouch {
  bool     down;       // finger on the screen
  bool     pressed;    // went down in this frame
  bool     released;   // went up in this frame
  bool     repeat;     // auto-repeat while held (after 400 ms, every 80 ms)
  int16_t  x, y;       // current (or last) position
  int16_t  startX, startY;
  uint32_t heldMs;
};

inline bool useq_hit(const UseqTouch& t, int16_t x, int16_t y, int16_t w, int16_t h) {
  return t.x >= x && t.x < x + w && t.y >= y && t.y < y + h;
}

// ---------------------------------------------------------------------------
//  Shared selection (what the views are looking at)
// ---------------------------------------------------------------------------
struct UseqSelection {
  uint8_t track = 0;
  uint8_t pattern = 0;
  uint8_t chain = 0;
  uint8_t row = 0;
};
extern UseqSelection useqSel;

// ---------------------------------------------------------------------------
//  Views
// ---------------------------------------------------------------------------
enum UseqEncResult : uint8_t {
  USEQ_ENC_DONE = 0,
  USEQ_ENC_TO_TABS = 1     // the view hands the focus back to the tab strip
};

// MAM boards (OLED_DISPLAYS, LED_RINGS): what a view tells the two OLEDs and
// the right LED ring. l1 / l2: the right OLED's two lines (10 characters each),
// what is selected and its value; ring: v / lo / hi is a value the right LED
// ring can show (it does while the value is edited, and for a moment after it
// changed).
struct UseqHwInfo {
  char    l1[12];
  char    l2[12];
  bool    ring;
  int16_t v, lo, hi;
};

//  Encoders:
//    tabs focused:     turn R or L = change tab, press R = into the view,
//                      press L = leave the sequencer page
//    content focused:  the view decides; press L = back to the tabs
class UseqView {
public:
  virtual ~UseqView() {}

  virtual const char* label() const = 0;
  virtual void enter() {}                // the tab became visible
  virtual void leave() {}
  virtual void focus() {}                // content got the encoder focus
  virtual bool backToMenu() { return false; }
  virtual void draw(bool full) = 0;      // content area only
  virtual void periodic() {}             // about 30 times per second
  virtual UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) = 0;
  virtual void touch(const UseqTouch& t) { (void)t; }
  // on-screen keyboard (KEYS button top right): -1 = this view has none,
  // 0 = hidden, 1 = shown; toggleKeyboard() shows / hides it
  virtual int8_t keyboardState() const { return -1; }
  virtual void toggleKeyboard() {}
  // OLEDs / LED ring (see UseqHwInfo): false = the shell's default text
  // (the tab, the selected track ...)
  virtual bool hwInfo(UseqHwInfo& h);         // (unified_seq_ui.cpp, in flash)
  void invalidate() { dirty = true; }
  bool dirty = true;
};

// Services of the shell
void useq_ui_message(const char* msg);         // short message in the status bar (2 s)
// Start the song at a row. With REC armed and no chain on the selected SONG
// track in that row, a pattern + chain is created first (the length of the
// row's other patterns, else the track's PATTERN LENGTH); a LIVE track gets
// its live pattern. False if not started.
bool useq_ui_start_song(uint8_t row);
// before jumping to an instrument page from LIVE (as the Live Sequencer):
// the MIDI input stays with the selected track while that page is open
void useq_ui_keep_input_while_away();
// MIDI input of any channel goes to the selected track (as the Live
// Sequencer) only in LIVE TRK / MTX / KEYS, while REC is armed (recording,
// step entry) and on an instrument page opened from LIVE; elsewhere MIDI
// takes the normal firmware routing by channel
bool useq_ui_omni_input();
bool useq_live_routes_input();                 // unified_seq_ui_live.cpp
void useq_ui_goto_tab(uint8_t tab);
void useq_ui_full_redraw();
bool useq_ui_content_focused();

enum UseqTab : uint8_t {
  USEQ_TAB_SONG = 0, USEQ_TAB_CHAIN, USEQ_TAB_PATT, USEQ_TAB_LIVE,
  USEQ_TAB_TRACK, USEQ_TAB_MORE, USEQ_TAB_COUNT
};
UseqView* useq_view_for_tab(uint8_t tab);     // unified_seq_ui.cpp
UseqView* useq_patt_view();                   // unified_seq_ui_patt.cpp
UseqView* useq_song_view();                   // unified_seq_ui_song.cpp
UseqView* useq_chain_view();                  // unified_seq_ui_song.cpp
UseqView* useq_live_view();                   // unified_seq_ui_live.cpp
UseqView* useq_track_view();                  // unified_seq_ui_views.cpp
UseqView* useq_more_view();                   // unified_seq_ui_views.cpp
UseqView* useq_tape_view();                   // unified_seq_ui_tape.cpp: the song track editor
// open the song track editor (PATT tab) on TAPE1-4 (layer 0-3) of the
// selected LIVE track; it closes when the view is left
void useq_open_song_tape(uint8_t layer);
void useq_song_tape_closed();                 // unified_seq_ui.cpp
void useq_tape_editor_set_layer(uint8_t layer);   // unified_seq_ui_tape.cpp
// open the pattern editor on a track's pattern, in the editor that fits its style
void useq_patt_open(uint8_t track, uint8_t pattern);   // unified_seq_ui_patt.cpp
// APC Mini bridge (unified_seq_ui_patt.cpp): cursor step of the tracker,
// layers shown and the layer new notes go to
// a new project (loaded, cleared, demo, restored, imported): the patterns'
// hand-picked preview instruments are forgotten
void    useq_patt_forget_preview();
uint8_t useq_patt_cursor_step();
void    useq_patt_set_cursor_step(uint8_t step);
uint8_t useq_patt_layer_mask();
uint8_t useq_patt_insert_layer();

// ---------------------------------------------------------------------------
//  List view: label / value rows, for settings pages
//    nav:   R turn = row, L turn = change value, R press = edit / action
//    edit:  R turn = value, L turn = value x coarse, R press = done
//    touch: tap row = select, tap again = edit; -  + OK buttons at the bottom
// ---------------------------------------------------------------------------
// An action row with get/set shows a parameter: L / +- change it, press runs.
struct UseqListItem {
  const char* label;
  int16_t(*get)();                            // nullptr for actions
  void     (*set)(int16_t v);
  int16_t  minV, maxV;
  int16_t  coarse;                              // L encoder step in edit mode
  void     (*format)(int16_t v, char* buf);     // optional, 16 chars max
  void     (*action)();                         // for action rows
  bool     confirm;                             // action needs a second press
  bool     (*visible)();                        // optional, hides the row
};

class UseqListView : public UseqView {
public:
  void setTitle(const char* t) { title_ = t; }
  UseqListView(const char* tabLabel, const char* title, const UseqListItem* items, uint8_t count)
    : tabLabel_(tabLabel), title_(title), items_(items), count_(count) {}
  const char* label() const override { return tabLabel_; }
  void enter() override;
  void draw(bool full) override;
  void periodic() override;
  UseqEncResult encoder(const EncoderEvents& r, const EncoderEvents& l) override;
  void touch(const UseqTouch& t) override;
  bool hwInfo(UseqHwInfo& h) override;
  bool backToMenu() override {
    if (global_edit_state) {
      global_edit_state = false;
      confirmItem_ = -1;
      dirty = true;
      return true;
    }
    return false;
  }

protected:
  static constexpr int16_t ROW_H = 15;
  static constexpr int16_t TITLE_H = 13;
  static constexpr int16_t BAR_H = 28;
  static constexpr int16_t VALUE_X = 150;
  uint8_t visibleRows() const;
  // width of the value field (a subclass may keep the right side free)
  virtual int16_t valueWidth() const { return UseqLayout::W - VALUE_X; }
  uint8_t mapVisible(uint8_t visIndex) const;   // visible index -> item index
  uint8_t visibleCount() const;
  uint8_t cursorVisIndex() const;
  void moveCursor(int8_t d);
  void change(int16_t d);
  void press();
  void drawRow(uint8_t visIndex);
  uint16_t glowBg_ = 0;                          // GLOW: the selected value's pulsing background (0 = off)
  void drawBar();
  void valueText(uint8_t item, char* buf);

  const char* tabLabel_;
  const char* title_;
  const UseqListItem* items_;
  uint8_t count_;
  uint8_t cursor_ = 0;            // item index
  uint8_t scroll_ = 0;            // first visible (visible index)
  int8_t  confirmItem_ = -1;
  uint32_t confirmUntil_ = 0;
  static constexpr uint8_t MAX_ITEMS = 48;
  int16_t lastValues_[MAX_ITEMS];
  uint8_t lastVisCount_ = 0;
  // what is on screen: 2 fields per row slot, then hint, -, +
  static constexpr uint16_t CK_ROWS = 32, CK_N = CK_ROWS + 6;
  UseqDrawCache cache_{ CK_N };              // keys in PSRAM
};
