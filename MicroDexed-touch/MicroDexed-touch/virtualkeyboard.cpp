#include "virtualkeyboard.h"
#include "touchbutton.h"
#include "UI.h"
#include "sequencer.h"

#include "touch.h"
#include "LCDMenuLib2.h"
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif
#include "drums.h"

extern void checkWebRemote();

static constexpr float KEY_HEIGHT_WHITE = 74;
// static constexpr float KEY_LABEL_OFFSET = 9;
// static constexpr float KEY_HEIGHT_BLACK = 34;

extern LCDMenuLib2 LCDML;

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

extern ts_t ts;
extern sequencer_t seq;
extern uint8_t selected_instance_id; // dexed
extern uint8_t drum_midi_channel;
#include "synth_drums/synth_drums_glue.h"   // synth_drums_midi_channel
#include "synth_drums/synth_drums.h"        // AudioSynthDrums (the pads show the kit)
void UI_func_synth_drums(uint8_t param);

// the pitched sample players (their notes pick and pitch a sample)
static inline bool vk_pitched_sample(uint8_t ins)
{
  return ins >= VK_PS_1 && ins <= VK_PS_3;
}

// instruments the keyboard shows as a grid of pads (not as piano keys)
static inline bool vk_pad_instrument(uint8_t ins)
{

  if (ins == VK_SYNTHDRUMS) return true;
  return ins == VK_DRUMS;
}

#include "engines.h"
extern config_t configuration;
extern microsynth_t microsynth[NUM_MICROSYNTH];
extern braids_t braids_osc;
extern uint8_t microsynth_selected_instance;
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
extern trio_t   trio_osc[NUM_TRIO_INST];
extern analog_t analog_osc[NUM_ANALOG_INST];
extern int numTouchPoints;
extern void set_sample_pitch(uint8_t sample, float playbackspeed);
extern float get_sample_p_offset(uint8_t sample);
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern bool useq_midi_input(uint8_t channel, uint8_t type, uint8_t d1, uint8_t d2);
extern bool useq_input_keyboard_override();
extern bool useq_input_arranger_note(uint8_t note, uint8_t vel, bool on);

// ---------------------------------------------------------------------------
//  Notes of the virtual keyboard
//
//  The sequencer gets them first, like notes of a MIDI keyboard: on its page
//  (or while REC is armed) they play and record the selected track, and its
//  Chord / Song Arranger zones take theirs. Everything else plays exactly the
//  keyboard's instrument through its virtual device (MidiInstrument), so other
//  instruments on the same MIDI channel stay silent and an instrument set to
//  channel OFF is still playable here.
// ---------------------------------------------------------------------------
FLASHMEM static uint8_t vk_instrument_of(uint8_t vk)
{
  switch (vk) {
  case VK_DEXED0:      return MIDI_INST_DEXED + 0;
  case VK_DEXED1:      return MIDI_INST_DEXED + 1;
  case VK_DEXED2:      return NUM_DEXED > 2 ? MIDI_INST_DEXED + 2 : MIDI_INST_NONE;
  case VK_DEXED3:      return NUM_DEXED > 3 ? MIDI_INST_DEXED + 3 : MIDI_INST_NONE;
  case VK_MICROSYNTH0: return MIDI_INST_MSYNTH + 0;
  case VK_MICROSYNTH1: return MIDI_INST_MSYNTH + 1;
  case VK_EPIANO:      return MIDI_INST_EPIANO;
  case VK_TRIO:        return MIDI_INST_TRIO;
  case VK_TRIO2:       return MIDI_INST_TRIO2;
  case VK_ANALOG:      return MIDI_INST_ANALOG;
  case VK_ANALOG2:     return MIDI_INST_ANALOG2;
  case VK_DRUMS:       return MIDI_INST_DRUMS;
  case VK_BRAIDS:      return MIDI_INST_BRAIDS;
  case VK_GRANULAR:    return MIDI_INST_GRANULAR;
  case VK_CV1:         return MIDI_INST_CV;
  case VK_SYNTHDRUMS:  return MIDI_INST_SYNTH_DRUMS;
  default:             return MIDI_INST_DRUMS;    // VK_PS_1..3: pitched samples
  }
}

FLASHMEM static uint8_t vk_instrument(void)
{
  return vk_instrument_of(ts.virtual_keyboard_instrument);
}

// an engine left out of the setup (engines.h): not offered
FLASHMEM static bool vk_left_out(uint8_t vk)
{
  const int8_t engine = engine_by_midi_inst(vk_instrument_of(vk));
  return engine >= 0 && !engine_enabled(engine);
}

// where a held key went: the sequencer or the instrument (its note-off follows)
static uint32_t vk_via_seq[4] = { 0, 0, 0, 0 };
static uint8_t  vk_device[128];

FLASHMEM void vk_note_on(uint8_t note, uint8_t vel)
{
  const uint8_t ch = ts.virtual_keyboard_midi_channel;
  const uint32_t bit = 1UL << (note & 31);
  // LIVE tab, the user picked another instrument on the keyboard: only the
  // arranger zones go to the sequencer, the rest plays that instrument
  const bool toSeq = useq_input_keyboard_override()
    ? useq_input_arranger_note(note, vel, true)
    : (note < 128 && useq_midi_input(ch, 0x90, note, vel));
  if (note < 128 && toSeq) {
    vk_via_seq[note >> 5] |= bit;
    return;
  }
  const uint8_t ins = vk_instrument();
  const uint8_t dev = (ins != MIDI_INST_NONE) ? MIDI_DEVICE_INSTRUMENT(ins) : 0;
  if (note < 128) { vk_via_seq[note >> 5] &= ~bit; vk_device[note] = dev; }
  handleNoteOn(ch, note, vel, dev);
  // a drum played selects it on the drums page (as MIDI input does)
  if (ins == MIDI_INST_DRUMS && note < 128 &&
      LCDML.FUNC_getID() != LCDML.OTHER_getIDFromFunction(UI_func_custom_mappings))
    selectSample(midiNoteToSampleNote(note));
}

FLASHMEM void vk_note_off(uint8_t note)
{
  const uint8_t ch = ts.virtual_keyboard_midi_channel;
  if (note < 128 && (vk_via_seq[note >> 5] >> (note & 31)) & 1) {
    vk_via_seq[note >> 5] &= ~(1UL << (note & 31));
    if (!useq_midi_input(ch, 0x80, note, 0))
      useq_input_arranger_note(note, 0, false);   // a zone note while the keyboard plays its own instrument
    return;
  }
  uint8_t dev = (note < 128) ? vk_device[note] : 0;
  if (dev == 0) {
    const uint8_t ins = vk_instrument();
    dev = (ins != MIDI_INST_NONE) ? MIDI_DEVICE_INSTRUMENT(ins) : 0;
  }
  handleNoteOff(ch, note, 0, dev);
}

void printDrumPad(uint8_t padIndex, TouchButton::Color color);
void virtual_keyboard_print_current_instrument(bool drawName = true);
void print_drumpads();
void touch_check_all_keyboard_buttons();
void print_octave_label(void);

bool dark_keyboard;

// Maximum white keys for the largest view (mode 2)
static constexpr uint8_t MAX_WHITE_KEYS = 20;

// Semitone offsets from the base octave for each white key (C=0, D=2, …).
// Only the first N (10/15/20) are used depending on the mode.
static constexpr uint8_t whiteKeyOffsets[MAX_WHITE_KEYS] = {
    0, 2, 4, 5, 7, 9, 11,      // C … B  (octave 0)
    12,14,16,17,19,21,23,     // C … B  (octave +1)
    24,26,28,29,31,33         // C … A  (octave +2, enough for 20 keys)
};

struct KeyboardParams {
  uint8_t  numWhite;
  float    whiteWidth;
  float    whiteSpacing;
  float    blackWidth;
  float    blackHeight;           // absolute height of black keys
};

static const KeyboardParams keyParams[3] = {
  // mode 0 – original 10 keys (unchanged)
  {10, 30.0f, 2.0f, 22.0f, 34.0f},
  // mode 1 – 15 keys (unchanged)
  {15, 19.0f, 2.0f, 13.0f, 34.0f},
  // mode 2 – 20 keys, now exactly fits the display width
  {20, 14.0f, 2.0f, 10.0f, 34.0f}
};

struct KeyboardLayout {
  uint8_t  numWhite;
  float    whiteX[MAX_WHITE_KEYS];
  float    whiteW;
  uint8_t  whiteNote[MAX_WHITE_KEYS];   // semitone offset from base octave
  uint8_t  numBlack;
  float    blackX[MAX_WHITE_KEYS - 1];
  uint8_t  blackNote[MAX_WHITE_KEYS - 1];
  float    blackW;
  float    blackH;
};

FLASHMEM static void calculateKeyboardLayout(KeyboardLayout& layout) {
  uint8_t mode = ts.virtual_keyboard_view_mode;
  const KeyboardParams& p = keyParams[mode];
  layout.numWhite = p.numWhite;

  // Convert widths / spacing to exact pixels
  int whiteW = (int)(p.whiteWidth + 0.5f);
  int spacing = (int)(p.whiteSpacing + 0.5f);
  layout.whiteW = (float)whiteW;          // still a float for touch detection
  layout.blackW = p.blackWidth;
  layout.blackH = p.blackHeight;

  // Total required width
  int total = p.numWhite * whiteW + (p.numWhite - 1) * spacing;
  // Centre on the display
  int x = (DISPLAY_WIDTH - total) / 2;
  if (x < 0) x = 0;

  for (uint8_t i = 0; i < p.numWhite; i++) {
    layout.whiteX[i] = (float)x;
    layout.whiteNote[i] = whiteKeyOffsets[i];
    x += whiteW + spacing;                 // identical gap everywhere
  }

  // ---- Black keys (centres remain fine) ----
  layout.numBlack = 0;
  for (uint8_t i = 0; i < p.numWhite - 1; i++) {
    if (layout.whiteNote[i + 1] - layout.whiteNote[i] == 2) {
      float left = layout.whiteX[i] + layout.whiteW;
      float right = layout.whiteX[i + 1];
      float center = (left + right) * 0.5f;
      layout.blackX[layout.numBlack] = center - layout.blackW * 0.5f;
      layout.blackNote[layout.numBlack] = layout.whiteNote[i] + 1;
      layout.numBlack++;
    }
  }
}

FLASHMEM void draw_keyboard_control_buttons(void)
{
  const uint8_t col1 = 2;   // Dark/Bright
  const uint8_t col2 = 3;   // Keyb.Size

  int btnX1 = GRID.X[col1];
  int btnX2 = GRID.X[col2];
  int btnY = GRID.Y[3];
  int btnW = TouchButton::BUTTON_SIZE_X;
  int btnH = TouchButton::BUTTON_SIZE_Y;

  int halfH = btnH / 2;
  int yFill = btnY + halfH;                 // only the lower half is filled

  uint16_t fillColor = GREY3;
  uint16_t textColor = GREY1;

  // ── Left button: Dark / Bright ──────────────────────────────
  checkWebRemote();
  display.fillRect(btnX1, yFill, btnW, halfH, fillColor);
  display.console = false;

  display.setTextSize(1);
  display.setTextColor(textColor, fillColor);

  const char* toggleLabel = dark_keyboard ? "BRIGHT" : "DARK";
  int textW = strlen(toggleLabel) * CHAR_width_small;
  int textX = btnX1 + (btnW - textW) / 2;
  int textY = yFill + halfH / 2 - 4;

  display.setCursor(textX, textY);
  display.print(toggleLabel);
  display.setTextSize(2);

  // ── Right button: Keysize ───────────────────────────────────
  checkWebRemote();
  display.fillRect(btnX2, yFill, btnW, halfH, fillColor);
  display.console = false;

  display.setTextSize(1);
  display.setTextColor(textColor, fillColor);

  const char* sizeLabel = "KEYSIZE";
  textW = strlen(sizeLabel) * CHAR_width_small;
  textX = btnX2 + (btnW - textW) / 2;
  textY = yFill + halfH / 2 - 4;

  display.setCursor(textX, textY);
  display.print(sizeLabel);

print_octave_label();
}


FLASHMEM void print_octave_label(void)
{  
  // Position right of the instrument name, same line
  const int x = 32 * CHAR_width_small + 3;
  const int y = 16 * CHAR_height_small + 4;          // line 16

  display.setTextSize(1);                        // small font
  display.setTextColor(dark_keyboard ? GREY2 : COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(x, y);
  display.printf(F("OC%d"), ts.virtual_keyboard_octave - 1);   // same naming as getNoteName(): MIDI 60 = C4

}

FLASHMEM void print_octaves_on_keyboard()
{
  if (ts.current_virtual_keyboard_display_mode == 0) {
    KeyboardLayout layout;
    calculateKeyboardLayout(layout);

    for (uint8_t i = 0; i < layout.numWhite; i++) {
      if (layout.whiteNote[i] % 12 == 0) {
        if (ts.virtual_keyboard_state_white & (1 << i))
          display.setTextColor(COLOR_SYSTEXT, RED);
        else
          display.setTextColor(COLOR_BACKGROUND, dark_keyboard ? GREY3 : COLOR_SYSTEXT);

        constexpr int labelWidth = 2 * CHAR_width_small;
        int labelX = layout.whiteX[i] + (layout.whiteW - labelWidth) / 2;
        display.setCursor(labelX, VIRT_KEYB_YPOS + 57.75);
        display.print("C");
        // played note = octave*12 + offset; name it like getNoteName() (MIDI 60 = C4)
        int8_t octave = (int8_t)ts.virtual_keyboard_octave - 1 + layout.whiteNote[i] / 12;
        display.print(octave);
      }
    }
  }
}

FLASHMEM void drawVirtualKeyboard(uint8_t drawFlags)
{
  if (ts.virtual_keyboard_instrument == VK_LIVESEQUENCER) {
    ts.virtual_keyboard_instrument = VK_DEXED0;   // the Live Sequencer is gone
    drawFlags &= ~VK_DRAW_INSTRUMENT_BUTTONS;
  }
  else {
    ts.current_virtual_keyboard_display_mode = vk_pad_instrument(ts.virtual_keyboard_instrument) ? 1 : 0;
  }
  const bool modeChanged = ts.current_virtual_keyboard_display_mode != ts.previous_virtual_keyboard_display_mode;
  if (modeChanged) {
    checkWebRemote();
    display.fillRect(0, GRID.Y[4], DISPLAY_WIDTH, DISPLAY_HEIGHT - GRID.Y[4], COLOR_BACKGROUND);
    drawFlags |= VK_DRAW_KEYS | VK_DRAW_OCTAVE;
  }
  ts.previous_virtual_keyboard_display_mode = ts.current_virtual_keyboard_display_mode;

  if (drawFlags & VK_DRAW_OCTAVE_BUTTONS) {
    TouchButton::drawButton(GRID.X[0], GRID.Y[3], "OCTAVE", "-", TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "OCTAVE", "+", TouchButton::BUTTON_NORMAL);
  }

  if (drawFlags & VK_DRAW_INSTRUMENT_BUTTONS) {
    TouchButton::drawButton(GRID.X[1], GRID.Y[3], "INSTR.", "-", TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[4], GRID.Y[3], "INSTR.", "+", TouchButton::BUTTON_NORMAL);
  }

  // Instrument name (line 16) and octave label
  if (drawFlags & VK_DRAW_INSTRUMENT_NAME) {
    virtual_keyboard_print_current_instrument(true);
   // print_octave_label();
  }

  display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
  display.setTextSize(1);

  if (drawFlags & VK_DRAW_KEYS) {
    switch (ts.current_virtual_keyboard_display_mode) {
    case 0:
    {
      checkWebRemote();
      display.fillRect(0, VIRT_KEYB_YPOS, DISPLAY_WIDTH, KEY_HEIGHT_WHITE, COLOR_BACKGROUND);
      display.console = false;

      KeyboardLayout layout;
      calculateKeyboardLayout(layout);

      // White keys
      for (uint8_t i = 0; i < layout.numWhite; i++) {
        checkWebRemote();
        display.fillRect(layout.whiteX[i], VIRT_KEYB_YPOS,
          layout.whiteW, KEY_HEIGHT_WHITE,
          dark_keyboard ? GREY3 : COLOR_SYSTEXT);
        display.console = false;
      }

      // Black keys
      for (uint8_t b = 0; b < layout.numBlack; b++) {
        checkWebRemote();
        display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
          layout.blackW, layout.blackH, COLOR_BACKGROUND);
        display.console = false;
      }
    }
    break;
    case 1:
      print_drumpads();
      break;
    }
    draw_keyboard_control_buttons();
  }



  // Octave labels on white keys (C notes)
  if (drawFlags & VK_DRAW_OCTAVE) {
    print_octaves_on_keyboard();
   // print_octave_label();
  }
  display.console = false;
}

static FLASHMEM void virtual_keyboard_key_off_white_layout(uint8_t idx, uint8_t note, KeyboardLayout& layout) {
  vk_note_off(note);
}

FLASHMEM void virtual_keyboard_key_off_black_layout(uint8_t idx, uint8_t note, KeyboardLayout& layout) {
  vk_note_off(note);
}

FLASHMEM void touch_button_oct_up()
{
  if (++ts.virtual_keyboard_octave > 8) {
    ts.virtual_keyboard_octave = 8;
  }
  if (ts.current_virtual_keyboard_display_mode == 1) {
    drawVirtualKeyboard(VK_DRAW_OCTAVE | VK_DRAW_KEYS);
  }
  else {
    drawVirtualKeyboard(VK_DRAW_OCTAVE);
  }
   print_octave_label();
}

FLASHMEM void touch_button_oct_down()
{
  if (--ts.virtual_keyboard_octave == 0) {
    ts.virtual_keyboard_octave = 1;
  }
  if (ts.current_virtual_keyboard_display_mode == 1) {
    drawVirtualKeyboard(VK_DRAW_OCTAVE | VK_DRAW_KEYS);
  }
  else {
    drawVirtualKeyboard(VK_DRAW_OCTAVE);
  }
   print_octave_label();
}

// The instruments of the INST - / INST + buttons (the VK_* numbers themselves
// cannot change: they are used in arithmetic and saved). They step in the
// mixer's order (vk_sorted()); this list breaks ties (the pitched samples
// after the drums they play on) and places instruments without an engine.
static const uint8_t vk_order[] PROGMEM = {
  VK_DEXED0, VK_DEXED1, VK_DEXED2, VK_DEXED3, VK_EPIANO,
  VK_MICROSYNTH0, VK_MICROSYNTH1, VK_BRAIDS,
  VK_TRIO, VK_TRIO2, VK_ANALOG, VK_ANALOG2, VK_GRANULAR,
  VK_DRUMS, VK_SYNTHDRUMS, VK_PS_1, VK_PS_2, VK_PS_3, VK_CV1
};
static constexpr uint8_t VK_ORDER_N = sizeof(vk_order) / sizeof(vk_order[0]);

// an instrument this build has (no DEXED 3/4 with 2 instances, GRANULAR only
// if compiled) and the setup (engines.h: left-out engines skipped, the order kept)
FLASHMEM static bool vk_available(uint8_t ins)
{
  if ((ins == VK_DEXED2 || ins == VK_DEXED3) && NUM_DEXED <= 2) return false;
#if !defined(GRANULAR)
  if (ins == VK_GRANULAR) return false;
#endif
  return !vk_left_out(ins);
}

// the instruments in the mixer's order (engines.h engine_channel_group(),
// then the engine table's order); without an engine (none in the table): last
FLASHMEM static uint16_t vk_sort_key(uint8_t ins)
{
  const int8_t engine = engine_by_midi_inst(vk_instrument_of(ins));
  if (engine < 0)
    return 0xffff;
  return (uint16_t)(engine_channel_group(engine) << 8) | (uint8_t)engine;
}

FLASHMEM static void vk_sorted(uint8_t order[VK_ORDER_N])
{
  uint16_t key[VK_ORDER_N];
  for (uint8_t i = 0; i < VK_ORDER_N; i++) {
    const uint8_t ins = vk_order[i];
    const uint16_t k = vk_sort_key(ins);
    uint8_t j = i;
    for (; j > 0 && key[j - 1] > k; j--) {   // insertion: stable, vk_order breaks ties
      order[j] = order[j - 1];
      key[j] = key[j - 1];
    }
    order[j] = ins;
    key[j] = k;
  }
}

FLASHMEM static void vk_step_instrument(int8_t dir)
{
  uint8_t order[VK_ORDER_N];
  vk_sorted(order);
  int8_t pos = -1;
  for (uint8_t i = 0; i < VK_ORDER_N; i++)
    if (order[i] == ts.virtual_keyboard_instrument) { pos = (int8_t)i; break; }
  if (pos < 0) pos = 0;
  for (int8_t p = pos + dir; p >= 0 && p < (int8_t)VK_ORDER_N; p += dir) {
    if (vk_available(order[p])) {
      ts.virtual_keyboard_instrument = order[p];
      break;
    }
  }
  if (ts.virtual_keyboard_instrument == VK_DRUMS && ts.virtual_keyboard_octave > 6) {
    ts.virtual_keyboard_octave = 6;
  }
  drawVirtualKeyboard(VK_DRAW_INSTRUMENT_NAME);
}

// test aid ("engines vk"): the instruments INST - / INST + step through, in
// their order (the engine's short name; PS1..PS3 the pitched samples, CV
// the CV output)
FLASHMEM void vk_order_command(char* reply, size_t size)
{
  uint8_t order[VK_ORDER_N];
  vk_sorted(order);
  size_t n = snprintf_P(reply, size, PSTR("order="));
  for (uint8_t i = 0; i < VK_ORDER_N && n < size; i++) {
    const uint8_t ins = order[i];
    if (!vk_available(ins))
      continue;
    const int8_t engine = engine_by_midi_inst(vk_instrument_of(ins));
    const char* sep = reply[n - 1] == '=' ? "" : ",";
    if (ins >= VK_PS_1 && ins <= VK_PS_3)
      n += snprintf_P(reply + n, size - n, PSTR("%sPS%u"), sep, ins - VK_PS_1 + 1);
    else if (engine >= 0)
      n += snprintf_P(reply + n, size - n, PSTR("%s%s"), sep, engine_get(engine)->short_name);
    else
      n += snprintf_P(reply + n, size - n, PSTR("%s%s"), sep, ins == VK_CV1 ? "CV" : "?");
  }
}

FLASHMEM void touch_button_inst_up()
{
  vk_step_instrument(1);
}

FLASHMEM void touch_button_inst_down()
{
  vk_step_instrument(-1);
}

FLASHMEM void touch_check_all_keyboard_buttons()
{
  // octave buttons
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[3])) {
    touch_button_oct_down();
  }
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[3])) {
    touch_button_oct_up();
  }

  // Dark/bright toggle
  if (TouchButton::isPressed(GRID.X[2], GRID.Y[3])) {
    dark_keyboard = !dark_keyboard;
    drawVirtualKeyboard(VK_DRAW_KEYS | VK_DRAW_OCTAVE);
  }

  // Keyboard size toggle
  if (TouchButton::isPressed(GRID.X[3], GRID.Y[3])) {
    ts.virtual_keyboard_view_mode = (ts.virtual_keyboard_view_mode + 1) % 3;
    drawVirtualKeyboard(VK_DRAW_KEYS | VK_DRAW_OCTAVE);
  }

  // instrument buttons (disabled for livesequencer)
  if (ts.virtual_keyboard_instrument != 0) {
    if (TouchButton::isPressed(GRID.X[1], GRID.Y[3])) {
      touch_button_inst_down();
    }
    if (TouchButton::isPressed(GRID.X[4], GRID.Y[3])) {
      touch_button_inst_up();
    }
  }
}

#ifdef GRANULAR
#include "granular.h"
extern granular_params_t granular_params;
#endif

FLASHMEM void virtual_keyboard_print_current_instrument(bool drawName)
{
  // Update MIDI channel assignment (always runs): the instrument's channel,
  // from the engine table (not in this build: unchanged)
  switch (ts.virtual_keyboard_instrument) {
  case VK_LIVESEQUENCER:
    ts.virtual_keyboard_midi_channel = 20;
    break;
  case VK_CV1:
    ts.virtual_keyboard_midi_channel = configuration.sys.cv_midi_channel;
    break;
  default: { // an engine (the pitched samples, >9: the drums)
    const int8_t engine = engine_by_midi_inst(vk_instrument());
    if (engine >= 0)
      ts.virtual_keyboard_midi_channel = engine_channel(engine);
    break;
  }
  }

  if (drawName) {
    display.setTextColor(dark_keyboard ? GREY2 : COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setTextSize(2);
    // Now at line 16 instead of 18
    display.setCursor(18 * CHAR_width_small, 16 * CHAR_height_small);

    switch (ts.virtual_keyboard_instrument) {
    case VK_LIVESEQUENCER:
      display.print(F("LIVESEQ"));
      break;
    case VK_GRANULAR:
      display.print(F("GRANULE"));
      break;
    case VK_CV1:
      display.print(F("CV1 OUT"));
      break;
    case VK_SYNTHDRUMS:
      display.print(F("SYNTHDR"));
      break;
    case VK_DEXED0:
      display.print(F("DEXED1 "));
      break;
    case VK_DEXED1:
      display.print(F("DEXED2 "));
      break;
    case VK_DEXED2:
      display.print(F("DEXED3 "));
      break;
    case VK_DEXED3:
      display.print(F("DEXED4 "));
      break;
    case VK_MICROSYNTH0:
      display.print(F("MSYNTH1"));
      break;
    case VK_MICROSYNTH1:
      display.print(F("MSYNTH2"));
      break;
    case VK_EPIANO:
      display.print(F("EPIANO "));
      break;
    case VK_TRIO:
      display.print(F("TRIO 1 "));
      break;
    case VK_TRIO2:
      display.print(F("TRIO 2 "));
      break;
    case VK_ANALOG:
      display.print(F("ANALOG1"));
      break;
    case VK_ANALOG2:
      display.print(F("ANALOG2"));
      break;
    case VK_DRUMS:
      display.print(F("DRUMS  "));
      break;
    case VK_BRAIDS:
      display.print(F("BRAIDS "));
      break;
   default: // > 11 -> PS_1, PS_2, PS_3
  show_no_grid(16 * CHAR_height_small, 18 * CHAR_width_small, 7,
    get_drum_name_from_note(ts.virtual_keyboard_instrument - 10 + 210));
  break;
    }
  }
}

FLASHMEM void printDrumPad(uint8_t padIndex, TouchButton::Color color) {
  static constexpr uint8_t LINECHARS = 6;
  static constexpr uint8_t offset = 18;
  std::string line1;
  std::string line2;

  if (ts.virtual_keyboard_instrument == VK_SYNTHDRUMS) {
    // one pad per key of the kit: the sample's name (sample models) or the model's name
    if (padIndex < AudioSynthDrums::kKeys) {
      AudioSynthDrums& d = synth_drums();
      const uint8_t m = d.model(padIndex);
      const char* name = (AudioSynthDrums::sampleKnob(m) >= 0 && d.sampleName(padIndex)[0])
        ? d.sampleName(padIndex) : AudioSynthDrums::modelName(m);
      char b[2 * LINECHARS + 1];
      snprintf(b, sizeof(b), "%-12.12s", name);
      for (char* c = b; *c; c++)                    // all labels upper case, as everywhere on the keyboard
        if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
      line1 = std::string(&b[0], LINECHARS);
      line2 = std::string(&b[LINECHARS], LINECHARS);
    }
    TouchButton::drawButton(GRID.X[padIndex % 6], GRID.Y[4 + (padIndex / 6)], line1, line2, color);
    return;
  }

  const int16_t sampleIndex = padIndex + ts.virtual_keyboard_octave * 12 - offset;
  if (sampleIndex >= 0 && sampleIndex < NUM_DRUMSET_CONFIG) {
    line1 = std::string(&drum_config[sampleIndex].name[0], LINECHARS);
    line2 = std::string(&drum_config[sampleIndex].name[LINECHARS], LINECHARS);
  }
  TouchButton::drawButton(GRID.X[padIndex % 6], GRID.Y[4 + (padIndex / 6)], line1, line2, color);
}

FLASHMEM void print_drumpads() {
  TouchButton::Color padColor = dark_keyboard ? TouchButton::BUTTON_NORMAL : TouchButton::BUTTON_ACTIVE;
  for (uint8_t x = 0; x < 12; x++) {
    printDrumPad(x, padColor);
  }
}

FLASHMEM void clear_inst_header()
{
  checkWebRemote();
  display.fillRect(18 * CHAR_width_small - 1, 16 * CHAR_height_small - 1,
    18 * CHAR_width_small - 2, 4 * CHAR_height_small + 3,
    COLOR_BACKGROUND);
  display.console = false;
}
FLASHMEM void handleTouchVirtualKeyboard()
{

  touch_check_all_keyboard_buttons();

  bool isPressed = numTouchPoints > 0;

  // Redraw the keyboard if the help overlay has expired
  // (also removed – no help overlay anymore)

  if (ts.current_virtual_keyboard_display_mode == 0)
  {
    KeyboardLayout layout;
    calculateKeyboardLayout(layout);

    display.setTextColor(COLOR_SYSTEXT);
    display.setTextSize(1);

    // ---- White keys ----
    bool isWithinWhiteY = ts.p.y > VIRT_KEYB_YPOS + 36;   // original lower‑half threshold
    for (uint8_t i = 0; i < layout.numWhite; i++) {
      bool isWithinKey = isPressed && ts.p.x > layout.whiteX[i]
        && ts.p.x < (layout.whiteX[i] + layout.whiteW) && isWithinWhiteY;
      bool isKeyPress = (ts.virtual_keyboard_state_white & (1 << i)) == 0 && isWithinKey;
      bool isKeyRelease = (ts.virtual_keyboard_state_white & (1 << i)) != 0 && !isWithinKey;

      if (isKeyPress) {
        ts.virtual_keyboard_state_white |= (1 << i);
        uint8_t note = ts.virtual_keyboard_octave * 12 + layout.whiteNote[i];

        // -------- EXACT instrument logic from original code --------
        if (vk_pitched_sample(ts.virtual_keyboard_instrument)) {
          set_sample_pitch(ts.virtual_keyboard_instrument - 10,
            (float)pow(2, (note - 72) / 12.00) * get_sample_p_offset(ts.virtual_keyboard_instrument - 10));
          vk_note_on(210 + ts.virtual_keyboard_instrument - 10, 100);
        }
        else if (ts.virtual_keyboard_instrument == VK_CV1) {
          vk_note_on(note + 12, 120);
        }
        else {
          vk_note_on(note, 120);
        }

        // Draw full white key red
        checkWebRemote();
        display.fillRect(layout.whiteX[i], VIRT_KEYB_YPOS,
          layout.whiteW, KEY_HEIGHT_WHITE, RED);

        // Restore overlapping black keys **using rectangle intersection**
        float whiteLeft = layout.whiteX[i];
        float whiteRight = whiteLeft + layout.whiteW;
        for (uint8_t b = 0; b < layout.numBlack; b++) {
          float blackLeft = layout.blackX[b];
          float blackRight = blackLeft + layout.blackW;
          if (blackLeft < whiteRight && blackRight > whiteLeft) {
            if (ts.virtual_keyboard_state_black & (1 << b)) {
              display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
                layout.blackW, layout.blackH, RED);
            }
            else {
              display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
                layout.blackW, layout.blackH, COLOR_BACKGROUND);
            }
          }
        }
        display.console = false;
      }
      else if (isKeyRelease) {
        ts.virtual_keyboard_state_white &= ~(1 << i);
        checkWebRemote();
        display.fillRect(layout.whiteX[i], VIRT_KEYB_YPOS,
          layout.whiteW, KEY_HEIGHT_WHITE,
          dark_keyboard ? GREY3 : COLOR_SYSTEXT);

        // Restore overlapping black keys (same rectangle intersection)
        float whiteLeft = layout.whiteX[i];
        float whiteRight = whiteLeft + layout.whiteW;
        for (uint8_t b = 0; b < layout.numBlack; b++) {
          float blackLeft = layout.blackX[b];
          float blackRight = blackLeft + layout.blackW;
          if (blackLeft < whiteRight && blackRight > whiteLeft) {
            if (ts.virtual_keyboard_state_black & (1 << b)) {
              display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
                layout.blackW, layout.blackH, RED);
            }
            else {
              display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
                layout.blackW, layout.blackH, COLOR_BACKGROUND);
            }
          }
        }
        display.console = false;
        virtual_keyboard_key_off_white_layout(i, ts.virtual_keyboard_octave * 12 + layout.whiteNote[i], layout);
      }
      if (isKeyPress || isKeyRelease) {
        drawVirtualKeyboard(VK_DRAW_OCTAVE);
      }
    }

    // ---- Black keys ----
    bool isWithinBlackY = ts.p.y > VIRT_KEYB_YPOS && ts.p.y < VIRT_KEYB_YPOS + 34;
    for (uint8_t b = 0; b < layout.numBlack; b++) {
      bool isWithinKey = isPressed && ts.p.x > layout.blackX[b]
        && ts.p.x < (layout.blackX[b] + layout.blackW) && isWithinBlackY;
      bool isKeyPress = (ts.virtual_keyboard_state_black & (1 << b)) == 0 && isWithinKey;
      bool isKeyRelease = (ts.virtual_keyboard_state_black & (1 << b)) != 0 && !isWithinKey;

      if (isKeyPress) {
        ts.virtual_keyboard_state_black |= (1 << b);
        uint8_t note = ts.virtual_keyboard_octave * 12 + layout.blackNote[b];

        // -------- SAME instrument logic --------
        if (vk_pitched_sample(ts.virtual_keyboard_instrument)) {
          set_sample_pitch(ts.virtual_keyboard_instrument - 10,
            (float)pow(2, (note - 72) / 12.00) * get_sample_p_offset(ts.virtual_keyboard_instrument - 10));
          vk_note_on(210 + ts.virtual_keyboard_instrument - 10, 100);
        }
        else if (ts.virtual_keyboard_instrument == VK_CV1) {
          vk_note_on(note + 12, 120);
        }
        else {
          vk_note_on(note, 120);
        }

        checkWebRemote();
        display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
          layout.blackW, layout.blackH, RED);
        display.console = false;
      }
      else if (isKeyRelease) {
        ts.virtual_keyboard_state_black &= ~(1 << b);
        checkWebRemote();
        display.fillRect(layout.blackX[b], VIRT_KEYB_YPOS,
          layout.blackW, layout.blackH, COLOR_BACKGROUND);
        display.console = false;

        virtual_keyboard_key_off_black_layout(b, ts.virtual_keyboard_octave * 12 + layout.blackNote[b], layout);
      }
    }
  }

  else if (ts.current_virtual_keyboard_display_mode == 1) {
    if (vk_pad_instrument(ts.virtual_keyboard_instrument) || ts.virtual_keyboard_instrument == 0) {
      TouchButton::Color normalColor = dark_keyboard ? TouchButton::BUTTON_NORMAL : TouchButton::BUTTON_ACTIVE;

      for (uint8_t x = 0; x < 12; x++) {
        const bool isWithinPad = TouchButton::isInArea(GRID.X[x % 6], GRID.Y[4 + (x / 6)], TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y);
        const bool isPadPress = (ts.virtual_keyboard_state_white & (1 << x)) == 0 && isWithinPad;
        const bool isPadRelease = (ts.virtual_keyboard_state_white & (1 << x)) != 0 && !isWithinPad;
        const uint8_t note = x + ts.virtual_keyboard_octave * 12 - 18;
        // the MIDI note of the pad: a drum table entry, or the note set for the key of the Synth Drums kit
        uint8_t padNote = 0;
        bool padValid = true;

        if (ts.virtual_keyboard_instrument == VK_SYNTHDRUMS) {
          padValid = x < AudioSynthDrums::kKeys;
          if (padValid) padNote = synth_drums().note(x);
        }
        else

          padNote = drum_config[note].midinote;

        if (isPadPress && padValid) {
          printDrumPad(x, TouchButton::BUTTON_HIGHLIGHTED);
          ts.virtual_keyboard_state_white |= (1 << x);
          vk_note_on(padNote, ts.virtual_keyboard_velocity);
        }
        if (isPadRelease) {
          printDrumPad(x, normalColor);
          ts.virtual_keyboard_state_white &= ~(1 << x);
          // Release with velocity 0, like the piano keys. A non-zero velocity
          // here is stored in seq.note_in_velocity and is seen as a second
          // note-on by the MDTracker step recorder (double insert).
          vk_note_off(padNote);
        }
      }
    }
  }

  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.console = false;
}

FLASHMEM static void virtual_keyboard_preselect();
FLASHMEM void virtual_keyboard_smart_preselect_mode()
{
  //tying to auto select mode 
  const uint8_t before = ts.virtual_keyboard_instrument;
  const uint8_t before_mode = ts.current_virtual_keyboard_display_mode;
  virtual_keyboard_preselect();
  if (vk_left_out(ts.virtual_keyboard_instrument)) {   // left out of the setup (engines.h): not chosen
    ts.virtual_keyboard_instrument = before;
    ts.current_virtual_keyboard_display_mode = before_mode;
  }
}

FLASHMEM static void virtual_keyboard_preselect()
{

  if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_voice_select))
  {
    ts.current_virtual_keyboard_display_mode = 0;
    if (seq.cycle_touch_element == 0)
      ts.virtual_keyboard_instrument = selected_instance_id + 1;
  }
  else if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_braids))
  {
    ts.current_virtual_keyboard_display_mode = 0;
    ts.virtual_keyboard_instrument = VK_BRAIDS;
  }

  else if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_synth_drums))
  {
    ts.current_virtual_keyboard_display_mode = 1;
    ts.virtual_keyboard_instrument = VK_SYNTHDRUMS;
  }

  else if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_microsynth))
  {
    ts.current_virtual_keyboard_display_mode = 0;
    ts.virtual_keyboard_instrument = microsynth_selected_instance + 5;
  }
  else if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_cv_page))
{
  ts.current_virtual_keyboard_display_mode = 0;
  ts.virtual_keyboard_instrument = VK_CV1;       // <-- was `= 14`
}

}
