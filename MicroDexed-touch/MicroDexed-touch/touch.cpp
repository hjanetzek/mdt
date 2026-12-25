#include "touch.h"
#include "sequencer.h"
#include "sequencer/unified_sequencer.h"
#include <LCDMenuLib2.h>
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif
#include <Audio.h>
#include "template_mixer.hpp"
#include "UI.h"
#include "touchbutton.h"
#include "virtualkeyboard.h"
#include "noisemaker.h"
#include "screensaver.h"

extern bool global_edit_state;

#if defined OLED_DISPLAYS
char last_right_helptext[21] = "";
char last_left_helptext[21]  = "";   
#endif

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

#ifdef OLED_DISPLAYS
#include <Adafruit_SSD1306.h>
extern Adafruit_SSD1306 oled_display;

#if defined MCP_23017
#include "MCP23017.h"
extern MCP23017 mcp;
#endif

#endif

extern void checkWebRemote();
extern config_t configuration;
extern uint8_t selected_instance_id;
extern LCDMenuLib2 LCDML;
extern bool remote_touched;
extern sequencer_t seq;
extern void handleStop(void);
extern void handleStart(void);

extern uint8_t activeSample;
extern bool generic_full_draw_required;
extern bool mb_solo_low;
extern bool mb_solo_mid;
extern bool mb_solo_upper_mid;
extern bool mb_solo_high;
extern bool multiband_active;
extern bool multiband_confirm;
extern uint8_t generic_active_function;
extern uint8_t generic_temp_select_menu;
extern uint8_t last_menu_depth;

dexed_live_mod_t dexed_live_mod; // dexed quick live modifiers for attack and release
extern int temp_int;

ts_t ts;                         // touch screen
fm_t fm;                         // file manager
bool loop_start_button = false;
bool loop_end_button = false;
bool isButtonTouched = false;

int numTouchPoints = 0; // this must be int, not uint8_t otherwise breaks RA Touch area

extern bool wakeScreenFlag;

#if defined APC
extern void apc_mute_matrix();
#endif

TouchFn currentTouchHandler;
FLASHMEM void registerTouchHandler(TouchFn touchFn) {
  currentTouchHandler = touchFn;
}

FLASHMEM void unregisterTouchHandler(void) {
  currentTouchHandler = 0;
}

TouchFn getCurrentTouchHandler(void) {
  return currentTouchHandler;
}

#ifdef MDT_MULTITOUCH
extern "C" int circle_touch_more(int16_t* xy, int max);
#endif
DMAMEM touch_xy_t touch_more[3];

FLASHMEM uint8_t touch_point_count() {
  return numTouchPoints <= 0 ? 0 : remote_touched ? 1 : min(numTouchPoints, 4);
}

FLASHMEM touch_xy_t touch_point(uint8_t n) {
  if (n) return touch_more[n - 1];
  return { (int16_t)ts.p.x, (int16_t)ts.p.y };
}

FLASHMEM void updateTouchScreen() {
  if (remote_touched) {
    numTouchPoints = 1;
  }
  else {
    numTouchPoints = touch.touched();
    if (numTouchPoints > 0) {
#if defined GENERIC_DISPLAY    
      // Scale from ~0->4000 to tft
      ts.p = touch.getPoint();
      ts.p.x = map(ts.p.x, 205, 3860, 0, TFT_HEIGHT);
      ts.p.y = map(ts.p.y, 310, 3720, 0, TFT_WIDTH);
#ifdef MDT_MULTITOUCH   // a port that knows about more fingers: x, y of the 2nd to 4th one
      numTouchPoints = 1 + circle_touch_more(&touch_more[0].x, 3);
#endif
#endif

#if defined RA_DISPLAY    

      //   TS_Point p = touch.getPoint();

#endif

#ifdef CAPACITIVE_TOUCH_DISPLAY
      // Retrieve a point
      TS_Point p = touch.getPoint();

      switch (configuration.sys.touch_rotation) {
      case 1: //damster capacitive touch rotation (1)
        ts.p.x = p.y;
        ts.p.y = DISPLAY_HEIGHT - p.x;
        break;

      case 0: //positionhigh capacitive touch rotation (0)
      default:// in case configuration.sys.touch_rotation in config-file has stored 2 or 3 from the old screen, better behave like new default for now
        ts.p.x = DISPLAY_WIDTH - p.y;
        ts.p.y = p.x;
        break;
      }
      if (numTouchPoints > 1) {   // the second finger, for the virtual keyboard
        p = touch.getPoint(1);
        const bool r1 = configuration.sys.touch_rotation == 1;
        touch_more[0].x = r1 ? p.y : DISPLAY_WIDTH - p.y;
        touch_more[0].y = r1 ? DISPLAY_HEIGHT - p.x : p.x;
      }
#endif
    }
    else {
      isButtonTouched = false;
    }
  }
  wakeScreenFlag |= (numTouchPoints > 0);
}

// Main function that handles both types
FLASHMEM void helptext_impl(const void* str, uint8_t position, bool is_flash)
{
  display.setTextSize(1);

  // Calculate string length based on type
  uint8_t l;
  if (is_flash) {
    PGM_P p = reinterpret_cast<PGM_P>(str);
    l = 0;
    char c;
    while ((c = pgm_read_byte(p + l)) != 0) {
      l++;
    }
  }
  else {
    l = strlen((const char*)str);
  }

  uint8_t old_len = ts.old_helptext_length[position];
  uint8_t y_pos = DISPLAY_HEIGHT - CHAR_height_small;

  // Clear previous text if new text is shorter (except center)
  if (l < old_len && position != 2) {
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    uint16_t clear_x, clear_width;

    if (position == 0) {
      clear_x = CHAR_width_small * l;
      clear_width = CHAR_width_small * (old_len - l);
    }
    else {
      clear_x = DISPLAY_WIDTH - CHAR_width_small * old_len;
      clear_width = CHAR_width_small * (old_len - l);
    }
    checkWebRemote();
    display.fillRect(clear_x, y_pos, clear_width, CHAR_height_small, COLOR_BACKGROUND);
  }

  // Calculate x position
  uint16_t x_pos = 0;
  switch (position) {
  case 0: x_pos = 0; break;
  case 1: x_pos = DISPLAY_WIDTH - CHAR_width_small * l; break;
  case 2:
    if (l != old_len) {
      checkWebRemote();
      display.fillRect(0, y_pos, DISPLAY_WIDTH, CHAR_height_small, COLOR_BACKGROUND);
    }
    x_pos = (DISPLAY_WIDTH - CHAR_width_small * l) / 2;
    break;
  }

  // Draw the text on the TFT
  display.setCursor(x_pos, y_pos);
  display.setTextColor(COLOR_SYSTEXT, position == 2 ? COLOR_BACKGROUND : DX_DARKCYAN);

  if (is_flash) {
    display.print((const __FlashStringHelper*)str);
  }
  else {
    display.print((const char*)str);
  }

#ifdef OLED_DISPLAYS
  // -----------------------------------------------------------------
  // Skip the OLED redraw when the string on this panel has not changed.
  //
  // Pages call helptext_l()/helptext_r() every loop iteration with the
  // same text. Without this guard each call would clear the shared
  // framebuffer and push it to the OLED, then the other helptext_*()
  // call would do the same for its panel, and the two would ping-pong
  // at loop rate.
  //
  // We compare only the string, NOT the framebuffer ownership: the
  // panel already holds its last drawn content, and a genuine change
  // (or the periodic 1 Hz / 2.5 s refresh) will repaint it if needed.
  // -----------------------------------------------------------------
  char new_text[21];
  if (is_flash) {
    strncpy_P(new_text, (PGM_P)str, sizeof(new_text) - 1);
  }
  else {
    strncpy(new_text, (const char*)str, sizeof(new_text) - 1);
  }
  new_text[sizeof(new_text) - 1] = '\0';

  bool skip_oled = false;
  if (position == 0) {
    skip_oled = (strcmp(new_text, last_left_helptext) == 0);
  }
  else if (position == 1) {
    skip_oled = (strcmp(new_text, last_right_helptext) == 0);
  }

  if (!skip_oled) {
    SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
    switch (position) {

    case 0: {
      // ---------------- LEFT OLED ----------------
      mcp.write1(OLED_CS_L, LOW);
      mcp.write1(OLED_CS_R, HIGH);

      oled_display.clearDisplay();
      oled_display.setCursor(0, 0);
      oled_display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

      if (is_flash) {
        oled_display.print((const __FlashStringHelper*)str);
      }
      else {
        oled_display.print((const char*)str);
      }

      strncpy(last_left_helptext, new_text, sizeof(last_left_helptext) - 1);
      last_left_helptext[sizeof(last_left_helptext) - 1] = '\0';

      oled_display.setCursor(0, 16);
      oled_display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
      if (seq_any_running())
        oled_display.print(F("STOP SEQ. "));
      else
        oled_display.print(F("START SEQ."));
      oled_display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

      oled_draw_bar_row();

      oled_display.display();

      oled_fb_owner = 0;
      break;
    }

    case 1: {
      // ---------------- RIGHT OLED ----------------
      mcp.write1(OLED_CS_R, LOW);
      mcp.write1(OLED_CS_L, HIGH);

      oled_display.clearDisplay();
      oled_display.setCursor(0, 0);
      oled_display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

      if (is_flash) {
        oled_display.print((const __FlashStringHelper*)str);
      }
      else {
        oled_display.print((const char*)str);
      }

      strncpy(last_right_helptext, new_text, sizeof(last_right_helptext) - 1);
      last_right_helptext[sizeof(last_right_helptext) - 1] = '\0';

      oled_display.display();

      oled_fb_owner = 1;
      break;
    }

    default:
      // position == 2 (center) touches only the TFT; nothing on the OLEDs.
      break;
    }

    mcp.write1(OLED_CS_L, HIGH);
    mcp.write1(OLED_CS_R, HIGH);
    SPI.endTransaction();
  }
#endif

  ts.old_helptext_length[position] = l;
}

// RAM string versions
FLASHMEM void helptext_l(const char* str) {
  helptext_impl(str, 0, false);
}

FLASHMEM void helptext_r(const char* str) {
  helptext_impl(str, 1, false);
}

FLASHMEM void helptext_c(const char* str) {
  helptext_impl(str, 2, false);
}

// Flash string versions  
FLASHMEM void helptext_l(const __FlashStringHelper* str) {
  helptext_impl(str, 0, true);
}

FLASHMEM void helptext_r(const __FlashStringHelper* str) {
  helptext_impl(str, 1, true);
}

FLASHMEM void helptext_c(const __FlashStringHelper* str) {
  helptext_impl(str, 2, true);
}

// ---------------------------------------------------------------------------
// OLED-only helptext helper.
//
// Same layout/behaviour as helptext_impl() for the OLEDs, but the TFT is
// left completely untouched. Used by pages that want to keep the main
// screen free of helptext (e.g. MDTracker).
// ---------------------------------------------------------------------------
FLASHMEM void helptext_oled(const char* str, uint8_t position)
{
#ifdef OLED_DISPLAYS
  if (position > 1) return;
  if (!str) str = "";

  char new_text[21];
  strncpy(new_text, str, sizeof(new_text) - 1);
  new_text[sizeof(new_text) - 1] = '\0';

  bool skip_oled = false;
  if (position == 0)      skip_oled = (strcmp(new_text, last_left_helptext)  == 0);
  else if (position == 1) skip_oled = (strcmp(new_text, last_right_helptext) == 0);
  if (skip_oled) return;

  SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));

  if (position == 0) {
    mcp.write1(OLED_CS_L, LOW);
    mcp.write1(OLED_CS_R, HIGH);

    oled_display.clearDisplay();
    oled_display.setCursor(0, 0);
    oled_display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
    oled_display.print(new_text);

    strncpy(last_left_helptext, new_text, sizeof(last_left_helptext) - 1);
    last_left_helptext[sizeof(last_left_helptext) - 1] = '\0';

    oled_display.setCursor(0, 16);
    oled_display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
    if (seq_any_running()) oled_display.print(F("STOP SEQ. "));
    else             oled_display.print(F("START SEQ."));
    oled_display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);

    oled_draw_bar_row();
    oled_display.display();
    oled_fb_owner = 0;
  } else {
    mcp.write1(OLED_CS_R, LOW);
    mcp.write1(OLED_CS_L, HIGH);

    oled_display.clearDisplay();
    oled_display.setCursor(0, 0);
    oled_display.setTextColor(SSD1306_WHITE, SSD1306_BLACK);
    oled_display.print(new_text);

    strncpy(last_right_helptext, new_text, sizeof(last_right_helptext) - 1);
    last_right_helptext[sizeof(last_right_helptext) - 1] = '\0';

    oled_display.display();
    oled_fb_owner = 1;
  }

  mcp.write1(OLED_CS_L, HIGH);
  mcp.write1(OLED_CS_R, HIGH);
  SPI.endTransaction();
#else
  (void)str; (void)position;
#endif
}

FLASHMEM void helptext_oled_l(const char* str) { helptext_oled(str, 0); }
FLASHMEM void helptext_oled_r(const char* str) { helptext_oled(str, 1); }

FLASHMEM void oled_info(const char* left, const char* r1, const char* r2, bool edit)
{
#ifdef OLED_DISPLAYS
  if (left) helptext_oled(left, 0);
  // line 1 padded to 10 characters: the size 2 text wraps there, line 2 starts on row 2
  char out[21];
  uint8_t n = 0;
  if (!r1) r1 = "";
  if (!r2) r2 = "";
  for (; r1[n] && n < 10; n++) out[n] = (r1[n] >= 'a' && r1[n] <= 'z') ? (char)(r1[n] - 32) : r1[n];
  while (n < 10) out[n++] = ' ';
  uint8_t i = 0;
  if (edit) { out[n++] = '>'; out[n++] = ' '; i = 2; }
  for (uint8_t k = 0; r2[k] && i < 10; k++, i++) out[n++] = (r2[k] >= 'a' && r2[k] <= 'z') ? (char)(r2[k] - 32) : r2[k];
  while (n > 10 && out[n - 1] == ' ') n--;          // (helptext_oled pads nothing; no trailing blanks needed)
  out[n] = 0;
  helptext_oled(out, 1);
#else
  (void)left; (void)r1; (void)r2; (void)edit;
#endif
}

extern void clear_bottom_half_screen_without_backbutton();

FLASHMEM void draw_back_touchbutton()
{
  static uint8_t last_cursor_abs = 0;
  uint8_t cursor_abs = LCDML.MENU_getCursorPosAbs();

  uint8_t layer = LCDML.MENU_getLayer();
  uint8_t func_id = LCDML.FUNC_getID();
  bool legacy = legacy_touch_button_back_page();
  bool touch = touch_button_back_page();
  bool keyb = ts.keyb_in_menu_activated;
  uint8_t cycle = seq.cycle_touch_element;

  if (cursor_abs != last_cursor_abs && LCDML.FUNC_getID() > _LCDML_DISP_cnt) {
    return;
  }

  // Update stored state
  last_cursor_abs = cursor_abs;

  if (keyb == false)
  {
    if (layer != 0 && func_id == 255) // not in root menu but in menu
    {
      TouchButton::drawButton(GRID.X[0], GRID.Y[5], "GO", back_text, TouchButton::BUTTON_NORMAL);
    }
    else if (layer == 0 && func_id == 255) // root menu, no where to go back
    {
      TouchButton::clearButton(GRID.X[0], GRID.Y[5], COLOR_BACKGROUND);
    }
  }

  if (legacy && (func_id > _LCDML_DISP_cnt))
  {
    clear_bottom_half_screen_without_backbutton();
  }
  else if (legacy)
  {
    TouchButton::drawButton(GRID.X[0], GRID.Y[5], "GO", back_text, TouchButton::BUTTON_NORMAL);
  }
  else if (touch && cycle != 1)
  {
    TouchButton::drawButton(GRID.X[0], GRID.Y[5], "GO", back_text, TouchButton::BUTTON_NORMAL);
  }
}


FLASHMEM uint16_t RGB24toRGB565(uint8_t r, uint8_t g, uint8_t b)
{
  return ((r / 8) << 11) | ((g / 4) << 5) | (b / 8);
}

FLASHMEM uint16_t ColorHSV(uint16_t hue, uint8_t sat, uint8_t val)
{
  // hue: 0-359, sat: 0-255, val (lightness): 0-255
  int r = 0, g = 0, b = 0, base;

  base = ((255 - sat) * val) >> 8;
  switch (hue / 60)
  {
  case 0:
    r = val;
    g = (((val - base) * hue) / 60) + base;
    b = base;
    break;
  case 1:
    r = (((val - base) * (60 - (hue % 60))) / 60) + base;
    g = val;
    b = base;
    break;
  case 2:
    r = base;
    g = val;
    b = (((val - base) * (hue % 60)) / 60) + base;
    break;
  case 3:
    r = base;
    g = (((val - base) * (60 - (hue % 60))) / 60) + base;
    b = val;
    break;
  case 4:
    r = (((val - base) * (hue % 60)) / 60) + base;
    g = base;
    b = val;
    break;
  case 5:
    r = val;
    g = base;
    b = (((val - base) * (60 - (hue % 60))) / 60) + base;
    break;
  }
  return RGB24toRGB565(r, g, b);
}

FLASHMEM bool check_button_on_grid(uint8_t x, uint8_t y)
{
  bool result = false;
  if (ts.p.x > x * CHAR_width_small && ts.p.x < (x + button_size_x) * CHAR_width_small && ts.p.y > y * CHAR_height_small && ts.p.y < (y + button_size_y) * CHAR_height_small) {
    if (isButtonTouched == false) {
      isButtonTouched = true;
      result = true;
    }
  }
  return result;
}


#if defined GLOW
extern void remove_glow(void);
#endif
bool livemod_touch_state;

FLASHMEM bool handleLiveModButtons(void) {
  bool pressedOne = false;
  const int8_t buttonStep = dexed_live_mod.active_button - 1;
  for (uint8_t step = 0; step < 4; step++) {
    if (TouchButton::isPressed(GRID.X[step], GRID.Y[5] - 23)) {
      pressedOne = true;
      if (buttonStep != step) {
        dexed_live_mod.active_button = step + 1;
        printLiveModButton(step); // draw newly active
      }
      else {
        dexed_live_mod.active_button = 0;
      }
      if (buttonStep >= 0) {
        printLiveModButton(buttonStep); // draw previously active
      }
    }
  }
  if (pressedOne) {
    if (dexed_live_mod.active_button > 0) {
#if defined ESP_DISPLAY
      sendEditMode(true);
#endif
      helptext_r(F("< > CHANGE MODIFIER VALUE"));
      display.setCursor(0, DISPLAY_HEIGHT - (CHAR_height_small * 2) - 2);
      print_empty_spaces(38, 1);
      display.setCursor(9 * CHAR_width_small, DISPLAY_HEIGHT - CHAR_height_small * 1);
      print_empty_spaces(9, 1);
      display.setCursor(CHAR_width_small * 38 + 2, DISPLAY_HEIGHT - (CHAR_height_small * 2) - 2);
      display.print(F(" PUSH TO RETURN"));
    }
    else {
      print_voice_select_default_help();
#if defined ESP_DISPLAY
      sendEditMode(false);
#endif
    }
  }
  return pressedOne;
}

#include "virtualtypewriter.h"
extern char edit_string_global[FILENAME_LEN];
extern uint8_t edit_len_global;
extern uint8_t edit_pos_global;
extern bool edit_mode_global;
extern uint8_t vtw_x;
extern char g_voice_name[6][11]; // Assuming 6 instances, 10 chars + null terminator

void virtual_typewriter_init(int8_t pos);

bool virtual_typewriter_touchloop(char* out_key);
void virtual_typewriter_update_display();

extern void save_voice_name_and_exit();

extern uint8_t edit_pos_global;
extern bool edit_mode_global;
extern uint8_t edit_len_global;
extern  void   save_braids_preset();
extern void update_multisample_name();
extern void update_performance_name();
extern void virtual_typewriter_waitforsysex();
bool virtual_typewriter_active = false;

FLASHMEM void handle_generic_virtual_typewriter_touch() {
  if (virtual_typewriter_active)
  {
    static bool touch_processed = false;
    updateTouchScreen();
    if (numTouchPoints == 0) {
      touch_processed = false;
      return;
    }
    if (touch_processed) {
      return;
    }
    char vt_key = 0;
    if (virtual_typewriter_touchloop(&vt_key)) {
      touch_processed = true;
      if (vt_key == VK_ENTER) {
        if (page_is(UI_func_set_braids_name))
        {
          edit_mode_global = false;
          save_braids_preset();
        }
        else if (page_is(UI_func_set_multisample_name))
        {
          edit_mode_global = false;
          update_multisample_name();
        }
        else if (page_is(UI_func_set_performance_name))
        {
          edit_mode_global = false;
          update_performance_name();
        }
        else if (page_is(UI_func_set_voice_name))
        {
          edit_mode_global = false;
          save_voice_name_and_exit();
        }
        else if (page_is(UI_func_sysex_receive_bank))
        {
          virtual_typewriter_waitforsysex();
          virtual_typewriter_active = false;
        }

        return;
      }
      else if (vt_key == VK_LEFT) {
        // Move cursor left
        if (edit_pos_global > 0) {
          edit_pos_global--;
        }
      }
      else if (vt_key == VK_RIGHT) {
        // Move cursor right
        if (edit_pos_global < edit_len_global - 1) {
          edit_pos_global++;
        }
      }
      else {
        // Handle regular character input
        if (edit_pos_global < edit_len_global) {
          edit_string_global[edit_pos_global] = vt_key;
          // Auto-advance cursor
          if (edit_pos_global < edit_len_global - 1) {
            edit_pos_global++;
          }
        }
      }
      // Update display
      if (virtual_typewriter_active || seq.cycle_touch_element == 2)
        virtual_typewriter_update_display();
    }
  }
}

#include "voice_categories.h"

extern FLASHMEM void  print_dexed_bank_and_voice(bool changed);

FLASHMEM void mode_switch_dexed_voice_prep()
{
  if (generic_temp_select_menu > 5 && global_edit_state == 1)
    global_edit_state = 0;
  if (generic_temp_select_menu > 5)
    generic_temp_select_menu = 3;
  print_dexed_bank_and_voice(false);
}

void UI_voice_select_apply_midi_redraw(void);

FLASHMEM void handle_touchscreen_voice_select()
{
   // MIDI-driven voice-select redraw. Placed before any numTouchPoints
  // early-return so a Program / Bank Change is applied without the user
  // having to touch the screen first.
  if (voice_select_needs_redraw)
  {
    voice_select_needs_redraw = false;
    UI_voice_select_apply_midi_redraw();
  }

  // FAV button at GRID.X[4], GRID.Y[0]
  if (TouchButton::isPressed(GRID.X[4], GRID.Y[0])) {
    save_favorite(configuration.dexed[selected_instance_id].pool,
      configuration.dexed[selected_instance_id].bank,
      configuration.dexed[selected_instance_id].voice,
      selected_instance_id);
  }

  // Virtual keyboard button at GRID.X[5], GRID.Y[0]
  else if (!category_mode_active && TouchButton::isPressed(GRID.X[5], GRID.Y[0])) {
    if (seq.cycle_touch_element == 1) {
      border3_large_clear();
      seq.cycle_touch_element = 0;
      TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[0]);
      print_voice_settings_in_dexed_voice_select(true, true);
      printLiveModButtons();
      drawVoiceNameButton();
      print_voice_select_default_help();
      draw_algo(true);
    }
    else {
      border3_large_clear();
      seq.cycle_touch_element = 1;
      mode_switch_dexed_voice_prep();
      TouchButton::drawButton(GRID.X[5], GRID.Y[0], "DEXED", "DETAIL", TouchButton::BUTTON_NORMAL);
      drawVirtualKeyboard();
    }
  }

  // CATEGORY button 
  else if (TouchButton::isPressed(GRID.X[5], GRID.Y[1])) {
    if (category_mode_active) {
      exit_category_mode();
      border3_large_clear();
      seq.cycle_touch_element = 0;

      TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[0]);
      print_voice_settings_in_dexed_voice_select(true, true);
      printLiveModButtons();
      drawVoiceNameButton();
      print_voice_select_default_help();
      draw_algo(true);
    }
    else {
      mode_switch_dexed_voice_prep();
      enter_category_mode();
    }
  }

  // VOICE NAME BUTTON HANDLER
  else if (!category_mode_active && TouchButton::isPressed(GRID.X[5], GRID.Y[5] - 23) && seq.cycle_touch_element == 0) {
    seq.cycle_touch_element = 2;
#if defined GLOW
    remove_glow();
#endif
    unregisterTouchHandler();
    LCDML.OTHER_jumpToFunc(UI_func_set_voice_name);
  }

  else if (category_mode_active) {
    handle_category_touch();

    // Handle category mode touches
    if (TouchButton::isPressed(GRID.X[5], GRID.Y[0])) {
      // Toggle between assign (0) and filter (1)
      category_edit_mode = (category_edit_mode == 0) ? 1 : 0;

      // Redraw the entire category grid with the new mode
      draw_category_buttons(category_edit_mode == 1);

      // The MODE button label is automatically updated by draw_category_buttons()
      return; // exit after handling
    }
  }

  else if (TouchButton::isPressed(GRID.X[5], GRID.Y[2]) && seq.cycle_touch_element == 0 && !category_mode_active) {
    // FAV search button - only when not in category mode
    if (++configuration.sys.favorites > 3) {
      configuration.sys.favorites = 0;
    }
    print_voice_select_fav_search_button();
  }

  else
  {
    // Normal mode buttons (only when not in category mode)
    if (seq.cycle_touch_element == 1) {
      handleTouchVirtualKeyboard();
    }
    else if (seq.cycle_touch_element == 0) {
      if (handleLiveModButtons()) {
        // touch handled
      }
      else if (TouchButton::isPressed(GRID.X[5], GRID.Y[3])) {
        // Algo button - only in normal mode
        uint8_t value = get_algo() + 1;
        value %= 32;
        panic_dexed_current_instance();
        set_algo(value);
        draw_algo();
      }
      else if (TouchButton::isPressed(GRID.X[4], GRID.Y[5] - 23)) {
        // Voice editor button
        LCDML.FUNC_setGBAToLastFunc();
        LCDML.OTHER_jumpToFunc(UI_func_voice_editor);
      }
      else if (TouchButton::isAreaPressed(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT)) {
        const int8_t buttonOld = dexed_live_mod.active_button - 1;
        if (buttonOld >= 0) {
          dexed_live_mod.active_button = 0;
          printLiveModButton(buttonOld);
        }
      }
    }
  }
}

FLASHMEM void update_latch_button()
{
  if (seq.cycle_touch_element == 1)
  {
    draw_button_on_grid(36, 6, "LATCH", "NOTE", 1);
  }
}

FLASHMEM void handle_touchscreen_microsynth()
{
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[0]))
  {
    checkWebRemote();
    display.fillRect(0, VIRT_KEYB_YPOS - 6 * CHAR_height_small, DISPLAY_WIDTH,
      DISPLAY_HEIGHT - VIRT_KEYB_YPOS + 6 * CHAR_height_small, COLOR_BACKGROUND);
    display.console = false;
    if (seq.cycle_touch_element == 1)
    {
      seq.cycle_touch_element = 0;
      TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[0]);
      generic_full_draw_required = true;
      microsynth_refresh_lower_screen_static_text();
      microsynth_refresh_lower_screen_dynamic_text();
      draw_back_touchbutton();
      generic_full_draw_required = false;
    }
    else
    {
      seq.cycle_touch_element = 1;
      TouchButton::drawButton(GRID.X[5], GRID.Y[0], "MORE", "PARAM.", TouchButton::BUTTON_ACTIVE);
      drawVirtualKeyboard();
    }
  }
  if (seq.cycle_touch_element == 1) {
    handleTouchVirtualKeyboard();
  }
}

#ifdef  SECOND_SD
extern fm_t fm;
extern void _print_file_and_folder_copy_info(uint8_t selected_file);
#endif
extern void  fill_up_with_spaces_right_window();

extern int menuhelper_previous_val;

#ifdef  SECOND_SD
extern SDClass SD_EXTERNAL;
#endif

uint8_t previous_delete_item_type = 99;

FLASHMEM bool isSelectedItemFolder() {

  String fullPath = fm.sd_new_name + "/" + fm.sd_temp_name;

  if (fm.active_window == 0) { // Internal SD
    File f = SD.open(fullPath.c_str());
    if (f) {
      bool isDir = f.isDirectory();
      f.close();
      return isDir;
    }
  }
#ifdef SECOND_SD
  else if (fm.active_window == 1) { // External SD
    File f = SD_EXTERNAL.open(fullPath.c_str());
    if (f) {
      bool isDir = f.isDirectory();
      f.close();
      return isDir;
    }
  }
#endif
  return false;
}

FLASHMEM void print_file_manager_delete_button() {
  bool isFolder = isSelectedItemFolder();

  if (previous_delete_item_type != isFolder || menuhelper_previous_val != fm.sd_mode) {
    TouchButton::drawButton(GRID.X[1], GRID.Y[5],
      "DELETE",
      isFolder ? "FOLDER" : "FILE",
      (fm.sd_mode == FM_DELETE_FILE_OR_FOLDER) ?
      TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);

    previous_delete_item_type = isFolder;
    menuhelper_previous_val = fm.sd_mode;
  }
}

extern void file_manager_clear_text_line();

FLASHMEM void print_file_manager_buttons()
{

  // Update only when mode changes
  if (menuhelper_previous_val != fm.sd_mode) {
    // Browse button
    TouchButton::drawButton(GRID.X[0], GRID.Y[5], "BROWSE", "FILES",
      (fm.sd_mode == FM_BROWSE_FILES) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);

    // Other buttons...
#ifdef COMPILE_FOR_PSRAM
    if (fm.SD_CARD_READER_EXT == false) {
      // Copy to PSRAM button
      TouchButton::drawButton(GRID.X[3], GRID.Y[5], "COPY >", "PSRAM",
        (fm.sd_mode == FM_COPY_TO_PSRAM) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);

      // Delete from PSRAM button
      TouchButton::drawButton(GRID.X[4], GRID.Y[5], "DELETE", "PSRAM",
        (fm.sd_mode == FM_DELETE_FROM_PSRAM) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    }
#endif

#ifdef SECOND_SD
    if (fm.SD_CARD_READER_EXT) {
      if (fm.active_window == 0) {
        // Copy to external SD button
        TouchButton::drawButton(GRID.X[3], GRID.Y[5], "COPY >", "EXTERN",
          (fm.sd_mode == FM_COPY_TO_EXTERNAL) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
      }
      else if (fm.active_window == 1) {
        // Copy to internal SD button
        TouchButton::drawButton(GRID.X[3], GRID.Y[5], "COPY <", "INTERN",
          (fm.sd_mode == FM_COPY_TO_INTERNAL) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
      }
      // // Empty button
      // TouchButton::drawButton(GRID.X[4], GRID.Y[5], "", "", TouchButton::BUTTON_NORMAL);
    }
#endif

#ifdef COMPILE_FOR_PSRAM
    if (fm.SD_CARD_READER_EXT == false && fm.active_window == 1) {
      // Show DELETE PSRAM only for PSRAM window
      TouchButton::drawButton(GRID.X[4], GRID.Y[5], "DELETE", "PSRAM",
        (fm.sd_mode == FM_DELETE_FROM_PSRAM) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    }
#endif


    // Play button
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "PLAY", "SAMPLE", TouchButton::BUTTON_NORMAL);

    // SD/PSRAM toggle button
#ifdef SECOND_SD
    TouchButton::drawButton(GRID.X[2], GRID.Y[5], "PSRAM/", "EXT.SD.",
      (fm.SD_CARD_READER_EXT) ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
#endif

    // Update existing state tracker
    menuhelper_previous_val = fm.sd_mode;
  }

  // Always update delete button (it handles its own optimization)
  print_file_manager_delete_button();

}

extern void play_sample(uint8_t note);
extern void print_small_scaled_bar(uint8_t x, uint8_t y, int16_t input_value, int16_t limit_min, int16_t limit_max, int16_t selected_option, boolean show_bar, const char* zero_name = NULL);
#include "drums.h"
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];

#ifdef GRANULAR
#include "granular.h"
extern granular_params_t granular_params;

FLASHMEM void handle_touchscreen_granular() {
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[5]))
  {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "PLAY", "SAMPLE", TouchButton::BUTTON_RED);
    play_sample(granular_params.sample_note);
    delay(60);
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "PLAY", "SAMPLE", TouchButton::BUTTON_NORMAL);
  }
}
#endif


FLASHMEM void print_file_manager_active_border()
{
  // active_window   0 = left window (SDCARD) , 1 = PSRAM OR SDCARD2
  if (fm.active_window == 0)
  {
    checkWebRemote();
    display.drawRect(CHAR_width_small * 27, 0, CHAR_width_small * 26 + 2, CHAR_height_small * 23, GREY2);
    checkWebRemote();
    display.drawRect(0, 0, CHAR_width_small * 27, CHAR_height_small * 23, COLOR_SYSTEXT);
  }
  else
  {
    checkWebRemote();
    display.drawRect(0, 0, CHAR_width_small * 27, CHAR_height_small * 23, GREY2);
    checkWebRemote();
    display.drawRect(CHAR_width_small * 27, 0, CHAR_width_small * 26 + 2, CHAR_height_small * 23, COLOR_SYSTEXT);
  }

  fm.sd_mode = 0;
  print_file_manager_buttons();
}

#ifdef COMPILE_FOR_PSRAM
extern void  show_smallfont_noGrid(int pos_y, int pos_x, uint8_t field_size, const char* str);
#endif

#ifdef  SECOND_SD
extern void sd_printDirectory(bool forceReload);
extern void sd_go_parent_folder();
extern void   _print_filemanager_header();
extern void _print_filemanager_sd_extern_header();
extern void print_psram_stats_filemanager();
extern void  psram_printCustomSamplesList();
extern void load_sd_directory();
#endif
extern void  reset_file_manager_folder();

#ifdef  SECOND_SD
FLASHMEM void print_destination_card_info()
{
  if (fm.SD_CARD_READER_EXT)
  {
    uint xoffset = 27;  //Destination Window is reverse side
    if (fm.SD_CARD_READER_EXT && fm.active_window == 1)
    {
      xoffset = 0;
    }

    checkWebRemote();
    display.fillRect(CHAR_width_small + xoffset * CHAR_width_small, 3 * 11 - 1, CHAR_width_small * 26 - 6, 13 * 11, COLOR_BACKGROUND);
    display.setTextSize(1);

    display.setCursor(CHAR_width_small + xoffset * CHAR_width_small + 7 * CHAR_width_small, 8 * 11);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print("DESTINATION");
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small + xoffset * CHAR_width_small + 2 * CHAR_width_small, 10 * 11);
    display.print("TOUCH HERE TO TOGGLE");
  }
}
FLASHMEM void filemanager_toggle_window_2sdcards()
{
  if (fm.SD_CARD_READER_EXT)
  {
    if (fm.active_window == 0)
      fm.sd_mode = FM_COPY_TO_EXTERNAL;
    else
      if (fm.active_window == 1)
        fm.sd_mode = FM_COPY_TO_INTERNAL;

    menuhelper_previous_val = 99;
    print_file_manager_buttons();
    reset_file_manager_folder();
    load_sd_directory();
    sd_printDirectory(true);

    print_destination_card_info();
  }
}
extern void draw_directory_after_load();

FLASHMEM void filemanager_update_sdcards()
{
  reset_file_manager_folder();
  fm.sd_selected_file = 0;
  fm.sd_mode = FM_BROWSE_FILES;
  sd_go_parent_folder();
  checkWebRemote();
  display.fillRect(27 * CHAR_width_small, 7, CHAR_width_small * 26, 170, COLOR_BACKGROUND);

  if (fm.SD_CARD_READER_EXT) {
    fm.active_window = 1;
    print_file_manager_active_border();
    _print_filemanager_sd_extern_header();
    load_sd_directory();
    sd_printDirectory(true);
    filemanager_toggle_window_2sdcards();
  }
  else {
    print_psram_stats_filemanager();
    fm.active_window = 1;
    psram_printCustomSamplesList();
    fm.active_window = 0;
    load_sd_directory();
    sd_printDirectory(true);

    print_file_manager_active_border();
  }

  menuhelper_previous_val = 99;
  print_file_manager_buttons();
  print_destination_card_info();
}

#endif

extern void showError(const char* message);
extern void show_delete_info_psram();

FLASHMEM void handle_touchscreen_file_manager()
{
  if (TouchButton::isInArea(0, 0, DISPLAY_WIDTH / 2, DISPLAY_HEIGHT - TouchButton::BUTTON_SIZE_Y)) {
    fm.active_window = 0;
    print_file_manager_active_border();
#ifdef  SECOND_SD
    fm.sd_mode = FM_BROWSE_FILES;
    filemanager_toggle_window_2sdcards();
#endif
  }
#if defined COMPILE_FOR_PSRAM
  else if (TouchButton::isInArea(DISPLAY_WIDTH / 2, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT - TouchButton::BUTTON_SIZE_Y)) {
    fm.active_window = 1;
    print_file_manager_active_border();
#ifdef  SECOND_SD
    fm.sd_mode = FM_BROWSE_FILES;
    filemanager_toggle_window_2sdcards();
#endif
  }
#endif
  else if (TouchButton::isPressed(GRID.X[0], GRID.Y[5])) {
    fm.sd_mode = FM_BROWSE_FILES;
    file_manager_clear_text_line();
    menuhelper_previous_val = 77;
    print_file_manager_delete_button();
    menuhelper_previous_val = 88;
    print_file_manager_buttons();

  }
  else if (TouchButton::isPressed(GRID.X[1], GRID.Y[5])) {
    // Toggle delete mode
    if (fm.sd_mode == FM_DELETE_FILE_OR_FOLDER) {
      fm.sd_mode = FM_BROWSE_FILES;

      file_manager_clear_text_line();
    }
    else {
      fm.sd_mode = FM_DELETE_FILE_OR_FOLDER;

      // Immediately show the current item
      String confirmMsg = "DELETE: ";
      confirmMsg += fm.sd_temp_name;
      confirmMsg += "? PUSH ENC[R]";
      showError(confirmMsg.c_str());
    }

    print_file_manager_delete_button();
    menuhelper_previous_val = 88;
    print_file_manager_buttons();


  }

#ifdef  SECOND_SD  //toggle SD Card2/PSRAM
  else if (TouchButton::isPressed(GRID.X[2], GRID.Y[5])) {
    fm.SD_CARD_READER_EXT = !fm.SD_CARD_READER_EXT;

    filemanager_update_sdcards();
  }
#endif

#if defined COMPILE_FOR_PSRAM
  else  if (TouchButton::isPressed(GRID.X[3], GRID.Y[5]))
  {
    if (fm.SD_CARD_READER_EXT == false) {
      // Toggle copy to PSRAM mode
      if (fm.sd_mode == FM_COPY_TO_PSRAM) {
        fm.sd_mode = FM_BROWSE_FILES;
      }
      else {
        fm.sd_mode = FM_COPY_TO_PSRAM;
        file_manager_clear_text_line();
      }
      print_file_manager_buttons();
    }
#ifdef SECOND_SD
    else {
      // Toggle copy to external SD mode
      if (fm.active_window == 0) {
        if (fm.sd_mode == FM_COPY_TO_EXTERNAL) {
          fm.sd_mode = FM_BROWSE_FILES;
        }
        else {
          fm.sd_mode = FM_COPY_TO_EXTERNAL;
          file_manager_clear_text_line();
        }
      }
      // Toggle copy to internal SD mode
      else if (fm.active_window == 1) {
        if (fm.sd_mode == FM_COPY_TO_INTERNAL) {
          fm.sd_mode = FM_BROWSE_FILES;
        }
        else {
          fm.sd_mode = FM_COPY_TO_INTERNAL;
          file_manager_clear_text_line();
        }
      }
      print_file_manager_buttons();
    }
#endif

  }
#if defined COMPILE_FOR_PSRAM
  else if (TouchButton::isPressed(GRID.X[4], GRID.Y[5]))
  {
    if (fm.SD_CARD_READER_EXT == false && fm.active_window == 1) {
      // Toggle delete PSRAM mode
      if (fm.sd_mode == FM_DELETE_FROM_PSRAM) {
        fm.sd_mode = FM_BROWSE_FILES;
      }
      else {
        fm.sd_mode = FM_DELETE_FROM_PSRAM;
        // The deletion happens on the encoder button press.
        // We just toggle the state here.
        show_delete_info_psram();
      }
      print_file_manager_buttons();

    }
  }
#endif

#endif

  if (TouchButton::isPressed(GRID.X[5], GRID.Y[5])) {
    if ((!fm.sd_is_folder && fm.active_window == 0) || (fm.active_window == 1 && fm.SD_CARD_READER_EXT == false))
    {
      fm.sd_mode = FM_PLAY_SAMPLE;

      print_file_manager_buttons();
      previewWavFilemanager();
      fm.sd_mode = FM_BROWSE_FILES;
      print_file_manager_delete_button();
      menuhelper_previous_val = 77;
      print_file_manager_buttons();
    }
  }
}

// MIDI Mappings page: drawing + touch logic live in UI.cpp (mm_*),
// update_midi_learn_button() too
FLASHMEM void handle_touchscreen_custom_mappings()
{
  mm_handle_touch();
}

#ifdef COMPILE_FOR_PSRAM
extern void PlayOnly();
extern FLASHMEM void trimSample();
extern FLASHMEM void fadeSample();
extern FLASHMEM void saveSample();
#endif

#ifdef ESP_DISPLAY
extern elapsedMillis sampleChangeTimer;
extern uint8_t lastESPSample;
extern void drawDrumsSampleWave(bool fullRedraw);
#endif

FLASHMEM void handle_touchscreen_drums()
{
  if (TouchButton::isPressed(GRID.X[1], GRID.Y[5]))
  {
    TouchButton::drawButton(GRID.X[1], GRID.Y[5], "PLAY", "SAMPLE", TouchButton::BUTTON_RED);
    play_sample(activeSample);
    delay(60);
    TouchButton::drawButton(GRID.X[1], GRID.Y[5], "PLAY", "SAMPLE", TouchButton::BUTTON_ACTIVE);
  }

#ifdef ESP_DISPLAY
  if (activeSample != lastESPSample && sampleChangeTimer > 150) {
    drawDrumsSampleWave(true);
    sampleChangeTimer = 0;
    lastESPSample = activeSample;
  }
#endif

#ifdef COMPILE_FOR_PSRAM

  if (isCustomSample(activeSample) && drum_config[activeSample].len != 0)
  {
    // Handles the 'TRIM SAMPLE' button
    if (TouchButton::isPressed(GRID.X[2], GRID.Y[5]))
    {
      trimSample();
    }

    // Handles the 'FADE OUT' button
    if (TouchButton::isPressed(GRID.X[3], GRID.Y[5]))
    {
      fadeSample();
    }

    // Handles the 'SAVE SAMPLE' button
    if (TouchButton::isPressed(GRID.X[4], GRID.Y[5]))
    {
      saveSample();
    }
  }
#endif

  // Handles the 'EDIT V. GROUPS' button
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[5]))
  {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "EDIT V.", "GROUPS", TouchButton::BUTTON_RED);
    delay(60);
    LCDML.FUNC_setGBAToLastFunc();
    LCDML.OTHER_jumpToFunc(UI_func_voice_group_config);
  }


}

#ifdef COMPILE_FOR_PSRAM
extern bool noisemaker_update_params_flag;
extern void  print_nm_style();
extern bool remote_active;

FLASHMEM void draw_nm_emulation_mode_button()
{
  if (nm_params.category != NM_SYNTH)
  {
    if (nm_params.randomizer == false)
    {
      if (nm_params.mode == NM_MODE_TR808)
        TouchButton::drawButton(GRID.X[5], GRID.Y[2], "MODE", "808", TouchButton::BUTTON_ACTIVE);
      else  if (nm_params.mode == NM_MODE_TR909)
        TouchButton::drawButton(GRID.X[5], GRID.Y[2], "MODE", "909", TouchButton::BUTTON_ACTIVE);
    }
    else if (nm_params.randomizer == true)
    {
      TouchButton::drawButton(GRID.X[5], GRID.Y[2], "MODE", "RND", TouchButton::BUTTON_ACTIVE);
    }

  }
  else
    TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[2]);

  print_nm_style();
}


FLASHMEM void draw_nm_monostereo()
{
  if (nm_params.stereo_mode == false)
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "MONO", "SAMPLE", TouchButton::BUTTON_ACTIVE);
  else
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "STEREO", "SAMPLE", TouchButton::BUTTON_ACTIVE);
}

extern void draw_nm_checkfreeslot();

FLASHMEM void draw_nm_reverb_OffOn()
{
  if (nm_params.reverb_enable == false)
    TouchButton::drawButton(GRID.X[5], GRID.Y[4], "REVERB", "OFF", TouchButton::BUTTON_ACTIVE);
  else
    TouchButton::drawButton(GRID.X[5], GRID.Y[4], "REVERB", "ON", TouchButton::BUTTON_ACTIVE);
}

FLASHMEM void handle_touchscreen_noisemaker() {


  // Generate button
  if (TouchButton::isPressed(GRID.X[1], GRID.Y[5])) {
    TouchButton::drawButton(GRID.X[1], GRID.Y[5], "RENDER", "SOUND", TouchButton::BUTTON_RED);
    if (remote_active) {
      display.flushSysEx();
    }
    generateNoisePreview();
    generateAndPlayNoise();
    drawNoiseMakerWaveform(true);
    TouchButton::drawButton(GRID.X[1], GRID.Y[5], "RENDER", "SOUND", TouchButton::BUTTON_ACTIVE);
  }

  // Play button
  if (TouchButton::isPressed(GRID.X[2], GRID.Y[5])) {
    TouchButton::drawButton(GRID.X[2], GRID.Y[5], "PLAY", "SOUND", TouchButton::BUTTON_RED);
    if (remote_active) {
      display.flushSysEx();
    }
    // generateNoisePreview();
    // generateAndPlayNoise();
    drawNoiseMakerWaveform(true);
    PlayOnly();
    TouchButton::drawButton(GRID.X[2], GRID.Y[5], "PLAY", "SOUND", TouchButton::BUTTON_ACTIVE);
  }


  // Randomizer - Generate new sound and play it immediately
  if (TouchButton::isPressed(GRID.X[3], GRID.Y[5])) {
    TouchButton::drawButton(GRID.X[3], GRID.Y[5], "RAND", "", TouchButton::BUTTON_RED);
    if (remote_active) {
      display.flushSysEx();
    }
    // Generate new randomized parameters and preview
    randomizeNoiseMakerParams();
    generateNoisePreview();
    // Play the new sound immediately
    generateAndPlayNoise();
    drawNoiseMakerWaveform(true);
    noisemaker_update_params_flag = true;

  }

  // Play slot button
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[5])) {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "PLAY", "SLOT", TouchButton::BUTTON_RED);
    if (remote_active) {
      display.flushSysEx();
    }
    drawNoiseMakerWaveform(false);
    PlaySlot();
    delay(60);
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "PLAY", "SLOT", TouchButton::BUTTON_ACTIVE);
  }

  if (TouchButton::isPressed(GRID.X[5], GRID.Y[2])) {
    if (nm_params.randomizer == false)
    {
      if (nm_params.mode == NM_MODE_TR808)
        nm_params.mode = NM_MODE_TR909;
      else  if (nm_params.mode == NM_MODE_TR909)
        nm_params.randomizer = true;
    }
    else if (nm_params.randomizer)
    {
      nm_params.randomizer = false;
      nm_params.mode = NM_MODE_TR808;
    }
    draw_nm_emulation_mode_button();
  }

  if (TouchButton::isPressed(GRID.X[5], GRID.Y[3]))
  { // mono stereo
    nm_params.stereo_mode = !nm_params.stereo_mode;
    draw_nm_monostereo();
  }
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[4]))
  { //reverb off / on
    nm_params.reverb_enable = !nm_params.reverb_enable;
    draw_nm_reverb_OffOn();
  }
  // Save button
  if (TouchButton::isPressed(GRID.X[4], GRID.Y[5])) {
    TouchButton::drawButton(GRID.X[4], GRID.Y[5], "SAVE", "SLOT", TouchButton::BUTTON_RED);
    if (remote_active) {
      display.flushSysEx();
    }
    saveNoiseToCustomSlot();
    draw_nm_checkfreeslot();
    delay(60);
    TouchButton::drawButton(GRID.X[4], GRID.Y[5], "SAVE", "SLOT", TouchButton::BUTTON_ACTIVE);
  }
}
#endif



FLASHMEM void handle_touchscreen_braids()
{
  if (numTouchPoints > 0)
  {
    seq.cycle_touch_element = 1;
  }
  if (seq.cycle_touch_element == 1) {
    handleTouchVirtualKeyboard();
  }
}

FLASHMEM void handle_touchscreen_cv_screen()
{
  if (numTouchPoints > 0)
  {
    seq.cycle_touch_element = 1;
  }
  if (seq.cycle_touch_element == 1) {
    handleTouchVirtualKeyboard();
  }
}

void draw_fx_test_buttons();

FLASHMEM void draw_menu_ui_icons()
{
#ifdef TOUCH_UI
  // do touch_ui stuff

  draw_button_on_grid(45, 1, "", "", 99); // print keyboard icon

  if (seq_any_running())
    draw_button_on_grid(45, 7, "SEQ.", "STOP", 2);
  else
    draw_button_on_grid(45, 7, "SEQ.", "START", 1);

  draw_button_on_grid(45, 19, "UP", "", 0);
  draw_button_on_grid(45, 25, "DOWN", "", 0);

#else

  TouchButton::drawButton(GRID.X[0], GRID.Y[3], "DEXED", "VOICE", TouchButton::BUTTON_NORMAL);
  // the sequencer page on its SONG, PATT and LIVE tab
  TouchButton::drawButton(GRID.X[1], GRID.Y[3], "SEQ", "SONG", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[2], GRID.Y[3], "SEQ", "PATT", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[3], GRID.Y[3], "SEQ", "LIVE", TouchButton::BUTTON_NORMAL);

  if (seq_any_running())
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "SEQ.", "STOP", TouchButton::BUTTON_RED);
  else
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "SEQ.", "START", TouchButton::BUTTON_ACTIVE);

  TouchButton::drawButton(GRID.X[2], GRID.Y[5], "LOAD", "PERF", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[3], GRID.Y[5], "SAVE", "PERF", TouchButton::BUTTON_NORMAL);
  if (ts.keyb_in_menu_activated == false)
  {
    if (multiband_active == false && multiband_confirm == true)
      TouchButton::drawButton(GRID.X[4], GRID.Y[5], "CONFIRM", "?", TouchButton::BUTTON_ACTIVE);
    else
      TouchButton::drawButton(GRID.X[4], GRID.Y[5], "MULTI", "BAND", multiband_active ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
  }

  TouchButton::drawButton(GRID.X[5], GRID.Y[5], "MAIN", "MIXER", TouchButton::BUTTON_NORMAL);
  draw_fx_test_buttons();

  TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[2]);
#endif
}

extern elapsedMillis save_sys;
extern bool  is_offline_mode;
extern void  toggleOutputMode();


FLASHMEM void _multiband_button(uint8_t x, uint8_t y, uint8_t offset_y)
{
  if (multiband_active == false && multiband_confirm == true)
  {
    multiband_active = true;
    TouchButton::drawButton(GRID.X[x], GRID.Y[y] + offset_y, "MULTI", "BAND", TouchButton::BUTTON_RED);
  }
  else if (multiband_active == true)
  {
    multiband_active = false;
    multiband_confirm = false;
    TouchButton::drawButton(GRID.X[x], GRID.Y[y] + offset_y, "MULTI", "BAND", TouchButton::BUTTON_NORMAL);
  }
  else if (multiband_active == false && multiband_confirm == false)
  {
    multiband_confirm = true;
    save_sys = 0;
    TouchButton::drawButton(GRID.X[x], GRID.Y[y] + offset_y, "CONFIRM", "?", TouchButton::BUTTON_ACTIVE);
  }
  mb_set_master();
}

#if defined TOUCHMENU
static const uint32_t MENU_TAP_THRESHOLD_MS = 1500;   // 1.5 seconds
static const int MENU_DRAG_THRESHOLD = 5;             // pixels of movement to be considered a drag

// static int menuTouchedAbsIndex = -1;
// static uint32_t menuTouchStartTime = 0;
// static bool menuDragActive = false;
// static int menuDragStartCursorAbs = 0;
// static int menuDragMaxDelta = 0;                      // max pixel movement during the gesture
// static int menuDragLastY = 0;


// static void moveCursorBy(int steps) {
//   if (steps > 0) {
//     for (int i = 0; i < steps; ++i) LCDML.BT_down();
//   }
//   else if (steps < 0) {
//     for (int i = 0; i < -steps; ++i) LCDML.BT_up();
//   }
// }

// static void setCursorAbs(int absIdx) {
//   int total = LCDML.MENU_getChilds();
//   int max = total - 1;
//   if (absIdx < 0) absIdx = 0;
//   if (absIdx > max) absIdx = max;
//   int current = LCDML.MENU_getCursorPosAbs();
//   if (absIdx != current) moveCursorBy(absIdx - current);
// }

#endif


extern bool fx_delays_off, fx_reverb_off;
extern void fx_toggle_delays(void);
extern void fx_toggle_reverb(void);

// above MULTI BAND / MAIN MIXER: the delays and the reverb on / off (e.g. to see their CPU load)
FLASHMEM void draw_fx_test_buttons()
{
  if (ts.keyb_in_menu_activated)
    return;
  TouchButton::drawButton(GRID.X[4], GRID.Y[4], "DELAYS", fx_delays_off ? "OFF" : "ON",
                          fx_delays_off ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[5], GRID.Y[4], "REVERB", fx_reverb_off ? "OFF" : "ON",
                          fx_reverb_off ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
}

FLASHMEM void handle_touchscreen_menu()
{
#ifndef TOUCH_UI
  if (ts.keyb_in_menu_activated == false && LCDML.FUNC_getID() > _LCDML_DISP_cnt)
  {
    if (TouchButton::isPressed(GRID.X[4], GRID.Y[4]))
    {
      fx_toggle_delays();
      draw_fx_test_buttons();
    }
    else if (TouchButton::isPressed(GRID.X[5], GRID.Y[4]))
    {
      fx_toggle_reverb();
      draw_fx_test_buttons();
    }
  }
#endif
  if ((ts.keyb_in_menu_activated == false) && TouchButton::isPressed(GRID.X[4], GRID.Y[5]))
  {
    _multiband_button(4, 5, 0);
  }

  if (LCDML.FUNC_getID() > _LCDML_DISP_cnt) // only when not in UI_func_volume
  { //phtodo check for ESP32

#if defined TOUCHMENU
    static bool touchActive = false;
    static int touchStartY = 0;
    static bool dragMode = false;
    static const int DRAG_THRESHOLD_PX = 15;

    if (!ts.keyb_in_menu_activated && LCDML.FUNC_getID() == 255)
    {
      if (numTouchPoints > 0)
      {
        int touchX = ts.p.x;
        int touchY = ts.p.y;

        if (touchX <= 240 && touchY < CHAR_height * 7)
        {
          if (!touchActive)
          {
            // First touch
            touchStartY = touchY;
            touchActive = true;
            dragMode = false;
          }
          else
          {
            // Check if we should start dragging
            int deltaY = touchY - touchStartY;
            if (!dragMode && abs(deltaY) > DRAG_THRESHOLD_PX)
            {
              dragMode = true;
            }

            if (dragMode)
            {
              // Handle scrolling
              int steps = deltaY / DRAG_THRESHOLD_PX;
              if (steps != 0)
              {
                if (steps > 0) {
                  for (int i = 0; i < steps; i++) LCDML.BT_down();
                }
                else {
                  for (int i = 0; i < -steps; i++) LCDML.BT_up();
                }
                touchStartY += steps * DRAG_THRESHOLD_PX;
              }
            }
          }
        }
      }
      else if (numTouchPoints == 0 && touchActive)
      {
        int finalX = ts.p.x;
        int finalY = ts.p.y;

        if (finalX <= 240)
        {
          if (!dragMode)
          {
            // TAP: Calculate touched row and move cursor there
            int clampedY = constrain(finalY, CHAR_height, CHAR_height * 7);
            int touchedRow = (clampedY - CHAR_height) / CHAR_height;
            int currentRow = LCDML.MENU_getCursorPos();

            int steps = touchedRow - currentRow;
            if (steps != 0)
            {
              if (steps > 0) {
                for (int i = 0; i < steps; i++) LCDML.BT_down();
              }
              else {
                for (int i = 0; i < -steps; i++) LCDML.BT_up();
              }
            }
            LCDML.BT_enter();
          }
          // If it was a drag, do nothing (cursor already at final position)
        }

        touchActive = false;
        dragMode = false;
      }
    }
#endif

#if defined TOUCHMENU
    if (!touchActive)
    {
#endif

      if (ts.touch_ui_drawn_in_menu == false)
      {
        if (ts.keyb_in_menu_activated)
        {
          drawVirtualKeyboard();
          TouchButton::drawButton(GRID.X[5], GRID.Y[2], "V.KEYB.", "OFF", TouchButton::BUTTON_ACTIVE);
        }
        else
        {
          draw_menu_ui_icons();
        }
        ts.touch_ui_drawn_in_menu = true;
      }

      if (TouchButton::isPressed(GRID.X[5], GRID.Y[2]))
      {
        checkWebRemote();
        display.fillRect(0, GRID.Y[3], DISPLAY_WIDTH, DISPLAY_HEIGHT - GRID.Y[3], COLOR_BACKGROUND);
        display.console = false;
        ts.keyb_in_menu_activated = !ts.keyb_in_menu_activated;
        if (ts.keyb_in_menu_activated)
        {
          drawVirtualKeyboard();
          TouchButton::drawButton(GRID.X[5], GRID.Y[2], "V.KEYB.", "OFF", TouchButton::BUTTON_ACTIVE);
        }
        else
        {
          draw_menu_ui_icons();
          if (LCDML.MENU_getLayer() > last_menu_depth)
          {
            draw_back_touchbutton();
          }
        }
      }
      if (ts.keyb_in_menu_activated == false)
      {
        if (TouchButton::isPressed(GRID.X[0], GRID.Y[3]))
        {
          LCDML.OTHER_jumpToFunc(UI_func_voice_select);
        }
        else if (TouchButton::isPressed(GRID.X[1], GRID.Y[3]))
        {
          useq_open_page(0);           // SONG
        }
        else if (TouchButton::isPressed(GRID.X[2], GRID.Y[3]))
        {
          useq_open_page(2);           // PATT
        }
        else if (TouchButton::isPressed(GRID.X[3], GRID.Y[3]))
        {
          useq_open_page(3);           // LIVE
        }
        else if (TouchButton::isPressed(GRID.X[5], GRID.Y[3]))
        {
          if (seq_any_running())
          {
            handleStop();
          }
          else
          {
            handleStart();
          }
        }
        else if (TouchButton::isPressed(GRID.X[2], GRID.Y[5]))
        {
          display.setTextSize(2);
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          LCDML.OTHER_jumpToFunc(UI_func_load_performance);
        }
        else if (TouchButton::isPressed(GRID.X[3], GRID.Y[5]))
        {
          display.setTextSize(2);
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          LCDML.OTHER_jumpToFunc(UI_func_save_performance);
        }
        else if (TouchButton::isPressed(GRID.X[5], GRID.Y[5]))
        {
          LCDML.OTHER_jumpToFunc(UI_func_mixer);
        }
        else if (TouchButton::isPressed(GRID.X[0], GRID.Y[5]))// back button
        {
          LCDML.BT_quit();
        }

        // else if (TouchButton::isPressed(GRID.X[5], GRID.Y[4]))  // render audio instead of recording test
        // {
        //   toggleOutputMode();

        //   if (is_offline_mode == false)
        //     TouchButton::drawButton(GRID.X[5], GRID.Y[4], "MODE", "LIVE", TouchButton::BUTTON_NORMAL);
        //   else
        //     TouchButton::drawButton(GRID.X[5], GRID.Y[4], "MODE", "RENDER", TouchButton::BUTTON_ACTIVE);
        // }
      }
      ts.touch_ui_drawn_in_menu = true;

#if defined TOUCHMENU
    }
#endif

    if (ts.keyb_in_menu_activated) {
      handleTouchVirtualKeyboard();
    }
  }
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void handle_touchscreen_mixer()
{
  mixer_touch_update();
}

#include "effect/MultiBandCompressor.h" // Needed for MultiBandCompressor_UI_t struct definition

extern MultiBandCompressor_UI_t MultiBandUIparams;
extern AudioMultiBandCompressor MultiBandCompressor;

extern void drawSoloButton(int x, int y, bool is_soloed);

FLASHMEM void handle_touchscreen_multiband()
{
  if (numTouchPoints > 0 && !isButtonTouched) {
    int x = ts.p.x;
    int y = ts.p.y;

    uint8_t solo_mask = MultiBandUIparams.solo_mask;

    // Define touch areas for solo buttons based on their drawing coordinates
    const int solo_button_width_px = 19 * CHAR_width_small - 4;
    const int solo_button_height_px = 8 * CHAR_height_small + 2;

    const int band1_x_start_px = 8 * CHAR_width_small - 4;
    const int band1_y_start_px = 10 * CHAR_height_small - 5;

    const int band2_x_start_px = 28 * CHAR_width_small - 4;
    const int band2_y_start_px = 10 * CHAR_height_small - 5;

    const int band3_x_start_px = 8 * CHAR_width_small - 4;
    const int band3_y_start_px = 17 * CHAR_height_small - 5;

    const int band4_x_start_px = 28 * CHAR_width_small - 4;
    const int band4_y_start_px = 17 * CHAR_height_small - 5;

    const int band_x_starts[] = { band1_x_start_px, band2_x_start_px, band3_x_start_px, band4_x_start_px };
    const int band_y_starts[] = { band1_y_start_px, band2_y_start_px, band3_y_start_px, band4_y_start_px };

    for (uint8_t i = 0; i < 4; i++) {
      if (x > band_x_starts[i] && x < (band_x_starts[i] + solo_button_width_px) &&
        y > band_y_starts[i] && y < (band_y_starts[i] + solo_button_height_px)) {
        solo_mask ^= (1 << i);
        isButtonTouched = true;
        break; // Found the button, no need to check others
      }
    }

    // Check if all bands are soloed (all 4 bits are 1)
    if (solo_mask == 0b1111) {
      MultiBandUIparams.solo_mask = 0; // Turn off soloing if all are selected
    }
    else {
      MultiBandUIparams.solo_mask = solo_mask; // Update the solo mask
    }

    MultiBandCompressor.setUI(MultiBandUIparams);
    // Redraw solo buttons to reflect the updated state.
    drawSoloButton(8, 10, MultiBandUIparams.solo_mask & (1 << 0));
    drawSoloButton(28, 10, MultiBandUIparams.solo_mask & (1 << 1));
    drawSoloButton(8, 17, MultiBandUIparams.solo_mask & (1 << 2));
    drawSoloButton(28, 17, MultiBandUIparams.solo_mask & (1 << 3));
  }

  if (TouchButton::isPressed(GRID.X[0], GRID.Y[1] + 7))
  {
    _multiband_button(0, 1, 7);
  }
  draw_volmeters_multiband_compressor();
}

extern int temp_int;
extern uint8_t num_slices[2];
extern void draw_waveform_slice_editor(uint8_t sliceno);
extern void fill_slices();
extern void clear_slices();
extern bool slices_autoalign;
extern  uint16_t slices_scrollspeed;
extern uint8_t selected_slice_sample[2];
extern void print_sliced_status();
extern void check_and_print_sliced_message();

FLASHMEM void assign_free_slices_or_increment()
{
  if (num_slices[0] == 0 && selected_slice_sample[0] == 99)
  {
    num_slices[0] = 1;
    selected_slice_sample[0] = temp_int; // set sliced sample
    draw_button_on_grid(45, 23, "PLAY", "SLC", 0);
  }
  else if (num_slices[1] == 0 && selected_slice_sample[1] == 99 && selected_slice_sample[0] != 99 && selected_slice_sample[0] != temp_int)
  {
    num_slices[1] = 1;
    selected_slice_sample[1] = temp_int; // set sliced sample
    draw_button_on_grid(45, 23, "PLAY", "SLC", 0);
  }
  else if (selected_slice_sample[0] == temp_int && selected_slice_sample[0] != 99)
  {
    num_slices[0] = num_slices[0] * 2;
    if (num_slices[0] > 16)
    {
      clear_slices();
      num_slices[0] = 0;
      selected_slice_sample[0] = 99; // clear selected sliced sample 1
      draw_button_on_grid(45, 23, "PLAY", "SAMPLE", 0);
      //generic_temp_select_menu = 6;
      display.fillRect(CHAR_width_small * 26, 4 * CHAR_height_small - 2, 160, 39, COLOR_BACKGROUND);  //slices + scrollbar
    }
  }
  else if (selected_slice_sample[1] == temp_int && selected_slice_sample[1] != 99)
  {
    num_slices[1] = num_slices[1] * 2;
    if (num_slices[1] > 16)
    {
      clear_slices();
      num_slices[1] = 0;
      selected_slice_sample[1] = 99; // clear selected sliced sample 2
      draw_button_on_grid(45, 23, "PLAY", "SAMPLE", 0);
      //generic_temp_select_menu = 6;
      display.fillRect(CHAR_width_small * 26, 4 * CHAR_height_small - 2, 160, 39, COLOR_BACKGROUND);  //slices + scrollbar
    }
  }
  fill_slices();
  print_sliced_status();
  draw_waveform_slice_editor(99);
  check_and_print_sliced_message();
}

FLASHMEM void draw_loop_buttons()
{
  if (fm.sample_source == 2 || fm.sample_source == 3)
  {
    draw_button_on_grid(1, 23, "LOOP", "START", 1 + loop_start_button);
    draw_button_on_grid(9, 23, "LOOP", "END", 1 + loop_end_button);
  }
  else  if (fm.sample_source == 4)
  {
    draw_button_on_grid(1, 23, "LOOP", "START", 0);
    draw_button_on_grid(9, 23, "LOOP", "END", 0);
  }
}

extern void print_loop_data();

FLASHMEM void handle_touchscreen_slice_editor()
{
  if (numTouchPoints > 0)
  {
    if (check_button_on_grid(45, 23)) {
      previewWavSliceEditor();
    }

    if (check_button_on_grid(1, 23) && fm.sample_source > 1 && fm.sample_source < 4) //loop start
    {
      // draw_button_on_grid(1, 23, "LOOP", "START", 0);
      if (loop_start_button == false) {
        loop_start_button = true;
        loop_end_button = false;
        global_edit_state = 1;
        generic_temp_select_menu = 3;
      }
      else {
        loop_start_button = false;
        global_edit_state = 0;
      }
      draw_loop_buttons();
      print_loop_data();

    }
    else  if (check_button_on_grid(9, 23) && fm.sample_source > 1 && fm.sample_source < 4)  //loop end
    {
      draw_button_on_grid(9, 23, "LOOP", "END", 0);
      if (loop_end_button == false) {
        loop_end_button = true;
        loop_start_button = false;
        global_edit_state = 1;
        generic_temp_select_menu = 4;
      }
      else {
        loop_end_button = false;
        global_edit_state = 0;
      }
      draw_loop_buttons();
      print_loop_data();
    }

    if (check_button_on_grid(33, 23) && fm.sample_source == 4) // num slices
    {
      assign_free_slices_or_increment();
    }

    if (check_button_on_grid(25, 23) && fm.sample_source == 4) // auto align (slices only)
    {
      slices_autoalign = !slices_autoalign;
      draw_button_on_grid(25, 23, "AUTO", "ALIGN", 1 + slices_autoalign);
    }

    if (check_button_on_grid(17, 23)) // scrolling speed
    {
      slices_scrollspeed = slices_scrollspeed * 2;
      if (slices_scrollspeed > 512)
        slices_scrollspeed = 1;

      char buf[4] = { 0 };
      draw_button_on_grid(17, 23, "SCRSPD", itoa(slices_scrollspeed, buf, 10), 1);
    }
  }
}

FLASHMEM void handle_touchscreen_settings_button_test()
{
  static bool button_state = false;

  if (numTouchPoints > 0)
  {
    if (check_button_on_grid(42, 1))
    {
      draw_button_on_grid(42, 1, "TOUCH", button_state ? "OK" : "TEST", button_state ? 2 : 0);
      button_state = !button_state;
    }
  }
}

FLASHMEM void handle_touchscreen_test_touchscreen()
{
  if (numTouchPoints > 0)
  {
    if (check_button_on_grid(42, 1))
      sub_touchscreen_test_page_init();
    checkWebRemote();
    display.fillRect(ts.p.x, ts.p.y, 2, 2, COLOR_SYSTEXT);
    display.console = false;
  }
}

FLASHMEM void handle_page_with_touch_back_button()
{
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[5]) && seq.cycle_touch_element != 1) {// back button
    ui_back();   // a page's sub-view (the MIDI channels page's list) first
  }
}

uint16_t perf_load_options = 0xFFF;        // every part (perf_load_opt), the LXR Drums too
// PERF LOAD's LXR DRUMS (with LXR_DRUMS; the old LIVESEQ DATA place, else empty)
FLASHMEM void draw_lxrdrums_load_button()
{
#ifdef LXR_DRUMS
  TouchButton::drawButton(GRID.X[2], GRID.Y[3], "LXR", "DRUMS", bitRead(perf_load_options, perf_lxrdrums) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
#else
  TouchButton::clearButton(GRID.X[2], GRID.Y[3], COLOR_BACKGROUND);   // was LIVESEQ DATA: SEQ DATA loads all sequencer data
#endif
}
// PREVIEW on the load page: turning loads the performance shown (UI_func_load_performance)
bool perf_load_preview = false;

FLASHMEM void draw_all_performance_load_buttons()
{
  TouchButton::drawButton(GRID.X[0], GRID.Y[2], "DEXED", "", bitRead(perf_load_options, perf_dexed) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[1], GRID.Y[2], "MSYNTH", "", bitRead(perf_load_options, perf_msynth) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[2], GRID.Y[2], "EPIANO", "", bitRead(perf_load_options, perf_epiano) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[3], GRID.Y[2], "BRAIDS", "", bitRead(perf_load_options, perf_braids) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[4], GRID.Y[2], "CUST.", "SAMPLES", bitRead(perf_load_options, perf_samples) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[0], GRID.Y[3], "EFFECT", "SET.", bitRead(perf_load_options, perf_effects) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[1], GRID.Y[3], "SEQ.", "DATA", bitRead(perf_load_options, perf_seq) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
  draw_lxrdrums_load_button();
}

FLASHMEM void handle_load_performance(void)
{
  // ---------------- Row Y[2]: instance parts ----------------
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[2])) {
    perf_load_options ^= (1u << perf_dexed);
    TouchButton::drawButton(GRID.X[0], GRID.Y[2], "DEXED", "",
      bitRead(perf_load_options, perf_dexed) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[1], GRID.Y[2])) {
    perf_load_options ^= (1u << perf_msynth);
    TouchButton::drawButton(GRID.X[1], GRID.Y[2], "MSYNTH", "",
      bitRead(perf_load_options, perf_msynth) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[2], GRID.Y[2])) {
    perf_load_options ^= (1u << perf_epiano);
    TouchButton::drawButton(GRID.X[2], GRID.Y[2], "EPIANO", "",
      bitRead(perf_load_options, perf_epiano) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[3], GRID.Y[2])) {
    perf_load_options ^= (1u << perf_braids);
    TouchButton::drawButton(GRID.X[3], GRID.Y[2], "BRAIDS", "",
      bitRead(perf_load_options, perf_braids) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[4], GRID.Y[2])) {
    perf_load_options ^= (1u << perf_samples);
    TouchButton::drawButton(GRID.X[4], GRID.Y[2], "CUST.", "SAMPLES",
      bitRead(perf_load_options, perf_samples) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }

  // ---------------- Row Y[3]: data parts ----------------
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[3])) {
    perf_load_options ^= (1u << perf_effects);
    TouchButton::drawButton(GRID.X[0], GRID.Y[3], "EFFECT", "SET.",
      bitRead(perf_load_options, perf_effects) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[1], GRID.Y[3])) {
    perf_load_options ^= (1u << perf_seq);
    TouchButton::drawButton(GRID.X[1], GRID.Y[3], "SEQ", "DATA",
      bitRead(perf_load_options, perf_seq) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[3], GRID.Y[3])) {                                                          // NEW
    perf_load_options ^= (1u << perf_trio);                                                                  // NEW
    TouchButton::drawButton(GRID.X[3], GRID.Y[3], "TRIO", "",                                                 // NEW
      bitRead(perf_load_options, perf_trio) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);       // NEW
    return;                                                                                                   // NEW
  }                                                                                                           // NEW
  if (TouchButton::isPressed(GRID.X[4], GRID.Y[3])) {                                                          // NEW
    perf_load_options ^= (1u << perf_analog);                                                                 // NEW
    TouchButton::drawButton(GRID.X[4], GRID.Y[3], "ANALOG", "",                                               // NEW
      bitRead(perf_load_options, perf_analog) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);     // NEW
    return;                                                                                                   // NEW
  }                                                                                                           // NEW

#ifdef LXR_DRUMS
  if (TouchButton::isPressed(GRID.X[2], GRID.Y[3])) {
    perf_load_options ^= (1u << perf_lxrdrums);
    draw_lxrdrums_load_button();
    return;
  }
#endif
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[3])) {
    perf_load_options ^= (1u << perf_synthdrums);
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "SYNTH", "DRUMS",
      bitRead(perf_load_options, perf_synthdrums) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }

  // ---------------- Row Y[4]: utility ----------------
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[4])) {                        // PREVIEW
    perf_load_preview = !perf_load_preview;
    TouchButton::drawButton(GRID.X[0], GRID.Y[4], "PREVIEW", perf_load_preview ? "ON" : "OFF",
      perf_load_preview ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[4], GRID.Y[4])) {                        // NONE
    perf_load_options = 0;
    TouchButton::drawButton(GRID.X[0], GRID.Y[2], "DEXED",   "",        TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[1], GRID.Y[2], "MSYNTH",  "",        TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[2], GRID.Y[2], "EPIANO",  "",        TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[3], GRID.Y[2], "BRAIDS",  "",        TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[4], GRID.Y[2], "CUST.",   "SAMPLES", TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[0], GRID.Y[3], "EFFECT",  "SET.",    TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[1], GRID.Y[3], "SEQ",     "DATA",    TouchButton::BUTTON_NORMAL);
    draw_lxrdrums_load_button();
    TouchButton::drawButton(GRID.X[3], GRID.Y[3], "TRIO",    "",        TouchButton::BUTTON_NORMAL);   // NEW
    TouchButton::drawButton(GRID.X[4], GRID.Y[3], "ANALOG",  "",        TouchButton::BUTTON_NORMAL);   // NEW
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "SYNTH", "DRUMS", TouchButton::BUTTON_NORMAL);
    return;
  }
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[4])) {                        // ALL
    perf_load_options = 0xFFF;                                               // was 0xFF, 0x7FF
    TouchButton::drawButton(GRID.X[0], GRID.Y[2], "DEXED",   "",        TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[1], GRID.Y[2], "MSYNTH",  "",        TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[2], GRID.Y[2], "EPIANO",  "",        TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[3], GRID.Y[2], "BRAIDS",  "",        TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[4], GRID.Y[2], "CUST.",   "SAMPLES", TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[0], GRID.Y[3], "EFFECT",  "SET.",    TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[1], GRID.Y[3], "SEQ",     "DATA",    TouchButton::BUTTON_ACTIVE);
    draw_lxrdrums_load_button();
    TouchButton::drawButton(GRID.X[3], GRID.Y[3], "TRIO",    "",        TouchButton::BUTTON_ACTIVE);   // NEW
    TouchButton::drawButton(GRID.X[4], GRID.Y[3], "ANALOG",  "",        TouchButton::BUTTON_ACTIVE);   // NEW
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], "SYNTH", "DRUMS", TouchButton::BUTTON_ACTIVE);
    return;
  }
}

extern multisample_s msp[NUM_MULTISAMPLES];

FLASHMEM void print_msp_velocity_to_filter_button()
{
  char buf[6];
  if (msp[seq.active_multisample].velocity_to_filter == 0)
    TouchButton::drawButton(GRID.X[5], GRID.Y[0], "VEL>FLT", "OFF", TouchButton::BUTTON_ACTIVE);
  else
  {
    snprintf_P(buf, sizeof(buf), PSTR("%02d%%"), msp[seq.active_multisample].velocity_to_filter * 20);
    TouchButton::drawButton(GRID.X[5], GRID.Y[0], "VEL>FLT", buf, TouchButton::BUTTON_RED);
  }
}

FLASHMEM void handle_touchscreen_msp()
{
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[0])) {

    msp[seq.active_multisample].velocity_to_filter++;
    if (msp[seq.active_multisample].velocity_to_filter > 4)
      msp[seq.active_multisample].velocity_to_filter = 0;

    print_msp_velocity_to_filter_button();
  }
}

FLASHMEM void handle_touchscreen_sd_content_not_found() {
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[5])) {
    LCDML.MENU_goRoot();  // Go to main menu root
  }
}

extern void draw_song_arranger_switch_button();
extern void draw_song_arranger_button_states();
extern bool song_arranger_blink_state;



extern bool analog_synths_kb_open();
extern void analog_synths_toggle_keyboard();
extern void analog_synths_check_kb_instrument();

FLASHMEM void handle_touchscreen_analog_synths()
{
  // keyboard first, so held keys get their note-off before a possible toggle
  if (analog_synths_kb_open()) {
    handleTouchVirtualKeyboard();
    analog_synths_check_kb_instrument();
  }

  // V.KEYB / CLOSE toggle button
  if (TouchButton::isAreaPressed(AS_KB_BTN_X, AS_KB_BTN_Y, AS_KB_BTN_W, AS_KB_BTN_H)) {
    analog_synths_toggle_keyboard();
  }
}
