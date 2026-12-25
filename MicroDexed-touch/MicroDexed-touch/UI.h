/*
   MicroDexed-touch

   MicroDexed is a port of the Dexed sound engine
   (https://github.com/asb2m10/dexed) for the Teensy-3.5/3.6/4.x with audio shield.
   Dexed ist heavily based on https://github.com/google/music-synthesizer-for-android

   (c)2018-2021 H. Wirtz <wirtz@parasitstudio.de>

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software Foundation,
   Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA
*/

#ifndef _UI_H_
#define _UI_H_

// the options (NEW_INTERFACE ...) must be known before the menu count below
#include "config.h"

// highest menu id (UI.cpp, LCDML_add): every id 0.._LCDML_DISP_cnt is set up
#if defined MUSIKANDMORE
  #if defined NEW_INTERFACE
    #define _LCDML_DISP_cnt 71  // + the hidden page of the new interface (after Save LXR Kit)
  #else
    #define _LCDML_DISP_cnt 70  // = the highest menu ID (Save LXR Kit, last in menu order); the library registers entries up to it
  #endif
#else
  #if defined NEW_INTERFACE
    #define _LCDML_DISP_cnt 66
  #else
    #define _LCDML_DISP_cnt 65
  #endif
#endif


#define SCREENSAVER_INTERVAL_MS 40  // 25Hz refresh rate
#define SCREENSAVER_STAY_TIME 1100  
#define SCREENSAVER_FADE_TIME 25    // 1s @ 25Hz rate
#define SCREENSAVER_BRIGHTNESS_STEP (255/SCREENSAVER_FADE_TIME)
#define SCREENSAVER_MAX_COUNTHUE 359

#include "touchbutton.h"
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif
#include "MD_REncoder.h"
#include "midi_player/MD_MIDIFile.h"

#define MIDI_CHANNEL_ABSENT     255 // no instrument



struct ScopeSettings {
  bool enabled;
  uint16_t x;
  uint16_t y;
  uint16_t w;
  uint16_t h;
  bool onlyDrawWhenRunning;
};


void splash_draw_header();
void splash_draw_D();
void splash_draw_reverseD();
void splash_draw_X(uint8_t c);
void draw_logo2(uint8_t yoffset, uint8_t progress = 10);
void setCursor_textGrid(uint8_t pos_x, uint8_t pos_y);
void setCursor_textGrid_small(uint8_t pos_x, uint8_t pos_y);

void previewWavSliceEditor();
void previewWavFilemanager();

void getNoteName(char* noteName, uint8_t noteNumber);
// MIDI mappings (midi_cc_mapping.h, included by UI.cpp): MIDI CC -> instrument
// parameters (list: midi_cc_params.h), auto-learn, the MIDI MAPPINGS page
bool scc_handle_midi_cc(uint8_t channel, uint8_t cc, uint8_t value); // true = CC consumed
bool mm_learn_note(uint8_t channel, uint8_t note);                   // true = consumed by MIDI learn
bool mm_learn_cc(uint8_t channel, uint8_t cc);                       // true = consumed by MIDI learn
void mm_handle_touch(void);
void update_midi_learn_button();
bool touch_button_back_page();
bool system_settings_page_open();
bool legacy_touch_button_back_page();
// the back push (the left encoder, also My Kontrol's and the Jam's through
// virtual_input; the screen's BACK button, the ESP display's EXIT, the RA
// panel's left button): a page with an open sub-view closes that first (the
// MIDI channels page's list), else the page is left (LCDML.BT_quit())
void ui_back(void);
void draw_button_on_grid(uint8_t x, uint8_t y, const char* t1, const char* t2, uint8_t color);
void show_no_grid(uint8_t pos_y, uint8_t pos_x, uint8_t field_size, long num);
void show_no_grid(int pos_y, int pos_x, uint8_t field_size, const char* str);
uint8_t midiNoteToSampleNote(uint8_t note);
const char* get_drum_name_from_note(uint8_t note);
//void seq_print_single_velocity_step(uint8_t step, int color);
void resetScreenTimer();
void continueWavRecording();
void recorder_service();
ScopeSettings& getCurrentScopeSettings(void);
void loadDexedOrigADSR(int instance);


void UI_func_dexed_audio(uint8_t param);
void UI_func_dexed_controllers(uint8_t param);
void UI_func_dexed_setup(uint8_t param);
void UI_func_information(uint8_t param);
void UI_func_cv_page(uint8_t param);
void UI_func_noisemaker(uint8_t param);
void UI_func_master_effects(uint8_t param);
void UI_func_braids(uint8_t param);
void UI_func_set_multisample_name(uint8_t param);
void UI_func_set_braids_name(uint8_t param);
void UI_func_set_voice_name(uint8_t param);
void UI_func_multiband_dynamics(uint8_t param);
void UI_func_recorder(uint8_t param);
void recorder_meter();
void UI_func_file_manager(uint8_t param);
void UI_func_custom_mappings(uint8_t param);
void UI_func_microsynth(uint8_t param);
// void UI_func_seq_pattern_editor(uint8_t param);
// void UI_func_seq_vel_editor(uint8_t param);
void UI_func_drums(uint8_t param);
void UI_func_voice_group_config(uint8_t param);
void UI_func_MultiSamplePlay(uint8_t param);
void UI_func_set_performance_name(uint8_t param);
void UI_func_volume(uint8_t param);
void UI_func_mixer(uint8_t param);
void UI_func_sidechain(uint8_t param);
void UI_func_load_performance(uint8_t param);
void UI_func_save_performance(uint8_t param);
void UI_func_midi_channels(uint8_t param);
void UI_func_sd_content_not_found(uint8_t param);
void UI_func_system_settings(uint8_t param);
void UI_func_voice_select(uint8_t param);
void UI_func_voice_editor(uint8_t param);
void UI_voice_select_apply_midi_redraw(void);
void UI_func_sysex_receive_bank(uint8_t param);
void UI_func_epiano(uint8_t param);
void UI_func_slice_editor(uint8_t param);
void UI_func_midiplayer(uint8_t param);
void UI_func_test_touchscreen(uint8_t param);
void UI_func_sound_intensity(uint8_t param);
void UI_func_filter_resonance(uint8_t param);
void UI_func_filter_cutoff(uint8_t param);
void UI_func_granular(uint8_t param);
void UI_func_encoder_address_setup(uint8_t param);
void UI_func_mam_info(uint8_t param);
void UI_bluetooth_status_cache_invalidate(void);
void UI_func_bluetooth_devices(uint8_t param);
void UI_refresh_bluetooth_status(void);
void UI_func_ambient_garden(uint8_t param);
void UI_func_unified_sequencer(uint8_t param);   // the sequencer (unified_seq_ui.cpp)

// ---- NEW_INTERFACE hooks (new_ui.h). With the option off (or not compiled
// in) they do nothing, so the classic menu behaves as before.
enum : uint8_t { NI_DIR_NONE = 0, NI_DIR_UP, NI_DIR_DOWN, NI_DIR_LEFT, NI_DIR_RIGHT };
#ifdef NEW_INTERFACE
void UI_func_ni_main(uint8_t param);
bool ni_enabled();          // switched on in the system settings
bool ni_page_active();      // the new interface is the running page
bool ni_menu_redirect();    // lcdml_menu_display(): open the new interface instead of the text menu
bool ni_boot_jump();        // setup(): start on the new interface (true if it did)
void ni_boot_done();        // end of setup(): from now on the menu redirects
void ni_pad(uint8_t dir);   // lcdml_menu_control(): direction of a gamepad / button event
#else
inline bool ni_enabled() { return false; }
inline bool ni_page_active() { return false; }
inline bool ni_menu_redirect() { return false; }
inline bool ni_boot_jump() { return false; }
inline void ni_boot_done() {}
inline void ni_pad(uint8_t) {}
#endif

void setup_ui(void);
#if defined SMFPLAYER
void midiCallback(midi_event* pev);
#endif
uint8_t count_omni();
uint8_t count_midi_channel_duplicates(bool find_first);
void print_smf_parameters();
void selectSample(uint8_t sample);
void update_seq_speed();
void mb_set_master();
bool load_performance_and_check_midi(uint8_t perf);
void setup_screensaver(void);
// the screensaver is showing (e.g. a port lets the display sleep then)
bool ui_screensaver_running(void);
void print_voice_settings_in_dexed_voice_select(bool fullrefresh_text, bool fullrefresh_values);
void print_voice_select_fav_search_button();
void sub_touchscreen_test_page_init();
void border3_large();
void border3_large_clear();
void microsynth_refresh_lower_screen_static_text();
void microsynth_refresh_lower_screen_dynamic_text();
void panic_dexed_current_instance();
void printLiveModButtons(void);
void printLiveModButton(int8_t button); // 0 - 3 ADSR
void drawVoiceNameButton();
void reset_live_modifiers();
void reset_live_modifier(uint8_t step);
const bool isCustomSample(const uint8_t index);
void print_empty_spaces(uint8_t spaces, bool clear_background);
void print_voice_select_default_help();
void mixer_touch_update(void);   // mixer page: touch, meters, live level sync
void mixer_command(const char* args, char* reply, size_t size);   // test aid: the mixer page's strips (control command "mixer")
void draw_volmeters_multiband_compressor();
void save_favorite(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);
void _print_panbar_value(uint8_t input_value);

void draw_algo(bool forceDraw = false);
uint8_t get_algo();
void set_algo(uint8_t value);

#ifdef MIDI_ACTIVITY_LIGHTS
void set_midi_led_pins();
#endif

const EncoderEvents getEncoderEvents(uint8_t id);

#define MAX_CC_DEST 15
PROGMEM static const uint8_t cc_dest_values[MAX_CC_DEST] = { 7, 10, 20, 21, 22, 23, 24,
// 25,
26, 27, 32, 91, 200, 201, 202, 203 };

PROGMEM static const char noteNames[12][3] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

enum {
  ENC_R = 0,
  ENC_L = 1
};

// NOTES > UI REMOTE BUTTONS and MIDI CC > SEQUENCER + REMOTE BUTTONS
// (names: cc_names_UI_mapping in UI.cpp, same order). 200-203: sequencer
// transport and panic (handle_transport_note / _cc in MicroDexed-touch.ino);
// the old "START" (25) did nothing and now is PLAY/STOP (200).
#define NUM_UI_DEST 11
PROGMEM static const uint8_t cc_dest_values_UI_mapping[NUM_UI_DEST] = { 20, 21, 22, 23, 24, 26, 27, 200, 202, 201, 203 };

bool ui_has_editors();
int16_t ui_get_led_ring_value();
int16_t ui_get_led_ring_min();
int16_t ui_get_led_ring_max();

// a page's own source for the right LED ring (UI.cpp update_right_led_ring()):
// returns 1 = nothing to show, 2 = value / minVal / maxVal set. Set in the
// page's setup, NULL in its close; only used while that page is shown.
typedef uint8_t (*led_ring_source_fn)(int16_t& value, int16_t& minVal, int16_t& maxVal);
void set_led_ring_source(led_ring_source_fn fn);

void setModeColor(uint8_t selected_option);
void print_small_intbar(uint8_t x, uint8_t y, uint8_t input_value, uint8_t selected_option, boolean show_bar, boolean show_zero);
extern volatile bool voice_select_needs_redraw;

void UI_func_trio(uint8_t param);
void UI_func_analog(uint8_t param);
void UI_func_analog_synths(uint8_t param);
void UI_func_lxr_drums(uint8_t param);      // LXR Drums (LXR_DRUMS; lxr_drums/lxrdrums_page.h)
void UI_func_plugins(uint8_t param);        // Synth Plugins (SYNTH_PLUGINS; plugins/plugins_page.h)
void UI_func_lxr_kits(uint8_t param);
void UI_func_save_lxr_kit(uint8_t param);
// Seed TRIO/ANALOG with a default preset when the oscillator struct is still
// all-zero (e.g. before the user opens the Analog Synths page and before
// any performance has been loaded). Defined in UI.cpp.
// inst: 0 = TRIO 1 / ANALOG 1, 1 = TRIO 2 / ANALOG 2
void as_apply_trio_preset(uint8_t inst, uint8_t idx);
void as_apply_analog_preset(uint8_t inst, uint8_t idx);
void update_analog_synths_activity();
// Note-on-only activity pulses for the Analog Synths page.
// Set to 1 by handleNoteOn() in MicroDexed-touch.ino; consumed and cleared
// by update_analog_synths_activity() in UI.cpp.
// (one per instance)
extern volatile uint8_t as_trio_noteon_pulse[NUM_TRIO_INST];
extern volatile uint8_t as_analog_noteon_pulse[NUM_ANALOG_INST];
extern int8_t as_trio_act[NUM_TRIO_INST];
extern int8_t as_analog_act[NUM_ANALOG_INST];
// the instance the Analog Synths page shows (0 / 1), switched by a long press of ENC_R
extern uint8_t as_inst;

#if defined OLED_DISPLAYS
FLASHMEM void mam_show_code_on_right_oled(const char* code);
FLASHMEM void mam_clear_right_oled(void);
#endif

#endif //_UI_H_
