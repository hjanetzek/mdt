#ifndef _TOUCH_H
#define _TOUCH_H

#include "config.h"

#if defined RA_TOUCH_FT5XX6
#ifndef TS_POINT_DEFINED
#define TS_POINT_DEFINED
struct TS_Point {
  int16_t x, y;
  TS_Point() : x(0), y(0) {}
  TS_Point(int16_t x0, int16_t y0) : x(x0), y(y0) {}
};
#endif
#endif

#if defined RA_TOUCH_FT5XX6 && defined RA_DISPLAY
#include "display/ft5xx6_touch.h"
#elif defined RA_DISPLAY
#include <display/GSL1680.h>
extern GSL1680 touch;
#elif defined CAPACITIVE_TOUCH_DISPLAY
#include "display/Adafruit_FT6206.h"
extern Adafruit_FT6206 touch;
#elif defined ESP_DISPLAY
#include "esp_touch.h"
extern esp_touchscreen touch;
#elif defined GENERIC_DISPLAY
#include "display/XPT2046_Touchscreen.h"
extern XPT2046_Touchscreen touch;
#endif


enum Dexed_ADSR {
  DXD_ATTACK = 0,
  DXD_DECAY,
  DXD_SUSTAIN,
  DXD_RELEASE
};

typedef struct dexed_live_mod_s
{
  int8_t active_button = 0;
  int8_t orig_adsr_values[NUM_DEXED][4][6];
  int8_t live_adsr_values[NUM_DEXED][4]; // -50 to +50 ADSR live mod
} dexed_live_mod_t;

typedef struct ts_s
{
  uint8_t virtual_keyboard_octave = 3;
  uint8_t virtual_keyboard_instrument = VK_DEXED0;
  uint8_t virtual_keyboard_midi_channel = 1;
  uint8_t virtual_keyboard_velocity = 120;
  uint8_t msp_peak[NUM_MULTISAMPLES];
  uint8_t current_virtual_keyboard_display_mode = 0;   // 0=keys 1=pads 
  uint8_t previous_virtual_keyboard_display_mode = 99; // 0=keys 1=pads 
  uint8_t virtual_keyboard_view_mode = 0;   // 0=10 keys, 1=15 keys, 2=20 keys

  TS_Point p;

  uint32_t virtual_keyboard_state_white = 0;
  uint32_t virtual_keyboard_state_black = 0;

  uint8_t displayed_peak[21]; // volmeter peak levels, currently displayed level
  uint8_t old_helptext_length[3];
  bool touch_ui_drawn_in_menu = false;
  bool keyb_in_menu_activated = false;
  uint8_t fav_buttton_state = 0;
} ts_t;

// The first finger is ts.p, as everywhere. The 2nd to 4th one are only for the
// virtual keyboard: filled by the touch driver, read with touch_point().
typedef struct { int16_t x, y; } touch_xy_t;
extern touch_xy_t touch_more[3];
uint8_t touch_point_count();                 // 0..4
touch_xy_t touch_point(uint8_t n);

// (Touch)File Manager

typedef struct fm_s
{
  uint8_t wav_recorder_mode = 0;

  uint8_t sample_source = 0; // 0 = SD, 1 = UNUSED, 2 = MSP1, 3 = MSP2, 4 = PSRAM
  uint8_t active_window = 0; // 0 = left window (SDCARD) , 1 = PSRAM
  uint16_t sd_sum_files = 0;
  uint8_t sd_cap_rows;
  uint8_t sd_folder_depth = 0;
  uint16_t sd_selected_file = 0;
  uint16_t sd_skip_files = 0;
  uint8_t sd_mode = 0;
  bool sd_is_folder;
  bool sd_parent_folder = false;
  String sd_new_name;
  String sd_full_name;
  String sd_prev_dir;
  String sd_temp_name;

  uint16_t psram_sum_files = 0;
  uint16_t psram_cap_rows;
  uint16_t psram_selected_file = 0;
  uint16_t psram_skip_files = 0;
  bool SD_CARD_READER_EXT;
} fm_t;


static constexpr int TOUCH_MAX_REFRESH_RATE_MS = 10;

typedef void (*TouchFn)();

void draw_back_touchbutton();

void registerTouchHandler(TouchFn touchFn);
void unregisterTouchHandler(void);
TouchFn getCurrentTouchHandler(void);
void updateTouchScreen();
uint16_t ColorHSV(uint16_t hue, uint8_t sat, uint8_t val);

// RAM string versions
FLASHMEM void helptext_l(const char* str);
FLASHMEM void helptext_r(const char* str);
FLASHMEM void helptext_c(const char* str);

// Flash string versions  
FLASHMEM void helptext_l(const __FlashStringHelper* str);
FLASHMEM void helptext_r(const __FlashStringHelper* str);
FLASHMEM void helptext_c(const __FlashStringHelper* str);

// OLED-only helptext (does not touch the TFT)
FLASHMEM void helptext_oled(const char* str, uint8_t position);
FLASHMEM void helptext_oled_l(const char* str);
FLASHMEM void helptext_oled_r(const char* str);
// both OLEDs at once (MAM boards; nothing without OLED_DISPLAYS):
//   left:  what a push of the left encoder does (NULL: unchanged); its second
//          line START / STOP SEQ. is added by helptext_oled()
//   right: two lines of 10 characters (size 2 text), r1 = what is selected,
//          r2 = its value; edit = true puts "> " before the value
// Only a changed text is sent to an OLED.
FLASHMEM void oled_info(const char* left, const char* r1, const char* r2, bool edit = false);

void update_latch_button();
void draw_back_touchbutton();
void draw_loop_buttons();
void print_file_manager_buttons();
void handle_page_with_touch_back_button();
void print_file_manager_active_border();
uint16_t RGB24toRGB565(uint8_t r, uint8_t g, uint8_t b);
void handle_touchscreen_braids(void);
void handle_touchscreen_cv_screen(void);
void handle_touchscreen_noisemaker(void);
void handle_touchscreen_mixer();
void handle_touchscreen_microsynth();
void handle_touchscreen_voice_select();
void handle_touchscreen_multiband();
void handle_touchscreen_menu();
void handle_touchscreen_test_touchscreen();
void handle_touchscreen_slice_editor();
void handle_touchscreen_settings_button_test();
void handle_touchscreen_file_manager();
void handle_touchscreen_custom_mappings();
void handle_touchscreen_drums();
void handle_load_performance();
void draw_lxrdrums_load_button();   // the load page's LXR DRUMS (LXR_DRUMS; else the place cleared)
void handle_touchscreen_granular();
void handle_touchscreen_msp();
void handle_touchscreen_sd_content_not_found();

extern uint8_t prev_chord_key_state[128];
extern bool chord_arranger_indicators_dirty;

#endif
