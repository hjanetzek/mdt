/*
   MicroDexed-touch

   MicroDexed is a port of the Dexed sound engine
   (https://github.com/asb2m10/dexed) for the Teensy-3.5/3.6/4.x with audio shield.
   Dexed ist heavily based on https://github.com/google/music-synthesizer-for-android

   (c)2018-2021 H. Wirtz <wirtz@parasitstudio.de>
   (c)2022-2026 H. Wirtz <wirtz@parasitstudio.de>, M. Koslowski <positionhigh@gmx.de>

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

//#ifndef _UI_HPP_
#define _UI_HPP_

#include "UI.h"
#include <LCDMenuLib2.h>
#include <Regexp.h>
#include "disp_plus.h"
#include "effect/effect_modulated_delay.h"
#include "effect/effect_stereo_mono.h"
#include "effect/effect_platervbstereo.h"
#include "effect/effect_stereo_panorama.h"
#include "effect_delay_ext8.h"
#include "effect_midside.h"
#include "effect/effect_mono_stereo.h"
#include "effect/effect_gate.h"
#include "template_mixer.hpp"
#include "drumset.h"
#include "sequencer.h"
#include "touch.h"
#include "splash_image.h"
#include "dexed_sd.h"
#include "screensaver.h"
#include "scope.h"
#include "psramloader.h"
#include "PitchSamplePlayer.h"
#include "microsynth.h"
#include "noisemaker.h"
#include "effect/MultiBandCompressor.h" 
#include <ArduinoJson.h>

#include "ambient/ambient_garden.h"

#include "sequencer/unified_seq_page.h"
#include "sequencer/unified_seq_tools.h"
#include "sequencer/unified_seq_input.h"
#include "audio_benchmark.h"
#include "sequencer/unified_seq_transport.h"

#include "analog/synth_trio.h"
#include "analog/synth_analog.h"
#include "analog/trio.h"
#include "analog/analog.h"
#include "analog/trio_engine.h"
#include "analog/analog_engine.h"

extern trio_t   trio_osc[NUM_TRIO_INST];
extern analog_t analog_osc[NUM_ANALOG_INST];
extern bool global_edit_state;

#ifdef RA_DISPLAY
#include "ui_ra_panel.h"
#endif

#include "virtualkeyboard.h"
#include <synth_braids.h>
#include "braids.h"
#include "synth_mda_epiano.h"
#include "midi_devices.h"
#include "effect/effect_dynamics.h"
#include "TeensyTimerTool.h"
#ifdef MIDI_DEVICE_USB_HOST
#include <USBHost_t36.h>
#include "config.h"
#include "virtualtypewriter.h"
#endif

using namespace TeensyTimerTool;
extern bool virtual_typewriter_active;

// File Manager: highlights the next PSRAM CUSTOM slot target during COPY > PSRAM
static int16_t fm_psram_copy_target = -1; // -1 = none, otherwise 0..(customSlots-1)

// SMF Player - to avoid duplicated notes
#if defined SMFPLAYER
static uint8_t smf_last_noteon_note[16] = { 255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255 };
#endif

//globals for combined encoder text input and touch typewriter

#include "virtualtypewriter.h"

#ifdef GRANULAR
#include "granular.h"
// Global granular parameters
extern granular_params_t granular_params;
extern AudioFilterBiquad granular_filter_l;
extern AudioFilterBiquad granular_filter_r;
#endif

// Editable string and length
char edit_string_global[FILENAME_LEN];
uint8_t edit_len_global;

// Cursor position in the string
uint8_t edit_pos_global;

// Flag for edit mode
bool edit_mode_global;

#if defined APC
#include "apc.h"
extern uint8_t APC_MODE;
extern uint8_t apc_scroll_message;
#endif

extern void checkWebRemote();

extern bool touch_ic_found;
extern AudioSynthEPiano ep;
extern JoystickController joysticks[];
extern bool remote_active;
extern bool back_button_touch_page_check_and_init_done;
extern void set_dexed_delay_level(uint8_t delay_no, uint8_t instance, uint8_t level);
extern void handleStart(void);
extern void handleStop(void);
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);

bool chord_arranger_indicators_dirty = false;

// sidechains
extern uint8_t sidechain_sample_number;
extern int sidechain_speed;
extern bool sidechain_active;
extern uint8_t sidechain_steps;

struct DxPoolSettings {
  uint8_t pool;
  uint8_t bank;
  uint8_t voice;
  uint8_t transpose;
};

File frec;
elapsedMillis gamepad_millis;
int gamepad_accelerate;

uint8_t gamepad_last_dir;

uint8_t GAMEPAD_UP_0 = 127;
uint8_t GAMEPAD_UP_1 = 0;
uint8_t GAMEPAD_DOWN_0 = 127;
uint8_t GAMEPAD_DOWN_1 = 255;
uint8_t GAMEPAD_RIGHT_0 = 255;
uint8_t GAMEPAD_RIGHT_1 = 127;
uint8_t GAMEPAD_LEFT_0 = 0;
uint8_t GAMEPAD_LEFT_1 = 127;
uint32_t GAMEPAD_SELECT = 256;
uint32_t GAMEPAD_START = 512;
uint32_t GAMEPAD_BUTTON_A = 2;
uint32_t GAMEPAD_BUTTON_B = 1;

uint32_t gamepad_buttons_neutral;
uint8_t gamepad_0_neutral;
uint8_t gamepad_1_neutral;

uint8_t previous_scroll_position = 255;
uint8_t fade_text = 255;

bool lastWasCustomSample = false;
bool drumScreenActive = false;

bool force_menu_full_redraw = true;

// Chord Arranger: live key‑press state (0 = off, 1 = on)

#ifdef MIDI_ACTIVITY_LIGHTS
uint8_t LED_MIDI_IN = 40;
uint8_t LED_MIDI_OUT = 36;
#endif 

extern uint8_t external_psram_size;
uint32_t psram_free_bytes = 0;
PsramLoader sampleLoader(psram_free_bytes);

void UI_func_i2c_scanner(uint8_t param);

void UI_func_unified_sequencer(uint8_t param);

#if defined ESP_DISPLAY
espdisplay display(0);
extern void sendVolumeIconsMode(bool);
extern void sendGlowStop();
#elif defined RA_DISPLAY

RA8875 display = RA8875(TFT_CS, 255, TFT_MOSI, TFT_SCK, TFT_MISO);
// CS RST mosi_pin sclk miso_pin
#elif defined GENERIC_DISPLAY
ILI9341_t3n display(TFT_CS, TFT_DC, TFT_RST, TFT_MOSI, TFT_SCK, TFT_MISO);
#else
ILI9341_t3n display(TFT_CS, TFT_DC, TFT_RST, TFT_MOSI, TFT_SCK);
#endif

MD_REncoder ENCODER[NUM_ENCODER]{ MD_REncoder(ENC_R_PIN_B, ENC_R_PIN_A), MD_REncoder(ENC_L_PIN_B, ENC_L_PIN_A) };

#if defined SMFPLAYER
MD_MIDIFile SMF;
#endif

uint8_t activeSample;
uint8_t generic_temp_select_menu;
uint8_t generic_menu;
bool generic_full_draw_required = false;
uint8_t num_slices[2] = { 0,0 };
uint8_t selected_slice_sample[2] = { 99,99 };
uint32_t slice_start[2][16];
uint32_t slice_end[2][16];
uint16_t slices_scrollspeed = 1;
bool slices_autoalign = true;

bool remote_touched;
volatile bool voice_select_needs_redraw = false;

extern int menuhelper_previous_val;
bool check_and_confirm_midi_channels;

extern AudioFilterStateVariable global_delay_filter[2];
extern AudioMixer<4> global_delay_filter_mixer[NUM_DEXED];

bool multiband_confirm = false;
bool multiband_active = false;

extern AudioMixer<4> mb_mixer_l;
extern AudioMixer<4> mb_mixer_r;
extern AudioMixer<3> finalized_mixer_r;
extern AudioMixer<3> finalized_mixer_l;

#ifdef AUDIO_DEVICE_USB
AudioOutputUSB usb1;
AudioConnection patchCordUsbL(finalized_mixer_l, 0, usb1, 1);
AudioConnection patchCordUsbR(finalized_mixer_r, 0, usb1, 0);
#endif

#ifndef MCP_CV
AudioOutputSPDIF3 spdif3; // enable S/PDIF by default
AudioConnection patchCord_spdif_L(finalized_mixer_l, 0, spdif3, 1); //enable S/PDIF OUTPUT BY DEFAULT
AudioConnection patchCord_spdif_R(finalized_mixer_r, 0, spdif3, 0);
#endif

extern AudioAnalyzePeak mb_before_l;
extern AudioAnalyzePeak mb_before_r;
extern AudioAnalyzePeak mb_after_l;
extern AudioAnalyzePeak mb_after_r;

#define _LCDML_DISP_cols display_cols
#define _LCDML_DISP_rows display_rows

#define _LCDML_DISP_cfg_cursor 0xda // cursor Symbol
#define _LCDML_DISP_cfg_scrollbar 1 // enable a scrollbar

extern PeriodicTimer sequencer_timer;

#if defined RA_DISPLAY && !defined RA_TOUCH_FT5XX6
GSL1680 touch;
#elif defined RA_DISPLAY &&  defined RA_TOUCH_FT5XX6
extern FT5xx6_Touch touch;
#elif defined ESP_DISPLAY
esp_touchscreen touch(0);
#elif defined GENERIC_DISPLAY
XPT2046_Touchscreen touch(TFT_TOUCH_CS);
#elif defined CAPACITIVE_TOUCH_DISPLAY
Adafruit_FT6206 touch = Adafruit_FT6206();
#endif

extern SdVolume volume;
elapsedMillis record_timer;
uint16_t record_x_pos;

extern config_t configuration;
extern void set_volume(uint8_t v, uint8_t m);
extern void generate_version_string(char* buffer, uint8_t len);
extern float midi_volume_transform(uint8_t midi_amp);
extern float volume_transform(float amp);
extern uint8_t selected_instance_id;
extern char receive_bank_filename[FILENAME_LEN];
extern uint8_t get_song_length(void);
extern uint8_t microsynth_selected_instance;
extern AudioMixer<2> microsynth_mixer_reverb;
extern void stop_all_drum_slots();
extern void dac_mute(void);
extern void dac_unmute(void);
extern fm_t fm;
extern custom_midi_map_t custom_midi_map[NUM_CUSTOM_MIDI_MAPPINGS];
extern dexed_live_mod_t dexed_live_mod;
extern AudioRecordQueue record_queue_l;
extern AudioRecordQueue record_queue_r;
extern char filename[CONFIG_FILENAME_LEN];
extern uint8_t remote_MIDI_CC;
extern uint8_t remote_MIDI_CC_value;

#if NUM_DRUMS > 0
#include "drums.h"
extern uint8_t drum_midi_channel;
extern uint8_t slices_midi_channel;
extern uint8_t synth_drums_midi_channel;
#include "lxr_drums/lxrdrums.h"   // LXR Drums (LXR_DRUMS): channels, mixer, page state
#include "plugins/plugins.h"       // synth plugin slots (SYNTH_PLUGINS): channels, page state
#include "engines.h"               // the synth engines: names, channels, pages (port/ENGINES_PLAN.md)
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
#endif

extern sequencer_t seq;
extern multisample_t msp[NUM_MULTISAMPLES];
extern multisample_zone_t msz[NUM_MULTISAMPLES][NUM_MULTISAMPLE_ZONES];

#include "voice_categories.h"
void find_next_matching_voice();
void find_previous_matching_voice();
void update_category_buttons_for_new_voice();

// FX
extern AudioSynthWaveform* chorus_modulator[NUM_DEXED];
extern AudioMixer<DELAY_MIX_CH_MAX>* global_delay_in_mixer[2];
extern AudioMixer<2>* delay_fb_mixer[NUM_DEXED];

#ifdef PSRAM
extern AudioEffectDelayExternal8* delay_fx[2];
#else
extern AudioEffectDelay* delay_fx[2];
#endif

extern AudioMixer<2>* delay_mixer[NUM_DEXED];

extern AudioMixer<2> dexed_chorus_mixer_r[NUM_DEXED];
extern AudioMixer<2> dexed_chorus_mixer_l[NUM_DEXED];

extern AudioEffectMonoStereo* dexed_mono2stereo[NUM_DEXED];
extern AudioEffectMonoStereo* delay_mono2stereo[NUM_DEXED];

extern AudioAnalyzePeak microdexed_peak_0;
extern AudioAnalyzePeak microdexed_peak_1;
#if (NUM_DEXED>2)
extern AudioAnalyzePeak microdexed_peak_2;
extern AudioAnalyzePeak microdexed_peak_3;
#endif

extern AudioAnalyzePeak ep_peak_l;
extern AudioAnalyzePeak ep_peak_r;
extern AudioAnalyzePeak microsynth_peak_osc_0;
extern AudioAnalyzePeak microsynth_peak_osc_1;
extern AudioAnalyzePeak braids_peak_l;
extern AudioAnalyzePeak braids_peak_r;
extern AudioAnalyzePeak drum_mixer_peak_l;
extern AudioAnalyzePeak drum_mixer_peak_r;
extern AudioAnalyzePeak reverb_return_peak_l;
extern AudioAnalyzePeak reverb_return_peak_r;
extern AudioAnalyzePeak delay_in_peak[2];
extern AudioAnalyzePeak reverb_in_peak_l;
extern AudioAnalyzePeak reverb_in_peak_r;

// #ifdef GRANULAR
// extern AudioMixer<11> reverb_mixer_r;
// extern AudioMixer<11> reverb_mixer_l;
// #else
// extern AudioMixer<10> reverb_mixer_r;
// extern AudioMixer<10> reverb_mixer_l;
// #endif

extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_r;
extern AudioMixer<REVERB_MIX_CH_MAX> reverb_mixer_l;

extern microsynth_t microsynth[NUM_MICROSYNTH];

extern braids_t braids_osc;
extern AudioSynthBraids* synthBraids[NUM_BRAIDS];
extern AudioMixer<NUM_BRAIDS> braids_mixer;
extern AudioMixer<2> braids_mixer_reverb;

extern AudioEffectPlateReverb reverb;

extern AudioEffectStereoPanorama ep_stereo_panorama;
extern AudioSynthWaveform ep_chorus_modulator;
extern AudioMixer<2> ep_chorus_mixer_r;
extern AudioMixer<2> ep_chorus_mixer_l;
extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_r;
extern AudioMixer<MASTER_MIX_CH_MAX> master_mixer_l;

extern AudioEffectStereoMono stereo2mono;
extern AudioAnalyzePeak master_peak_r;
extern AudioAnalyzePeak master_peak_l;

extern char sd_string[display_cols + 1];
extern char g_voice_name[NUM_DEXED][VOICE_NAME_LEN];
extern char g_bank_name[NUM_DEXED][BANK_NAME_LEN];
extern char tmp_voice_name[VOICE_NAME_LEN];
extern char tmp_bank_name[BANK_NAME_LEN];
extern const float midi_ticks_factor[10];
extern uint8_t midi_bpm;
extern elapsedMillis save_sys;
extern bool save_sys_flag;

// System settings item indices (render_label/render_value/edit switches)
#ifdef NEW_INTERFACE
#define SYS_ITEM_BASE_COUNT 37
#else
#define SYS_ITEM_BASE_COUNT 36
#endif
#ifdef GALACTIC_REVERBS
#define SYS_ITEM_REVERB_TYPE SYS_ITEM_BASE_COUNT
#define SYS_ITEM_START (SYS_ITEM_BASE_COUNT + 1)
// Master effects page: reverb TYPE row (navigated between items 34 and 35)
#define MASTER_FX_REVERB_TYPE 49
#else
#define SYS_ITEM_START SYS_ITEM_BASE_COUNT
#endif
// Item 6, SKIP BOOT ANIMATION, is no longer shown: the boot screen always runs
// (it is the progress display of the start, screensaver.cpp). The items keep
// their numbers; the page's rows skip it.
#define SYS_ITEM_HIDDEN 6
// The first rows of the page: these were pages of their own (BOOT_COLORS is new)
#define SYS_ITEM_START_PERF SYS_ITEM_START
#define SYS_ITEM_START_PAGE (SYS_ITEM_START + 1)
#define SYS_ITEM_MONO (SYS_ITEM_START + 2)
#define SYS_ITEM_FAVORITES (SYS_ITEM_START + 3)
#define SYS_ITEM_BOOT_COLORS (SYS_ITEM_START + 4)
#define SYS_ITEM_KEYB_POLY (SYS_ITEM_START + 5)
#define SYS_FIRST_ROWS 6
#define SYS_ITEM_COUNT (SYS_ITEM_START + SYS_FIRST_ROWS)
#define SYS_ROW_COUNT (SYS_ITEM_COUNT - 1)
static inline uint8_t sys_row_to_item(uint8_t row)
{
  if (row < SYS_FIRST_ROWS) return SYS_ITEM_START + row;
  row -= SYS_FIRST_ROWS;
  return row >= SYS_ITEM_HIDDEN ? row + 1 : row;
}
static inline int sys_item_to_row(int item)
{
  if (item >= SYS_ITEM_START) return item - SYS_ITEM_START;
  return (item > SYS_ITEM_HIDDEN ? item - 1 : item) + SYS_FIRST_ROWS;
}
#define SYS_TOP 3              // the first line of the list (10 pixels each)
#define SYS_LINES 14
extern sdcard_t sdcard_infos;
extern ts_t ts;

//void UI_func_map_gamepad(uint8_t param);
void UI_func_test_mute(uint8_t param);
void UI_func_test_psram(uint8_t param);
void UI_func_audio_benchmark(uint8_t param);
void UI_func_favorites(uint8_t param);
void UI_func_startup_page(uint8_t param);
void UI_func_sysex_send_bank(uint8_t param);
void UI_func_startup_performance(uint8_t param);
void UI_func_sysex_send_voice(uint8_t param);
void UI_func_save_voice(uint8_t param);
void UI_func_set_voice_name(uint8_t param);
void UI_func_midi_soft_thru(uint8_t param);
void UI_func_smart_filter(uint8_t param);
void UI_func_seq_probabilities(uint8_t param);
void UI_func_set_multisample_name(uint8_t param);
void UI_func_clear_song(uint8_t param);
void UI_func_clear_song_chains(uint8_t param);
void UI_func_clear_patterns(uint8_t param);
void UI_func_clear_all(uint8_t param);
void UI_func_stereo_mono(uint8_t param);
void UI_handle_OP(uint8_t param);
void UI_func_set_braids_name(uint8_t param);
void tracker_print_pattern(int xpos, int ypos, uint8_t track_number);
void print_sample_type(bool dir);

//#include "D50Synth.h"

// extern struct d50_config_s d50;
// extern D50Synth d50Synth;

#ifdef SECOND_SD
extern SDClass SD_EXTERNAL;
#endif

FLASHMEM void flush_sysex()
{
  if (remote_active)
    display.flushSysEx();
}

/***********************************************************************
   GLOBAL
************************************************************************/
elapsedMillis back_from_volume;

//extern PROGMEM const char accepted_chars[] = " _ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-abcdefghijklmnopqrstuvwxyz";
PROGMEM const char accepted_chars[] = " _ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-abcdefghijklmnopqrstuvwxyz";

int temp_int;

FLASHMEM boolean COND_lxr_drums() // the LXR Drums' pages: with LXR_DRUMS (the same menu ids without)
{
#ifdef LXR_DRUMS
  return true;
#else
  return false;
#endif
}

FLASHMEM boolean COND_synth_plugins() // the Synth Plugins page: with SYNTH_PLUGINS (the same menu ids without)
{
#ifdef SYNTH_PLUGINS
  return true;
#else
  return false;
#endif
}

boolean COND_hide() // hide a menu element
{
  return false;
}

const bool isCustomSample(const uint8_t index) {
  return ((index >= NUM_STATIC_PITCHED_SAMPLES) && (index < NUM_STATIC_PITCHED_SAMPLES + NUM_CUSTOM_SAMPLES));
}

PROGMEM const char cc_names[MAX_CC_DEST][13] = {
    "Volume      ",
    "Panorama    ",
    "Cursor RIGHT",
    "Cursor LEFT ",
    "Cursor UP   ",
    "Cursor DOWN ",
    "SELECT      ",
    //  "START",
    "BUTTON B    ",
    "BUTTON A    ",
    "Bank Select ",
    "Reverb Send ",
    "Seq PLAY/STP",          // 200: start / stop, as the long press of ENC_L
    "Seq. Stop   ",          // 201
    "Seq REC TOGL",          // 202: REC on / off, as the sequencer's REC button
    "Panic Dexed ",
};

PROGMEM const char cc_names_UI_mapping[NUM_UI_DEST][13] = {   // as cc_dest_values_UI_mapping (UI.h)
    "Cursor RIGHT",
    "Cursor LEFT ",
    "Cursor UP   ",
    "Cursor DOWN ",
    "SELECT      ",
    "BUTTON B    ",
    "BUTTON A    ",
    "Seq PLAY/STP",
    "Seq REC TOGL",
    "Seq. Stop   ",
    "Panic Dexed ",
};


PROGMEM const uint8_t special_chars[24][8] = {
    {B11111111, B11110111, B11100111, B11110111, B11110111, B11110111, B11110111, B11111111}, //  [0] 1 small invers
    {B11111111, B11110111, B11101011, B11111011, B11110111, B11101111, B11100011, B11111111}, //  [1] 2 small invers
    {B11111, B11011, B10011, B11011, B11011, B11011, B11011, B11111},                         //  [2] 1 OP invers
    {B11111, B11011, B10101, B11101, B11011, B10111, B10001, B11111},                         //  [3] 2 OP invers
    {B11111, B10001, B11101, B11011, B11101, B10101, B11011, B11111},                         //  [4] 3 OP invers
    {B11111, B10111, B10111, B10101, B10001, B11101, B11101, B11111},                         //  [5] 4 OP invers
    {B11111, B10001, B10111, B10011, B11101, B11101, B10011, B11111},                         //  [6] 5 OP invers
    {B11111, B11001, B10111, B10011, B10101, B10101, B11011, B11111},                         //  [7] 6 OP invers
    {B00000, B00000, B00000, B00000, B00000, B00000, B00000, B11111},                         //  [8] Level 1
    {B00000, B00000, B00000, B00000, B00000, B00000, B11111, B11111},                         //  [9] Level 2
    {B00000, B00000, B00000, B00000, B00000, B11111, B11111, B11111},                         // [10] Level 3
    {B00000, B00000, B00000, B00000, B11111, B11111, B11111, B11111},                         // [11] Level 4
    {B00000, B00000, B00000, B11111, B11111, B11111, B11111, B11111},                         // [12] Level 5
    {B00000, B00000, B11111, B11111, B11111, B11111, B11111, B11111},                         // [13] Level 6
    {B00000, B11111, B11111, B11111, B11111, B11111, B11111, B11111},                         // [14] Level 7
    {B11111, B11111, B11111, B11111, B11111, B11111, B11111, B11111},                         // [15] Level 8
    {B00100, B00110, B00101, B00101, B01101, B11101, B11100, B11000},                         // [16] Note
    {B01110, B10001, B10001, B01110, B00100, B00100, B00110, B00110},                         // [17] Disabled 2nd instance symbol
    {B11111111, B11000011, B11011111, B11000011, B11011111, B11011111, B11011111, B11111111}, // [18] Favorites Icon
    {B01000000, B01100000, B01110000, B01111000, B01110000, B01100000, B01000000, B00000000}, // [19] Play Symbol
    {B00000000, B01111000, B11111100, B11111100, B11111100, B11111100, B01111000, B00000000}, // [20] Record Symbol
    {B00000000, B00000000, B01111100, B01111100, B01111100, B01111100, B01111100, B00000000}, // [21] Stop Symbol
    {B11111111, B11000011, B11011011, B11000011, B11011111, B11011111, B11011111, B11111111}, // [22] Pitched Sample
    {B00000000, B00000000, B00000000, B01110000, B11111111, B11111111, B11111111, B11111111}  // [23] File Folder
};

enum {
  MENU_VOICE_BANK = 2,
  MENU_VOICE_SOUND = 3
};

void selectSample(uint8_t sample);
uint8_t findSmartFilteredSample(uint8_t sample, int8_t direction);
void drawSampleWaveform(uint16_t x, uint16_t y, uint16_t w, uint16_t h, int16_t* data, uint32_t length, uint8_t numChannels, uint16_t fromX, uint16_t toX, uint16_t waveColor = COLOR_PITCHSMP, uint16_t bgColor = GREY3);

void lcdml_menu_display(void);
void lcdml_menu_clear(void);
void lcdml_menu_control(void);
void mFunc_screensaver(uint8_t param);
void set_delay_sync(uint8_t sync, uint8_t instance);
void master_effects_set_delay_time(uint8_t instance, int8_t change);
void master_effects_set_delay_feedback(uint8_t instance, int8_t change);
void master_effects_set_delay_panorama(uint8_t instance, int8_t change);
void master_effects_set_reverb_send(uint8_t instance, int8_t change);

void UI_update_instance_icons();
bool UI_select_name(uint8_t y, uint8_t x, uint8_t len, bool init);
uint8_t search_accepted_char(uint8_t c);
void display_int(int16_t var, uint8_t size, bool zeros, bool brackets, bool sign);
void display_float(float var, uint8_t size_number, uint8_t size_fraction, bool zeros, bool brackets, bool sign);
void display_bar_int(const char* title, uint32_t value, float factor, int32_t min_value, int32_t max_value, uint8_t size, bool zeros, bool sign, bool init);
void display_bar_float(const char* title, float value, float factor, int32_t min_value, int32_t max_value, uint8_t size_number, uint8_t size_fraction, bool zeros, bool sign, bool init);
void display_meter_int(const char* title, uint32_t value, float factor, float offset, int32_t min_value, int32_t max_value, uint8_t size, bool zeros, bool sign, bool init);
void display_meter_float(const char* title, float value, float factor, float offset, int32_t min_value, int32_t max_value, uint8_t size_number, uint8_t size_fraction, bool zeros, bool sign, bool init);
void string_trim(char* s);
void draw_favorite_icon(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);
bool check_favorite(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);
bool quick_check_favorites_in_bank(uint8_t p, uint8_t b, uint8_t instance_id);
void locate_previous_non_favorite();
void locate_previous_favorite();
void locate_next_favorite();
void locate_next_non_favorite();
void locate_random_non_favorite();
void splash_screen1();
void splash_screen2();
void UI_draw_FM_algorithm(uint8_t algo, uint8_t x, uint8_t y);
void displayOp(char id, int x, int y, char link, char fb);
void fill_msz(char filename[], const uint8_t preset_number, const uint8_t zone_number, const uint8_t psram_entry);
void _setup_rotation_and_encoders(bool init);
void sd_go_parent_folder();
void sd_update_display();
void sd_card_count_files_from_directory(const char* path);
char* basename(const char* filename);
bool load_performance_and_check_midi(uint8_t perf);
void remote_load_performance(uint8_t perf);
void clear_volmeter(int x, int y);

uint8_t x_pos_menu_header_layer[8];
uint8_t last_menu_depth = 99;
uint8_t prev_menu_item = 0;    // avoid screen flicker at start / end of menu items

ScopeSettings currentScopeSettings;

bool remote_console_keystate_select;
bool remote_console_keystate_a;
bool remote_console_keystate_b;

// normal menu
LCDMenuLib2_menu LCDML_0(255, 0, 0, NULL, NULL); // normal root menu element (do not change)
LCDMenuLib2 LCDML(LCDML_0, _LCDML_DISP_rows, _LCDML_DISP_cols, lcdml_menu_display, lcdml_menu_clear, lcdml_menu_control);

// The menu id of a page. LCDMenuLib2 walks the menu for it; this is asked many
// times in each loop(), so the ids found are kept (they never change).
FLASHMEM uint8_t page_id(void (*page)(uint8_t))
{
  struct Known { void (*page)(uint8_t); uint8_t id; };
  static Known* known = nullptr;                             // on the heap (RAM2)
  constexpr uint8_t SLOTS = 128;
  if (!known) known = (Known*)calloc(SLOTS, sizeof(Known));
  if (!known) return LCDML.OTHER_getIDFromFunction(page);
  Known& k = known[((uint32_t)(uintptr_t)page >> 2 ^ (uint32_t)(uintptr_t)page >> 9) % SLOTS];
  if (k.page == page) return k.id;
  const uint8_t id = LCDML.OTHER_getIDFromFunction(page);
  if (id != _LCDML_NO_FUNC) {
    k.page = page;
    k.id = id;
  }
  return id;
}

// is this page open?
FLASHMEM bool page_is(void (*page)(uint8_t)) { return LCDML.FUNC_getID() == page_id(page); }

// the id numbers MUST be kept in incrementing sequence.
// when menu options are added or removed, they must be renumbered!
// To do this automatically, paste the code below beginning with the second line
//  into the following command:
// cat -n | sed -E 's/([0-9]+)([^0-9]+)([0-9]+)(.*+)/\2\1\4/'

extern void UI_func_synth_drums(uint8_t param);
extern void UI_func_lxr_drums(uint8_t param);    // LXR Drums (lxr_drums/lxrdrums_page.h)
extern void UI_func_lxr_kits(uint8_t param);
extern void UI_func_save_lxr_kit(uint8_t param);
extern void UI_func_plugins(uint8_t param);       // Synth Plugins (plugins/plugins_page.h)
LCDML_add(0, LCDML_0, 1, "Dexed", NULL);
LCDML_add(1, LCDML_0_1, 1, "Select Voice", UI_func_voice_select);
LCDML_add(2, LCDML_0_1, 2, "Edit Voice", UI_func_voice_editor);
LCDML_add(3, LCDML_0_1, 3, "Audio", UI_func_dexed_audio);
LCDML_add(4, LCDML_0_1, 4, "Controller", UI_func_dexed_controllers);
LCDML_add(5, LCDML_0_1, 5, "Setup", UI_func_dexed_setup);
LCDML_add(6, LCDML_0_1, 6, "Operator", UI_handle_OP);
LCDML_add(7, LCDML_0_1, 7, "Save Voice", UI_func_save_voice);
LCDML_add(8, LCDML_0_1, 8, "Name Voice", UI_func_set_voice_name);
LCDML_add(9, LCDML_0, 2, "E-Piano", UI_func_epiano);
LCDML_add(10, LCDML_0, 3, "MicroSynth", UI_func_microsynth);
LCDML_add(11, LCDML_0, 4, "Braids", UI_func_braids);
LCDML_add(12, LCDML_0, 5, "Granular Synth", UI_func_granular);
LCDML_add(13, LCDML_0, 6, "Analog Synths", UI_func_analog_synths);
LCDML_add(14, LCDML_0, 7, "MultiSamplePlayer", UI_func_MultiSamplePlay);
LCDML_add(15, LCDML_0, 8, "Drums", UI_func_drums);
LCDML_add(16, LCDML_0, 9, "Synth Drums", UI_func_synth_drums);
LCDML_addAdvanced(17, LCDML_0, 10, COND_lxr_drums, "LXR Drums", UI_func_lxr_drums, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(18, LCDML_0, 11, COND_synth_plugins, "Synth Plugins", UI_func_plugins, 0, _LCDML_TYPE_default);
LCDML_add(19, LCDML_0, 12, "NoiseMaker", UI_func_noisemaker);
LCDML_add(20, LCDML_0, 13, "Master Effects", NULL);
LCDML_add(21, LCDML_0_13, 1, "Delay+Reverb", UI_func_master_effects);
LCDML_add(22, LCDML_0_13, 2, "SideChain Comp.", UI_func_sidechain);
LCDML_add(23, LCDML_0_13, 3, "Multiband Comp.", UI_func_multiband_dynamics);
LCDML_add(24, LCDML_0, 14, "Sequencer", NULL);
LCDML_add(25, LCDML_0_14, 1, "Sequencer", UI_func_unified_sequencer);
LCDML_add(26, LCDML_0_14, 2, "Smart Filter", UI_func_smart_filter);
LCDML_add(27, LCDML_0_14, 3, "Samp. Voice Alloc.", UI_func_voice_group_config);
LCDML_add(28, LCDML_0, 15, "Mixer", UI_func_mixer);
LCDML_add(29, LCDML_0, 16, "Slice Editor", UI_func_slice_editor);
LCDML_add(30, LCDML_0, 17, "Audio/SMP Record", UI_func_recorder);
LCDML_add(31, LCDML_0, 18, "SMF/MIDI Player", UI_func_midiplayer);
LCDML_add(32, LCDML_0, 19, "Load/Save", NULL);
LCDML_add(33, LCDML_0_19, 1, "Load Perf.", UI_func_load_performance);
LCDML_add(34, LCDML_0_19, 2, "Save Perf.", UI_func_save_performance);
LCDML_add(35, LCDML_0_19, 3, "Name Perf.", UI_func_set_performance_name);
LCDML_add(36, LCDML_0_19, 4, "Name Voice", UI_func_set_voice_name);
LCDML_add(37, LCDML_0_19, 5, "Name Multisample", UI_func_set_multisample_name);
LCDML_add(38, LCDML_0_19, 6, "Name Braids", UI_func_set_braids_name);
LCDML_addAdvanced(39, LCDML_0_19, 7, COND_lxr_drums, "LXR Kits", UI_func_lxr_kits, 0, _LCDML_TYPE_default);
LCDML_add(40, LCDML_0_19, 8, "MIDI", NULL);
LCDML_add(41, LCDML_0_19_8, 1, "MIDI Recv Bank", UI_func_sysex_receive_bank);
LCDML_add(42, LCDML_0_19_8, 2, "MIDI Send Bank", UI_func_sysex_send_bank);
LCDML_add(43, LCDML_0_19_8, 3, "MIDI Send Voice", UI_func_sysex_send_voice);
LCDML_add(44, LCDML_0, 20, "File Manager", UI_func_file_manager);
LCDML_add(45, LCDML_0, 21, "System", NULL);
LCDML_add(46, LCDML_0_21, 1, "MIDI channels", UI_func_midi_channels);
LCDML_add(47, LCDML_0_21, 2, "MIDI Soft THRU", UI_func_midi_soft_thru);
LCDML_add(48, LCDML_0_21, 3, "MIDI Mapping", UI_func_custom_mappings);
LCDML_addAdvanced(49, LCDML_0_21, 4, COND_hide, "Favorites", UI_func_favorites, 0, _LCDML_TYPE_default);   // a row of System Settings
LCDML_addAdvanced(50, LCDML_0_21, 5, COND_hide, "Startup Perform.", UI_func_startup_performance, 0, _LCDML_TYPE_default);   // a row of System Settings
LCDML_addAdvanced(51, LCDML_0_21, 6, COND_hide, "Startup Page", UI_func_startup_page, 0, _LCDML_TYPE_default);   // a row of System Settings
LCDML_add(52, LCDML_0_21, 7, "Bluetooth", UI_func_bluetooth_devices);
LCDML_addAdvanced(53, LCDML_0_21, 8, COND_hide, "Stereo/Mono", UI_func_stereo_mono, 0, _LCDML_TYPE_default);   // a row of System Settings
LCDML_add(54, LCDML_0_21, 9, "System Settings", UI_func_system_settings);
LCDML_add(55, LCDML_0, 22, "Extras/Test", NULL);
LCDML_add(56, LCDML_0_22, 1, "Ambient Garden", UI_func_ambient_garden);
LCDML_add(57, LCDML_0_22, 2, "Test Touchscreen", UI_func_test_touchscreen);
LCDML_add(58, LCDML_0_22, 3, "Test Audio Mute", UI_func_test_mute);
LCDML_add(59, LCDML_0_22, 4, "Test PSRAM", UI_func_test_psram);
LCDML_add(60, LCDML_0_22, 5, "Audio Benchmark", UI_func_audio_benchmark);

#if defined MUSIKANDMORE
LCDML_add(61, LCDML_0, 23, "MAM Functions", NULL);
LCDML_add(62, LCDML_0_23, 1, "MIDI/CV Translate", UI_func_cv_page);
LCDML_add(63, LCDML_0_23, 2, "I2C Encoder Setup", UI_func_encoder_address_setup);
LCDML_add(64, LCDML_0_23, 3, "I2C Scanner", UI_func_i2c_scanner);
LCDML_add(65, LCDML_0_23, 4, "MAM Information", UI_func_mam_info);
LCDML_add(66, LCDML_0, 24, "Info", UI_func_information);
LCDML_addAdvanced(67, LCDML_0, 25, COND_hide, "Volume", UI_func_volume, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(68, LCDML_0, 26, COND_hide, "Screensaver", mFunc_screensaver, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(69, LCDML_0, 27, COND_hide, "SD_NOT_FOUND", UI_func_sd_content_not_found, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(70, LCDML_0, 28, COND_hide, "Save LXR Kit", UI_func_save_lxr_kit, 0, _LCDML_TYPE_default);
#if defined NEW_INTERFACE
LCDML_addAdvanced(71, LCDML_0, 29, COND_hide, "NEW UI", UI_func_ni_main, 0, _LCDML_TYPE_default);
#endif
#else
LCDML_add(61, LCDML_0, 23, "Info", UI_func_information);
LCDML_addAdvanced(62, LCDML_0, 24, COND_hide, "Volume", UI_func_volume, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(63, LCDML_0, 25, COND_hide, "Screensaver", mFunc_screensaver, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(64, LCDML_0, 26, COND_hide, "SD_NOT_FOUND", UI_func_sd_content_not_found, 0, _LCDML_TYPE_default);
LCDML_addAdvanced(65, LCDML_0, 27, COND_hide, "Save LXR Kit", UI_func_save_lxr_kit, 0, _LCDML_TYPE_default);
#if defined NEW_INTERFACE
LCDML_addAdvanced(66, LCDML_0, 28, COND_hide, "NEW UI", UI_func_ni_main, 0, _LCDML_TYPE_default);
#endif
#endif

FLASHMEM void registerScope(uint16_t x, uint16_t y, uint16_t w, uint16_t h = 65, bool onlyDrawWhenRunning = false) {
  currentScopeSettings = {
    .enabled = true,
    .x = x,
    .y = y,
    .w = w,
    .h = h,
    .onlyDrawWhenRunning = onlyDrawWhenRunning
  };
}

extern const char* midiToNote(uint8_t midiNote);

FLASHMEM ScopeSettings& getCurrentScopeSettings(void) {
  return currentScopeSettings;
}

FLASHMEM void unregisterScope(void) {
  currentScopeSettings = {
    .enabled = false
  };
}

//#if defined (RGB_ENCODERS) && defined (MCP_23008) || defined (RGB_ENCODERS) && defined (MCP_23017)

#if defined RGB_ENCODERS && defined MCP_23017
extern void setled(uint8_t pin, bool state);
#endif


FLASHMEM void clear_bottom_half_screen_without_backbutton()
{
  checkWebRemote();
  display.fillRect(270, 88, 50, 35, COLOR_BACKGROUND);
  display.fillRect(0, 127, 320, 35 + 43, COLOR_BACKGROUND);
  display.fillRect(50, 205, 320 - 50, 35, COLOR_BACKGROUND);
  display.console = false;
}

int favsearcher = 0;

// Tempo changed: the clock of the Ambient Garden (when it plays) and the
// tempo-synced delays. The unified sequencer keeps its own tempo
// (useq_set_bpm); seq_current_bpm() is the tempo that plays.
FLASHMEM void update_seq_speed() {
  if (seq.bpm < 1) seq.bpm = 1;
  seq.tempo_ms = 60000000 / seq.bpm / 4;

  const uint8_t clock = seq_clock_mode();
  if (clock == 0)        // INTERNAL TIMING
    seq.ticks_max = 7;   //(0-7 = 8)
  else if (clock == 2)   // MIDI MASTER
    seq.ticks_max = 5;   //(0-5 = 6)

  if (seq.running && (clock == 0 || clock == 2))
    sequencer_timer.begin(sequencer, seq.tempo_ms / (seq.ticks_max + 1));

  const float bpm = seq_current_bpm();
#ifdef LXR_DRUMS
  lxrdrums_set_tempo(bpm);  // the LXR Drums' LFO sync
#endif
  for (uint8_t i = 0; i < 2; i++)
  {
    if (configuration.fx.delay_sync[i] > 0 && bpm > 0)
    {
      uint16_t midi_sync_delay_time = uint16_t(60000.0 * midi_ticks_factor[configuration.fx.delay_sync[i]] / bpm);
      delay_fx[i]->delay(0, constrain(midi_sync_delay_time, DELAY_TIME_MIN, DELAY_TIME_MAX * 10));
    }
  }
}

// MIDI CC mapping (midi_cc_mapping.h, included at the end of this file)
int16_t menu_item_force = -1;   // >= 0: this row of a legacy page redraws too (a value changed by MIDI)
void scc_analog_page_enter();
void scc_ui_tick();

FLASHMEM bool menu_item_check(uint8_t in)
{
  const bool redrawRequired = (generic_temp_select_menu == in) || generic_full_draw_required || (menu_item_force == in) || ((global_edit_state == false) && ((generic_temp_select_menu == in - 1) || (generic_temp_select_menu == in + 1)));
  return redrawRequired;
}

FLASHMEM void print_empty_spaces(uint8_t spaces, bool clear_background)
{
  if (clear_background)
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  for (uint8_t x = 0; x < spaces; x++)
  {
    display.print(" ");
  }
}




FLASHMEM void _print_midi_channel(uint8_t midi_channel)
{
  if (midi_channel == MIDI_CHANNEL_OMNI)
  {
    display.print(F("OMNI"));
  }
  else
    if (midi_channel == MIDI_CHANNEL_OFF)
    {
      display.print(F("OFF "));
    }
    else
    {
      print_formatted_number(midi_channel, 2);
      display.print(F("  "));
    }
}

char midi_channel_name[5];

FLASHMEM const char* get_midi_channel_name(uint8_t midi_channel)
{
  if (midi_channel == MIDI_CHANNEL_OMNI)
    snprintf_P(midi_channel_name, sizeof(midi_channel_name), PSTR("%s"), PSTR("OMNI"));
  else if (midi_channel == MIDI_CHANNEL_OFF)
    snprintf_P(midi_channel_name, sizeof(midi_channel_name), PSTR("%s"), PSTR("OFF "));
  else
    snprintf_P(midi_channel_name, sizeof(midi_channel_name), PSTR("%02d"), midi_channel);
  return midi_channel_name;
}




FLASHMEM void print_fav_search_text(bool dir)
{
  display.setCursor(11 * CHAR_width_small, 2 * CHAR_height_small + 3);
  display.setTextSize(2);
  display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
  if (dir == FAV_LEFT)
    display.print(F("<<SEARCH"));
  else    if (dir == FAV_RIGHT)
    display.print(PSTR("SEARCH>>"));

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

}


FLASHMEM void draw_button_on_grid(uint8_t x, uint8_t y, const char* t1, const char* t2, uint8_t color)
{
  checkWebRemote();
  if (color == 99) // special case, draw virtual keyboard button (icon)
  {
    display.fillRect(x * CHAR_width_small, y * CHAR_height_small, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y / 2 - 2, GREY2);
    display.fillRect(x * CHAR_width_small, y * CHAR_height_small + CHAR_height_small * button_size_y / 2 - 2, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y / 2 + 2, COLOR_BACKGROUND);
    uint8_t offset[5] = { 1, 2, 2, 4, 6 }; //+ is the offset to left
    int offcount = 0;
    display.setTextSize(1);
    display.setTextColor(GREY1, GREY2);
    display.setCursor(x * CHAR_width_small + CHAR_width_small / 2, y * CHAR_height_small + 4);
    display.print(F("V.KEYB"));
    // draw white keys
    for (uint8_t i = 0; i < 7; i++)
    {
      checkWebRemote();
      display.fillRect(x * CHAR_width_small + 6 * i, y * CHAR_height_small + 16, 5, 16, COLOR_SYSTEXT); // pianoroll white key
    }
    for (uint8_t i = 0; i < 11; i++)
    {
      if (seq.piano[i] == 1)
      {
        display.fillRect(x * CHAR_width_small + 4 * i - offset[offcount], y * CHAR_height_small + 16, 4, 8, COLOR_BACKGROUND); // BLACK key
        offcount++;
        if (offcount == 5)
          offcount = 0;
      }
    }
  }
  else if (color == 98) // special case, clear button to background color
  {
    display.fillRect(x * CHAR_width_small, y * CHAR_height_small, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y, COLOR_BACKGROUND);
  }
  else if (color == 97) // special case, no touch button but text only, aligned / matching the button grid (used in live sequencer)
  {
    display.setTextColor(COLOR_SYSTEXT, GREY3);
    display.setCursor(x * CHAR_width_small + CHAR_width_small / 2, y * CHAR_height_small + 6);
    display.print(t1);
    display.setCursor(x * CHAR_width_small + CHAR_width_small / 2, y * CHAR_height_small + 10 + CHAR_height_small);
    display.print(t2);
    display.setTextSize(1);
  }
  else
  {
    display.setTextSize(1);
    if (color == 0) // standard grey
    {
      display.setTextColor(GREY1, GREY2);
      display.fillRect(x * CHAR_width_small, y * CHAR_height_small, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y, GREY2);
    }
    else if (color == 1) // button has active color
    {
      display.setTextColor(COLOR_SYSTEXT, DX_DARKCYAN);
      display.fillRect(x * CHAR_width_small, y * CHAR_height_small, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y, DX_DARKCYAN);
    }
    else if (color == 2) // button has RED color
    {
      display.setTextColor(COLOR_SYSTEXT, RED);
      display.fillRect(x * CHAR_width_small, y * CHAR_height_small, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y, RED);
    }
    else if (color == 3) // button has highlighted color
    {
      display.setTextColor(COLOR_SYSTEXT, MIDDLEGREEN);
      display.fillRect(x * CHAR_width_small, y * CHAR_height_small, button_size_x * CHAR_width_small, CHAR_height_small * button_size_y, MIDDLEGREEN);
    }
    display.setCursor(x * CHAR_width_small + CHAR_width_small / 2, y * CHAR_height_small + 6);
    display.print(t1);
    display.setCursor(x * CHAR_width_small + CHAR_width_small / 2, y * CHAR_height_small + 10 + CHAR_height_small);
    display.print(t2);
    display.setTextSize(1);
    // display.setTextColor(COLOR_SYSTEXT,COLOR_BACKGROUND);
  }
}


#if defined ESP_DISPLAY

FLASHMEM void show_smallfont_noGrid(int pos_y, int pos_x, uint8_t field_size, const char* str)
{
  // Buffer large enough for any field (max 15 characters + null)
  char tmp[20];
  // Format: left-justify, take at most field_size chars from str, pad to field_size.
  snprintf(tmp, sizeof(tmp), PSTR("%-*.*s"), field_size, field_size, str);
  display.setCursor(pos_x, pos_y);
  display.print(tmp);
}
#else
FLASHMEM void show_smallfont_noGrid(int pos_y, int pos_x, uint8_t field_size, const char* str)
{
  char tmp[STRING_BUFFER_SIZE];
  char* s = tmp;
  uint8_t l = strlen(str);
  memset(tmp, 0, sizeof(tmp));
  memset(tmp, 0x20, field_size); // blank
  if (l > field_size)
    l = field_size;
  strncpy(s, str, l);
  display.setCursor(pos_x, pos_y);
  display.print(tmp);
}
#endif

FLASHMEM void setCursor_textGrid(uint8_t pos_x, uint8_t pos_y)
{
  display.setCursor(pos_x * CHAR_width, pos_y * CHAR_height);
}

FLASHMEM void setCursor_textGrid_small(uint8_t pos_x, uint8_t pos_y)
{
  display.setCursor(pos_x * 6, pos_y * 10);
}


FLASHMEM void show(uint8_t pos_y, uint8_t pos_x, uint8_t field_size, const char* str)
{
  char tmp[STRING_BUFFER_SIZE];
  char* s = tmp;
  uint8_t l = strlen(str);
  memset(tmp, 0, sizeof(tmp));
  memset(tmp, 0x20, field_size); // blank
  if (l > field_size)
    l = field_size;
  strncpy(s, str, l);
  display.setCursor(pos_x * CHAR_width, pos_y * CHAR_height);
  display.print(tmp);
}

FLASHMEM void show_uppercase_no_grid(uint8_t pos_y, uint8_t pos_x, uint8_t field_size, const char* str)
{
  char tmp[STRING_BUFFER_SIZE];
  char* s = tmp;
  uint8_t l = strlen(str);
  memset(tmp, 0, sizeof(tmp));
  memset(tmp, 0x20, field_size); // blank
  if (l > field_size)
    l = field_size;
  strncpy(s, str, l);
  for (uint8_t i = 0; i < l; ++i)
    tmp[i] = toupper(tmp[i]);
  display.setCursor(pos_x, pos_y);
  display.print(tmp);
}

FLASHMEM void show_no_grid(int pos_y, int pos_x, uint8_t field_size, const char* str)
{
  char tmp[STRING_BUFFER_SIZE];
  char* s = tmp;
  uint8_t l = strlen(str);
  memset(tmp, 0, sizeof(tmp));
  memset(tmp, 0x20, field_size); // blank
  if (l > field_size)
    l = field_size;
  strncpy(s, str, l);
  display.setCursor(pos_x, pos_y);
  display.print(tmp);
}

#if defined GLOW
extern void set_glow_show_text_no_grid(uint16_t x, uint8_t y, uint8_t field_size, const char* str, uint8_t menuitem, uint8_t textsize);
extern void remove_glow(void);
#endif

FLASHMEM void show_no_grid(int pos_y, int pos_x, uint8_t field_size, const char* str, uint8_t menuitem, uint8_t textsize)
{
#if defined GLOW
  if (global_edit_state == 0)
  {
    set_glow_show_text_no_grid(pos_x, pos_y, field_size, str, menuitem, textsize);
  }
#endif
  char tmp[STRING_BUFFER_SIZE];
  char* s = tmp;
  uint8_t l = strlen(str);
  memset(tmp, 0, sizeof(tmp));
  memset(tmp, 0x20, field_size); // blank
  if (l > field_size)
    l = field_size;
  strncpy(s, str, l);
  display.setCursor(pos_x, pos_y);
  display.print(tmp);
}


FLASHMEM void show(uint8_t pos_y, uint8_t pos_x, uint8_t field_size, long num)
{
  char _buf10[STRING_BUFFER_SIZE];
  show(pos_y, pos_x, field_size, itoa(num, _buf10, 10));
}
FLASHMEM void show_no_grid(uint8_t pos_y, uint8_t pos_x, uint8_t field_size, long num)
{
  char _buf10[STRING_BUFFER_SIZE];
  show_no_grid(pos_y, pos_x, field_size, itoa(num, _buf10, 10));
}

FLASHMEM void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[],
  int16_t w, int16_t h, uint16_t color)
{

  int16_t byteWidth = (w + 7) / 8; // Bitmap scanline pad = whole byte
  uint8_t byte = 0;

  checkWebRemote();
  for (int16_t j = 0; j < h; j++, y++)
  {
    for (int16_t i = 0; i < w; i++)
    {
      if (i & 7)
        byte <<= 1;
      else
        byte = pgm_read_byte(&bitmap[j * byteWidth + i / 8]);
      if (byte & 0x80)
        display.drawPixel(x + i, y, color);
    }
  }
}

FLASHMEM void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[],
  int16_t w, int16_t h, uint16_t color,
  uint16_t bg)
{
  int16_t byteWidth = (w + 7) / 8; // Bitmap scanline pad = whole byte
  uint8_t byte = 0;

  checkWebRemote();
  for (int16_t j = 0; j < h; j++, y++)
  {
    for (int16_t i = 0; i < w; i++)
    {
      if (i & 7)
        byte <<= 1;
      else
        byte = pgm_read_byte(&bitmap[j * byteWidth + i / 8]);
      display.drawPixel(x + i, y, (byte & 0x80) ? color : bg);
    }
  }
}

FLASHMEM void drawBitmap(int16_t x, int16_t y, uint8_t* bitmap, int16_t w,
  int16_t h, uint16_t color)
{

  int16_t byteWidth = (w + 7) / 8; // Bitmap scanline pad = whole byte
  uint8_t byte = 0;

  checkWebRemote();
  for (int16_t j = 0; j < h; j++, y++)
  {
    for (int16_t i = 0; i < w; i++)
    {
      if (i & 7)
        byte <<= 1;
      else
        byte = bitmap[j * byteWidth + i / 8];
      if (byte & 0x80)
        display.drawPixel(x + i, y, color);
    }
  }
}

FLASHMEM void drawBitmap(int16_t x, int16_t y, uint8_t* bitmap, int16_t w,
  int16_t h, uint16_t color, uint16_t bg)
{

  int16_t byteWidth = (w + 7) / 8; // Bitmap scanline pad = whole byte
  uint8_t byte = 0;

  checkWebRemote();
  for (int16_t j = 0; j < h; j++, y++)
  {
    for (int16_t i = 0; i < w; i++)
    {
      if (i & 7)
        byte <<= 1;
      else
        byte = bitmap[j * byteWidth + i / 8];
      display.drawPixel(x + i, y, (byte & 0x80) ? color : bg);
    }
  }
}

FLASHMEM void drawScrollbar(uint16_t x, uint16_t y, uint8_t sbNbLines, uint8_t nbTotalItems, uint8_t currentItem, uint8_t sbLineHeight)
{
  uint8_t n_max = (nbTotalItems >= sbNbLines) ? sbNbLines : nbTotalItems;
  float sbHeight = sbLineHeight * n_max;
  float sbItemSize = sbHeight / nbTotalItems;
  checkWebRemote();
  if (sbLineHeight > 10)
  {
    // big font
    display.fillRect(x, y, CHAR_width_small, sbHeight - 1, GREY2);
    display.fillRect(x, y + currentItem * sbItemSize, CHAR_width_small, sbItemSize, COLOR_SYSTEXT);
  }
  else
  {
    display.fillRect(x, y, CHAR_width_small, sbHeight - 2, GREY2);
    int8_t posOffset = 0;
    if (currentItem == nbTotalItems - 1)
      posOffset = -1;
    //    if (currentItem > 0 && currentItem < nbTotalItems -1)
    //      posOffset = -1;
    display.fillRect(x, y + currentItem * sbItemSize + posOffset, CHAR_width_small, sbItemSize, COLOR_SYSTEXT);
  }
}

// create menu
LCDML_createMenu(_LCDML_DISP_cnt);

/***********************************************************************
   CONTROL
 ***********************************************************************/
class EncoderDirection
{
public:
  EncoderDirection(void)
  {
    reset();
  }

  void reset(void)
  {
    button_short = false;
    button_long = false;
    button_pressed = false;
    left = false;
    right = false;
    up = false;
    down = false;
  }

  void ButtonShort(bool state)
  {
    button_short = state;
  }

  bool ButtonShort(void)
  {
    if (button_short == true)
    {
      button_short = false;
      return (true);
    }
    return (false);
  }

  void ButtonLong(bool state)
  {
    button_long = state;
  }

  bool ButtonLong(void)
  {
    if (button_long == true)
    {
      button_long = false;
      return (true);
    }
    return (false);
  }

  void ButtonPressed(bool state)
  {
    button_pressed = state;
  }

  bool ButtonPressed(void)
  {
    return (button_pressed);
  }

  void Left(bool state)
  {
    left = state;
  }

  bool Left(void)
  {
    if (left == true)
    {
      left = false;
      return (true);
    }
    return (false);
  }

  void Right(bool state)
  {
    right = state;
  }

  bool Right(void)
  {
    if (right == true)
    {
      right = false;
      return (true);
    }
    return (false);
  }

  void Up(bool state)
  {
    up = state;
  }

  bool Up(void)
  {
    if (up == true)
    {
      up = false;
      return (true);
    }
    return (false);
  }

  void Down(bool state)
  {
    down = state;
  }

  bool Down(void)
  {
    if (down == true)
    {
      down = false;
      return (true);
    }
    return (false);
  }

private:
  bool button_short;
  bool button_long;
  bool button_pressed;
  bool left;
  bool right;
  bool up;
  bool down;
};

EncoderDirection encoderDir[NUM_ENCODER];
bool button[NUM_ENCODER];


extern const char* sError;           // dexed_sd.cpp: the name of a bank / voice that is not there

FLASHMEM const EncoderEvents getEncoderEvents(uint8_t id) {
  EncoderEvents result = { 0 };
  if (LCDML.BT_checkDown() && encoderDir[id].Down()) {
    result.down = true;
    result.dir = TurnDir::TURN_DN;
  }
  if (LCDML.BT_checkUp() && encoderDir[id].Up()) {
    result.up = true;
    result.dir = TurnDir::TURN_UP;
  }
  if (result.up || result.down) {
    result.turned = true;
    result.speed = ENCODER[id].speed();
    // #ifdef ESP_DISPLAY
    //   if (result.turned && result.speed == 0) {
    //     result.speed = 1; 
    //   }
    // #endif
  }

  // The unified sequencer page calls getEncoderEvents(ENC_R) *before*
  // getEncoderEvents(ENC_L). If the LCDML button state is read first, the
  // ENC_R call consumes the shared BT_enter flag and ENC_L never sees its
  // press. For that page, read encoderDir[ENC_L] directly instead.
  if (id == ENC_L &&
      (page_is(UI_func_unified_sequencer) || ni_page_active())) {
    if (encoderDir[id].ButtonShort()) {
      result.pressed = true;
    }
    if (encoderDir[id].ButtonLong()) {
      result.longPressed = true;
    }
  }
  else if (LCDML.BT_checkEnter()) {
    if (encoderDir[id].ButtonShort()) {
      result.pressed = true;
    }
    if (encoderDir[id].ButtonLong()) {
      result.longPressed = true;
    }
  }

  // For simulated turns (ESP, touch buttons) the physical speed is 0 – provide a default step of 1
  if (result.speed == 0) {
    result.speed = 1;
  }

  return result;
}

uint32_t g_LCDML_CONTROL_button_press_time[NUM_ENCODER] = { 0, 0 };
bool g_LCDML_CONTROL_button_prev[NUM_ENCODER] = { HIGH, HIGH };

FLASHMEM void fill_up_with_spaces_right_window()
{
  do
  {
    display.print(" ");
  } while (display.getCursorX() < DISPLAY_WIDTH - 8);
}

FLASHMEM void fill_up_with_spaces_left_window()
{
  do
  {
    display.print(" ");
  } while (display.getCursorX() < 36 * CHAR_width_small);
}

FLASHMEM void fill_up_with_spaces_left_window_filemanager()
{
  do
  {
    display.print(" ");
  } while (display.getCursorX() < 27 * CHAR_width_small);
}

#if defined APC
extern void apc_mute_matrix();
extern void check_and_clear_row3();
#endif

// "Name Voice" is in the menu twice (Dexed and Load/Save). OTHER_getIDFromFunction()
// only returns the first entry's ID, so an ID compare misses the second one.
// The page sets this flag itself instead.
static bool voice_name_page_active = false;

FLASHMEM bool legacy_touch_button_back_page() //legacy, 2 line text pages with touch back button
{
  if (voice_name_page_active ||
    page_is(UI_handle_OP) ||
    page_is(UI_func_sysex_send_voice) ||
    page_is(UI_func_save_voice) ||
    page_is(UI_func_smart_filter) ||
    page_is(UI_func_load_performance) ||
    page_is(UI_func_save_performance) ||
    page_is(UI_func_set_performance_name) ||
    page_is(UI_func_set_multisample_name) ||
    page_is(UI_func_set_braids_name) ||
    page_is(UI_func_sysex_receive_bank) ||
    page_is(UI_func_sysex_send_bank) ||
    page_is(UI_func_stereo_mono) ||
    page_is(UI_func_midi_soft_thru) ||
    page_is(UI_func_favorites) ||
    page_is(UI_func_startup_performance) ||
    page_is(UI_func_startup_page))
    return true;
  else
    return false;
}

// legacy pages that edit a name with UI_select_name()
FLASHMEM static bool legacy_name_page()
{
  return voice_name_page_active ||
    page_is(UI_func_set_performance_name) ||
    page_is(UI_func_set_multisample_name) ||
    page_is(UI_func_set_braids_name);
}

// other pages that change one value directly with up/down (no edit state)
FLASHMEM static bool direct_value_page()
{
  return page_is(UI_func_recorder);   // file number
}

#if defined (MDT_CIRCLE)
// D-pad/arrow key direction for host builds (hostwindow.cpp): true = "edit" mapping
// (up increases the value), false = navigation mapping
bool ui_dpad_edit_mode(void)
{
  if (legacy_name_page())
    return edit_mode_global;   // char edit: edit mapping, cursor move: navigation
  if (legacy_touch_button_back_page() &&
    !page_is(UI_func_midi_soft_thru))
    return true;               // legacy 2-line pages change the value directly
  if (direct_value_page())
    return true;
  // mixer: the faders run left to right, so up = next fader to the right,
  // the same direction as up = more level in edit mode
  if (page_is(UI_func_mixer))
    return true;

  return global_edit_state != 0;
}

// D-pad key repeat interval for host builds (hostwindow.cpp), from
// System Settings > gamepad speed (60..500 ms)
unsigned ui_gamepad_repeat_ms(void)
{
  const unsigned ms = configuration.sys.gamepad_speed;
  return (ms >= 60 && ms <= 500) ? ms : 100;   // fallback before the config is loaded
}
#endif

#if defined MUSIKANDMORE && !defined MINI_ENCODER
FLASHMEM void UI_func_encoder_address_setup(uint8_t param) {
  if (LCDML.FUNC_setup()) {
    display.fillScreen(COLOR_BACKGROUND);
  }
  if (LCDML.FUNC_loop()) {
    ;
  }
  if (LCDML.FUNC_close()) {
    display.fillScreen(COLOR_BACKGROUND);
  }
}
#endif


// System Settings, or one of the old entries that open it on their own row
FLASHMEM bool system_settings_page_open()
{
  const uint8_t id = LCDML.FUNC_getID();
  return id == page_id(UI_func_system_settings)
    || id == page_id(UI_func_stereo_mono)
    || id == page_id(UI_func_favorites)
    || id == page_id(UI_func_startup_performance)
    || id == page_id(UI_func_startup_page);
}

FLASHMEM bool touch_button_back_page() //modern pages with touch back button
{
  if (page_is(UI_func_voice_editor) ||
    page_is(UI_func_dexed_controllers) ||
    page_is(UI_func_drums) ||
    system_settings_page_open() ||
    page_is(UI_func_load_performance) ||
    page_is(UI_func_save_performance) ||
    page_is(UI_func_recorder) ||
    page_is(UI_func_midiplayer) ||
    page_is(UI_func_slice_editor) ||
    page_is(UI_func_microsynth) ||
    page_is(UI_func_noisemaker) ||
    page_is(UI_func_midi_channels) ||
    page_is(UI_func_dexed_setup) ||
#if defined MUSIKANDMORE && defined MINI_ENCODER
    page_is(UI_func_encoder_address_setup) ||
#endif
    page_is(UI_func_mixer)
    ) {
    return true;
  }
  else {
    return false;
  }
}

// the pages with a sub-view the back push closes first: true when it did
extern bool UI_midi_channels_back(void);   // its checkbox list

FLASHMEM void ui_back(void)
{
  if (page_is(UI_func_midi_channels) && UI_midi_channels_back())
    return;
  LCDML.BT_quit();
}

FLASHMEM void border1_clear() // upper left
{
  checkWebRemote();
  display.fillRect(0, CHAR_height, CHAR_width * 19, CHAR_height * display_rows, COLOR_BACKGROUND);
}

FLASHMEM void border3_clear() // lower left
{
  checkWebRemote();
  display.fillRect(0, CHAR_height * 5 - 4, CHAR_width * 17, DISPLAY_HEIGHT - CHAR_height * 5 + 3, COLOR_BACKGROUND);
}

FLASHMEM void border3_large() // lower left+right as one window
{
  checkWebRemote();
  display.drawRect(0, CHAR_height * 6 - 4, DISPLAY_WIDTH, DISPLAY_HEIGHT - CHAR_height * 6 + 4, GREY4);
}

FLASHMEM void border3_large_clear() // lower left+right as one window
{
  checkWebRemote();
  display.fillRect(0, CHAR_height * 5, DISPLAY_WIDTH, DISPLAY_HEIGHT - CHAR_height * 5, COLOR_BACKGROUND);
}





bool song_page_full_draw_pattern_complete = false;
bool song_page_full_draw_chain_complete = false;
bool song_page_full_draw_transpose_complete = false;
uint8_t temp_int_song_page;



// FLASHMEM void print_chain_matrix_in_song_page()
// {
//   if (seq.tracktype_or_instrument_assign > 0 && seq.tracktype_or_instrument_assign < 3) // select track for instrument assignment
//   {
//     sub_song_print_instruments(DARKGREEN, COLOR_BACKGROUND);
//   }

//   else if (seq.tracktype_or_instrument_assign > 4 && seq.tracktype_or_instrument_assign < 7) // select track for tracktype assignment
//   {
//     sub_song_print_tracktypes();
//   }

//   if (seq.tracktype_or_instrument_assign < 2 || seq.tracktype_or_instrument_assign == 6 || seq.tracktype_or_instrument_assign == 10 ||
//     seq.tracktype_or_instrument_assign == 11 || seq.tracktype_or_instrument_assign == 8) // normal mode: show song grid, chain..
//   {
//     bool drawtrack[NUM_SEQ_TRACKS] = { false, false, false, false, false, false, false, false };
//     if (seq.cursor_scroll == 0 || seq.cursor_scroll == 15 || seq.tracktype_or_instrument_assign == 6 ||
//       seq.tracktype_or_instrument_assign == 11)
//       song_page_full_draw_pattern_complete = false;

//     if (seq.cursor_scroll < 16 && song_page_full_draw_pattern_complete && seq.tracktype_or_instrument_assign != 1)
//     {
//       if (seq.selected_track == 0)
//       {
//         drawtrack[7] = true;
//         drawtrack[0] = true;
//         drawtrack[1] = true;
//       }
//       else if (seq.selected_track == 7)
//       {
//         drawtrack[6] = true;
//         drawtrack[7] = true;
//         drawtrack[0] = true;
//       }
//       else
//       {
//         drawtrack[seq.selected_track] = true;
//         drawtrack[seq.selected_track + 1] = true;
//         drawtrack[seq.selected_track - 1] = true;
//       }
//     }
//     else
//     { // draw everything
//       drawtrack[0] = true;
//       drawtrack[1] = true;
//       drawtrack[2] = true;
//       drawtrack[3] = true;
//       drawtrack[4] = true;
//       drawtrack[5] = true;
//       drawtrack[6] = true;
//       drawtrack[7] = true;

//     }

//     for (uint8_t x = 0; x < NUM_SEQ_TRACKS; x++)
//     {
//       for (uint8_t y = 0; y < 16; y++) // visible song steps
//       {
//         uint8_t lineheight = 10;

//         if (seq.cycle_touch_element < 7 || seq.tracktype_or_instrument_assign == 11)
//         {
//           if (drawtrack[x])
//           {
//             if ((y == seq.cursor_scroll && x == seq.selected_track) || seq.tracktype_or_instrument_assign == 11 ||
//               (y == seq.cursor_scroll && x == 0 && seq.loop_edit_step == 1) || //is in loop edit, change trk0 to default state
//               (y == seq.cursor_scroll && x == seq.previous_track) ||
//               (y == seq.cursor_scroll_previous && x == seq.selected_track) ||
//               seq.cursor_scroll == 15 || // not optimized when scrolling out of initial visible range (first 16 steps)
//               (seq.cursor_scroll == 0 && song_page_full_draw_pattern_complete == false) || //not optimized when scrolling screen back
//               seq.quicknav_pattern_to_song_jump) //returned from pattern editor to song view
//             {
//               display.setCursor(6 * CHAR_width_small + (2 * CHAR_width) * x, y * lineheight + CHAR_height_small * 8);

//               if (seq.tracktype_or_instrument_assign == 11 && y >= seq.cursor_scroll && y <= seq.cursor_scroll + (seq.loop_end - seq.loop_start))
//                 display.setTextColor(COLOR_SYSTEXT, RED); //copy mode
//               else if ((seq.tracktype_or_instrument_assign == 10 && y + seq.scrollpos >= seq.loop_start && y + seq.scrollpos <= seq.loop_end) ||
//                 (seq.tracktype_or_instrument_assign == 11 && y + seq.scrollpos >= seq.loop_start && y + seq.scrollpos <= seq.loop_end))

//                 display.setTextColor(COLOR_SYSTEXT, DARKGREEN); //copy mode

//               else if (seq.tracktype_or_instrument_assign == 10 || seq.tracktype_or_instrument_assign == 11) // dim down non copied lines to make more clear what is happening
//                 display.setTextColor(GREY3, COLOR_BACKGROUND);
//               else if (y == seq.cursor_scroll && x == seq.selected_track && global_edit_state == false && seq.loop_edit_step == 0 && seq.tracktype_or_instrument_assign == 0)
//                 set_track_type_color_inverted(x);
//               else if (y == seq.cursor_scroll && x == seq.selected_track && global_edit_state && seq.cycle_touch_element == 5 && seq.loop_edit_step == 0)
//                 display.setTextColor(COLOR_SYSTEXT, RED);
//               else if (y == seq.cursor_scroll && x == seq.selected_track && global_edit_state && seq.cycle_touch_element != 5 && seq.loop_edit_step == 0)
//                 display.setTextColor(RED, COLOR_BACKGROUND);
//               else
//                 set_track_type_color(x);

//               if (global_edit_state && seq.cycle_touch_element == 5 && x == seq.selected_track && y == seq.cursor_scroll) // is in song edit mode
//               {
//                 if (temp_int_song_page == NUM_CHAINS)
//                 {
//                   temp_int_song_page = 99; // Select empty step/chain
//                   seq.song[x][y + seq.scrollpos] = temp_int_song_page;
//                   temp_int_song_page = NUM_CHAINS;
//                 }
//                 else
//                   seq.song[x][y + seq.scrollpos] = temp_int_song_page;
//               }

//               if (seq.song[x][y + seq.scrollpos] < 99)
//               {
//                 print_formatted_number(seq.song[x][y + seq.scrollpos], 2);
//                 if (y == seq.cursor_scroll && x == seq.selected_track)
//                 {
//                   display.setCursor(6 * CHAR_width_small + (2 * CHAR_width) * x, y * lineheight + CHAR_height_small * 8);
//                   print_formatted_number(seq.song[x][y + seq.scrollpos], 2, x, seq.scrollpos, 1, true);
//                 }

// #if defined APC
//                 if (APC_MODE == APC_SONG)
//                 {
//                   if (y == seq.cursor_scroll && x == seq.selected_track && global_edit_state == false && seq.loop_edit_step == 0 && seq.tracktype_or_instrument_assign == 0)
//                     handleNoteOn(11, 64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 1);
//                   else
//                     handleNoteOn(6, 64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 1);
//                 }
// #endif
//               }
//               else
//               {
//                 display.print(F("--"));
//                 if (y == seq.cursor_scroll && x == seq.selected_track)
//                 {
//                   display.setCursor(6 * CHAR_width_small + (2 * CHAR_width) * x, y * lineheight + CHAR_height_small * 8);
//                   print_formatted_number(0, 2, x, seq.scrollpos, 1, false);
//                 }
// #if defined APC
//                 if (APC_MODE == APC_SONG)
//                 {
//                   if (y == seq.cursor_scroll && x == seq.selected_track && global_edit_state == false && seq.loop_edit_step == 0 && seq.tracktype_or_instrument_assign == 0)
//                     handleNoteOn(11, 64 - 8 + x - (y * 8), 5, 1);
//                   else
//                     handleNoteOn(6, 64 - 8 + x - (y * 8), 0, 1);
//                 }
// #endif
//               }
//             }
//           }
//         }
//       }
//     }
//   }
//   song_page_full_draw_pattern_complete = true;
// }




uint8_t song_previous_displayed_chain = 99;
uint8_t chain_endline = 99;


uint8_t chain_warning_number_buffer;



FLASHMEM uint8_t midiNoteToSampleNote(uint8_t note) {

  // check custom midi mapping
  for (uint8_t c = 0; c < NUM_CUSTOM_MIDI_MAPPINGS; c++)
  {
    if (note == custom_midi_map[c].in && custom_midi_map[c].type == 1)
    {
      note = custom_midi_map[c].out;
      break;
    }
  }

  // TODO: eliminate magic numbers
  const uint8_t offset = (note > 209) ? 210 : 18;
  return note - offset;
}

FLASHMEM const char* get_drum_name_from_note(uint8_t note)
{
  const uint8_t sampleNote = midiNoteToSampleNote(note);
  const char* name;
  if (sampleNote < NUM_DRUMSET_CONFIG) {
    name = basename(drum_config[sampleNote].name);
  }
  else {
    name = " ";
  }
  return name;
}









uint8_t screensaver_mode_active;
int screensaver_switcher_timer;
extern uint16_t screensaver_counthue;
extern uint8_t screensaver_brightness;

#ifndef ESP_DISPLAY
bool flock_running = false;
extern void terrain_init();
extern void terrain_frame();
extern void flock_init();
extern void flock_frame();
extern void CM5_init();
extern void CM5_frame_I();
extern void CM5_frame_II();
extern void gol_setup();
extern void gol_loop();
#endif
extern bool wakeScreenFlag;

#if defined ESP_DISPLAY
extern void sendScreensaverStop();
#endif

FLASHMEM void resetScreenTimer() {
  LCDML.SCREEN_resetTimer();

#if defined ESP_DISPLAY
  sendScreensaverStop();
#endif

  if (page_is(mFunc_screensaver)) {
    int id = LCDML.MENU_getLastActiveFunctionID();
    if (id != _LCDML_NO_FUNC) {
      LCDML.OTHER_jumpToID(id);
    }
    else {
      LCDML.FUNC_goBackToMenu();
    }
  }
}

FLASHMEM void print_screensaver_mode()
{
  if (configuration.sys.screen_saver_mode == ScreenSaver::RANDOM)
    display.print(F("RANDOM "));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::QIX)
    display.print(F("QIX    "));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::CUBE)
    display.print(F("CUBE   "));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::SWARM)
    display.print(F("SWARM  "));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::TERRAIN)
    display.print(F("TERRAIN"));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::GAMEOFLIFE)
    display.print(F("GO LIFE"));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::CM5_I)
    display.print(F("CM5 I "));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::CM5_II)
    display.print(F("CM5 II"));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::BLACKSCREEN)
    display.print(F("BLACK "));
  else if (configuration.sys.screen_saver_mode == ScreenSaver::DISABLED)
    display.print(F("OFF    "));

  else
    display.print(F("ERROR  "));
}

FLASHMEM void print_screensaver_mode_active()
{
  if (fade_text > 1)
  {
    if (screensaver_mode_active == ScreenSaver::QIX)
      display.print(F("QIX"));
    else if (screensaver_mode_active == ScreenSaver::CUBE)
      display.print(F("CUBE"));
    else if (screensaver_mode_active == ScreenSaver::SWARM)
      display.print(F("SWARM"));
    else if (screensaver_mode_active == ScreenSaver::TERRAIN)
      display.print(F("TERRAIN"));
    else if (screensaver_mode_active == ScreenSaver::GAMEOFLIFE)
      display.print(F("GO LIFE"));
    else if (screensaver_mode_active == ScreenSaver::CM5_I)
      display.print(F("CM5 I"));
    else if (screensaver_mode_active == ScreenSaver::CM5_II)
      display.print(F("CM5 II"));
    else if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
      display.print(F("BLACK "));
    else if (screensaver_mode_active == ScreenSaver::DISABLED)
      display.print(F("OFF"));

    else
      display.print(F("ERROR"));
  }
  else
    display.print(F("       "));
}

FLASHMEM void sc_name_fade()
{
  if (fade_text > 1)
  {
    display.setTextSize(0);
    display.setCursor(10, DISPLAY_HEIGHT - CHAR_height_small * 2);
    if (screensaver_mode_active == ScreenSaver::CM5_I)
      display.setCursor(81, DISPLAY_HEIGHT - CHAR_height_small * 2);
    int col = ColorHSV(0, 0, fade_text);
    display.setTextColor(col, COLOR_BACKGROUND);
    print_screensaver_mode_active();
    if (fade_text > 1)
      fade_text = fade_text / 1.02;
  }
}


// the BLACK screensaver: a small, dim MDT that moves every 5 seconds. Only its
// two spots are drawn, the old one in black. start: nothing is on the screen
FLASHMEM static void blackscreen_frame(bool start)
{
  constexpr uint32_t STAY_MS = 5000;
  constexpr int16_t W = 3 * CHAR_width_small, H = CHAR_height_small;
  DMAMEM static int16_t x, y;                     // (RAM2: set by the start)
  DMAMEM static uint32_t since;
  if (start) x = -1;
  else if (millis() - since < STAY_MS) return;
  since = millis();
  display.setTextSize(1);
  if (x >= 0) {
    display.setTextColor(COLOR_BACKGROUND, COLOR_BACKGROUND);
    display.setCursor(x, y);
    display.print(F("MDT"));
  }
  x = (int16_t)random(DISPLAY_WIDTH - W);
  y = (int16_t)random(DISPLAY_HEIGHT - 3 * H);    // (above the screensaver's name, which fades there)
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  display.setCursor(x, y);
  display.print(F("MDT"));
}

#if defined (ESP_DISPLAY)
extern void start_screensaver_on_esp(uint8_t id);

// *********************************************************************
FLASHMEM void mFunc_screensaver(uint8_t param) // screensaver
// *********************************************************************
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    fade_text = 255;
    encoderDir[ENC_R].reset();
    // remove compiler warnings when the param variable is not used:
    LCDML_UNUSED(param);
#if defined LED_RINGS
    oled_ring_screensaver_start();
#endif
    if (configuration.sys.screen_saver_mode == ScreenSaver::RANDOM)
    {
      // randomSeed(analogRead(0));
      screensaver_mode_active = random(ScreenSaver::NUM_SCREENSAVERS - 2) + 1; // skip 0, since that is for random
    }
    else {
      screensaver_mode_active = configuration.sys.screen_saver_mode;
    }

    if (configuration.sys.screen_saver_mode == ScreenSaver::RANDOM)
      start_screensaver_on_esp(screensaver_mode_active);
    else if (screensaver_mode_active == ScreenSaver::QIX)
      start_screensaver_on_esp(ScreenSaver::QIX);
    else if (screensaver_mode_active == ScreenSaver::CUBE)
      start_screensaver_on_esp(ScreenSaver::CUBE);
    else if (screensaver_mode_active == ScreenSaver::SWARM)
    {
      start_screensaver_on_esp(ScreenSaver::SWARM);
    }
    else if (screensaver_mode_active == ScreenSaver::TERRAIN)
    {
      start_screensaver_on_esp(ScreenSaver::TERRAIN);
    }
    else if (screensaver_mode_active == ScreenSaver::GAMEOFLIFE)
    {
      start_screensaver_on_esp(ScreenSaver::GAMEOFLIFE);
    }

    else if (screensaver_mode_active == ScreenSaver::CM5_I)
    {
      start_screensaver_on_esp(ScreenSaver::CM5_I);
      screensaver_switcher_timer = screensaver_switcher_timer + 5; //since the framerate is slower on purpose
    }
    else if (screensaver_mode_active == ScreenSaver::CM5_II)
    {
      start_screensaver_on_esp(ScreenSaver::CM5_II);
      screensaver_switcher_timer = screensaver_switcher_timer + 5; //since the framerate is slower on purpose
    }
    else if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
    {
      start_screensaver_on_esp(ScreenSaver::BLACKSCREEN);
    }
    if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
      blackscreen_frame(true);

    // setup function
    LCDML.FUNC_setLoopInterval(SCREENSAVER_INTERVAL_MS); // screensaver FUNC_loop() call interval
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
#if defined LED_RINGS
    oled_ring_screensaver_update();
#endif
    checkWebRemote();
    if (wakeScreenFlag || LCDML.BT_checkAny()) {
      // fast wakeup from MIDI noteOn event and touch presses
      resetScreenTimer();
    }

    if (++screensaver_counthue > SCREENSAVER_MAX_COUNTHUE) {
      screensaver_counthue = 0;
    }

    if (configuration.sys.screen_saver_mode == ScreenSaver::RANDOM)
    {
      screensaver_switcher_timer++;
      if (screensaver_switcher_timer > SCREENSAVER_STAY_TIME)
      {
        fade_text = 255;
        screensaver_switcher_timer = 0;
        //randomSeed(analogRead(0));
        uint8_t oldScreenSaver = screensaver_mode_active;
        while (oldScreenSaver == screensaver_mode_active) {
          screensaver_mode_active = random(ScreenSaver::NUM_SCREENSAVERS - 2) + 1; // skip 0, since that is for random
        }
        start_screensaver_on_esp(screensaver_mode_active);
        if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
          blackscreen_frame(true);
      }

      if (screensaver_switcher_timer > (SCREENSAVER_STAY_TIME - SCREENSAVER_FADE_TIME)) {
        if (screensaver_brightness > SCREENSAVER_BRIGHTNESS_STEP) {
          screensaver_brightness -= SCREENSAVER_BRIGHTNESS_STEP;
        }
      }
      else if (screensaver_switcher_timer < SCREENSAVER_FADE_TIME) {
        if (screensaver_brightness < 255 - SCREENSAVER_BRIGHTNESS_STEP) {
          screensaver_brightness += SCREENSAVER_BRIGHTNESS_STEP;
        }
      }
      else {
        screensaver_brightness = 255;
      }
    }

#if defined APC
    if (screensaver_counthue % 8 == 0)
      apc(random(64), 0, 0);
    else  if (screensaver_counthue % 9 == 0)
      apc(random(64), 36, random(5) + 1);
    else if (screensaver_counthue % 183 == 0)
      apc(random(64), 5, 6);
#endif

    if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
      blackscreen_frame(false);
    sc_name_fade();

  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
#if defined LED_RINGS
    oled_ring_screensaver_stop();
#endif
    if (configuration.sys.screen_saver_mode != ScreenSaver::DISABLED)
    {
      encoderDir[ENC_L].reset();
      encoderDir[ENC_R].reset();
      display.fillScreen(COLOR_BACKGROUND);
      sendScreensaverStop();
      checkWebRemote();
      display.fillScreen(COLOR_BACKGROUND);

#if defined APC
      apc_clear_grid();
#endif
    }
  }
}

#else
// *********************************************************************
FLASHMEM void mFunc_screensaver(uint8_t param) // screensaver
// *********************************************************************
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
#if defined LED_RINGS
    oled_ring_screensaver_start();
#endif

    fade_text = 255;
    encoderDir[ENC_R].reset();
    // remove compiler warnings when the param variable is not used:
    LCDML_UNUSED(param);
    display.fillScreen(0);

    //screensaver_counthue = random(SCREENSAVER_MAX_COUNTHUE);
    InitializeCube();

    if (configuration.sys.screen_saver_mode == ScreenSaver::RANDOM)
    {
      //randomSeed(analogRead(0));
      screensaver_mode_active = random(ScreenSaver::NUM_SCREENSAVERS - 2) + 1; // skip 0, since that is for random
    }
    else {
      screensaver_mode_active = configuration.sys.screen_saver_mode;
    }

    if (screensaver_mode_active == ScreenSaver::TERRAIN) {
      terrain_init();
    }

    if (screensaver_mode_active == ScreenSaver::GAMEOFLIFE) {

      gol_setup();
    }

    if (screensaver_mode_active == ScreenSaver::CM5_I || screensaver_mode_active == ScreenSaver::CM5_II) {
      CM5_init();
    }
    if (screensaver_mode_active == ScreenSaver::BLACKSCREEN) {
      blackscreen_frame(true);             // (the screen is black already)
    }

    // setup function
    LCDML.FUNC_setLoopInterval(SCREENSAVER_INTERVAL_MS); // screensaver FUNC_loop() call interval
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
#if defined LED_RINGS
    oled_ring_screensaver_update();
#endif
    checkWebRemote();
    if (wakeScreenFlag || LCDML.BT_checkAny()) {
      // fast wakeup from MIDI noteOn event and touch presses
      resetScreenTimer();
    }

    screensaver_counthue++;
    if (screensaver_counthue > SCREENSAVER_MAX_COUNTHUE)
      screensaver_counthue = 50;

    if (screensaver_mode_active == ScreenSaver::QIX)
      qix_screensaver();
    else if (screensaver_mode_active == ScreenSaver::CUBE)
      cube_screensaver();
    else if (screensaver_mode_active == ScreenSaver::SWARM)
    {
      if (flock_running == false)
      {
        flock_init();
        flock_running = true;
      }
      else
        flock_frame();
    }
    else if (screensaver_mode_active == ScreenSaver::TERRAIN)
    {
      terrain_frame();
    }
    else if (screensaver_mode_active == ScreenSaver::GAMEOFLIFE)
    {
      gol_loop();

      if (screensaver_counthue % 90 == 0 && random(2) == 0)
        gol_setup();
      screensaver_switcher_timer = screensaver_switcher_timer + 6;
    }

    else if (screensaver_mode_active == ScreenSaver::CM5_I)
    {
      CM5_frame_I();
      screensaver_switcher_timer = screensaver_switcher_timer + 5; //since the framerate is slower on purpose
    }
    else if (screensaver_mode_active == ScreenSaver::CM5_II)
    {
      CM5_frame_II();
      screensaver_switcher_timer = screensaver_switcher_timer + 5; //since the framerate is slower on purpose
    }
    else if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
    {
      blackscreen_frame(false);
    }

    if (configuration.sys.screen_saver_mode == ScreenSaver::RANDOM)
    {
      screensaver_switcher_timer++;
      if (screensaver_switcher_timer > SCREENSAVER_STAY_TIME)
      {
        fade_text = 255;
        screensaver_switcher_timer = 0;
        display.fillScreen(COLOR_BACKGROUND);

        //randomSeed(analogRead(0));
        uint8_t oldScreenSaver = screensaver_mode_active;
        while (oldScreenSaver == screensaver_mode_active) {
          screensaver_mode_active = random(ScreenSaver::NUM_SCREENSAVERS - 2) + 1; // skip 0, since that is for random
        }
        if (screensaver_mode_active == ScreenSaver::CUBE) { // reinit because 3dterrain messes up some of it's vars in same functions
          InitializeCube();
        }
        if (screensaver_mode_active == ScreenSaver::TERRAIN) { // reinit because 3dterrain messes up some of it's vars in same functions
          terrain_init();
        }
        if (screensaver_mode_active == ScreenSaver::GAMEOFLIFE) {
          gol_setup();
        }
        if (screensaver_mode_active == ScreenSaver::CM5_I || screensaver_mode_active == ScreenSaver::CM5_II) {
          CM5_init();
        }
        if (screensaver_mode_active == ScreenSaver::BLACKSCREEN)
          blackscreen_frame(true);
      }

      if (screensaver_switcher_timer > (SCREENSAVER_STAY_TIME - SCREENSAVER_FADE_TIME)) {
        if (screensaver_brightness > SCREENSAVER_BRIGHTNESS_STEP) {
          screensaver_brightness -= SCREENSAVER_BRIGHTNESS_STEP;
        }
      }
      else if (screensaver_switcher_timer < SCREENSAVER_FADE_TIME) {
        if (screensaver_brightness < 255 - SCREENSAVER_BRIGHTNESS_STEP) {
          screensaver_brightness += SCREENSAVER_BRIGHTNESS_STEP;
        }
      }
      else {
        screensaver_brightness = 255;
      }
    }

#if defined APC
    if (screensaver_counthue % 8 == 0)
      apc(random(64), 0, 0);
    else  if (screensaver_counthue % 9 == 0)
      apc(random(64), 36, random(5) + 1);
    else if (screensaver_counthue % 183 == 0)
      apc(random(64), 5, 6);
#endif

    sc_name_fade();

  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
#if defined LED_RINGS
    oled_ring_screensaver_stop();
#endif
    if (configuration.sys.screen_saver_mode != ScreenSaver::DISABLED)
    {
      encoderDir[ENC_L].reset();
      encoderDir[ENC_R].reset();
      display.fillScreen(COLOR_BACKGROUND);
#if defined APC
      apc_clear_grid();
#endif
    }
  }
}

#endif

FLASHMEM void setup_screensaver(void)
{
  configuration.sys.screen_saver_start = constrain(configuration.sys.screen_saver_start, 1, 59);
  if (configuration.sys.screen_saver_mode == ScreenSaver::DISABLED) // off
  {
    LCDML.SCREEN_disable();
  }
  else
  {
    // Enable Screensaver (screensaver menu function, time to activate in ms)
    LCDML.SCREEN_enable(mFunc_screensaver, configuration.sys.screen_saver_start * 60000); // from parameter in minutes
    // LCDML.SCREEN_enable(mFunc_screensaver, 2000); // quick screensaver test time
  }
}

FLASHMEM void setup_ui(void)
{
  _setup_rotation_and_encoders(true);

  if (LCDML.BT_setup())
  {
    ENCODER[ENC_R].begin();
    ENCODER[ENC_L].begin();

#ifdef PCM5102_MUTE_PIN
    pinMode(PCM5102_MUTE_PIN, OUTPUT);
    digitalWrite(PCM5102_MUTE_PIN, HIGH); // ENABLE/UNMUTE DAC
#endif
  }

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setTextSize(2);
  display.fillScreen(COLOR_BACKGROUND);

  // LCDMenuLib Setup
  LCDML_setup(_LCDML_DISP_cnt);

  // Enable Menu Rollover
  // LCDML.MENU_enRollover();
  setup_screensaver();
}

FLASHMEM void toggle_sequencer_play_status()
{
  if (seq_any_running())
    handleStop();
  else
    handleStart();
}

FLASHMEM boolean key_right()
{

  if (remote_MIDI_CC == 20)
  {
    remote_MIDI_CC = 0;
    return true;
  }

#ifdef ONBOARD_BUTTON_INTERFACE
  if (digitalRead(BI_RIGHT) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017 && !defined OLED_DISPLAYS
    setled(LED_RIGHT, HIGH);
#endif
    return true;
  }
#endif

  if (joysticks[0].getAxis(0) == GAMEPAD_RIGHT_0 && joysticks[0].getAxis(1) == GAMEPAD_RIGHT_1)
    return true;

#if defined(RA_DISPLAY)
  if (ra_panel_virt_right) { ra_panel_virt_right = false; return true; }
#endif
  return false;
}

FLASHMEM boolean key_left()
{
  if (remote_MIDI_CC == 21)
  {
    remote_MIDI_CC = 0;
    return true;
  }

#ifdef ONBOARD_BUTTON_INTERFACE
  if (digitalRead(BI_LEFT) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017 && !defined OLED_DISPLAYS
    setled(LED_LEFT, HIGH);
#endif
    return true;
  }
#endif

  if (joysticks[0].getAxis(0) == GAMEPAD_LEFT_0 && joysticks[0].getAxis(1) == GAMEPAD_LEFT_1)
    return true;

#if defined(RA_DISPLAY) 
  if (ra_panel_virt_left) { ra_panel_virt_left = false; return true; }
#endif
  return false;
}

FLASHMEM boolean key_up()
{

  if (remote_MIDI_CC == 22)
  {
    remote_MIDI_CC = 0;
    return true;
  }

#ifdef ONBOARD_BUTTON_INTERFACE
  if (digitalRead(BI_UP) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017 && !defined OLED_DISPLAYS
    setled(LED_UP, HIGH);
#endif
    return true;
  }
#endif

  if (joysticks[0].getAxis(0) == GAMEPAD_UP_0 && joysticks[0].getAxis(1) == GAMEPAD_UP_1)
    return true;

#if defined(RA_DISPLAY)
  if (ra_panel_virt_up) { ra_panel_virt_up = false; return true; }
#endif
  return false;
}

FLASHMEM boolean key_down()
{

  if (remote_MIDI_CC == 23)
  {
    remote_MIDI_CC = 0;
    return true;
  }

#ifdef ONBOARD_BUTTON_INTERFACE
  if (digitalRead(BI_DOWN) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017 && !defined OLED_DISPLAYS
    setled(LED_DOWN, HIGH);
#endif
    return true;
  }
#endif

  if (joysticks[0].getAxis(0) == GAMEPAD_DOWN_0 && joysticks[0].getAxis(1) == GAMEPAD_DOWN_1)
    return true;

#if defined(RA_DISPLAY) 
  if (ra_panel_virt_down) { ra_panel_virt_down = false; return true; }
#endif
  return false;
}


/***********************************************************************
   GENERAL UI ELEMENTS
 ***********************************************************************/

FLASHMEM bool increment_dexed_instance()
{
  const bool change = selected_instance_id < (NUM_DEXED - 1);
  if (change) {
    selected_instance_id++;
  }
  return change;
}

FLASHMEM void increment_dexed_instance_round_robin()
{
  selected_instance_id++;
  if (selected_instance_id == NUM_DEXED)
    selected_instance_id = 0;
}

FLASHMEM bool decrement_dexed_instance()
{
  const bool change = selected_instance_id > 0;
  if (change) {
    selected_instance_id--;
  }
  return change;
}

FLASHMEM void setModeColor(uint8_t selected_option)
{
  if (generic_temp_select_menu == selected_option)
  {
    display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
  }
  else
  {
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }

  if (generic_temp_select_menu == selected_option && global_edit_state == 1)
  {
    display.setTextColor(COLOR_SYSTEXT, RED);
  }
}

//#if defined LED_RINGS || defined LED_DEBUG
bool led_ring_preview_mode = false;
//#endif

#if defined GLOW
extern int glow_menu_item;
#endif

#if defined LED_RINGS || defined LED_DEBUG
void custom_value_to_rgb(uint8_t value, uint8_t& r, uint8_t& g, uint8_t& b);
extern int glow_input_value;
extern int glow_limit_min;
extern int glow_limit_max;

extern float get_led_brightness_factor(uint8_t relIdx, uint8_t gradient);

static const char* scheme_names[] = {
  "GREEN", "BLUE", "RED", "RAINBOW", "WARM",
  "COOL", "PURPLE", "GOLD", "FIRE", "OCEAN", "CUSTOM"
};
#define NUM_SCHEMES 11

extern void get_led_color(uint8_t ring, uint8_t scheme, float pos, uint8_t& r, uint8_t& g, uint8_t& b);

FLASHMEM static void draw_led_gradient_preview(uint8_t ring, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
  uint8_t scheme, uint8_t custom_start, uint8_t custom_end,
  uint8_t gradient) {
  for (uint16_t i = 0; i < w; i++) {
    // Map pixel position to LED index 0..23 (continuous)
    float pos = (float)i / (w - 1);
    uint8_t ledIdx = (uint8_t)(pos * 23.0f);   // 0..23
    float ledPos = (float)ledIdx / 23.0f;      // for colour interpolation within the scheme

    uint8_t r, g, b;
    if (scheme == 10) {
      if (custom_start <= 100 && custom_end <= 100) {
        // Pure hue-to-hue interpolation
        float h_start = (float)custom_start * 3.59f;
        float h_end = (float)custom_end * 3.59f;
        float hue = h_start + (h_end - h_start) * ledPos;
        uint16_t color = ColorHSV((uint16_t)hue, 255, 255);
        r = (color >> 11) & 0x1F; r <<= 3;
        g = (color >> 5) & 0x3F; g <<= 2;
        b = color & 0x1F; b <<= 3;
      }
      else {
        // Any endpoint in the greyscale band -> interpolate in RGB
        uint8_t r0, g0, b0, r1, g1, b1;
        custom_value_to_rgb(custom_start, r0, g0, b0);
        custom_value_to_rgb(custom_end, r1, g1, b1);
        r = r0 + (r1 - r0) * ledPos;
        g = g0 + (g1 - g0) * ledPos;
        b = b0 + (b1 - b0) * ledPos;
      }
    }
    else {
      get_led_color(ring, scheme, ledPos, r, g, b);
    }

    // Apply brightness gradient based on LED index
    float factor = get_led_brightness_factor(ledIdx, gradient);
    r = (uint8_t)(r * factor);
    g = (uint8_t)(g * factor);
    b = (uint8_t)(b * factor);
    uint16_t color = RGB24toRGB565(r, g, b);
    display.drawLine(x + i, y, x + i, y + h, color);
  }
}

#endif

// only used for displaying value as a bar-graph display without numeric value, borders or other extras
FLASHMEM void print_fast_level_indicator(uint8_t x, uint8_t y, int16_t input_value, int16_t limit_min, int16_t limit_max)
{
  if (limit_min >= 0)
  { // filled bar
    uint8_t split = (5 * CHAR_width_small - 2) * (input_value - limit_min) / (limit_max - limit_min);
    checkWebRemote();
    if (split < 5 * CHAR_width_small - 2)
      display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + split, 10 * y + 1, 5 * CHAR_width_small - 2 - split, 5, COLOR_BACKGROUND);
    checkWebRemote();
    if (split > 0)
      display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y + 1, split, 5, RED);
  }
}

#if defined GLOW
extern void set_glow_bargraph(uint8_t x, uint8_t y, int glow_input_value,
  int menuitem, int min, int max,
  const char* zero_name, bool pad_zeros = true);
extern void set_glow_panbar(uint8_t x, uint8_t y, int glow_input_value, int menuitem);
#endif

// ---------------------------------------------------------------------------
// print_small_scaled_bar
//
//   +-------+--------------------------+
//   | 4-char label / number field      |  followed by an optional 5-char bar
//   +-------+--------------------------+
//
// Two overloads:
//   9-arg (real implementation)  — accepts `pad_zeros`
//   8-arg (compatibility)        — forwards with pad_zeros = true
//
// Callers like touch.cpp that still see the old 8-arg prototype in touch.h
// will link against the 8-arg overload. Existing callers that pass NULL for
// zero_name keep working exactly as before.
// ---------------------------------------------------------------------------

FLASHMEM void print_small_scaled_bar(uint8_t x, uint8_t y, int16_t input_value,
  int16_t limit_min, int16_t limit_max,
  int16_t selected_option, boolean show_bar,
  const char* zero_name, bool pad_zeros)
{
#if defined LED_RINGS || defined LED_DEBUG
  if (selected_option == generic_temp_select_menu) {
    glow_input_value = input_value;
    glow_limit_min = limit_min;
    glow_limit_max = limit_max;
  }
#endif

  setCursor_textGrid_small(x, y);
#if defined GLOW
  if (global_edit_state == 0)
    set_glow_bargraph(x, y, input_value, selected_option, limit_min, limit_max,
      zero_name, pad_zeros);
#endif

#if defined(ESP_DISPLAY)
  uint8_t highlight = 0;
  if (generic_temp_select_menu == selected_option) {
    highlight = global_edit_state ? 2 : 1;
  }
  if ((limit_max - limit_min) > 255) {
    display.drawESPParamBar16(x, y, (uint16_t)input_value, (uint16_t)limit_min,
      (uint16_t)limit_max, highlight, show_bar, zero_name);
  }
  else if (limit_min < 0) {
    uint8_t val8 = input_value + 100;
    uint8_t min8 = 1;
    uint8_t max8 = 199;
    display.drawESPParamBar(x, y, val8, min8, max8, highlight, show_bar, zero_name);
  }
  else {
    uint8_t val8 = constrain(input_value, 0, 255);
    uint8_t min8 = limit_min;
    uint8_t max8 = limit_max;
    display.drawESPParamBar(x, y, val8, min8, max8, highlight, show_bar, zero_name);
  }
#endif

#if defined(ESP_DISPLAY)
  esp_draw = false;
#endif

  setModeColor(selected_option);
  if (limit_min == 0 && limit_max == 1)
    display.print(input_value ? F("ON ") : F("OFF"));
  else if (zero_name != NULL && input_value == 0)
    display.print(zero_name);
  else if (zero_name != NULL && input_value == 17)
    display.print(zero_name);
  else if (limit_min < 0)
    print_formatted_number_signed(input_value, 2);
  else if (!pad_zeros) {
    uint8_t field_w = (limit_max < 100) ? 2 : (limit_max < 1000) ? 3 : 4;
    char buf[8];
    snprintf(buf, sizeof(buf), PSTR("%-*u"), field_w, (unsigned)input_value);
    display.print(buf);
  }
  else if (limit_max < 100) {
    setCursor_textGrid_small(x + 1, y);
    print_formatted_number(input_value, 2);
  }
  else if (limit_max < 1000) {
    print_formatted_number(input_value, 3);
  }
  else {
    print_formatted_number(input_value, 4);
  }

  if (show_bar)
  {
    checkWebRemote();
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y,
      5 * CHAR_width_small, 7,
      input_value == 0 ? GREY2 : COLOR_SYSTEXT);

    if (limit_min >= 0) {
      uint8_t split = (5 * CHAR_width_small - 2) * (input_value - limit_min) / (limit_max - limit_min);
      checkWebRemote();
      if (split < 5 * CHAR_width_small - 2)
        display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + split,
          10 * y + 1, 5 * CHAR_width_small - 2 - split, 5, COLOR_BACKGROUND);
      checkWebRemote();
      if (split > 0)
        display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1,
          10 * y + 1, split, 5, COLOR_PITCHSMP);
    }
    else {
      uint8_t split = (5 * CHAR_width_small - 2 - 3) * (input_value - limit_min) / (limit_max - limit_min);
      checkWebRemote();
      display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1,
        10 * y + 1, 5 * CHAR_width_small - 2, 7 - 2, COLOR_BACKGROUND);
      checkWebRemote();
      display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + split,
        10 * y + 1, 3, 5, COLOR_PITCHSMP);
    }
  }
#if defined(ESP_DISPLAY)
  esp_draw = true;
#endif
}

// 8-arg compatibility overload — forwards to the 9-arg version with
// pad_zeros = true, preserving the exact behaviour of every pre-existing
// caller (touch.cpp and friends).
FLASHMEM void print_small_scaled_bar(uint8_t x, uint8_t y, int16_t input_value,
  int16_t limit_min, int16_t limit_max,
  int16_t selected_option, boolean show_bar,
  const char* zero_name = NULL)
{
  print_small_scaled_bar(x, y, input_value, limit_min, limit_max,
    selected_option, show_bar, zero_name, true);
}

FLASHMEM void _print_panbar_value(uint8_t input_value)
{
  if (input_value < 20)
  {
    display.print(F("L"));
    print_formatted_number(20 - input_value, 2);
  }
  else if (input_value > 20)
  {
    display.print(F("R"));
    print_formatted_number(input_value - 20, 2);
  }
  else
  {
    display.print(F("C"));
    print_formatted_number(input_value - 20, 2);
  }
}

FLASHMEM void print_small_intbar(uint8_t x, uint8_t y, uint8_t input_value, uint8_t selected_option, boolean show_bar, boolean show_zero)
{
  print_small_scaled_bar(x, y, input_value, 0, 100, selected_option, show_bar, show_zero ? NULL : (const char*)F("OFF"));
  //set_glow(x,y,input_value,selected_option,0,100,show_zero ? NULL : (const char*)F("OFF"));
}

bool esp_draw = true;

FLASHMEM void print_small_panbar(uint8_t x, uint8_t y, uint8_t input_value, uint8_t selected_option)
{
  setCursor_textGrid_small(x, y);
#if defined GLOW
  set_glow_panbar(x, y, input_value, selected_option);
#endif

#if defined(ESP_DISPLAY)
  uint8_t highlight = 0;
  if (generic_temp_select_menu == selected_option) {
    highlight = global_edit_state ? 2 : 1;
  }
  display.drawESPPanBar(x, y, input_value, highlight);
#endif

#if defined(ESP_DISPLAY)
  esp_draw = false;
#endif
  setModeColor(selected_option);
  _print_panbar_value(input_value);
  checkWebRemote();
  display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 5 * CHAR_width_small, 7, COLOR_SYSTEXT);
  checkWebRemote();
  display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1, 10 * y + 1, 5 * CHAR_width_small - 2, 7 - 2, COLOR_BACKGROUND);
  display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + input_value / 1.60, 10 * y + 1, 3, 5, COLOR_PITCHSMP);
#if defined(ESP_DISPLAY)
  esp_draw = true;
#endif
}


// Store a generic parameter editor.
//
// The editor has
// - a name, as shown on screen
// - a position on screen (x,y),
// - a select_id defining its position in the selection order (usually assigned automatically)
// - limits for its value
// - a fast flag, to enable accelerated changes of large values (also set automatically for large ranges)
// - a pointer to the value to adjust, can be NULL if only custom setters / getters are used.
// - a pointer to a getter function (can be set automatically for simple editors, using the value pointer)
// - a pointer to a setter function (can be set automatically for simple editors, using the value pointer)
// - a pointer to a renderer (can be null to provide the default small-scaled-bar-with-number editor)
class Editor
{
  friend class UI;

private:
  // Helper function to determine the acceleration level based on range  // too many side effects, have to come up with something better
  FLASHMEM  int get_accel_level(int16_t value_range) {
    // if (value_range > 1000) {
    //   return 3; // Super-fast (for very large ranges)
    // }
    // if (value_range > 500) {
    //   return 2; // Fast (for large ranges)
    // }
    // if (value_range > 260) {
    //   return 1; // Normal fast (for medium ranges)
    // }
    return 0; // Default step of 1 (for small ranges)
  }

  // Changed from a bool 'fast' to an int 'accel_level'
  const int accel_level;
  int16_t(* const getter)(Editor* param);              // pointer to a function to read the value from somewhere
  void (* const setter)(Editor* param, int16_t value);  // pointer to a function to save the altered value somewhere
  void (* const renderer)(Editor* param, bool refresh); // pointer to a function to draw the editor on screen.
  // if refresh is true, it should redraw value-dependent parts.

  // constructor for creating empty array
  Editor()
    : accel_level(0), getter(NULL), setter(NULL), renderer(NULL), name(NULL), x(0), y(0), select_id(-1),
    limit_min(0), limit_max(0), value(NULL) {
  }

  // only valid constructor used by friend class UI
  Editor(const char* const _name, int16_t _limit_min, int16_t _limit_max,
    uint8_t _x, uint8_t _y, uint8_t _select_id,
    void* const _valuePtr,
    int16_t(* const _getter)(Editor* param),
    void (* const _setter)(Editor* param, int16_t value),
    void (* const _renderer)(Editor* param, bool refresh))
    : accel_level(get_accel_level(_limit_max - _limit_min)), // Set acceleration level in constructor
    getter(_getter), setter(_setter), renderer(_renderer),
    name(_name), x(_x), y(_y), select_id(_select_id), limit_min(_limit_min), limit_max(_limit_max),
    value(_valuePtr) {
  }

  // draw this editor on screen. If refresh is set,
  // only parts that depend on changed value or selection are drawn.
  // otherwise everything is drawn (label, borders, etc.)
  //
  // by default if renderer==NULL, print_small_scaled_bar is used.
  // otherwise the definded renderer is used.
  //
  void draw_editor(bool refresh)
  {
    if (renderer != NULL)
    {
      // a custom renderer is defined. Draw using it and exit.
      renderer(this, refresh);
      return;
    }
    // No custom rederer was defined, just draw label and small_scaled_bar.
    display.setTextSize(1);
    if (!refresh)
    {
      setCursor_textGrid_small(this->x + 10, this->y);
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      display.print(this->name);
    }
    print_small_scaled_bar(x, y, get(), limit_min, limit_max, select_id, 1, NULL);
  };

  // read encoders / other input sources and adjust the assigned value
  // by using the getter and setter functions. And redraw afterwards.
  FLASHMEM  void handle_parameter_editor(EncoderEvents e)
  {
    int16_t change = e.dir;
    if (accel_level > 0) {
      change *= e.speed;
    }
    const int16_t value = get();
    const int16_t newValue = constrain(value + change, limit_min, limit_max);
    if (newValue != value) {
      set(newValue);
      //DBG_LOG(printf("value changed from %i to %i, draw!\n", value, newValue));
      draw_editor(true);
    }
  };

public:
  // these members are never set, but still public, as they are
  // used by custom getter, setter and render functions.
  const char* const name;             // short name of parameter.
  const uint8_t x, y;                 // position on screen in small-font grid
  const uint8_t select_id;            // position in input selection order - automatically set on definiton of UI elements.
  const int16_t limit_min, limit_max; // int limits of the parameter, used to limit input and scale the bar
  void* const value;                  // a pointer to the value to adjust. The value can be of any type (eg. uint8_t, int16_t, float32_t...)
  // The getter and setter functions must correctly handle the type.
  // get & set this editors value, propagating to the value storage or setter.
  int16_t get()
  {
    if (getter != NULL)
      return getter(this);
    return 0; // should never happen
  };
  void set(int16_t _value)
  {
    // should always be !=NULL, just prevent crashes.
    if (setter != NULL)
      setter(this, _value);
  };
};

// Global UI helper
//
// This helps conveniently build a single UI page,
// and repeatedly update all UI elements with a calls to handle_input() later.
//
// a lot of addEditor and addCustom editor functions are provided to define UI elements
// for different value types, adding custom getters or setters to update the engines under control.
// And provide custom renderers for some elements (eg. the instance selector, name fields etc.)
//
// The usual UI definition goes this way:
//
// on LCDML.func_setup():
// -Remove the old UI by calling ui.reset(). This also clears the screen.
// (UI_FLASHMEM_INLINE: in flash on the Teensy 4, for members defined in the
// class: the linker script takes every .flashmem* section to flash)
#if defined(__IMXRT1062__)
#define UI_FLASHMEM_INLINE __attribute__((section(".flashmem.inline")))
#else
#define UI_FLASHMEM_INLINE
#endif
// -Add one or more editors by addEditor and addCustom editor. Create sections by setCursor() and printLn().
// -all coding work goes here, especially by providing custom getter, setter or renderer code to handle
//  the different parameter types and how engine parameters are modified.
// on LCDML.func_loop():
// -just call ui.handle_input().
//
#define UI_MAX_EDITORS 64
class UI
{
private:
  uint8_t x, y;                      // current cursor position, can be set and updates automatically
  uint8_t num_editors;               // the count of editors defined so far
  Editor editors[UI_MAX_EDITORS];    // the editors defined for the current page
  Editor* encoderLeftHandler = NULL; // a special editor assigned to the left encoder
  Editor* buttonLongHandler = NULL;  // a special editor assigned to a long button press

public:
  // a page action for a long press of ENC_R (e.g. switch the instance);
  // checked before buttonLongHandler, cleared with the editors
  void (*buttonLongFn)(void) = NULL;

#if defined LED_RINGS || defined LED_DEBUG
  int16_t getLEDRingValue();
  int16_t getLEDRingMin();
  int16_t getLEDRingMax();
  bool hasEditors() const { return num_editors > 0; }
#endif

  bool instance_select_flag;
  uint8_t editorCount() const { return num_editors; }
  Editor* selectedEditor();                      // the editor at generic_temp_select_menu (NULL if none)

  // MIDI CC mapping (midi_cc_mapping.h). Defined below the class: a FLASHMEM
  // function defined inside the class body is implicitly inline and clashes
  // with the section of the other FLASHMEM functions.
  void* selectedValuePtr() const;                // value pointer of the selected editor (NULL if none)
  void redrawEditorByValue(const void* valuePtr);  // redraw every editor bound to valuePtr
  void redrawEditor(uint8_t index);              // redraw one editor (its position in the page)

  // clear, but dont reset this UI.
  // this can be called for massive refreshs without loosing the current selection.
  // All UI elements must be defined again afterwards.
  void clear()
  {
    display.fillScreen(COLOR_BACKGROUND);

    if (touch_button_back_page() || legacy_touch_button_back_page())
    {
      draw_back_touchbutton();
    }
    else
      helptext_l(back_text);

    num_editors = 0;
    instance_select_flag = false;
    buttonLongHandler = NULL;
    buttonLongFn = NULL;
    encoderLeftHandler = NULL;
  };

  // reset. this must be called to start a new UI page.
  // like clear(), but the selection is reset too.
  void reset()
  {
    clear();
    global_edit_state = 0;
    generic_temp_select_menu = 0;
  };

  FLASHMEM void clear_noisemaker()  //only reset the editors in noisemaker
  {
    num_editors = 0;
    instance_select_flag = false;
    buttonLongHandler = NULL;
    buttonLongFn = NULL;
    encoderLeftHandler = NULL;
  };

  // set the cursor before drawing the next UI element.
  // if omitted, the next element is drawn just below the last one.
  FLASHMEM  void setCursor(uint8_t _x, uint8_t _y)
  {
    x = _x;
    y = _y;
  };

  // print a static label that can't be selected.
  void printLn(const char* text, uint32_t color = RED)
  {
    print(text, color);
    y += 1;
  }

  // print some text on cursor location for use in renderers
  FLASHMEM  void print(const char* text, uint32_t color = RED)
  {
    display.setTextSize(1);
    setCursor_textGrid_small(x, y);
    display.setTextColor(color);
    display.print(text);
  }


  // add a custom editor providing its own getter, setter and renderer function.
  void addCustomEditor(const char* const name, int16_t limit_min, int16_t limit_max,
    void* const valuePtr,
    int16_t(* const getter)(Editor* param),
    void (* const setter)(Editor* param, int16_t value),
    void (* const renderer)(Editor* param, bool refresh))
  {

    // construct editor in-place in editors array
    // there is no corresponding delete, as editors are just overwritten after ui.reset() !
    new (&editors[num_editors]) Editor(
      name, limit_min, limit_max, x, y, num_editors, valuePtr,
      getter, setter, renderer);

    editors[num_editors].draw_editor(false);
    y++;
    num_editors++;
  };

  // editor providing default float32_t getter + setters if missed out
  void addEditor(const char* const name, int16_t limit_min, int16_t limit_max, float32_t* valuePtr,
    int16_t(* const getter)(Editor* param) = NULL,
    void (* const setter)(Editor* param, int16_t value) = NULL,
    void (* const renderer)(Editor* param, bool refresh) = NULL)
  {
    addCustomEditor(
      name, limit_min, limit_max, valuePtr,
      getter != NULL ? getter : [](Editor* editor) -> int16_t
      {
        return *((float32_t*)editor->value) * 100;
      },
      setter != NULL ? setter : [](Editor* editor, int16_t value) -> void
      {
        *((float32_t*)editor->value) = value / 100.f;
      },
      renderer);
  };

  // editor providing default uint8_t getter + setters if missed out
  void addEditor(const char* const name, int16_t limit_min, int16_t limit_max, uint8_t* const valuePtr,
    int16_t(* const getter)(Editor* param) = NULL,
    void (* const setter)(Editor* param, int16_t value) = NULL,
    void (* const renderer)(Editor* param, bool refresh) = NULL)
  {
    addCustomEditor(
      name, limit_min, limit_max, valuePtr,
      getter != NULL ? getter : [](Editor* editor) -> int16_t
      {
        return *((uint8_t*)editor->value);
      },
      setter != NULL ? setter : [](Editor* editor, int16_t value) -> void
      {
        *((uint8_t*)editor->value) = value;
      },
      renderer);
  };

  // editor providing custom getter + setters not using the valuePtr feature
  void addEditor(const char* const name, int16_t limit_min, int16_t limit_max,
    int16_t(* const getter)(Editor* param),
    void (* const setter)(Editor* param, int16_t value),
    void (* const renderer)(Editor* param, bool refresh) = NULL)
  {
    addCustomEditor(
      name, limit_min, limit_max, NULL,
      getter != NULL ? getter : [](Editor* editor) -> int16_t
      {
        return *((uint8_t*)editor->value);
      },
      setter != NULL ? setter : [](Editor* editor, int16_t value) -> void
      {
        *((uint8_t*)editor->value) = value;
      },
      renderer);
  };

  // assign the editor just added to the long button press too (just a toggle action)
  void enableButtonLongEditor()
  {
    buttonLongHandler = &editors[num_editors - 1];
  }

  // check if the current UI snags on long button presses
  // (an editor toggled by it, or a page action such as switching the instance)
  bool handlesButtonLong()
  {
    return buttonLongHandler != NULL || buttonLongFn != NULL;
  }

  // assign the editor just added to the left encoder (always, no selection needed)
  void enableLeftEncoderEditor()
  {
    encoderLeftHandler = &editors[num_editors - 1];
  }

  // check if the current UI snags on the left encoder
  bool handlesLeftEncoder()
  {
    return encoderLeftHandler != NULL;
  }

  // (re-)draw all editors, omit static parts if refresh is set.
  void draw_editors(bool refresh)
  {
    for (uint8_t i = 0; i < num_editors; i++)
      editors[i].draw_editor(refresh);
  };

  // Handle all input, updating editors and engine parameters, if changed.
  //
  // This need to be repeatedly called in the menu loop, usually by LCDML.func_loop() sections
  // (in flash: Teensy RAM1; a member defined in the class is inline, which
  // GCC does not put into the section of the plain FLASHMEM functions)
  //
  UI_FLASHMEM_INLINE void handle_input()
  {
    // toggle between navigate and value editing
    if (LCDML.BT_checkEnter() && encoderDir[ENC_R].ButtonShort())
    {
      global_edit_state = 1 - global_edit_state;
      // #if defined ESP_DISPLAY
      // sendEditMode(global_edit_state);  
      // #endif
      editors[generic_temp_select_menu].draw_editor(true);
      flush_sysex();
    }

    EncoderEvents e = getEncoderEvents(ENC_R);

    // handle right encoder
    if (e.turned) {
      if (global_edit_state == 0) {
        // handle parameter selection
        uint8_t last = generic_temp_select_menu;
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, num_editors - 1);
        editors[last].draw_editor(true);
        editors[generic_temp_select_menu].draw_editor(true);
      }
      else {
        // Use the accel_level to determine the speed multiplier
        int16_t speed_multiplier = 1;
        Editor& current_editor = editors[generic_temp_select_menu];

        e.speed = speed_multiplier;

        // change currently selected editor's value by right encoder
        current_editor.handle_parameter_editor(e);
      }
    }

    // a page action on a long press (switch the instance ...)
    if (buttonLongFn && e.longPressed) {
      buttonLongFn();
      return;                          // the page was rebuilt
    }

    // optionally toggle a specific editor by long button press
    if (buttonLongHandler && e.longPressed) {
      if (instance_select_flag) {
        increment_dexed_instance_round_robin();
        buttonLongHandler->set(selected_instance_id);
      }
      else {
        buttonLongHandler->set(1 - buttonLongHandler->get()); // toggle value between 0 and 1
      }

      buttonLongHandler->draw_editor(true);
    }

    // optionally set a specific editor's value by left encoder
    if (encoderLeftHandler) {
      EncoderEvents e_left = getEncoderEvents(ENC_L);
      if (e_left.turned) {
        // Use acceleration logic for the left encoder as well
        int16_t speed_multiplier = 1;

        switch (encoderLeftHandler->accel_level) {
        case 3:
          speed_multiplier = 100;
          break;
        case 2:
          speed_multiplier = 25;
          break;
        case 1:
          speed_multiplier = 5;
          break;
        default:
          speed_multiplier = 1;
          break;
        }
        e_left.speed = speed_multiplier;

        encoderLeftHandler->handle_parameter_editor(e_left);
      }
    }
  };
} ui;

// ---- UI members for the MIDI CC mapping (midi_cc_mapping.h) ----

// value pointer of the selected editor (NULL if none) - MIDI CC auto-learn
FLASHMEM Editor* UI::selectedEditor()
{
  if (generic_temp_select_menu >= num_editors) return NULL;
  return &editors[generic_temp_select_menu];
}

/* OLEDs of a page built from editors (ui.addEditor ...): left BACK, right the
 * selected editor's name and value. A page can name or format a value itself
 * with 'text' (return true when it filled l1 / l2, 10 characters each).      */
typedef bool (*ui_oled_text_fn)(uint8_t index, Editor* e, char* l1, char* l2);
FLASHMEM void ui_editor_oled(ui_oled_text_fn text)
{
#ifdef OLED_DISPLAYS
  Editor* e = ui.selectedEditor();
  char l1[12], l2[12];
  l1[0] = l2[0] = 0;
  if (e) {
    if (!(text && text(generic_temp_select_menu, e, l1, l2))) {
      strlcpy(l1, e->name ? e->name : "", sizeof l1);
      snprintf(l2, sizeof l2, PSTR("%d"), e->get());
    }
  }
  oled_info(back_text, l1, l2, global_edit_state && e);
#else
  (void)text;
#endif
}

FLASHMEM void* UI::selectedValuePtr() const
{
  return (generic_temp_select_menu < num_editors) ? editors[generic_temp_select_menu].value : NULL;
}

// redraw value / gauge of every editor bound to valuePtr - realtime MIDI CC feedback
FLASHMEM void UI::redrawEditorByValue(const void* valuePtr)
{
  for (uint8_t i = 0; i < num_editors; i++)
    if (editors[i].value == valuePtr)
      editors[i].draw_editor(true);
}

// redraw value / gauge of one editor (by its position in the page) - realtime MIDI CC feedback
FLASHMEM void UI::redrawEditor(uint8_t index)
{
  if (index < num_editors)
    editors[index].draw_editor(true);
}


#if defined LED_RINGS
#include "LEDRingSmall.h"
extern LEDRingSmall LEDRing_l;
extern LEDRingSmall LEDRing_r;

// int16_t UI::getLEDRingValue() {
//   if (num_editors == 0) return 0;
//   return editors[generic_temp_select_menu].get();
// }
// int16_t UI::getLEDRingMin() {
//   if (num_editors == 0) return 0;
//   return editors[generic_temp_select_menu].limit_min;
// }
// int16_t UI::getLEDRingMax() {
//   if (num_editors == 0) return 0;
//   return editors[generic_temp_select_menu].limit_max;
// }


FLASHMEM int16_t UI::getLEDRingValue() {
  if (num_editors == 0) return 0;
  return editors[generic_temp_select_menu].get();
}
FLASHMEM int16_t UI::getLEDRingMin() {
  if (num_editors == 0) return 0;
  return editors[generic_temp_select_menu].limit_min;
}
FLASHMEM int16_t UI::getLEDRingMax() {
  if (num_editors == 0) return 0;
  return editors[generic_temp_select_menu].limit_max;
}

extern void setLEDRing(uint8_t ring, uint8_t led, uint8_t r, uint8_t g, uint8_t b);

#endif

#ifdef NEW_INTERFACE
FLASHMEM uint8_t ni_led_ring_value(int16_t& value, int16_t& minVal, int16_t& maxVal);   // new_ui.h
#endif

// Pages that use neither the editor stack (ui.addEditor...) nor the glow helpers
// (print_small_scaled_bar ...) can feed the right LED ring themselves: in their
// setup they call set_led_ring_source(fn), in their close set_led_ring_source(NULL).
// fn returns 1 = nothing to show (ring off), 2 = value / minVal / maxVal set.
// The source is only used while the page that set it is shown.
// (led_ring_source_fn: UI.h)
static led_ring_source_fn led_ring_page_fn = NULL;
static uint8_t led_ring_page_id = 255;
FLASHMEM void set_led_ring_source(led_ring_source_fn fn)
{
  led_ring_page_fn = fn;
  led_ring_page_id = fn ? LCDML.FUNC_getID() : 255;
}

#if defined LED_RINGS || defined LED_DEBUG



FLASHMEM void custom_value_to_rgb(uint8_t value,
  uint8_t& r, uint8_t& g, uint8_t& b)
{
  if (value <= 100) {
    // Hue wheel, full saturation and value
    float hue = (float)value * 3.59f;
    uint16_t color = ColorHSV((uint16_t)hue, 255, 255);
    r = (color >> 11) & 0x1F; r <<= 3;
    g = (color >> 5) & 0x3F; g <<= 2;
    b = color & 0x1F; b <<= 3;
  }
  else {
    // 101..200 -> linear ramp from dark grey to white
    const uint8_t GREY_MIN = 30;      // value at 101
    const uint8_t GREY_MAX = 255;     // value at 200
    float t = (value - 101) / 99.0f;  // 0.0 .. 1.0
    uint8_t v = GREY_MIN + (uint8_t)(t * (GREY_MAX - GREY_MIN) + 0.5f);
    r = g = b = v;
  }
}

FLASHMEM void update_right_led_ring() {
#if defined LED_RINGS || defined LED_DEBUG
  if (oled_ring_screensaver_active) return;
#endif
  // what the ring shows (a value of -1 is a real value: signed parameters)
  static bool shown = false;
  static int16_t lastShownValue = 0, lastShownMin = 0, lastShownMax = 0;

  int16_t value = 0, minVal = 0, maxVal = 100;
  bool hasValue = false;

  // The new UI (new_ui.h) and pages with their own source (set_led_ring_source())
  // do not use the editor stack or the glow: they report the parameter being
  // changed themselves. 0 = none of them is shown, 1 = shown, nothing to show
  // on the ring, 2 = value / min / max set.
  uint8_t niState = 0;
#ifdef NEW_INTERFACE
  niState = ni_led_ring_value(value, minVal, maxVal);
#endif
  if (niState == 0 && led_ring_page_fn && LCDML.FUNC_getID() == led_ring_page_id)
    niState = led_ring_page_fn(value, minVal, maxVal);       // a page's own source (mixer ...)
  if (niState == 2) hasValue = true;

  if (niState == 0 && !global_edit_state) {
    if (shown) {
      shown = false;
      for (uint8_t i = 0; i < 24; i++) setLEDRing(1, i, 0, 0, 0);
    }
    return;
  }

  // Determine current value from the active editor (or glow)
    // MDTracker first: it has its own edit state and cursor and does not
  // feed the generic UI editor stack.
  if (niState == 1) {
    // new UI: nothing is being changed
  }
  else if (!hasValue && ui.hasEditors()) {
    value = ui.getLEDRingValue();
    minVal = ui.getLEDRingMin();
    maxVal = ui.getLEDRingMax();
    hasValue = true;
  }
  else if (!hasValue && glow_menu_item != 9999 && glow_limit_max > glow_limit_min) {
    value = glow_input_value;
    minVal = glow_limit_min;
    maxVal = glow_limit_max;
    hasValue = true;
  }

  if (!hasValue) {
    if (shown) {
      shown = false;
      for (uint8_t i = 0; i < 24; i++) setLEDRing(1, i, 0, 0, 0);
    }
    return;
  }

  // the same value of another parameter (another range) is drawn again
  if (shown && value == lastShownValue && minVal == lastShownMin && maxVal == lastShownMax) return;
  if (maxVal <= minVal) maxVal = minVal + 1;

  uint8_t start = configuration.sys.led_ring_start_offset;
  uint8_t grad = configuration.sys.led_brightness_gradient;
  uint8_t scheme = configuration.sys.right_edit_color_scheme;
  uint8_t custom_start = configuration.sys.right_edit_custom_start;
  uint8_t custom_end = configuration.sys.right_edit_custom_end;

  const int16_t shownValue = constrain(value, minVal, maxVal);   // never a negative count
  uint8_t lit = map(shownValue, minVal, maxVal, 0, 24);
  if (lit > 24) lit = 24;

  for (uint8_t i = 0; i < 24; i++) {
    uint8_t logicalIdx = 23 - i;               // reverse order (so bar starts at start offset)
    uint8_t physIdx = (start + logicalIdx) % 24;
    uint8_t r, g, b;
    if (i < lit) {
      float pos = (float)i / 23.0f;
      if (scheme == 10) {
        if (custom_start <= 100 && custom_end <= 100) {
          // Pure hue-to-hue interpolation
          float h_start = (float)custom_start * 3.59f;
          float h_end = (float)custom_end * 3.59f;
          float hue = h_start + (h_end - h_start) * pos;
          uint16_t color = ColorHSV((uint16_t)hue, 255, 255);
          r = (color >> 11) & 0x1F; r <<= 3;
          g = (color >> 5) & 0x3F; g <<= 2;
          b = color & 0x1F; b <<= 3;
        }
        else {
          // Any endpoint in the greyscale band -> interpolate in RGB
          uint8_t r0, g0, b0, r1, g1, b1;
          custom_value_to_rgb(custom_start, r0, g0, b0);
          custom_value_to_rgb(custom_end, r1, g1, b1);
          r = r0 + (r1 - r0) * pos;
          g = g0 + (g1 - g0) * pos;
          b = b0 + (b1 - b0) * pos;
        }
      }
      else {
        get_led_color(1, scheme, pos, r, g, b);
      }
    }
    else {
      r = g = b = 0;
    }
    // Apply brightness gradient – invert the relative index so offset is brightest
    uint8_t relIdx = (physIdx - start + 24) % 24;
    uint8_t invRelIdx = 23 - relIdx;  // invert: relIdx=0 -> 23, relIdx=23 -> 0
    float factor = get_led_brightness_factor(invRelIdx, grad);
    r = (uint8_t)(r * factor);
    g = (uint8_t)(g * factor);
    b = (uint8_t)(b * factor);
    setLEDRing(1, physIdx, r, g, b);
  }

  shown = true;
  lastShownValue = value;
  lastShownMin = minVal;
  lastShownMax = maxVal;
}


FLASHMEM void update_left_led_ring() {
#if defined LED_RINGS || defined LED_DEBUG
  if (oled_ring_screensaver_active) return;
#endif
  static int16_t lastShownValue = -1;

  // Determine which mode to show:
  // - Show volume if sequencer is stopped OR the user is on the master volume page
  // - Otherwise show sequencer step (when running and not on volume page)
  bool show_volume = true;
  if (seq_any_running() && !page_is(UI_func_volume)) {
    show_volume = false;
  }

  // Select colour scheme and custom start/end based on mode
  uint8_t scheme;
  uint8_t custom_start, custom_end;
  int16_t value, maxVal;
  if (show_volume) {
    scheme = configuration.sys.left_volume_color_scheme;
    custom_start = configuration.sys.left_volume_custom_start;
    custom_end = configuration.sys.left_volume_custom_end;
    value = configuration.sys.vol;
    maxVal = 100;
  }
  else {
    scheme = configuration.sys.left_seq_color_scheme;
    custom_start = configuration.sys.left_seq_custom_start;
    custom_end = configuration.sys.left_seq_custom_end;
    value = seq_current_step();
    maxVal = 15;
  }

  if (value == lastShownValue && !led_ring_preview_mode) return;

  uint8_t start = configuration.sys.led_ring_start_offset;
  uint8_t grad = configuration.sys.led_brightness_gradient;

  // Helper to get colour for a given LED index and position
  auto getColor = [&](uint8_t ledIndex, float pos) {
    uint8_t r, g, b;
    if (scheme == 10) {
      if (custom_start <= 100 && custom_end <= 100) {
        // Pure hue-to-hue interpolation
        float h_start = (float)custom_start * 3.59f;
        float h_end = (float)custom_end * 3.59f;
        float hue = h_start + (h_end - h_start) * pos;
        uint16_t color = ColorHSV((uint16_t)hue, 255, 255);
        r = (color >> 11) & 0x1F; r <<= 3;
        g = (color >> 5) & 0x3F; g <<= 2;
        b = color & 0x1F; b <<= 3;
      }
      else {
        // Any endpoint in the greyscale band -> interpolate in RGB
        uint8_t r0, g0, b0, r1, g1, b1;
        custom_value_to_rgb(custom_start, r0, g0, b0);
        custom_value_to_rgb(custom_end, r1, g1, b1);
        r = r0 + (r1 - r0) * pos;
        g = g0 + (g1 - g0) * pos;
        b = b0 + (b1 - b0) * pos;
      }
    }
    else {
      get_led_color(0, scheme, pos, r, g, b);
    }
    return std::tuple<uint8_t, uint8_t, uint8_t>{r, g, b};
    };

  if (show_volume) {
    // Volume mode: bar graph (reverse direction so bar grows from start offset)
    uint8_t lit = map(value, 0, maxVal, 0, 24);
    for (uint8_t i = 0; i < 24; i++) {
      uint8_t logicalIdx = 23 - i;               // reverse order
      uint8_t physIdx = (start + logicalIdx) % 24;
      uint8_t r, g, b;
      if (i < lit) {
        float pos = (float)i / 23.0f;
        std::tie(r, g, b) = getColor(i, pos);
      }
      else {
        r = g = b = 0;
      }
      // Apply brightness gradient – invert the relative index so offset is brightest
      uint8_t relIdx = (physIdx - start + 24) % 24;
      uint8_t invRelIdx = 23 - relIdx;  // invert: relIdx=0 -> 23, relIdx=23 -> 0
      float factor = get_led_brightness_factor(invRelIdx, grad);
      r = (uint8_t)(r * factor);
      g = (uint8_t)(g * factor);
      b = (uint8_t)(b * factor);
      setLEDRing(0, physIdx, r, g, b);
    }
  }
  else {
    // Sequencer step mode: glow always starts at LED 0 (top-centre) and moves forward
    const float ledPerStep = 24.0f / 16.0f;
    const float radiusLEDs = 3.0f * ledPerStep;
    float centerPhys = (float)value * ledPerStep;   // centre in physical LED space (no offset)
    centerPhys = fmodf(centerPhys, 24.0f);
    if (centerPhys < 0) centerPhys += 24.0f;

    for (uint8_t i = 0; i < 24; i++) {
      uint8_t physIdx = i;                         // forward order, always from LED 0
      // Circular distance from centre in physical space
      float diff = fabsf((float)physIdx - centerPhys);
      diff = fminf(diff, 24.0f - diff);
      float brightness = 1.0f - (diff / radiusLEDs);
      brightness = fmaxf(brightness, 0.0f);
      float pos = (float)i / 23.0f;
      uint8_t r, g, b;
      std::tie(r, g, b) = getColor(i, pos);
      r = (uint8_t)(r * brightness);
      g = (uint8_t)(g * brightness);
      b = (uint8_t)(b * brightness);
      // Apply brightness gradient – invert the relative index so offset is brightest
      uint8_t relIdx = (physIdx - start + 24) % 24;
      uint8_t invRelIdx = 23 - relIdx;  // invert: relIdx=0 -> 23, relIdx=23 -> 0
      float factor = get_led_brightness_factor(invRelIdx, grad);
      r = (uint8_t)(r * factor);
      g = (uint8_t)(g * factor);
      b = (uint8_t)(b * factor);
      setLEDRing(0, 23 - physIdx, r, g, b);
    }
  }

  lastShownValue = value;
}


#endif


#ifdef MUSIKANDMORE
extern int analog_volume_value;
extern int analog_volume_value_previous;
#endif

/***********************************************************************
   MENU CONTROL
 ***********************************************************************/

#if defined BUTTON_LEDS && defined MCP_23017
extern void All_Button_LEDS(bool state);
#endif

uint8_t touchX = 0;
uint8_t touchY = 0;
extern int numTouchPoints;

#if defined ESP_DISPLAY
uint8_t esp_function_id = 255;
bool function_jump_pending = false;
//static uint8_t touchBuffer[16];
//uint8_t esp_buttonNumber = touchBuffer[0];
uint8_t esp_buttonNumber = 99;
static uint8_t esp_pending_button = 255;      // 255 = no pending press
static uint32_t esp_press_start = 0;

// static uint8_t packetType = 0;
// static uint8_t touchIndex = 0;
// static bool inTouchPacket = false;


extern bool  espAlive;
extern void  sendVersion();
extern void sendMinEspVersion();
extern uint32_t lastESPHandshakeTime;
extern void draw_menu_ui_icons();

FLASHMEM void redraw_current_page_or_fallback()
{
  display.fillScreen(COLOR_BACKGROUND);
  LCDML.OTHER_jumpToID(0);
  delay(10);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  draw_menu_ui_icons();
  draw_back_touchbutton();
}

#if defined ESP_DISPLAY
// MIDI handlers from the main sketch
extern void handleNoteOn(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleNoteOff(byte inChannel, byte inNumber, byte inVelocity, byte device);
extern void handleControlChange(byte inChannel, byte inCtrl, byte inValue);
extern void handleProgramChange(byte inChannel, byte inProgram);
extern void handleAfterTouch(byte inChannel, byte inPressure);
extern void handlePitchBend(byte inChannel, int16_t inPitch);

FLASHMEM void processMidiDataFromESP(uint8_t* data, uint8_t len) {
  uint8_t idx = 0;
  uint8_t runningStatus = 0;

  while (idx < len) {
    uint8_t byte = data[idx];

    // Check for status byte (MSB set and not a system common message)
    if ((byte & 0x80) && (byte & 0xF0) != 0xF0) {
      runningStatus = byte;
      idx++;
      uint8_t cmd = runningStatus & 0xF0;
      uint8_t channel = (runningStatus & 0x0F) + 1; // convert to 1‑16

      // Note On / Off
      if (cmd == 0x90 || cmd == 0x80) {
        if (idx + 1 >= len) break;
        uint8_t note = data[idx++];
        uint8_t velocity = data[idx++];
        bool isNoteOn = (cmd == 0x90 && velocity > 0);
        if (cmd == 0x90 && velocity == 0) isNoteOn = false;

        if (isNoteOn) {
          // the sequencer takes the note where it records / plays the selected track
          if (!useq_midi_input(channel, 0x90, note, velocity))
            handleNoteOn(channel, note, velocity, 0);
        }
        else {
          if (!useq_midi_input(channel, 0x80, note, velocity))
            handleNoteOff(channel, note, velocity, 0);
        }
      }
      // Control Change
      else if (cmd == 0xB0) {
        if (idx + 1 >= len) break;
        uint8_t controller = data[idx++];
        uint8_t value = data[idx++];
        handleControlChange(channel, controller, value);
      }
      // Program Change (1 byte)
      else if (cmd == 0xC0) {
        if (idx >= len) break;
        uint8_t program = data[idx++];
        handleProgramChange(channel, program);
      }
      // Channel Aftertouch (1 byte)
      else if (cmd == 0xD0) {
        if (idx >= len) break;
        uint8_t pressure = data[idx++];
        handleAfterTouch(channel, pressure);
      }
      // Pitch Bend (2 bytes)
      else if (cmd == 0xE0) {
        if (idx + 1 >= len) break;
        uint8_t lsb = data[idx++];
        uint8_t msb = data[idx++];
        int16_t pitch = ((msb << 7) | lsb) - 8192;
        handlePitchBend(channel, pitch);
      }
      // Other 2‑byte commands (not implemented)
      else {
        if (idx + 1 >= len) break;
        idx += 2;
      }
    }
    // Running status (data byte only)
    else if (runningStatus != 0) {
      uint8_t cmd = runningStatus & 0xF0;
      if (cmd == 0x90 || cmd == 0x80) {
        if (idx + 1 >= len) break;
        uint8_t note = data[idx++];
        uint8_t velocity = data[idx++];
        bool isNoteOn = (cmd == 0x90 && velocity > 0);
        if (cmd == 0x90 && velocity == 0) isNoteOn = false;
        uint8_t channel = (runningStatus & 0x0F) + 1;
        if (isNoteOn) {
          if (!useq_midi_input(channel, 0x90, note, velocity))
            handleNoteOn(channel, note, velocity, 0);
        }
        else {
          if (!useq_midi_input(channel, 0x80, note, velocity))
            handleNoteOff(channel, note, velocity, 0);
        }
      }
      else {
        // skip one data byte for other running status messages
        idx++;
      }
    }
    else {
      // Unexpected byte – abort this packet
      break;
    }
  }
}
#endif

// void processIncomingSerial() {
//   while (Serial4.available() > 0) {
//     uint8_t data = Serial4.read();

//     // Only accept sync byte 0xAA
//     if (data != 0xAA) {
//       continue;
//     }

//     // Need at least command, length, and checksum (3 bytes)
//     if (Serial4.available() < 3) {
//       continue; // wait for more data
//     }

//     uint8_t cmd = Serial4.read();
//     uint8_t len = Serial4.read();

//     // Ensure we have enough bytes for payload + checksum
//     if (Serial4.available() < len + 1) {
//       // Incomplete packet – discard remaining bytes to resync
//       while (Serial4.available()) {
//         Serial4.read();
//       }
//       continue;
//     }

//     // Read payload
//     uint8_t payload[16]; // max payload size (we only use up to 2 bytes)
//     for (uint8_t i = 0; i < len; i++) {
//       payload[i] = Serial4.read();
//     }
//     uint8_t chk = Serial4.read();

//     // Verify checksum (same algorithm as sendPacket)
//     uint8_t expected = 0xAA ^ cmd ^ len;
//     for (uint8_t i = 0; i < len; i++) {
//       expected ^= payload[i];
//     }
//     if (chk != expected) {
//       // Checksum mismatch – discard packet
//       continue;
//     }

//     // Process valid command
//     switch (cmd) {

//       case CMD_TOUCH:
//         if (len == 2) {
//           touchX = payload[0];
//           touchY = payload[1];
//           ts.p.x = touchX * 1.250 + 1;
//           ts.p.y = touchY;
//           remote_touched = true;
//         }
//         break;

//      case CMD_TOUCH_RELEASE:
//   remote_touched = false;
//   touchX = touchY = 0;

//   // ---- Button release handling for encoder buttons 14 and 15 ----
//   if (esp_pending_button != 255) {
//     uint8_t btn = esp_pending_button;
//     // Only handle buttons 14 (EXIT) and 15 (ENTER)
//     if (btn == 14 || btn == 15) {
//       // If held for less than LONG_BUTTON_PRESS, treat as short press
//       if (millis() - esp_press_start < LONG_BUTTON_PRESS) {
//         if (btn == 14) {
//           LCDML.BT_quit();                 // Back / Exit
//         } else if (btn == 15) {
//           LCDML.BT_enter();                // Enter / Select
//           encoderDir[ENC_R].ButtonShort(true);
//         }
//       }
//       // Clear pending state (prevents long‑press later)
//       esp_pending_button = 255;
//       esp_press_start = 0;
//     }
//   }
//   break;

//       case CMD_BUTTON_PRESS:
//         if (len == 1) {
//           uint8_t btn = payload[0];
//           if (btn <= 13) {
//             esp_buttonNumber = btn;
//           } else if (btn == 14 || btn == 15) {
//             esp_pending_button = btn;
//             esp_press_start = millis();
//           }
//         }
//         break;

//       case CMD_FUNCTION_JUMP:
//         if (len == 1) {
//           esp_function_id = payload[0];
//           function_jump_pending = true;
//           resetScreenTimer();
//         }
//         break;

//       case CMD_SCREENSAVER_STOP:
//         remote_touched = true;
//         resetScreenTimer();
//         break;

//       case CMD_EXIT_CONFIG:
//         force_menu_full_redraw = true;
//         redraw_current_page_or_fallback();
//         break;

//       default:
//         // Unknown command – ignore
//         break;
//     }
//   }

//   // Execute any pending function jump (outside the loop)
//   if (function_jump_pending) {
//     LCDML.OTHER_jumpToID(esp_function_id);
//     function_jump_pending = false;
//     esp_function_id = 255;
//   }
// }

// void processIncomingSerial() {
//   while (Serial4.available() > 0) {
//     uint8_t data = Serial4.read();

//     if (data == 0xAA || data == 0xAB || data == 0xAC || data == 0xAD ||
//       data == 0xAE || data == CMD_MIDI_DATA) {
//       packetType = data;
//       inTouchPacket = true;
//       touchIndex = 0;
//     }

//     // else if (data == 0xAE && touchIndex == 0) {
//     //   //  force_menu_full_redraw=true;
//     //   //  redraw_current_page_or_fallback();
//     // }

//     else if (data == 0xBB && inTouchPacket) {

//       if (packetType == CMD_MIDI_DATA && touchIndex >= 1) {
//         uint8_t len = touchBuffer[0];
//         if (len > 0 && touchIndex >= 1 + len) {
//           processMidiDataFromESP(&touchBuffer[1], len);
//         }
//       }
//       else if (packetType == 0xAA && touchIndex == 2) {
//         uint16_t esp_touch_x = touchBuffer[0];
//         uint16_t esp_touch_y = touchBuffer[1];
//         touchX = esp_touch_x;
//         touchY = esp_touch_y;
//         ts.p.x = touchX * 1.250 + 1;
//         ts.p.y = touchY;
//         remote_touched = true;

//       }
//       else if (packetType == 0xAC && touchIndex == 1) {
//         // Function ID jump
//         esp_function_id = touchBuffer[0];
//         function_jump_pending = true;
//       }

//       else if (packetType == 0xAE && touchIndex == 0) {
//         force_menu_full_redraw = true;
//         redraw_current_page_or_fallback();
//       }
//       else if (packetType == 0xAB && touchIndex == 1) {
//         uint8_t btn = touchBuffer[0];
//         if (btn <= 13) {
//           esp_buttonNumber = btn;
//         }
//         else if (btn == 14 || btn == 15) {
//           esp_pending_button = btn;
//           esp_press_start = millis();
//         }
//       }

//       else if (packetType == 0xAD && touchIndex == 0) {
//         // Screensaver stop command
//         remote_touched = true;
//         resetScreenTimer();
//       }

//       inTouchPacket = false;
//       touchIndex = 0;
//       packetType = 0;
//     }
//     else if (data == 0xCC) {
//       // release
//       if (esp_pending_button != 255) {
//         esp_buttonNumber = esp_pending_button;
//         esp_pending_button = 255;
//       }
//       else {
//         remote_touched = false;
//         touchX = 0;
//         touchY = 0;
//         ts.p.x = 0;
//         ts.p.y = 0;
//       }
//       inTouchPacket = false;
//       touchIndex = 0;
//       packetType = 0;
//     }

//     else if (data == 0x98) {
//       // ESP requesting handshake (e.g., after reboot)
//       // Resend our version information
//       sendVersion();
//       sendMinEspVersion();
//       lastESPHandshakeTime = millis();
//     }

//     else if (inTouchPacket && touchIndex < sizeof(touchBuffer)) {
//       touchBuffer[touchIndex++] = data;
//     }

//     if (function_jump_pending) {
//       LCDML.OTHER_jumpToID(esp_function_id);
//       function_jump_pending = false;
//       esp_function_id = 255;
//     }
//   }
// }



FLASHMEM void processValidPacket(uint8_t cmd, uint8_t* payload, uint8_t len) {
  switch (cmd) {
  case CMD_TOUCH:           // 41
    if (len == 2) {
      uint16_t esp_touch_x = payload[0];
      uint16_t esp_touch_y = payload[1];
      touchX = esp_touch_x;
      touchY = esp_touch_y;
      ts.p.x = touchX * 1.250 + 1;
      ts.p.y = touchY;
      remote_touched = true;
    }
    break;

  case CMD_TOUCH_RELEASE:   // 42
    if (len == 0) {
      // release handling
      if (esp_pending_button != 255) {
        esp_buttonNumber = esp_pending_button;
        esp_pending_button = 255;
      }
      else {
        remote_touched = false;
        touchX = 0;
        touchY = 0;
        ts.p.x = 0;
        ts.p.y = 0;
      }
    }
    break;

  case CMD_BUTTON_PRESS:    // 43
    if (len == 1) {
      uint8_t btn = payload[0];
      if (btn <= 13) {
        esp_buttonNumber = btn;
      }
      else if (btn == 14 || btn == 15) {
        esp_pending_button = btn;
        esp_press_start = millis();
      }
    }
    break;

  case CMD_FUNCTION_JUMP:   // 44
    if (len == 1) {
      esp_function_id = payload[0];
      function_jump_pending = true;
      resetScreenTimer();   // reset screensaver on page jump
    }
    break;

  case CMD_EXIT_CONFIG:     // 45
    if (len == 0) {
      force_menu_full_redraw = true;
      redraw_current_page_or_fallback();
    }
    break;

  case CMD_SCREENSAVER_STOP: // 19 (or 0xAD) – check your definition
    if (len == 0) {
      remote_touched = true;
      resetScreenTimer();
    }
    break;

  case CMD_SET_EDIT_MODE:   // 102
    if (len == 1) {
      // update edit mode state if needed
    }
    break;

  case CMD_SET_VOLUME_ICONS_MODE: // 101
    if (len == 1) {
      // update volume icons mode if needed
    }
    break;

  case CMD_MIDI_DATA:       // 205
    if (len >= 2 && len <= 3) {
      processMidiDataFromESP(payload, len);
    }
    break;

  default:
    // unknown command – ignore
    break;
  }
}

FLASHMEM void processIncomingSerial() {
  static enum { WAIT_SYNC, WAIT_CMD, WAIT_LEN, WAIT_PAYLOAD, WAIT_CHK } state = WAIT_SYNC;
  static uint8_t cmd, len, idx, checksum;
  static uint8_t buffer[64];   // max payload size (adjust if needed, e.g., 256)

  while (Serial4.available() > 0) {
    uint8_t data = Serial4.read();

    // ---- Handle handshake request (0x98) ----
    // Only between packets: inside a packet 0x98 is an ordinary byte (a
    // payload value or a checksum - e.g. the jump to function 31, Load
    // Perf., has the checksum 0xAA^44^1^31 = 0x98 and was lost before).
    if (data == 0x98 && state == WAIT_SYNC) {
      sendVersion();
      sendMinEspVersion();
      lastESPHandshakeTime = millis();
      continue;
    }

    // ---- State machine for packets starting with 0xAA ----
    switch (state) {
    case WAIT_SYNC:
      if (data == PKT_SYNC) {   // 0xAA
        state = WAIT_CMD;
        checksum = data;
      }
      break;

    case WAIT_CMD:
      cmd = data;
      checksum ^= data;
      state = WAIT_LEN;
      break;

    case WAIT_LEN:
      len = data;
      checksum ^= data;
      if (len == 0) {
        state = WAIT_CHK;
      }
      else if (len > sizeof(buffer)) {
        state = WAIT_SYNC;   // invalid length, resync
      }
      else {
        idx = 0;
        state = WAIT_PAYLOAD;
      }
      break;

    case WAIT_PAYLOAD:
      buffer[idx++] = data;
      checksum ^= data;
      if (idx >= len) {
        state = WAIT_CHK;
      }
      break;

    case WAIT_CHK:
      if (data == checksum) {
        // ---- Valid packet – process it ----
        processValidPacket(cmd, buffer, len);
      }
      else {
        // Checksum mismatch – discard packet (no action)
      }
      state = WAIT_SYNC;
      break;
    }
  }

  // Execute any pending function jump (outside the loop)
  if (function_jump_pending) {
    LCDML.OTHER_jumpToID(esp_function_id);
    function_jump_pending = false;
    esp_function_id = 255;
  }
}

#endif

extern bool livemod_touch_state;

#include "virtual_input.h"
// The menu for the web remote's quick-jump buttons: every entry shown in this build
// (entries of other builds, e.g. MAM, are not compiled in; hidden ones are skipped),
// sent by the file manager ("menu!"). A button sends CC 102 on channel 16 = the entry's ID.
static void remote_menu_level(LCDMenuLib2_menu* m, uint8_t parent, void (*emit)(uint8_t id, uint8_t parent, uint8_t flags, const char* name))
{
  for (; m != NULL; m = m->getSibling(1)) {
    if (!m->checkCondition() || !m->checkType_menu())
      continue;
    char name[32] = { 0 };
    LCDML_getContent(name, m->getID());
    LCDMenuLib2_menu* child = m->getChild(0);
    const uint8_t flags = child != NULL ? 2 : 1;   // 2: a submenu (LCDML gives those a default callback), 1: a page
    emit(m->getID(), parent, flags, name);
    if (child != NULL)
      remote_menu_level(child, m->getID(), emit);
  }
}
FLASHMEM void remote_menu_walk(void (*emit)(uint8_t id, uint8_t parent, uint8_t flags, const char* name))
{
  LCDMenuLib2_menu* root = LCDML.MENU_getRootObj();
  if (root != NULL)
    remote_menu_level(root->getChild(0), 255, emit);
}

FLASHMEM void lcdml_menu_control(void)
{

  // If something must init, put in in the setup condition

  if (back_from_volume > BACK_FROM_VOLUME_MS && page_is(UI_func_volume))
  {
    encoderDir[ENC_L].reset();
    encoderDir[ENC_R].reset();

    if (LCDML.MENU_getLastActiveFunctionID() < 0xff)
      LCDML.OTHER_jumpToID(LCDML.MENU_getLastActiveFunctionID());
    else
      LCDML.OTHER_setCursorToID(LCDML.MENU_getLastCursorPositionID());
    // LCDML.FUNC_goBackToMenu();
  }

  // Volatile Variables
  int8_t g_LCDML_CONTROL_Encoder_position[NUM_ENCODER] = { ENCODER[ENC_R].read(), ENCODER[ENC_L].read() };

  //#if defined (RGB_ENCODERS) && defined (MCP_23008) || defined (RGB_ENCODERS) && defined (MCP_23017) 
#if defined RGB_ENCODERS
  button[0] = !digitalRead(BUT_R_PIN);
  button[1] = !digitalRead(BUT_L_PIN);
#else
  button[0] = digitalRead(BUT_R_PIN);
  button[1] = digitalRead(BUT_L_PIN);
#endif

#if defined ESP_DISPLAY

  // processIncomingSerial();

   // Check for ESP long press (encoder buttons only)
  if (esp_pending_button != 255) {
    uint32_t now = millis();
    if (now - esp_press_start >= LONG_BUTTON_PRESS) {
      uint8_t btn = esp_pending_button;
      if (btn == 14) {
        encoderDir[ENC_L].ButtonLong(true);
        if (page_is(UI_func_file_manager))
          sd_go_parent_folder();
        else
          toggle_sequencer_play_status();
      }
      else if (btn == 15) {
        encoderDir[ENC_R].ButtonLong(true);
        if (ui.handlesButtonLong() || page_is(UI_func_voice_select)
          || ni_page_active()
          || page_is(UI_handle_OP)
          || page_is(UI_func_microsynth)
          || page_is(UI_func_analog_synths)   // instance 1 / 2
          || page_is(UI_func_custom_mappings)
          || page_is(UI_func_midi_channels)    // a row's engines OFF
          || page_is(UI_func_mixer)) {   // MUTE / SOLO
          LCDML.BT_enter();
          LCDML.OTHER_updateFunc();
          LCDML.loop_menu();
        }
        else {
          if (LCDML.FUNC_getID() < 0xff)
            LCDML.FUNC_setGBAToLastFunc();
          else
            LCDML.FUNC_setGBAToLastCursorPos();
          LCDML.OTHER_jumpToFunc(UI_func_voice_select);
        }
      }
      // Clear pending so release does nothing, and prevent original switch from acting
      esp_pending_button = 255;
      esp_buttonNumber = 99;   // ensures the switch below does nothing
    }
  }

  switch (esp_buttonNumber) {
  case 10: // left encoder left
    g_LCDML_CONTROL_Encoder_position[ENC_L] = +4;

    esp_buttonNumber = 99;
    break;
  case 11: // left encoder right
    g_LCDML_CONTROL_Encoder_position[ENC_L] = -4;
    esp_buttonNumber = 99;
    break;
  case 12: // right encoder up
    // LCDML.BT_up();
    // encoderDir[ENC_R].Up(true);
    g_LCDML_CONTROL_Encoder_position[ENC_R] = +4;
    esp_buttonNumber = 99;
    break;
  case 13: // right encoder down
    // LCDML.BT_down();
    // encoderDir[ENC_R].Down(true);
    g_LCDML_CONTROL_Encoder_position[ENC_R] = -4;
    esp_buttonNumber = 99;
    break;

    // Row 7 -enc l
  case 14: // EXIT - Col 0
    if (ni_page_active()) {            // the new interface goes back itself
      encoderDir[ENC_L].ButtonShort(true);
      esp_buttonNumber = 99;
      break;
    }
    ui_back();
    // LCDML.SCREEN_resetTimer();
    //encoderDir[ENC_L].ButtonShort(true);
    esp_buttonNumber = 99;
    break;

  case 15: // enc r
    LCDML.BT_enter();
    encoderDir[ENC_R].ButtonShort(true);
    esp_buttonNumber = 99;
    break;

  default:
    esp_buttonNumber = 99;
    break;
  }
#endif


  // #ifdef USB_KEYPAD // USB KEYPAD CONTROL TEST
  //   if (USB_KEY != 0)
  //   {
  //     switch (USB_KEY)
  //     {
  //     case 211:
  //       g_LCDML_CONTROL_Encoder_position[ENC_L] = -4;
  //       break;
  //     case 218:
  //       g_LCDML_CONTROL_Encoder_position[ENC_L] = 4;
  //       break;
  //     case 43:
  //       button[ENC_L] = LOW;
  //       break;

  //     case 214:
  //       g_LCDML_CONTROL_Encoder_position[ENC_R] = -4;
  //       break;
  //     case 217:
  //       g_LCDML_CONTROL_Encoder_position[ENC_R] = 4;
  //       break;
  //     case 10:
  //       button[ENC_R] = LOW;
  //       break;
  //     }
  //   }
  // #endif

#if defined(RA_DISPLAY) 
  if (ra_panel_enc_l != 0) {
    g_LCDML_CONTROL_Encoder_position[ENC_L] = ra_panel_enc_l;
    ra_panel_enc_l = 0;
  }
  if (ra_panel_enc_r != 0) {
    g_LCDML_CONTROL_Encoder_position[ENC_R] = -ra_panel_enc_r;
    ra_panel_enc_r = 0;
  }
  if (ra_panel_btn_l) { if (!ni_page_active()) ui_back(); encoderDir[ENC_L].ButtonShort(true); ra_panel_btn_l = false; }
  if (ra_panel_btn_r) { LCDML.BT_enter(); encoderDir[ENC_R].ButtonShort(true); ra_panel_btn_r = false; }
  // Virtual L/R are handled here — outside the gamepad_millis gate — so fast repeat
  // from the joystick isn't throttled by gamepad_speed.
  if (ra_panel_virt_right || ra_panel_virt_left) {
    const bool xy = !global_edit_state &&
      page_is(UI_func_MultiSamplePlay);
    ni_pad(ra_panel_virt_right ? NI_DIR_RIGHT : NI_DIR_LEFT);
    if (ra_panel_virt_right) { ra_panel_virt_right = false; if (xy) g_LCDML_CONTROL_Encoder_position[ENC_L] = -4; else g_LCDML_CONTROL_Encoder_position[ENC_R] = -4; }
    if (ra_panel_virt_left) { ra_panel_virt_left = false; if (xy) g_LCDML_CONTROL_Encoder_position[ENC_L] = 4; else g_LCDML_CONTROL_Encoder_position[ENC_R] = 4; }
  }
#endif
  // external controllers (My Kontrol, ...): turns, pushes, page jumps
  virtual_input_menu_control(g_LCDML_CONTROL_Encoder_position, button);


#ifdef MUSIKANDMORE
  if (configuration.sys.vol_control && fm.wav_recorder_mode != 1)
  {
    if (!page_is(UI_func_unified_sequencer) && !page_is(UI_func_MultiSamplePlay))
    {
      // analog_volume_value = 1024 - analogRead(ANALOG_VOLUME_IN);
      analog_volume_value = analogRead(ANALOG_VOLUME_IN);
      if (analog_volume_value > analog_volume_value_previous + 10 || analog_volume_value < analog_volume_value_previous - 10)
      {
        g_LCDML_CONTROL_Encoder_position[ENC_L] = +4;
        configuration.sys.vol = analog_volume_value / 8 + 1;
        if (configuration.sys.vol > 100)
          configuration.sys.vol = 100;
        analog_volume_value_previous = analog_volume_value;
      }
    }
  }
#endif

  uint32_t buttons = joysticks[0].getButtons();

  // MIDI remote
  if (remote_MIDI_CC > 0)
  {
    switch (remote_MIDI_CC)
    {
    case 24: // SELECT
      remote_MIDI_CC = 0;
      buttons = GAMEPAD_SELECT;
      remote_console_keystate_select = (remote_MIDI_CC_value == 127 ? true : false);
      break;
      // case 25: // START
      // buttons = buttons + GAMEPAD_START;
      // remote_MIDI_CC = 0;
      //   break;
    case 26: // BUTTON B
      remote_MIDI_CC = 0;
      buttons = buttons + GAMEPAD_BUTTON_B;
      remote_console_keystate_b = (remote_MIDI_CC_value == 127 ? true : false);
      break;
    case 27: // BUTTON A
      remote_MIDI_CC = 0;
      buttons = buttons + GAMEPAD_BUTTON_A;
      remote_console_keystate_a = (remote_MIDI_CC_value == 127 ? true : false);
      break;
    case 28: // init display at remote connection
      remote_MIDI_CC = 0;
      buttons = 0;
      remote_console_keystate_select = false;
      remote_console_keystate_a = false;
      remote_console_keystate_b = false;
      ts.touch_ui_drawn_in_menu = false;
      ts.keyb_in_menu_activated = false;
      force_menu_full_redraw = true;

      // enable/disable remote display
      remote_active = (remote_MIDI_CC_value == 1 ? true : false);
      display.console = remote_active;

      // if sequencer is running, alert remote
      if (seq_any_running())
      {
        usbMIDI.sendRealTime(midi::Start);
      }

      // if remote active, dynamic patching for usb audio
#ifdef AUDIO_DEVICE_USB
      if (remote_active)
      {
        patchCordUsbL.connect();
        patchCordUsbR.connect();
      }
      else
      {
        patchCordUsbL.disconnect();
        patchCordUsbR.disconnect();
      }
#endif

      // LCDML.FUNC_goBackToMenu();
      LCDML.MENU_goRoot();
      break;
    case 29: // remote touch, receive x
      remote_MIDI_CC = 0;
      touchX = remote_MIDI_CC_value;
      break;
    case 30: // remote touch, receive y
      remote_MIDI_CC = 0;
      touchY = remote_MIDI_CC_value;

      // remote touch pressed
      ts.p.x = touchX * 2.5 + 1; // incoming x is divided by 2.5 minus 1
      ts.p.y = touchY * 2.5 + 1; // incoming y is divided by 2.5 minus 1
      buttons = 0;
      remote_touched = true;
      break;
    case 31:
      // remote touch released
      remote_MIDI_CC = 0;
      remote_touched = false;
      touchX = touchY = 0;
      break;
    case 102: // web remote quick-jump: go to the menu entry with this ID (see remote_menu_walk)
      remote_MIDI_CC = 0;
      buttons = 0;
      if (remote_MIDI_CC_value < _LCDML_DISP_cnt + 1)
        LCDML.OTHER_jumpToID(remote_MIDI_CC_value);
      break;
    case 103: // load the performance with this number (0..99), the parts the load page selects
      remote_MIDI_CC = 0;
      buttons = 0;
      remote_load_performance(remote_MIDI_CC_value);
      break;
    default:
      break;
    }
  }

#ifdef ONBOARD_BUTTON_INTERFACE
  // if (!page_is(UI_func_map_gamepad))
  // {

  if (digitalRead(BI_SELECT) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017
    setled(LED_SEL, HIGH);
#endif
    buttons = GAMEPAD_SELECT;
  }
  if (digitalRead(BI_START) == false)
  {
    if (buttons == GAMEPAD_SELECT)
      buttons = buttons + GAMEPAD_START;
    else
      buttons = GAMEPAD_START;
  }

  if (digitalRead(BI_BUTTON_A) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017 && !defined OLED_DISPLAYS
    setled(LED_BUT_A, HIGH);
#endif
    // buttons = buttons + GAMEPAD_BUTTON_A;
    buttons = GAMEPAD_BUTTON_A;
  }
  if (digitalRead(BI_BUTTON_B) == false)
  {
#if defined BUTTON_LEDS && defined MCP_23017 && !defined OLED_DISPLAYS
    setled(LED_BUT_B, HIGH);
#endif
    // buttons = buttons + GAMEPAD_BUTTON_B;
    buttons = GAMEPAD_BUTTON_B;
  }


  //}
#endif

  if (remote_console_keystate_select)
  {
    buttons = GAMEPAD_SELECT;
    remote_console_keystate_select = true;
  }
  if (remote_console_keystate_a)
  {
    buttons = buttons + GAMEPAD_BUTTON_A;
    remote_console_keystate_a = true;
  }
  if (remote_console_keystate_b)
  {
    buttons = buttons + GAMEPAD_BUTTON_B;
    remote_console_keystate_b = true;
  }

  if (gamepad_millis + (gamepad_accelerate) >= configuration.sys.gamepad_speed)
  {

    //else if (!page_is(UI_func_map_gamepad))
    //{

    bool reverse_y = false;
    bool xy_navigation = false;

    if (global_edit_state) // is in edit state
      reverse_y = true;

    // Legacy "2-line" pages change their value directly with up/down (there is
    // no separate edit state), so they need the same reversed y as edit mode.
    if (legacy_name_page())
      reverse_y = edit_mode_global;   // char edit: reversed, cursor move: normal
    else if (legacy_touch_button_back_page() &&
      !page_is(UI_func_midi_soft_thru)) // list page, uses global_edit_state
      reverse_y = true;
    else if (direct_value_page())
      reverse_y = true;


    // some pages do x/y navigation using ENC[R]for y and ENC[L] for x movement - depending on that and the edit state of the field, this needs special handling for gamepad usage
    if (page_is(UI_func_MultiSamplePlay))
    {
      if (!global_edit_state)
        xy_navigation = true;
    }

    //Volume control by button interface or USB Gamepad

    if ((buttons == GAMEPAD_SELECT && key_down()) || (buttons == GAMEPAD_SELECT && key_up()))
    {
      if (page_is(UI_func_volume))
      {
        if (key_up())
        {
          g_LCDML_CONTROL_Encoder_position[ENC_L] = -4;
          if (gamepad_last_dir == 1)
            gamepad_accelerate = 1 + gamepad_accelerate * 1.4;
          else
            gamepad_accelerate = 0;
          gamepad_millis = 0;
          gamepad_last_dir = 1;
        }
        else if (key_down())
        {
          g_LCDML_CONTROL_Encoder_position[ENC_L] = 4;
          if (gamepad_last_dir == 2)
            gamepad_accelerate = 1 + gamepad_accelerate * 1.4;
          else
            gamepad_accelerate = 0;
          gamepad_millis = 0;
          gamepad_last_dir = 2;
        }
      }
      else if (!page_is(UI_func_unified_sequencer) &&
        !page_is(UI_func_MultiSamplePlay))
      {
        if (page_is(UI_func_ambient_garden))
          ambient_garden_adjust_volume(key_up() ? +1 : -1);
        else
          LCDML.OTHER_jumpToFunc(UI_func_volume);
      }
    }
    // start gamepad cases

    if (buttons == gamepad_buttons_neutral)
    {
      if (key_up())
      {
        ni_pad(NI_DIR_UP);
        if (reverse_y)
          g_LCDML_CONTROL_Encoder_position[ENC_R] = -4;
        else
          g_LCDML_CONTROL_Encoder_position[ENC_R] = 4;
        if (gamepad_last_dir == 1)
          gamepad_accelerate = 1 + gamepad_accelerate * 1.4;
        else
          gamepad_accelerate = 0;
        gamepad_millis = 0;
        gamepad_last_dir = 1;
      }
      else if (key_down())
      {
        ni_pad(NI_DIR_DOWN);
        if (reverse_y)
          g_LCDML_CONTROL_Encoder_position[ENC_R] = 4;
        else
          g_LCDML_CONTROL_Encoder_position[ENC_R] = -4;
        if (gamepad_last_dir == 2)
          gamepad_accelerate = 1 + gamepad_accelerate * 1.4;
        else
          gamepad_accelerate = 0;
        gamepad_millis = 0;
        gamepad_last_dir = 2;
      }
      else if (key_right())
      {
        ni_pad(NI_DIR_RIGHT);
        if (xy_navigation)
          g_LCDML_CONTROL_Encoder_position[ENC_L] = -4;
        else
          g_LCDML_CONTROL_Encoder_position[ENC_R] = -4;
        gamepad_accelerate = 0;
        gamepad_millis = 0;
      }
      else if (key_left())
      {
        ni_pad(NI_DIR_LEFT);
        if (xy_navigation)
          g_LCDML_CONTROL_Encoder_position[ENC_L] = 4;
        else
          g_LCDML_CONTROL_Encoder_position[ENC_R] = 4;
        gamepad_millis = 0;
        gamepad_accelerate = 0;
      }
      else
        gamepad_accelerate = 0;
    }

    // end gamepad cases
 // }
    if (gamepad_accelerate > configuration.sys.gamepad_speed / 1.1)
      gamepad_accelerate = configuration.sys.gamepad_speed / 1.1;

    // GAMEPAD BUTTON HANDLING

   // if (!page_is(UI_func_map_gamepad))
   // {
    if (buttons == GAMEPAD_BUTTON_B)
    {
      button[ENC_L] = 0;
      gamepad_accelerate = 0;
    }
    else if (buttons == GAMEPAD_BUTTON_A)
    {
      button[ENC_R] = 0;
      gamepad_accelerate = 0;
    }
    else if (buttons == GAMEPAD_START && gamepad_millis >= configuration.sys.gamepad_speed * 3)
    {
      gamepad_millis = 0;
      gamepad_accelerate = 0;

      if (!seq_any_running())
        handleStart();
      else
        handleStop();
    }
    //  }
#if defined BUTTON_LEDS && defined MCP_23017
    All_Button_LEDS(false);
#endif
  }

  /************************************************************************************
    Basic encoder handling (from LCDMenuLib2)
   ************************************************************************************/

   // RIGHT
  if (g_LCDML_CONTROL_Encoder_position[ENC_R] <= -3)
  {
    if (!button[ENC_R])
    {
      LCDML.BT_left();
#ifdef DEBUG
      LOG.println(F("ENC-R left"));
#endif
      encoderDir[ENC_R].Left(true);
      g_LCDML_CONTROL_button_prev[ENC_R] = LOW;
      g_LCDML_CONTROL_button_press_time[ENC_R] = -1;
    }
    else
    {
#ifdef DEBUG
      LOG.println(F("ENC-R down"));
#endif
      encoderDir[ENC_R].Down(true);
      LCDML.BT_down();
    }
    ENCODER[ENC_R].write(g_LCDML_CONTROL_Encoder_position[ENC_R] + 4);
  }
  else if (g_LCDML_CONTROL_Encoder_position[ENC_R] >= 3)
  {
    if (!button[ENC_R])
    {
#ifdef DEBUG
      LOG.println(F("ENC-R right"));
#endif
      encoderDir[ENC_R].Right(true);
      LCDML.BT_right();

      g_LCDML_CONTROL_button_prev[ENC_R] = LOW;
      g_LCDML_CONTROL_button_press_time[ENC_R] = -1;
    }
    else
    {
#ifdef DEBUG
      LOG.println(F("ENC-R up"));
#endif
      encoderDir[ENC_R].Up(true);
      LCDML.BT_up();
    }
    ENCODER[ENC_R].write(g_LCDML_CONTROL_Encoder_position[ENC_R] - 4);
  }
  else
  {
    if (!button[ENC_R] && g_LCDML_CONTROL_button_prev[ENC_R]) // falling edge, button pressed
    {
      encoderDir[ENC_R].ButtonPressed(true);
      g_LCDML_CONTROL_button_prev[ENC_R] = LOW;
      g_LCDML_CONTROL_button_press_time[ENC_R] = millis();
    }
    else if (button[ENC_R] && !g_LCDML_CONTROL_button_prev[ENC_R]) // rising edge, button not active
    {
      encoderDir[ENC_R].ButtonPressed(false);
      g_LCDML_CONTROL_button_prev[ENC_R] = HIGH;

      if (g_LCDML_CONTROL_button_press_time[ENC_R] < 0)
      {
        g_LCDML_CONTROL_button_press_time[ENC_R] = millis();
        // Reset for left right action
      }
      else if ((millis() - g_LCDML_CONTROL_button_press_time[ENC_R]) >= LONG_BUTTON_PRESS)
      {
#ifdef DEBUG
        LOG.println(F("ENC-R long released"));
#endif
        // LCDML.BT_quit();
        encoderDir[ENC_R].ButtonLong(false);
      }
      else if ((millis() - g_LCDML_CONTROL_button_press_time[ENC_R]) >= BUT_DEBOUNCE_MS)
      {
#ifdef DEBUG
        LOG.println(F("ENC-R short"));
#endif

        encoderDir[ENC_R].ButtonShort(true);

        LCDML.BT_enter();
      }
    }
  }
  if (encoderDir[ENC_R].ButtonPressed() == true && (millis() - g_LCDML_CONTROL_button_press_time[ENC_R]) >= LONG_BUTTON_PRESS)
  {
#ifdef DEBUG
    LOG.println(F("ENC-R long recognized"));
#endif 
    encoderDir[ENC_R].ButtonLong(true);
    if (ui.handlesButtonLong() || page_is(UI_func_voice_select)
      || ni_page_active()
      || page_is(UI_handle_OP) || page_is(UI_func_microsynth) ||
      page_is(UI_func_analog_synths) ||   // instance 1 / 2
      page_is(UI_func_custom_mappings) ||
      page_is(UI_func_midi_channels) ||   // a row's engines OFF
      page_is(UI_func_mixer))   // MUTE / SOLO
    { // handle long press ENC_R
      LCDML.BT_enter();
      LCDML.OTHER_updateFunc();
      LCDML.loop_menu();
      encoderDir[ENC_R].ButtonPressed(false);
      encoderDir[ENC_R].ButtonLong(false);
    }
    else
    {
      if (LCDML.FUNC_getID() < 0xff)
        LCDML.FUNC_setGBAToLastFunc();
      else
        LCDML.FUNC_setGBAToLastCursorPos();

      LCDML.OTHER_jumpToFunc(UI_func_voice_select);
      encoderDir[ENC_R].reset();
    }
  }
  // LEFT
  if (g_LCDML_CONTROL_Encoder_position[ENC_L] <= -3)
  {
    if (!button[ENC_L])
    {
#ifdef DEBUG
      LOG.println(F("ENC-L left"));
#endif
      encoderDir[ENC_L].Left(true);
      LCDML.BT_left();
      g_LCDML_CONTROL_button_prev[ENC_L] = LOW;
      g_LCDML_CONTROL_button_press_time[ENC_L] = -1;
    }
    else
    {
#ifdef DEBUG
      LOG.println(F("ENC-L down"));
#endif
      encoderDir[ENC_L].Down(true);
      LCDML.BT_down();
      if (!page_is(UI_func_volume)

        && !page_is(UI_func_unified_sequencer)
        && !ni_page_active()
        )
      {
        // MultiSamplePlayer: left ENC selects the zone
        if (page_is(UI_func_MultiSamplePlay) && global_edit_state == false)
        {
          if (seq.selected_track == 8)
            seq.selected_track = 0;
          else
            seq.selected_track++;
        }
        else if (ui.handlesLeftEncoder())
        { // do nothing
          ;
        }
        else if (page_is(UI_func_ambient_garden))
          ambient_garden_adjust_volume(+1); //+1
        else if (!page_is(mFunc_screensaver))
          LCDML.OTHER_jumpToFunc(UI_func_volume);
      }
    }
    ENCODER[ENC_L].write(g_LCDML_CONTROL_Encoder_position[ENC_L] + 4);
  }
  else if (g_LCDML_CONTROL_Encoder_position[ENC_L] >= 3)
  {
    if (!button[ENC_L])
    {
#ifdef DEBUG
      LOG.println(F("ENC-L right"));
#endif
      encoderDir[ENC_L].Right(true);
      LCDML.BT_right();
      g_LCDML_CONTROL_button_prev[ENC_L] = LOW;
      g_LCDML_CONTROL_button_press_time[ENC_L] = -1;
    }
    else
    {
#ifdef DEBUG
      LOG.println(F("ENC-L up"));
#endif
      encoderDir[ENC_L].Up(true);
      LCDML.BT_up();
      if (!page_is(UI_func_volume)

        && !page_is(UI_func_unified_sequencer)
        && !ni_page_active()
        )
      {
        // MultiSamplePlayer: left ENC selects the zone
        if (page_is(UI_func_MultiSamplePlay) && global_edit_state == false)
        {
          if (seq.selected_track == 0)
            seq.selected_track = 8;
          else
            seq.selected_track--;
        }
        else if (ui.handlesLeftEncoder())
        { // do nothing
          ;
        }
        else if (page_is(UI_func_ambient_garden))
          ambient_garden_adjust_volume(-1);
        else if (!page_is(mFunc_screensaver))
          LCDML.OTHER_jumpToFunc(UI_func_volume);
      }
    }
    ENCODER[ENC_L].write(g_LCDML_CONTROL_Encoder_position[ENC_L] - 4);
  }
  else
  {
    if (!button[ENC_L] && g_LCDML_CONTROL_button_prev[ENC_L]) // falling edge, button pressed
    {
      encoderDir[ENC_L].ButtonPressed(true);
      g_LCDML_CONTROL_button_prev[ENC_L] = LOW;
      g_LCDML_CONTROL_button_press_time[ENC_L] = millis();
    }
    else if (button[ENC_L] && !g_LCDML_CONTROL_button_prev[ENC_L]) // rising edge, button not active
    {
      encoderDir[ENC_L].ButtonPressed(false);
      g_LCDML_CONTROL_button_prev[ENC_L] = HIGH;

      if (g_LCDML_CONTROL_button_press_time[ENC_L] < 0)
      {
        g_LCDML_CONTROL_button_press_time[ENC_L] = millis();
        // Reset for left right action
      }
      else if ((millis() - g_LCDML_CONTROL_button_press_time[ENC_L]) >= LONG_BUTTON_PRESS)
      {
#ifdef DEBUG
        LOG.println(F("ENC-L long released"));
#endif
        // encoderDir[ENC_L].ButtonLong(true);
        // LCDML.BT_quit();
      }
      else if ((millis() - g_LCDML_CONTROL_button_press_time[ENC_L]) >= BUT_DEBOUNCE_MS)
      {
        // LCDML.BT_enter();
#ifdef DEBUG
        LOG.println(F("ENC-L short"));
#endif
        encoderDir[ENC_L].ButtonShort(true);

        // Unified sequencer: the page handles ENC_L itself (first press:
        // editor -> tab strip, second press: close page). Don't let the
        // menu close it via BT_quit on the first press.
        if (page_is(UI_func_unified_sequencer) || ni_page_active()) {
          LCDML.SCREEN_resetTimer();
          return;
        }

        if (page_is(UI_func_volume))
        {
          encoderDir[ENC_L].reset();
          encoderDir[ENC_R].reset();

          if (LCDML.MENU_getLastActiveFunctionID() < 0xff)
            LCDML.OTHER_jumpToID(LCDML.MENU_getLastActiveFunctionID());
          else
            LCDML.OTHER_setCursorToID(LCDML.MENU_getLastCursorPositionID());
        }
        else {
          ui_back();   // a page's sub-view (the MIDI channels page's list) first
          LCDML.SCREEN_resetTimer(); // reset timer on exiting screensaver through back key
        }
      }
    }
  }

  if (encoderDir[ENC_L].ButtonPressed() == true && (millis() - g_LCDML_CONTROL_button_press_time[ENC_L]) >= LONG_BUTTON_PRESS)
  {
#ifdef DEBUG
    LOG.println(F("ENC-L long recognized"));
#endif

    // long left-press starts/stops sequencer

    if (page_is(UI_func_file_manager))
    { // when in filemanager, long push ENC-L goes up one directory
      sd_go_parent_folder();
      sd_update_display();
    }
    else
    {
      toggle_sequencer_play_status();
    }

    if (page_is(UI_func_voice_select))
      print_voice_select_default_help();

    // for (uint8_t i = 0; i < NUM_DEXED; i++)
    //   MicroDexed[i]->panic();

    encoderDir[ENC_L].reset();
    encoderDir[ENC_R].reset();
  }
}

extern void sendGlowClear();

// static variables that persist between calls
static uint8_t prev_scroll = 0xFF;
static uint8_t prev_cursor = 0xFF;
/***********************************************************************
   MENU DISPLAY
 ***********************************************************************/
FLASHMEM void lcdml_menu_clear(void)
{
  border1_clear();

  ts.touch_ui_drawn_in_menu = false;
  back_button_touch_page_check_and_init_done = false;

#if defined GLOW
  glow_menu_item = 9999;
#endif
  force_menu_full_redraw = true;
  prev_scroll = 0xFF;      // force scroll change detection
  prev_cursor = 0xFF;

#if defined (NO_BLUETOOTH)
  ;
#elif !defined(ESP_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE) && !defined (MDT_CIRCLE)  || defined (RA_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE)  ||  (defined(OLED_DISPLAYS) && defined (RA_DISPLAY))
  UI_bluetooth_status_cache_invalidate();
#endif

}

FLASHMEM void lcdml_menu_display(void)
{
  if (ni_menu_redirect())   // new interface switched on: it replaces the text menu
    return;
#if defined ESP_DISPLAY
  sendGlowClear();
#endif

  // Run the update logic if the library signals a change OR a full redraw is pending
  if (LCDML.DISP_checkMenuUpdate() || force_menu_full_redraw)
  {
    // ---- Detect layer change or return from a user function ----
    static uint8_t last_layer = 0;
    static uint8_t last_func_id = 254;  // 254 ensures first menu display triggers redraw
    uint8_t current_layer = LCDML.MENU_getLayer();
    uint8_t current_func_id = LCDML.FUNC_getID();

    if (current_layer != last_layer || current_func_id != last_func_id) {
      force_menu_full_redraw = true;
      last_layer = current_layer;
      last_func_id = current_func_id;
    }
    // ------------------------------------------------------------

    char content_text[_LCDML_DISP_cols];
    LCDMenuLib2_menu* tmp;
    uint8_t scroll = LCDML.MENU_getScroll();
    uint8_t i = scroll;
    uint8_t maxi = _LCDML_DISP_rows + i;
    uint8_t n = 0;
    uint8_t cursor = LCDML.MENU_getCursorPos();

    bool scrolled = (scroll != prev_scroll);

    if ((tmp = LCDML.MENU_getDisplayedObj()) != NULL)
    {
      // ---- Draw header ----
      display.setTextSize(1);
      display.setTextColor(GREY1, COLOR_BACKGROUND);

      if (current_layer == 0)
      {
        // Root menu: clear header area
        checkWebRemote();
        display.fillRect(0, 7, 90, 7, COLOR_BACKGROUND);
        display.console = false;
        x_pos_menu_header_layer[0] = 0;
      }
      else if (current_layer > 0 && force_menu_full_redraw)
      {
        // Submenu: draw parent name with '>' prefix
        uint8_t x_pos = x_pos_menu_header_layer[current_layer];
        display.setCursor(x_pos, 7);
        display.setTextColor(RED, COLOR_BACKGROUND);
        display.print(">");
        display.setTextColor(GREY1, COLOR_BACKGROUND);
        LCDML_getContent(content_text, LCDML.MENU_getParentID());
        show_uppercase_no_grid(7, display.getCursorX(), strlen(content_text), content_text);
      }

      draw_back_touchbutton();
      display.setTextSize(2);
      global_edit_state = false;

      // ---- Menu lines ----
      do
      {
        if (tmp->checkCondition())
        {
          if (tmp->checkType_menu() == true)
          {
            bool need_draw = force_menu_full_redraw
              || scrolled
              || n == cursor
              || n == prev_cursor;

            if (need_draw)
            {
              LCDML_getContent(content_text, tmp->getID());

              if (n == cursor)
                display.setTextColor(COLOR_SYSTEXT, DX_DARKCYAN);
              else
                display.setTextColor(GREY2, COLOR_BACKGROUND);

              show(n + 1, 0, display_cols - 2, content_text);
            }
          }
          else if (tmp->checkType_dynParam())
          {
            tmp->callback(n);
          }
          i++;
          n++;
        }
      } while (((tmp = tmp->getSibling(1)) != NULL) && (i < maxi));

      // Clear trailing lines on full redraw or scroll
      if ((scrolled || force_menu_full_redraw) && i < _LCDML_DISP_rows)
      {
        checkWebRemote();
        display.fillRect(0, CHAR_height * (i + 1) - 1,
          CHAR_width * (_LCDML_DISP_cols - 1),
          CHAR_height * (_LCDML_DISP_rows - i),
          COLOR_BACKGROUND);
      }
    }

    prev_scroll = scroll;
    prev_cursor = cursor;
    force_menu_full_redraw = false;
  }

  // Draw scrollbar if cursor changed
  if (LCDML.DISP_checkMenuCursorUpdate())
  {
    drawScrollbar((_LCDML_DISP_cols - 2) * CHAR_width + CHAR_width_small,
      CHAR_height, 6,
      LCDML.MENU_getChilds(),
      LCDML.MENU_getCursorPosAbs(),
      CHAR_height);
  }
#if defined (NO_BLUETOOTH)
  ;
#elif !defined(ESP_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE) && !defined (MDT_CIRCLE)  || defined (RA_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE)  ||  (defined(OLED_DISPLAYS) && defined (RA_DISPLAY))
  UI_refresh_bluetooth_status();
#endif

}

FLASHMEM void draw_instance_editor(Editor* editor, bool refresh)
{
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setTextSize(1);

  if (!refresh)
  {
    display.setTextSize(1);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * 22, 6);
    display.print(F("DEXED"));
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * 25 + 2, DISPLAY_HEIGHT - (CHAR_height_small * 2) - 2);
    display.print(F("SHORT:"));
    display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
    display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
    display.print(F(" EDIT"));
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F(" LONG:"));
    display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
    display.print(F("TOGGLE INST"));
  }
  display.setCursor(CHAR_width_small * 10, 6);
  if (generic_temp_select_menu == editor->select_id)
  {
    setModeColor(editor->select_id);
    helptext_r(F("< > SELECT INSTANCE"));
    display.setTextSize(1);
    if (global_edit_state == 0)
      display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
    else
      display.setTextColor(COLOR_SYSTEXT, RED);
    display.setCursor(CHAR_width_small * 22, 6);
    display.print(F("DEXED"));
  }
  else
  {
    display.setTextSize(1);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * 22, 6);
    display.print(F("DEXED"));
    helptext_r(F("< > EDIT PARAM."));
  }
  UI_update_instance_icons();
}

FLASHMEM void addInstanceEditor(
  void (*renderer)(Editor* param, bool refresh) = &draw_instance_editor)
{
  ui.addEditor(
    PSTR("INSTANCE"), 0, 3, &selected_instance_id, NULL,
    [](Editor* editor, int16_t value) -> void
    {
      selected_instance_id = value;
      ui.draw_editors(true);
    },
    renderer);
  ui.instance_select_flag = true;
  ui.enableButtonLongEditor();
}



FLASHMEM void reverb_roomsize(int8_t change)
{
  configuration.fx.reverb_roomsize = constrain(configuration.fx.reverb_roomsize + change, REVERB_ROOMSIZE_MIN, REVERB_ROOMSIZE_MAX);
  // display_bar_int("Reverb Room", configuration.fx.reverb_roomsize, 1.0, REVERB_ROOMSIZE_MIN, REVERB_ROOMSIZE_MAX, 3, false, false, false);
  reverb.size(mapfloat(configuration.fx.reverb_roomsize, REVERB_ROOMSIZE_MIN, REVERB_ROOMSIZE_MAX, 0.0, 1.0));
}

FLASHMEM void reverb_lowpass(int8_t change)
{
  configuration.fx.reverb_lowpass = constrain(configuration.fx.reverb_lowpass + change, REVERB_LOWPASS_MIN, REVERB_LOWPASS_MAX);
  // display_bar_int("Reverb Lowpass", configuration.fx.reverb_lowpass, 1.0, REVERB_LOWPASS_MIN, REVERB_LOWPASS_MAX, 3, false, false, false);
  reverb.lowpass(mapfloat(configuration.fx.reverb_lowpass, REVERB_LOWPASS_MIN, REVERB_LOWPASS_MAX, 0.0, 1.0));
}

FLASHMEM void reverb_lodamp(int8_t change)
{
  configuration.fx.reverb_lodamp = constrain(configuration.fx.reverb_lodamp + change, REVERB_LODAMP_MIN, REVERB_LODAMP_MAX);
  // display_bar_int("Reverb Lodamp.", configuration.fx.reverb_lodamp, 1.0, REVERB_LODAMP_MIN, REVERB_LODAMP_MAX, 3, false, false, false);
  reverb.lodamp(mapfloat(configuration.fx.reverb_lodamp, REVERB_LODAMP_MIN, REVERB_LODAMP_MAX, 0.0, 1.0));
}

FLASHMEM void reverb_hidamp(int8_t change)
{
  configuration.fx.reverb_hidamp = constrain(configuration.fx.reverb_hidamp + change, REVERB_HIDAMP_MIN, REVERB_HIDAMP_MAX);
  // display_bar_int("Reverb Hidamp.", configuration.fx.reverb_hidamp, 1.0, REVERB_HIDAMP_MIN, REVERB_HIDAMP_MAX, 3, false, false, false);
  reverb.hidamp(mapfloat(configuration.fx.reverb_hidamp, REVERB_HIDAMP_MIN, REVERB_HIDAMP_MAX, 0.0, 1.0));
}

FLASHMEM void reverb_diffusion(int8_t change)
{
  configuration.fx.reverb_diffusion = constrain(configuration.fx.reverb_diffusion + change, REVERB_DIFFUSION_MIN, REVERB_DIFFUSION_MAX);
  // display_bar_int("Reverb Diff.", configuration.fx.reverb_diffusion, 1.0, REVERB_DIFFUSION_MIN, REVERB_DIFFUSION_MAX, 3, false, false, false);
  reverb.diffusion(mapfloat(configuration.fx.reverb_diffusion, REVERB_DIFFUSION_MIN, REVERB_DIFFUSION_MAX, 0.0, 1.0));
}

FLASHMEM void reverb_level(int8_t change)
{
  configuration.fx.reverb_level = constrain(configuration.fx.reverb_level + change, REVERB_LEVEL_MIN, REVERB_LEVEL_MAX);
  // display_bar_int("Reverb Level", configuration.fx.reverb_level, 1.0, REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 3, false, false, true);
  master_mixer_r.gain(MASTER_MIX_CH_REVERB, volume_transform(mapfloat(configuration.fx.reverb_level, REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, VOL_MAX_FLOAT)));
  master_mixer_l.gain(MASTER_MIX_CH_REVERB, volume_transform(mapfloat(configuration.fx.reverb_level, REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, VOL_MAX_FLOAT)));
}

#ifdef GALACTIC_REVERBS
// Airwindows Galactic, Galactic2 and Galactic3 as alternative master reverbs
// (Linux/Circle ports only). The type and every reverb's controls are stored
// with the performance (fx data), next to the plate reverb controls.
FLASHMEM void apply_reverb_type(void)
{
  reverb.galactic_params(configuration.fx.galactic_replace / 100.0f,
    configuration.fx.galactic_brightness / 100.0f,
    configuration.fx.galactic_detune / 100.0f,
    configuration.fx.galactic_bigness / 100.0f);
  reverb.galactic2_params(configuration.fx.galactic2_drive / 100.0f,
    configuration.fx.galactic2_sustain / 100.0f,
    configuration.fx.galactic2_darken / 100.0f);
  reverb.galactic3_params(configuration.fx.galactic3_replace / 100.0f,
    configuration.fx.galactic3_brightness / 100.0f,
    configuration.fx.galactic3_detune / 100.0f,
    configuration.fx.galactic3_derez / 100.0f,
    configuration.fx.galactic3_bigness / 100.0f);
  reverb.set_algorithm(configuration.fx.reverb_type);
  // set_algorithm falls back to the plate if the delay lines can't be allocated
  configuration.fx.reverb_type = reverb.get_algorithm();
}

FLASHMEM static bool reverb_is_galactic(void)
{
  return configuration.fx.reverb_type != REVERB_TYPE_PLATE;
}

// The master effects page's reverb rows 35..39 (screen rows 4..8) for the
// Galactic types: label (9 characters) and value, nullptr: the row is unused
// (hidden and skipped).
FLASHMEM static uint8_t* galactic_row(uint8_t item, const char** label)
{
  static const char* const names[4][5] = {
    { nullptr, nullptr, nullptr, nullptr, nullptr },
    { "BIGNESS  ", "BRIGHT   ", "REPLACE  ", "DETUNE   ", nullptr },
    { "DRIVE    ", "SUSTAIN  ", "DARKEN   ", nullptr, nullptr },
    { "BIGNESS  ", "BRIGHT   ", "REPLACE  ", "DETUNE   ", "DEREZ    " },
  };
  fx_t& fx = configuration.fx;
  uint8_t* const values[4][5] = {
    { nullptr, nullptr, nullptr, nullptr, nullptr },
    { &fx.galactic_bigness, &fx.galactic_brightness, &fx.galactic_replace, &fx.galactic_detune, nullptr },
    { &fx.galactic2_drive, &fx.galactic2_sustain, &fx.galactic2_darken, nullptr, nullptr },
    { &fx.galactic3_bigness, &fx.galactic3_brightness, &fx.galactic3_replace, &fx.galactic3_detune, &fx.galactic3_derez },
  };
  const uint8_t t = configuration.fx.reverb_type;
  if (t > REVERB_TYPE_MAX || item < 35 || item > 39) { *label = nullptr; return nullptr; }
  *label = names[t][item - 35];
  return values[t][item - 35];
}

FLASHMEM static const __FlashStringHelper* reverb_type_name(uint8_t type)
{
  switch (type) {
  case REVERB_TYPE_GALACTIC:  return F("GALACTIC ");
  case REVERB_TYPE_GALACTIC2: return F("GALACTIC2");
  case REVERB_TYPE_GALACTIC3: return F("GALACTIC3");
  default:                    return F("PLATE    ");
  }
}

// When the type is changed in the UI (not when a performance is loaded), the
// controls the old and the new reverb have in common are carried over:
//   size        plate ROOMSIZE, Galactic/Galactic3 BIGNESS
//   decay       plate ROOMSIZE, Galactic/Galactic3 100 - REPLACE, Galactic2 SUSTAIN
//   brightness  plate LOWPASS, Galactic/Galactic3 BRIGHT, Galactic2 100 - DARKEN
//   detune      Galactic DETUNE <-> Galactic3 DETUNE
// The others (plate LODAMP, HIDAMP, DIFFUSION, Galactic2 DRIVE, Galactic3
// DEREZ) keep their values. Converted REPLACE and BRIGHT stay at 10 or more:
// 0 freezes or closes Galactic, both silent.
FLASHMEM static void reverb_convert_params(uint8_t from, uint8_t to)
{
  fx_t& fx = configuration.fx;
  int size = -1, decay = -1, bright = -1, detune = -1;   // -1: not in the old type

  switch (from) {
  case REVERB_TYPE_PLATE:
    size = fx.reverb_roomsize; decay = fx.reverb_roomsize; bright = fx.reverb_lowpass;
    break;
  case REVERB_TYPE_GALACTIC:
    size = fx.galactic_bigness; decay = 100 - fx.galactic_replace;
    bright = fx.galactic_brightness; detune = fx.galactic_detune;
    break;
  case REVERB_TYPE_GALACTIC2:
    decay = fx.galactic2_sustain; bright = 100 - fx.galactic2_darken;
    break;
  case REVERB_TYPE_GALACTIC3:
    size = fx.galactic3_bigness; decay = 100 - fx.galactic3_replace;
    bright = fx.galactic3_brightness; detune = fx.galactic3_detune;
    break;
  }

  auto audible = [](int v) -> uint8_t { return v < 10 ? 10 : (v > 100 ? 100 : v); };
  switch (to) {
  case REVERB_TYPE_PLATE:
    if (decay >= 0) fx.reverb_roomsize = decay;
    else if (size >= 0) fx.reverb_roomsize = size;
    if (bright >= 0) fx.reverb_lowpass = bright;
    break;
  case REVERB_TYPE_GALACTIC:
    if (size >= 0) fx.galactic_bigness = size;
    if (decay >= 0) fx.galactic_replace = audible(100 - decay);
    if (bright >= 0) fx.galactic_brightness = audible(bright);
    if (detune >= 0) fx.galactic_detune = detune;
    break;
  case REVERB_TYPE_GALACTIC2:
    if (decay >= 0) fx.galactic2_sustain = decay;
    if (bright >= 0) fx.galactic2_darken = 100 - bright;
    break;
  case REVERB_TYPE_GALACTIC3:
    if (size >= 0) fx.galactic3_bigness = size;
    if (decay >= 0) fx.galactic3_replace = audible(100 - decay);
    if (bright >= 0) fx.galactic3_brightness = audible(bright);
    if (detune >= 0) fx.galactic3_detune = detune;
    break;
  }
}

// the type changed in the system settings or on the master effects page:
// convert, then switch the running reverb at once
FLASHMEM static void reverb_change_type(int8_t dir)
{
  const uint8_t from = configuration.fx.reverb_type;
  const uint8_t to = constrain(from + dir, REVERB_TYPE_PLATE, REVERB_TYPE_MAX);
  if (to == from)
    return;
  reverb_convert_params(from, to);
  configuration.fx.reverb_type = to;
  reverb_roomsize(0);                // the plate's values to the plate (also when converted)
  reverb_lowpass(0);
  apply_reverb_type();               // the Galactic controls, then the switch
}
#endif

FLASHMEM void master_effects_set_delay_time(uint8_t instance, int8_t change)
{
  if (instance == 0 || instance == 1) {

    if (configuration.fx.delay_sync[instance] > 0)
    {
      set_delay_sync(configuration.fx.delay_sync[instance], instance);
    }

    if (LCDML.BT_checkDown())
    {
      if (configuration.fx.delay_time[instance] == DELAY_TIME_MIN && configuration.fx.delay_sync[instance] > DELAY_SYNC_MIN)
      {
        // MIDI-sync delay
        configuration.fx.delay_sync[instance] = constrain(configuration.fx.delay_sync[instance] - 1, DELAY_SYNC_MIN, DELAY_SYNC_MAX);
      }
      else
      {
        configuration.fx.delay_time[instance] = constrain(configuration.fx.delay_time[instance] + ENCODER[ENC_R].speed(), DELAY_TIME_MIN, DELAY_TIME_MAX);
        MD_sendControlChange(configuration.dexed[instance].midi_channel, 105, configuration.fx.delay_time[instance]);
      }
    }
    else if (LCDML.BT_checkUp())
    {
      if (configuration.fx.delay_time[instance] == DELAY_TIME_MIN && configuration.fx.delay_sync[instance] > DELAY_SYNC_MIN)
      {
        // MIDI-sync delay
        configuration.fx.delay_sync[instance] = constrain(configuration.fx.delay_sync[instance] + 1, DELAY_SYNC_MIN, DELAY_SYNC_MAX);
      }
      else
      {
        if (configuration.fx.delay_time[instance] == DELAY_TIME_MIN)
          configuration.fx.delay_sync[instance] = DELAY_SYNC_MIN + 1;
        else
        {
          configuration.fx.delay_time[instance] = constrain(configuration.fx.delay_time[instance] - ENCODER[ENC_R].speed(), DELAY_TIME_MIN, DELAY_TIME_MAX);
          MD_sendControlChange(configuration.dexed[instance].midi_channel, 105, configuration.fx.delay_time[instance]);
        }
      }
    }
    if (configuration.fx.delay_sync[instance] > 0)
    {
      set_delay_sync(configuration.fx.delay_sync[instance], instance); // MIDI Sync Delay
    }
    else
    {
      if (configuration.fx.delay_time[instance] <= DELAY_TIME_MIN)
        delay_fx[instance]->disable(0);
      else
        delay_fx[instance]->delay(0, constrain(configuration.fx.delay_time[instance], DELAY_TIME_MIN, DELAY_TIME_MAX) * 10);
    }
  }
}

FLASHMEM void master_effects_set_delay_feedback(uint8_t instance, int8_t change)
{
  configuration.fx.delay_feedback[instance] = constrain(configuration.fx.delay_feedback[instance] + change, DELAY_FEEDBACK_MIN, DELAY_FEEDBACK_MAX);
  MD_sendControlChange(configuration.dexed[instance].midi_channel, 106, configuration.fx.delay_feedback[instance]);

  delay_fb_mixer[instance]->gain(1, mapfloat(configuration.fx.delay_feedback[instance], DELAY_FEEDBACK_MIN, DELAY_FEEDBACK_MAX, 0.0, 0.8));
}

FLASHMEM void master_effects_delay_level_global(uint8_t instance, int8_t change)
{
  configuration.fx.delay_level_global[instance] = constrain(configuration.fx.delay_level_global[instance] + change, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
  delay_mixer[instance]->gain(1, mapfloat(configuration.fx.delay_level_global[instance], DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));
}

FLASHMEM void master_effects_set_delay_panorama(uint8_t instance, int8_t change)
{
  configuration.fx.delay_pan[instance] = constrain(configuration.fx.delay_pan[instance] + change, PANORAMA_MIN, PANORAMA_MAX);
  delay_mono2stereo[instance]->panorama(mapfloat(configuration.fx.delay_pan[instance], PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
}

FLASHMEM void master_effects_set_reverb_send(uint8_t instance, int8_t change)
{
  configuration.fx.reverb_send[instance] = constrain(configuration.fx.reverb_send[instance] + change, REVERB_SEND_MIN, REVERB_SEND_MAX);
  MD_sendControlChange(configuration.dexed[instance].midi_channel, 91, configuration.fx.reverb_send[instance]);

  // display_bar_int("Reverb Send", configuration.fx.reverb_send[instance], 1.0, REVERB_SEND_MIN, REVERB_SEND_MAX, 3, false, false, false);
  reverb_mixer_r.gain(instance, volume_transform(mapfloat(configuration.fx.reverb_send[instance], REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
  reverb_mixer_l.gain(instance, volume_transform(mapfloat(configuration.fx.reverb_send[instance], REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
}

FLASHMEM void UI_func_filter_cutoff(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();

    display_bar_int(PSTR("Filter Cutoff"), configuration.fx.filter_cutoff[selected_instance_id], 1.0, FILTER_CUTOFF_MIN, FILTER_CUTOFF_MAX, 3, false, false, true);

    UI_update_instance_icons();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      configuration.fx.filter_cutoff[selected_instance_id] = constrain(configuration.fx.filter_cutoff[selected_instance_id] + e.dir * e.speed, FILTER_CUTOFF_MIN, FILTER_CUTOFF_MAX);
      MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 104, configuration.fx.filter_cutoff[selected_instance_id]);
    }
    if (e.pressed) {
      selected_instance_id = !selected_instance_id;
      UI_update_instance_icons();
    }

    display_bar_int(PSTR("Filter Cutoff"), configuration.fx.filter_cutoff[selected_instance_id], 1.0, FILTER_CUTOFF_MIN, FILTER_CUTOFF_MAX, 3, false, false, false);
    MicroDexed[selected_instance_id]->setFilterCutoff(mapfloat(configuration.fx.filter_cutoff[selected_instance_id], FILTER_CUTOFF_MIN, FILTER_CUTOFF_MAX, 1.0, 0.0));
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
  }
}

FLASHMEM void UI_func_filter_resonance(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();

    display_bar_int(PSTR("Filter Reso."), configuration.fx.filter_resonance[selected_instance_id], 1.0, FILTER_RESONANCE_MIN, FILTER_RESONANCE_MAX, 3, false, false, true);

    UI_update_instance_icons();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      configuration.fx.filter_resonance[selected_instance_id] = constrain(configuration.fx.filter_resonance[selected_instance_id] + e.dir * e.speed, FILTER_RESONANCE_MIN, FILTER_RESONANCE_MAX);
      MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 103, configuration.fx.filter_resonance[selected_instance_id]);
    }
    if (e.pressed) {
      selected_instance_id = !selected_instance_id;
      UI_update_instance_icons();
    }

    display_bar_int(PSTR("Filter Reso."), configuration.fx.filter_resonance[selected_instance_id], 1.0, FILTER_RESONANCE_MIN, FILTER_RESONANCE_MAX, 3, false, false, false);

    MicroDexed[selected_instance_id]->setFilterResonance(mapfloat(configuration.fx.filter_resonance[selected_instance_id], FILTER_RESONANCE_MIN, FILTER_RESONANCE_MAX, 1.0, 0.0));
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
  }
}

// FLASHMEM void getNoteName(char* noteName, uint8_t noteNumber)
// {
//   const char notes[12][3] = { "A", "A#", "B", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#" };
//   uint8_t oct_index = noteNumber - 12;
//   if (noteNumber == 130) // it is a latched note
//   {
//     noteName[0] = 'L';
//     noteName[1] = '\0';
//   }
//   else
//   {
//     noteNumber -= 21;
//     if (notes[noteNumber % 12][1] == '\0')
//       sprintf(noteName, "%1s-%1d", notes[noteNumber % 12], oct_index / 12);
//     else
//       sprintf(noteName, "%2s%1d", notes[noteNumber % 12], oct_index / 12);
//   }
// }

FLASHMEM void getNoteName(char* noteName, uint8_t noteNumber)
{
  static const char notes[12][3] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
  if (noteNumber == 130) {
    noteName[0] = 'L';
    noteName[1] = '\0';
    return;
  }
  int octave = (int)noteNumber / 12 - 1;   // 0→C-1, 12→C0, 24→C1, etc.
  int index = noteNumber % 12;
  sprintf(noteName, PSTR("%s%d"), notes[index], octave);
}


FLASHMEM void UI_func_sound_intensity(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();

    display_bar_int(PSTR("Voice Level"), configuration.dexed[selected_instance_id].sound_intensity, 1.0, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 3, false, false, true);

    UI_update_instance_icons();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      configuration.dexed[selected_instance_id].sound_intensity = constrain(configuration.dexed[selected_instance_id].sound_intensity + e.dir * e.speed, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX);
      MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 7, configuration.dexed[selected_instance_id].sound_intensity);
    }
    if (e.pressed) {
      selected_instance_id = !selected_instance_id;
      UI_update_instance_icons();
    }

    display_bar_int(PSTR("Voice Level"), configuration.dexed[selected_instance_id].sound_intensity, 1.0, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 3, false, false, false);
    MicroDexed[selected_instance_id]->setGain(midi_volume_transform(map(configuration.dexed[selected_instance_id].sound_intensity, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127)));
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
  }
}

// ----------------------------------------------------------------------------
// - / + / OK touch buttons for pages that are otherwise encoder only: a tap is
// the same as one step or a push of the right encoder
// ----------------------------------------------------------------------------
extern int numTouchPoints;
DMAMEM static bool step_buttons_armed;     // set by draw_step_buttons()

FLASHMEM static void touch_push_encoder_r()
{
  encoderDir[ENC_R].ButtonShort(true);
  LCDML.BT_enter();
}

#include "page_kit.h"

FLASHMEM static void draw_step_buttons(const char* ok, const char* ok_sub)
{
  step_buttons_armed = false;              // the touch that opened the page must end first
  TouchButton::drawButton(GRID.X[0], GRID.Y[4], "", "-", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[1], GRID.Y[4], "", "+", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[2], GRID.Y[4], ok, ok_sub, TouchButton::BUTTON_ACTIVE);
}

FLASHMEM static void clear_step_buttons()
{
  for (uint8_t i = 0; i < 3; i++)
    TouchButton::clearButton(GRID.X[i], GRID.Y[4], COLOR_BACKGROUND);
}

FLASHMEM static void handle_step_buttons()
{
  const bool minus = TouchButton::isPressed(GRID.X[0], GRID.Y[4]);
  const bool plus = TouchButton::isPressed(GRID.X[1], GRID.Y[4]);
  const bool ok = TouchButton::isPressed(GRID.X[2], GRID.Y[4]);
  if (numTouchPoints == 0) step_buttons_armed = true;
  if (!step_buttons_armed) return;
  if (minus) {
    encoderDir[ENC_R].Up(true);
    LCDML.BT_up();
  }
  else if (plus) {
    encoderDir[ENC_R].Down(true);
    LCDML.BT_down();
  }
  else if (ok) touch_push_encoder_r();
}

#ifdef ESP_DISPLAY
// Static timer to throttle redraws
elapsedMillis sampleChangeTimer = 0;
uint8_t lastESPSample = 0xFF;   // track last drawn sample
#endif

FLASHMEM void drawDrumsSampleWave(bool fullRedraw) {
#if defined(COMPILE_FOR_PSRAM) || defined(COMPILE_FOR_PROGMEM)

#ifdef ESP_DISPLAY
  if (sampleChangeTimer < 150)
    return;
#endif

  static uint16_t lastFromX = 0;
  static uint16_t lastToX = 0;
  const drum_config_t& slot = drum_config[activeSample];
  static constexpr uint16_t plotX = 120;
  static constexpr uint16_t plotY = 19 + 8;
  static constexpr uint16_t plotW = 200;
  static constexpr uint16_t plotH = 63 + 8;

  if (isCustomSample(activeSample)) {
    const CustomSample& s = customSamples[activeSample - NUM_STATIC_PITCHED_SAMPLES];
    const float from = s.start / float(1000);
    const float to = s.end / float(1000);
    const uint16_t fromX = plotX + floor(from * plotW);
    const uint16_t toX = plotX + ceil(to * plotW);

    if (fullRedraw) {

      drawSampleWaveform(plotX, plotY - 1, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, plotX, fromX, GREY2, GREY4);
      drawSampleWaveform(plotX, plotY - 1, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, fromX, toX, DX_DARKCYAN, GREY4);
      drawSampleWaveform(plotX, plotY - 1, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, toX, plotX + plotW, GREY2, GREY4);
      lastFromX = fromX;
      lastToX = toX;
    }
    else {
      // from changed
      if (lastFromX != fromX) {
        if (lastFromX < fromX) {
          DBG_LOG(printf("FROM >>: draw from %i to %i\n", lastFromX, fromX));
          drawSampleWaveform(plotX, plotY, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, lastFromX, fromX, GREY2, GREY4);
        }
        else {
          DBG_LOG(printf("FROM <<: draw from %i to %i\n", fromX, lastFromX));
          drawSampleWaveform(plotX, plotY, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, fromX, lastFromX);
        }
        lastFromX = fromX;
      }

      // to changed
      if (lastToX != toX) {
        checkWebRemote();
        if (lastToX < toX) {
          DBG_LOG(printf("UPTO >>: draw from %i to %i\n", lastToX, toX));
          drawSampleWaveform(plotX, plotY, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, lastToX, toX);
        }
        else {
          DBG_LOG(printf("UPTO <<: draw from %i to %i\n", toX, lastToX));
          drawSampleWaveform(plotX, plotY, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, toX, lastToX, GREY2, GREY4);
        }
        lastToX = toX;
      }
    }
  }
  else {
    drawSampleWaveform(plotX, plotY, plotW, plotH, (int16_t*)slot.drum_data, slot.len, slot.numChannels, plotX, plotX + plotW);
  }
#endif
}

FLASHMEM void handleCustomSliceEditor(bool isCustom, bool refreshTitle) {
  if (refreshTitle) {
    setCursor_textGrid_small(20, 10);

    if (isCustom) {
      display.setTextColor(RED);
      display.print(F("CUSTOM SAMPLE"));
    }
    else {
      print_empty_spaces(13, 1);
    }
  }
  if (isCustom == false) {
    switch (generic_temp_select_menu) {
    case 16: // FROM
      generic_temp_select_menu = 19;
      ui.draw_editors(false);
      break;
    case 17: // UPTO
    case 18: // TYPE
      generic_temp_select_menu = 15;
      ui.draw_editors(false);
      break;
    }
  }
}

FLASHMEM void sampleStartEndRenderer(Editor* param, bool refresh) {
  const bool isCustom = isCustomSample(activeSample);

  DBG_LOG(printf("sampleStartEndRenderer, refresh %i\n", refresh));
  const bool sampleTypeChanged = lastWasCustomSample != isCustom;
  handleCustomSliceEditor(isCustom, sampleTypeChanged);

  if (isCustom) {
    setCursor_textGrid_small(param->x + 10, param->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(param->name);
    print_small_scaled_bar(param->x, param->y, param->get(), param->limit_min, param->limit_max, param->select_id, 1, NULL);
  }
  else if (sampleTypeChanged) {
    setCursor_textGrid_small(param->x, param->y);
    print_empty_spaces(10 + strlen(param->name), true);
  }
}

// get and set dexed configuration to our dexed configuration structure
FLASHMEM int16_t dexed_current_instance_getter(Editor* editor)
{
  // the controller parameter may be from either instance, which may be
  // switched at any time. So recompute the value pointer in respect of the instance!
  uint8_t* ptr = (uint8_t*)((char*)editor->value - (char*)&configuration.dexed[0] + (char*)&configuration.dexed[selected_instance_id]);
  return *ptr;
}
FLASHMEM void dexed_current_instance_setter(Editor* editor, int16_t value)
{
  // the controller parameter may be from either instance, which may be
  // switched at any time. So recompute the value pointer in respect of the instance!
  uint8_t* ptr = (uint8_t*)((char*)editor->value - (char*)&configuration.dexed[0] + (char*)&configuration.dexed[selected_instance_id]);
  *ptr = (uint8_t)value;
}

// prepare rendering for an editor field providing multiple options to select between
FLASHMEM void prepare_multi_options(Editor* editor, bool refresh)
{
  display.setTextSize(1);
  if (!refresh)
  {
    setCursor_textGrid_small(editor->x + 10, editor->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(editor->name);
  }

  setModeColor(editor->select_id);
  setCursor_textGrid_small(editor->x, editor->y);
  ui.setCursor(editor->x, editor->y);
}

// set portamento setup to dexed engine and send SysEx for it.
FLASHMEM void dexed_portamento_setter(Editor* editor, int16_t value)
{
  dexed_current_instance_setter(editor, value);
  dexed_t& dexed = configuration.dexed[selected_instance_id];
  MicroDexed[selected_instance_id]->setPortamento(dexed.portamento_mode, dexed.portamento_glissando, dexed.portamento_time);
  send_sysex_param(dexed.midi_channel, 67, dexed.portamento_mode, 2);
  send_sysex_param(dexed.midi_channel, 68, dexed.portamento_glissando, 2);
  send_sysex_param(dexed.midi_channel, 69, dexed.portamento_time, 2);
};

// display the voice name for the currently selected instance
// used by mutliple UI pages.
FLASHMEM void dexed_voice_name_renderer(Editor* param, bool refresh)
{
  draw_instance_editor(param, refresh);
  display.setTextSize(2);
  show(1, 1, 10, g_voice_name[selected_instance_id]);
}

FLASHMEM int16_t fx_current_instance_getter(struct Editor* editor)
{
  // the parameter may be from either instance, which may be
  // switched at any time. So recompute the value pointer in respect of the instance!
  uint8_t* ptr = &((uint8_t*)editor->value)[selected_instance_id];
  return *ptr;
}

FLASHMEM void fx_current_instance_setter(struct Editor* editor, int16_t value)
{
  // the parameter may be from either instance, which may be
  // switched at any time. So recompute the value pointer in respect of the instance!
  uint8_t* ptr = &((uint8_t*)editor->value)[selected_instance_id];
  *ptr = (uint8_t)value;
}

FLASHMEM void UI_func_dexed_audio(uint8_t param)
{

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    ui.reset();
    ui.setCursor(1, 1);
    addInstanceEditor(&dexed_voice_name_renderer);

    ui.setCursor(1, 4);
    ui.printLn(PSTR("DEXED AUDIO SETUP"));
    ui.printLn("");
    ui.addEditor(PSTR("VOLUME"), SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, &configuration.dexed[0].sound_intensity,
      &dexed_current_instance_getter, [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value);
        MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 7, value);
        MicroDexed[selected_instance_id]->setGain(midi_volume_transform(map(value, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127))); });

    // pan: custom getter and setter to center pan around 0 for a nice pan bar
    const int16_t pan_center = (PANORAMA_MAX + PANORAMA_MIN) / 2;
    ui.addEditor(
      PSTR("PAN"), (int16_t)(PANORAMA_MIN - pan_center), (int16_t)(PANORAMA_MAX - pan_center), &configuration.dexed[0].pan,
      [](Editor* editor) -> int16_t
      {
        return dexed_current_instance_getter(editor) - pan_center; // center around 0
      },
      [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value + pan_center);
        MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 10, map(value + pan_center, PANORAMA_MIN, PANORAMA_MAX, 0, 127));
        if (configuration.sys.mono == 0)
        {
          dexed_mono2stereo[selected_instance_id]->panorama(mapfloat(value + pan_center, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
        }
      });

    ui.printLn("");
    ui.printLn(PSTR("CHORUS"), RED);
    ui.printLn("");
    ui.addEditor(PSTR("FREQUENCY"), CHORUS_FREQUENCY_MIN, CHORUS_FREQUENCY_MAX, &configuration.fx.chorus_frequency[0],
      &fx_current_instance_getter, [](Editor* editor, int16_t value)
      {
        fx_current_instance_setter(editor, value);
        chorus_modulator[selected_instance_id]->frequency(value / 20.0); });
    ui.addEditor(PSTR("WAVEFORM"), CHORUS_WAVEFORM_MIN, CHORUS_WAVEFORM_MAX, &configuration.fx.chorus_waveform[0],
      &fx_current_instance_getter, [](Editor* editor, int16_t value)
      {
        fx_current_instance_setter(editor, value);
        chorus_modulator[selected_instance_id]->begin(value == 1 ? WAVEFORM_SINE : WAVEFORM_TRIANGLE); },
      [](Editor* editor, bool refresh)
      {
        prepare_multi_options(editor, refresh);
        if (!editor->get())
          display.print(F("[TRIANGLE]"));
        else
          display.print(F("[SINE    ]"));
        //         ui.print(editor->get() ? "[SINE    ]" : "[TRIANGLE]");  //not working correctly
      });
    ui.addEditor(PSTR("DEPTH"), CHORUS_DEPTH_MIN, CHORUS_DEPTH_MAX, &configuration.fx.chorus_depth[0],
      &fx_current_instance_getter, [](Editor* editor, int16_t value)
      {
        fx_current_instance_setter(editor, value);
        chorus_modulator[selected_instance_id]->amplitude(value / 100.0); });
    ui.addEditor(PSTR("LEVEL"), CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, &configuration.fx.chorus_level[0],
      &fx_current_instance_getter, [](Editor* editor, int16_t value)
      {
        fx_current_instance_setter(editor, value);
        MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 93, value);
        dexed_chorus_mixer_r[selected_instance_id].gain(1, mapfloat(configuration.fx.chorus_level[selected_instance_id], CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, 0.0, 0.5));
        dexed_chorus_mixer_l[selected_instance_id].gain(1, mapfloat(configuration.fx.chorus_level[selected_instance_id], CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, 0.0, 0.5));
      });
    ui.printLn("");
    ui.printLn(PSTR("EFFECTS"), RED);
    ui.printLn("");
    ui.addEditor(PSTR("DELAY SEND"), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, &configuration.fx.delay_level1[0],
      &fx_current_instance_getter, [](Editor* editor, int16_t value)
      {
        fx_current_instance_setter(editor, value);
        set_dexed_delay_level(0, selected_instance_id, value);
      });
    ui.addEditor(PSTR("REVERB SEND"), REVERB_SEND_MIN, REVERB_SEND_MAX, &configuration.fx.reverb_send[0],
      &fx_current_instance_getter, [](Editor* editor, int16_t value)
      {
        fx_current_instance_setter(editor, value);
        MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 91, value);
        reverb_mixer_l.gain(selected_instance_id, volume_transform(mapfloat(value, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
        reverb_mixer_r.gain(selected_instance_id, volume_transform(mapfloat(value, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT))); });
    ui.addEditor(PSTR("DELAY TO REVERB"), REVERB_SEND_MIN, REVERB_SEND_MAX, &configuration.fx.delay_to_reverb[0],
      &fx_current_instance_getter, &fx_current_instance_setter);

  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    ui.clear();
  }
}

FLASHMEM void note_name_renderer(struct Editor* editor, bool refresh)
{
  prepare_multi_options(editor, refresh);
  char note_name[4];
  getNoteName(note_name, editor->get());
  display.print("[");
  display.print(note_name);
  display.print("]");
}

// UI page to allow editing of all global dexed parameters
// this somehow resebles the "Function" edit plane on an DX7 instrument.
//
FLASHMEM void UI_func_dexed_setup(uint8_t param)
{

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    ui.reset();
    ui.setCursor(1, 1);
    // allow switching the currently displayed instance
    addInstanceEditor(&dexed_voice_name_renderer);

    ui.setCursor(1, 4);
    ui.printLn(PSTR("DEXED INSTANCE SETUP"));
    ui.printLn("");

    ui.printLn(PSTR("MIDI"));
    ui.printLn("");
    ui.addEditor(PSTR("MIDI CHANNEL"), MIDI_CHANNEL_MIN, MIDI_CHANNEL_MAX + 1, &configuration.dexed[0].midi_channel, &dexed_current_instance_getter, dexed_current_instance_setter);
    ui.addEditor(PSTR("LOWEST NOTE"), INSTANCE_LOWEST_NOTE_MIN, INSTANCE_LOWEST_NOTE_MAX, &configuration.dexed[0].lowest_note,
      &dexed_current_instance_getter, &dexed_current_instance_setter, &note_name_renderer);
    ui.addEditor(PSTR("HIGHEST NOTE"), INSTANCE_HIGHEST_NOTE_MIN, INSTANCE_HIGHEST_NOTE_MAX, &configuration.dexed[0].highest_note,
      &dexed_current_instance_getter, &dexed_current_instance_setter, &note_name_renderer);
    ui.printLn("");

    ui.printLn(PSTR("POLYPHONY"));
    ui.printLn("");
    ui.addEditor(
      PSTR("POLY/MONO"), MONOPOLY_MIN, MONOPOLY_MAX, &configuration.dexed[0].monopoly,
      &dexed_current_instance_getter, [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value);

        MicroDexed[selected_instance_id]->setMonoMode(value);
      },
      [](struct Editor* editor, bool refresh)
      {
        prepare_multi_options(editor, refresh);
        if (editor->get())
          display.print(F("[MONO]"));
        else
          display.print(F("[POLY]"));

      });
    ui.addEditor(PSTR("POLYPHONY"), POLYPHONY_MIN, POLYPHONY_MAX, &configuration.dexed[0].polyphony,
      &dexed_current_instance_getter, [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value);
        MicroDexed[selected_instance_id]->setMaxNotes(value); });
    //ui.printLn("");
    ui.setCursor(27, 4);
    ui.printLn(PSTR("TUNING"));
    ui.printLn("");
    ui.addEditor(PSTR("TRANSPOSE"), TRANSPOSE_MIN, TRANSPOSE_MAX, &configuration.dexed[0].transpose,
      &dexed_current_instance_getter, [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value);
        MicroDexed[selected_instance_id]->setTranspose(value);
        MicroDexed[selected_instance_id]->notesOff();
        send_sysex_param(configuration.dexed[selected_instance_id].midi_channel, 144, value, 0); });
    ui.addEditor(PSTR("FINE TUNE"), TUNE_MIN, TUNE_MAX, &configuration.dexed[0].tune,
      &dexed_current_instance_getter, [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value);
        MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 94, value); });
    ui.printLn("");

    ui.printLn(PSTR("PORTAMENTO"), RED);
    ui.printLn("");
    ui.addEditor(PSTR("MODE"), PORTAMENTO_MODE_MIN, PORTAMENTO_MODE_MAX, &configuration.dexed[0].portamento_mode,
      &dexed_current_instance_getter, &dexed_portamento_setter, [](struct Editor* editor, bool refresh)
      {
        prepare_multi_options(editor, refresh);
        uint8_t mode = editor->get();
        uint8_t monopoly = configuration.dexed[selected_instance_id].monopoly;
        if (!mode && monopoly) display.print(PSTR("[RETAIN]"));
        if (!mode && !monopoly) display.print(PSTR("[FINGER]"));
        if (mode && monopoly) display.print(PSTR("[FOLLOW]"));
        if (mode && !monopoly) display.print(PSTR("[FULL  ]")); });
    ui.addEditor(PSTR("GLISSANDO"), PORTAMENTO_GLISSANDO_MIN, PORTAMENTO_GLISSANDO_MAX, &configuration.dexed[0].portamento_glissando,
      &dexed_current_instance_getter, &dexed_portamento_setter);
    ui.addEditor(PSTR("TIME"), PORTAMENTO_TIME_MIN, PORTAMENTO_TIME_MAX, &configuration.dexed[0].portamento_time,
      &dexed_current_instance_getter, &dexed_portamento_setter);
    ui.printLn("");

    ui.printLn(PSTR("INTERNALS"), RED);
    ui.printLn("");
    ui.addEditor(
      PSTR("NOTE REFRESH"), NOTE_REFRESH_MIN, NOTE_REFRESH_MAX, &configuration.dexed[0].note_refresh,
      &dexed_current_instance_getter, [](Editor* editor, int16_t value)
      {
        dexed_current_instance_setter(editor, value);
        MicroDexed[selected_instance_id]->setNoteRefreshMode(value); },
      [](struct Editor* editor, bool refresh)
      {
        prepare_multi_options(editor, refresh);
        if (!editor->get())
          display.print(F("[NORMAL ]"));
        else
          display.print(F("[RETRIG.]"));
      });
    ui.addEditor(PSTR("VELOCITY LEVEL"), VELOCITY_LEVEL_MIN, VELOCITY_LEVEL_MAX, &configuration.dexed[0].velocity_level,
      &dexed_current_instance_getter, &dexed_current_instance_setter);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    ui.clear();
  }
}

FLASHMEM void UI_handle_OP(uint8_t param)
{
  static uint8_t op_selected;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    clear_bottom_half_screen_without_backbutton();
    encoderDir[ENC_R].reset();
    helptext_r(F("LONG PUSH - CHANGE INSTANCE"));
    display.setCursor(CHAR_width_small * 22, 6);
    display.setTextSize(1);
    display.print(F("DEXED"));
    UI_update_instance_icons();
    display.setTextSize(2);
    setCursor_textGrid(1, 1);
    display.print(F("OP Enable"));
    for (uint8_t i = 0; i < 6; i++)
    {
      display.setTextColor(GREY2);
      setCursor_textGrid(i * 2 + 1, 3);
      display.print(i + 1);
    }
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      op_selected = constrain(op_selected + e.dir, 0, 5);
    }

    if (e.longPressed) {
      if (selected_instance_id < NUM_DEXED - 1) {
        selected_instance_id++;
      }
      else {
        selected_instance_id = 0;
      }
      UI_update_instance_icons();
    }

    if (e.pressed) {
      if (bitRead(configuration.dexed[selected_instance_id].op_enabled, op_selected)) {
        bitClear(configuration.dexed[selected_instance_id].op_enabled, op_selected);
      }
      else {
        bitSet(configuration.dexed[selected_instance_id].op_enabled, op_selected);
      }
    }
    for (uint8_t i = 0; i < 6; i++)
    {
      if (i == op_selected) {
        display.setTextColor(COLOR_SYSTEXT, DARKGREEN);
      }
      else {
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      }

      setCursor_textGrid(i * 2 + 1, 4);

      if (bitRead(configuration.dexed[selected_instance_id].op_enabled, i)) {
        display.print("1");
      }
      else {
        display.print("0");
      }
    }

    UI_update_instance_icons();
    MicroDexed[selected_instance_id]->setOPAll(configuration.dexed[selected_instance_id].op_enabled);
    MicroDexed[selected_instance_id]->doRefreshVoice();
    send_sysex_param(configuration.dexed[selected_instance_id].midi_channel, 155, configuration.dexed[selected_instance_id].op_enabled, 0);
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}


// FLASHMEM void pattern_preview_in_probability_editor(uint8_t line, uint8_t patternno)
// {
//   display.setTextSize(1);
//   seq.active_pattern = patternno;
//   display.setTextColor(COLOR_SYSTEXT, COLOR_CHORDS);
//   if (patternno == 99)
//   {
//     display.print(F("EMPTY "));
//   }
//   display.setTextColor(GREY1, GREY4);
//   display.print("[");
//   for (uint8_t i = 0; i < 16; i++)
//   {
//     if (seq.vel[patternno][i] > 209)
//       display.setTextColor(COLOR_PITCHSMP, GREY4);
//     else
//     {
//       if (seq.content_type[patternno] == 0) // Drumpattern
//         display.setTextColor(COLOR_DRUMS, GREY4);
//       else if (seq.content_type[patternno] == 1) // Instrument Pattern
//         display.setTextColor(COLOR_INSTR, GREY4);
//       else if (seq.content_type[patternno] == 2 || seq.content_type[patternno] == 3) //  chord or arp pattern
//         display.setTextColor(COLOR_CHORDS, GREY4);
//     }
//     if (patternno == 99)
//       display.print(F(" "));
//     else
//       display.print(seq_find_shortname(i)[0]);
//   }
//   display.setTextColor(GREY1, GREY4);
//   display.print("]");
// }






FLASHMEM static void as_draw_activity(int16_t x, int16_t y, int16_t w, int16_t h,
  int8_t level, int8_t max_level, uint16_t color)
{
  checkWebRemote();
  display.fillRect(x, y, w, h, COLOR_BACKGROUND);

  if (level > 0 && max_level > 0) {
    int16_t bar_h = (int16_t)(((int32_t)h * level) / max_level);
    if (bar_h < 1) bar_h = 1;
    if (bar_h > h) bar_h = h;
    // Bar grows upward from the bottom of the rect.
    display.fillRect(x, y + (h - bar_h), w, bar_h, color);
  }
  display.console = false;
}

/* Pan renderer for TRIO / ANALOG (and any other engine that stores pan as
 * PANORAMA_MIN..PANORAMA_MAX). Shows the Lnn / Cnn / Rnn text and the
 * centered marker bar, matching the Dexed voice select page. */
FLASHMEM static void synth_pan_renderer(Editor* e, bool refresh)
{
  display.setTextSize(1);
  if (!refresh) {
    setCursor_textGrid_small(e->x + 10, e->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(e->name);
  }
  print_small_panbar(e->x, e->y, (uint8_t)e->get(), e->select_id);
}

// MIDI channel renderer
// just a "small bar" but showing "OMN" for zero value and "OFF" for (virtual) channel 17
FLASHMEM void midi_channel_renderer(Editor* editor, bool refresh)
{
  display.setTextSize(1);
  if (!refresh)
  {
    setCursor_textGrid_small(editor->x + 10, editor->y);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(editor->name);
  }
  if (editor->get() == MIDI_CHANNEL_OFF)
    print_small_scaled_bar(editor->x, editor->y, editor->get(), 0, 17, editor->select_id, 1, (const char*)F("OFF"));
  else
    print_small_scaled_bar(editor->x, editor->y, editor->get(), 0, 17, editor->select_id, 1, (const char*)F("OMN"));
}

/* ============================================================================
 * Analog Synths page — helpers + main function
 * (TRIO + ANALOG, 3 columns each, presets with "PRESET: <name>" label)
 * ==========================================================================*/

 /* Draw an amplitude envelope (attack, decay, sustain, release) as a
  * single continuous curve inside the rectangle (x0, y0, w, h).
  * The surrounding border rectangle provides the visual floor — this
  * function does NOT draw its own baseline. */
FLASHMEM static void as_draw_adsr(int16_t x0, int16_t y0, int16_t w, int16_t h,
  uint8_t a, uint8_t d, uint8_t s, uint8_t r,
  uint16_t color)
{
  checkWebRemote();
  display.fillRect(x0, y0, w, h, COLOR_BACKGROUND);

  int16_t ybot = y0 + h - 1;
  int16_t ytop = y0;
  int16_t sus_lvl = ybot - (int32_t)(h - 1) * s / 127;
  if (sus_lvl < ytop) sus_lvl = ytop;

  int16_t total = (int16_t)a + (int16_t)d + (int16_t)r;
  int16_t time_w = w - 8;                         /* ≥8 px kept for sustain */
  if (total <= 0) total = 1;

  int16_t wa = (int32_t)time_w * a / total;
  int16_t wd = (int32_t)time_w * d / total;
  int16_t wr = (int32_t)time_w * r / total;
  int16_t ws = w - wa - wd - wr;

  int16_t x1 = x0 + wa;
  int16_t x2 = x1 + wd;
  int16_t x3 = x2 + ws;
  int16_t x4 = x3 + wr;

  display.drawLine(x0, ybot, x1, ytop, color);            /* attack   */
  display.drawLine(x1, ytop, x2, sus_lvl, color);         /* decay    */
  display.drawLine(x2, sus_lvl, x3, sus_lvl, color);      /* sustain  */
  display.drawLine(x3, sus_lvl, x4, ybot, color);         /* release  */
}






/* ============================================================================
*  Analog Synths page - state (RAM-lean)
* ==========================================================================*/

// Engine-facing activity state, one per instance (set from the note-on code)
int8_t  as_trio_act[NUM_TRIO_INST] = { 0 };
int8_t  as_analog_act[NUM_ANALOG_INST] = { 0 };
volatile uint8_t as_trio_noteon_pulse[NUM_TRIO_INST] = { 0 };
volatile uint8_t as_analog_noteon_pulse[NUM_ANALOG_INST] = { 0 };

// The instance the page shows: ANALOG 1 + TRIO 1, or ANALOG 2 + TRIO 2.
// A long press of ENC_R switches (as on the MicroSynth page).
uint8_t as_inst = 0;

// Complete page state in ONE byte
enum : uint8_t {
  AS_KB_OPEN = 0x01,   // on-screen keyboard visible
  AS_VIEW_TRIO = 0x02,   // keyboard open: upper half shows TRIO (else ANALOG)
  AS_DIRTY_AN = 0x04,   // ANALOG envelope graph needs redraw
  AS_DIRTY_TRI = 0x08    // TRIO envelope graph needs redraw
};
static uint8_t as_state = AS_DIRTY_AN | AS_DIRTY_TRI;

// Preset indices per instance (editor value pointers, must stay in RAM)
static uint8_t as_analog_preset_idx[NUM_ANALOG_INST] = { 0 };
static uint8_t as_trio_preset_idx[NUM_TRIO_INST] = { 0 };

// Layout - enums take no storage
enum {
  AS_ANALOG_TOP = 1,     // header row of the upper synth
  AS_TRIO_TOP = 12,    // header row of TRIO in the dual view
  AS_TRIO_TOP_KB = 2,  // header row of TRIO alone (keyboard open): one row lower than
                       // ANALOG so column 2 clears the V.KEYB button (params rows 4..11)
  AS_ENV_X = 210,
  AS_ENV_W = 104,
  AS_ENV_H = 17,        // keeps a gap above parameter row top+2
  AS_ENV_Y_UPPER = 7,
  AS_ENV_Y_LOWER = 117,
  AS_ACT_X = 202,
  AS_ACT_W = 5,
  AS_UPPER_ROWS = 12     // text rows 0..11 = upper half while keyboard is open
};

// Editor names + format in flash, shared by ANALOG and TRIO
static const char AS_S_WAVE[]    PROGMEM = "WAVE";
static const char AS_S_DTN[]     PROGMEM = "DTN";
static const char AS_S_MIX[]     PROGMEM = "MIX";
static const char AS_S_NOIS[]    PROGMEM = "NOIS";
static const char AS_S_ENVPW[]   PROGMEM = "ENV>PW";
static const char AS_S_ENVCUT[]  PROGMEM = "ENV>CUT";
static const char AS_S_VELVOL[]  PROGMEM = "VEL>VOL";
static const char AS_S_VELCUT[]  PROGMEM = "VEL>CUT";
static const char AS_S_CUT[]     PROGMEM = "CUT";
static const char AS_S_RES[]     PROGMEM = "RES";
static const char AS_S_DRV[]     PROGMEM = "DRV";
static const char AS_S_KTR[]     PROGMEM = "KTR";
static const char AS_S_ATK[]     PROGMEM = "ATK";
static const char AS_S_DEC[]     PROGMEM = "DEC";
static const char AS_S_SUS[]     PROGMEM = "SUS";
static const char AS_S_REL[]     PROGMEM = "REL";
static const char AS_S_TRANSP[]  PROGMEM = "TRANSP";
static const char AS_S_LEVEL[]   PROGMEM = "LEVEL";
static const char AS_S_REV[]     PROGMEM = "REV";
static const char AS_S_DLY1[]    PROGMEM = "DLY1";
static const char AS_S_DLY2[]    PROGMEM = "DLY2";
static const char AS_S_PAN[]     PROGMEM = "PAN";
static const char AS_S_CHANNEL[] PROGMEM = "CHANNEL";
static const char AS_S_INT2[]    PROGMEM = "INT2";
static const char AS_S_INT3[]    PROGMEM = "INT3";
static const char AS_S_PW[]      PROGMEM = "PW";
static const char AS_S_MODE[]    PROGMEM = "MODE";
static const char AS_S_EMPTY[]   PROGMEM = "";
static const char AS_S_PRESETFMT[] PROGMEM = "%-11.11s";   // (11: the V.KEYB button follows)

FLASHMEM static bool    as_is_open() { return as_state & AS_KB_OPEN; }
FLASHMEM static bool    as_view_trio() { return as_state & AS_VIEW_TRIO; }
FLASHMEM static bool    as_analog_visible() { return !as_is_open() || !as_view_trio(); }
FLASHMEM static bool    as_trio_visible() { return !as_is_open() || as_view_trio(); }
FLASHMEM static int16_t as_trio_env_y() { return as_is_open() ? AS_ENV_Y_UPPER : AS_ENV_Y_LOWER; }

/* In the dual view the ANALOG editors come first, so the first TRIO editor
 * index equals the number of ANALOG editors. ANALOG and TRIO no longer have
 * the same count (TRIO has an extra KTR), so this is recorded when the
 * ANALOG editors are built. 24 = preset + 23 params (fallback before the
 * first build). */
static uint8_t as_analog_editor_count = 24;
FLASHMEM static uint8_t as_editors_per_synth()
{
  return as_analog_editor_count;
}

// for the touch handler in touch.cpp
FLASHMEM bool analog_synths_kb_open() { return as_is_open(); }

/* --- Setter helpers: write the value THEN push it to the engine --------- */
FLASHMEM static void as_analog_u8_set(Editor* e, int16_t v)
{
  *((uint8_t*)e->value) = (uint8_t)v;
  analog_update_instance(as_inst);
  as_state |= AS_DIRTY_AN;
}
FLASHMEM static void as_trio_u8_set(Editor* e, int16_t v)
{
  *((uint8_t*)e->value) = (uint8_t)v;
  trio_update_instance(as_inst);
  as_state |= AS_DIRTY_TRI;
}
FLASHMEM static int16_t as_trio_i8_get(Editor* e)
{
  return *((int8_t*)e->value);
}
FLASHMEM static void as_trio_i8_set(Editor* e, int16_t v)
{
  *((int8_t*)e->value) = (int8_t)v;
  trio_update_instance(as_inst);
}

/* Transpose is read from the struct at every note-on inside handleNoteOn(),
 * so no engine refresh is required when it changes. */
FLASHMEM static int16_t as_transpose_i8_get(Editor* e) { return *((int8_t*)e->value); }
FLASHMEM static void    as_transpose_i8_set(Editor* e, int16_t v) { *((int8_t*)e->value) = (int8_t)v; }

/* --- Preset loaders --------------------------------------------------- */
FLASHMEM void as_apply_analog_preset(uint8_t inst, uint8_t idx)
{
  if (idx >= ANALOG_NPRESETS || inst >= NUM_ANALOG_INST) return;
  const preset_t* pr = &ANALOG_PRESETS[idx];
  analog_t& o = analog_osc[inst];
  o.wave = (uint8_t)constrain((int)pr->e[0], 0, 4);
  o.dtn = (uint8_t)constrain((int)pr->e[1], 0, 127);
  o.mix = (uint8_t)constrain((int)pr->e[2], 0, 127);
  o.nois = (uint8_t)constrain((int)pr->e[3], 0, 127);
  o.cut = (uint8_t)constrain((int)pr->e[4], 0, 127);
  o.res = (uint8_t)constrain((int)pr->e[5], 0, 127);
  o.drv = (uint8_t)constrain((int)pr->e[6], 0, 127);
  o.ktr = (uint8_t)constrain((int)pr->e[7], 0, 127);
  o.env_attack = (uint8_t)constrain((int)pr->env[0], 0, 127);
  o.env_decay = (uint8_t)constrain((int)pr->env[1], 0, 127);
  o.env_sustain = (uint8_t)constrain((int)pr->env[2], 0, 127);
  o.env_release = (uint8_t)constrain((int)pr->env[3], 0, 127);
  o.env_to_cut = (uint8_t)constrain((int)pr->fenv, 0, 127);
  o.env_to_pw = (uint8_t)constrain((int)pr->fenv / 2, 0, 127);
  o.delay_send_1 = (uint8_t)constrain((int)pr->fx[2], 0, 100);
  o.delay_send_2 = (uint8_t)constrain((int)pr->fx[2], 0, 100);
  o.rev_send = (uint8_t)constrain((int)pr->fx[3], 0, 100);
  strncpy(o.name, pr->name, FILENAME_MAX_LEN - 1);
  o.name[FILENAME_MAX_LEN - 1] = '\0';
  analog_update_instance(inst);
  as_state |= AS_DIRTY_AN;
}

FLASHMEM void as_apply_trio_preset(uint8_t inst, uint8_t idx)
{
  if (idx >= TRIO_NPRESETS || inst >= NUM_TRIO_INST) return;
  const preset_t* pr = &TRIO_PRESETS[idx];
  trio_t& o = trio_osc[inst];
  o.wave = (uint8_t)constrain((int)pr->e[0], 0, 15);
  o.int2 = (int8_t)constrain((int)pr->e[1], -24, 24);
  o.int3 = (int8_t)constrain((int)pr->e[2], -24, 24);
  o.dtn = (uint8_t)constrain((int)pr->e[3], 0, 50);
  o.mode = (uint8_t)constrain((int)pr->e[4], 0, 3);
  o.cut = (uint8_t)constrain((int)pr->e[5], 0, 127);
  o.res = (uint8_t)constrain((int)pr->e[6], 0, 127);
  o.pw = (uint8_t)constrain((int)pr->e[7], 0, 127);
  o.env_attack = (uint8_t)constrain((int)pr->env[0], 0, 127);
  o.env_decay = (uint8_t)constrain((int)pr->env[1], 0, 127);
  o.env_sustain = (uint8_t)constrain((int)pr->env[2], 0, 127);
  o.env_release = (uint8_t)constrain((int)pr->env[3], 0, 127);
  o.env_to_cut = (uint8_t)constrain((int)pr->fenv, 0, 127);
  o.env_to_pw = 0;
  o.delay_send_1 = (uint8_t)constrain((int)pr->fx[2], 0, 100);
  o.delay_send_2 = (uint8_t)constrain((int)pr->fx[2], 0, 100);
  o.rev_send = (uint8_t)constrain((int)pr->fx[3], 0, 100);
  strncpy(o.name, pr->name, FILENAME_MAX_LEN - 1);
  o.name[FILENAME_MAX_LEN - 1] = '\0';
  trio_update_instance(inst);
  as_state |= AS_DIRTY_TRI;
}

/* --- Editor callbacks (named FLASHMEM functions instead of lambdas) ---- */
FLASHMEM static void as_print_preset(Editor* e, const char* name)
{
  display.setTextSize(1);
  setModeColor(e->select_id);
  setCursor_textGrid_small(e->x, e->y);
  ui.setCursor(e->x, e->y);
  char buf[24];
  snprintf(buf, sizeof buf, AS_S_PRESETFMT, name);
  display.print(buf);
}
FLASHMEM static void as_analog_preset_renderer(Editor* e, bool refresh)
{
  const uint8_t idx = *((uint8_t*)e->value);
  as_print_preset(e, idx < ANALOG_NPRESETS ? ANALOG_PRESETS[idx].name : AS_S_EMPTY);
}
FLASHMEM static void as_trio_preset_renderer(Editor* e, bool refresh)
{
  const uint8_t idx = *((uint8_t*)e->value);
  as_print_preset(e, idx < TRIO_NPRESETS ? TRIO_PRESETS[idx].name : AS_S_EMPTY);
}
FLASHMEM static void as_analog_preset_set(Editor* e, int16_t v)
{
  *((uint8_t*)e->value) = (uint8_t)v;
  as_apply_analog_preset(as_inst, (uint8_t)v);
  ui.draw_editors(true);
}
FLASHMEM static void as_trio_preset_set(Editor* e, int16_t v)
{
  *((uint8_t*)e->value) = (uint8_t)v;
  as_apply_trio_preset(as_inst, (uint8_t)v);
  ui.draw_editors(true);
}
FLASHMEM static void as_analog_wave_renderer(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.printf(PSTR("%-4s"), N_ANALOG_WAVE[e->get()]);
}
FLASHMEM static void as_trio_wave_renderer(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.printf(PSTR("%-5s"), N_TRIO_WAVE[e->get()]);
}
FLASHMEM static void as_trio_mode_renderer(Editor* e, bool refresh)
{
  prepare_multi_options(e, refresh);
  display.printf(PSTR("[%s]"), N_TRIO_MODE[e->get()]);
}

/* --- Drawing helpers --------------------------------------------------- */
FLASHMEM static void as_draw_env_graph(bool trio)
{
  const int16_t y = trio ? as_trio_env_y() : (int16_t)AS_ENV_Y_UPPER;

  if (trio)
    as_draw_adsr(AS_ENV_X, y, AS_ENV_W, AS_ENV_H,
      trio_osc[as_inst].env_attack, trio_osc[as_inst].env_decay,
      trio_osc[as_inst].env_sustain, trio_osc[as_inst].env_release, RED);
  else
    as_draw_adsr(AS_ENV_X, y, AS_ENV_W, AS_ENV_H,
      analog_osc[as_inst].env_attack, analog_osc[as_inst].env_decay,
      analog_osc[as_inst].env_sustain, analog_osc[as_inst].env_release, RED);

  checkWebRemote();
  display.drawRect(AS_ENV_X - 1, y - 1, AS_ENV_W + 2, AS_ENV_H + 2, GREY3);
  display.console = false;

  as_state &= trio ? (uint8_t)~AS_DIRTY_TRI : (uint8_t)~AS_DIRTY_AN;
}

FLASHMEM static void as_draw_kb_button()
{
  const uint16_t x = AS_KB_BTN_X;
  const uint16_t y = AS_KB_BTN_Y;
  const uint16_t stripColor = as_is_open() ? RED : GREY3;
  const uint16_t textColor = as_is_open() ? COLOR_SYSTEXT : GREY1;
  const uint8_t  stripH = 12;
  const uint8_t  keysH = AS_KB_BTN_H - stripH - 1;

  checkWebRemote();
  display.fillRect(x, y, AS_KB_BTN_W, stripH, stripColor);
  display.fillRect(x, y + stripH, AS_KB_BTN_W, AS_KB_BTN_H - stripH, COLOR_BACKGROUND);

  display.setTextSize(1);
  display.setTextColor(textColor, stripColor);
  display.setCursor(x + (AS_KB_BTN_W - 6 * CHAR_width_small) / 2, y + 2);
  display.print(as_is_open() ? F("CLOSE ") : F("V.KEYB"));

  for (uint8_t i = 0; i < 7; i++)
    display.fillRect(x + 2 + 7 * i, y + stripH + 1, 6, keysH, COLOR_SYSTEXT);
  for (uint8_t i = 0; i < 6; i++)
    if (i != 2)
      display.fillRect(x + 6 + 7 * i, y + stripH + 1, 5, keysH / 2, COLOR_BACKGROUND);

  display.console = false;
}

/* --- Instance selection, as on the DEXED pages -------------------------
 * The synth name is the selectable item (inverted when selected, white on
 * red while editing), followed by the instance icons of the DEXED pages:
 * 9x9 squares with the number, the active one white, the other grey.
 * Select the name with the right encoder, push, turn = the other instance
 * (or long press ENC_R anywhere on the page). The setter only asks for the
 * switch; the page loop does it after the input (it rebuilds the page,
 * which must not happen inside the editor's own call). */
static uint8_t as_inst_req = 0;          // the instance asked for (editor value)
static uint8_t as_help_inst = 0;         // help line shows "< > INSTANCE"
static const char AS_S_ANALOG[] PROGMEM = "ANALOG";
static const char AS_S_TRIO[] PROGMEM = "TRIO";

FLASHMEM static void as_inst_renderer(Editor* e, bool refresh)
{
  (void)refresh;
  const uint8_t cur = *((uint8_t*)e->value);
  const bool sel = e->select_id == generic_temp_select_menu;
  display.setTextSize(1);

  // the name (colours as "DEXED" on its pages; the page's red when not selected)
  if (sel && global_edit_state)  display.setTextColor(COLOR_SYSTEXT, RED);
  else if (sel)                  display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
  else                           display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(e->x, e->y);
  display.print(e->name);

  // the instance icons (as UI_update_instance_icons())
  setCursor_textGrid_small(e->x + strlen(e->name) + 1, e->y);
  const int16_t x0 = display.getCursorX(), y = display.getCursorY();
  for (uint8_t i = 0; i < NUM_ANALOG_INST; i++) {
    const int16_t x = x0 + i * CHAR_width;
    const uint16_t bg = (i == cur) ? COLOR_SYSTEXT : GREY2;
    checkWebRemote();
    display.fillRect(x, y - 1, 9, 9, bg);
    display.setCursor(x + 2, y);
    display.setTextColor(COLOR_BACKGROUND, bg);
    display.print(i + 1);
  }
  display.setTextColor(GREY1, COLOR_BACKGROUND);
}

FLASHMEM static void as_inst_set(Editor* e, int16_t v)
{
  *((uint8_t*)e->value) = (uint8_t)v;    // the page loop switches (as_check_inst_request)
}

// the synth name with its instance icons, at column 1 of the header row
FLASHMEM static void as_add_inst_editor(const char* name, uint8_t row)
{
  as_inst_req = as_inst;
  ui.setCursor(1, row);
  ui.addEditor(name, 0, NUM_ANALOG_INST - 1, &as_inst_req, NULL, &as_inst_set, &as_inst_renderer);
}

/* --- Editor builders ---------------------------------------------------
 * top     = header row: synth name at column 1, the instance marker "1 2"
 *           one space after it, the preset name one space after that
 * top+2.. = 3 columns x 8 rows of parameters (rows top+2 .. top+9)
 * Header and preset share one row so each synth gets 8 parameter rows
 * (ANALOG rows 3..10, TRIO rows 14..21; row 22 stays free as before). */
FLASHMEM static void as_build_analog_editors(uint8_t top)
{
  const uint8_t first = ui.editorCount();
  display.setTextSize(1);
  as_add_inst_editor(AS_S_ANALOG, top);   // "ANALOG" + instance icons 1 2

  ui.setCursor(12, top);    // after the icons
  ui.addEditor(AS_S_EMPTY, 0, ANALOG_NPRESETS - 1, &as_analog_preset_idx[as_inst],
    NULL, &as_analog_preset_set, &as_analog_preset_renderer);

  // column 1: oscillators + modulation amounts
  ui.setCursor(1, top + 2);
  ui.addEditor(AS_S_WAVE, 0, 4, &analog_osc[as_inst].wave, NULL, &as_analog_u8_set, &as_analog_wave_renderer);
  ui.addEditor(AS_S_DTN, 0, 127, &analog_osc[as_inst].dtn, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_MIX, 0, 127, &analog_osc[as_inst].mix, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_NOIS, 0, 127, &analog_osc[as_inst].nois, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_ENVPW, 0, 127, &analog_osc[as_inst].env_to_pw, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_ENVCUT, 0, 127, &analog_osc[as_inst].env_to_cut, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_VELCUT, 0, 100, &analog_osc[as_inst].vel_to_cut, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_KTR, 0, 127, &analog_osc[as_inst].ktr, NULL, &as_analog_u8_set);

  // column 2: filter + envelope, starts one row lower (rows top+3 .. top+9)
  // so the V.KEYB button above it stays clear
  ui.setCursor(19, top + 3);
  ui.addEditor(AS_S_CUT, 0, 127, &analog_osc[as_inst].cut, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_RES, 0, 127, &analog_osc[as_inst].res, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_DRV, 0, 127, &analog_osc[as_inst].drv, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_ATK, 0, 127, &analog_osc[as_inst].env_attack, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_DEC, 0, 127, &analog_osc[as_inst].env_decay, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_SUS, 0, 127, &analog_osc[as_inst].env_sustain, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_REL, 0, 127, &analog_osc[as_inst].env_release, NULL, &as_analog_u8_set);

  // column 3: level / routing
  ui.setCursor(35, top + 2);
  ui.addCustomEditor(AS_S_TRANSP, -24, 24, &analog_osc[as_inst].transpose,
    &as_transpose_i8_get, &as_transpose_i8_set, NULL);
  ui.addEditor(AS_S_LEVEL, 0, 100, &analog_osc[as_inst].sound_intensity, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_VELVOL, 0, 100, &analog_osc[as_inst].vel_to_amp, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_REV, 0, 100, &analog_osc[as_inst].rev_send, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_DLY1, 0, 100, &analog_osc[as_inst].delay_send_1, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_DLY2, 0, 100, &analog_osc[as_inst].delay_send_2, NULL, &as_analog_u8_set);
  ui.addEditor(AS_S_PAN, PANORAMA_MIN, PANORAMA_MAX, &analog_osc[as_inst].pan,
    NULL, &as_analog_u8_set, &synth_pan_renderer);
  ui.addEditor(AS_S_CHANNEL, MIDI_CHANNEL_MIN, MIDI_CHANNEL_MAX + 1,
    &analog_osc[as_inst].midi_channel, NULL, NULL, &midi_channel_renderer);

  as_analog_editor_count = ui.editorCount() - first;
}

FLASHMEM static void as_build_trio_editors(uint8_t top)
{
  display.setTextSize(1);
  as_add_inst_editor(AS_S_TRIO, top);     // "TRIO" + instance icons 1 2

  ui.setCursor(10, top);    // after the icons
  ui.addEditor(AS_S_EMPTY, 0, TRIO_NPRESETS - 1, &as_trio_preset_idx[as_inst],
    NULL, &as_trio_preset_set, &as_trio_preset_renderer);

  // column 1: oscillators + modulation amounts
  ui.setCursor(1, top + 2);
  ui.addEditor(AS_S_WAVE, 0, 15, &trio_osc[as_inst].wave, NULL, &as_trio_u8_set, &as_trio_wave_renderer);
  ui.addCustomEditor(AS_S_INT2, -24, 24, (void*)&trio_osc[as_inst].int2, &as_trio_i8_get, &as_trio_i8_set, NULL);
  ui.addCustomEditor(AS_S_INT3, -24, 24, (void*)&trio_osc[as_inst].int3, &as_trio_i8_get, &as_trio_i8_set, NULL);
  ui.addEditor(AS_S_DTN, 0, 50, &trio_osc[as_inst].dtn, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_PW, 0, 127, &trio_osc[as_inst].pw, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_ENVPW, 0, 127, &trio_osc[as_inst].env_to_pw, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_ENVCUT, 0, 127, &trio_osc[as_inst].env_to_cut, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_VELCUT, 0, 100, &trio_osc[as_inst].vel_to_cut, NULL, &as_trio_u8_set);

  // column 2: filter + envelope
  ui.setCursor(19, top + 2);
  ui.addEditor(AS_S_MODE, 0, 3, &trio_osc[as_inst].mode, NULL, &as_trio_u8_set, &as_trio_mode_renderer);
  ui.addEditor(AS_S_CUT, 0, 127, &trio_osc[as_inst].cut, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_RES, 0, 127, &trio_osc[as_inst].res, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_KTR, 0, 127, &trio_osc[as_inst].ktr, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_ATK, 0, 127, &trio_osc[as_inst].env_attack, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_DEC, 0, 127, &trio_osc[as_inst].env_decay, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_SUS, 0, 127, &trio_osc[as_inst].env_sustain, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_REL, 0, 127, &trio_osc[as_inst].env_release, NULL, &as_trio_u8_set);

  // column 3: level / routing
  ui.setCursor(35, top + 2);
  ui.addCustomEditor(AS_S_TRANSP, -24, 24, &trio_osc[as_inst].transpose,
    &as_transpose_i8_get, &as_transpose_i8_set, NULL);
  ui.addEditor(AS_S_LEVEL, 0, 100, &trio_osc[as_inst].sound_intensity, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_VELVOL, 0, 100, &trio_osc[as_inst].vel_to_amp, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_REV, 0, 100, &trio_osc[as_inst].rev_send, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_DLY1, 0, 100, &trio_osc[as_inst].delay_send_1, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_DLY2, 0, 100, &trio_osc[as_inst].delay_send_2, NULL, &as_trio_u8_set);
  ui.addEditor(AS_S_PAN, PANORAMA_MIN, PANORAMA_MAX, &trio_osc[as_inst].pan,
    NULL, &as_trio_u8_set, &synth_pan_renderer);
  ui.addEditor(AS_S_CHANNEL, MIDI_CHANNEL_MIN, MIDI_CHANNEL_MAX + 1,
    &trio_osc[as_inst].midi_channel, NULL, NULL, &midi_channel_renderer);
}

/* --- Page building ------------------------------------------------------ */
FLASHMEM static void as_clamp_selection()
{
  const uint8_t n = ui.editorCount();
  if (n > 0 && generic_temp_select_menu >= n) {
    generic_temp_select_menu = n - 1;
    ui.draw_editors(true);
  }
}

// envelope graphs and activity bars of the shown synths (instance dependent)
FLASHMEM static void as_draw_synth_extras()
{
  if (as_analog_visible()) {
    as_draw_env_graph(false);
    as_draw_activity(AS_ACT_X, AS_ENV_Y_UPPER, AS_ACT_W, AS_ENV_H, as_analog_act[as_inst], 8, RED);
  }
  if (as_trio_visible()) {
    as_draw_env_graph(true);
    as_draw_activity(AS_ACT_X, as_trio_env_y(), AS_ACT_W, AS_ENV_H, as_trio_act[as_inst], 8, RED);
  }
}

FLASHMEM static void as_draw_page_extras()
{
  as_draw_synth_extras();
  as_draw_kb_button();
}

FLASHMEM static void as_build_upper_synth()
{
  if (as_view_trio()) as_build_trio_editors(AS_TRIO_TOP_KB);
  else                as_build_analog_editors(AS_ANALOG_TOP);
}

static void as_switch_instance(void);

FLASHMEM static void as_build_page()
{
  ui.clear();   // clears screen + editors, keeps selection and edit state
  ui.buttonLongFn = as_switch_instance;   // long press ENC_R: the other instance

  if (as_is_open()) {
    as_build_upper_synth();
  }
  else {
    as_build_analog_editors(AS_ANALOG_TOP);
    as_build_trio_editors(AS_TRIO_TOP);
    scc_analog_page_enter();          // fixed-width status line first, then the side texts
    helptext_l(back_text);
    helptext_r(F("EDIT VALUE"));
    as_help_inst = 0;
  }

  as_clamp_selection();
  as_draw_page_extras();

  if (as_is_open()) {
    ts.current_virtual_keyboard_display_mode = 0;
    drawVirtualKeyboard(VK_DRAW_ALL);
  }
}

FLASHMEM static void as_rebuild_upper_half()
{
  checkWebRemote();
  display.fillRect(0, 0, DISPLAY_WIDTH, AS_UPPER_ROWS * CHAR_height_small, COLOR_BACKGROUND);
  display.console = false;

  ui.clear_noisemaker();   // drops the editors only - screen and selection untouched
  ui.buttonLongFn = as_switch_instance;
  as_build_upper_synth();
  as_clamp_selection();
  as_draw_page_extras();
}

/* --- Called from handle_touchscreen_analog_synths() --------------------- */
FLASHMEM void analog_synths_toggle_keyboard()
{
  const uint8_t perSynth = as_editors_per_synth();   // index of the first TRIO editor in the dual view

  if (!as_is_open()) {
    // open on the synth whose parameter is currently selected
    if (generic_temp_select_menu >= perSynth) {
      as_state |= AS_VIEW_TRIO;
      generic_temp_select_menu -= perSynth;
    }
    else {
      as_state &= (uint8_t)~AS_VIEW_TRIO;
    }
    ts.virtual_keyboard_instrument = as_view_trio() ? VK_TRIO_N(as_inst) : VK_ANALOG_N(as_inst);
    as_state |= AS_KB_OPEN;
  }
  else {
    // back to the dual view, same parameter stays selected
    if (as_view_trio())
      generic_temp_select_menu += perSynth;
    as_state &= (uint8_t)~AS_KB_OPEN;
  }
  as_build_page();
}

extern void virtual_keyboard_print_current_instrument(bool drawName);

FLASHMEM void analog_synths_check_kb_instrument()
{
  if (!as_is_open()) return;

  // keep the keyboard's MIDI channel in sync if CHANNEL is edited while open
  virtual_keyboard_print_current_instrument(false);

  const uint8_t inst = ts.virtual_keyboard_instrument;
  if (inst != VK_ANALOG && inst != VK_TRIO && inst != VK_ANALOG2 && inst != VK_TRIO2) return;

  // the keyboard picked another synth or instance: the upper half follows
  const bool wantTrio = (inst == VK_TRIO || inst == VK_TRIO2);
  const uint8_t wantInst = (inst == VK_TRIO2 || inst == VK_ANALOG2) ? 1 : 0;
  if (wantTrio != as_view_trio() || wantInst != as_inst) {
    if (wantTrio) as_state |= AS_VIEW_TRIO;
    else          as_state &= (uint8_t)~AS_VIEW_TRIO;
    as_inst = wantInst;
    as_inst_req = wantInst;
    as_state |= AS_DIRTY_AN | AS_DIRTY_TRI;
    as_rebuild_upper_half();
  }
}

/* --- ANALOG 1 + TRIO 1 <-> ANALOG 2 + TRIO 2 ---------------------------- */
// clear the page area 0..h (pixels) except the V.KEYB button
FLASHMEM static void as_clear_keep_kb_button(int16_t h)
{
  const int16_t bx1 = AS_KB_BTN_X + AS_KB_BTN_W, by1 = AS_KB_BTN_Y + AS_KB_BTN_H;
  checkWebRemote();
  display.fillRect(0, 0, AS_KB_BTN_X, h, COLOR_BACKGROUND);                       // left of it
  display.fillRect(bx1, 0, DISPLAY_WIDTH - bx1, h, COLOR_BACKGROUND);             // right of it
  display.fillRect(AS_KB_BTN_X, 0, AS_KB_BTN_W, AS_KB_BTN_Y, COLOR_BACKGROUND);   // above
  if (h > by1)
    display.fillRect(AS_KB_BTN_X, by1, AS_KB_BTN_W, h - by1, COLOR_BACKGROUND);   // below
  display.console = false;
}

// Only what belongs to the instance is drawn again: names with their icons,
// presets, values, envelope graphs, activity. The V.KEYB button, the help /
// status line and the open keyboard stay as they are.
FLASHMEM static void as_set_instance(uint8_t inst)
{
  as_inst = inst ? 1 : 0;
  as_inst_req = as_inst;
  as_state |= AS_DIRTY_AN | AS_DIRTY_TRI;

  if (as_is_open()) {
    ts.virtual_keyboard_instrument = as_view_trio() ? VK_TRIO_N(as_inst) : VK_ANALOG_N(as_inst);   // plays the shown synth
    as_clear_keep_kb_button(AS_UPPER_ROWS * CHAR_height_small);
  }
  else
    as_clear_keep_kb_button(DISPLAY_HEIGHT - CHAR_height_small);   // all but the help line

  ui.clear_noisemaker();               // the editors only - same parameter and edit state stay selected
  ui.buttonLongFn = as_switch_instance;
  if (as_is_open())
    as_build_upper_synth();
  else {
    as_build_analog_editors(AS_ANALOG_TOP);
    as_build_trio_editors(AS_TRIO_TOP);
  }
  as_clamp_selection();
  as_draw_synth_extras();
  if (as_is_open())
    drawVirtualKeyboard(VK_DRAW_INSTRUMENT_NAME);   // its instrument name (TRIO 1 / TRIO 2 ...)
}

// long press ENC_R
FLASHMEM static void as_switch_instance(void)
{
  as_set_instance(as_inst ? 0 : 1);
}

// the page loop: the instance editor asked for the other instance; the help
// line follows the selection, as on the DEXED pages (dual view only, the
// keyboard covers it otherwise)
FLASHMEM static void as_check_inst_request(void)
{
  if (as_inst_req != as_inst) as_set_instance(as_inst_req);
  if (as_is_open()) return;
  const uint8_t onInst = ui.selectedValuePtr() == &as_inst_req ? 1 : 0;
  if (onInst != as_help_inst) {
    as_help_inst = onInst;
    // (at most 12 characters: the centred 28-character MIDI-learn status
    // field of this page takes the middle of the bottom row)
    if (onInst) helptext_r(F("< > INSTANCE"));
    else        helptext_r(F("EDIT VALUE"));
  }
}

/* --- 50 ms control-rate update ------------------------------------------ */
FLASHMEM void update_analog_synths_activity()
{
  // ---- Activity decay: always runs, page-agnostic, every instance ----
  for (uint8_t i = 0; i < NUM_TRIO_INST; i++) {
    if (as_trio_noteon_pulse[i]) {
      as_trio_noteon_pulse[i] = 0;
      as_trio_act[i] = 8;
    }
    else if (as_trio_act[i] > 0) {
      as_trio_act[i]--;
    }
  }
  for (uint8_t i = 0; i < NUM_ANALOG_INST; i++) {
    if (as_analog_noteon_pulse[i]) {
      as_analog_noteon_pulse[i] = 0;
      as_analog_act[i] = 8;
    }
    else if (as_analog_act[i] > 0) {
      as_analog_act[i]--;
    }
  }

  scc_ui_tick();   // MIDI CC realtime UI + status line (Analog Synths & MIDI Mappings page)

  // ---- Everything below only paints on the Analog Synths page ----
  if (!page_is(UI_func_analog_synths))
    return;

  if (as_analog_visible()) {
    as_draw_activity(AS_ACT_X, AS_ENV_Y_UPPER, AS_ACT_W, AS_ENV_H, as_analog_act[as_inst], 8, RED);
    if (as_state & AS_DIRTY_AN)
      as_draw_env_graph(false);
  }

  if (as_trio_visible()) {
    as_draw_activity(AS_ACT_X, as_trio_env_y(), AS_ACT_W, AS_ENV_H, as_trio_act[as_inst], 8, RED);
    if (as_state & AS_DIRTY_TRI)
      as_draw_env_graph(true);
  }
}

/* --- Page ----------------------------------------------------------------- */
extern void handle_touchscreen_analog_synths();

FLASHMEM void UI_func_analog_synths(uint8_t param)
{
  if (LCDML.FUNC_setup())
  {
    registerTouchHandler(handle_touchscreen_analog_synths);
    encoderDir[ENC_R].reset();
    display.setTextSize(1);

    /* Apply the indexed preset where an ADSR is still empty (every instance). */
    for (uint8_t i = 0; i < NUM_ANALOG_INST; i++)
      if (analog_osc[i].env_attack == 0 && analog_osc[i].env_decay == 0 &&
        analog_osc[i].env_sustain == 0 && analog_osc[i].env_release == 0)
        as_apply_analog_preset(i, as_analog_preset_idx[i]);
    for (uint8_t i = 0; i < NUM_TRIO_INST; i++)
      if (trio_osc[i].env_attack == 0 && trio_osc[i].env_decay == 0 &&
        trio_osc[i].env_sustain == 0 && trio_osc[i].env_release == 0)
        as_apply_trio_preset(i, as_trio_preset_idx[i]);

    /* Reset activity state on page entry. */
    memset(as_trio_act, 0, sizeof(as_trio_act));
    memset(as_analog_act, 0, sizeof(as_analog_act));
    for (uint8_t i = 0; i < NUM_TRIO_INST; i++) as_trio_noteon_pulse[i] = 0;
    for (uint8_t i = 0; i < NUM_ANALOG_INST; i++) as_analog_noteon_pulse[i] = 0;

    /* Fresh entry starts in the dual view; returning from the volume
     * overlay / screensaver keeps the keyboard open. */
    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) &&
      LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver)) {
      as_state &= (uint8_t)~AS_KB_OPEN;
    }

    /* same as ui.reset(), as_build_page() does the screen clear */
    global_edit_state = 0;
    generic_temp_select_menu = 0;

    as_build_page();
  }

  if (LCDML.FUNC_loop())
  {
    ui.handle_input();
    as_check_inst_request();   // the instance marker was turned: switch now
  }

  if (LCDML.FUNC_close())
  {
    unregisterTouchHandler();
    ui.clear();
  }
}

FLASHMEM void addSampleParameterEditor(const char* name, int16_t limit_min, int16_t limit_max, int16_t* valuePtr, void (* const renderer)(Editor* param, bool refresh))
{
  ui.addCustomEditor(
    name, limit_min, limit_max, valuePtr,
    [](Editor* editor) -> int16_t
    {
      // the parameter may be from either sample, which may be
      // switched at any time. So recompute the value pointer in respect of to activesample !
      if (isCustomSample(activeSample)) {
        int16_t* ptr = (int16_t*)((char*)editor->value - (char*)&customSamples[0] + (char*)&customSamples[activeSample - NUM_STATIC_PITCHED_SAMPLES]);
        return *ptr;
      }
      else {
        return 0;
      }
    },
    [](Editor* editor, int16_t value)
    {
      // the parameter may be from either sample, which may be
      // switched at any time. So recompute the value pointer in respect of to activesample !
      if (isCustomSample(activeSample)) {
        const CustomSample* s = &customSamples[activeSample - NUM_STATIC_PITCHED_SAMPLES];
        int16_t* ptr = (int16_t*)((char*)editor->value - (char*)&customSamples[0] + (char*)s);

        // limit to start point must be smaller than end point 
        if (ptr == &s->start) { // start point
          *ptr = std::min(value, int16_t(s->end - 1));
        }
        else { // end point
          *ptr = std::max(value, int16_t(s->start + 1));
        }
        sampleStartEndRenderer(editor, true);
        drawDrumsSampleWave(false); // partial redraw
      }
    },
    renderer);
}

FLASHMEM void addSampleParameterEditor_uint8_t(const char* name, int16_t limit_min, int16_t limit_max, uint8_t* valuePtr, void (* const renderer)(Editor* param, bool refresh))
{
  ui.addCustomEditor(
    name, limit_min, limit_max, valuePtr,
    [](Editor* editor) -> int16_t
    {
      // the parameter may be from either sample, which may be
      // switched at any time. So recompute the value pointer in respect of to activesample !
      if (isCustomSample(activeSample)) {
        uint8_t* ptr = (uint8_t*)((char*)editor->value - (char*)&customSamples[0] + (char*)&customSamples[activeSample - NUM_STATIC_PITCHED_SAMPLES]);
        return *ptr;
      }
      else {
        return 0;
      }
    },
    [](Editor* editor, int16_t value)
    {
      // the parameter may be from either sample, which may be
      // switched at any time. So recompute the value pointer in respect of to activesample !
      if (isCustomSample(activeSample)) {
        uint8_t* ptr = (uint8_t*)((char*)editor->value - (char*)&customSamples[0] + (char*)&customSamples[activeSample - NUM_STATIC_PITCHED_SAMPLES]);
        *ptr = value;
      }
    },
    renderer);
}

extern voice_group_config_t sample_voice_group_config[NUM_VOICE_GROUPS];

FLASHMEM void addDrumParameterEditor_uint8_t(const char* name, int16_t limit_min, int16_t limit_max, uint8_t* valuePtr, void (* const renderer)(Editor* param, bool refresh) = NULL)
{
  ui.addCustomEditor(
    name, limit_min, limit_max, valuePtr,
    [](Editor* editor) -> int16_t
    {
      uint8_t* ptr = (uint8_t*)((uint8_t*)editor->value - (uint8_t*)&drum_config[0] + (uint8_t*)&drum_config[activeSample]);
      return *ptr;
    },
    [](Editor* editor, int16_t value)
    {
      uint8_t* ptr = (uint8_t*)((uint8_t*)editor->value - (uint8_t*)&drum_config[0] + (uint8_t*)&drum_config[activeSample]);
      *ptr = static_cast<uint8_t>(value);
    },
    renderer);
}

FLASHMEM void addDrumParameterEditor_int8_t(const char* name, int16_t limit_min, int16_t limit_max, int8_t* valuePtr)
{
  ui.addCustomEditor(
    name, limit_min, limit_max, valuePtr,
    [](Editor* editor) -> int16_t
    {
      int8_t* ptr = (int8_t*)((uint8_t*)editor->value - (uint8_t*)&drum_config[0] + (uint8_t*)&drum_config[activeSample]);
      return *ptr;
    },
    [](Editor* editor, int16_t value)
    {
      int8_t* ptr = (int8_t*)((uint8_t*)editor->value - (uint8_t*)&drum_config[0] + (uint8_t*)&drum_config[activeSample]);
      *ptr = static_cast<int8_t>(value);
    },
    NULL);
}

// #if defined ESP_DISPLAY
// extern int16_t lastPixelColor;
// #endif

FLASHMEM void drawSampleWaveform(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
  int16_t* data, uint32_t length, uint8_t numChannels,
  uint16_t fromX, uint16_t toX,
  uint16_t waveColor, uint16_t bgColor) {

  fromX = constrain(fromX, x, x + w);
  toX = constrain(toX, x, x + w);
  if (toX <= fromX) return;

  if (toX > fromX) {

    DBG_LOG(printf("DRAW from %i to %i\n", fromX, toX));

    if ((toX - fromX) > 1) {
      checkWebRemote();
      display.fillRect(fromX, y, toX - fromX, h, bgColor);
    }
    else {
      // workaround fillRect not working correctly for width = 1
      for (uint16_t xLine = fromX; xLine < toX; xLine++) {
        checkWebRemote();
        display.drawLine(xLine, y, xLine, y + h, bgColor);
      }
    }


    if (w > 0 && data != nullptr) {
      const uint8_t spacing = 4; // stereo looks better with spacing for loud waves
      const float scaleY = (h - spacing) / float(UINT16_MAX * numChannels);
      const uint16_t maxDitherIgnore = 1 / scaleY;
      uint16_t binSize = length / w / numChannels;
      const float blockSize = length / float(w);

      int16_t binMin[numChannels];
      int16_t binMax[numChannels];

      // loop thru pixels
      for (uint16_t xi = fromX; xi <= toX - 1; xi++) {  //phtodo

        uint32_t dataIndex = (xi - x) * blockSize;
        dataIndex &= ~(numChannels - 1); // round down to numCh!

        for (uint8_t ch = 0; ch < numChannels; ch++) {
          binMin[ch] = INT16_MAX;
          binMax[ch] = INT16_MIN;
        }

        // loop thru pixel samples
        for (uint16_t ps = 0; ps < binSize; ps++) {

          // loop thru channels
          for (uint8_t ch = 0; ch < numChannels; ch++) {
            binMin[ch] = std::min(binMin[ch], data[dataIndex + ch]);
            binMax[ch] = std::max(binMax[ch], data[dataIndex + ch]);
          }
          dataIndex += numChannels;
        }

        for (uint8_t ch = 0; ch < numChannels; ch++) {
          const uint16_t yZero = y + (h / (2 * numChannels)) + ch * (h / numChannels); // find zero for upper and lower plot

          if ((binMax[ch] - binMin[ch]) < maxDitherIgnore) {
            binMax[ch] = binMin[ch]; // avoid drawing 2px height for dithering noise (eg. silence)
          }

          const uint16_t yMax = yZero + binMax[ch] * scaleY;
          const uint16_t yMin = yZero + binMin[ch] * scaleY;

          checkWebRemote();
          display.drawLine(xi, yMin, xi, yMax, waveColor); // drawLine() is off a bit to the left          
        }

      }
    }
    else {
      const uint16_t yZero = y + (h / 2);
      display.drawLine(x, yZero, x + w, yZero, waveColor); // horizontal zero line
    }
  }
  flush_sysex();
}

FLASHMEM void selectSample(uint8_t sample) {
  const uint8_t newSample = constrain(sample, 0, NUM_DRUMSET_CONFIG - 2);
  if (newSample != activeSample) {
    activeSample = newSample;

    if (drumScreenActive) {
      ui.draw_editors(true);  // force redraw all parameters as sample changed
      drawDrumsSampleWave(true);
    }
    lastWasCustomSample = isCustomSample(activeSample);
  }
}

// FLASHMEM uint8_t findSmartFilteredSample(uint8_t sample, int8_t direction) {
//   uint8_t result = sample;

//   if (direction != 0) {
//     direction = constrain(direction, -1, +1);

//     if (seq.smartfilter && direction != 0) {
//       bool found = false;

//       for (int16_t note = sample + direction; found == false; note += direction)
//       {
//         const bool outOfBounds = (note < 0) || (note > NUM_DRUMSET_CONFIG - 2);
//         if (outOfBounds) {
//           break;
//         }
//         for (uint8_t pattern = 0; (found == false) && (pattern < NUM_SEQ_PATTERN); pattern++)
//         {
//           if (seq.content_type[pattern] == 0)
//           {
//             for (uint8_t step = 0; step < 16; step++)
//             {
//               found = (drum_config[note].midinote == seq.note_data[pattern][step] && seq.vel[pattern][step] < 210)
//                 || (drum_config[note].midinote == seq.vel[pattern][step] && seq.vel[pattern][step] > 209);
//               if (found) {
//                 result = note;
//                 break;
//               }
//             }
//           }
//         }
//       }
//     }
//     else {
//       const uint8_t boundary = (direction > 0) ? NUM_DRUMSET_CONFIG - 2 : 0;
//       if (sample != boundary) {
//         result = sample + direction;
//       }
//     }
//   }
//   return result;
// }

FLASHMEM uint8_t findSmartFilteredSample(uint8_t sample, int8_t direction) {
  uint8_t result = sample;

  if (direction != 0) {
    direction = constrain(direction, -1, +1);

    if (seq.smartfilter && direction != 0) {
      bool found = false;

      for (int16_t note = sample + direction; found == false; note += direction)
      {
        const bool outOfBounds = (note < 0) || (note > NUM_DRUMSET_CONFIG - 2);
        if (outOfBounds) {
          break;
        }

        // used by the sequencer (drum notes on drum tracks / patterns, pitched drums)
        if (useq_drum_sample_in_use(useqStore, note, drum_config[note].midinote)) {
          found = true;
          result = note;
        }
      }
    }
    else {
      const uint8_t boundary = (direction > 0) ? NUM_DRUMSET_CONFIG - 2 : 0;
      if (sample != boundary) {
        result = sample + direction;
      }
    }
  }
  return result;
}

FLASHMEM void checkDrawFilterText(bool forceDraw = false) {
  const bool isFilterSelected = (generic_temp_select_menu == 13); // adapt number when drums page layout changes
  if (forceDraw || isFilterSelected) {
    display.setTextSize(1);
    setCursor_textGrid_small(10, 17);
    display.setTextColor(GREY1, COLOR_BACKGROUND);

    switch (drum_config[activeSample].filter_mode) {
    case 0:
      display.print(F("OFF     "));
      break;
    case 1:
      display.print(F("LOWPASS "));
      break;
    case 2:
      display.print(F("BANDPASS"));
      break;
    case 3:
      display.print(F("HIGHPASS"));
      break;
    }
  }
}

FLASHMEM void drum_page_show_sample_size() {

  uint32_t sample_size_bytes = drum_config[activeSample].len * sizeof(int16_t);
  setCursor_textGrid_small(46, 10);
  display.setTextSize(1);

  if (sample_size_bytes >= 1024 * 1024) {
    display.setTextColor(RED, COLOR_BACKGROUND);
    uint32_t size_mb_main = sample_size_bytes / (1024 * 1024);
    uint32_t size_mb_rem = (sample_size_bytes % (1024 * 1024)) / (1024 * 1024 / 100);
    display.printf(PSTR("%2lu.%02lu MB"), size_mb_main, size_mb_rem);
  }
  else {
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    uint32_t size_kb = sample_size_bytes / 1024;
    display.printf(PSTR("%4lu KB"), size_kb);
  }
}

#ifdef COMPILE_FOR_PSRAM

FLASHMEM void trimSample() {
  TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("TRIM"), PSTR("SAMPLE"), TouchButton::BUTTON_RED);
  uint8_t targetSlot = activeSample;

  if (!isCustomSample(targetSlot) || drum_config[targetSlot].drum_data == nullptr) {
    return;
  }

  // Get the current sample length from drum_config
  uint32_t currentSampleLen = drum_config[targetSlot].len;

  // Correctly map the start and end points from the 0-1000 range to the actual sample length
  uint32_t startSampleIndex = map(customSamples[targetSlot - NUM_STATIC_PITCHED_SAMPLES].start, 0, 1000, 0, currentSampleLen);
  uint32_t endSampleIndex = map(customSamples[targetSlot - NUM_STATIC_PITCHED_SAMPLES].end, 0, 1000, 0, currentSampleLen);

  // Ensure the end index is valid and not before the start
  if (endSampleIndex <= startSampleIndex || endSampleIndex > currentSampleLen) {
    return;
  }

  uint32_t newLen = endSampleIndex - startSampleIndex;
  size_t newBytes = newLen * sizeof(int16_t);

  uint8_t* newTrimmedData = (uint8_t*)extmem_malloc(newBytes);

  if (newTrimmedData) {
    uint8_t* sourcePtr = (uint8_t*)drum_config[targetSlot].drum_data + (startSampleIndex * sizeof(int16_t));

    memcpy(newTrimmedData, sourcePtr, newBytes);

    sample_release(drum_config[targetSlot].drum_data, drum_config[targetSlot].len * 2);
    extmem_free(const_cast<uint8_t*>(drum_config[targetSlot].drum_data));
    drum_config[targetSlot].drum_data = nullptr;

    drum_config[targetSlot].drum_data = newTrimmedData;
    drum_config[targetSlot].len = newLen;

    customSamples[targetSlot - NUM_STATIC_PITCHED_SAMPLES].start = 0;
    customSamples[targetSlot - NUM_STATIC_PITCHED_SAMPLES].end = 1000;

    drawDrumsSampleWave(true);
    drum_page_show_sample_size();
  }
  delay(80);
  TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("TRIM"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
}

extern FLASHMEM void saveCustomSampleToSdCard(uint8_t sample_id);

FLASHMEM void saveSample() {
  TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("SAVE"), PSTR("SAMPLE"), TouchButton::BUTTON_RED);

  uint8_t targetSlot = activeSample;
  if (isCustomSample(targetSlot) && drum_config[targetSlot].drum_data != nullptr) {
    saveCustomSampleToSdCard(targetSlot);
  }
  delay(80);
  TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("SAVE"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);

}

FLASHMEM void fadeSample() {
  TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("FADE"), PSTR("OUT"), TouchButton::BUTTON_RED);
  uint8_t targetSlot = activeSample;

  if (!isCustomSample(targetSlot) || drum_config[targetSlot].drum_data == nullptr) {
    return;
  }

  uint32_t numSamples = drum_config[targetSlot].len;
  uint32_t numChannels = drum_config[targetSlot].numChannels;

  // The total number of sample frames (pairs for stereo)
  uint32_t numFrames = numSamples / numChannels;

  // Calculate the start point for the fade-out based on frames
  uint32_t fadeStartFrame = numFrames * 0.50;

  if (fadeStartFrame >= numFrames) {
    return;
  }

  int16_t* data = (int16_t*)drum_config[targetSlot].drum_data;
  uint32_t fadeLengthFrames = numFrames - fadeStartFrame;

  for (uint32_t i = fadeStartFrame; i < numFrames; i++) {
    // Calculate the position in the fade (0.0 at the start to 1.0 at the end)
    float fadePos = (float)(i - fadeStartFrame) / fadeLengthFrames;

    // Calculate the linear gain, which goes from 1.0 to 0.0
    float gain = 1.0f - fadePos;

    // Apply the gain to each channel in the current frame
    for (uint32_t c = 0; c < numChannels; c++) {
      data[i * numChannels + c] = (int16_t)((float)data[i * numChannels + c] * gain);
    }
  }

  drawDrumsSampleWave(true);
  delay(80);
  TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("FADE"), PSTR("OUT"), TouchButton::BUTTON_ACTIVE);
}

FLASHMEM void _draw_drum_page_dynamic_touch_buttons()
{
  if (isCustomSample(activeSample) && drum_config[activeSample].len != 0)
  {
    TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("TRIM"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("FADE"), PSTR("OUT"), TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("SAVE"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
  }
  else
  {
    TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("TRIM"), PSTR("SAMPLE"), TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("FADE"), PSTR("OUT"), TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("SAVE"), PSTR("SAMPLE"), TouchButton::BUTTON_NORMAL);
  }

  // Always show the voice allocation button
  TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("EDIT V."), PSTR("GROUPS"), TouchButton::BUTTON_ACTIVE);
}

FLASHMEM void drum_page_drawButtonsOnStateChange() {
  // A static variable to remember the previous state.
  // It's initialized only once.
  static bool lastIsCustomSample = false;

  // Get the current state
  bool currentIsCustomSample = isCustomSample(activeSample) && drum_config[activeSample].len != 0;

  // Only redraw if the state has changed
  if (currentIsCustomSample != lastIsCustomSample) {
    // Redraw all buttons to reflect the new state
    _draw_drum_page_dynamic_touch_buttons();

    // Update the static variable for the next loop iteration
    lastIsCustomSample = currentIsCustomSample;
  }
}
#endif

// ===== RAM optimization: Static callbacks for UI_func_drums =====
// Voice group renderer callback for drum editor (FLASHMEM)
static FLASHMEM void voice_group_render_in_drums(Editor* param, bool refresh) {
  uint8_t* ptr = (uint8_t*)((uint8_t*)param->value - (uint8_t*)&drum_config[0] + (uint8_t*)&drum_config[activeSample]);
  uint8_t group = *ptr;

  // Show value
  setCursor_textGrid_small(param->x, param->y);
  setModeColor(param->select_id);
  display.printf(PSTR("%2d"), group);

  // Show warning if group has no voices
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  if (sample_voice_group_config[group].max_voices == 0) {
    display.print(F(" (MUTE!)"));
  }
  else {
    display.printf(PSTR(" (%2dV)       "), sample_voice_group_config[group].max_voices);
  }
}

// DRM MAIN VOLUME callbacks (FLASHMEM)
static FLASHMEM int16_t drm_volume_getter(Editor* editor) {
  return round(mapfloat(seq.drums_volume, 0.0, VOL_MAX_FLOAT, 0., 100.));
}

static FLASHMEM void drm_volume_setter(Editor* editor, int16_t value) {
  seq.drums_volume = mapfloat(value, 0., 100., 0.0, VOL_MAX_FLOAT);
  master_mixer_r.gain(MASTER_MIX_CH_DRUMS, volume_transform(seq.drums_volume));
  master_mixer_l.gain(MASTER_MIX_CH_DRUMS, volume_transform(seq.drums_volume));
}

// SMART FILTER callbacks (FLASHMEM)
static FLASHMEM int16_t smart_filter_getter(Editor* editor) {
  return seq.smartfilter;
}

static FLASHMEM void smart_filter_setter(Editor* editor, int16_t value) {
  seq.smartfilter = !seq.smartfilter;
}

#if defined ESP_DISPLAY
extern int16_t lastLineColor;
#endif

// ===== End RAM optimization callbacks =====

// Create drum UI.
// The drum UI needs to be redrawn if activesample changes.
// DRUMS page, right OLED: the editors without a name, and short names
FLASHMEM static bool drums_oled_text(uint8_t index, Editor* e, char* l1, char* l2)
{
  if (index == 0) {                                   // the sample
    strcpy(l1, PSTR("SAMPLE"));
    snprintf(l2, 11, PSTR("%02u %s"), (unsigned)activeSample, basename(drum_config[activeSample].name));
    return true;
  }
  const char* n = e->name ? e->name : "";
  if (n[0] == 0) {
    strcpy(l1, e->limit_max == 3 ? PSTR("FLT MODE") : PSTR("V GROUP"));
    snprintf(l2, 11, PSTR("%d"), e->get());
    return true;
  }
  if (strncmp(n, PSTR("DRM MAIN"), 8) == 0) { strcpy(l1, PSTR("MAIN VOL")); snprintf(l2, 11, PSTR("%d"), e->get()); return true; }
  if (strncmp(n, PSTR("DRM MIDI"), 8) == 0) {
    strcpy(l1, PSTR("MIDI CH"));
    const int16_t c = e->get();
    if (c == MIDI_CHANNEL_OMNI) strcpy(l2, PSTR("OMNI"));
    else if (c >= MIDI_CHANNEL_OFF) strcpy(l2, PSTR("OFF"));
    else snprintf(l2, 11, PSTR("%d"), c);
    return true;
  }
  if (strncmp(n, PSTR("SMART"), 5) == 0) { strcpy(l1, PSTR("SMART FLT")); strcpy(l2, e->get() ? PSTR("ON") : PSTR("OFF")); return true; }
  return false;
}

FLASHMEM void UI_func_drums(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    registerTouchHandler(handle_touchscreen_drums);

#ifndef ESP_DISPLAY
    registerScope(276, 135, 40, 40);
#endif

#ifdef ESP_DISPLAY
    lastLineColor = 0xFFF1;
#endif

    drumScreenActive = true;
    ui.reset();
    ui.clear(); // just recreate UI without resetting selection / edit mode

    display.setTextColor(GREY2, COLOR_BACKGROUND);
    for (uint8_t d = 0; d < NUM_DRUMS; d++)
    {
      display.setCursor(0 + (d * 2 * CHAR_width_small), 18);
      display.print("-");
    }

    ui.setCursor(0, 0);
    drawDrumsSampleWave(true); //otherwise it does not draw a custom sample when entering the page
    TouchButton::drawButton(GRID.X[1], GRID.Y[5], PSTR("PLAY"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
#ifdef COMPILE_FOR_PSRAM
    _draw_drum_page_dynamic_touch_buttons(); //only force draw on init
#endif
    drum_page_show_sample_size();

    // the drum sample slot selector.
    // changes activesample and redraws all other editors as they depend on.
    ui.addEditor((const char*)F(""), 0, NUM_DRUMSET_CONFIG - 2,
      [](Editor* editor) -> int16_t {
        return activeSample;
      },
      [](Editor* editor, int16_t value) {
        selectSample(findSmartFilteredSample(activeSample, (value - activeSample)));
      },
      [](Editor* editor, bool refresh) { // TODO: still called twice on editor change
        // render the current selected drum sample slot number and name

        char header[24];
        snprintf(header, sizeof(header), PSTR("%02u:  %.14s"), (unsigned)activeSample, basename(drum_config[activeSample].name));

        // char header[21] = { " " };  //old version, crashing on mdt linux/circle
        // sprintf(header, "%02i:  %s", activeSample, basename(drum_config[activeSample].name));

        display.setTextSize(2);
        setModeColor(editor->select_id);
        show(editor->y, editor->x, 20, header);
#if defined GLOW
        //set_glow_show_text_no_grid(5 * CHAR_width, 0, 18, basename(drum_config[activeSample].name), 0, 2);
#endif

        checkWebRemote();
        if (generic_temp_select_menu != 0)
          display.fillRect(240, 0, 80, CHAR_height - 1, COLOR_BACKGROUND);
        else if (global_edit_state)
          display.fillRect(240, 0, 80, CHAR_height - 1, RED);
        else
          display.fillRect(240, 0, 80, CHAR_height - 1, COLOR_SYSTEXT);

        display.setTextSize(1);
        display.setCursor(276, 6);
        display.print((drum_config[activeSample].numChannels == 1) ? PSTR("  MONO") : PSTR("STEREO"));
        display.setCursor(234, 18);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        print_sample_type(1);
        checkDrawFilterText(true); // force redraw filter text on active sample change
#ifdef COMPILE_FOR_PSRAM
        drum_page_drawButtonsOnStateChange();
#endif
        drum_page_show_sample_size();
        flush_sysex();
      });

    ui.setCursor(0, 3);

    // the parameter editors depend on activesample. We define them by sample index 0,
    // but they will act on current slot activesample later.

    addDrumParameterEditor_uint8_t((const char*)F("VOLUME"), 0, 200, &drum_config[0].vol_max);
    addDrumParameterEditor_int8_t((const char*)F("PAN"), -99, 99, &drum_config[0].pan);
    addDrumParameterEditor_uint8_t((const char*)F("REVERB"), 0, 100, &drum_config[0].reverb_send);
    addDrumParameterEditor_uint8_t((const char*)F("DELAY1"), 0, 100, &drum_config[0].delay1);
    addDrumParameterEditor_uint8_t((const char*)F("DELAY2"), 0, 100, &drum_config[0].delay2);
    addDrumParameterEditor_uint8_t((const char*)F("PITCH"), 1, 200, &drum_config[0].pitch);
    addDrumParameterEditor_uint8_t((const char*)F("TUNE"), 0, 200, &drum_config[0].p_offset);

    flush_sysex();

    setCursor_textGrid_small(0, 10);
    display.setTextColor(RED);
    display.print(PSTR("ENVELOPE"));

    ui.setCursor(0, 11);

    addDrumParameterEditor_uint8_t((const char*)F("ATTACK"), 0, 100, &drum_config[0].env_attack);
    addDrumParameterEditor_uint8_t((const char*)F("HOLD"), 0, 100, &drum_config[0].env_hold);
    addDrumParameterEditor_uint8_t((const char*)F("DECAY"), 0, 100, &drum_config[0].env_decay);
    addDrumParameterEditor_uint8_t((const char*)F("SUSTAIN"), 0, 100, &drum_config[0].env_sustain);
    addDrumParameterEditor_uint8_t((const char*)F("RELEASE"), 0, 100, &drum_config[0].env_release);

    flush_sysex();

    setCursor_textGrid_small(0, 16);
    display.setTextColor(RED);
    display.print(PSTR("FILTER"));
    ui.setCursor(0, 17);

    addDrumParameterEditor_uint8_t("", 0, 3, &drum_config[0].filter_mode);
    addDrumParameterEditor_uint8_t((const char*)F("FRQ"), 0, 100, &drum_config[0].filter_freq);
    ui.setCursor(0, 19);
    addDrumParameterEditor_uint8_t((const char*)F("Q"), 0, 100, &drum_config[0].filter_q);

    flush_sysex();

    ui.setCursor(20, 11);
    addSampleParameterEditor((const char*)F("STARTPOINT"), 0, 1000, &customSamples[0].start, sampleStartEndRenderer);
    addSampleParameterEditor((const char*)F("ENDPOINT"), 0, 1000, &customSamples[0].end, sampleStartEndRenderer);

    handleCustomSliceEditor(isCustomSample(activeSample), true); // force update custom sample title

    addDrumParameterEditor_uint8_t(PSTR("TYPE"), 1, 11, &drum_config[0].drum_class, [](Editor* param, bool refresh) {
      if (isCustomSample(activeSample)) {
        print_small_scaled_bar(param->x, param->y, param->get(), param->limit_min, param->limit_max, param->select_id, 1, NULL);
        setCursor_textGrid_small(param->x + 10, param->y);
        display.setTextColor(GREY1, COLOR_BACKGROUND);
        print_sample_type(0);

        if (refresh) {
          display.setCursor(234, 18);
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          print_sample_type(1);
        }
      }
      else {
        setCursor_textGrid_small(param->x, param->y);
        checkWebRemote();
        display.fillRect(120, 130, 138, 8, COLOR_BACKGROUND);
        display.console = false;
      }
      });

    flush_sysex();

    // TODO: add support for loop types. sample should loop until noteOff event
    /*addSampleParameterEditor_uint8_t((const char*)F("LOOP"), 0, 2, &customSamples[0].loopType, [](Editor *param, bool refresh) {
      const std::string names[] = { "NONE", "REPEAT", "PINGPONG" };
      if(isCustomSample(activeSample)) {

        setCursor_textGrid_small(param->x, param->y);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        display.printf("%s", param->name);

        setModeColor(param->select_id);
        setCursor_textGrid_small(param->x + 5, param->y);
        const std::string s = names[param->get()];
        display.print(s.c_str());
        print_empty_spaces(8 - s.length(), 1);
      }
      else {
        setCursor_textGrid_small(param->x, param->y);
        print_empty_spaces(10, 1);
      }
    });*/

    display.setTextColor(RED, COLOR_BACKGROUND);
    setCursor_textGrid_small(20, 16);
    display.print(PSTR("GLOBAL"));

    // Voice group assignment per drum sample (0 = shared, 1-15 = groups)
    // Header in red above the value editor
    setCursor_textGrid_small(20, 14);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(PSTR("VOICE GROUP"));
    ui.setCursor(20, 15);

    addDrumParameterEditor_uint8_t("", 0, NUM_VOICE_GROUPS - 1, &drum_config[0].voice_group, voice_group_render_in_drums);

    ui.setCursor(20, 17);
    ui.addEditor((const char*)F("DRM MAIN VOLUME"), 0, 100, drm_volume_getter, drm_volume_setter);
    ui.addEditor((const char*)F("DRM MIDI CHANNEL"), 0, 18, &drum_midi_channel, NULL, NULL, midi_channel_renderer);

    ui.setCursor(20, 19);
    ui.addEditor((const char*)F("SMART FILTER"), 0, 1, smart_filter_getter, smart_filter_setter);

    flush_sysex();

  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
    handleCustomSliceEditor(isCustomSample(activeSample), false); // jump over custom sample fields if not visible
    checkDrawFilterText();
    ui_editor_oled(drums_oled_text);                // MAM OLEDs (the LED ring follows the editors)
#ifdef ESP_DISPLAY
    if (activeSample != lastESPSample)
      sampleChangeTimer = 0;
#endif
    flush_sysex();

  }
  if (LCDML.FUNC_close()) // ****** CLOSE *********
  {
    unregisterTouchHandler();
#ifndef ESP_DISPLAY
    unregisterScope();
#endif
    drumScreenActive = false;
    ui.clear();
  }
}

extern float get_sample_p_offset(uint8_t sample);
extern void set_sample_pitch(uint8_t sample, float playbackspeed);

// Voice group voices callbacks (FLASHMEM)
static FLASHMEM int16_t voice_group_voices_get(Editor* editor)
{
  uint8_t* ptr = (uint8_t*)editor->value;
  return *ptr;
}

static FLASHMEM void voice_group_voices_set(Editor* editor, int16_t value)
{
  uint8_t* ptr = (uint8_t*)editor->value;
  // Calculate available voices (excluding current group)
  uint8_t group_idx = (ptr - (uint8_t*)&sample_voice_group_config[0].max_voices) / sizeof(voice_group_config_t);

  // Bounds check: ensure group_idx is valid
  if (group_idx >= NUM_VOICE_GROUPS) {
    DBG_LOG(printf("ERROR: voice_group_voices_set - invalid group_idx %d\n", group_idx));
    return;  // Silently ignore corrupted pointer
  }

  uint8_t used = 0;
  for (uint8_t g = 0; g < NUM_VOICE_GROUPS; g++) {
    if (g != group_idx && sample_voice_group_config[g].max_voices > 0) {
      used += sample_voice_group_config[g].max_voices;
    }
  }
  uint8_t available = (NUM_DRUMS > used) ? (NUM_DRUMS - used) : 0;
  *ptr = constrain(value, 0, available);
}

static FLASHMEM void voice_group_voices_render(Editor* editor, bool refresh)
{
  uint8_t* ptr = (uint8_t*)editor->value;
  uint8_t group_idx = (ptr - (uint8_t*)&sample_voice_group_config[0].max_voices) / sizeof(voice_group_config_t);

  // Bounds check: ensure group_idx is valid
  if (group_idx >= NUM_DRUMS) {
    DBG_LOG(printf("ERROR: voice_group_voices_render - invalid group_idx %d\n", group_idx));
    return;  // Skip rendering corrupted entry
  }

  uint8_t value = *ptr;

  setCursor_textGrid_small(6, 3 + group_idx);
  setModeColor(editor->select_id);
  if (value == 0) {
    display.print(F(" (OFF)  "));
  }
  else {
    display.printf(PSTR("   %2d   "), value);
  }
}

// Helper function for voice group config editors
FLASHMEM void addVoiceGroupVoicesEditor(uint8_t group_idx)
{
  ui.addCustomEditor("", 0, NUM_DRUMS, &sample_voice_group_config[group_idx].max_voices,
    voice_group_voices_get,
    voice_group_voices_set,
    voice_group_voices_render);
}

// Forward declarations for strategy callbacks used below
static FLASHMEM int16_t voice_group_strategy_get(Editor* editor);
static FLASHMEM void    voice_group_strategy_set(Editor* editor, int16_t value);
static FLASHMEM void    voice_group_strategy_render(Editor* editor, bool refresh);

FLASHMEM void addVoiceGroupStrategyEditor(uint8_t group_idx)
{
  ui.addCustomEditor("", 0, ALLOCATION_LAST_NOTE_PRIORITY, &sample_voice_group_config[group_idx].strategy,
    voice_group_strategy_get,
    voice_group_strategy_set,
    voice_group_strategy_render);
}

// Voice group strategy callbacks (FLASHMEM)
static FLASHMEM int16_t voice_group_strategy_get(Editor* editor)
{
  allocation_strategy_t* ptr = (allocation_strategy_t*)editor->value;
  return *ptr;
}

static FLASHMEM void voice_group_strategy_set(Editor* editor, int16_t value)
{
  allocation_strategy_t* ptr = (allocation_strategy_t*)editor->value;
  *ptr = (allocation_strategy_t)value;
}

static FLASHMEM void voice_group_strategy_render(Editor* editor, bool refresh)
{
  allocation_strategy_t* ptr = (allocation_strategy_t*)editor->value;
  uint8_t group_idx = (ptr - &sample_voice_group_config[0].strategy) / sizeof(voice_group_config_t);

  // Bounds check: ensure group_idx is valid
  if (group_idx >= NUM_DRUMS) {
    DBG_LOG(printf("ERROR: voice_group_strategy_render - invalid group_idx %d\n", group_idx));
    return;  // Skip rendering corrupted entry
  }

  setCursor_textGrid_small(17, 3 + group_idx);
  setModeColor(editor->select_id);
  switch (*ptr) {
  case ALLOCATION_ROUND_ROBIN:
    display.print(F("Round-Robin     "));
    break;
  case ALLOCATION_FIRST_NOTE_PRIORITY:
    display.print(F("First Note Pri. "));
    break;
  case ALLOCATION_LAST_NOTE_PRIORITY:
  default:
    display.print(F("Last Note Pri.  "));
    break;
  }
}

FLASHMEM void UI_func_voice_group_config(uint8_t param)
{
  if (LCDML.FUNC_setup()) {
    ui.reset();

    // Draw title with decorative line
    display.setTextSize(2);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.setCursor(0, 0);
    display.print(F("SAMPLE VOICE ALLOCATION"));
    display.setTextSize(1);

    // Draw column headers with improved spacing and alignment
    setCursor_textGrid_small(0, 2);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("GROUP"));
    setCursor_textGrid_small(7, 2);
    display.print(F("VOICES"));
    setCursor_textGrid_small(17, 2);
    display.print(F("STRATEGY"));

    // Status bar label with better formatting
    setCursor_textGrid_small(8, 23);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("ALLOCATED:"));

    // Add editors for each voice group
    for (uint8_t i = 0; i < NUM_VOICE_GROUPS; i++) {
      ui.setCursor(0, 3 + i);

      // Group number (non-editable, just display)
      setCursor_textGrid_small(0, 3 + i);
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      display.printf(PSTR("%3d"), i);

      // VOICES editor
      addVoiceGroupVoicesEditor(i);

      // STRATEGY editor
      addVoiceGroupStrategyEditor(i);
    }
  }

  if (LCDML.FUNC_loop()) {
    ui.handle_input();

    // Update status bar (voices used counter)
    uint8_t total_voices_used = 0;
    for (uint8_t i = 0; i < NUM_VOICE_GROUPS; i++) {
      if (sample_voice_group_config[i].max_voices > 0) {
        total_voices_used += sample_voice_group_config[i].max_voices;
      }
    }

    setCursor_textGrid_small(18, 23);
    display.setTextColor(total_voices_used > NUM_DRUMS ? RED : GREY2, COLOR_BACKGROUND);
    display.printf(PSTR("%3d/%d"), total_voices_used, NUM_DRUMS);
  }

  if (LCDML.FUNC_close()) {
    ui.clear();
  }
}




// Static callback for uint8_t auto-update (FLASHMEM)
static FLASHMEM void autoUpdate_uint8_t_setter(Editor* editor, int16_t val) {
  *((uint8_t*)editor->value) = val;
}

FLASHMEM void addAutoUpdateParameterEditor_uint8_t(const char* name, uint8_t minv, uint8_t maxv, uint8_t* value) {
  ui.addEditor(name, minv, maxv, value, nullptr, autoUpdate_uint8_t_setter);
}


#ifdef COMPILE_FOR_PSRAM

FLASHMEM void print_filter_ringing_warning()
{
  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, GREY3);
  setCursor_textGrid_small(25, 2);
  display.print(F("WARNING!"));
  setCursor_textGrid_small(25, 4);
  display.print(F("FILTER RINGING DETECTED:"));
  setCursor_textGrid_small(25, 5);
  display.print(F("REDUCE FILTER FREQ. OR Q."));
}

extern bool isSampleDangerous();

// ===================== Waveform drawing ==================================
FLASHMEM void drawNoiseMakerWaveform(bool slot_or_temp) {

  static constexpr uint16_t plotX = 138;
  static constexpr uint16_t plotY = 5;
  static constexpr uint16_t plotW = 182;
  static constexpr uint16_t plotH = 60;

  if (slot_or_temp == false)//draw slot
  {
    uint8_t targetSlot = NUM_STATIC_PITCHED_SAMPLES + noisemaker_custom_slot;
    if (drum_config[targetSlot].drum_data == nullptr && drum_config[targetSlot].len == 0) {
      // Draw empty waveform area
      if (remote_active)
        checkWebRemote();
      display.fillRect(plotX, plotY, plotW, plotH, COLOR_BACKGROUND);
      if (remote_active)
        checkWebRemote();
      display.drawRect(plotX, plotY, plotW, plotH, GREY3);

      // Display "No data" message
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.setTextSize(1);
      display.setCursor(plotX + (plotW - 40) / 2, plotY + (plotH - 8) / 2);
      display.print(PSTR("NO DATA"));
      return;
    }

    // Check if we're viewing a custom sample or a generated preview
    else if (noisemaker_custom_slot >= 0 && noisemaker_custom_slot < NUM_CUSTOM_SAMPLES) {

      ////NUM_STATIC_PITCHED_SAMPLES +noisemaker_custom_slot
      // Draw the custom sample waveform if it exists
      if (drum_config[targetSlot].drum_data != nullptr && drum_config[targetSlot].len > 0) {
        drawSampleWaveform(plotX, plotY, plotW, plotH,
          (int16_t*)drum_config[targetSlot].drum_data,
          drum_config[targetSlot].len,
          drum_config[targetSlot].numChannels,
          plotX, plotX + plotW);

      }

    }
  }
  else //use the generated preview (not saved yet)
  {
    // if ((const uint8_t*)nm_preview_data != NULL && nm_preview_len > 0) {

  // Check if we have valid preview data
    if (!nm_preview_data || nm_preview_len == 0) {
      // Draw empty waveform area
      display.fillRect(plotX, plotY, plotW, plotH, COLOR_BACKGROUND);
      display.drawRect(plotX, plotY, plotW, plotH, GREY3);

      // Display "No data" message
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.setTextSize(1);
      display.setCursor(plotX + (plotW - 40) / 2, plotY + (plotH - 8) / 2);
      display.print(PSTR("NO DATA"));
      return;
    }

    // Check if we're viewing a custom sample or a generated preview
    else if (noisemaker_custom_slot >= 0 && noisemaker_custom_slot < NUM_CUSTOM_SAMPLES) {
      // uint8_t targetSlot = NUM_STATIC_PITCHED_SAMPLES + noisemaker_custom_slot;

       // Draw the custom sample waveform if it exists
      // if (drum_config[targetSlot].drum_data != nullptr && drum_config[targetSlot].len > 0) {
      drawSampleWaveform(plotX, plotY, plotW, plotH,
        (int16_t*)(const uint8_t*)nm_preview_data,
        nm_preview_len,
        (nm_params.stereo_mode == 0) ? 1 : 2,
        plotX, plotX + plotW);

    }
  }
  if (isSampleDangerous())
    print_filter_ringing_warning();

}

FLASHMEM void print_noisemaker_synth_note()
{
  if (nm_params.category == NM_SYNTH)
  {
    setCursor_textGrid_small(10, 15);
    char note_name[4];
    getNoteName(note_name, nm_params.synth_midi_note);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(note_name);
  }
}

FLASHMEM void print_noisemaker_synth_wave()
{
  if (nm_params.category == NM_SYNTH)
  {
    setCursor_textGrid_small(36, 9);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    if (nm_params.synth_waveform == 0)
      display.print(PSTR("MDT  "));
    else  if (nm_params.synth_waveform == 1)
      display.print(PSTR("SINE "));
    else  if (nm_params.synth_waveform == 2)
      display.print(PSTR("SAW  "));
    else  if (nm_params.synth_waveform == 3)
      display.print(PSTR("PULSE"));

  }
}


FLASHMEM void nm_print_note_text() {
  if (nm_params.category == NM_SYNTH)
  {
    setCursor_textGrid_small(13, 15);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(PSTR(" NOTE"));
  }
}

FLASHMEM void addAutoUpdateParameterEditor_uint8_t_note(const char* name, uint8_t minv, uint8_t maxv, uint8_t* value) {
  ui.addEditor(name, minv, maxv, value,
    nullptr, // Use default getter
    [](Editor* editor, int16_t value) {
      *((uint8_t*)editor->value) = value;
      print_noisemaker_synth_note();
    }
  );
}

FLASHMEM void addAutoUpdateParameterEditor_uint8_t_wave(const char* name, uint8_t minv, uint8_t maxv, uint8_t* value) {
  ui.addEditor(name, minv, maxv, value,
    nullptr, // Use default getter
    [](Editor* editor, int16_t value) {
      *((uint8_t*)editor->value) = value;
      print_noisemaker_synth_wave();
    }
  );
}


FLASHMEM void addAutoUpdateParameterEditor_uint16_t(const char* name, uint16_t minv, uint16_t maxv, uint16_t* value) {
  ui.addCustomEditor(
    name,
    minv,
    maxv,
    value,
    [](Editor* editor) -> int16_t {
      return *((uint16_t*)editor->value);
    },
    [](Editor* editor, int16_t value) {
      *((uint16_t*)editor->value) = (uint16_t)value;
      // generateNoisePreview(); // Auto-update preview
     //  drawNoiseMakerWaveform(true);
    },
    nullptr // No custom renderer
  );
}

FLASHMEM void print_nm_style()
{

  display.setTextSize(1);
  setCursor_textGrid_small(9, 3);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.printf(PSTR(" ("));

  if (nm_params.category != NM_SYNTH)
  {
    if (nm_params.mode == NM_MODE_TR808)
      display.printf(PSTR("808"));
    else
      if (nm_params.mode == NM_MODE_TR909)
        display.printf(PSTR("909"));
  }
  else
    display.printf(PSTR("SYN"));

  display.printf(PSTR(") "));

}

// ===================== UI parameter builders =============================
FLASHMEM void addNoiseMakerParameterEditors(NoiseMakerParams& p) {
  // Clear parameter area but preserve header and controls
  checkWebRemote();
  display.fillRect(0, 70, 270, 130, COLOR_BACKGROUND);

  auto header = [](int x, int y, const char* t) {
    setCursor_textGrid_small(x, y);
    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(t);
    };

  header(0, 5, PSTR("GLOBAL"));
  ui.setCursor(0, 6);
  addAutoUpdateParameterEditor_uint8_t(PSTR("LEVEL"), 1, 100, &p.accent);

  header(0, 8, PSTR("GLOBAL REVERB"));
  ui.setCursor(0, 9);

  addAutoUpdateParameterEditor_uint8_t(PSTR("ROOM SIZE"), 0, 100, &p.reverb_room_size);
  addAutoUpdateParameterEditor_uint8_t(PSTR("DAMPING"), 0, 100, &p.reverb_damping);
  addAutoUpdateParameterEditor_uint8_t(PSTR("DRY"), 0, 100, &p.reverb_dry);
  addAutoUpdateParameterEditor_uint8_t(PSTR("WET"), 0, 100, &p.reverb_wet);
  addAutoUpdateParameterEditor_uint8_t(PSTR("WIDTH"), 0, 100, &p.reverb_width);

  switch (p.category) {

    // -------------------- Bass Drum --------------------
  case NM_BD: {

    header(0, 15, PSTR("BASIC"));
    ui.setCursor(0, 16);
    addAutoUpdateParameterEditor_uint8_t(PSTR("PITCH"), 1, 200, &p.bd_pitch);
    addAutoUpdateParameterEditor_uint8_t(PSTR("P.ENV"), 1, 100, &p.bd_pitch_env);
    addAutoUpdateParameterEditor_uint16_t(PSTR("P.DECAY"), 1, 100, &p.bd_pitch_decay);

    header(23, 8, PSTR("AMP ENV"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 30, &p.bd_attack);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.bd_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("RELEASE"), 0, 100, &p.bd_release);
    header(23, 13, PSTR("OTHER"));
    ui.setCursor(23, 14);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.bd_tone);
    addAutoUpdateParameterEditor_uint8_t(PSTR("CLICK"), 0, 100, &p.bd_click);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE"), 0, 100, &p.bd_noise);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.bd_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("COMP"), 0, 100, &p.bd_comp);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.bd_spread);

  } break;

    // -------------------- Snare --------------------
  case NM_SD: {
    header(0, 15, PSTR("BASIC"));
    ui.setCursor(0, 16);
    addAutoUpdateParameterEditor_uint16_t(PSTR("TONE1"), 100, 1000, &p.sn_tone1);
    addAutoUpdateParameterEditor_uint16_t(PSTR("TONE2"), 100, 1000, &p.sn_tone2);
    addAutoUpdateParameterEditor_uint8_t(PSTR("MIX"), 0, 100, &p.sn_tone_mix);

    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint8_t(PSTR("P.ENV"), 0, 100, &p.sn_pitch_env);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.sn_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE"), 0, 100, &p.sn_noise);

    header(23, 13, PSTR("FILTER"));
    ui.setCursor(23, 14);
    addAutoUpdateParameterEditor_uint16_t(PSTR("BP FREQ"), 0, 6000, &p.sn_bp_freq);
    addAutoUpdateParameterEditor_uint8_t(PSTR("BP Q"), 0, 25, &p.sn_bp_q);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SNAP"), 0, 100, &p.sn_snap);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.sn_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.sn_spread);
  } break;

    // -------------------- Toms --------------------
  case NM_TOM: {
    header(23, 8, PSTR("BASIC"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("PITCH"), 50, 500, &p.tom_pitch);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.tom_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("P.ENV"), 0, 100, &p.tom_pitch_env);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.tom_tone);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE"), 0, 100, &p.tom_noise);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.tom_spread);

  } break;

  case NM_CONGA: {
    header(23, 8, PSTR("CONGA"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("PITCH"), 50, 500, &p.conga_pitch);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.conga_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 1, 100, &p.conga_tone);
    addAutoUpdateParameterEditor_uint8_t(PSTR("P.ENV"), 1, 100, &p.conga_pitch_env);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE"), 0, 100, &p.conga_noise);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.conga_spread);
  } break;


  case NM_RIM: {
    header(23, 8, PSTR("RIMSHOT"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("PITCH"), 800, 2500, &p.rim_pitch);
    addAutoUpdateParameterEditor_uint16_t(PSTR("MOD FREQ"), 800, 5000, &p.rim_mod_freq);
    addAutoUpdateParameterEditor_uint16_t(PSTR("NOISE BP"), 2000, 8000, &p.rim_noise_bp_freq);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.rim_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.rim_tone);
    addAutoUpdateParameterEditor_uint8_t(PSTR("CLICK LVL"), 0, 100, &p.rim_click_level);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE LVL"), 0, 100, &p.rim_noise_level);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.rim_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.rim_spread);

  } break;

    // -------------------- Clap --------------------
  case NM_CLAP: {
    header(23, 8, PSTR("CLAP OSC"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint8_t(PSTR("REPEATS"), 2, 10, &p.clap_repeats);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TAIL"), 0, 100, &p.clap_tail);
    addAutoUpdateParameterEditor_uint16_t(PSTR("BP FREQ"), 0, 1000, &p.clap_bp_hz);
    addAutoUpdateParameterEditor_uint8_t(PSTR("BP Q"), 0, 80, &p.clap_bp_q);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.clap_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.clap_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.clap_spread);
  } break;

    // -------------------- Hi-Hats --------------------
  case NM_HH: {
    header(23, 8, PSTR("HIHAT"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint8_t(PSTR("OPEN"), 0, 1, &p.hh_mode);   // Closed/Open
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.hh_tone);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE"), 0, 100, &p.hh_noise);
    addAutoUpdateParameterEditor_uint16_t(PSTR("BP FREQ"), 500, 10000, &p.hh_bp_hz);
    addAutoUpdateParameterEditor_uint8_t(PSTR("BP Q"), 1, 20, &p.hh_bp_q);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.hh_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.hh_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DETUNE"), 0, 10, &p.hh_detune);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.hh_spread);
  } break;

    // -------------------- Cymbals --------------------
  case NM_CRASH: {
    header(23, 8, PSTR("CRASH"));

    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.crash_tone);
    addAutoUpdateParameterEditor_uint16_t(PSTR("BP FREQ"), 2000, 12000, &p.crash_bp_hz);
    addAutoUpdateParameterEditor_uint8_t(PSTR("BP Q"), 0, 100, &p.crash_bp_q);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.crash_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.crash_spread);
  } break;

  case NM_RIDE: {
    header(23, 8, PSTR("RIDE"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.ride_tone);
    addAutoUpdateParameterEditor_uint16_t(PSTR("BP FREQ"), 2000, 12000, &p.ride_bp_hz);
    addAutoUpdateParameterEditor_uint8_t(PSTR("BP Q"), 0, 100, &p.ride_bp_q);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.ride_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.ride_spread);
  } break;

    // -------------------- Cowbell --------------------
  case NM_COWBELL: {
    header(23, 8, PSTR("COWBELL"));
    ui.setCursor(23, 9);

    addAutoUpdateParameterEditor_uint16_t(PSTR("FREQ 1"), 200, 1000, &p.cb_freq1);
    addAutoUpdateParameterEditor_uint16_t(PSTR("FREQ 2"), 200, 1000, &p.cb_freq2);
    addAutoUpdateParameterEditor_uint8_t(PSTR("BALANCE"), 0, 100, &p.cb_tone_balance);

    // Column 2 - Envelope & Effects
    header(23, 13, PSTR("ENVELOPE"));
    ui.setCursor(23, 14);
    addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 5, &p.cb_amp_attack);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 5, 250, &p.cb_amp_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE"), 0, 20, &p.cb_noise);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 60, &p.cb_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.cb_spread);

  } break;

    // -------------------- Claves --------------------
  case NM_CLAVES: {
    header(23, 8, PSTR("CLAVES"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("HZ"), 50, 2000, &p.claves_hz);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.claves_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.claves_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.claves_spread);
  } break;

    // -------------------- Maracas --------------------
  case NM_MARACAS: {
    header(23, 8, PSTR("MARACAS"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("BP FREQ"), 1000, 6000, &p.mar_bp_hz); // center freq
    addAutoUpdateParameterEditor_uint8_t(PSTR("RESO"), 50, 100, &p.mar_bp_q);        // resonance
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 1, 100, &p.mar_decay);       // AR envelope
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.mar_spread);
  } break;

    // -------------------- Tambourine --------------------
  case NM_ZAP: {
    header(23, 8, PSTR("ZAP"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("START PITCH"), 1000, 10000, &p.zap_pitch_start);
    addAutoUpdateParameterEditor_uint16_t(PSTR("END PITCH"), 100, 1000, &p.zap_pitch_end);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.zap_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.zap_spread);
  } break;

    // -------------------- Rimshot --------------------
  case NM_SNAP: {
    header(23, 8, PSTR("SNAP/WOODBLOCK"));
    ui.setCursor(23, 9);
    addAutoUpdateParameterEditor_uint16_t(PSTR("PITCH"), 300, 4000, &p.snap_pitch);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.snap_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("TONE"), 0, 100, &p.snap_tone);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DRIVE"), 0, 100, &p.snap_drive);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SPREAD"), 0, 100, &p.snap_spread);
  } break;

  case NM_SYNTH: {

    header(0, 14, PSTR("SYNTH"));
    ui.setCursor(0, 15);
    addAutoUpdateParameterEditor_uint8_t_note("", 12, 126, &p.synth_midi_note);
    addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 100, &p.synth_attack);
    addAutoUpdateParameterEditor_uint8_t(PSTR("DECAY"), 0, 100, &p.synth_decay);
    addAutoUpdateParameterEditor_uint8_t(PSTR("SUST.LVL"), 0, 100, &p.synth_sustain_level);
    addAutoUpdateParameterEditor_uint8_t(PSTR("RELEASE"), 0, 100, &p.synth_release);
    header(20, 8, PSTR("SYNTH"));
    ui.setCursor(20, 9);

    addAutoUpdateParameterEditor_uint8_t_wave(PSTR("WAVE:"), 0, 3, &p.synth_waveform);
    addAutoUpdateParameterEditor_uint8_t(PSTR("PULSE WIDTH"), 0, 100, &p.synth_pulse_width);
    addAutoUpdateParameterEditor_uint8_t(PSTR("FILT CUTOFF"), 0, 100, &p.synth_filter_cutoff);
    addAutoUpdateParameterEditor_uint8_t(PSTR("FILT RESO"), 0, 100, &p.synth_filter_resonance);
    addAutoUpdateParameterEditor_uint8_t(PSTR("FILT ENV AMT"), 0, 100, &p.synth_filter_env_amount);
    addAutoUpdateParameterEditor_uint8_t(PSTR("FILT ENV ATTK"), 0, 100, &p.synth_filter_env_attack);
    addAutoUpdateParameterEditor_uint8_t(PSTR("FILT ENV DECAY"), 0, 100, &p.synth_filter_env_decay);
    //  addAutoUpdateParameterEditor_uint8_t("FILT ENV REL",0, 100, &p.synth_filter_env_release);
    addAutoUpdateParameterEditor_uint8_t(PSTR("WAVE MIX"), 0, 100, &p.synth_waveform_mix);
    addAutoUpdateParameterEditor_uint8_t(PSTR("OCTAVE MIX"), 0, 100, &p.synth_octave_mix);
    // addAutoUpdateParameterEditor_uint8_t("DETUNE",       0, 100, &p.synth_detune);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE LEVEL"), 0, 100, &p.synth_noise_level);
    addAutoUpdateParameterEditor_uint8_t(PSTR("NOISE DECAY"), 0, 100, &p.synth_noise_decay);

  } break;

  default: break;
  }
}
#endif

// ===================== UI page ===========================================

#if defined COMPILE_FOR_PSRAM
bool noisemaker_update_params_flag = false;
bool noisemaker_needs_refresh = false;
extern bool check_sd_noisemaker_config_exists();
bool nm_firstSetup = true;
extern void draw_nm_emulation_mode_button();
extern void draw_nm_monostereo();
extern void draw_nm_reverb_OffOn();
extern void save_sd_noisemaker_json(void);

FLASHMEM void draw_nm_checkfreeslot()
{
  display.setTextSize(1);
  setCursor_textGrid_small(16, 3);

  if (drum_config[NUM_STATIC_PITCHED_SAMPLES + noisemaker_custom_slot].drum_data != nullptr && drum_config[NUM_STATIC_PITCHED_SAMPLES + noisemaker_custom_slot].len > 0)
  {
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(PSTR("USED "));
  }
  else
  {
    display.setTextColor(GREEN, COLOR_BACKGROUND);
    display.print(PSTR("EMPTY"));
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void UI_func_noisemaker(uint8_t param)
{
  if (LCDML.FUNC_setup())
  {
    // Register touch handler
    registerTouchHandler(handle_touchscreen_noisemaker);

    // Initialize only once
    if (nm_firstSetup) {
      ui.reset();
      if (!check_sd_noisemaker_config_exists())
        initNoiseMakerParams(nm_params);
      // generateNoisePreview();
      nm_firstSetup = false;
    }
    drawNoiseMakerWaveform(true);
    // --- PAGE HEADER ---
    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    setCursor_textGrid_small(0, 0);
    display.print(PSTR("NOISEMAKER"));
    display.setTextSize(1);

    // --- CATEGORY SELECTOR ---
    ui.setCursor(0, 2);
    ui.addEditor(PSTR("CATEGORY"), 0, NM_CATEGORY_COUNT - 1,
      [](Editor* editor) -> int16_t {
        return nm_params.category;
      },
      [](Editor* editor, int16_t value) {
        // Update category and request full refresh
        nm_params.category = value;
        generateNoisePreview();          // <-- regenerate preview first
        // drawNoiseMakerWaveform(true);    // <-- then draw it
            // initNoiseMakerParams(nm_params);
        noisemaker_needs_refresh = true;

      },
      [](Editor* editor, bool refresh) {
        setCursor_textGrid_small(editor->x, editor->y);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        display.setTextSize(1);
        display.printf(PSTR("TYPE: "));
        setModeColor(editor->select_id);
        display.print(noisemaker_category_names[nm_params.category]);
        print_empty_spaces(5, 1);
        //  noisemaker_needs_refresh=true;
      }
    );

    // --- SLOT SELECTOR ---
    ui.setCursor(0, 3);
    ui.addEditor(PSTR("SLOT"), 0, NUM_CUSTOM_SAMPLES - 1,
      [](Editor* editor) -> int16_t {
        noisemaker_needs_refresh = true;
        return noisemaker_custom_slot;
      },
      [](Editor* editor, int16_t value) {
        noisemaker_custom_slot = value;
        drawNoiseMakerWaveform(false);
      },
      [](Editor* editor, bool refresh) {
        setCursor_textGrid_small(editor->x, editor->y);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        display.setTextSize(1);
        display.printf(PSTR("SLOT: "));
        setModeColor(editor->select_id);
        display.printf(PSTR("C%02d"), noisemaker_custom_slot + 1);
        print_nm_style();
      }
    );

    // --- Touch buttons ---
    TouchButton::drawButton(GRID.X[1], GRID.Y[5], PSTR("RENDER"), PSTR("SOUND"), TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("PLAY"), PSTR("SOUND"), TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("RAND"), "", TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("SAVE"), PSTR("SLOT"), TouchButton::BUTTON_ACTIVE);
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SLOT"), TouchButton::BUTTON_ACTIVE);

    draw_nm_emulation_mode_button();
    draw_nm_monostereo();
    draw_nm_reverb_OffOn();

    addNoiseMakerParameterEditors(nm_params);
    print_noisemaker_synth_note();
    nm_print_note_text();

    if (nm_params.category == NM_SYNTH)
      print_noisemaker_synth_wave();
  }

  if (LCDML.FUNC_loop())
  {
    ui.handle_input();
    draw_nm_checkfreeslot();
    // If category changed → refresh UI
    if (noisemaker_needs_refresh) {

      ui.clear_noisemaker();
      // --- PAGE HEADER ---
      display.setTextSize(1);
      display.setTextColor(RED, COLOR_BACKGROUND);
      setCursor_textGrid_small(0, 0);
      display.print(PSTR("NOISEMAKER"));

      // --- CATEGORY SELECTOR ---
      ui.setCursor(0, 2);
      ui.addEditor(PSTR("CATEGORY"), 0, NM_CATEGORY_COUNT - 1,
        [](Editor* editor) -> int16_t {
          return nm_params.category;
        },
        [](Editor* editor, int16_t value) {
          nm_params.category = value;

          noisemaker_needs_refresh = true;
        },
        [](Editor* editor, bool refresh) {
          setCursor_textGrid_small(editor->x, editor->y);
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          display.setTextSize(1);
          display.printf(PSTR("TYPE: "));
          setModeColor(editor->select_id);
          display.print(noisemaker_category_names[nm_params.category]);
          print_empty_spaces(5, 1);
        }
      );

      // --- SLOT SELECTOR ---
      ui.setCursor(0, 3);
      ui.addEditor(PSTR("SLOT"), 0, NUM_CUSTOM_SAMPLES - 1,
        [](Editor* editor) -> int16_t {
          draw_nm_checkfreeslot();
          return noisemaker_custom_slot;
        },
        [](Editor* editor, int16_t value) {
          noisemaker_custom_slot = value;

          drawNoiseMakerWaveform(false);
        },
        [](Editor* editor, bool refresh) {
          setCursor_textGrid_small(editor->x, editor->y);
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          display.setTextSize(1);
          display.printf(PSTR("SLOT: "));
          setModeColor(editor->select_id);
          display.printf(PSTR("C%02d"), noisemaker_custom_slot + 1);
          print_nm_style();
        }
      );

      // --- Parameter editors for current category ---
      addNoiseMakerParameterEditors(nm_params);
      print_noisemaker_synth_note();
      nm_print_note_text();

      // --- Touch buttons ---
      TouchButton::drawButton(GRID.X[1], GRID.Y[5], PSTR("RENDER"), PSTR("SOUND"), TouchButton::BUTTON_ACTIVE);
      TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("PLAY"), PSTR("SOUND"), TouchButton::BUTTON_ACTIVE);

      TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("RAND"), "", TouchButton::BUTTON_ACTIVE);
      TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("SAVE"), PSTR("SLOT"), TouchButton::BUTTON_ACTIVE);
      TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SLOT"), TouchButton::BUTTON_ACTIVE);

      draw_nm_emulation_mode_button();
      draw_nm_monostereo();
      draw_nm_reverb_OffOn();
      draw_nm_checkfreeslot();

      noisemaker_needs_refresh = false;
    }
  }
  if (LCDML.FUNC_close())
  {
    display.setTextSize(1);
    display.setTextColor(GREEN, COLOR_BACKGROUND);
    setCursor_textGrid_small(0, 0);
    display.print(PSTR("SETTINGS SAVED"));

    save_sd_noisemaker_json();
    delay(200);
    unregisterTouchHandler();
    // nm_firstSetup = true;
    ui.clear();
    //nm_preview_free();
  }
}

FLASHMEM void refreshNoisemakerParameterEditors() {
  // Only refresh if we're currently on the noisemaker page
  if (noisemaker_update_params_flag && page_is(UI_func_noisemaker)) {
    ui.draw_editors(true); // refresh all editors to show new values
    noisemaker_update_params_flag = false;
    TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("RAND"), "", TouchButton::BUTTON_ACTIVE);
  }
}
#else
FLASHMEM void UI_func_noisemaker(uint8_t param)
{
  if (LCDML.FUNC_setup())
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_l(back_text);
    setCursor_textGrid(1, 1);
    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("ONLY IN PSRAM FIRMWARE"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ;
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}
#endif







FLASHMEM void print_performance_name(int x, int y)
{
  display.setTextSize(1);
  display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
  // display.setCursor(CHAR_width_small * 36,   11 * (CHAR_height_small + 2) + 10);
  display.setCursor(x, y);
  print_formatted_number(configuration.sys.performance_number, 2);
  display.print(":");
  display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
  display.print("[");
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(seq.name);
  display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
  display.print("]");
  display.setTextSize(2);
}

FLASHMEM void sub_print_volume_pad(uint8_t in, uint8_t pos, uint8_t col);

bool wave_editor_skip_redraw_overview = false;

FLASHMEM void slice_editor_update_file_counts()
{
  if (fm.sample_source == 0) // source = SD CARD
  {
    sd_card_count_files_from_directory(PSTR("/DRUMS"));
  }
}

FLASHMEM void print_available_loop_options()
{
  if (fm.sample_source == 2 || fm.sample_source == 3 || fm.sample_source == 4)
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  else
    display.setTextColor(GREY2, COLOR_BACKGROUND);
  setCursor_textGrid_small(1, 4);
  display.print(F("LOOP START:"));
  setCursor_textGrid_small(1, 5);
  display.print(F("LOOP END:"));
  setCursor_textGrid_small(1, 6);
  display.print(F("LOOP TYPE:"));
}

FLASHMEM static uint8_t current_slice_count();
void slice_editor_draw_buttons(bool all = false);
extern bool loop_start_button, loop_end_button;             // touch.cpp
DMAMEM static bool slice_editor_leave_edit;                 // a button did one step: edit mode ends after it

FLASHMEM uint8_t get_current_sliced_sample_in_ui()
{
  uint8_t sel = 0;
  if (selected_slice_sample[0] == temp_int && selected_slice_sample[0] != 99)
    sel = 0;
  else if (selected_slice_sample[1] == temp_int && selected_slice_sample[1] != 99)
    sel = 1;

  return sel;
}

FLASHMEM void clear_slices()
{
  if (selected_slice_sample[get_current_sliced_sample_in_ui()] != 99)
  {
    for (uint8_t i = 0; i < 16; i++)
    {
      slice_start[get_current_sliced_sample_in_ui()][i] = 0;
      slice_end[get_current_sliced_sample_in_ui()][i] = 0;
    }
  }
}

FLASHMEM void fill_slices()
{
  if (selected_slice_sample[get_current_sliced_sample_in_ui()] != 99 && selected_slice_sample[get_current_sliced_sample_in_ui()] == temp_int)
  {
    for (uint8_t y = 0; y < num_slices[get_current_sliced_sample_in_ui()]; y++)
    {
      slice_start[get_current_sliced_sample_in_ui()][y] = (drum_config[temp_int].len / num_slices[get_current_sliced_sample_in_ui()]) * y;
      slice_end[get_current_sliced_sample_in_ui()][y] = (drum_config[temp_int].len / num_slices[get_current_sliced_sample_in_ui()]) * (y + 1);
    }
  }
}

FLASHMEM void print_slices_static_text()
{
  if (selected_slice_sample[get_current_sliced_sample_in_ui()] != 99 && selected_slice_sample[get_current_sliced_sample_in_ui()] == temp_int)
  {
    for (uint8_t y = 0; y < 4; y++)
    {
      setCursor_textGrid_small(26, y + 3);
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      display.print(PSTR("SLICE"));

      setCursor_textGrid_small(42, y + 3);
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      display.print("-");

    }
  }
}

FLASHMEM void print_updated_slices_text()
{
  if (selected_slice_sample[get_current_sliced_sample_in_ui()] != 99 && selected_slice_sample[get_current_sliced_sample_in_ui()] == temp_int)
  {
    char tmp[10];

    uint8_t i = 0;
    uint8_t field_offset = 0;

    if (generic_temp_select_menu > 13 + 8 + 8)  //this is not beautiful. I intended to make a full scrolling list, not paged, gave up after several hours due to high complexity
      field_offset = 4 + 4 + 4;
    else
      if (generic_temp_select_menu > 13 + 8)
        field_offset = 4 + 4;
      else
        if (generic_temp_select_menu > 13)
          field_offset = 4;

    for (uint8_t y = 0; y < 4; y++)
    {
      int slice_col;
      if ((y + field_offset) % 2 == 0)
        slice_col = ColorHSV((y + field_offset) * 22, 180, 254);
      else
        slice_col = ColorHSV((y + field_offset) * 22, 250, 180);

      setCursor_textGrid_small(32, y + 3);

      display.setTextColor(slice_col, COLOR_BACKGROUND);
      snprintf_P(tmp, sizeof(tmp), PSTR("%02d"), y + 1 + (field_offset));
      display.print(tmp);

      if (generic_temp_select_menu - 5 == i + 1 + (field_offset * 2) && global_edit_state)
        display.setTextColor(COLOR_SYSTEXT, RED);
      else if (generic_temp_select_menu - 5 == i + 1 + (field_offset * 2))
        display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
      else
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

      setCursor_textGrid_small(35, y + 3);
      snprintf_P(tmp, sizeof(tmp), PSTR("%06d"), slice_start[get_current_sliced_sample_in_ui()][y + field_offset]);
      display.print(tmp);

      i++;

      if (generic_temp_select_menu - 5 == i + 1 + (field_offset * 2) && global_edit_state)
        display.setTextColor(COLOR_SYSTEXT, RED);
      else if (generic_temp_select_menu - 5 == i + 1 + (field_offset * 2))
        display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
      else
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

      setCursor_textGrid_small(44, y + 3);
      snprintf_P(tmp, sizeof(tmp), PSTR("%06d"), slice_end[get_current_sliced_sample_in_ui()][y + field_offset]);
      display.print(tmp);
      i++;
    }
  }
  else  //is unsliced 
  {
    checkWebRemote();
    display.fillRect(155, 30, 156, 38, COLOR_BACKGROUND);
    display.console = false;
  }
}

FLASHMEM void draw_header_slice_editor()
{
  uint32_t len = 0;                             // samples
  bool reload = false;
  if (fm.sample_source == 2 || fm.sample_source == 3) //MSP
  {
    const auto& zone = msz[fm.sample_source - 2][temp_int];
    if (strlen(zone.filename) >= 2) {
      len = drum_config[zone.psram_entry_number].len;
      reload = len == 0;
    }
  }
  else
    len = drum_config[temp_int].len;
  char kb[16];
  snprintf(kb, sizeof(kb), PSTR("%4u KB"), (unsigned)((len + 511) / 512));
  pk_text(33 * CHAR_width_small, 10, kb, 8, GREY1, COLOR_BACKGROUND);
  pk_text(6, 180, reload ? PSTR("PLEASE RELOAD THIS SAMPLE IN MSP") : "", 50, RED, COLOR_BACKGROUND);
}

FLASHMEM void draw_waveform_slice_editor(uint8_t slice)
{
  const drum_config_t* sample = &drum_config[temp_int];
  uint8_t from = 0;
  uint8_t to = 0;

  if (slice == 99) //all
  {
    from = 0;
    to = num_slices[get_current_sliced_sample_in_ui()];
  }
  else
  {
    if (slice == 0)
      from = 0;
    else
      from = slice - 1;

    to = min((uint8_t)(slice + 2), num_slices[get_current_sliced_sample_in_ui()]);
  }

  print_slices_static_text();
  print_updated_slices_text();
  if (temp_int != selected_slice_sample[get_current_sliced_sample_in_ui()])
    drawSampleWaveform(0, 72, DISPLAY_WIDTH, 100, (int16_t*)sample->drum_data, sample->len, sample->numChannels, 0, DISPLAY_WIDTH, COLOR_SYSTEXT, GREY4);
  else
  {
    if (sample->len != 0)
    {
      const uint16_t xCoord = 0;
      const uint16_t yCoord = 72;
      const uint16_t w = DISPLAY_WIDTH;
      const uint16_t h = 100;

      for (uint8_t y = from; y < to; y++)
      {
        int slice_col;
        if (y % 2 == 0)
          slice_col = ColorHSV(y * 22, 180, 254);
        else
          slice_col = ColorHSV(y * 22, 250, 180);

        const uint16_t from = w * slice_start[get_current_sliced_sample_in_ui()][y] / sample->len;
        const uint16_t to = w * slice_end[get_current_sliced_sample_in_ui()][y] / sample->len;

        drawSampleWaveform(xCoord, yCoord, w, h, (int16_t*)sample->drum_data, sample->len, sample->numChannels, from, to, slice_col, GREY3);

        checkWebRemote();
        display.console = false;
        display.setCursor(from + 1, 164);          // the slice's note at its start
        display.setTextColor(slice_col, GREY3);

        if (get_current_sliced_sample_in_ui() == 0)
        {
          display.print(noteNames[(48 + y) % 12][0]);
          if (noteNames[(48 + y) % 12][1] != '\0')
          {
            display.print(noteNames[(48 + y) % 12][1]);
          }
          display.print(((48 + y) / 12) - 1);
        }
        else if (get_current_sliced_sample_in_ui() == 1)
        {
          display.print(noteNames[(48 + num_slices[0] + y) % 12][0]);
          if (noteNames[(48 + num_slices[0] + y) % 12][1] != '\0')
          {
            display.print(noteNames[(48 + num_slices[0] + y) % 12][1]);
          }
          display.print(((48 + num_slices[0] + y) / 12) - 1);
        }

      }
    }
    else // empty sample
    {
      checkWebRemote();
      display.fillRect(0, 72, DISPLAY_WIDTH, 100, GREY3);
      display.console = false;
      display.setCursor(118, 120);
      display.setTextColor(RED, GREY3);
      display.print(F("EMPTY SAMPLE SLOT"));
    }
  }
}

FLASHMEM void draw_waveform_loop_editor()
{  // LOOP for samples in MSP (MultiSamplePlayer)

  const drum_config_t* sample = &drum_config[msz[fm.sample_source - 2][temp_int].psram_entry_number];

  int slice_col = GREY1;
  if (sample->len != 0)
  {
    if (fm.sample_source == 2 || fm.sample_source == 3)
    {
      if (drum_config[msz[fm.sample_source - 2][temp_int].psram_entry_number].len != 0 && strlen(msz[fm.sample_source - 2][temp_int].filename) > 2)
      {
        const uint16_t xCoord = 0;
        const uint16_t yCoord = 72;
        const uint16_t w = DISPLAY_WIDTH;
        const uint16_t h = 100;
        const uint16_t sampleStartX = w * msz[fm.sample_source - 2][temp_int].loop_start / sample->len;
        const uint16_t sampleEndX = w * msz[fm.sample_source - 2][temp_int].loop_end / sample->len;
        //START
        drawSampleWaveform(xCoord, yCoord, w, h, (int16_t*)sample->drum_data, sample->len, sample->numChannels, xCoord, sampleStartX, slice_col, GREY2);

        //LOOP
        drawSampleWaveform(xCoord, yCoord, w, h, (int16_t*)sample->drum_data, sample->len, sample->numChannels, sampleStartX, sampleEndX, COLOR_SYSTEXT, RED);

        //END
        drawSampleWaveform(xCoord, yCoord, w, h, (int16_t*)sample->drum_data, sample->len, sample->numChannels, sampleEndX, w, slice_col, GREY2);
      }
    }
  }
}

// BACK, then LOOP START, LOOP END (samples of the MSP) or AUTO ALIGN, SLICES
// (PSRAM samples), the step of the encoder, the source, PLAY; only what changed
FLASHMEM void slice_editor_draw_buttons(bool all)
{
  DMAMEM static uint32_t shown[5];
  const bool msp_loop = fm.sample_source == 2 || fm.sample_source == 3;
  const uint8_t n = current_slice_count();
  const bool can_slice = n > 0 || selected_slice_sample[0] == 99 || selected_slice_sample[1] == 99;
  char buf[8];
  const uint32_t now[5] = {
    msp_loop ? 2u + loop_start_button : 4u + slices_autoalign,
    msp_loop ? 200u + loop_end_button : 100u + n * 2 + can_slice,
    slices_scrollspeed, fm.sample_source, n > 0 };
  for (uint8_t i = 0; i < 5; i++) {
    if (!all && shown[i] == now[i]) continue;
    shown[i] = now[i];
    const int x = GRID.X[i + 1], y = GRID.Y[5];
    if (i == 0 && msp_loop) TouchButton::drawButton(x, y, PSTR("LOOP"), PSTR("START"), loop_start_button ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
    else if (i == 0) TouchButton::drawButton(x, y, PSTR("AUTO"), PSTR("ALIGN"), slices_autoalign ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    else if (i == 1 && msp_loop) TouchButton::drawButton(x, y, PSTR("LOOP"), PSTR("END"), loop_end_button ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
    else if (i == 1) {
      snprintf(buf, sizeof(buf), PSTR("%u"), (unsigned)n);
      TouchButton::drawButton(x, y, PSTR("SLICES"), n ? buf : PSTR("OFF"), n ? TouchButton::BUTTON_ACTIVE : can_slice ? TouchButton::BUTTON_NORMAL : TouchButton::BUTTON_INACTIVE);
    }
    else if (i == 2) {
      snprintf(buf, sizeof(buf), PSTR("%u"), (unsigned)slices_scrollspeed);
      TouchButton::drawButton(x, y, PSTR("STEP"), buf, TouchButton::BUTTON_NORMAL);
    }
    else if (i == 3) TouchButton::drawButton(x, y, PSTR("SOURCE"), fm.sample_source == 2 ? PSTR("MSP 1") : fm.sample_source == 3 ? PSTR("MSP 2") : fm.sample_source == 4 ? PSTR("PSRAM") : PSTR("SD"), TouchButton::BUTTON_NORMAL);
    else TouchButton::drawButton(x, y, PSTR("PLAY"), n ? PSTR("SLICE") : PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
  }
  display.setTextSize(1);
}

FLASHMEM void print_sliced_status()
{
  setModeColor(1);
  setCursor_textGrid_small(44, 1);
  if (selected_slice_sample[0] != 99 && temp_int == selected_slice_sample[0])
  {
    display.print(F("SLICED1/2"));
  }
  else if (selected_slice_sample[0] != 99 && temp_int == selected_slice_sample[1])
  {
    display.print(F("SLICED2/2"));
  }
  else if (selected_slice_sample[0] != 99 && temp_int != selected_slice_sample[0])
  {
    display.print(F("NORMAL   "));
  }
  else if (selected_slice_sample[0] == 99)
  {
    display.print(F("NORMAL   "));
  }
  slice_editor_draw_buttons();
}

FLASHMEM void check_and_print_sliced_message()
{
  if (num_slices[0] != 0 && selected_slice_sample[0] != temp_int && selected_slice_sample[0] != 99 &&
    num_slices[1] != 0 && selected_slice_sample[1] != temp_int && selected_slice_sample[1] != 99)
  {
    setCursor_textGrid_small(1, 18);
    display.setTextColor(COLOR_SYSTEXT, RED);
    display.print(F("SLICED SAMPLES ARE CURRENTLY ASSIGNED TO: "));
    display.print(selected_slice_sample[0] + 1);
    display.print(F(" AND "));
    display.print(selected_slice_sample[1] + 1);
  }
}

FLASHMEM void draw_scrollbar_slice_editor()
{
  if (current_slice_count() > 0)
    drawScrollbar(DISPLAY_WIDTH - CHAR_width_small * 2 - 3, CHAR_height_small * 3 + 6, 4, current_slice_count() * 2, generic_temp_select_menu - 6, 10);
}

extern void  assign_free_slices_or_increment();

// slices of the sample on the page (0: it is not sliced)
FLASHMEM static uint8_t current_slice_count()
{
  const uint8_t s = get_current_sliced_sample_in_ui();
  return selected_slice_sample[s] == temp_int ? min(num_slices[s], (uint8_t)16) : 0;
}

// move the start or the end of a slice: it stays inside the sample, start
// before end; with AUTO ALIGN the neighbour's border moves along
FLASHMEM static void move_slice_border(uint8_t i, bool is_end, int32_t delta)
{
  const uint8_t s = get_current_sliced_sample_in_ui();
  const uint8_t n = current_slice_count();
  if (i >= n) return;
  uint32_t* const st = slice_start[s];
  uint32_t* const en = slice_end[s];
  const int32_t len = drum_config[temp_int].len;
  int32_t lo, hi, v;
  if (is_end) {
    const bool joined = slices_autoalign && i + 1 < n;
    lo = (int32_t)st[i] + 1;
    hi = joined ? (int32_t)en[i + 1] - 1 : len;
    v = (int32_t)en[i] + delta;
    if (v > hi) v = hi;
    if (v < lo) v = lo;
    if (v > len) v = len;
    en[i] = v;
    if (joined) st[i + 1] = v;
  }
  else {
    const bool joined = slices_autoalign && i > 0;
    lo = joined ? (int32_t)st[i - 1] + 1 : 0;
    hi = (int32_t)en[i] - 1;
    v = (int32_t)st[i] + delta;
    if (v > hi) v = hi;
    if (v < lo) v = lo;
    st[i] = v;
    if (joined) en[i - 1] = v;
  }
}

FLASHMEM void print_empty_loop()
{
  setModeColor(3);
  show_no_grid(4 * 11 - 5, CHAR_width_small * 13, 7, "0");
  setModeColor(4);
  show_no_grid(5 * 11 - 5, CHAR_width_small * 13, 7, "0");
  setModeColor(5);
  setCursor_textGrid_small(13, 6);
  display.print(F("NONE    "));
}

FLASHMEM void print_loop_data()
{
  if (fm.sample_source == 2 || fm.sample_source == 3)
  { //MSP 1 or 2
    if (strlen(msz[fm.sample_source - 2][temp_int].filename) > 0)
    {
      setModeColor(3);
      show_no_grid(4 * 11 - 5, CHAR_width_small * 13, 7, msz[fm.sample_source - 2][temp_int].loop_start);
      setModeColor(4);
      show_no_grid(5 * 11 - 5, CHAR_width_small * 13, 7, msz[fm.sample_source - 2][temp_int].loop_end);
      setModeColor(5);
      setCursor_textGrid_small(13, 6);
      if (msz[fm.sample_source - 2][temp_int].loop_type == 0)
        display.print(F("NO LOOP "));
      else    if (msz[fm.sample_source - 2][temp_int].loop_type == 1)
        display.print(F("REPEAT  "));
      else    if (msz[fm.sample_source - 2][temp_int].loop_type == 2)
        display.print(F("PINGPONG"));
      else
        display.print(F("NONE    "));
    }
    else
    { //MSP but empty slot
      print_empty_loop();
    }
  }
  else
  { //psram - no loops
    print_empty_loop();
  }
}

extern bool slices_autoalign;
extern void previewWavSliceEditor();
FLASHMEM void draw_waveform_loop_editor();

// the encoder edits the loop start / end (again: done)
FLASHMEM static void slice_editor_edit_loop(bool end)
{
  const bool on = !(end ? loop_end_button : loop_start_button);
  loop_start_button = on && !end;
  loop_end_button = on && end;
  global_edit_state = on;
  generic_temp_select_menu = end ? 4 : 3;
}

FLASHMEM static void handle_touchscreen_slice_editor()
{
  int16_t x, y;
  if (!pk_tap(x, y)) return;
  const bool msp_loop = fm.sample_source == 2 || fm.sample_source == 3;
  if (pk_on_button(x, y, 5, 5)) previewWavSliceEditor();
  else if (pk_on_button(x, y, 1, 5) || pk_on_button(x, y, 2, 5)) {
    const bool right = x >= GRID.X[2];
    if (msp_loop) {
      slice_editor_edit_loop(right);
      print_loop_data();
    }
    else if (fm.sample_source != 4) return;
    else if (right) assign_free_slices_or_increment();
    else slices_autoalign = !slices_autoalign;
  }
  else if (pk_on_button(x, y, 3, 5)) slices_scrollspeed = slices_scrollspeed >= 512 ? 1 : slices_scrollspeed * 2;
#ifdef COMPILE_FOR_PSRAM
  else if (pk_on_button(x, y, 4, 5)) {                       // PSRAM, MSP 1, MSP 2
    loop_start_button = loop_end_button = false;
    generic_temp_select_menu = 2;
    global_edit_state = true;
    if (fm.sample_source == 4) {                             // (one step down, the encoder clamps at 2)
      fm.sample_source = 2 + 1;
      encoderDir[ENC_R].Up(true);
      LCDML.BT_up();
    }
    else {
      encoderDir[ENC_R].Down(true);
      LCDML.BT_down();
    }
    slice_editor_leave_edit = true;
    return;
  }
#endif
  else if (y < 23) {                                         // the sample: left / right half = the one before / after
    loop_start_button = loop_end_button = false;
    generic_temp_select_menu = 0;
    global_edit_state = true;
    if (x < DISPLAY_WIDTH / 2) {
      encoderDir[ENC_R].Up(true);
      LCDML.BT_up();
    }
    else {
      encoderDir[ENC_R].Down(true);
      LCDML.BT_down();
    }
    slice_editor_leave_edit = true;
    return;
  }
  else if (y >= 72 && y < 172 && current_slice_count() > 0 && fm.sample_source == 4) {    // a slice: select and play it
    const uint8_t s = get_current_sliced_sample_in_ui();
    const uint32_t pos = (uint64_t)drum_config[temp_int].len * x / DISPLAY_WIDTH;
    for (uint8_t i = 0; i < current_slice_count(); i++)
      if (pos >= slice_start[s][i] && pos < slice_end[s][i]) {
        generic_temp_select_menu = 6 + i * 2;
        previewWavSliceEditor();
        draw_scrollbar_slice_editor();
        break;
      }
  }
  slice_editor_draw_buttons();
}

FLASHMEM void UI_func_slice_editor(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    // setup function
    registerTouchHandler(handle_touchscreen_slice_editor);

#ifdef COMPILE_FOR_PROGMEM
    fm.sample_source = 0;
#endif

#ifdef COMPILE_FOR_SDCARD
    fm.sample_source = 0;
#endif

#ifdef COMPILE_FOR_PSRAM
    fm.sample_source = 4;
#endif

    if (selected_slice_sample[0] != 99) {
      temp_int = selected_slice_sample[0];
    }
    else {
      temp_int = 0;
    }

    fm.psram_sum_files = 0;
    fm.sd_sum_files = 0;
    global_edit_state = 0;
    generic_temp_select_menu = 0;
    encoderDir[ENC_R].reset();
    loop_start_button = loop_end_button = slice_editor_leave_edit = false;
    pk_armed = false;
    display.fillScreen(COLOR_BACKGROUND);
    pk_text(6, 1, PSTR("SLICE + LOOP EDITOR"), 24, RED, COLOR_BACKGROUND);
    pk_fill(0, 21, DISPLAY_WIDTH, 2, COLOR_PITCHSMP);
    pk_text(6, 10, PSTR("SAMPLE"), 6, COLOR_SYSTEXT, COLOR_BACKGROUND);
    TouchButton::drawButton(GRID.X[0], GRID.Y[5], "GO", back_text, TouchButton::BUTTON_NORMAL);
    setCursor_textGrid_small(1, 3);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("SOURCE:"));
    slice_editor_draw_buttons(true);

    slice_editor_update_file_counts();
    print_available_loop_options();
    draw_header_slice_editor();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    // moving the cursor and pushing do not change the waveform
    bool draw_wave = !e.pressed && !(e.turned && global_edit_state == 0);
    if (e.turned) {
      if (global_edit_state == 0)
      {
        if (fm.sample_source == 2 || fm.sample_source == 3) {
          generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 5);
        }
        else if (fm.sample_source == 4) {
          generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 5 + (current_slice_count() * 2));
        }
        else {
          generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 2);
        }
      }
      else if (global_edit_state == 1 && generic_temp_select_menu == 0)
      {
        stop_all_drum_slots();
        if (fm.sample_source == 0) {
          temp_int = constrain(temp_int + e.dir, 0, fm.sd_sum_files - 1);
        }
        else if (fm.sample_source == 1) {
          temp_int = constrain(temp_int + e.dir, 0, fm.psram_sum_files - 1);
        }
        else if (fm.sample_source == 2 || fm.sample_source == 3) {//MSP
          temp_int = constrain(temp_int + e.dir, 0, 7);
        }
        else if (fm.sample_source == 4) {
          temp_int = constrain(temp_int + e.dir, 0, NUM_DRUMSET_CONFIG - 2);
          print_sliced_status();
        }
        draw_header_slice_editor();

      }
      else if (global_edit_state == 1 && generic_temp_select_menu == 1)
      {
        stop_all_drum_slots();
        if (fm.sample_source == 4)
        {
          assign_free_slices_or_increment();
        }
      }
      else if (global_edit_state == 1 && generic_temp_select_menu == 2)
      {
        stop_all_drum_slots();

#ifdef COMPILE_FOR_PROGMEM
        fm.sample_source = 0;
#endif

#ifdef COMPILE_FOR_SDCARD
        fm.sample_source = 0;
#endif

#ifdef COMPILE_FOR_PSRAM
        fm.sample_source = constrain(fm.sample_source + e.dir, 2, 4);
        if (fm.sample_source == 2 || fm.sample_source == 3)
        {
          if (temp_int > 7) {
            temp_int = 7;
          }
          checkWebRemote();
          display.fillRect(155, 30, 156, 38, COLOR_BACKGROUND);
          display.console = false;
        }
        // fm.sample_source = 4;
        draw_header_slice_editor();
#endif

        slice_editor_update_file_counts();
        print_available_loop_options();
        if (fm.sample_source != menuhelper_previous_val)
        {
          menuhelper_previous_val = fm.sample_source;
        }
      }

      else if (global_edit_state == 1 && generic_temp_select_menu == 3 && fm.sample_source > 1 && fm.sample_source < 4)  // loop start
      {
        stop_all_drum_slots();
        if (LCDML.BT_checkDown())
        {
          if (msz[fm.sample_source - 2][temp_int].loop_start < drum_config[msz[fm.sample_source - 2][temp_int].psram_entry_number].len)
            msz[fm.sample_source - 2][temp_int].loop_start = msz[fm.sample_source - 2][temp_int].loop_start + slices_scrollspeed;
        }
        else if (LCDML.BT_checkUp())
        {
          if (msz[fm.sample_source - 2][temp_int].loop_start > 0)
            msz[fm.sample_source - 2][temp_int].loop_start = msz[fm.sample_source - 2][temp_int].loop_start - slices_scrollspeed;
        }
        if (msz[fm.sample_source - 2][temp_int].loop_end <= msz[fm.sample_source - 2][temp_int].loop_start)
          msz[fm.sample_source - 2][temp_int].loop_end = msz[fm.sample_source - 2][temp_int].loop_start + 1;
        if (msz[fm.sample_source - 2][temp_int].loop_start < 0)
          msz[fm.sample_source - 2][temp_int].loop_start = 0;
      }
      else if (global_edit_state == 1 && generic_temp_select_menu == 4 && fm.sample_source > 1 && fm.sample_source < 4) //loop end
      {
        stop_all_drum_slots();
        if (LCDML.BT_checkDown())
        {
          if (msz[fm.sample_source - 2][temp_int].loop_end < drum_config[msz[fm.sample_source - 2][temp_int].psram_entry_number].len)
            msz[fm.sample_source - 2][temp_int].loop_end = msz[fm.sample_source - 2][temp_int].loop_end + slices_scrollspeed;
        }
        else if (LCDML.BT_checkUp())
        {
          if (msz[fm.sample_source - 2][temp_int].loop_end > 1)
            msz[fm.sample_source - 2][temp_int].loop_end = msz[fm.sample_source - 2][temp_int].loop_end - slices_scrollspeed;
        }
        if (msz[fm.sample_source - 2][temp_int].loop_end <= msz[fm.sample_source - 2][temp_int].loop_start)
          msz[fm.sample_source - 2][temp_int].loop_start = msz[fm.sample_source - 2][temp_int].loop_end - 1;
        if (msz[fm.sample_source - 2][temp_int].loop_start < 0 || msz[fm.sample_source - 2][temp_int].loop_start>msz[fm.sample_source - 2][temp_int].loop_end)
          msz[fm.sample_source - 2][temp_int].loop_start = 0;
        if (msz[fm.sample_source - 2][temp_int].loop_end <= 1)
          msz[fm.sample_source - 2][temp_int].loop_end = 1;
      }
      else if (global_edit_state == 1 && generic_temp_select_menu == 5 && fm.sample_source > 1 && fm.sample_source < 4)
      {
        stop_all_drum_slots();
        msz[fm.sample_source - 2][temp_int].loop_type = constrain(msz[fm.sample_source - 2][temp_int].loop_type + e.dir, 0, 2);
      }
      else if (global_edit_state == 1 && generic_temp_select_menu > 5)
      {
        const uint8_t border = generic_temp_select_menu - 6;     // start, end of slice 1, 2, ...
        move_slice_border(border / 2, border & 1, (int32_t)e.dir * slices_scrollspeed);
        draw_wave = false;                                       // only this slice and its neighbours
        draw_waveform_slice_editor((generic_temp_select_menu - 6) / 2);
      }
    }
    if (slice_editor_leave_edit) {
      slice_editor_leave_edit = false;
      global_edit_state = false;
    }
    if (e.pressed)// handle button presses during menu >>>>>>>>>>>>>>>>
    {
      stop_all_drum_slots();
      global_edit_state = !global_edit_state;
      loop_start_button = global_edit_state && generic_temp_select_menu == 3;
      loop_end_button = global_edit_state && generic_temp_select_menu == 4;
    }
    // button check end <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

    display.setTextSize(1);
    setCursor_textGrid_small(9, 1);
    setModeColor(0);
    print_formatted_number(temp_int + 1, 3);

    if (fm.sample_source == 2 || fm.sample_source == 3)
    {
      if (strlen(msz[fm.sample_source - 2][temp_int].filename) < 2)
      {
        show_smallfont_noGrid(CHAR_height_small + 2, CHAR_width_small * 14, 16, PSTR("EMPTY  "));
        checkWebRemote();
        display.fillRect(0, 72, DISPLAY_WIDTH, 100, GREY3);
        display.console = false;
      }
      else {
        show_smallfont_noGrid(CHAR_height_small + 2, CHAR_width_small * 14, 16, msz[fm.sample_source - 2][temp_int].filename);
      }
    }

    else {//psram
      show_smallfont_noGrid(CHAR_height_small + 2, CHAR_width_small * 14, 16, drum_config[temp_int].name);
    }

    print_sliced_status();

    setModeColor(2);
    setCursor_textGrid_small(10, 3);
    if (fm.sample_source == 0)
      display.print(F("SD - CARD"));
    else if (fm.sample_source == 1)
      display.print(F("UNUSED    "));
    else if (fm.sample_source == 2)
      display.print(F("MSP #1   "));
    else if (fm.sample_source == 3)
      display.print(F("MSP #2   "));
    else if (fm.sample_source == 4)
      display.print(F("PSRAM    "));

    print_loop_data();

    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
#if defined(COMPILE_FOR_PROGMEM) || defined(COMPILE_FOR_PSRAM)

    if (draw_wave) {
      if (fm.sample_source == 4) {// PSRAM    
        draw_waveform_slice_editor(99);
      }
      else if (fm.sample_source == 2 || fm.sample_source == 3) {//MSP
        draw_waveform_loop_editor();
      }
    }

    if (fm.sample_source == 4)
    {
      draw_scrollbar_slice_editor();
      print_updated_slices_text();
    }
#endif
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

// FLASHMEM void print_content_type()
// {
//   set_pattern_content_type_color(seq.active_pattern);
//   display.setTextSize(1);
//   if (seq.content_type[seq.active_pattern] == 0)
//     display.print(F("Drum/Smp."));
//   else if (seq.content_type[seq.active_pattern] == 1)
//     display.print(F("Instr.   "));
//   else if (seq.content_type[seq.active_pattern] == 2)
//     display.print(F("Chord/Arp"));
//   else if (seq.content_type[seq.active_pattern] == 3)
//     display.print(F("smpSlices"));
//   display.setTextColor(GREY1, COLOR_BACKGROUND);
// }

// FLASHMEM void print_edit_mode()
// {
//   display.setTextSize(1);
//   display.setCursor(136 - 12, 71 - 17);

//   if (page_is(UI_func_seq_vel_editor))
//   {

//     if (seq.menu < 19)
//     {
//       display.setTextColor(COLOR_SYSTEXT, PINK);
//       display.print(F("VEL./CHORDS"));
//     }
//   }
//   else if (page_is(UI_func_seq_pattern_editor))
//   {
//     display.setTextColor(COLOR_BACKGROUND, MIDDLEGREEN);
//     display.print(F("NOTE EDITOR"));
//   }
//   display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//   display.setTextSize(2);
// }

// FLASHMEM void sub_set_color_print_track_step_detailed(uint8_t i, uint8_t currentstep)
// {
//   if (i > 15 - seq.pattern_len_dec && i != currentstep)  //above current pattern length setting
//     display.setTextColor(GREY3, COLOR_BACKGROUND);
//   else if (i == currentstep && i > 15 - seq.pattern_len_dec)
//     display.setTextColor(COLOR_BACKGROUND, GREY3);
//   else if (i == currentstep)
//     display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
//   else
//     display.setTextColor(GREY1, COLOR_BACKGROUND);

// }

// FLASHMEM void print_track_steps_detailed(int xpos, int ypos, uint8_t currentstep, bool init, bool allsteps)
// {
//   if (seq.cycle_touch_element == 0) // touch keyboard is off
//   {
//     // bool init = only print static content one time. if true, print the static content
//     // allsteps ==  print all lines , allsteps == false print just the current step +-1 steps
//     uint8_t i = 0;
//     uint8_t laststep = 16;
//     int y = 0;
//     int x = 0;

//     display.setTextSize(1);
//     display.setTextColor(GREY2, COLOR_BACKGROUND);
//     display.setCursor(xpos, ypos);

//     if (allsteps == false)
//     {
//       if (currentstep == 0)
//         laststep = 2;
//       else if (currentstep == 15)
//       {
//         i = 14;
//         laststep = 16;
//       }
//       else
//       {
//         i = currentstep - 1;
//         laststep = currentstep + 2;
//       }
//     }

//     while (i < laststep)
//     {
//       x = xpos;
//       y = ypos + 10 + i * (CHAR_height_small + 2);

//       if (init)
//       { // only needs to be drawn at first run

//         if (i % 4 == 0)
//           display.setTextColor(GREY1, COLOR_BACKGROUND);
//         else
//           display.setTextColor(MIDDLEGREEN, COLOR_BACKGROUND);
//         display.setCursor(x, y);
//         print_formatted_number(i + 1, 2);
//       }
//       // Short Name
//       sub_set_color_print_track_step_detailed(i, currentstep);

//       display.setCursor(CHAR_width_small * 4, y);

//       if (seq.vel[seq.active_pattern][i] > 209) // it is a pitched Drum Sample
//       {
//         seq_print_current_note_from_step(i);
//       }
//       else
//       {
//         display.print(seq_find_shortname_in_track(i, seq.active_pattern)[0]);
//       }
//       // Data values
//       sub_set_color_print_track_step_detailed(i, currentstep);
//       display.setCursor(CHAR_width_small * 7, y);
//       print_formatted_number(seq.note_data[seq.active_pattern][i], 3);

//       // Velocity values
//       sub_set_color_print_track_step_detailed(i, currentstep);
//       display.setCursor(CHAR_width_small * 12, y);
//       print_formatted_number(seq.vel[seq.active_pattern][i], 3);

//       // Long Name / Note
//       if (i > 15 - seq.pattern_len_dec && i != currentstep)  //above current pattern length setting
//         display.setTextColor(GREY3, COLOR_BACKGROUND);
//       else if (i == currentstep && i > 15 - seq.pattern_len_dec)
//         display.setTextColor(COLOR_BACKGROUND, GREY3);
//       else if (i == currentstep)
//         display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
//       else
//         set_pattern_content_type_color(seq.active_pattern);

//       display.setCursor(CHAR_width_small * 17, y);

//       if (seq.content_type[seq.active_pattern] == 0 || seq.content_type[seq.active_pattern] == 3) // Drum Track or Slice Track
//       {
//         if (seq.vel[seq.active_pattern][i] > 209 && seq.content_type[seq.active_pattern] == 0) // it is a pitched Drum Sample
//         {
//           show_smallfont_noGrid(y, CHAR_width_small * 17, 10, basename(drum_config[seq.vel[seq.active_pattern][i] - 210].name));
//         }
//         else  if (seq.content_type[seq.active_pattern] == 3 && selected_slice_sample[0] != 99) // it is a Slice
//         {
//           if (seq.note_data[seq.active_pattern][i] - 48 >= 0 && seq.note_data[seq.active_pattern][i] - 48 <= num_slices[0] + num_slices[1])
//           {
//             if (seq.note_data[seq.active_pattern][i] - 48 < num_slices[0])
//               show_smallfont_noGrid(y, CHAR_width_small * 17, 10, drum_config[selected_slice_sample[0]].name);
//             else if (seq.note_data[seq.active_pattern][i] - 48 <= num_slices[0] + num_slices[1])
//               show_smallfont_noGrid(y, CHAR_width_small * 17, 10, drum_config[selected_slice_sample[1]].name);
//             display.print(" #");
//             if (seq.note_data[seq.active_pattern][i] - 48 < num_slices[0])
//               display.print(seq.note_data[seq.active_pattern][i] - 48 + 1);
//             else
//               display.print(seq.note_data[seq.active_pattern][i] - 48 - num_slices[0] + 1);
//           }
//         }
//         else // else it is a regular Drum Sample
//           show_smallfont_noGrid(y, CHAR_width_small * 17, 10, get_drum_name_from_note(seq.note_data[seq.active_pattern][i]));
//       }
//       else if (seq.content_type[seq.active_pattern] > 0 && seq.content_type[seq.active_pattern] != 3) // Inst Track or Chord or Arp
//       {
//         display.setCursor(x + CHAR_width_small * 17, y);
//         if (seq.note_data[seq.active_pattern][i] != 0)
//         {
//           if (seq.note_data[seq.active_pattern][i] == 130) // it is a latched note
//           {
//             if (i == currentstep) {
//               display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
//             }
//             else {
//               display.setTextColor(GREEN, COLOR_BACKGROUND);
//             }
//             display.write(0x7E);
//             display.print("LATCH"); // Tilde Symbol for latched note
//           }
//           else
//           {
//             display.print(noteNames[seq.note_data[seq.active_pattern][i] % 12][0]);
//             if (noteNames[seq.note_data[seq.active_pattern][i] % 12][1] != '\0')
//             {
//               display.print(noteNames[seq.note_data[seq.active_pattern][i] % 12][1]);
//             }
//             if (seq.vel[seq.active_pattern][i] < 200) // print octave is not a chord
//             {
//               display.print((seq.note_data[seq.active_pattern][i] / 12) - 1);
//             }
//             if (seq.vel[seq.active_pattern][i] > 199) // is a chord
//             {
//               display.print(" ");
//               print_chord_name(i);
//             }
//           }
//         }
//       }
//       while (display.getCursorX() < CHAR_width_small * 32)
//       {
//         sub_set_color_print_track_step_detailed(i, currentstep);
//         display.print(" ");
//       }
//       i++;
//     }
//     display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//     display.setTextSize(2);
//   }
// }

// FLASHMEM void seq_sub_pattern_editor_print_slicename_toprow()
// {
//   uint8_t sel = 0;

//   display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
//   if (activeSample - 30 < num_slices[0])
//     sel = 0;
//   else
//   {
//     sel = 1;
//   }

//   if (seq.menu == 0)
//   {
//     show(0, 1, 6, basename(drum_config[selected_slice_sample[sel]].name));
//     display.print("#");

//     if (activeSample - 30 >= 0 && activeSample - 30 < num_slices[0] + num_slices[1])
//     {
//       if (activeSample - 30 >= num_slices[0]) // sliced sample2
//         print_formatted_number(activeSample - 30 - num_slices[0] + 1, 2);//display slice numbers from 1-xx not from 0-xx
//       else  // sliced sample1 
//         print_formatted_number(activeSample - 30 + 1, 2);//display slice numbers from 1-xx not from 0-xx
//     }
//   }
//   else
//   {
//     if (seq.note_data[seq.active_pattern][seq.menu - 3] - 48 >= 0 && seq.note_data[seq.active_pattern][seq.menu - 3] - 48 < num_slices[0])
//     {
//       show(0, 1, 6, basename(drum_config[selected_slice_sample[0]].name));
//       display.print("#");
//       print_formatted_number(seq.note_data[seq.active_pattern][seq.menu - 3] - 48 + 1, 2);
//     }
//     else  if (seq.note_data[seq.active_pattern][seq.menu - 3] - 48 >= 0 && seq.note_data[seq.active_pattern][seq.menu - 3] - 48 - num_slices[0] < num_slices[0] + num_slices[1])
//     {
//       show(0, 1, 6, basename(drum_config[selected_slice_sample[1]].name));
//       display.print("#");
//       print_formatted_number(seq.note_data[seq.active_pattern][seq.menu - 3] - 48 - num_slices[0] + 1, 2);
//     }
//   }
// }

// FLASHMEM void seq_sub_velocity_editor_print_slicename_toprow()
// {
//   display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
//   if (seq.note_data[seq.active_pattern][seq.menu - 1] - 48 >= 0 && seq.note_data[seq.active_pattern][seq.menu - 1] - 48 < num_slices[0])
//   {
//     show(0, 6, 5, basename(drum_config[selected_slice_sample[0]].name));
//     display.print("#");
//     print_formatted_number(seq.note_data[seq.active_pattern][seq.menu - 1] - 48 + 1, 2);
//   }
//   else  if (seq.note_data[seq.active_pattern][seq.menu - 1] - 48 >= 0 && seq.note_data[seq.active_pattern][seq.menu - 1] - 48 - num_slices[0] < num_slices[0] + num_slices[1])
//   {
//     show(0, 6, 5, basename(drum_config[selected_slice_sample[1]].name));
//     display.print("#");
//     print_formatted_number(seq.note_data[seq.active_pattern][seq.menu - 1] - 48 - num_slices[0] + 1, 2);
//   }
// }

// FLASHMEM void print_seq_step_slicename_textonly()
// {
//   char name[10];
//   if (seq.note_data[seq.active_pattern][seq.menu - 3] - 48 >= 0 && seq.note_data[seq.active_pattern][seq.menu - 3] - 48 < num_slices[0])
//   {
//     snprintf_P(name, 6, PSTR("%s"), basename(drum_config[selected_slice_sample[0]].name));
//     display.print(name);
//     display.print("#");
//     print_formatted_number(seq.note_data[seq.active_pattern][seq.menu - 3] - 48 + 1, 2);
//   }
//   else  if (seq.note_data[seq.active_pattern][seq.menu - 3] - 48 >= 0 && seq.note_data[seq.active_pattern][seq.menu - 3] - 48 - num_slices[0] < num_slices[0] + num_slices[1])
//   {
//     snprintf_P(name, 6, PSTR("%s"), basename(drum_config[selected_slice_sample[1]].name));
//     display.print(name);
//     display.print("#");
//     print_formatted_number(seq.note_data[seq.active_pattern][seq.menu - 3] - 48 - num_slices[0] + 1, 2);
//   }
// }

// FLASHMEM void print_active_slice_textonly()
// {
//   char name[10];
//   uint8_t sel = 0;

//   if (activeSample - 30 < num_slices[0])
//     sel = 0;
//   else
//   {
//     sel = 1;
//   }

//   snprintf_P(name, 6, PSTR("%s"), basename(drum_config[selected_slice_sample[sel]].name));
//   display.print(name);
//   display.print("#");

//   if (activeSample - 30 >= 0 && activeSample - 30 < num_slices[0] + num_slices[1])
//   {
//     if (activeSample - 30 >= num_slices[0]) // sliced sample2
//       print_formatted_number(activeSample - 30 - num_slices[0] + 1, 2);//display slice numbers from 1-xx not from 0-xx
//     else  // sliced sample1 
//       print_formatted_number(activeSample - 30 + 1, 2);//display slice numbers from 1-xx not from 0-xx
//   }
// }

// FLASHMEM void _velocity_editor_change_pattern()
// {
//   display.setTextSize(2);
//   if (seq.active_function != 99)
//     display.setTextColor(RED, COLOR_BACKGROUND);
//   else
//     display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//   setCursor_textGrid(14, 0);
//   display.print("[");
//   print_formatted_number(seq.active_pattern, 2);
//   display.print("]");
//   setCursor_textGrid(0, 1);
//   seq_printAllSeqSteps();
//   seq_printAllVelocitySteps();
//   if (seq.content_type[seq.active_pattern] == 0 || seq.content_type[seq.active_pattern] == 3) // Drum Mode or Slices
//   {
//     if (seq.note_editor_view != 0)
//     {
//       seq.note_editor_view = 0;
//       if (seq.cycle_touch_element == 0) // touch keyboard is off
//         border3_clear();

//       print_track_steps_detailed(0, CHAR_height * 4 + 3, 254, true, true);
//     }
//     else
//       print_track_steps_detailed(0, CHAR_height * 4 + 3, 254, false, true);
//   }
//   else
//   {
//     if (seq.note_editor_view != 1)
//     {
//       seq.note_editor_view = 1;
//       if (seq.cycle_touch_element == 0) // touch keyboard is off
//         border3_clear();
//       if (seq.cycle_touch_element != 1)
//         print_single_pattern_pianoroll_in_pattern_editor(0, DISPLAY_HEIGHT, seq.active_pattern, seq.menu - 3, true);
//     }
//     else if (seq.active_function == 99)
//     {
//       if (seq.cycle_touch_element != 1)
//         print_single_pattern_pianoroll_in_pattern_editor(0, DISPLAY_HEIGHT, seq.active_pattern, seq.menu - 3, false);
//     }
//   }
// }

// FLASHMEM void UI_func_seq_vel_editor(uint8_t param)
// {
//   char tmp[5];
//   uint8_t prev_option = 99; // avoid screen flicker at start / end of menu options
//   if (LCDML.FUNC_setup())   // ****** SETUP *********
//   {
//     // setup function
//     registerTouchHandler(handle_touchscreen_pattern_editor);
//     registerScope(216, 0, button_size_x * CHAR_width_small, 50, true); // only draw when seq running
//     virtual_keyboard_smart_preselect_mode();
//     if (seq.cycle_touch_element != 1)
//       draw_button_on_grid(45, 16, "", "", 0); // clear button
//     if (seq.menu_status != 1)
//     {
//       display.fillScreen(COLOR_BACKGROUND);
//       seq_pattern_editor_update_dynamic_elements();
//     }
//     encoderDir[ENC_R].reset();
//     print_edit_mode();
//     seq.menu = 1;
//     print_shortcut_navigator();
//     display.setTextSize(2);
//     display.fillRect(0, 3 * CHAR_height + 17, 212, 8, COLOR_BACKGROUND);
//     setCursor_textGrid(14, 0);
//     display.setTextColor(GREY2, COLOR_BACKGROUND);
//     display.print("[");
//     setCursor_textGrid(15, 0);
//     print_formatted_number(seq.active_pattern, 2);
//     setCursor_textGrid(17, 0);
//     display.print("]");
//     if (seq.menu_status != 1)
//     {
//       display.setCursor(0, CHAR_height * 3 + 3);
//       display.setTextSize(1);
//       display.setTextColor(GREY1, COLOR_BACKGROUND);
//       display.print(F("CONT.TYPE:"));
//       display.setCursor(11 * CHAR_width_small, CHAR_height * 3 + 3);
//       print_content_type();
//       seq_printAllVelocitySteps();
//     }
//     display.setTextSize(2);
//     seq_printAllSeqSteps();

// #if defined APC
//     if (APC_MODE == APC_PATTERN_EDITOR)
//       apc_fader_control(0, 0);
// #endif

//   }
//   if (LCDML.FUNC_loop()) // ****** LOOP *********
//   {
//     const EncoderEvents e = getEncoderEvents(ENC_R);
//     if (e.turned) {
//       if (seq.active_function == 99)
//       {
//         if (e.down) {
//           prev_menu_item = seq.menu;
//           seq.menu = constrain(seq.menu + 1, 0, 17);
//           pattern_editor_play_current_step(seq.menu - 1);
//         }
//         else { // up
//           if (seq.menu == 0)
//           {
//             seq.menu_status = 2;
//             LCDML.OTHER_jumpToFunc(UI_func_seq_pattern_editor);
//           }
//           else
//           {
//             seq.menu_status = 0;
//             seq.menu = constrain(seq.menu - 1, 0, 17);
//             pattern_editor_play_current_step(seq.menu - 1);
//           }
//         }
//       }
//       else if (seq.active_function == 0 && seq.menu == 0)
//       {
//         seq.active_pattern = constrain(seq.active_pattern + e.dir * 1, 0, NUM_SEQ_PATTERN - 1);
//         display.setCursor(11 * CHAR_width_small, CHAR_height * 3 + 3);
//         print_content_type();
//         virtual_keyboard_smart_preselect_mode();
//         update_latch_button();
//       }
//       else if (seq.active_function == 0 && seq.menu > 0 && seq.menu < 17)
//       {
//         if (seq.note_data[seq.active_pattern][seq.menu - 1] > 0)
//         {
//           if (seq.vel[seq.active_pattern][seq.menu - 1] < 210) // it is a normal sample
//           {
//             if ((seq.active_function == 0 && seq.content_type[seq.active_pattern] < 2) || (seq.active_function == 0 && seq.content_type[seq.active_pattern] == 3))
//             { // if is Drum or normal Instrument Track
//               seq.vel[seq.active_pattern][seq.menu - 1] = constrain(seq.vel[seq.active_pattern][seq.menu - 1] + e.dir * ENCODER[ENC_R].speed(), 0, 127);
//             }
//             else if (seq.active_function == 0 && seq.content_type[seq.active_pattern] > 1)
//             { // is in Chord or Arp Mode
//               seq.vel[seq.active_pattern][seq.menu - 1] = constrain(seq.vel[seq.active_pattern][seq.menu - 1] + e.dir * 1, 200, 205);
//             }
//           }
//           else
//           {
//             seq.vel[seq.active_pattern][seq.menu - 1] = constrain(seq.vel[seq.active_pattern][seq.menu - 1] + e.dir * 1, 210, 217);
//           }
//         }
//       }
//       else if (seq.active_function == 0 && seq.menu == 17) // edit content type of current pattern
//       {
//         prev_option = seq.note_editor_view;
//         seq.content_type[seq.active_pattern] = constrain(seq.content_type[seq.active_pattern] + e.dir * 1, 0, 3);

//         seq_printAllSeqSteps();
//         border3_clear();
//         if (seq.content_type[seq.active_pattern] == 0 || seq.content_type[seq.active_pattern] == 3)
//         {
//           seq.note_editor_view = 0;
//           print_track_steps_detailed(0, CHAR_height * 4 + 3, 254, true, true);
//         }
//         else
//         {
//           seq.note_editor_view = 1;
//           print_single_pattern_pianoroll_in_pattern_editor(0, DISPLAY_HEIGHT, seq.active_pattern, seq.menu - 3, true);
//         }
//       }
//     }

//     if (e.pressed) // handle button presses during menu >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
//     {
//       if (seq.active_function == 99)
//       {
//         seq.active_function = 0;
//       }
//       else if (seq.active_function == 0)
//       {
//         seq.active_function = 99;
//       }
//     }
//     // button check end <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

//     // if ( seq.content_type[seq.active_pattern] > 1 && seq.vel[seq.active_pattern][seq.menu - 1] < 200)
//     //   seq.vel[seq.active_pattern][seq.menu - 1] = 200;

//     if (seq.active_function == 0)
//     {
//       display.setTextSize(1);
//       display.setCursor(11 * CHAR_width_small, CHAR_height * 3 + 3);
//       print_content_type();
//       display.setTextSize(2);
//     }
//     if (seq.menu == 0 && seq.active_function == 99)
//     {
//       display.setTextSize(1);
//       display.setCursor(0, 3 * CHAR_height + 17);
//       display.setTextColor(GREEN, COLOR_BACKGROUND);
//       display.print(F("SELECT PATTERN TO EDIT"));
//       print_empty_spaces(8, 1);
//       display.setTextSize(2);
//       display.setCursor(0, 0);
//       display.setTextColor(GREY1, COLOR_BACKGROUND);
//       print_empty_spaces(14, 1);
//     }
//     if (seq.menu == 0)
//     {
//       _velocity_editor_change_pattern();
//     }
//     else if (seq.menu == 1)
//     {
//       display.setTextSize(2);
//       setCursor_textGrid(14, 0);
//       display.print(" ");
//       setCursor_textGrid(17, 0);
//       display.print(" ");

//       setCursor_textGrid(0, 1);
//       if (seq.active_function == 99)
//         display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
//       else
//         display.setTextColor(COLOR_SYSTEXT, RED);
//       setCursor_textGrid(0, 1);
//       display.print(seq_find_shortname(0)[0]);

//       set_pattern_content_type_color(seq.active_pattern);
//       setCursor_textGrid(1, 1);
//       display.print(seq_find_shortname(1)[0]);
//       display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//     }
//     else if (seq.menu > 1 && seq.menu < 17)
//     {
//       display.setTextSize(2);
//       setCursor_textGrid(seq.menu - 2, 1);

//       if (seq.menu - 2 > 15 - seq.pattern_len_dec)
//         display.setTextColor(GREY3, COLOR_BACKGROUND);

//       else if (seq.vel[seq.active_pattern][seq.menu - 2] > 209) // if pitched sample, change color
//         display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
//       else
//         set_pattern_content_type_color(seq.active_pattern);
//       display.print(seq_find_shortname(seq.menu - 2)[0]);


//       setCursor_textGrid(seq.menu - 1, 1);

//       if (seq.menu - 1 > 15 - seq.pattern_len_dec && seq.active_function == 99) ////////
//         display.setTextColor(COLOR_BACKGROUND, GREY2);

//       else   if (seq.active_function == 99)
//         display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
//       else if (seq.menu - 1 > 15 - seq.pattern_len_dec)
//         display.setTextColor(COLOR_BACKGROUND, RED);
//       else
//         display.setTextColor(COLOR_SYSTEXT, RED);

//       display.print(seq_find_shortname(seq.menu - 1)[0]);
//       set_pattern_content_type_color(seq.active_pattern);

//       if (seq.menu < 16)
//       {
//         setCursor_textGrid(seq.menu + 0, 1);

//         if (seq.menu > 15 - seq.pattern_len_dec)
//           display.setTextColor(GREY3, COLOR_BACKGROUND);

//         else  if (seq.vel[seq.active_pattern][seq.menu] > 209) // if pitched sample, change color
//           display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
//         else
//           set_pattern_content_type_color(seq.active_pattern);
//         display.print(seq_find_shortname(seq.menu)[0]);
//       }
//     }
//     if (seq.menu > 0 && seq.menu < 17)
//     {
//       display.setTextSize(2);
//       if (seq.content_type[seq.active_pattern] == 0 || seq.content_type[seq.active_pattern] == 3) // Drum Mode or Slices
//       {
//         if (seq.menu - 1 == 0)
//           print_track_steps_detailed(0, CHAR_height * 4 + 3, seq.menu - 1, false, true);
//         else
//           print_track_steps_detailed(0, CHAR_height * 4 + 3, seq.menu - 1, false, false);
//       }
//       else if (seq.active_function == 99)
//       {
//         if (seq.cycle_touch_element != 1)
//           print_single_pattern_pianoroll_in_pattern_editor(0, DISPLAY_HEIGHT, seq.active_pattern, seq.menu - 1, false);
//       }
//       setCursor_textGrid(3, 0);
//       if (seq.note_data[seq.active_pattern][seq.menu - 1] > 0)
//       {
//         if (seq.content_type[seq.active_pattern] == 0 || seq.content_type[seq.active_pattern] == 3) // is Drumtrack or Slices
//         {
//           setCursor_textGrid(0, 0);
//           if (seq.vel[seq.active_pattern][seq.menu - 1] < 210) // it is a normal sample
//           {
//             display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//             display.print("V:");
//             snprintf_P(tmp, sizeof(tmp), PSTR("%03d"), seq.vel[seq.active_pattern][seq.menu - 1]);
//             display.print(tmp);
//             display.print(" ");
//             display.setTextColor(COLOR_DRUMS, COLOR_BACKGROUND);
//             if (seq.content_type[seq.active_pattern] == 0)
//               show(0, 6, 8, get_drum_name_from_note(seq.note_data[seq.active_pattern][seq.menu - 1]));
//             else
//               seq_sub_velocity_editor_print_slicename_toprow();
//             if (seq.active_function == 99)
//             {
//               display.setCursor(0, 3 * CHAR_height + 17);
//               display.setTextSize(1);
//               display.setTextColor(GREEN, COLOR_BACKGROUND);
//               display.print(F("EDIT VELOCITY OF STEP "));
//               display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//               display.print(seq.menu);
//               display.setTextColor(GREEN, COLOR_BACKGROUND);
//               display.print(F(" ?    "));
//               display.setTextSize(2);
//               display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//             }
//           }
//           else
//           { // else it is a live-pitched sample
//             display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//             setCursor_textGrid(0, 0);
//             display.print(F("Smp:["));
//             setCursor_textGrid(13, 0);
//             display.print("]");
//             display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
//             show(0, 5, 8, basename(drum_config[seq.vel[seq.active_pattern][seq.menu - 1] - 210].name));

//             if (seq.active_function == 99)
//             {
//               display.setCursor(0, 3 * CHAR_height + 17);
//               display.setTextSize(1);
//               display.setTextColor(GREEN, COLOR_BACKGROUND);
//               display.print(F("REPLACE "));
//               display.setTextColor(COLOR_BACKGROUND, GREEN);
//               display.print(basename(drum_config[seq.vel[seq.active_pattern][seq.menu - 1] - 210].name));
//               display.setTextColor(GREEN, COLOR_BACKGROUND);
//               display.print(F(" IN STEP "));
//               display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//               display.print(seq.menu);
//               display.setTextColor(GREEN, COLOR_BACKGROUND);
//               display.print(F(" ? "));
//               display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//               display.setTextSize(2);
//             }
//           }
//         }
//         else
//         {
//           if (seq.note_data[seq.active_pattern][seq.menu - 1] != 130) // note not latched
//           {
//             if (seq.content_type[seq.active_pattern] < 2 || seq.content_type[seq.active_pattern] == 3)
//             {
//               setCursor_textGrid(0, 0);
//               display.print(F("Vel:"));
//               snprintf_P(tmp, sizeof(tmp), PSTR("%03d"), seq.vel[seq.active_pattern][seq.menu - 1]);
//               setCursor_textGrid(4, 0);
//               display.print(tmp);
//               setCursor_textGrid(7, 0);
//               print_empty_spaces(3, 1);
//             }
//             set_pattern_content_type_color(seq.active_pattern);

//             setCursor_textGrid(10, 0);
//             display.print(noteNames[seq.note_data[seq.active_pattern][seq.menu - 1] % 12][0]);
//             if (noteNames[seq.note_data[seq.active_pattern][seq.menu - 1] % 12][1] != '\0')
//             {
//               display.print(noteNames[seq.note_data[seq.active_pattern][seq.menu - 1] % 12][1]);
//             }
//             display.print((seq.note_data[seq.active_pattern][seq.menu - 1] / 12) - 1);
//             display.print("  ");
//           }
//           else
//           { // note is latched
//             setCursor_textGrid(0, 0);
//             display.print(F("latched note "));
//           }
//           if (seq.content_type[seq.active_pattern] > 1 && seq.content_type[seq.active_pattern] != 3) // is not drum or inst, print chord
//           {
//             setCursor_textGrid(0, 0);
//             display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//             display.print("[");
//             set_pattern_content_type_color(seq.active_pattern);
//             print_chord_name(seq.menu - 1);
//             display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//             display.print("]");
//           }
//         }
//         seq_print_single_velocity_step(seq.menu - 1, GREEN);
//         if (seq.menu - 1 > 0)
//           seq_print_single_velocity_step(seq.menu - 2, GREY1); // previous
//         if (seq.menu - 1 < 15)
//           seq_print_single_velocity_step(seq.menu, GREY1); // next
//       }
//       else
//       {
//         setCursor_textGrid(0, 0);
//         display.print(F("              "));
//         if (seq.menu - 1 > 0)
//           seq_print_single_velocity_step(seq.menu - 2, GREY1); // previous
//         if (seq.menu - 1 < 15)
//           seq_print_single_velocity_step(seq.menu, GREY1); // next

//         // clear "Insert xyz ?"  message
//         display.fillRect(0, 3 * CHAR_height + 17, 212, 8, COLOR_BACKGROUND);
//       }
//     }

//     if (seq.menu == 17 && prev_menu_item != 17 && prev_option != seq.note_editor_view) // edit content type of pattern
//     {
//       if (seq.active_function != 1)
//       {
//         display.setCursor(0, 0);
//         display.setTextSize(2);
//         display.setTextColor(GREY1, COLOR_BACKGROUND);
//         print_empty_spaces(15, 1);
//         display.setTextSize(1);
//         display.setCursor(0, 3 * CHAR_height + 17);
//         display.setTextColor(GREEN, COLOR_BACKGROUND);
//         display.print(F("EDIT CONTENT TYPE OF PAT. "));
//         display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//         display.print(seq.active_pattern);
//         display.setTextColor(GREEN, COLOR_BACKGROUND);
//         display.print(" ? ");
//       }
//       print_edit_mode();
//       display.setTextSize(1);
//       if (seq.active_function == 99)
//         display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
//       else
//         display.setTextColor(COLOR_SYSTEXT, RED);
//       display.setCursor(0, CHAR_height * 3 + 3);
//       display.print("CONT.TYPE:");
//       display.setCursor(11 * CHAR_width_small, CHAR_height * 3 + 3);
//       print_content_type();
//       display.setTextSize(2);
//       seq_printAllSeqSteps();
//       seq_printAllVelocitySteps();
//       if (seq.cycle_touch_element == 0) // touch keyboard is off
//         border3_clear();
//       if (seq.content_type[seq.active_pattern] == 0 || seq.content_type[seq.active_pattern] == 3) // Drum Mode or Slices
//       {
//         print_track_steps_detailed(0, CHAR_height * 4 + 3, seq.menu - 1, true, true);
//       }
//       else
//       {
//         if (seq.cycle_touch_element != 1)
//           print_single_pattern_pianoroll_in_pattern_editor(0, DISPLAY_HEIGHT, seq.active_pattern, seq.menu - 1, true);
//       }
//       prev_option = 99;
//     }

//     else if (seq.menu == 16)
//     {
//       display.setTextSize(1);
//       display.setTextColor(GREY1, COLOR_BACKGROUND);
//       display.setCursor(0, CHAR_height * 3 + 3);
//       display.print(F("CONT.TYPE:"));
//       display.setCursor(11 * CHAR_width_small, CHAR_height * 3 + 3);
//       print_content_type();
//       display.setTextSize(2);
//       print_edit_mode();
//     }
//     virtual_keyboard_smart_preselect_mode();
//   }
//   if (LCDML.FUNC_close()) // ****** STABLE END *********
//   {
//     unregisterTouchHandler();
//     unregisterScope();
//     encoderDir[ENC_R].reset();

//     if (seq.menu_status != 2) // don't clear screen when jumping (back) to pattern editor
//     {
//       display.fillScreen(COLOR_BACKGROUND);
//       seq.menu_status = 0;
//     }
//   }
// }







FLASHMEM void print_sample_type(bool dir)
{
  char text[13];
  uint8_t len = 0;

  if (activeSample < NUM_DRUMSET_CONFIG - 1)
  {
    if (drum_config[activeSample].drum_class == 0)
      strcpy(text, PSTR("NONE"));
    else if (drum_config[activeSample].drum_class == 1)
      strcpy(text, PSTR("BASSDRUM"));
    else if (drum_config[activeSample].drum_class == 2)
      strcpy(text, PSTR("SNARE DRUM"));
    else if (drum_config[activeSample].drum_class == 3)
      strcpy(text, PSTR("HIGH HAT"));
    else if (drum_config[activeSample].drum_class == 4)
      strcpy(text, PSTR("HANDCLAP"));
    else if (drum_config[activeSample].drum_class == 5)
      strcpy(text, PSTR("RIDE CYMBAL"));
    else if (drum_config[activeSample].drum_class == 6)
      strcpy(text, PSTR("CRASH CYMBAL"));
    else if (drum_config[activeSample].drum_class == 7)
      strcpy(text, PSTR("LOW TOM"));
    else if (drum_config[activeSample].drum_class == 8)
      strcpy(text, PSTR("MID TOM"));
    else if (drum_config[activeSample].drum_class == 9)
      strcpy(text, PSTR("HIGH TOM"));
    else if (drum_config[activeSample].drum_class == 10)
      strcpy(text, PSTR("PERCUSSION"));
    else if (drum_config[activeSample].drum_class == 11)
      strcpy(text, PSTR("POLY/SYNTH"));
    else
      strcpy(text, PSTR("other"));
  }
  else
    strcpy(text, PSTR("NONE"));

  len = strlen(text);
  if (dir == 0) //left adjusted
  {
    display.print(text);
    print_empty_spaces(13 - len, 0);
  }
  else if (dir == 1) //right adjusted
  {
    print_empty_spaces(13 - len, 0);
    display.print(text);
  }
}



// FLASHMEM void print_current_sample_and_pitch_buffer()
// {
//   if (seq.cycle_touch_element == 0) // touch keyboard is off
//   {
//     display.setTextSize(1);
//     display.setCursor(36 * CHAR_width_small, 4 * (CHAR_height_small + 2) + 10);
//     display.setTextColor(GREY2, COLOR_BACKGROUND);
//     display.print(F("SAMPLE BUFFER: "));
//     display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//     display.setCursor(36 * CHAR_width_small, 5 * (CHAR_height_small + 2) + 10);

//     if (seq.content_type[seq.active_pattern] == 0)
//     {

//       if (activeSample == NUM_DRUMSET_CONFIG - 1) // empty
//       {
//         display.print(F("EMPTY"));
//         fill_up_with_spaces_right_window();
//       }
//       else
//         if (activeSample < NUM_DRUMSET_CONFIG - 1 && seq.vel[seq.active_pattern][seq.menu - 3] < 210) // normal sample
//         {
//           display.print(basename(drum_config[activeSample].name));  //phtodo
//           fill_up_with_spaces_right_window();
//         }
//         else if (activeSample < NUM_DRUMSET_CONFIG - 1 && seq.vel[seq.active_pattern][seq.menu - 3] > 209) // pitched sample
//         {
//           display.print(basename(drum_config[seq.vel[seq.active_pattern][seq.menu - 3] - 210].name));
//           fill_up_with_spaces_right_window();
//         }
//     }
//     else  if ((seq.content_type[seq.active_pattern] == 3 && selected_slice_sample[0] != 99) || (seq.content_type[seq.active_pattern] == 3 && selected_slice_sample[0] != 99))
//     {
//       if (activeSample - 30 >= 0 && activeSample - 30 < num_slices[0])
//         display.print(basename(drum_config[selected_slice_sample[0]].name));
//       else
//         display.print(basename(drum_config[selected_slice_sample[1]].name));
//       display.print("#");
//       if (activeSample - 30 >= 0 && activeSample - 30 < num_slices[0])
//         print_formatted_number(activeSample - 30 + 1, 2);
//       else if (activeSample - 30 - num_slices[0] >= 0 && activeSample - 30 - num_slices[0] < num_slices[0] + num_slices[1])
//         print_formatted_number(activeSample - 30 - num_slices[0] + 1, 2);

//       fill_up_with_spaces_right_window();
//     }
//     display.setCursor(36 * CHAR_width_small, 6 * (CHAR_height_small + 2) + 10);
//     display.setTextColor(GREY2);
//     display.print(F("SAMPLE TYPE: "));
//     display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//     display.setCursor(36 * CHAR_width_small, 7 * (CHAR_height_small + 2) + 10);
//     print_sample_type(0);
//     display.setTextColor(GREY2, COLOR_BACKGROUND);
//     display.setCursor(36 * CHAR_width_small, 8 * (CHAR_height_small + 2) + 10);
//     display.print(F("NOTE BUFFER: "));
//     display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
//     if (temp_int <= MIDI_C8)
//     {
//       display.print(noteNames[temp_int % 12]);
//       display.print((temp_int / 12) - 1);
//       display.print(" ");
//     }
//     else if (temp_int == MIDI_C8 + 1)
//       display.print(F("---"));
//     else
//       display.print(F("   "));

//     display.setTextSize(1);
//     print_performance_name(CHAR_width_small * 36, 10 * (CHAR_height_small + 2) + 10);
//     display.setTextSize(2);
//   }
// }

FLASHMEM void set_sample_type_color()
{
  if (drum_config[activeSample].midinote > 209)
    display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
  else
    display.setTextColor(COLOR_BACKGROUND, COLOR_DRUMS);
}

FLASHMEM void set_sample_type_color_of(uint8_t samplekey)
{
  if (samplekey > 209)
    display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
  else
    display.setTextColor(COLOR_BACKGROUND, COLOR_DRUMS);
}







FLASHMEM void play_sample(uint8_t note) {
  handleNoteOn(drum_midi_channel, drum_config[note].midinote, 90, 0);
}

extern bool apc_shift_key;


FLASHMEM void update_microsynth_instance_icons()
{
  display.setTextSize(1);
  if (microsynth_selected_instance == 0)
  {
    setCursor_textGrid_small(13, 0);
    display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
    display.print(F("1"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    setCursor_textGrid_small(15, 0);
    display.print(F("2"));
  }
  else
  {
    setCursor_textGrid_small(13, 0);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("1"));

    display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
    setCursor_textGrid_small(15, 0);
    display.print(F("2"));
  }
  display.setTextColor(GREY1);
}

FLASHMEM void update_pwm_text()
{
  if (seq.cycle_touch_element != 1)
  {
    if (microsynth[microsynth_selected_instance].wave == 4 || microsynth[microsynth_selected_instance].wave == 7)
      display.setTextColor(GREY1);
    else
      display.setTextColor(GREY2);

    setCursor_textGrid_small(0, 16);
    display.print(F("PWM"));
    setCursor_textGrid_small(0, 17);
    display.print(F("SPEED"));
    display.setTextColor(GREY1);
  }
}

FLASHMEM void microsynth_refresh_lower_screen_static_text()
{
  helptext_r(F("LONG PUSH:INST.SEL.  <>SEL.PARA."));

  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(0, 12);
  display.print(F("FILTER"));
  setCursor_textGrid_small(0, 13);
  display.print(F("FREQ"));
  setCursor_textGrid_small(0, 14);
  display.print(F("RES"));
  setCursor_textGrid_small(9, 14);
  display.print(F("SPEED"));
  setCursor_textGrid_small(22, 12);
  display.print(F("REV. SEND"));
  setCursor_textGrid_small(22, 13);
  display.print(F("CHR. SEND"));
  setCursor_textGrid_small(22, 14);
  display.print(F("DLY. SENDS"));
  setCursor_textGrid_small(22, 16);
  display.print(F("PANORAMA"));
  setCursor_textGrid_small(22, 17);
  display.print(F("MIDI CHN."));
  setCursor_textGrid_small(22, 19);
  display.print(F("MAP VELOCITY TO FILTER FREQ"));
  setCursor_textGrid_small(22, 20);
  display.print(F("OSC"));
  setCursor_textGrid_small(22, 21);
  display.print(F("NOISE"));
  setCursor_textGrid_small(13, 16);
  display.print(F(">"));
  setCursor_textGrid_small(13, 13);
  display.print(F(">"));
}

FLASHMEM void microsynth_refresh_lower_screen_dynamic_text()
{
  if (menu_item_check(8))
  {
    setModeColor(8);
    setCursor_textGrid_small(9, 12);
    if (microsynth[microsynth_selected_instance].filter_osc_mode == 0)
      display.print(F("OFF   "));
    else if (microsynth[microsynth_selected_instance].filter_osc_mode == 1)
      display.print(F("LP12dB"));
    else if (microsynth[microsynth_selected_instance].filter_osc_mode == 2)
      display.print(F("BP12dB"));
    else if (microsynth[microsynth_selected_instance].filter_osc_mode == 3)
      display.print(F("HI12dB"));
  }
  if (menu_item_check(9))
    print_small_intbar(9, 13, microsynth[microsynth_selected_instance].filter_osc_freq_from / 100, 9, 0, 1);
  if (menu_item_check(10))
    print_small_intbar(15, 13, microsynth[microsynth_selected_instance].filter_osc_freq_to / 100, 10, 0, 1);
  if (menu_item_check(11))
    print_small_intbar(5, 14, microsynth[microsynth_selected_instance].filter_osc_resonance, 11, 0, 1);
  if (menu_item_check(12))
    print_small_intbar(15, 14, microsynth[microsynth_selected_instance].filter_osc_speed / 10, 12, 0, 1);
  if (menu_item_check(13))
    print_small_intbar(9, 16, microsynth[microsynth_selected_instance].pwm_from / 10, 13, 0, 1);
  if (menu_item_check(14))
    print_small_intbar(15, 16, microsynth[microsynth_selected_instance].pwm_to / 10, 14, 0, 1);

  if (menu_item_check(15))
  {
    setCursor_textGrid_small(10, 17);
    setModeColor(15);
    print_formatted_number(microsynth[microsynth_selected_instance].pwm_speed, 2, 15, 1);
  }
  if (menu_item_check(28))
  {
    setCursor_textGrid_small(33, 12);
    setModeColor(28);
    print_formatted_number(microsynth[microsynth_selected_instance].rev_send, 3, 28, 1);
  }
  if (menu_item_check(29))
  {
    setCursor_textGrid_small(33, 13);
    setModeColor(29);
    print_formatted_number(microsynth[microsynth_selected_instance].chorus_send, 3, 29, 1);
  }
  if (menu_item_check(30))
  {
    setCursor_textGrid_small(33, 14);
    setModeColor(30);
    print_formatted_number(microsynth[microsynth_selected_instance].delay_send[0], 3, 30, 1);
  }
  if (menu_item_check(31))
  {
    setModeColor(31);
    setCursor_textGrid_small(37, 14);
    print_formatted_number(microsynth[microsynth_selected_instance].delay_send[1], 3, 31, 1);
  }
  if (seq.cycle_touch_element != 1)
    if (menu_item_check(32))
      print_small_panbar(33, 16, microsynth[microsynth_selected_instance].pan, 32);
  if (menu_item_check(33))
  {
    setModeColor(33);
    setCursor_textGrid_small(33, 17);
    _print_midi_channel(microsynth[microsynth_selected_instance].midi_channel);
#if defined GLOW
    set_glow_show_text_no_grid(33 * CHAR_width_small, 17 * (CHAR_height_small + 2), 4, get_midi_channel_name(microsynth[microsynth_selected_instance].midi_channel), 33, 1);
#endif
  }
  if (menu_item_check(34))
  {
    setModeColor(34);
    setCursor_textGrid_small(33, 20);

    print_formatted_number(microsynth[microsynth_selected_instance].vel_mod_filter_osc, 3, 34, 1);
  }
  if (menu_item_check(35))
  {
    setModeColor(35);
    setCursor_textGrid_small(33, 21);
    print_formatted_number(microsynth[microsynth_selected_instance].vel_mod_filter_noise, 3, 35, 1);
  }
  update_pwm_text();
}

FLASHMEM void print_epiano_static_texts()
{
  display.setTextSize(1);
  helptext_l(back_text);
  helptext_r(F("< > SELECT PARAM"));
  display.setTextSize(1);
  setCursor_textGrid_small(1, 1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  display.print(F("ELECTRIC PIANO"));
  display.setTextColor(COLOR_SYSTEXT);
  display.setTextColor(GREY1);
  setCursor_textGrid_small(1, 3);
  display.print(F("VOICE LEVEL"));
  setCursor_textGrid_small(1, 4);
  display.print(F("PANORAMA"));
  setCursor_textGrid_small(1, 5);
  display.print(F("TRANSPOSE"));
  display.setTextColor(GREY2);
  setCursor_textGrid_small(1, 7);
  display.print(F("AUDIO"));
  display.setTextColor(GREY1);
  setCursor_textGrid_small(1, 9);
  display.print(F("DECAY"));
  setCursor_textGrid_small(1, 10);
  display.print(F("RELEASE"));
  setCursor_textGrid_small(1, 11);
  display.print(F("HARDNESS"));
  setCursor_textGrid_small(1, 12);
  display.print(F("TREBLE"));
  setCursor_textGrid_small(1, 13);
  display.print(F("STEREO"));
  setCursor_textGrid_small(1, 15);
  display.print(F("TUNE"));
  setCursor_textGrid_small(1, 16);
  display.print(F("DETUNE"));

  display.setTextColor(GREY2);
  setCursor_textGrid_small(1, 18);
  display.print(F("SYSTEM"));
  display.setTextColor(GREY1);
  setCursor_textGrid_small(1, 20);
  display.print(F("POLYPHONY"));
  setCursor_textGrid_small(1, 21);
  display.print(F("VELOCITY SENSE"));

  display.setTextColor(GREY2);
  setCursor_textGrid_small(24, 1);
  display.print(F("EFFECTS"));
  display.setTextColor(GREY1);
  setCursor_textGrid_small(24, 3);
  display.print(F("OVERDRIVE"));
  setCursor_textGrid_small(24, 5);
  display.setTextColor(GREY2);
  display.print(F("TREMOLO"));
  display.setTextColor(GREY1);
  setCursor_textGrid_small(24, 6);
  display.print(F("WIDTH"));
  setCursor_textGrid_small(24, 7);
  display.print(F("LFO"));
  display.setTextColor(GREY2);
  setCursor_textGrid_small(24, 9);
  display.print(F("CHORUS"));
  display.setTextColor(GREY1);
  setCursor_textGrid_small(24, 10);
  display.print(F("FREQUENCY"));
  setCursor_textGrid_small(24, 11);
  display.print(F("WAVEFORM"));
  setCursor_textGrid_small(24, 12);
  display.print(F("DEPTH"));
  setCursor_textGrid_small(24, 13);
  display.print(F("LEVEL"));
  setCursor_textGrid_small(24, 15);
  display.print(F("DELAYS"));
  setCursor_textGrid_small(24, 17);
  display.print(F("REVERB S."));

  display.setTextColor(GREY1);
  setCursor_textGrid_small(24, 19);
  display.print(F("LOWEST NOTE"));
  setCursor_textGrid_small(24, 20);
  display.print(F("HIGHEST NOTE"));
  setCursor_textGrid_small(24, 21);
  display.print(F("MIDI CHANNEL"));

  display.setTextColor(GREY2, COLOR_BACKGROUND);
  setCursor_textGrid_small(41, 19);
  display.print(F("["));
  setCursor_textGrid_small(45, 19);
  display.print(F("]"));
  setCursor_textGrid_small(41, 20);
  display.print(F("["));
  setCursor_textGrid_small(45, 20);
  display.print(F("]"));
}
FLASHMEM void update_selective_values_epiano()
{
  char note_name[4];
  if (menu_item_check(0))
    print_small_intbar(13, 3, configuration.epiano.sound_intensity, 0, 1, 0);
  if (generic_temp_select_menu == 0 && global_edit_state)
    ep.setVolume(mapfloat(configuration.epiano.sound_intensity, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 1.0));
  if (menu_item_check(1))
    print_small_panbar(13, 4, configuration.epiano.pan, 1);
  if (generic_temp_select_menu == 1 && global_edit_state)
    ep_stereo_panorama.panorama(mapfloat(configuration.epiano.pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
  if (menu_item_check(2))
  {
    setModeColor(2);
    setCursor_textGrid_small(13, 5);
    print_formatted_number_signed(configuration.epiano.transpose - 24, 2, 2, 1);
  }
  if (menu_item_check(3))
    print_small_intbar(13, 9, configuration.epiano.decay, 3, 1, 1);
  if (generic_temp_select_menu == 3 && global_edit_state)
    ep.setDecay(mapfloat(configuration.epiano.decay, EP_DECAY_MIN, EP_DECAY_MAX, 0, 1.0));
  if (menu_item_check(4))
    print_small_intbar(13, 10, configuration.epiano.release, 4, 1, 1);
  if (generic_temp_select_menu == 4 && global_edit_state)
    ep.setRelease(mapfloat(configuration.epiano.release, EP_RELEASE_MIN, EP_RELEASE_MAX, 0, 1.0));
  if (menu_item_check(5))
    print_small_intbar(13, 11, configuration.epiano.hardness, 5, 1, 1);
  if (generic_temp_select_menu == 5 && global_edit_state)
    ep.setHardness(mapfloat(configuration.epiano.hardness, EP_HARDNESS_MIN, EP_HARDNESS_MAX, 0, 1.0));
  if (menu_item_check(6))
    print_small_intbar(13, 12, configuration.epiano.treble, 6, 1, 1);
  if (generic_temp_select_menu == 6 && global_edit_state)
    ep.setTreble(mapfloat(configuration.epiano.treble, EP_TREBLE_MIN, EP_TREBLE_MAX, 0, 1.0));
  if (menu_item_check(7))
    print_small_intbar(13, 13, configuration.epiano.stereo, 7, 1, 1);
  if (generic_temp_select_menu == 7 && global_edit_state)
    ep.setStereo(mapfloat(configuration.epiano.stereo, EP_STEREO_MIN, EP_STEREO_MAX, 0, 1.0));
  if (menu_item_check(8))
  {
    setModeColor(8);
    setCursor_textGrid_small(13, 15);
    print_formatted_number_signed(configuration.epiano.tune - 100, 3, 8, 1);
  }
  if (generic_temp_select_menu == 8 && global_edit_state)
    ep.setTune(mapfloat(configuration.epiano.tune, EP_TUNE_MIN, EP_TUNE_MAX, 0.0, 1.0));
  if (menu_item_check(9))
    print_small_intbar(13, 16, configuration.epiano.detune, 9, 1, 1);
  if (generic_temp_select_menu == 9 && global_edit_state)
    ep.setDetune(mapfloat(configuration.epiano.detune, EP_DETUNE_MIN, EP_DETUNE_MAX, 0, 1.0));
  if (menu_item_check(10))
  {
    setModeColor(10);
    setCursor_textGrid_small(17, 20);
    print_formatted_number(configuration.epiano.polyphony, 2, 10, 1);
  }
  if (generic_temp_select_menu == 10 && global_edit_state)
    ep.setPolyphony(configuration.epiano.polyphony);
  if (menu_item_check(11))
    print_small_intbar(17, 21, configuration.epiano.velocity_sense, 11, 0, 1);
  if (generic_temp_select_menu == 11 && global_edit_state)
    ep.setVelocitySense(mapfloat(configuration.epiano.velocity_sense, EP_VELOCITY_SENSE_MIN, EP_VELOCITY_SENSE_MAX, 0, 1.0));
  if (menu_item_check(12))
    print_small_intbar(34, 3, configuration.epiano.overdrive, 12, 1, 0);
  if (generic_temp_select_menu == 12 && global_edit_state)
    ep.setOverdrive(mapfloat(configuration.epiano.overdrive, EP_OVERDRIVE_MIN, EP_OVERDRIVE_MAX, 0, 1.0));
  if (menu_item_check(13))
    print_small_intbar(34, 6, configuration.epiano.pan_tremolo, 13, 1, 0);
  if (generic_temp_select_menu == 13 && global_edit_state)
  {
    if (configuration.epiano.pan_tremolo == 0)
      ep.setPanTremolo(0.0);
    else
      ep.setPanTremolo(mapfloat(configuration.epiano.pan_tremolo, EP_PAN_TREMOLO_MIN, EP_PAN_TREMOLO_MAX, 0.0, 1.0));
  }
  if (menu_item_check(14))
    print_small_intbar(34, 7, configuration.epiano.pan_lfo, 14, 1, 0);
  if (generic_temp_select_menu == 14 && global_edit_state)
  {
    if (configuration.epiano.pan_lfo == 0)
      ep.setPanLFO(0.0);
    else
      ep.setPanLFO(mapfloat(configuration.epiano.pan_lfo, EP_PAN_LFO_MIN, EP_PAN_LFO_MAX, 0.0, 1.0));
  }
  if (menu_item_check(15))
    print_small_intbar(34, 10, configuration.fx.ep_chorus_frequency, 15, 1, 0);
  if (generic_temp_select_menu == 15 && global_edit_state)
    ep_chorus_modulator.frequency(configuration.fx.ep_chorus_frequency / 10.0);
  if (menu_item_check(16))
  {
    setModeColor(16);
    setCursor_textGrid_small(34, 11);
    switch (configuration.fx.ep_chorus_waveform)
    {
    case 0:
      if (generic_temp_select_menu == 16 && global_edit_state)
        ep_chorus_modulator.begin(WAVEFORM_TRIANGLE);
      display.print(F("TRIANGLE"));
      break;
    case 1:
      if (generic_temp_select_menu == 16 && global_edit_state)
        ep_chorus_modulator.begin(WAVEFORM_SINE);
      display.print(F("SINE    "));
      break;
    default:
      if (generic_temp_select_menu == 16 && global_edit_state)
        ep_chorus_modulator.begin(WAVEFORM_TRIANGLE);
      display.print(F("TRIANGLE"));
      break;
    }
  }
  if (menu_item_check(17))
    print_small_intbar(34, 12, configuration.fx.ep_chorus_depth, 17, 1, 0);
  if (generic_temp_select_menu == 17 && global_edit_state)
    ep_chorus_modulator.amplitude(mapfloat(configuration.fx.ep_chorus_depth, EP_CHORUS_DEPTH_MIN, EP_CHORUS_DEPTH_MAX, 0.0, 1.0));
  if (menu_item_check(18))
    print_small_intbar(34, 13, configuration.fx.ep_chorus_level, 18, 1, 0);
  if (generic_temp_select_menu == 18 && global_edit_state)
  {
    ep_chorus_mixer_r.gain(1, mapfloat(configuration.fx.ep_chorus_level, EP_CHORUS_LEVEL_MIN, EP_CHORUS_LEVEL_MAX, 0.0, 0.5));
    ep_chorus_mixer_l.gain(1, mapfloat(configuration.fx.ep_chorus_level, EP_CHORUS_LEVEL_MIN, EP_CHORUS_LEVEL_MAX, 0.0, 0.5));
  }
  if (menu_item_check(19))
  {
    setModeColor(19);
    setCursor_textGrid_small(34, 15);
    print_formatted_number(configuration.fx.ep_delay_send_1, 3, 19, 1);
  }
  if (generic_temp_select_menu == 19 && global_edit_state)
  {
    global_delay_in_mixer[0]->gain(7, mapfloat(configuration.fx.ep_delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//prev 5
    global_delay_in_mixer[0]->gain(8, mapfloat(configuration.fx.ep_delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//prev 6 
  }
  if (menu_item_check(20))
  {
    setCursor_textGrid_small(38, 15);
    setModeColor(20);
    print_formatted_number(configuration.fx.ep_delay_send_2, 3, 20, 1);
  }
  if (generic_temp_select_menu == 20 && global_edit_state)
  {
    global_delay_in_mixer[1]->gain(7, mapfloat(configuration.fx.ep_delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//prev 5
    global_delay_in_mixer[1]->gain(8, mapfloat(configuration.fx.ep_delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//prev 6
  }
  if (menu_item_check(21))
    print_small_intbar(34, 17, configuration.fx.ep_reverb_send, 21, 1, 0);
  if (generic_temp_select_menu == 21 && global_edit_state)
  {
    reverb_mixer_r.gain(REVERB_MIX_CH_EPIANO, volume_transform(mapfloat(configuration.fx.ep_reverb_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
    reverb_mixer_l.gain(REVERB_MIX_CH_EPIANO, volume_transform(mapfloat(configuration.fx.ep_reverb_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
  }
  if (menu_item_check(22))
  {
    setModeColor(22);
    setCursor_textGrid_small(37, 19);
    getNoteName(note_name, configuration.epiano.lowest_note);
    display.print(note_name);
    setCursor_textGrid_small(42, 19);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    print_formatted_number(configuration.epiano.lowest_note, 3);
  }
  if (menu_item_check(23))
  {
    setModeColor(23);
    setCursor_textGrid_small(37, 20);
    getNoteName(note_name, configuration.epiano.highest_note);
    display.print(note_name);
    setCursor_textGrid_small(42, 20);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    print_formatted_number(configuration.epiano.highest_note, 3);
  }
  if (menu_item_check(24))
  {
    setModeColor(24);
    setCursor_textGrid_small(37, 21);
    _print_midi_channel(configuration.epiano.midi_channel);
#if defined GLOW
    set_glow_show_text_no_grid(37 * CHAR_width_small, 21 * (CHAR_height_small + 2), 4, get_midi_channel_name(configuration.epiano.midi_channel), 24, 1);
#endif
  }
}

FLASHMEM void UI_func_epiano(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    // setup function
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    registerScope(269, 15, 51, 40);
    print_epiano_static_texts();
    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) && LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver))
      generic_temp_select_menu = 0;

    generic_full_draw_required = true;
    update_selective_values_epiano(); // print all at init
    generic_full_draw_required = false;

    display.setTextSize(1);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == 0) {
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 24);
      }
      else {
        if (generic_temp_select_menu == 0)
        {
          configuration.epiano.sound_intensity = constrain(configuration.epiano.sound_intensity + e.dir * e.speed, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX);
          MD_sendControlChange(configuration.epiano.midi_channel, 7, configuration.epiano.sound_intensity);
        }
        else if (generic_temp_select_menu == 1)
        {
          configuration.epiano.pan = constrain(configuration.epiano.pan + e.dir * e.speed, PANORAMA_MIN, PANORAMA_MAX);
          MD_sendControlChange(configuration.epiano.midi_channel, 10, map(configuration.epiano.pan, PANORAMA_MIN, PANORAMA_MAX, 0, 127));
        }
        else if (generic_temp_select_menu == 2)
          configuration.epiano.transpose = constrain(configuration.epiano.transpose + e.dir * e.speed, EP_TRANSPOSE_MIN, EP_TRANSPOSE_MAX);
        else if (generic_temp_select_menu == 3)
          configuration.epiano.decay = constrain(configuration.epiano.decay + e.dir * e.speed, EP_DECAY_MIN, EP_DECAY_MAX);
        else if (generic_temp_select_menu == 4)
          configuration.epiano.release = constrain(configuration.epiano.release + e.dir * e.speed, EP_RELEASE_MIN, EP_RELEASE_MAX);
        else if (generic_temp_select_menu == 5)
          configuration.epiano.hardness = constrain(configuration.epiano.hardness + e.dir * e.speed, EP_HARDNESS_MIN, EP_HARDNESS_MAX);
        else if (generic_temp_select_menu == 6)
          configuration.epiano.treble = constrain(configuration.epiano.treble + e.dir * e.speed, EP_TREBLE_MIN, EP_TREBLE_MAX);
        else if (generic_temp_select_menu == 7)
          configuration.epiano.stereo = constrain(configuration.epiano.stereo + e.dir * e.speed, EP_STEREO_MIN, EP_STEREO_MAX);
        else if (generic_temp_select_menu == 8)
        {
          configuration.epiano.tune = constrain(configuration.epiano.tune + e.dir * e.speed, EP_TUNE_MIN, EP_TUNE_MAX);
          MD_sendControlChange(configuration.epiano.midi_channel, 94, configuration.epiano.tune);
        }
        else if (generic_temp_select_menu == 9)
          configuration.epiano.detune = constrain(configuration.epiano.detune + e.dir * e.speed, EP_DETUNE_MIN, EP_DETUNE_MAX);
        else if (generic_temp_select_menu == 10)
          configuration.epiano.polyphony = constrain(configuration.epiano.polyphony + e.dir, EP_POLYPHONY_MIN, EP_POLYPHONY_MAX);
        else if (generic_temp_select_menu == 11)
          configuration.epiano.velocity_sense = constrain(configuration.epiano.velocity_sense + e.dir * e.speed, EP_VELOCITY_SENSE_MIN, EP_VELOCITY_SENSE_MAX);
        else if (generic_temp_select_menu == 12)
          configuration.epiano.overdrive = constrain(configuration.epiano.overdrive + e.dir * e.speed, EP_OVERDRIVE_MIN, EP_OVERDRIVE_MAX);
        else if (generic_temp_select_menu == 13)
          configuration.epiano.pan_tremolo = constrain(configuration.epiano.pan_tremolo + e.dir * e.speed, EP_PAN_TREMOLO_MIN, EP_PAN_TREMOLO_MAX);
        else if (generic_temp_select_menu == 14)
          configuration.epiano.pan_lfo = constrain(configuration.epiano.pan_lfo + e.dir * e.speed, EP_PAN_LFO_MIN, EP_PAN_LFO_MAX);
        else if (generic_temp_select_menu == 15)
          configuration.fx.ep_chorus_frequency = constrain(configuration.fx.ep_chorus_frequency + e.dir * e.speed, EP_CHORUS_FREQUENCY_MIN, EP_CHORUS_FREQUENCY_MAX);
        else if (generic_temp_select_menu == 16)
          configuration.fx.ep_chorus_waveform = constrain(configuration.fx.ep_chorus_waveform + e.dir, EP_CHORUS_WAVEFORM_MIN, EP_CHORUS_WAVEFORM_MAX);
        else if (generic_temp_select_menu == 17)
          configuration.fx.ep_chorus_depth = constrain(configuration.fx.ep_chorus_depth + e.dir * e.speed, EP_CHORUS_DEPTH_MIN, EP_CHORUS_DEPTH_MAX);
        else if (generic_temp_select_menu == 18)
        {
          configuration.fx.ep_chorus_level = constrain(configuration.fx.ep_chorus_level + e.dir * e.speed, EP_CHORUS_LEVEL_MIN, EP_CHORUS_LEVEL_MAX);
          MD_sendControlChange(configuration.epiano.midi_channel, 93, configuration.fx.ep_chorus_level);
        }
        else if (generic_temp_select_menu == 19)
        {
          configuration.fx.ep_delay_send_1 = constrain(configuration.fx.ep_delay_send_1 + e.dir * e.speed, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
        }
        else if (generic_temp_select_menu == 20)
        {
          configuration.fx.ep_delay_send_2 = constrain(configuration.fx.ep_delay_send_2 + e.dir * e.speed, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
        }
        else if (generic_temp_select_menu == 21)
        {
          configuration.fx.ep_reverb_send = constrain(configuration.fx.ep_reverb_send + e.dir * e.speed, REVERB_SEND_MIN, REVERB_SEND_MAX);
          MD_sendControlChange(configuration.epiano.midi_channel, 91, configuration.fx.ep_reverb_send);
        }
        else if (generic_temp_select_menu == 22)
          configuration.epiano.lowest_note = constrain(configuration.epiano.lowest_note + e.dir * e.speed, EP_LOWEST_NOTE_MIN, EP_LOWEST_NOTE_MAX);
        else if (generic_temp_select_menu == 23)
          configuration.epiano.highest_note = constrain(configuration.epiano.highest_note + e.dir * e.speed, EP_HIGHEST_NOTE_MIN, EP_HIGHEST_NOTE_MAX);
        else if (generic_temp_select_menu == 24)
          configuration.epiano.midi_channel = constrain(configuration.epiano.midi_channel + e.dir, EP_MIDI_CHANNEL_MIN, EP_MIDI_CHANNEL_MAX + 1);
      }
    }
    if (e.pressed) {
      global_edit_state = !global_edit_state;
    }
    // button check end <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
    update_selective_values_epiano();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    generic_menu = 0;
    unregisterScope();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void print_static_texts_microsynth()
{
  display.setTextSize(1);
  setCursor_textGrid_small(0, 0);
  display.setTextColor(RED);
  display.print(F("MICROSYNTH"));
  update_microsynth_instance_icons();

  setCursor_textGrid_small(0, 2);
  display.print(F("VOLUME"));
  setCursor_textGrid_small(0, 3);
  display.print(F("WAVE"));
  setCursor_textGrid_small(0, 4);
  display.print(F("COARSE"));
  setCursor_textGrid_small(0, 5);
  display.print(F("DETUNE"));

  setCursor_textGrid_small(22, 0);
  display.print(F("NOISE VOL"));
  setCursor_textGrid_small(22, 1);
  display.print(F("NOISE DCY"));
  setCursor_textGrid_small(22, 2);
  display.print(F("TRIG.WITH"));

  setCursor_textGrid_small(22, 3);
  display.print(F("FILTER"));
  setCursor_textGrid_small(22, 4);
  display.print(F("FREQ"));
  setCursor_textGrid_small(22, 5);
  display.print(F("RES"));
  setCursor_textGrid_small(32, 5);
  display.print(F("SPEED"));

  setCursor_textGrid_small(0, 7);
  display.print(F("ATTACK"));
  setCursor_textGrid_small(0, 8);
  display.print(F("DECAY"));
  setCursor_textGrid_small(0, 9);
  display.print(F("SUSTAIN"));
  setCursor_textGrid_small(0, 10);
  display.print(F("RELEASE"));

  setCursor_textGrid_small(22, 7);
  display.print(F("OSC LFO"));
  setCursor_textGrid_small(22, 8);
  display.print(F("MODE"));
  setCursor_textGrid_small(22, 9);
  display.print(F("DELAY"));
  setCursor_textGrid_small(32, 9);
  display.print(F("SPEED"));

  update_pwm_text();

  setCursor_textGrid_small(13, 4);
  display.print(F("STEPS"));
  setCursor_textGrid_small(13, 5);
  display.print(F("CENTS"));
  setCursor_textGrid_small(16, 7);
  display.print(F("MS"));
  setCursor_textGrid_small(16, 8);
  display.print(F("MS"));
  setCursor_textGrid_small(16, 9);
  display.print(F("LEVL"));
  setCursor_textGrid_small(16, 10);
  display.print(F("MS"));

  // arrows
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(36, 4);
  display.print(F(">"));
}

FLASHMEM void update_selective_values_microsynth()
{
  display.setTextSize(1);
  if (global_edit_state == 1)
    microsynth_update_single_setting(microsynth_selected_instance);
  if (generic_temp_select_menu == 0)
    display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
  else
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setTextSize(1);
  if (menu_item_check(0))
    print_small_intbar(9, 2, microsynth[microsynth_selected_instance].sound_intensity, 0, 1, 0);
  if (menu_item_check(1))
  {
    setModeColor(1);
    setCursor_textGrid_small(9, 3);
    if (microsynth[microsynth_selected_instance].wave == 0)
      display.print(F("SINE    "));
    else if (microsynth[microsynth_selected_instance].wave == 1)
      display.print(F("TRIANGLE"));
    else if (microsynth[microsynth_selected_instance].wave == 2)
      display.print(F("SAWTOOTH"));
    else if (microsynth[microsynth_selected_instance].wave == 3)
      display.print(F("SQUARE  "));
    else if (microsynth[microsynth_selected_instance].wave == 4)
      display.print(F("PULSE   "));
    else if (microsynth[microsynth_selected_instance].wave == 5)
      display.print(F("LM_SAW  "));
    else if (microsynth[microsynth_selected_instance].wave == 6)
      display.print(F("LM_SQR  "));
    else if (microsynth[microsynth_selected_instance].wave == 7)
      display.print(F("LM_PULSE"));
    else if (microsynth[microsynth_selected_instance].wave == 8)
      display.print(F("SMP&HOLD"));
  }
  if (menu_item_check(2))
  {
    setModeColor(2);
    setCursor_textGrid_small(9, 4);
    print_formatted_number_signed(microsynth[microsynth_selected_instance].coarse, 2, 2, 1);
  }
  if (menu_item_check(3))
  {
    setModeColor(3);
    setCursor_textGrid_small(9, 5);
    print_formatted_number_signed(microsynth[microsynth_selected_instance].detune, 2, 3, 1);
  }
  if (menu_item_check(4))
  {
    setModeColor(4);
    setCursor_textGrid_small(10, 7);
    print_formatted_number(microsynth[microsynth_selected_instance].env_attack * 4, 4, 4, 1);
  }
  if (menu_item_check(5))
  {
    setModeColor(5);
    setCursor_textGrid_small(10, 8);
    print_formatted_number(microsynth[microsynth_selected_instance].env_decay * 4, 4, 5, 1);
  }
  if (menu_item_check(6))
  {
    setModeColor(6);
    setCursor_textGrid_small(11, 9);
    print_formatted_number(microsynth[microsynth_selected_instance].env_sustain * 2, 3, 6, 1);
  }
  if (menu_item_check(7))
  {
    setModeColor(7);
    setCursor_textGrid_small(10, 10);
    print_formatted_number(microsynth[microsynth_selected_instance].env_release * microsynth[microsynth_selected_instance].env_release, 4, 7, 1);
  }
  if (seq.cycle_touch_element != 1)
    microsynth_refresh_lower_screen_dynamic_text();
  if (menu_item_check(16))
    print_small_intbar(32, 0, microsynth[microsynth_selected_instance].noise_vol, 16, 1, 0);
  if (menu_item_check(17))
    print_small_intbar(32, 1, microsynth[microsynth_selected_instance].noise_decay, 17, 1, 1);
  if (menu_item_check(18))
  {
    setModeColor(18);
    setCursor_textGrid_small(32, 2);
    if (microsynth[microsynth_selected_instance].trigger_noise_with_osc)
      display.print(F("OSC."));
    else
      display.print(F("C-8 "));
  }
  if (menu_item_check(19))
  {
    setModeColor(19);
    setCursor_textGrid_small(32, 3);
    if (microsynth[microsynth_selected_instance].filter_noise_mode == 0)
      display.print(F("OFF   "));
    else if (microsynth[microsynth_selected_instance].filter_noise_mode == 1)
      display.print(F("LP12dB"));
    else if (microsynth[microsynth_selected_instance].filter_noise_mode == 2)
      display.print(F("BP12dB"));
    else if (microsynth[microsynth_selected_instance].filter_noise_mode == 3)
      display.print(F("HI12dB"));
  }
  if (menu_item_check(20))
    print_small_intbar(32, 4, microsynth[microsynth_selected_instance].filter_noise_freq_from / 100, 20, 0, 1);
  if (menu_item_check(21))
    print_small_intbar(38, 4, microsynth[microsynth_selected_instance].filter_noise_freq_to / 100, 21, 0, 1);
  if (menu_item_check(22))
    print_small_intbar(27, 5, microsynth[microsynth_selected_instance].filter_noise_resonance, 22, 0, 1);
  if (menu_item_check(23))
    print_small_intbar(38, 5, microsynth[microsynth_selected_instance].filter_noise_speed / 10, 23, 0, 1);
  if (menu_item_check(24))
    print_small_intbar(32, 7, microsynth[microsynth_selected_instance].lfo_intensity, 24, 0, 1);
  if (menu_item_check(25))
  {
    setModeColor(25);
    setCursor_textGrid_small(29, 8);
    print_formatted_number(microsynth[microsynth_selected_instance].lfo_mode, 2, 25, 1);

    if (microsynth[microsynth_selected_instance].lfo_mode == 0)
    {
      display.setTextColor(COLOR_SYSTEXT, RED);
    }
    else
      display.setTextColor(GREY1, GREY3);

    setCursor_textGrid_small(32, 8);
    display.print(F("U&D"));
    if (microsynth[microsynth_selected_instance].lfo_mode == 1)
    {
      display.setTextColor(COLOR_SYSTEXT, RED);
    }
    else
      display.setTextColor(GREY1, GREY3);
    setCursor_textGrid_small(36, 8);
    display.print(F("1U"));

    if (microsynth[microsynth_selected_instance].lfo_mode == 2)
    {
      display.setTextColor(COLOR_SYSTEXT, RED);
    }
    else
      display.setTextColor(GREY1, GREY3);
    setCursor_textGrid_small(39, 8);
    display.print(F("1D"));
  }
  if (menu_item_check(26))
    print_small_intbar(28, 9, microsynth[microsynth_selected_instance].lfo_delay, 26, 0, 1);
  if (menu_item_check(27))
    print_small_intbar(38, 9, microsynth[microsynth_selected_instance].lfo_speed, 27, 0, 1);
}

FLASHMEM void UI_func_microsynth(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    // setup function
    registerTouchHandler(handle_touchscreen_microsynth);
    registerScope(269, 40, 51, 40);
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    virtual_keyboard_smart_preselect_mode();
    if (seq.cycle_touch_element != 1)
    {
      TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[0]);
      microsynth_refresh_lower_screen_static_text();
    }
    else
    {
      TouchButton::drawButton(GRID.X[5], GRID.Y[0], PSTR("MORE"), PSTR("PARAM."), TouchButton::BUTTON_ACTIVE);
      drawVirtualKeyboard();
    }
    print_static_texts_microsynth();
    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) && LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver))
      generic_temp_select_menu = 0;

    generic_full_draw_required = true;
    update_selective_values_microsynth();
    generic_full_draw_required = false;
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == 0) {
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 35);
      }
      else {
        microsynth_t& ms = microsynth[microsynth_selected_instance];

        if (generic_temp_select_menu == 0)
          ms.sound_intensity = constrain(ms.sound_intensity + e.dir * e.speed, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX);
        else if (generic_temp_select_menu == 1)
        {
          ms.wave = constrain(ms.wave + e.dir, 0, 8);
          update_pwm_text();
        }
        else if (generic_temp_select_menu == 2)
          ms.coarse = constrain(ms.coarse + e.dir, -36, 36);
        else if (generic_temp_select_menu == 3)
          ms.detune = constrain(ms.detune + e.dir * e.speed, -99, 99);
        else if (generic_temp_select_menu == 4)
          ms.env_attack = constrain(ms.env_attack + e.dir * e.speed, 0, 254);
        else if (generic_temp_select_menu == 5)
          ms.env_decay = constrain(ms.env_decay + e.dir * e.speed, 0, 254);
        else if (generic_temp_select_menu == 6)
          ms.env_sustain = constrain(ms.env_sustain + e.dir * e.speed, 0, 50);
        else if (generic_temp_select_menu == 7)
          ms.env_release = constrain(ms.env_release + e.dir * e.speed, 0, 99);
        else if (generic_temp_select_menu == 8)
          ms.filter_osc_mode = constrain(ms.filter_osc_mode + e.dir, 0, 3);
        else if (generic_temp_select_menu == 9)
          ms.filter_osc_freq_from = constrain(ms.filter_osc_freq_from + e.dir * e.speed * 40, 0, 15000);
        else if (generic_temp_select_menu == 10)
          ms.filter_osc_freq_to = constrain(ms.filter_osc_freq_to + e.dir * e.speed * 40, 0, 15000);
        else if (generic_temp_select_menu == 11)
          ms.filter_osc_resonance = constrain(ms.filter_osc_resonance + e.dir * e.speed, 0, 99);
        else if (generic_temp_select_menu == 12)
          ms.filter_osc_speed = constrain(ms.filter_osc_speed + e.dir * e.speed * 50, 0, 999);
        else if (generic_temp_select_menu == 13)
          ms.pwm_from = constrain(ms.pwm_from + e.dir * e.speed * 4, 0, 999);
        else if (generic_temp_select_menu == 14)
          ms.pwm_to = constrain(ms.pwm_to + e.dir * e.speed * 4, 0, 999);
        else if (generic_temp_select_menu == 15)
          ms.pwm_speed = constrain(ms.pwm_speed + e.dir * e.speed, 0, 99);
        else if (generic_temp_select_menu == 16)
          ms.noise_vol = constrain(ms.noise_vol + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 17)
          ms.noise_decay = constrain(ms.noise_decay + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 18)
          ms.trigger_noise_with_osc = !ms.trigger_noise_with_osc;
        else if (generic_temp_select_menu == 19)
          ms.filter_noise_mode = constrain(ms.filter_noise_mode + e.dir, 0, 3);
        else if (generic_temp_select_menu == 20)
          ms.filter_noise_freq_from = constrain(ms.filter_noise_freq_from + e.dir * e.speed * 40, 0, 15000);
        else if (generic_temp_select_menu == 21)
          ms.filter_noise_freq_to = constrain(ms.filter_noise_freq_to + e.dir * e.speed * 40, 0, 15000);
        else if (generic_temp_select_menu == 22)
          ms.filter_noise_resonance = constrain(ms.filter_noise_resonance + e.dir * e.speed, 0, 99);
        else if (generic_temp_select_menu == 23)
          ms.filter_noise_speed = constrain(ms.filter_noise_speed + e.dir * e.speed * 2, 0, 999);
        else if (generic_temp_select_menu == 24)
          ms.lfo_intensity = constrain(ms.lfo_intensity + e.dir * e.speed, 0, 254);
        else if (generic_temp_select_menu == 25)
          ms.lfo_mode = constrain(ms.lfo_mode + e.dir, 0, 2);
        else if (generic_temp_select_menu == 26)
          ms.lfo_delay = constrain(ms.lfo_delay + e.dir * e.speed, 0, 254);
        else if (generic_temp_select_menu == 27)
          ms.lfo_speed = constrain(ms.lfo_speed + e.dir * e.speed, 0, 254);
        else if (generic_temp_select_menu == 28)
          ms.rev_send = constrain(ms.rev_send + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 29)
          ms.chorus_send = constrain(ms.chorus_send + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 30)
          ms.delay_send[0] = constrain(ms.delay_send[0] + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 31)
          ms.delay_send[1] = constrain(ms.delay_send[1] + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 32)
          ms.pan = constrain(ms.pan + e.dir, PANORAMA_MIN, PANORAMA_MAX);
        else if (generic_temp_select_menu == 33)
          ms.midi_channel = constrain(ms.midi_channel + e.dir, 0, 17);
        else if (generic_temp_select_menu == 34)
          ms.vel_mod_filter_osc = constrain(ms.vel_mod_filter_osc + e.dir * e.speed, 0, 254);
        else if (generic_temp_select_menu == 35)
          ms.vel_mod_filter_noise = constrain(ms.vel_mod_filter_noise + e.dir * e.speed, 0, 254);
      }
    }

    if (e.pressed) {
      global_edit_state = !global_edit_state;
      generic_full_draw_required = true;
    }
    if (e.longPressed) {
      if (microsynth_selected_instance == 0) {
        microsynth_selected_instance = 1;
      }
      else {
        microsynth_selected_instance = 0;
      }
      update_microsynth_instance_icons();
      virtual_keyboard_smart_preselect_mode();
      generic_full_draw_required = true;
    }

    // button check end <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
    update_selective_values_microsynth();
    generic_full_draw_required = false;
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    unregisterScope();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}



FLASHMEM uint8_t count_omni()
{
  uint8_t count = 0;
  for (uint8_t i = 0; i < engine_count(); i++)   // the engine table (engines.h): those in the setup
    if (engine_present(i) && engine_enabled(i) && engine_channel(i) == MIDI_CHANNEL_OMNI)
      count++;

  if (count != 0)
    check_and_confirm_midi_channels = true;
  return count;
}

FLASHMEM uint8_t count_midi_channel_duplicates(bool find_first)
{
  uint8_t count = 0;
  uint8_t midi_ch[17] = { 0 };

  uint8_t ins[ENGINE_COUNT];   // the channels of the present engines in the setup (engines.h)
  uint8_t num_ins = 0;
  for (uint8_t i = 0; i < engine_count(); i++)
    if (engine_present(i) && engine_enabled(i))
      ins[num_ins++] = engine_channel(i);

  for (uint8_t i = 1; i < 17; i++)
  {
    for (uint8_t j = 0; j < num_ins; j++)
    {
      if (ins[j] == i)
        midi_ch[i]++;
    }
  }

  for (uint8_t i = 1; i < 17; i++)
  {
    if (midi_ch[i] > 1)
    {
      count++;
      if (find_first)
      {
        count = i;
        break;
      }
    }
  }

  if (count != 0)
    check_and_confirm_midi_channels = true;

  return count;
}

// FLASHMEM bool load_performance_and_check_midi(uint8_t perf)
// {
//   bool ret = load_sd_performance_json(perf);

//   // check MIDI channels
//   if ((count_omni() != 0 || count_midi_channel_duplicates(false) != 0) && configuration.sys.skip_midi_channel_warning == false) // startup with midi channel setup page
//     LCDML.OTHER_jumpToFunc(UI_func_midi_channels);

//   return ret;
// }

FLASHMEM bool load_performance_and_check_midi(uint8_t perf)
{
  bool ret = load_sd_performance_json(perf);

  // Transient MIDI Bank Select state does not belong to a performance.
  // Clearing it guarantees the next Bank Select starts from a clean
  // MSB/LSB pair. `bank` itself was just restored and must not be touched.
  for (uint8_t i = 0; i < NUM_DEXED; i++) {
    configuration.dexed[i].bank_msb = 0;
    configuration.dexed[i].bank_lsb = 0;
  }

  if ((count_omni() != 0 || count_midi_channel_duplicates(false) != 0)
    && configuration.sys.skip_midi_channel_warning == false)
    LCDML.OTHER_jumpToFunc(UI_func_midi_channels);

  return ret;
}


// a performance loaded by MIDI (CC 103 on channel 16): as the load page, without
// its MIDI channel warning page; the current page is set up again (its values)
FLASHMEM void remote_load_performance(uint8_t perf)
{
  if (perf > 99 || !check_sd_performance_exists(perf))
    return;
  load_sd_performance_json(perf);
  for (uint8_t i = 0; i < NUM_DEXED; i++) {
    configuration.dexed[i].bank_msb = 0;
    configuration.dexed[i].bank_lsb = 0;
  }
  if (LCDML.FUNC_getID() < _LCDML_DISP_cnt + 1)
    LCDML.OTHER_jumpToID(LCDML.FUNC_getID());
}

FLASHMEM void _cancel_message_old_menus()
{
  display.setTextSize(2);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid(1, 2);
  display.print(F("Canceled.       "));
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  delay(MESSAGE_WAIT_TIME);

}

extern uint16_t perf_load_options;
extern bool perf_load_preview;

// the load page's PREVIEW: turning loads the performance shown once the
// encoder rests for this long (turning fast doesn't load every one)
#define PERF_PREVIEW_DELAY_MS 400

FLASHMEM void UI_func_load_performance(uint8_t param)
{
  static uint8_t mode;
  static int16_t preview_loaded;      // the performance PREVIEW loaded, -1: none
  static bool preview_pending;
  static elapsedMillis preview_wait;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    registerTouchHandler(handle_load_performance);
    registerScope(230, 18, 87, 64, true);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    char tmp[10];

    if (configuration.sys.performance_number != 0)
      temp_int = configuration.sys.performance_number;
    else
      temp_int = param;

    mode = 0;
    preview_loaded = -1;
    preview_pending = false;
    LCDML.FUNC_setLoopInterval(50);  // PREVIEW waits for the encoder to rest
    encoderDir[ENC_R].reset();
    clear_bottom_half_screen_without_backbutton();
    border1_clear();
    setCursor_textGrid(1, 1);
    display.print(F("Load Performance"));
    setCursor_textGrid(1, 2);
    snprintf_P(tmp, sizeof(tmp), PSTR("[%02d]"), param);
    display.print(tmp);

    display.setTextSize(1);
    setCursor_textGrid(0, 4);
    display.print(F("SELECT PERFORMANCE PARTS:"));

    TouchButton::drawButton(GRID.X[0], GRID.Y[2], PSTR("DEXED"), "", bitRead(perf_load_options, perf_dexed) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[1], GRID.Y[2], PSTR("MSYNTH"), "", bitRead(perf_load_options, perf_msynth) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[2], GRID.Y[2], PSTR("EPIANO"), "", bitRead(perf_load_options, perf_epiano) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[3], GRID.Y[2], PSTR("BRAIDS"), "", bitRead(perf_load_options, perf_braids) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[4], GRID.Y[2], PSTR("CUST."), PSTR("SAMPLES"), bitRead(perf_load_options, perf_samples) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);

    TouchButton::drawButton(GRID.X[0], GRID.Y[3], PSTR("EFFECT"), PSTR("SET."), bitRead(perf_load_options, perf_effects) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[1], GRID.Y[3], PSTR("SEQ"), PSTR("DATA"), bitRead(perf_load_options, perf_seq) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    draw_lxrdrums_load_button();   // LXR DRUMS (with LXR_DRUMS; the old LIVESEQ DATA place)
    TouchButton::drawButton(GRID.X[3], GRID.Y[3], PSTR("TRIO"), "", bitRead(perf_load_options, perf_trio) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);   // NEW
    TouchButton::drawButton(GRID.X[4], GRID.Y[3], PSTR("ANALOG"), "", bitRead(perf_load_options, perf_analog) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);   // NEW
    TouchButton::drawButton(GRID.X[5], GRID.Y[3], PSTR("SYNTH"), PSTR("DRUMS"), bitRead(perf_load_options, perf_synthdrums) ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);

    TouchButton::drawButton(GRID.X[0], GRID.Y[4], PSTR("PREVIEW"), perf_load_preview ? PSTR("ON") : PSTR("OFF"),
      perf_load_preview ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[4], GRID.Y[4], PSTR("NONE"), "", TouchButton::BUTTON_NORMAL);
    TouchButton::drawButton(GRID.X[5], GRID.Y[4], PSTR("ALL"), "", TouchButton::BUTTON_NORMAL);

    helptext_r(F("LOAD PERF."));
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, RED);
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == 0)
      {
        temp_int = constrain(temp_int + e.dir, 0, 99);
        preview_pending = perf_load_preview;
        preview_wait = 0;
      }
    }

    // PREVIEW: the performance shown, loaded (the sequencer keeps running)
    if (preview_pending && preview_wait >= PERF_PREVIEW_DELAY_MS && mode != 0xff)
    {
      preview_pending = false;
      if (temp_int != preview_loaded && check_sd_performance_exists(temp_int) && load_sd_performance_json(temp_int))
        preview_loaded = temp_int;
    }

    if (e.pressed)
    {
      display.fillRect(0, CHAR_height * 3, CHAR_width * 19, CHAR_height * 1, COLOR_BACKGROUND);
      mode = 0xff;
      display.fillRect(230, 18, 90, 64, COLOR_BACKGROUND); // clear scope
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      setCursor_textGrid(1, 2);
      bool perfLoaded = load_performance_and_check_midi(temp_int);
      if (!perfLoaded)
      {
        display.setTextColor(RED, COLOR_BACKGROUND);
        display.print(F("Does not exist."));
      }
      else
      {
        setCursor_textGrid(1, 2);
        display.setTextColor(GREEN, COLOR_BACKGROUND);
        display.print(F("Done.           "));
      }
      delay(MESSAGE_WAIT_TIME);
      LCDML.FUNC_goBackToMenu();
    }

    if (mode != 0xff)
    {
      setCursor_textGrid(1, 2);
      char tmp[10];
      snprintf_P(tmp, sizeof(tmp), PSTR("[%02d] "), temp_int);
      display.print(tmp);
      if (check_sd_performance_exists(temp_int))
      {
        get_sd_performance_name_json(temp_int);
        if (seq.name_temp[0] != 0)
          show(2, 6, 11, seq.name_temp);
        else
          display.print(F(" -- DATA --"));
      }
      else
        display.print(F("-- EMPTY --"));
    }
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    unregisterScope();
    if (mode < 0xff && preview_loaded >= 0)
    {
      // left after a preview: the performance previewed last stays
      configuration.sys.performance_number = preview_loaded;
      save_sd_sys_json();
      encoderDir[ENC_R].reset();
    }
    else if (mode < 0xff)
    {
      display.fillRect(0, CHAR_height * 3, CHAR_width * 19, CHAR_height * 1, COLOR_BACKGROUND);
      _cancel_message_old_menus();
    }
    else
    {
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      configuration.sys.performance_number = temp_int;
      save_sd_sys_json();
      encoderDir[ENC_R].reset();
    }
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_save_performance(uint8_t param)
{
  static bool overwrite;
  static bool yesno;
  static uint8_t mode;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    char tmp[FILENAME_LEN];
    yesno = false;

    if (configuration.sys.performance_number != 0)
      temp_int = configuration.sys.performance_number;
    else
      temp_int = param;

    mode = 0;
    border1_clear();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    setCursor_textGrid(1, 1);
    display.print(F("Save Performance"));
    setCursor_textGrid(1, 2);
    snprintf_P(tmp, sizeof(tmp), PSTR("[%2d] "), temp_int);
    display.print(tmp);

    if (check_sd_performance_exists(temp_int))
    {
      overwrite = true;
      get_sd_performance_name_json(temp_int);
      if (seq.name_temp[0] != 0)
        show(2, 6, 11, seq.name_temp);
      else
        display.print(F(" -- DATA --"));
    }
    else
      overwrite = false;
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, RED);

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (mode == 0) {
        temp_int = constrain(temp_int + e.dir * e.speed, 0, 99);
      }
      else {
        yesno = e.down;
      }
    }
    if (e.pressed) {
      if (mode == 0 && overwrite == true) {
        mode = 1;
        setCursor_textGrid(1, 2);
        display.print(F("Overwrite: [   ]"));
      }
      else {
        mode = 0xff;
        if (overwrite == false || yesno == true) {
          save_sd_performance_json(temp_int);
          display.setTextColor(GREEN, COLOR_BACKGROUND);
          show(2, 1, 16, PSTR("Done."));
          delay(MESSAGE_WAIT_TIME);
          LCDML.FUNC_goBackToMenu();
        }
        else if (overwrite == true && yesno == false) {
          mode = 0;
          setCursor_textGrid(1, 2);
          display.printf(PSTR("[%2d]   "), temp_int);
        }
      }
    }

    if (mode == 0) {
      overwrite = check_sd_performance_exists(temp_int);
      setCursor_textGrid(1, 2);
      display.printf(PSTR("[%2d] "), temp_int);
      setCursor_textGrid(6, 2);
      if (overwrite) {
        get_sd_performance_name_json(temp_int);
        if (seq.name_temp[0] != 0) {
          show(2, 6, 11, seq.name_temp);
        }
        else {
          display.print(F("-- DATA --"));
        }
      }
      else {
        display.print(F("-- EMPTY --"));
      }
    }
    else if (mode == 1) {
      setCursor_textGrid(13, 2);
      display.print(yesno ? F("YES") : F("NO "));
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    if (mode < 0xff) {
      _cancel_message_old_menus();
    }
    encoderDir[ENC_R].reset();
  }
}

FLASHMEM void set_delay_sync(uint8_t sync, uint8_t instance)
{
  if (instance == 0 || instance == 1)
  {
    if (!seq_any_running())
    {
      // uint16_t midi_sync_delay_time = uint16_t(60000.0 * midi_ticks_factor[sync] / midi_bpm + 0.5);
      uint16_t midi_sync_delay_time = uint16_t(60000.0 * midi_ticks_factor[sync] / seq_current_bpm());
      delay_fx[instance]->delay(0, constrain(midi_sync_delay_time * configuration.fx.delay_multiplier[instance], DELAY_TIME_MIN, DELAY_TIME_MAX * 10));
      if (midi_sync_delay_time > DELAY_MAX_TIME)
      {
#ifdef DEBUG
        LOG.println(F("Calculated MIDI-Sync delay: "));
        LOG.print(round(60000.0 * midi_ticks_factor[sync] / midi_bpm), DEC);
        LOG.println(F("ms"));
        LOG.println(F("MIDI-Sync delay: midi_sync_delay_time"));
        LOG.print(midi_sync_delay_time, DEC);
        LOG.println(F("ms"));
#endif
      }
    }
    else
    {
      uint16_t midi_sync_delay_time = uint16_t(60000.0 * midi_ticks_factor[sync] / seq_current_bpm());
      delay_fx[instance]->delay(0, constrain(midi_sync_delay_time * configuration.fx.delay_multiplier[instance], DELAY_TIME_MIN, DELAY_TIME_MAX * 10));
    }
  }
}

FLASHMEM void print_sync_timing(uint8_t sync)
{
  switch (sync)
  {
  case 1:
    display.print(F("1/16 "));
    break;
  case 2:
    display.print(F("1/16T"));
    break;
  case 3:
    display.print(F("1/8  "));
    break;
  case 4:
    display.print(F("1/8T "));
    break;
  case 5:
    display.print(F("1/4  "));
    break;
  case 6:
    display.print(F("1/4T "));
    break;
  case 7:
    display.print(F("1/2  "));
    break;
  case 8:
    display.print(F("1/2T "));
    break;
  case 9:
    display.print(F("1/1  "));
    break;
  }
}

FLASHMEM void print_delay_sync_status(uint8_t instance)
{

  if (configuration.fx.delay_sync[instance] > 0)
  {
    if (instance == 0)
    {
      setCursor_textGrid_small(6, 4);
    }
    else
    {
      setCursor_textGrid_small(22, 4);
    }
    display.setTextColor(GREY1, GREY2);
    display.print(F("ON "));
    if (instance == 0)
      setCursor_textGrid_small(10, 4);
    else
      setCursor_textGrid_small(26, 4);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    print_sync_timing(configuration.fx.delay_sync[instance]);
  }
  else
  {
    if (instance == 0)
    {
      setCursor_textGrid_small(6, 4);
    }
    else
    {
      setCursor_textGrid_small(22, 4);
    }
    display.setTextColor(GREY2, GREY3);
    display.print(F("OFF"));
    print_empty_spaces(6, 1);
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

// Reverb column labels. On the Linux/Circle ports the TYPE row selects
// PLATE or GALACTIC and rows 4-8 change to that reverb's controls.
FLASHMEM void print_master_effects_reverb_labels()
{
  display.setTextColor(GREY1, GREY4);
#ifdef GALACTIC_REVERBS
  setCursor_textGrid_small(33, 3);
  display.print(F("TYPE"));
  if (reverb_is_galactic()) {
    for (uint8_t item = 35; item <= 39; item++) {
      const char* label;
      const uint8_t row = item - 31;
      uint8_t* value = galactic_row(item, &label);
      setCursor_textGrid_small(33, row);
      display.print(label ? label : PSTR("         "));
      if (!value)
        display.fillRect(CHAR_width_small * 43, 10 * row, CHAR_width_small * 10, 8, GREY4);
    }
  }
  else
#endif
  {
    setCursor_textGrid_small(33, 4);
    display.print(F("ROOMSIZE "));
    setCursor_textGrid_small(33, 5);
    display.print(F("LOWPASS  "));
    setCursor_textGrid_small(33, 6);
    display.print(F("LODAMP   "));
    setCursor_textGrid_small(33, 7);
    display.print(F("HIDAMP   "));
    setCursor_textGrid_small(33, 8);
    display.print(F("DIFFUSION"));
  }
  setCursor_textGrid_small(33, 9);
  display.print(F("LEVEL"));
}

FLASHMEM void print_static_text_master_effects()
{
  if (configuration.fx.delay_multiplier[0] == 0)
    configuration.fx.delay_multiplier[0] = 1;
  if (configuration.fx.delay_multiplier[1] == 0)
    configuration.fx.delay_multiplier[1] = 1;

  display.setTextSize(1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(1, 0);
  display.print(F("MASTER EFFECTS"));
  display.setTextColor(COLOR_SYSTEXT, GREY4);
  setCursor_textGrid_small(1, 2);
  display.print(F("DELAY A"));

  display.setTextColor(GREY1, GREY4);

  setCursor_textGrid_small(1, 3);
  display.print(F("TIME"));
  setCursor_textGrid_small(13, 3);
  display.print(F("MS"));
  setCursor_textGrid_small(1, 4);
  display.print(F("SYNC"));
  setCursor_textGrid_small(1, 5);
  display.print(F("GATE"));
  setCursor_textGrid_small(1, 6);
  display.print(F("THRD"));
  display.setTextColor(GREY1, GREY4);
  setCursor_textGrid_small(1, 7);
  display.print(F("FDBK"));
  setCursor_textGrid_small(1, 8);
  display.print(F("PAN"));
  setCursor_textGrid_small(1, 9);
  display.print(F("LEVEL"));
  setCursor_textGrid_small(1, 10);
  display.print(F("FILTER"));
  setCursor_textGrid_small(1, 11);
  display.print(F("FREQ."));

  display.setTextColor(COLOR_SYSTEXT, GREY3);
  setCursor_textGrid_small(17, 2);
  display.print(F("DELAY B"));
  display.setTextColor(GREY1, GREY3);

  setCursor_textGrid_small(17, 3);
  display.print(F("TIME"));
  setCursor_textGrid_small(29, 3);
  display.print(F("MS"));
  setCursor_textGrid_small(17, 4);
  display.print(F("SYNC"));
  setCursor_textGrid_small(17, 5);
  display.print(F("GATE"));
  setCursor_textGrid_small(17, 6);
  display.print(F("THRD"));
  display.setTextColor(GREY1, GREY3);
  setCursor_textGrid_small(17, 7);
  display.print(F("FDBK"));
  setCursor_textGrid_small(17, 8);
  display.print(F("PAN"));
  setCursor_textGrid_small(17, 9);
  display.print(F("LEVEL"));
  setCursor_textGrid_small(17, 10);
  display.print(F("FILTER"));
  setCursor_textGrid_small(17, 11);
  display.print(F("FREQ."));

  display.setTextColor(COLOR_SYSTEXT, GREY4);
  setCursor_textGrid_small(33, 2);
  display.print(F("REVERB"));
  print_master_effects_reverb_labels();

  display.setTextColor(GREY2, GREY4);
  setCursor_textGrid_small(1, 12);
  display.print(F("SEND LEVELS A"));

  display.setTextColor(GREY2, GREY3);
  setCursor_textGrid_small(17, 12);
  display.print(F("SEND LEVELS B"));

  display.setTextColor(GREY1, GREY4);
  setCursor_textGrid_small(1, 13);
  display.print(F("DX1"));

  setCursor_textGrid_small(1, 14);
  display.print(F("DX2"));
  setCursor_textGrid_small(1, 15);
  display.print(F("DX3"));
  setCursor_textGrid_small(1, 16);
  display.print(F("DX4"));

  setCursor_textGrid_small(1, 17);
  display.print(F("EP"));
  setCursor_textGrid_small(1, 18);
  display.print(F("MS1"));
  setCursor_textGrid_small(1, 19);
  display.print(F("MS2"));
  setCursor_textGrid_small(1, 20);
  display.print(F("BRD"));
  setCursor_textGrid_small(1, 21);
  display.print(F("DL2"));
  setCursor_textGrid_small(1, 22);
  display.print(F("REV"));


  display.setTextColor(GREY1, GREY3);
  setCursor_textGrid_small(17, 13);
  display.print(F("DX1"));

  setCursor_textGrid_small(17, 14);
  display.print(F("DX2"));
  setCursor_textGrid_small(17, 15);
  display.print(F("DX3"));
  setCursor_textGrid_small(17, 16);
  display.print(F("DX4"));

  setCursor_textGrid_small(17, 17);
  display.print(F("EP"));
  setCursor_textGrid_small(17, 18);
  display.print(F("MS1"));
  setCursor_textGrid_small(17, 19);
  display.print(F("MS2"));
  setCursor_textGrid_small(17, 20);
  display.print(F("BRD"));
  setCursor_textGrid_small(17, 21);
  display.print(F("DL1"));
  setCursor_textGrid_small(17, 22);
  display.print(F("REV"));

  display.setTextColor(GREY1, GREY4);
  setCursor_textGrid_small(33, 13);
  display.print(F("DX1"));
  setCursor_textGrid_small(33, 14);
  display.print(F("DX2"));
  setCursor_textGrid_small(33, 15);
  display.print(F("DX3"));
  setCursor_textGrid_small(33, 16);
  display.print(F("DX4"));

  setCursor_textGrid_small(33, 17);
  display.print(F("EP"));
  setCursor_textGrid_small(33, 18);
  display.print(F("MS1"));
  setCursor_textGrid_small(33, 19);
  display.print(F("MS2"));
  setCursor_textGrid_small(33, 20);
  display.print(F("BRD"));

  display.setTextColor(GREEN, GREY4);

  display.setTextSize(1);
  setCursor_textGrid_small(1 + 5, 5);
  display.print(F("STATE"));
  display.setTextColor(GREEN, GREY3);
  setCursor_textGrid_small(17 + 5, 5);
  display.print(F("STATE"));


}

FLASHMEM void print_delay_time(uint8_t instance, uint8_t param)
{
  setModeColor(param);
  if (instance == 0)
    setCursor_textGrid_small(6 + 3, 3);
  else
    setCursor_textGrid_small(22 + 3, 3);

  if (configuration.fx.delay_sync[instance] > 0)
  {
    uint16_t synced_delay_time = uint16_t(60000.0 * midi_ticks_factor[configuration.fx.delay_sync[instance]] / seq_current_bpm()) * configuration.fx.delay_multiplier[instance];
    if (synced_delay_time <= DELAY_MAX_TIME)
    {
      if (instance == 0)
        //setCursor_textGrid_small(6 + 3, 3);
        print_formatted_number(synced_delay_time, 4, param, 1);
      else if (instance == 1)
        //setCursor_textGrid_small(22 + 3, 3);
        print_formatted_number(synced_delay_time, 4, param, 1);
      if (global_edit_state == 1)
        helptext_r(F("SCROLL > FOR TIME IN MS"));
    }
    else
    {
      display.print(F("---"));
      if (global_edit_state == 1)
        helptext_r(F("NOT ENOUGH MEMORY"));
    }
  }
  else
  {
    if (instance == 0)
      print_formatted_number(configuration.fx.delay_time[instance] * 10, 4, param, 1);
    else
      print_formatted_number(configuration.fx.delay_time[instance] * 10, 4, param, 1);
    if (global_edit_state == 1)
      helptext_r(F("SCROLL < FOR SYNCED TIME"));
  }
}

FLASHMEM void set_global_delay_filter(uint8_t instance)
{
  global_delay_filter[instance].resonance(3);
  if (configuration.fx.delay_filter_mode[instance] == 0)
  {

    global_delay_filter_mixer[instance].gain(0, 1.0);
    global_delay_filter_mixer[instance].gain(1, 0.0);
    global_delay_filter_mixer[instance].gain(2, 0.0);
    global_delay_filter_mixer[instance].gain(3, 0.0);
  }
  else if (configuration.fx.delay_filter_mode[instance] == 1)
  {
    global_delay_filter[instance].frequency(configuration.fx.delay_filter_freq[instance] / 1.7);
    global_delay_filter_mixer[instance].gain(0, 0.0);
    global_delay_filter_mixer[instance].gain(1, 1.0);
  }
  else if (configuration.fx.delay_filter_mode[instance] == 2)
  {
    global_delay_filter[instance].frequency(configuration.fx.delay_filter_freq[instance] / 1.6);
    global_delay_filter_mixer[instance].gain(0, 0.0);
    global_delay_filter_mixer[instance].gain(2, 1.0);
  }
  else if (configuration.fx.delay_filter_mode[instance] == 3)
  {
    global_delay_filter[instance].frequency(configuration.fx.delay_filter_freq[instance] * 2.6);
    global_delay_filter_mixer[instance].gain(0, 0.0);
    global_delay_filter_mixer[instance].gain(3, 1.0);
  }
}

FLASHMEM void print_delay_filter_mode(uint8_t instance, uint8_t param)
{
  uint8_t x = 0;
  if (instance == 0)
    x = 10;
  else if (instance == 1)
    x = 26;
  setModeColor(param);
  setCursor_textGrid_small(x, 10);
  if (configuration.fx.delay_filter_mode[instance] == 0)
    display.print(F("OFF "));

  else if (configuration.fx.delay_filter_mode[instance] == 1)
    display.print(F("LOW "));
  else if (configuration.fx.delay_filter_mode[instance] == 2)
    display.print(F("BAND"));
  else if (configuration.fx.delay_filter_mode[instance] == 3)
    display.print(F("HIGH"));
  set_global_delay_filter(instance);
}

FLASHMEM void print_delay_filter_freq(uint8_t instance, uint8_t param)
{
  uint8_t x = 0;
  if (instance == 0)
    x = 10;
  else if (instance == 1)
    x = 26;
  setModeColor(param);
  print_small_intbar(x - 4, 11, configuration.fx.delay_filter_freq[instance] / 100, param, 1, 1);
  set_global_delay_filter(instance);
}

FLASHMEM void print_delay_multiplier(uint8_t instance, uint8_t param)
{
  setModeColor(param);

  if (instance == 0)
  {
    setCursor_textGrid_small(6, 3);
    print_formatted_number(configuration.fx.delay_multiplier[instance], 2, 1, 1);
  }
  else
  {
    setCursor_textGrid_small(22, 3);
    print_formatted_number(configuration.fx.delay_multiplier[instance], 2, 18, 1);
  }
  // display.print(configuration.fx.delay_multiplier[instance]);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(F("x"));
  print_delay_time(instance, 99);
  set_global_delay_filter(instance);
}

extern AudioEffectGate* Gate[2];

FLASHMEM void update_selective_values_master_effects()
{
  print_delay_sync_status(0);
  print_delay_sync_status(1);

  if (menu_item_check(1))
  {
    print_delay_multiplier(0, 1);
    print_small_intbar(43, 20, braids_osc.rev_send, 48, 0, 0);
  }

  if (menu_item_check(2))
    print_delay_time(0, 2);

  if (menu_item_check(3))
    print_small_intbar(6, 7, configuration.fx.delay_feedback[0], 3, 1, 0);

  if (menu_item_check(4))
    print_small_panbar(6, 8, configuration.fx.delay_pan[0], 4);

  if (menu_item_check(5))
    print_small_intbar(6, 9, configuration.fx.delay_level_global[0], 5, 1, 0);

  if (menu_item_check(6))
    print_delay_filter_mode(0, 6);

  if (menu_item_check(7))
    print_delay_filter_freq(0, 7);

  if (menu_item_check(8))
    print_small_intbar(6, 13, configuration.fx.delay_level1[0], 8, 1, 0);
  if (menu_item_check(9))
    print_small_intbar(6, 14, configuration.fx.delay_level1[1], 9, 1, 0);
#if (NUM_DEXED>2)
  if (menu_item_check(10))
    print_small_intbar(6, 15, configuration.fx.delay_level1[2], 10, 1, 0);
  if (menu_item_check(11))
    print_small_intbar(6, 16, configuration.fx.delay_level1[3], 11, 1, 0);
#else
  if (menu_item_check(10))
    print_small_intbar(6, 15, 0, 10, 1, 0);
  if (menu_item_check(11))
    print_small_intbar(6, 16, 0, 11, 1, 0);
#endif
  if (menu_item_check(12))
    print_small_intbar(6, 17, configuration.fx.ep_delay_send_1, 12, 1, 0);
  if (menu_item_check(13))
    print_small_intbar(6, 18, microsynth[0].delay_send[0], 13, 1, 0);
  if (menu_item_check(14))
    print_small_intbar(6, 19, microsynth[1].delay_send[0], 14, 1, 0);
  if (menu_item_check(15))
    print_small_intbar(6, 20, braids_osc.delay_send_1, 15, 1, 0);
  if (menu_item_check(16))
    print_small_intbar(6, 21, configuration.fx.delay1_to_delay2, 16, 1, 0);
  if (menu_item_check(17))
    print_small_intbar(6, 22, configuration.fx.delay_to_reverb[0], 17, 1, 0);


  if (menu_item_check(18))
    print_delay_multiplier(1, 18);

  if (menu_item_check(19))
    print_delay_time(1, 19);

  if (menu_item_check(20))
    print_small_intbar(22, 7, configuration.fx.delay_feedback[1], 20, 1, 0);

  if (menu_item_check(21))
    print_small_panbar(22, 8, configuration.fx.delay_pan[1], 21);

  if (menu_item_check(22))
    print_small_intbar(22, 9, configuration.fx.delay_level_global[1], 22, 1, 0);

  if (menu_item_check(23))
    print_delay_filter_mode(1, 23);

  if (menu_item_check(24))
    print_delay_filter_freq(1, 24);

  if (menu_item_check(25))
    print_small_intbar(22, 13, configuration.fx.delay_level2[0], 25, 1, 0);

  if (menu_item_check(26))
    print_small_intbar(22, 14, configuration.fx.delay_level2[1], 26, 1, 0);
#if (NUM_DEXED>2)
  if (menu_item_check(27))
    print_small_intbar(22, 15, configuration.fx.delay_level2[2], 27, 1, 0);
  if (menu_item_check(28))
    print_small_intbar(22, 16, configuration.fx.delay_level2[3], 28, 1, 0);
#else
  if (menu_item_check(27))
    print_small_intbar(22, 15, 0, 27, 1, 0);
  if (menu_item_check(28))
    print_small_intbar(22, 16, 0, 28, 1, 0);
#endif

  if (menu_item_check(29))
    print_small_intbar(22, 17, configuration.fx.ep_delay_send_2, 29, 1, 0);
  if (menu_item_check(30))
    print_small_intbar(22, 18, microsynth[0].delay_send[1], 30, 1, 0);
  if (menu_item_check(31))
    print_small_intbar(22, 19, microsynth[1].delay_send[1], 31, 1, 0);
  if (menu_item_check(32))
    print_small_intbar(22, 20, braids_osc.delay_send_2, 32, 1, 0);
  if (menu_item_check(33))
    print_small_intbar(22, 21, configuration.fx.delay2_to_delay1, 33, 1, 0);
  if (menu_item_check(34))
    print_small_intbar(22, 22, configuration.fx.delay_to_reverb[1], 34, 1, 0);

#ifdef GALACTIC_REVERBS
  if (menu_item_check(MASTER_FX_REVERB_TYPE)) {
    setModeColor(MASTER_FX_REVERB_TYPE);
    setCursor_textGrid_small(43, 3);
    display.print(reverb_type_name(configuration.fx.reverb_type));
  }
  if (reverb_is_galactic()) {
    for (uint8_t item = 35; item <= 39; item++) {
      const char* label;
      uint8_t* value = galactic_row(item, &label);
      if (value && menu_item_check(item))
        print_small_intbar(43, item - 31, *value, item, 1, 1);
    }
  }
  else
#endif
  {
    if (menu_item_check(35))
      print_small_intbar(43, 4, configuration.fx.reverb_roomsize, 35, 1, 0);
    if (menu_item_check(36))
      print_small_intbar(43, 5, configuration.fx.reverb_lowpass, 36, 1, 0);
    if (menu_item_check(37))
      print_small_intbar(43, 6, configuration.fx.reverb_lodamp, 37, 1, 0);
    if (menu_item_check(38))
      print_small_intbar(43, 7, configuration.fx.reverb_hidamp, 38, 1, 0);
    if (menu_item_check(39))
      print_small_intbar(43, 8, configuration.fx.reverb_diffusion, 39, 1, 0);
  }
  if (menu_item_check(40))
    print_small_intbar(43, 9, configuration.fx.reverb_level, 40, 1, 0);

  if (menu_item_check(41))
    print_small_intbar(43, 13, configuration.fx.reverb_send[0], 41, 1, 0);
  if (menu_item_check(42))
    print_small_intbar(43, 14, configuration.fx.reverb_send[1], 42, 1, 0);
#if (NUM_DEXED>2)
  if (menu_item_check(43))
    print_small_intbar(43, 15, configuration.fx.reverb_send[2], 43, 1, 0);
  if (menu_item_check(44))
    print_small_intbar(43, 16, configuration.fx.reverb_send[3], 44, 1, 0);
#else
  if (menu_item_check(43))
    print_small_intbar(43, 15, 0, 43, 1, 0);
  if (menu_item_check(44))
    print_small_intbar(43, 16, 0, 44, 1, 0);
#endif
  if (menu_item_check(45))
    print_small_intbar(43, 17, configuration.fx.ep_reverb_send, 45, 1, 0);
  if (menu_item_check(46))
    print_small_intbar(43, 18, microsynth[0].rev_send, 46, 1, 0);
  if (menu_item_check(47))
    print_small_intbar(43, 19, microsynth[1].rev_send, 47, 1, 0);
  if (menu_item_check(48))
  {
    print_small_intbar(43, 20, braids_osc.rev_send, 48, 1, 0);
    print_delay_multiplier(0, 1);
  }

  display.setTextColor(COLOR_SYSTEXT, GREY3);
  setCursor_textGrid_small(1 + 5, 6);
  display.print(Gate[0]->get_threshold());
  setCursor_textGrid_small(22, 6);
  display.setTextColor(COLOR_SYSTEXT, GREY2);
  display.print(Gate[1]->get_threshold());
}

// ---- master effects page: input level gauges right of the DELAY A, DELAY B
// and REVERB headers. -48 .. 0 dB like the mixer's meters: green, yellow from
// -12 dB, red from about -5 dB (close to clipping); the peak falls back slowly.
static constexpr int16_t MFX_GAUGE_W = 38;              // pixels for -48 .. 0 dB
static constexpr int16_t MFX_GAUGE_H = 5;
static constexpr int16_t MFX_GAUGE_Y = 2 * 10 + 1;      // in the header row (row 2)
static constexpr int16_t MFX_GAUGE_YEL = MFX_GAUGE_W * 3 / 4;    // -12 dB
static constexpr int16_t MFX_GAUGE_RED = MFX_GAUGE_W * 9 / 10;   // ~-5 dB
static const int16_t mfx_gauge_x[3] = { CHAR_width_small * 9, CHAR_width_small * 25, CHAR_width_small * 40 };
static uint8_t mfx_gauge_shown[3];

FLASHMEM static float mfx_peak(AudioAnalyzePeak& p)
{
  return p.available() ? p.read() : 0.0f;
}

FLASHMEM static uint8_t mfx_gauge_len(float p)
{
  if (!(p > 0.004f)) // also catches NaN
    return 0;
  if (p >= 1.0f)
    return MFX_GAUGE_W;
  const float w = (20.0f * log10f(p) + 48.0f) * (MFX_GAUGE_W / 48.0f);
  return (w <= 0.0f) ? 0 : (w >= MFX_GAUGE_W) ? MFX_GAUGE_W : (uint8_t)w;
}

// fill gauge pixels [a, b) using the green / yellow / red zones
FLASHMEM static void mfx_gauge_fill(int16_t x, int16_t a, int16_t b)
{
  if (a < MFX_GAUGE_YEL) {
    const int16_t e = b < MFX_GAUGE_YEL ? b : MFX_GAUGE_YEL;
    checkWebRemote();
    display.fillRect(x + a, MFX_GAUGE_Y, e - a, MFX_GAUGE_H, GREEN);
  }
  if (b > MFX_GAUGE_YEL && a < MFX_GAUGE_RED) {
    const int16_t s = a > MFX_GAUGE_YEL ? a : MFX_GAUGE_YEL;
    const int16_t e = b < MFX_GAUGE_RED ? b : MFX_GAUGE_RED;
    checkWebRemote();
    display.fillRect(x + s, MFX_GAUGE_Y, e - s, MFX_GAUGE_H, YELLOW);
  }
  if (b > MFX_GAUGE_RED) {
    const int16_t s = a > MFX_GAUGE_RED ? a : MFX_GAUGE_RED;
    checkWebRemote();
    display.fillRect(x + s, MFX_GAUGE_Y, b - s, MFX_GAUGE_H, RED);
  }
}

FLASHMEM static void mfx_gauge(uint8_t i, float peak)
{
  const int16_t x = mfx_gauge_x[i];
  const uint8_t len = mfx_gauge_len(peak);
  uint8_t& shown = mfx_gauge_shown[i];
  if (len > shown) {
    mfx_gauge_fill(x, shown, len);
    shown = len;
  }
  else if (shown > 0) {
    const uint8_t fall = shown >= 2 ? 2 : 1;
    checkWebRemote();
    display.fillRect(x + shown - fall, MFX_GAUGE_Y, fall, MFX_GAUGE_H, COLOR_BACKGROUND);
    shown -= fall;
  }
}

// empty gauges (dark tracks); forget peaks from before the page was opened
FLASHMEM static void mfx_gauges_init(void)
{
  for (uint8_t i = 0; i < 3; i++) {
    checkWebRemote();
    display.fillRect(mfx_gauge_x[i], MFX_GAUGE_Y, MFX_GAUGE_W, MFX_GAUGE_H, COLOR_BACKGROUND);
    mfx_gauge_shown[i] = 0;
  }
  mfx_peak(delay_in_peak[0]);
  mfx_peak(delay_in_peak[1]);
  mfx_peak(reverb_in_peak_l);
  mfx_peak(reverb_in_peak_r);
}

FLASHMEM static void mfx_update_gauges(void)
{
  mfx_gauge(0, mfx_peak(delay_in_peak[0]));
  mfx_gauge(1, mfx_peak(delay_in_peak[1]));
  const float l = mfx_peak(reverb_in_peak_l), r = mfx_peak(reverb_in_peak_r);
  mfx_gauge(2, l > r ? l : r);
}

// a tap on a row selects it (the encoder then edits it as usual)
FLASHMEM static void handle_touchscreen_master_effects()
{
  const bool tap = TouchButton::isAreaPressed(0, 26, DISPLAY_WIDTH, 204);
  if (numTouchPoints == 0) step_buttons_armed = true;
  if (!tap || !step_buttons_armed) return;

  const uint8_t row = (ts.p.y + 1) / 10;         // text rows are 10 pixels high
  uint8_t item = 0;
  if (ts.p.x < 193) {                            // delay A, delay B
    const bool b = ts.p.x >= 97;
    if (row == 3) item = (ts.p.x - (b ? 96 : 0)) < 50 ? 1 : 2;
    else if (row >= 7 && row <= 11) item = row - 4;
    else if (row >= 13 && row <= 22) item = row - 5;
    if (item && b) item += 17;
  }
  else if (row >= 13 && row <= 20) item = row + 28;
#ifdef GALACTIC_REVERBS
  else if (row == 3) item = MASTER_FX_REVERB_TYPE;
#endif
  else if (row >= 4 && row <= 9) {
    item = row + 31;
#ifdef GALACTIC_REVERBS
    const char* label;
    if (item < 40 && reverb_is_galactic() && !galactic_row(item, &label)) item = 0;   // unused row
#endif
  }
  if (item == 0 || item == generic_temp_select_menu) return;

  const uint8_t prev = generic_temp_select_menu;
  global_edit_state = false;
  generic_temp_select_menu = item;
  menu_item_force = prev;
  update_selective_values_master_effects();
  menu_item_force = -1;
  helptext_r(F("SELECT PARAM."));
}

FLASHMEM void UI_func_master_effects(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);

    display.setCursor(CHAR_width_small * 5, DISPLAY_HEIGHT - CHAR_height_small);
    display.setTextColor(GREY2);
    display.setTextSize(1);

#ifdef PSRAM
    uint8_t size = external_psram_size;
    if (size != 0) {
      display.printf(PSTR("%2d MB PSRAM, MAX DELAY: 2x %dMS"), size, DELAY_MAX_TIME);
    }
    else {
      display.print(F("NO VALID PSRAM FOUND"));
    }
#else
    display.print(F("FOR LONGER DELAYS ADD PSRAM"));
#endif
    display.fillRect(0, 15, 95, 214, GREY4);
    display.fillRect(98, 15, 92, 214, GREY3);
    display.fillRect(193, 15, 127, 214, GREY4);

    step_buttons_armed = false;
    registerTouchHandler(handle_touchscreen_master_effects);
    print_static_text_master_effects();
    mfx_gauges_init();
    LCDML.FUNC_setLoopInterval(50);   // 20 Hz: the input level gauges
    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) && LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver)) {
      generic_temp_select_menu = 1;
    }
    generic_full_draw_required = true;
    update_selective_values_master_effects();
    generic_full_draw_required = false;

    helptext_l(back_text);
    helptext_r(F("SELECT PARAM."));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    if (LCDML.BT_checkEnter()) {
      global_edit_state = !global_edit_state;
      if (global_edit_state == 0 && generic_temp_select_menu == 0) {
        helptext_r(F("SELECT PARAM"));
      }
      else if (global_edit_state == 1 && generic_temp_select_menu != 0) {
        helptext_r(F("EDIT VALUE"));
      }
      update_selective_values_master_effects();
    }
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == 0) {
#ifdef GALACTIC_REVERBS
        // TYPE (item MASTER_FX_REVERB_TYPE) sits between 34 and 35;
        // rows a Galactic type does not use are skipped.
        const uint8_t prev = generic_temp_select_menu;
        if (e.down) {
          if (prev == 34) generic_temp_select_menu = MASTER_FX_REVERB_TYPE;
          else if (prev == MASTER_FX_REVERB_TYPE) generic_temp_select_menu = 35;
          else if (prev >= 35 && prev < 40 && reverb_is_galactic()) {
            const char* label;
            uint8_t next = prev + 1;
            while (next < 40 && !galactic_row(next, &label)) next++;   // unused rows
            generic_temp_select_menu = next;
          }
          else if (prev < 48) generic_temp_select_menu++;
          else generic_temp_select_menu = 1;
        }
        else if (e.up) {
          if (prev == 35) generic_temp_select_menu = MASTER_FX_REVERB_TYPE;
          else if (prev == MASTER_FX_REVERB_TYPE) generic_temp_select_menu = 34;
          else if (prev > 35 && prev <= 40 && reverb_is_galactic()) {
            const char* label;
            uint8_t next = prev - 1;
            while (next > 35 && !galactic_row(next, &label)) next--;   // unused rows
            generic_temp_select_menu = next;
          }
          else if (prev > 1) generic_temp_select_menu--;
          else generic_temp_select_menu = 48;
        }
        // the neighbour redraw in menu_item_check() only knows numeric
        // neighbours, so jumps redraw the old and new item explicitly
        if (generic_temp_select_menu != prev && abs((int)generic_temp_select_menu - (int)prev) != 1) {
          menu_item_force = prev;
          update_selective_values_master_effects();
          menu_item_force = -1;
        }
#else
        if (e.down && generic_temp_select_menu < 48)
          generic_temp_select_menu++;
        else if (e.down)
          generic_temp_select_menu = 1;
        else if (e.up && generic_temp_select_menu > 1)
          generic_temp_select_menu--;
        else if (e.up)
          generic_temp_select_menu = 48;
#endif
        update_selective_values_master_effects();
      }
      else {
        switch (generic_temp_select_menu) {
        case 1:
          configuration.fx.delay_multiplier[0] = constrain(configuration.fx.delay_multiplier[0] + (e.dir * 1), 1, 4);
          // multiplier 1
          print_delay_multiplier(0, 1);
          if (configuration.fx.delay_sync[0] > 0) {
            set_delay_sync(configuration.fx.delay_sync[0], 0); // go to MIDI Sync
          }
          break;

        case 2:
          // delay time
          master_effects_set_delay_time(0, e.dir * e.speed);
          print_delay_time(0, 2);
          print_delay_sync_status(0);
          break;

        case 3:
          master_effects_set_delay_feedback(0, e.dir * e.speed); // feedback instance 0
          print_small_intbar(6, 7, configuration.fx.delay_feedback[0], 3, 1, 0);
          break;

        case 4:
          // pan
          master_effects_set_delay_panorama(0, e.dir * e.speed);
          print_small_panbar(6, 8, configuration.fx.delay_pan[0], 4);
          break;

        case 5:
          // level
          master_effects_delay_level_global(0, e.dir * e.speed);
          print_small_intbar(6, 9, configuration.fx.delay_level_global[0], 5, 1, 0);
          break;

        case 6:
          configuration.fx.delay_filter_mode[0] = constrain(configuration.fx.delay_filter_mode[0] + (e.dir * 1), 0, 3);
          print_delay_filter_mode(0, 6);
          break;

        case 7:
          configuration.fx.delay_filter_freq[0] = constrain(configuration.fx.delay_filter_freq[0] + (e.dir * 50 * ENCODER[ENC_R].speed()), 0, 9999);
          print_delay_filter_freq(0, 7);
          break;

        case 8:
          configuration.fx.delay_level1[0] = constrain(configuration.fx.delay_level1[0] + (e.dir * ENCODER[ENC_R].speed()), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(0, 0, configuration.fx.delay_level1[0]);
          print_small_intbar(6, 13, configuration.fx.delay_level1[0], 8, 1, 0);
          break;

        case 9:
          configuration.fx.delay_level1[1] = constrain(configuration.fx.delay_level1[1] + (e.dir * ENCODER[ENC_R].speed()), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(0, 1, configuration.fx.delay_level1[1]);
          print_small_intbar(6, 14, configuration.fx.delay_level1[1], 9, 1, 0);
          break;
#if (NUM_DEXED>2)
        case 10:
          configuration.fx.delay_level1[2] = constrain(configuration.fx.delay_level1[2] + (e.dir * ENCODER[ENC_R].speed()), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(0, 2, configuration.fx.delay_level1[2]);
          print_small_intbar(6, 15, configuration.fx.delay_level1[2], 10, 1, 0);
          break;

        case 11:
          configuration.fx.delay_level1[3] = constrain(configuration.fx.delay_level1[3] + (e.dir * ENCODER[ENC_R].speed()), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(0, 3, configuration.fx.delay_level1[3]);
          print_small_intbar(6, 16, configuration.fx.delay_level1[3], 11, 1, 0);
          break;
#endif

        case 12:
          // epiano delay level
          configuration.fx.ep_delay_send_1 = constrain(configuration.fx.ep_delay_send_1 + (e.dir * ENCODER[ENC_R].speed()), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          global_delay_in_mixer[0]->gain(7, mapfloat(configuration.fx.ep_delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 5
          global_delay_in_mixer[0]->gain(8, mapfloat(configuration.fx.ep_delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 6
          print_small_intbar(6, 17, configuration.fx.ep_delay_send_1, 12, 1, 0);
          break;

        case 13:
          // microsynth 1 delay1 level
          microsynth[0].delay_send[0] = constrain(microsynth[0].delay_send[0] + (e.dir * ENCODER[ENC_R].speed()), 0, DELAY_LEVEL_MAX);
          global_delay_in_mixer[0]->gain(4, mapfloat(microsynth[0].delay_send[0], DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 2
          print_small_intbar(6, 18, microsynth[0].delay_send[0], 13, 1, 0);
          break;

        case 14:
          // microsynth 2 delay1 level
          microsynth[1].delay_send[0] = constrain(microsynth[1].delay_send[0] + (e.dir * ENCODER[ENC_R].speed()), 0, DELAY_LEVEL_MAX);
          global_delay_in_mixer[0]->gain(5, mapfloat(microsynth[1].delay_send[0], DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 3
          print_small_intbar(6, 19, microsynth[1].delay_send[0], 14, 1, 0);
          break;

        case 15:
          // braids delay level
          braids_osc.delay_send_1 = constrain(braids_osc.delay_send_1 + (e.dir * ENCODER[ENC_R].speed()), 0, DELAY_LEVEL_MAX);
          global_delay_in_mixer[0]->gain(6, mapfloat(braids_osc.delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 4
          print_small_intbar(6, 20, braids_osc.delay_send_1, 15, 1, 0);
          break;

        case 16:
          // delay1 to delay2
          configuration.fx.delay1_to_delay2 = constrain(configuration.fx.delay1_to_delay2 + (e.dir * ENCODER[ENC_R].speed()), 0, DELAY_LEVEL_MAX);
          global_delay_in_mixer[1]->gain(9, mapfloat(configuration.fx.delay1_to_delay2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));//previously 7
          print_small_intbar(6, 21, configuration.fx.delay1_to_delay2, 16, 1, 0);
          break;

        case 17:
          // delay1 to reverb send
          configuration.fx.delay_to_reverb[0] = constrain(configuration.fx.delay_to_reverb[0] + (e.dir * ENCODER[ENC_R].speed()), REVERB_LEVEL_MIN, REVERB_LEVEL_MAX);
          reverb_mixer_l.gain(REVERB_MIX_CH_AUX_DELAY1, mapfloat(configuration.fx.delay_to_reverb[0], REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, 1.0));
          reverb_mixer_r.gain(REVERB_MIX_CH_AUX_DELAY1, mapfloat(configuration.fx.delay_to_reverb[0], REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, 1.0));
          print_small_intbar(6, 22, configuration.fx.delay_to_reverb[0], 17, 1, 0);
          break;

        case 18:
          configuration.fx.delay_multiplier[1] = constrain(configuration.fx.delay_multiplier[1] + (e.dir * 1), 1, 4);
          if (configuration.fx.delay_sync[1] > 0) {
            set_delay_sync(configuration.fx.delay_sync[1], 1); // go to MIDI Sync
          }
          print_delay_multiplier(1, 18);
          break;

        case 19:
          // delay time
          master_effects_set_delay_time(1, e.dir * e.speed);
          print_delay_time(1, 19);
          print_delay_sync_status(1);
          break;

        case 20:
          master_effects_set_delay_feedback(1, e.dir * e.speed); // feedback
          print_small_intbar(22, 7, configuration.fx.delay_feedback[1], 20, 1, 0);
          break;

        case 21:
          // pan
          master_effects_set_delay_panorama(1, e.dir * e.speed);
          print_small_panbar(22, 8, configuration.fx.delay_pan[1], 21);
          break;

        case 22:
          // level
          master_effects_delay_level_global(1, e.dir * e.speed);
          print_small_intbar(22, 9, configuration.fx.delay_level_global[1], 22, 1, 0);
          break;

        case 23:
          configuration.fx.delay_filter_mode[1] = constrain(configuration.fx.delay_filter_mode[1] + (e.dir * 1), 0, 3);
          print_delay_filter_mode(1, 23);
          break;

        case 24:
          configuration.fx.delay_filter_freq[1] = constrain(configuration.fx.delay_filter_freq[1] + (50 * e.dir * e.speed), 0, 9999);
          print_delay_filter_freq(1, 24);
          break;

        case 25:
          //  delay2 send
          configuration.fx.delay_level2[0] = constrain(configuration.fx.delay_level2[0] + (e.dir * e.speed), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(1, 0, configuration.fx.delay_level2[0]);
          print_small_intbar(22, 13, configuration.fx.delay_level2[0], 25, 1, 0);
          break;

        case 26:
          //  delay2 send
          configuration.fx.delay_level2[1] = constrain(configuration.fx.delay_level2[1] + (e.dir * e.speed), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(1, 1, configuration.fx.delay_level2[1]);
          print_small_intbar(22, 14, configuration.fx.delay_level2[1], 26, 1, 0);
          break;
#if (NUM_DEXED>2)
        case 27:
          //  delay2 send
          configuration.fx.delay_level2[2] = constrain(configuration.fx.delay_level2[2] + (e.dir * e.speed), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(1, 2, configuration.fx.delay_level2[2]);
          print_small_intbar(22, 15, configuration.fx.delay_level2[2], 27, 1, 0);
          break;

        case 28:
          //  delay2 send
          configuration.fx.delay_level2[3] = constrain(configuration.fx.delay_level2[3] + (e.dir * e.speed), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          set_dexed_delay_level(1, 3, configuration.fx.delay_level2[3]);
          print_small_intbar(22, 16, configuration.fx.delay_level2[3], 28, 1, 0);
          break;
#endif

        case 29:
          // ep send
          configuration.fx.ep_delay_send_2 = constrain(configuration.fx.ep_delay_send_2 + (e.dir * e.speed), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
          global_delay_in_mixer[1]->gain(7, mapfloat(configuration.fx.ep_delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 5
          global_delay_in_mixer[1]->gain(8, mapfloat(configuration.fx.ep_delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 6
          print_small_intbar(22, 17, configuration.fx.ep_delay_send_2, 29, 1, 0);
          break;

        case 30:
          // microsynth 1 delay2 level
          microsynth[0].delay_send[1] = constrain(microsynth[0].delay_send[1] + (e.dir * e.speed), DELAY_TIME_MIN, DELAY_LEVEL_MAX);
          global_delay_in_mixer[1]->gain(4, mapfloat(microsynth[0].delay_send[1], DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 2
          print_small_intbar(22, 18, microsynth[0].delay_send[1], 30, 1, 0);
          break;

        case 31:
          // microsynth 2 delay2 level
          microsynth[1].delay_send[1] = constrain(microsynth[1].delay_send[1] + (e.dir * e.speed), DELAY_TIME_MIN, DELAY_LEVEL_MAX);
          global_delay_in_mixer[1]->gain(5, mapfloat(microsynth[1].delay_send[1], DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 3
          print_small_intbar(22, 19, microsynth[1].delay_send[1], 31, 1, 0);
          break;

        case 32:
          // braids delay2 level
          braids_osc.delay_send_2 = constrain(braids_osc.delay_send_2 + (e.dir * e.speed), 0, DELAY_LEVEL_MAX);
          global_delay_in_mixer[1]->gain(6, mapfloat(braids_osc.delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.0));//previously 4
          print_small_intbar(22, 20, braids_osc.delay_send_2, 32, 1, 0);
          break;

        case 33:
          configuration.fx.delay2_to_delay1 = constrain(configuration.fx.delay2_to_delay1 + (e.dir * e.speed), 0, DELAY_LEVEL_MAX);
          global_delay_in_mixer[0]->gain(9, mapfloat(configuration.fx.delay2_to_delay1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 0.9));//previously 7
          print_small_intbar(22, 21, configuration.fx.delay2_to_delay1, 33, 1, 0);
          break;

        case 34:
          // delay2 to reverb
          configuration.fx.delay_to_reverb[1] = constrain(configuration.fx.delay_to_reverb[1] + (e.dir * e.speed), REVERB_LEVEL_MIN, REVERB_LEVEL_MAX);
          reverb_mixer_l.gain(REVERB_MIX_CH_AUX_DELAY2, mapfloat(configuration.fx.delay_to_reverb[1], REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, 1.0));
          reverb_mixer_r.gain(REVERB_MIX_CH_AUX_DELAY2, mapfloat(configuration.fx.delay_to_reverb[1], REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, 1.0));
          print_small_intbar(22, 22, configuration.fx.delay_to_reverb[1], 34, 1, 0);
          break;

#ifdef GALACTIC_REVERBS
        case MASTER_FX_REVERB_TYPE:
          reverb_change_type(e.dir);
          print_master_effects_reverb_labels();
          generic_full_draw_required = true;
          update_selective_values_master_effects();
          generic_full_draw_required = false;
          break;
#endif

#ifdef GALACTIC_REVERBS
        case 35: case 36: case 37: case 38: case 39:
          if (reverb_is_galactic()) {
            const char* label;
            uint8_t* value = galactic_row(generic_temp_select_menu, &label);
            if (value) {
              *value = constrain(*value + e.dir * e.speed, 0, GALACTIC_PARAM_MAX);
              apply_reverb_type();
              print_small_intbar(43, generic_temp_select_menu - 31, *value, generic_temp_select_menu, 1, 1);
            }
            break;
          }
          // the plate's rows
          switch (generic_temp_select_menu) {
          case 35: reverb_roomsize(e.dir * e.speed); print_small_intbar(43, 4, configuration.fx.reverb_roomsize, 35, 1, 0); break;
          case 36: reverb_lowpass(e.dir * e.speed); print_small_intbar(43, 5, configuration.fx.reverb_lowpass, 36, 1, 0); break;
          case 37: reverb_lodamp(e.dir * e.speed); print_small_intbar(43, 6, configuration.fx.reverb_lodamp, 37, 1, 0); break;
          case 38: reverb_hidamp(e.dir * e.speed); print_small_intbar(43, 7, configuration.fx.reverb_hidamp, 38, 1, 0); break;
          case 39: reverb_diffusion(e.dir * e.speed); print_small_intbar(43, 8, configuration.fx.reverb_diffusion, 39, 1, 0); break;
          }
          break;
#else
        case 35:
          // reverb room size
          reverb_roomsize(e.dir * e.speed);
          print_small_intbar(43, 4, configuration.fx.reverb_roomsize, 35, 1, 0);
          break;

        case 36:
          reverb_lowpass(e.dir * e.speed);
          print_small_intbar(43, 5, configuration.fx.reverb_lowpass, 36, 1, 0);
          break;

        case 37:
          reverb_lodamp(e.dir * e.speed);
          print_small_intbar(43, 6, configuration.fx.reverb_lodamp, 37, 1, 0);
          break;

        case 38:
          reverb_hidamp(e.dir * e.speed);
          print_small_intbar(43, 7, configuration.fx.reverb_hidamp, 38, 1, 0);
          break;

        case 39:
          reverb_diffusion(e.dir * e.speed);
          print_small_intbar(43, 8, configuration.fx.reverb_diffusion, 39, 1, 0);
          break;
#endif

        case 40:
          reverb_level(e.dir * e.speed);
          print_small_intbar(43, 9, configuration.fx.reverb_level, 40, 1, 0);
          break;

        case 41:
          master_effects_set_reverb_send(0, e.dir * e.speed);
          print_small_intbar(43, 13, configuration.fx.reverb_send[0], 41, 1, 0);
          break;

        case 42:
          master_effects_set_reverb_send(1, e.dir * e.speed);
          print_small_intbar(43, 14, configuration.fx.reverb_send[1], 42, 1, 0);
          break;
#if (NUM_DEXED>2)
        case 43:
          master_effects_set_reverb_send(2, e.dir * e.speed);
          print_small_intbar(43, 15, configuration.fx.reverb_send[2], 43, 1, 0);
          break;

        case 44:
          master_effects_set_reverb_send(3, e.dir * e.speed);
          print_small_intbar(43, 16, configuration.fx.reverb_send[3], 44, 1, 0);
          break;
#endif

        case 45:
          // epiano reverb send
          configuration.fx.ep_reverb_send = constrain(configuration.fx.ep_reverb_send + (e.dir * e.speed), REVERB_SEND_MIN, REVERB_SEND_MAX);
          MD_sendControlChange(configuration.epiano.midi_channel, 91, configuration.fx.ep_reverb_send);
          reverb_mixer_r.gain(REVERB_MIX_CH_EPIANO, mapfloat(configuration.fx.ep_reverb_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 1.0)); // EPiano Reverb-Send
          reverb_mixer_l.gain(REVERB_MIX_CH_EPIANO, mapfloat(configuration.fx.ep_reverb_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 1.0)); // EPiano Reverb-Send
          print_small_intbar(43, 17, configuration.fx.ep_reverb_send, 45, 1, 0);
          break;

        case 46:
          microsynth[0].rev_send = constrain(microsynth[0].rev_send + (e.dir * e.speed), REVERB_SEND_MIN, REVERB_SEND_MAX);
          microsynth_mixer_reverb.gain(0, volume_transform(mapfloat(microsynth[0].rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
          print_small_intbar(43, 18, microsynth[0].rev_send, 46, 1, 0);
          break;

        case 47:
          microsynth[1].rev_send = constrain(microsynth[1].rev_send + (e.dir * e.speed), REVERB_SEND_MIN, REVERB_SEND_MAX);
          microsynth_mixer_reverb.gain(1, volume_transform(mapfloat(microsynth[1].rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
          print_small_intbar(43, 19, microsynth[1].rev_send, 47, 1, 0);
          break;

        case 48:
          braids_osc.rev_send = constrain(braids_osc.rev_send + (e.dir * e.speed), REVERB_SEND_MIN, REVERB_SEND_MAX);
          braids_mixer_reverb.gain(0, volume_transform(mapfloat(braids_osc.rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
          braids_mixer_reverb.gain(1, volume_transform(mapfloat(braids_osc.rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
          print_small_intbar(43, 20, braids_osc.rev_send, 48, 1, 0);
          break;
        }
      }
    }
    mfx_update_gauges();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void sysinfo_reload_prev_voice(DxPoolSettings settings)
{
  if (!seq_any_running()) {
    MicroDexed[0]->keyup(MIDI_E4);
    MicroDexed[0]->keyup(MIDI_G3);
    MicroDexed[0]->keyup(MIDI_AIS5);
    MicroDexed[0]->keyup(MIDI_D5);
    MicroDexed[0]->keyup(MIDI_D4);
    MicroDexed[0]->keyup(MIDI_F4);

    // reload current(previous active) dexed0 patch
    MicroDexed[0]->setGain(midi_volume_transform(map(configuration.dexed[0].sound_intensity, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127)));
    load_sd_voice(settings.pool, settings.bank, settings.voice, 0);
    configuration.dexed[0].transpose = settings.transpose;
    MicroDexed[0]->setTranspose(configuration.dexed[0].transpose);
  }
}

// #ifdef PSRAM
// extern uint8_t psramspeed;
// #endif

FLASHMEM void UI_func_information(uint8_t param)
{
  static uint16_t loopMs = 0;
  static uint8_t sysinfo_logo_version = 0;
  static bool sysinfo_page_at_bootup_shown_once = false;
  static uint8_t sysinfo_chord_state = 0;
  static DxPoolSettings oldSettings;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    //registerScope(180, 150, 128, 50);
    sysinfo_chord_state = 0;
    char version_string[display_cols + 10 + 1];
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    generate_version_string(version_string, sizeof(version_string));
    display.setCursor(CHAR_width_small * 4 - 1, CHAR_height_small * 19);
    display.setTextSize(1);
    display.print(version_string);
    display.setCursor(CHAR_width_small * 4 - 1, CHAR_height_small * 21);
    display.print(sd_string);
    display.setCursor(CHAR_width_small * 4 - 1, CHAR_height_small * 23);
    display.setTextColor(GREY2);
    display.print(F("COMPILED FOR "));
    display.setTextColor(RED);
#ifdef COMPILE_FOR_PROGMEM
    display.print(F("PROGMEM"));
#endif
#ifdef COMPILE_FOR_PSRAM
    display.print(F("PSRAM ;-)"));
#endif
#ifdef COMPILE_FOR_SDCARD
    display.print(F("SD CARD"));
#endif
    display.setTextColor(GREY1);
    display.setCursor(CHAR_width_small * 34 - 2, CHAR_height_small * 25);
    display.print(F("CPU"));
    display.setCursor(CHAR_width_small * 41 - 2, CHAR_height_small * 25);
    display.print(F("%"));
    display.setCursor(CHAR_width_small * 43 - 2, CHAR_height_small * 25);
    display.print(F("TEMP"));
    display.setCursor(CHAR_width_small * 51 - 2, CHAR_height_small * 25);
    display.print(F("C"));
    display.setCursor(CHAR_width_small * 4 - 2, CHAR_height_small * 25);
    display.setTextColor(COLOR_BACKGROUND, GREY2);
#ifdef DEBUG
    display.setTextColor(COLOR_SYSTEXT, RED);
#endif
    display.print(F("DEBUG"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);
    if (remote_active)
      display.setTextColor(COLOR_SYSTEXT, RED);
    display.print(F("REMOTE_CON"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));

    display.setTextColor(COLOR_BACKGROUND, GREY2);
    if (external_psram_size != 0)
      display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
    else
      display.setTextColor(COLOR_BACKGROUND, GREY2);
    display.print(F("PSRAM:"));
    display.print(F(" "));
    if (external_psram_size != 0)
    {
      display.print(external_psram_size);
      display.print(PSTR(" MB"));
    }
    else
    {
      display.print(PSTR("NONE"));
    }

    display.setCursor(CHAR_width_small * 4 - 2, CHAR_height_small * 27);
    display.setTextColor(COLOR_BACKGROUND, GREY2);
#ifdef I2S_AUDIO_ONLY
    display.setTextColor(COLOR_SYSTEXT, GREY2);
#endif
    display.print(F("I2S"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);

#ifdef TEENSY_AUDIO_BOARD
    display.setTextColor(COLOR_SYSTEXT, GREY2);
#endif
    display.print(F("T_AUDIO"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);

#ifdef MIDI_DEVICE_DIN
    display.setTextColor(COLOR_SYSTEXT, GREY2);
#endif
    display.print(F("MIDI DIN"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);

#ifdef MIDI_DEVICE_USB
    display.setTextColor(COLOR_SYSTEXT, GREY2);
#endif
    display.print(F("MIDI USB"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);

#ifdef MIDI_DEVICE_USB_HOST
    display.setTextColor(COLOR_SYSTEXT, GREY2);
#endif
    display.print(F("USB HOST"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);

#ifdef AUDIO_DEVICE_USB
    display.setTextColor(COLOR_SYSTEXT, GREY2);
#endif
    display.print(F("AUDIO USB"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F(" "));
    display.setTextColor(COLOR_BACKGROUND, GREY2);

    /////SPDIF
    display.setTextColor(GREY1);
    display.setCursor(CHAR_width_small * 8 - 2, CHAR_height_small * 29);
    display.print(F("SPDIF IN:"));
    display.setCursor(CHAR_width_small * 21 - 2, CHAR_height_small * 29);
    display.print(F("FREQ:"));

    /// CAPACITIVE TOUCH STATUS
#ifdef CAPACITIVE_TOUCH_DISPLAY
    display.setCursor(CHAR_width_small * 34 - 2, CHAR_height_small * 29);
    if (touch_ic_found)
      display.setTextColor(COLOR_BACKGROUND, GREEN);
    else
      display.setTextColor(COLOR_BACKGROUND, RED);
    display.print(F("TOUCH"));
    display.setTextColor(GREY1);
#endif

    // #ifdef PSRAM
    //  display.setCursor(CHAR_width_small * 40 - 2, CHAR_height_small * 29);
    //  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    //  display.print("PSRAM ");
    //  display.print(psramspeed);
    //  display.print("MHz");
    // #endif

    if (!seq_any_running()) {
      oldSettings.pool = configuration.dexed[0].pool;
      oldSettings.bank = configuration.dexed[0].bank;
      oldSettings.voice = configuration.dexed[0].voice;
      oldSettings.transpose = configuration.dexed[0].transpose;
      load_sd_voice(0, 1, 21, 0);
      MicroDexed[0]->setGain(0.9);
      MicroDexed[0]->keydown(MIDI_G3, 40);
      sysinfo_chord_state = 1;
    }
    //randomSeed(analogRead(0));
    if (random(2) == 0) {
      sysinfo_logo_version = 2;
      splash_screen2();
    }
    else {
      sysinfo_logo_version = 1;
      splash_screen1();
    }

    LCDML.FUNC_setLoopInterval(50); // 20Hz main loop refresh
    loopMs = 0;
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    if (loopMs % 250 == 0) { // 4Hz
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      display.setCursor(CHAR_width_small * 38 - 2, CHAR_height_small * 25);
      display.setTextSize(1);
      print_formatted_number(AudioProcessorUsage(), 3);
      display.setCursor(CHAR_width_small * 48 - 2, CHAR_height_small * 25);
      display.setTextSize(1);
      print_formatted_number(tempmonGetTemp(), 2);
    }

    if (sysinfo_logo_version == 1) {
      if (loopMs < 2000) {
        splash_draw_X((loopMs & 0b100) != 0);
      }
    }
    if (sysinfo_logo_version == 2) {
      draw_logo2(0, loopMs / 50);
    }

    if (!seq_any_running()) {
      switch (sysinfo_chord_state) {
      case 1:
        if (loopMs >= 200) {
          MicroDexed[0]->keydown(MIDI_D4, 55);
          sysinfo_chord_state++;
        }
        break;
      case 2:
        if (loopMs >= 400) {
          MicroDexed[0]->keydown(MIDI_F4, 60);
          MicroDexed[0]->keydown(MIDI_G4, 50);
          MicroDexed[0]->keydown(MIDI_AIS5, 50);
          MicroDexed[0]->keydown(MIDI_D5, 60);
          sysinfo_chord_state++;
        }
        break;
      case 3:
        if (loopMs >= 1100) {
          MicroDexed[0]->keyup(MIDI_G3);
          MicroDexed[0]->keyup(MIDI_D4);
          MicroDexed[0]->keyup(MIDI_F4);
          MicroDexed[0]->keyup(MIDI_G4);
          MicroDexed[0]->keyup(MIDI_AIS5);
          MicroDexed[0]->keyup(MIDI_D5);
          sysinfo_chord_state++;
        }
        break;
      case 4:
        if (loopMs >= 2800) {
          sysinfo_reload_prev_voice(oldSettings);
          sysinfo_chord_state = 0;
          if (configuration.sys.load_at_startup_page == 50 && sysinfo_page_at_bootup_shown_once == false) {
            sysinfo_page_at_bootup_shown_once = true;
            LCDML.MENU_goRoot();
          }
          else {
            helptext_l(back_text);
          }
        }
        break;
      }
    }

    loopMs += 50;
    if (loopMs == 20000) { // repeat animation every 20s
      loopMs = 0;
    }
    if (loopMs == 600) {
      registerScope(200, 150, 108, 45);
    }


  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterScope();
    sysinfo_reload_prev_voice(oldSettings);
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

// Draws the BT status right-aligned on the menu header line.

#if defined (NO_BLUETOOTH)
;
#elif !defined(ESP_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE) && !defined (MDT_CIRCLE)  || defined (RA_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE)  ||  (defined(OLED_DISPLAYS) && defined (RA_DISPLAY))

#include "xiao_midi.h"

static char UI_bt_last_buf[15] = { 0 };
static bool UI_bt_first_call = true;

FLASHMEM void UI_bluetooth_status_cache_invalidate(void) {
  UI_bt_first_call = true;
  UI_bt_last_buf[0] = '\0';
}

FLASHMEM void UI_refresh_bluetooth_status(void) {
  const uint8_t MAX_LEN = 14;

  char buf[MAX_LEN + 1];

  if (!bt_enabled) {
    snprintf(buf, sizeof(buf), PSTR("BT: OFF"));
  }
  else if (bt_connected) {
    // Up to 10 chars of the connected device name.
    snprintf(buf, sizeof(buf), PSTR("BT: %.*s"), 10, bt_connected_name);
  }
  else if (bt_scanning) {
    // Animated dots. Fixed field width so the strip always repaints the
    // same 11-character area: "SCAN.  ", "SCAN.. ", "SCAN...".
    static uint8_t  tick = 0;
    static uint32_t tlast = 0;
    uint32_t now = millis();
    if (now - tlast >= 400) {
      tlast = now;
      tick = (tick + 1) % 3;
    }
    static const char* dots[3] = { ".", "..", "..." };
    snprintf(buf, sizeof(buf), PSTR("BT: SCAN%-3s"), dots[tick]);
  }
  else {
    snprintf(buf, sizeof(buf), PSTR("BT: --"));
  }

  // Cache: skip the clear+redraw when the text has not changed.
  if (!UI_bt_first_call && strcmp(buf, UI_bt_last_buf) == 0) return;
  UI_bt_first_call = false;
  strncpy(UI_bt_last_buf, buf, sizeof(UI_bt_last_buf));
  UI_bt_last_buf[MAX_LEN] = '\0';

  const uint8_t len = (uint8_t)strlen(buf);

  const int16_t X_RIGHT = 230;
  const int16_t X_MIN = 142;
  const int16_t Y_BAND = 7;
  const uint8_t Y_CLEAR = 6;
  const uint8_t H_CLEAR = 9;

  display.setTextSize(1);

  checkWebRemote();
  display.fillRect(X_MIN, Y_CLEAR, X_RIGHT - X_MIN, H_CLEAR, COLOR_BACKGROUND);
  display.console = false;

  display.setCursor(X_RIGHT - (len * 6), Y_BAND);

  if (!bt_enabled)       display.setTextColor(GREY2, COLOR_BACKGROUND);
  else if (bt_connected) display.setTextColor(DX_DARKCYAN, COLOR_BACKGROUND);
  else if (bt_scanning)  display.setTextColor(GREY2, COLOR_BACKGROUND);
  else                   display.setTextColor(GREY1, COLOR_BACKGROUND);

  display.print(buf);

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setTextSize(2);
}
#endif


extern AudioMultiBandCompressor MultiBandCompressor;

FLASHMEM void mb_set_master()
{
  // the compressor only computes while it is heard
  MultiBandCompressor.setBypass(!multiband_active);

  if (multiband_active)
  {
    finalized_mixer_l.gain(0, 0); // mute normal output
    finalized_mixer_r.gain(0, 0);
    finalized_mixer_l.gain(1, VOL_MAX_FLOAT);
    finalized_mixer_r.gain(1, VOL_MAX_FLOAT);
  }
  else // disable multiband output on finalized mixer
  {
    finalized_mixer_l.gain(0, VOL_MAX_FLOAT); // normal output, mute multiband
    finalized_mixer_r.gain(0, VOL_MAX_FLOAT);
    finalized_mixer_l.gain(1, 0);
    finalized_mixer_r.gain(1, 0);
  }
}

// FLASHMEM void mb_clear_caches()
// {
//   memset(ts.displayed_peak, 0, sizeof(ts.displayed_peak));
//   clear_volmeter(CHAR_width_small * 1, 228);
//   clear_volmeter(CHAR_width_small * 5, 228);
//   clear_volmeter(DISPLAY_WIDTH - CHAR_width_small * 8 + 2, 228);
//   clear_volmeter(DISPLAY_WIDTH - CHAR_width_small * 4 + 2, 228);
// }

extern AudioMultiBandCompressor MultiBandCompressor;
MultiBandCompressor_UI_t MultiBandUIparams;

// This is the main function that draws the entire crossover graphic.
// It uses a logarithmic scale for frequency mapping.
FLASHMEM void drawCrossoverFrequencies(const MultiBandCompressor_UI_t& p) {
  // Define the graphical area for the crossovers on the display.
  const int graph_y_pos = 2 * CHAR_height_small;
  const int graph_x_start = 0;
  const int graph_x_end = 320;

  // Clear the specific area where the graphic will be drawn.
  // This prevents drawing over old values.
  display.fillRect(graph_x_start, graph_y_pos - 5, graph_x_end, 30, COLOR_BACKGROUND);

  // Logarithmic scale mapping: log10(freq_hz) -> pixel_x.
  // Map the audible frequency range (20 Hz to 20000 Hz) to the screen width.
  const float min_freq_log = log10(20.0f);
  const float max_freq_log = log10(20000.0f);
  const float scale = (graph_x_end - graph_x_start) / (max_freq_log - min_freq_log);

  // Draw the main frequency axis line.
  display.drawLine(graph_x_start, graph_y_pos, graph_x_end, graph_y_pos, GREY2);

  // Helper lambda to convert a frequency in Hz to a pixel x-coordinate.
  auto freqToPixel = [&](float freq) {
    if (freq <= 0) return 0;
    return (int)((log10(freq) - min_freq_log) * scale) + graph_x_start;
    };

  // Helper lambda to draw a vertical line and label for a single crossover.
  auto drawCrossoverLine = [&](float freq, uint16_t color, const char* band_label) {
    int x_px = freqToPixel(freq);
    display.drawLine(x_px, graph_y_pos - 5, x_px, graph_y_pos + 5, color);

    // Format the frequency string for display (e.g., "1.5KHz" or "500Hz").
    char freq_str[20];
    display.setTextColor(color);

    // Convert the frequency to a string using a more reliable function
    if (freq >= 1000.0f) {
      float k_freq = freq / 1000.0f;
      dtostrf(k_freq, 0, 1, freq_str); // Convert float to string with 1 decimal place
      strcat(freq_str, PSTR("KHz"));
    }
    else if (freq > 0) {
      dtostrf(freq, 0, 0, freq_str); // Convert float to string with 0 decimal places
      strcat(freq_str, PSTR("Hz"));
    }
    else {
      strcpy(freq_str, PSTR("0Hz"));
    }

    // Position and print the frequency label
    display.setCursor(x_px - (strlen(freq_str) * CHAR_width_small / 2), graph_y_pos + 8);
    display.print(freq_str);

    // Position and print the band label
    display.setCursor(x_px - (strlen(band_label) * CHAR_width_small / 2), graph_y_pos + 18);
    display.print(band_label);
    };

  // Retrieve the actual calculated frequencies from the global compressor instance.
  float crossover1_freq = MultiBandCompressor.getCrossover1Hz();
  float crossover2_freq = MultiBandCompressor.getCrossover2Hz();
  float crossover3_freq = MultiBandCompressor.getCrossover3Hz();

  // Draw the three crossover lines and their labels.
  drawCrossoverLine(crossover1_freq, COLOR_DRUMS, PSTR("BAND 1/2"));
  drawCrossoverLine(crossover2_freq, COLOR_CHORDS, PSTR("BAND 2/3"));
  drawCrossoverLine(crossover3_freq, COLOR_PITCHSMP, PSTR("BAND 3/4"));
}

FLASHMEM void drawSoloButton(int x, int y, bool is_soloed) {
  int x_px = x * 6 - 4;
  int y_px = y * 10 - 5;
  int width_px = 19 * CHAR_width_small - 4;
  int height_px = 8 * CHAR_height_small + 2;

  // Draw the button border
  display.drawRect(x_px, y_px, width_px, height_px, is_soloed ? RED : GREY3);
  display.setTextColor(COLOR_SYSTEXT);
}

// ===================== UI parameter builders =============================
FLASHMEM void addMultiBandParameterEditors(MultiBandCompressor_UI_t& p) {
  // Clear parameter area but preserve header and controls
  checkWebRemote();
  display.fillRect(0, 70, 270, 130, COLOR_BACKGROUND);

  auto header = [](int x, int y, const char* t) {
    setCursor_textGrid_small(x, y);
    display.setTextSize(1);
    display.setTextColor(RED);
    display.print(t);
    };

  // Master Controls
  header(11, 5, PSTR("MASTER"));
  ui.setCursor(11, 6);
  addAutoUpdateParameterEditor_uint8_t(PSTR("GAIN"), 0, 100, &p.master_gain);
  addAutoUpdateParameterEditor_uint8_t(PSTR("MIX"), 0, 100, &p.master_mix);

  // Crossover Frequencies
  header(28, 5, PSTR("CROSSOVERS"));
  ui.setCursor(28, 6);
  addAutoUpdateParameterEditor_uint8_t(PSTR("LOW-MID"), 1, 100, &p.crossover1);
  addAutoUpdateParameterEditor_uint8_t(PSTR("MID-HIGH"), 1, 100, &p.crossover2);
  addAutoUpdateParameterEditor_uint8_t(PSTR("HIGH-TOP"), 1, 100, &p.crossover3);

  // Band 1 (Low)
  header(8, 10, PSTR("BAND 1 (LOW)"));
  ui.setCursor(8, 11);
  addAutoUpdateParameterEditor_uint8_t(PSTR("THRSH"), 0, 100, &p.band1_thresh);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RATIO"), 0, 100, &p.band1_ratio);
  addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 100, &p.band1_attack);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RELEASE"), 0, 100, &p.band1_release);
  addAutoUpdateParameterEditor_uint8_t(PSTR("GAIN"), 0, 100, &p.band1_gain);


  // Band 2 (Low-Mid)
  header(28, 10, PSTR("BAND 2 (LOW-MID)"));
  ui.setCursor(28, 11);
  addAutoUpdateParameterEditor_uint8_t(PSTR("THRSH"), 0, 100, &p.band2_thresh);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RATIO"), 0, 100, &p.band2_ratio);
  addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 100, &p.band2_attack);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RELEASE"), 0, 100, &p.band2_release);
  addAutoUpdateParameterEditor_uint8_t(PSTR("GAIN"), 0, 100, &p.band2_gain);


  // Band 3 (Mid-High)
  header(8, 17, PSTR("BAND 3 (MID-HIGH)"));
  ui.setCursor(8, 18);
  addAutoUpdateParameterEditor_uint8_t(PSTR("THRSH"), 0, 100, &p.band3_thresh);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RATIO"), 0, 100, &p.band3_ratio);
  addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 100, &p.band3_attack);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RELEASE"), 0, 100, &p.band3_release);
  addAutoUpdateParameterEditor_uint8_t(PSTR("GAIN"), 0, 100, &p.band3_gain);

  // Band 4 (High)
  header(28, 17, PSTR("BAND 4 (HIGH)"));
  ui.setCursor(28, 18);
  addAutoUpdateParameterEditor_uint8_t(PSTR("THRSH"), 0, 100, &p.band4_thresh);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RATIO"), 0, 100, &p.band4_ratio);
  addAutoUpdateParameterEditor_uint8_t(PSTR("ATTACK"), 0, 100, &p.band4_attack);
  addAutoUpdateParameterEditor_uint8_t(PSTR("RELEASE"), 0, 100, &p.band4_release);
  addAutoUpdateParameterEditor_uint8_t(PSTR("GAIN"), 0, 100, &p.band4_gain);

  // Add Solo button for Band 1, checking bit 0 of solo_mask
  drawSoloButton(8, 10, p.solo_mask & (1 << 0));
  // Add Solo button for Band 2, checking bit 1 of solo_mask
  drawSoloButton(28, 10, p.solo_mask & (1 << 1));
  // Add Solo button for Band 3, checking bit 2 of solo_mask
  drawSoloButton(8, 17, p.solo_mask & (1 << 2));
  // Add Solo button for Band 4, checking bit 3 of solo_mask
  drawSoloButton(28, 17, p.solo_mask & (1 << 3));
}

FLASHMEM void UI_func_multiband_dynamics(uint8_t param)
{
  // ****** SETUP: runs once when the UI page is entered *********
  if (LCDML.FUNC_setup())
  {
    registerTouchHandler(handle_touchscreen_multiband);
    //     registerScope(188, 0, 128, 64);
    ui.reset();
    ui.clear();

    setCursor_textGrid(0, 0);
    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(PSTR("MULTIBAND COMPRESSOR"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    addMultiBandParameterEditors(MultiBandUIparams);
    MultiBandCompressor.setUI(MultiBandUIparams);  // initial setup
    drawCrossoverFrequencies(MultiBandUIparams); // Draw the graphic once on startup
    TouchButton::drawButton(GRID.X[0], GRID.Y[1] + 7, PSTR("MULTI"), PSTR("BAND"), multiband_active ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
  }

  // ****** LOOP: runs continuously while the page is active *********
  if (LCDML.FUNC_loop())
  {
    ui.handle_input();
    // Update compressor parameters continuously
    MultiBandCompressor.setUI(MultiBandUIparams);
    if (MultiBandCompressor.getAndClearRedrawFlag())
      drawCrossoverFrequencies(MultiBandUIparams);
  }

  // ****** CLOSE: runs once when the page is exited *********
  if (LCDML.FUNC_close())
  {
    ui.clear();
    unregisterTouchHandler();
    //     unregisterScope();
  }
}

uint32_t totalBytesWritten;

FLASHMEM void encodeUint16(File& file, uint16_t value) {
  uint8_t bytes[] =
  {
      static_cast<uint8_t>(value & 0xFF),
      static_cast<uint8_t>(value >> 8)
  };
  file.write(reinterpret_cast<const uint8_t*>(bytes), sizeof(bytes));
}

FLASHMEM void encodeUint32(File& file, uint32_t value) {
  uint8_t bytes[] =
  {
      static_cast<uint8_t> (value & 0x000000FF),
      static_cast<uint8_t>((value & 0x0000FF00) >> 8),
      static_cast<uint8_t>((value & 0x00FF0000) >> 16),
      static_cast<uint8_t>((value & 0xFF000000) >> 24),
  };
  file.write(reinterpret_cast<const uint8_t*>(bytes), sizeof(bytes));
}

FLASHMEM void writeWavHeader(File file, unsigned int sampleRate, unsigned int channelCount) {
  // Write the main chunk ID
  static constexpr uint8_t mainChunkId[4] = { 'R', 'I', 'F', 'F' };
  file.write(mainChunkId, sizeof(mainChunkId));

  // Write the main chunk header
  uint32_t mainChunkSize = 0; // placeholder, will be written on closing
  encodeUint32(file, mainChunkSize);
  static constexpr uint8_t mainChunkFormat[4] = { 'W', 'A', 'V', 'E' };
  file.write(mainChunkFormat, sizeof(mainChunkFormat));

  // Write the sub-chunk 1 ("format") id and size
  static constexpr uint8_t fmtChunkId[4] = { 'f', 'm', 't', ' ' };
  file.write(fmtChunkId, sizeof(fmtChunkId));
  uint32_t fmtChunkSize = 16;
  encodeUint32(file, fmtChunkSize);

  // Write the format (PCM)
  uint16_t format = 1;
  encodeUint16(file, format);

  // Write the sound attributes
  encodeUint16(file, static_cast<uint16_t>(channelCount));
  encodeUint32(file, static_cast<uint32_t>(sampleRate));
  uint32_t byteRate = sampleRate * channelCount * 2;
  encodeUint32(file, byteRate);
  uint16_t blockAlign = channelCount * 2;
  encodeUint16(file, blockAlign);
  uint16_t bitsPerSample = 16;
  encodeUint16(file, bitsPerSample);

  // Write the sub-chunk 2 ("data") id and size
  static constexpr uint8_t dataChunkId[4] = { 'd', 'a', 't', 'a' };
  file.write(dataChunkId, sizeof(dataChunkId));
  uint32_t dataChunkSize = 0; // placeholder, will be written on closing
  encodeUint32(file, dataChunkSize);

  totalBytesWritten += 44;
}

// the page: file and time, a line of text, two level meters, the waveform
constexpr uint8_t REC_CARD_Y = 30, REC_STATUS_Y = 61, REC_METER_Y = 81, REC_METER_ROW = 13, REC_PLOT_Y = 114, REC_PLOT_H = 84;
constexpr uint8_t REC_SEGMENTS = 28;
DMAMEM static uint8_t rec_level[2];           // the lit segments, 255: draw all
DMAMEM static uint32_t rec_seconds;           // as shown

FLASHMEM static void recorder_draw_time(uint32_t seconds)
{
  if (seconds == rec_seconds) return;
  rec_seconds = seconds;
  char t[12];
  snprintf(t, sizeof(t), PSTR("%02u:%02u:%02u"), (unsigned)(seconds / 3600 % 100), (unsigned)(seconds / 60 % 60), (unsigned)(seconds % 60));
  pk_text2(DISPLAY_WIDTH - 8 * CHAR_width - 8, REC_CARD_Y + 7, t, 8, fm.wav_recorder_mode == 1 ? COLOR_SYSTEXT : GREY1, COLOR_BACKGROUND);
}

// the recordings that exist, from the directory; a file that is selected is shown as a waveform
DMAMEM static uint8_t rec_used[32];           // one bit for each number, set by the page's setup
// the file that is being drawn. (A File itself must not be DMAMEM: its constructor is constexpr,
// so it relies on start values, and RAM2 has none.) Valid while rec_view_state is 2.
DMAMEM static File* rec_view;
DMAMEM static int16_t rec_view_x;             // the next column
static bool rec_open;                         // the page is open and all this is set (not DMAMEM: starts as false)
DMAMEM static uint8_t rec_view_state;         // 0: nothing to do, 1: open the file, 2: draw
DMAMEM static uint8_t rec_view_channels;
DMAMEM static uint32_t rec_view_ms;           // when it was selected
DMAMEM static bool rec_saved;                 // the selected file is the take that was just recorded
DMAMEM static uint32_t rec_seconds_total;     // its length
DMAMEM static uint32_t rec_delete_ms;         // DELETE was pressed once, 0: no

// a recording that is played: read from the card piece by piece, it can be longer than the memory
struct RecPlay {
  File file;
  SampleStream* ring;
  uint32_t left;                              // bytes of the file still to read
  uint32_t frames;                            // the whole length
  uint32_t awake_ms;
  uint8_t channels;
  int16_t bar_x;                              // the position as shown
};
DMAMEM static RecPlay* rec_play;              // nullptr: nothing plays
#ifdef COMPILE_FOR_PSRAM
extern PitchSamplePlayer WAV_preview_PSRAM;
#endif

FLASHMEM static void draw_recorder_button();

FLASHMEM static bool recording_exists(int n) { return n >= 0 && n < 255 && (rec_used[n >> 3] >> (n & 7) & 1); }
FLASHMEM static void recording_add(int n) { if (n >= 0 && n < 255) rec_used[n >> 3] |= 1 << (n & 7); }

FLASHMEM static void recorder_clear_plot()
{
  pk_fill(0, REC_PLOT_Y, DISPLAY_WIDTH, REC_PLOT_H, GREY4);
  pk_fill(0, REC_PLOT_Y + REC_PLOT_H / 2, DISPLAY_WIDTH, 1, GREY3);
}

FLASHMEM static void recorder_view_end()
{
  if (rec_view_state == 2) {
    rec_view->close();
    delete rec_view;
    rec_view = nullptr;
  }
  rec_view_state = 0;
}

// the selected file: its length and size, and where a new recording goes to
FLASHMEM static bool recorder_view_open()
{
  char line[56];
  snprintf_P(line, sizeof(line), PSTR("/RECORDINGS/MDT_REC_%03d.wav"), temp_int);
  File f = SD.open(line);
  uint8_t h[44];
  const uint32_t size = f ? (uint32_t)f.size() : 0;
  const bool ok = size > sizeof(h) && f.read(h, sizeof(h)) == (int)sizeof(h) && h[34] == 16 && (h[22] == 1 || h[22] == 2);
  uint32_t seconds = 0;
  if (ok) {
    rec_view_channels = h[22];
    const uint32_t rate = h[24] | h[25] << 8 | (uint32_t)h[26] << 16;
    if (rate) seconds = (size - sizeof(h)) / (rate * 2 * rec_view_channels);
  }
  rec_seconds_total = seconds;
  if (rec_play == nullptr) recorder_draw_time(seconds);

  int next = temp_int + 1;                      // as startWavRecording() does it
  while (next < 255 && recording_exists(next)) next++;
  char to[24], len[16];
  if (next < 255) snprintf(to, sizeof(to), PSTR("NEW TAKE GOES TO %03d"), next);
  else strcpy_P(to, PSTR("RECORD REPLACES IT"));
  if (!ok) strcpy_P(len, PSTR("NO AUDIO"));
  else if (size < 1024 * 1024) snprintf(len, sizeof(len), PSTR("%u KB"), (unsigned)(size / 1024));
  else snprintf(len, sizeof(len), PSTR("%u.%u MB"), (unsigned)(size >> 20), (unsigned)((size >> 10) % 1024 * 10 / 1024));
  snprintf(line, sizeof(line), PSTR("%s   %s"), len, to);
  pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, rec_saved ? PSTR("SAVED") : PSTR("USED"), rec_saved ? GREEN : RED, line, COLOR_SYSTEXT);
  if (ok) rec_view = new File(f);
  else if (f) f.close();
  return ok && rec_view != nullptr;
}

FLASHMEM static void recorder_play_end()
{
  if (rec_play == nullptr) return;
#ifdef COMPILE_FOR_PSRAM
  sample_release(rec_play->ring, sizeof(SampleStream));       // stops the player
  extmem_free(rec_play->ring);
#endif
  rec_play->file.close();
  delete rec_play;
  rec_play = nullptr;
  pk_fill(0, REC_PLOT_Y + REC_PLOT_H + 1, DISPLAY_WIDTH, 3, COLOR_BACKGROUND);
  if (rec_open) recorder_draw_time(rec_seconds_total);
}

#ifdef COMPILE_FOR_PSRAM
// read up to 4 KB into the ring; false: it is full or the file has ended
FLASHMEM static bool recorder_play_fill()
{
  SampleStream* s = rec_play->ring;
  const uint32_t frame = 2 * rec_play->channels;
  if (s->ended) return false;
  const uint32_t at = s->written % s->frames, rest = rec_play->left / frame;
  const uint32_t room = s->frames - (s->written - __atomic_load_n(&s->played, __ATOMIC_ACQUIRE));
  const uint32_t want = min(rest, (uint32_t)4096 / frame);
  if (room < want) return false;
  const uint32_t n = min(want, s->frames - at);
  const int got = n ? (int)rec_play->file.read((uint8_t*)(s->data() + at * rec_play->channels), n * frame) : 0;
  if (got < (int)frame) {
    __atomic_store_n(&s->ended, 1, __ATOMIC_RELEASE);
    return false;
  }
  rec_play->left -= got;
  __atomic_store_n(&s->written, s->written + got / frame, __ATOMIC_RELEASE);
  return true;
}

FLASHMEM static void recorder_play_start()
{
  constexpr uint32_t RING = 32768;            // frames: 0.7 seconds for a slow card or a busy loop
  char path[40];
  snprintf_P(path, sizeof(path), PSTR("/RECORDINGS/MDT_REC_%03d.wav"), temp_int);
  File f = SD.open(path);
  uint8_t h[44];
  const uint32_t size = f ? (uint32_t)f.size() : 0;
  if (size > sizeof(h) && f.read(h, sizeof(h)) == (int)sizeof(h) && h[34] == 16 && (h[22] == 1 || h[22] == 2)) {
    SampleStream* ring = (SampleStream*)extmem_malloc(sizeof(SampleStream) + RING * 2 * h[22]);
    if (ring != nullptr) {
      const uint32_t bytes = size - sizeof(h);
      *ring = { RING, 0, 0, 0 };
      rec_play = new RecPlay{ f, ring, bytes, max(bytes / (2 * h[22]), (uint32_t)1), (uint32_t)millis(), h[22], 0 };
    }
  }
  if (rec_play == nullptr) {
    if (f) f.close();
    pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("ERROR"), RED, PSTR("CANNOT PLAY THIS FILE"), COLOR_SYSTEXT);
    return;
  }
  for (uint8_t i = 0; i < 6 && recorder_play_fill(); i++) {}
  WAV_preview_PSRAM.playStream(rec_play->ring, rec_play->channels);
}
#endif

// called by loop() on this page
FLASHMEM static void recorder_play_service()
{
  if (rec_delete_ms && millis() - rec_delete_ms > 4000) {     // not confirmed: as before
    rec_delete_ms = 0;
    draw_recorder_button();
    recorder_view_end();
    rec_view_state = 1;
  }
#ifdef COMPILE_FOR_PSRAM
  if (rec_play == nullptr) return;
  if (!WAV_preview_PSRAM.isPlaying()) {
    recorder_play_end();
    draw_recorder_button();
    return;
  }
  recorder_play_fill();
  const uint32_t played = __atomic_load_n(&rec_play->ring->played, __ATOMIC_ACQUIRE);
  recorder_draw_time(played / 44100);
  const int16_t x = (uint64_t)played * DISPLAY_WIDTH / rec_play->frames;
  if (x > rec_play->bar_x) {
    pk_fill(rec_play->bar_x, REC_PLOT_Y + REC_PLOT_H + 1, x - rec_play->bar_x, 3, GREEN);
    rec_play->bar_x = x;
  }
  if (millis() - rec_play->awake_ms > 1000) {                 // no screensaver while it plays
    rec_play->awake_ms = millis();
    resetScreenTimer();
  }
#endif
}

// called by loop() on this page: a few columns each time, each from some short
// parts of the file, so that a long recording is drawn as fast as a short one
FLASHMEM static void recorder_view_service()
{
  if (rec_view_state == 0 || fm.wav_recorder_mode == 1) return;
  if (rec_view_state == 1) {
    if (millis() - rec_view_ms < 120) return;                 // not while the numbers run
    rec_view_state = recorder_view_open() ? 2 : 0;
    rec_view_x = 0;
    return;
  }
  constexpr int HALF = REC_PLOT_H / 2;
  constexpr uint8_t PARTS = 3;
  const uint32_t t = micros(), frame = 2 * rec_view_channels;
  const uint32_t frames = ((uint32_t)rec_view->size() - 44) / frame;
  while (micros() - t < 2000) {
    if (rec_view_x >= DISPLAY_WIDTH) {
      recorder_view_end();
      return;
    }
    int16_t b[128];
    int lo = 0, hi = 0;
    for (uint8_t p = 0; p < PARTS; p++) {
      const uint32_t at = (uint64_t)frames * (rec_view_x * PARTS + p) / (DISPLAY_WIDTH * PARTS);
      rec_view->seek(44 + at * frame);
      const int got = rec_view->read((uint8_t*)b, sizeof(b)) / 2;
      for (int i = 0; i < got; i++) {
        if (b[i] < lo) lo = b[i];
        if (b[i] > hi) hi = b[i];
      }
    }
    display.drawLine(rec_view_x, REC_PLOT_Y + HALF - hi * (HALF - 1) / 32768, rec_view_x, REC_PLOT_Y + HALF - lo * (HALF - 1) / 32768, COLOR_PITCHSMP);
    rec_view_x++;
  }
}

// the level of the output, which is what gets recorded: one segment = 1.5 dB.
// Called by loop() on this page; it reads the mixer's peak meters.
FLASHMEM void recorder_meter()
{
  DMAMEM static uint32_t last_ms;
  if (!rec_open || !page_is(UI_func_recorder)) return;
  recorder_play_service();
  recorder_view_service();
  if (millis() - last_ms < 50) return;
  last_ms = millis();
  for (uint8_t c = 0; c < 2; c++) {
    AudioAnalyzePeak& p = c ? master_peak_r : master_peak_l;
    // no new blocks: the output is silent; the first value is as old as the last visit
    const bool fresh = p.available();
    float peak = fresh ? p.read() : 0;
    if (rec_level[c] == 255) peak = 0;
    int lit = peak < 0.008f ? 0 : (int)(REC_SEGMENTS + 1 + 20.0f * log10f(peak) / 1.5f);
    lit = constrain(lit, 0, (int)REC_SEGMENTS);
    int old = rec_level[c];
    if (old == 255) old = -1;
    else if (lit < old - 2) lit = old - 2;                    // falls slowly
    for (int i = 0; i < REC_SEGMENTS; i++) {
      if (old >= 0 && (i < lit) == (i < old)) continue;
      const uint16_t color = i >= lit ? GREY4 : i >= REC_SEGMENTS - 2 ? RED : i >= REC_SEGMENTS - 8 ? YELLOW : GREEN;
      pk_fill(16 + i * 11 - i / 4, REC_METER_Y + c * REC_METER_ROW, 9, 9, color);
    }
    rec_level[c] = lit;
  }
}

DMAMEM static uint32_t recorder_page_ms;      // last time a page was open that lets a recording run

FLASHMEM void startWavRecording()
{
  if (!SD.exists(PSTR("/RECORDINGS")))
    SD.mkdir(PSTR("/RECORDINGS"));

  char fullpath[CONFIG_FILENAME_LEN * 2];

  // never overwrite a previous recording: from the selected number on, use
  // the first file that does not exist yet (the selected one if all are taken)
  for (int i = temp_int; i <= 254; i++)
  {
    snprintf_P(fullpath, sizeof(fullpath), PSTR("/RECORDINGS/MDT_REC_%03d.wav"), i);
    if (!SD.exists(fullpath))
    {
      temp_int = i;
      break;
    }
  }
  snprintf_P(filename, CONFIG_FILENAME_LEN, PSTR("MDT_REC_%03d.wav"), temp_int);
  sprintf(fullpath, PSTR("/RECORDINGS/%s"), filename);

  recorder_play_end();
  recorder_view_end();
  recorder_clear_plot();
  rec_delete_ms = 0;
  record_x_pos = 0;
  record_timer = 0;
  totalBytesWritten = 0;                      // for the sizes in the WAV header
  recorder_page_ms = millis();
  if (SD.exists(fullpath))
  {
    // The SD library writes new data to the end of the
    // file, so to start a new recording, the old file
    // must be deleted before new data is written.
    SD.remove(fullpath);
  }
  frec = SD.open(fullpath, FILE_WRITE);

  // Write WAV header, "CD quality" 44.1KHz stereo
  writeWavHeader(frec, SAMPLE_RATE, 2);

  // start record
  if (frec)
  {
    record_queue_l.begin();
    record_queue_r.begin();
    fm.wav_recorder_mode = 1;
    recording_add(temp_int);
  }
}

short writeWavStereoBlock() {
  byte buffer[512];
  byte bufferL[256];
  byte bufferR[256];
  memcpy(bufferL, record_queue_l.readBuffer(), 256);
  memcpy(bufferR, record_queue_r.readBuffer(), 256);
  record_queue_l.freeBuffer();
  record_queue_r.freeBuffer();
  int b = 0;
  for (int i = 0; i < 512; i += 4)
  {
    buffer[i] = bufferL[b];
    buffer[i + 1] = bufferL[b + 1];
    buffer[i + 2] = bufferR[b];
    buffer[i + 3] = bufferR[b + 1];
    b = b + 2;
  }
  frec.write(buffer, 512);
  totalBytesWritten += 512;

  return (bufferL[1] * 256) + bufferL[0];
}

// write all 512 bytes to the SD card
void continueWavRecording()
{
  static constexpr int PLOT_HALFHEIGHT = REC_PLOT_H / 2;
  static constexpr int PLOT_Y_CENTER = REC_PLOT_Y + PLOT_HALFHEIGHT;

  static int16_t sampleValueMin = INT16_MAX;
  static int16_t sampleValueMax = INT16_MIN;

  static uint32_t lastPlotted = 0;

  if (record_queue_l.available() >= 2 && record_queue_r.available() >= 2)
  {
    const int16_t sampleValue = writeWavStereoBlock();
    sampleValueMin = std::min(sampleValueMin, sampleValue);
    sampleValueMax = std::max(sampleValueMax, sampleValue);

    if (record_timer - lastPlotted > 80 && page_is(UI_func_recorder))
    {
      lastPlotted = record_timer;
      const int16_t yFrom = constrain(sampleValueMin / (32768 / PLOT_HALFHEIGHT), -PLOT_HALFHEIGHT, +PLOT_HALFHEIGHT - 1);
      const int16_t yTo = constrain(sampleValueMax / (32768 / PLOT_HALFHEIGHT), -PLOT_HALFHEIGHT, +PLOT_HALFHEIGHT - 1);

      sampleValueMin = INT16_MAX;
      sampleValueMax = INT16_MIN;

      record_x_pos++;
      if (record_x_pos > DISPLAY_WIDTH - 1)
      {
        record_x_pos = 0;
      }

      display.drawLine(record_x_pos, PLOT_Y_CENTER - PLOT_HALFHEIGHT, record_x_pos, PLOT_Y_CENTER + PLOT_HALFHEIGHT - 1, GREY4);
      display.drawLine((record_x_pos + 1) % DISPLAY_WIDTH, PLOT_Y_CENTER - PLOT_HALFHEIGHT, (record_x_pos + 1) % DISPLAY_WIDTH, PLOT_Y_CENTER + PLOT_HALFHEIGHT - 1, COLOR_PITCHSMP);   // where it writes
      display.drawLine(record_x_pos, PLOT_Y_CENTER + yFrom, record_x_pos, PLOT_Y_CENTER + yTo, GREEN);

      recorder_draw_time(record_timer / 1000);
    }
  }
}

FLASHMEM void stopWavRecording()
{
  record_queue_l.end();
  record_queue_r.end();
  if (fm.wav_recorder_mode == 1)
  {
    // Flush all existing remaining data from the queues
    while (record_queue_l.available() > 0 && record_queue_r.available() > 0)
    {
      writeWavStereoBlock();
    }

    if (page_is(UI_func_recorder))   // (it may end on another page)
    {
      char line[CONFIG_FILENAME_LEN + 24];
      const uint32_t kb = frec.size() / 1024;
      if (kb < 1024) snprintf(line, sizeof(line), PSTR("%s   %u KB"), filename, (unsigned)kb);
      else snprintf(line, sizeof(line), PSTR("%s   %u.%u MB"), filename, (unsigned)(kb / 1024), (unsigned)(kb % 1024 * 10 / 1024));
      pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("SAVED"), GREEN, line, COLOR_SYSTEXT);
    }

    // Update the WAV header main chunk size and data sub-chunk size
    uint32_t mainChunkSize = totalBytesWritten - 8;  // 8 bytes RIFF header
    uint32_t dataChunkSize = totalBytesWritten - 44; // 44 bytes RIFF + WAVE headers
    frec.seek(4);
    encodeUint32(frec, mainChunkSize);
    frec.seek(40);
    encodeUint32(frec, dataChunkSize);

    frec.close();
    fm.wav_recorder_mode = 0;
  }
}

// called by loop() while a recording runs. The VOLUME page and the screensaver
// do not interrupt it; any other page ends and saves it.
FLASHMEM void recorder_service()
{
  const uint8_t id = LCDML.FUNC_getID();
  if (id == page_id(UI_func_recorder)
    || id == page_id(UI_func_volume)
    || id == page_id(mFunc_screensaver))
    recorder_page_ms = millis();
  if (millis() - recorder_page_ms > 500)      // (a change between these pages takes a moment)
    stopWavRecording();
  else
    continueWavRecording();
}

FLASHMEM static void draw_recorder_button()
{
  const bool rec = fm.wav_recorder_mode == 1;
  const TouchButton::Color c = rec ? TouchButton::BUTTON_INACTIVE : TouchButton::BUTTON_NORMAL;
  TouchButton::drawButton(GRID.X[1], GRID.Y[5], PSTR("FILE"), "-", c);
  TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("FILE"), "+", c);
  const bool used = !rec && recording_exists(temp_int);
#ifdef COMPILE_FOR_PSRAM
  if (rec_play) TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("STOP"), PSTR("PLAYING"), TouchButton::BUTTON_RED);
  else TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("PLAY"), PSTR("FILE"), used ? TouchButton::BUTTON_ACTIVE : TouchButton::BUTTON_INACTIVE);
#endif
  if (rec_delete_ms) TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("REALLY"), PSTR("DELETE"), TouchButton::BUTTON_RED);
  else TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("DELETE"), PSTR("FILE"), used ? TouchButton::BUTTON_NORMAL : TouchButton::BUTTON_INACTIVE);
  if (rec) TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("STOP"), PSTR("& SAVE"), TouchButton::BUTTON_RED);
  else TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("RECORD"), PSTR("START"), TouchButton::BUTTON_ACTIVE);
}

FLASHMEM static void draw_recorder_file()
{
  char name[24];
  snprintf(name, sizeof(name), PSTR("MDT_REC_%03d"), temp_int);
  // red: this number is recorded already
  pk_text2(10, REC_CARD_Y + 7, name, 11, fm.wav_recorder_mode == 0 && recording_exists(temp_int) ? RED : COLOR_SYSTEXT, COLOR_BACKGROUND);
}

// another number is selected: an existing recording gets drawn by recorder_view_service()
FLASHMEM static void recorder_select(bool saved = false)
{
  recorder_play_end();
  recorder_view_end();
  rec_delete_ms = 0;
  rec_saved = saved;
  draw_recorder_button();
  draw_recorder_file();
  recorder_clear_plot();
  if (fm.wav_recorder_mode == 1) return;        // (the page is opened again while it runs)
  if (recording_exists(temp_int)) {
    rec_view_state = 1;
    rec_view_ms = millis();
    return;
  }
  recorder_draw_time(0);
  pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("READY"), GREEN, PSTR("TURN: FILE NUMBER   PUSH: RECORD"), COLOR_SYSTEXT);
}

// DELETE has to be pressed twice
FLASHMEM static void recorder_delete()
{
  char line[48];
  if (rec_delete_ms == 0) {
    rec_delete_ms = max((uint32_t)millis(), (uint32_t)1);
    if (rec_view_state == 1) rec_view_state = 0;              // (its status line would replace the question)
    snprintf(line, sizeof(line), PSTR("MDT_REC_%03d?  PRESS AGAIN"), temp_int);
    pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("DELETE"), RED, line, COLOR_SYSTEXT);
    draw_recorder_button();
    return;
  }
  recorder_play_end();
  recorder_view_end();
  snprintf_P(line, sizeof(line), PSTR("/RECORDINGS/MDT_REC_%03d.wav"), temp_int);
  const bool ok = SD.remove(line);
  if (ok) rec_used[temp_int >> 3] &= ~(1 << (temp_int & 7));
  recorder_select();
  if (!ok) rec_view_state = 0;
  snprintf(line, sizeof(line), PSTR("MDT_REC_%03d"), temp_int);
  pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, ok ? PSTR("DELETED") : PSTR("CANNOT DELETE"), ok ? GREEN : RED, line, COLOR_SYSTEXT);
}

FLASHMEM static void handle_touchscreen_recorder()
{
  int16_t x, y;
  if (!pk_tap(x, y)) return;
  if (pk_on_button(x, y, 5, 5)) touch_push_encoder_r();
  else if (pk_on_button(x, y, 1, 5)) {
    encoderDir[ENC_R].Up(true);
    LCDML.BT_up();
  }
  else if (pk_on_button(x, y, 2, 5)) {
    encoderDir[ENC_R].Down(true);
    LCDML.BT_down();
  }
  else if (fm.wav_recorder_mode == 0 && recording_exists(temp_int)) {
#ifdef COMPILE_FOR_PSRAM
    if (pk_on_button(x, y, 3, 5)) {
      if (rec_play) recorder_play_end();
      else recorder_play_start();
      draw_recorder_button();
    }
#endif
    if (pk_on_button(x, y, 4, 5)) recorder_delete();
  }
}

// the number of a MDT_REC_nnn.wav file name, -1: another file
FLASHMEM static int recording_number(const char* name)
{
  const char* p = strstr(name, PSTR("MDT_REC_"));
  return p != NULL && isdigit(p[8]) ? atoi(p + 8) : -1;
}

FLASHMEM void UI_func_recorder(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    pk_page(PSTR("AUDIO RECORDER"), PSTR("/RECORDINGS   44.1 KHZ, 16 BIT, STEREO"));
    pk_card(0, REC_CARD_Y, DISPLAY_WIDTH, 29);
    rec_view_state = 0;
    rec_play = nullptr;
    rec_seconds_total = 0;
    pk_text(4, REC_METER_Y + 1, "L", 1, GREY1, COLOR_BACKGROUND);
    pk_text(4, REC_METER_Y + REC_METER_ROW + 1, "R", 1, GREY1, COLOR_BACKGROUND);
    rec_level[0] = rec_level[1] = 255;
    rec_seconds = UINT32_MAX;
    pk_armed = false;

    temp_int = 0;
    if (fm.wav_recorder_mode == 1)
    {
      temp_int = max(recording_number(frec.name()), 0);     // still running: its own number
    }
    else
    {
      // continue after the newest recording: the number after the highest existing file
      memset(rec_used, 0, sizeof(rec_used));
      File dir = SD.open(PSTR("/RECORDINGS"));
      while (dir)
      {
        File entry = dir.openNextFile();
        if (!entry)
          break;
        const int n = recording_number(entry.name());
        entry.close();
        recording_add(n);
        if (n >= temp_int && n <= 254)
          temp_int = min(n + 1, 254);
      }
      dir.close();
    }
    encoderDir[ENC_R].reset();
    registerTouchHandler(handle_touchscreen_recorder);
    recorder_select();
    rec_open = true;
    if (fm.wav_recorder_mode == 1) pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("REC"), RED, PSTR("RECORDING, PUSH TO STOP"), COLOR_SYSTEXT);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned && fm.wav_recorder_mode == 0) {
      const int old = temp_int;
      temp_int = constrain(temp_int + e.dir * e.speed, 0, 254);
      if (temp_int != old) recorder_select();
    }
    if (e.pressed) {
      if (fm.wav_recorder_mode == 0) {
        startWavRecording();
        rec_seconds = UINT32_MAX;
        recorder_draw_time(0);
        if (fm.wav_recorder_mode == 1) pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("REC"), RED, PSTR("RECORDING, PUSH TO STOP"), COLOR_SYSTEXT);
        else pk_status(0, REC_STATUS_Y, DISPLAY_WIDTH, PSTR("ERROR"), RED, PSTR("CANNOT WRITE TO THE SD CARD"), COLOR_SYSTEXT);
      }
      else {
        stopWavRecording();
        recorder_select(true);  // the new take stays selected: PLAY, DELETE, or RECORD the next one
        return;
      }
      draw_recorder_button();
      draw_recorder_file();
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    rec_open = false;
    recorder_play_end();
    recorder_view_end();
    unregisterTouchHandler();
    encoderDir[ENC_R].reset();
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
    temp_int = 0;
  }
}

FLASHMEM void print_braids_static_texts()
{
  display.setTextSize(1);
  global_edit_state = 0;

  setCursor_textGrid_small(1, 1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  display.print(F("BRAIDS"));

  setCursor_textGrid_small(31, 1);
  display.setTextColor(GREY1);
  display.print(F("SAVE"));
  setCursor_textGrid_small(37, 1);
  display.print(F("NAME"));

  display.setTextColor(GREY1);
  setCursor_textGrid_small(1, 3);
  display.print(F("VOLUME"));
  setCursor_textGrid_small(1, 4);
  display.print(F("SHAPE"));
  setCursor_textGrid_small(1, 5);
  display.print(F("COLOR"));
  setCursor_textGrid_small(1, 6);
  display.print(F("TIMBRE"));
  setCursor_textGrid_small(1, 7);
  display.print(F("COARSE"));
  setCursor_textGrid_small(1, 8);
  display.print(F("ATTACK"));
  setCursor_textGrid_small(1, 9);
  display.print(F("DECAY"));
  setCursor_textGrid_small(1, 10);
  display.print(F("SUSTAIN"));
  setCursor_textGrid_small(1, 11);
  display.print(F("RELEASE"));
  setCursor_textGrid_small(22, 3);
  display.print(F("FILTER"));
  setCursor_textGrid_small(22, 4);
  display.print(F("FREQ"));
  setCursor_textGrid_small(22, 5);
  display.print(F("RES"));
  setCursor_textGrid_small(32, 5);
  display.print(F("SPEED"));
  setCursor_textGrid_small(22, 6);
  display.print(F("LFO"));
  setCursor_textGrid_small(32, 6);
  display.print(F("L.SPD"));
  setCursor_textGrid_small(22, 7);
  display.print(F("REV. SEND"));
  setCursor_textGrid_small(22, 8);
  display.print(F("FLANGER"));
  setCursor_textGrid_small(39, 7);
  display.setTextColor(GREY2);
  display.print(F("<LR>"));
  display.setTextColor(GREY1);
  setCursor_textGrid_small(22, 9);
  display.print(F("DLY. SENDS"));
  setCursor_textGrid_small(22, 10);
  display.print(F("PANORAMA"));
  setCursor_textGrid_small(22, 11);
  display.print(F("MIDI CHN."));
  setCursor_textGrid_small(13, 7);
  display.print(F("STEPS"));
  setCursor_textGrid_small(16, 8);
  display.print(F("MS"));
  setCursor_textGrid_small(16, 9);
  display.print(F("MS"));
  setCursor_textGrid_small(16, 10);
  display.print(F("LEVL"));
  setCursor_textGrid_small(16, 11);
  display.print(F("MS"));
  setCursor_textGrid_small(45, 5);
  display.print(F("FILTERS"));

  // arrows
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(36, 4);
  display.print(F(">"));
}


uint8_t braids_presetno;
extern bool save_sd_braids_json(uint8_t number, uint8_t braidsmode);
extern bool load_sd_braids_json(uint8_t number, uint8_t braidsmode);
extern bool get_sd_braids_name(uint8_t number, uint8_t mode);

FLASHMEM void _print_braids_patchname(uint8_t number, uint8_t mode)
{
  if (check_sd_braids_patch_exists(number))
  {
    if (generic_temp_select_menu == 1 && global_edit_state == 1)  //while in selection of destination patch 
    {
      get_sd_braids_name(number, 1);
      display.print(braids_osc.temp_name);
    }
    else
    {
      get_sd_braids_name(number, 0);
      display.print(braids_osc.name);
    }
  }
  else
  {
    if (number > 0)
      display.print(F("-----EMPTY-----"));
  }
}

FLASHMEM void update_selective_values_braids()
{
  display.setTextSize(1);

  if (menu_item_check(0))
  {
    setModeColor(0);
    setCursor_textGrid_small(9, 1);
    display.printf(PSTR("P%02d"), braids_presetno);

    setCursor_textGrid_small(13, 1);
    _print_braids_patchname(braids_presetno, 0);
  }

  if (menu_item_check(1))
  {
    setModeColor(1);
    setCursor_textGrid_small(30, 1);
    if (global_edit_state == 0)
      display.print(F(" SAVE "));
    else
    {
      if (generic_temp_select_menu == 1)
      {
        display.print(F("SELECT"));
        display.setTextColor(COLOR_SYSTEXT, RED);
        setCursor_textGrid_small(9, 1);
        display.printf(PSTR("P%02d"), seq.cycle_touch_element);
        setCursor_textGrid_small(13, 1);
        _print_braids_patchname(seq.cycle_touch_element, 1);
      }
    }
  }
  if (menu_item_check(2))
  {
    setModeColor(2);
    setCursor_textGrid_small(37, 1);
    display.print(F("NAME"));
  }

  if (menu_item_check(3))
  {
    setModeColor(3);
    print_small_intbar(9, 3, braids_osc.sound_intensity, 3, 1, 0);
  }

  if (menu_item_check(4))
  {
    setModeColor(4);
    setCursor_textGrid_small(9, 4);
    print_formatted_number(braids_osc.algo, 2, 4, 1);
    setCursor_textGrid_small(13, 4);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(synthBraids[0]->get_name(braids_osc.algo));
    // braids_print (synthBraids[0]->get_name(braids_osc.algo)[i],i);
  }
  if (menu_item_check(5))
  {
    setModeColor(5);
    setCursor_textGrid_small(9, 5);
    print_formatted_number(braids_osc.color, 3, 5, 1);
  }
  if (menu_item_check(6))
  {
    setModeColor(6);
    setCursor_textGrid_small(9, 6);
    print_formatted_number(braids_osc.timbre, 3, 6, 1);
  }
  if (menu_item_check(7))
  {
    setModeColor(7);
    setCursor_textGrid_small(9, 7);
    print_formatted_number_signed(braids_osc.coarse, 2);
  }
  if (menu_item_check(8))
  {
    setModeColor(8);
    setCursor_textGrid_small(10, 8);
    print_formatted_number(braids_osc.env_attack * 4, 4, 8, 1);
  }
  if (menu_item_check(9))
  {
    setModeColor(9);
    setCursor_textGrid_small(10, 9);
    print_formatted_number(braids_osc.env_decay * 4, 4, 9, 1);
  }
  if (menu_item_check(10))
  {
    setModeColor(10);
    setCursor_textGrid_small(11, 10);
    print_formatted_number(braids_osc.env_sustain * 2, 3, 10, 1);
  }
  if (menu_item_check(11))
  {
    setModeColor(11);
    setCursor_textGrid_small(10, 11);
    print_formatted_number(braids_osc.env_release * braids_osc.env_release, 4, 11, 1);
  }
  if (menu_item_check(12))
  {
    setModeColor(12);
    setCursor_textGrid_small(32, 3);
    if (braids_osc.filter_mode == 0)
      display.print(F("OFF   "));
    else if (braids_osc.filter_mode == 1)
      display.print(F("LP12dB"));
    else if (braids_osc.filter_mode == 2)
      display.print(F("BP12dB"));
    else if (braids_osc.filter_mode == 3)
      display.print(F("HI12dB"));
  }
  if (menu_item_check(13))
    print_small_intbar(32, 4, braids_osc.filter_freq_from / 100, 13, 0, 1);
  if (menu_item_check(14))
    print_small_intbar(38, 4, braids_osc.filter_freq_to / 100, 14, 0, 1);
  if (menu_item_check(15))
    print_small_intbar(27, 5, braids_osc.filter_resonance, 15, 0, 1);
  if (menu_item_check(16))
    print_small_intbar(38, 5, braids_osc.filter_speed / 10, 16, 0, 1);
  if (menu_item_check(17))
    print_small_intbar(27, 6, braids_osc.filter_lfo_intensity / 100, 17, 0, 1);
  if (menu_item_check(18))
    print_small_intbar(38, 6, braids_osc.filter_lfo_speed, 18, 0, 1);
  if (menu_item_check(19))
  {
    setCursor_textGrid_small(33, 7);
    setModeColor(19);
    print_formatted_number(braids_osc.rev_send, 3, 19, 1);
  }
  if (menu_item_check(20))
  {
    setCursor_textGrid_small(33, 8);
    setModeColor(20);
    print_formatted_number(braids_osc.flanger, 3, 20, 1);
  }
  if (menu_item_check(21))
  {
    setModeColor(21);
    setCursor_textGrid_small(38, 8);
    print_formatted_number(braids_osc.flanger_spread, 3, 21, 1);
  }
  if (menu_item_check(22))
  {
    setModeColor(22);
    setCursor_textGrid_small(33, 9);
    print_formatted_number(braids_osc.delay_send_1, 3, 22, 1);
  }
  if (menu_item_check(23))
  {
    setCursor_textGrid_small(38, 9);
    setModeColor(23);
    print_formatted_number(braids_osc.delay_send_2, 3, 23, 1);
  }
  if (menu_item_check(24))
  {
    setModeColor(24);
    print_small_panbar(33, 10, braids_osc.pan, 24);
  }
  if (menu_item_check(25))
  {
    setModeColor(25);
    setCursor_textGrid_small(33, 11);
    _print_midi_channel(braids_osc.midi_channel);
#if defined GLOW
    set_glow_show_text_no_grid(33 * CHAR_width_small, 11 * (CHAR_height_small + 2), 4, get_midi_channel_name(braids_osc.midi_channel), 25, 1);
#endif
  }
}

extern void handle_generic_virtual_typewriter_touch();


FLASHMEM void print_OK()
{
  display.setTextSize(2);
  setCursor_textGrid(1, 2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(F("OK."));
  print_empty_spaces(24, true);
  checkWebRemote();
  display.fillRect(0, CHAR_height * 3, 310, 4, COLOR_BACKGROUND);
}

extern bool rename_sd_braids_json(uint8_t number, const char* name);

// temp_int: the preset slot chosen on the page. A preset keeps its sound and
// gets the new name; an empty slot gets the current sound.
FLASHMEM void save_braids_preset()
{
  char name[sizeof(braids_osc.name)];
  strlcpy(name, edit_string_global, sizeof(name));
  for (int8_t i = strlen(name) - 1; i > 0 && name[i] == ' '; i--) name[i] = '\0';   // the keyboard pads with spaces
  print_OK();
  if (check_sd_braids_patch_exists(temp_int)) {
    if (rename_sd_braids_json(temp_int, name) && temp_int == braids_presetno)
      strcpy(braids_osc.name, name);
  }
  else {
    strcpy(braids_osc.name, name);
    if (save_sd_braids_json(temp_int, 1))
      braids_presetno = temp_int;
  }
  delay(MESSAGE_WAIT_TIME);
  LCDML.FUNC_goBackToMenu();
}


uint8_t sysex_pool_number;
uint8_t sysex_bank_number;

FLASHMEM void virtual_typewriter_waitforsysex()
{
  display.setTextSize(2);
  setCursor_textGrid(1, 2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  char tmp[18];
  strcpy(tmp, edit_string_global);
  for (int8_t i = strlen(tmp) - 1; i >= 0 && tmp[i] == ' '; i--) tmp[i] = '\0';   // the keyboard pads with spaces
  if (tmp[0] == '\0') strcpy(tmp, PSTR("NONAME"));
  //sprintf(receive_bank_filename, "/%s/%d/%d/%s.syx", DEXED_CONFIG_PATH, sysex_pool_number, sysex_bank_number, tmp);
 // snprintf(receive_bank_filename, "%s.syx", tmp);
  snprintf(receive_bank_filename, sizeof(receive_bank_filename), PSTR("%s.syx"), tmp);
  virtual_typewriter_active = false;
  setCursor_textGrid(1, 2);
  display.print(F("Waiting...         "));
  display.fillRect(0, 3 * CHAR_height, DISPLAY_WIDTH, GRID.Y[5] - 3 * CHAR_height, COLOR_BACKGROUND);   // the keyboard
  display.fillRect(TouchButton::BUTTON_SIZE_X, GRID.Y[5], DISPLAY_WIDTH - TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y, COLOR_BACKGROUND);
  setCursor_textGrid(1, 4);
  display.print(F("SEND THE BANK NOW"));
  helptext_r(F("GO BACK: CANCEL"));
  virtual_typewriter_active = false;
  /// Storing is done in SYSEX code
}

FLASHMEM void update_performance_name()
{
  strcpy(seq.name, edit_string_global);
  print_OK();
  delay(MESSAGE_WAIT_TIME);
  LCDML.FUNC_goBackToMenu();
}


FLASHMEM void update_multisample_name()
{
  strcpy(msp[seq.active_multisample].name, edit_string_global);
  print_OK();

  delay(MESSAGE_WAIT_TIME);
  LCDML.FUNC_goBackToMenu();
}

FLASHMEM void UI_func_set_braids_name(uint8_t param)
{
  static uint8_t mode;
  static uint8_t ui_select_name_state;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    registerTouchHandler(handle_generic_virtual_typewriter_touch);
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    mode = 0;
    temp_int = braids_presetno;
    setCursor_textGrid(1, 1);
    display.print(F("Braids Preset Name"));
    helptext_r(F("SELECT PRESET SLOT WITH ENC[R]"));

  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {

    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (mode == 0) {
        temp_int = constrain(temp_int + e.dir * e.speed, 0, 99);
      }
      else if (mode == 2) {
        ui_select_name_state = UI_select_name(2, 4, BRAIDS_NAME_LEN, false);
      }
    }
    else if (e.pressed) {
      if (mode == 2)
      {
        ui_select_name_state = UI_select_name(2, 4, BRAIDS_NAME_LEN, false);
        if (ui_select_name_state)
        {
          mode = 0xff;
          save_braids_preset();
        }

      }
      if (mode == 0) {
        mode = 1;
      }
    }

    if (mode == 0)
    {
      setCursor_textGrid(1, 2);
      display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
      print_formatted_number(temp_int, 2);
      setCursor_textGrid(3, 2);
      display.print(F("["));
      setCursor_textGrid(19, 2);
      display.print(F("]"));
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

      // only the name is read: the current sound stays as it is
      if (get_sd_braids_name(temp_int, 1))
      {
        show(2, 4, BRAIDS_NAME_LEN, braids_osc.temp_name);
      }
      else
      {
        show(2, 4, BRAIDS_NAME_LEN, PSTR("-----EMPTY-----"));
        strcpy(braids_osc.temp_name, PSTR("MyNewPresetName"));
      }
    }
    if (mode == 1)
    {
      mode = 2;
      strcpy(edit_string_global, braids_osc.temp_name);

      setCursor_textGrid(3, 2);
      helptext_r(F("USE ENC[R] OR TOUCH TO EDIT"));
      ui_select_name_state = UI_select_name(2, 4, BRAIDS_NAME_LEN, true); //changed it to global input with combined touch
      setCursor_textGrid(24, 2);
      virtual_typewriter_init(0);
      virtual_typewriter_active = true;
    }

  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    unregisterTouchHandler();
    virtual_typewriter_active = false;
    display.fillScreen(COLOR_BACKGROUND);
  }
}

// BRAIDS page, MAM OLEDs: left BACK, right the selected setting and its value
// (the LED ring already follows the page: print_small_scaled_bar)
static const char braids_oled_names[26][11] PROGMEM = {
  "PRESET", "SAVE TO", "NAME", "LEVEL", "ALGO", "COLOR", "TIMBRE", "COARSE",
  "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "FLT MODE", "FLT FROM", "FLT TO", "FLT RES",
  "FLT SPEED", "LFO INT", "LFO SPEED", "REVERB", "FLANGER", "FLG SPREAD", "DELAY1", "DELAY2",
  "PAN", "MIDI CH"
};

FLASHMEM static void braids_oled()
{
#ifdef OLED_DISPLAYS
  const uint8_t m = generic_temp_select_menu;
  if (m >= 26) return;
  char l2[12];
  int32_t v = 0;
  switch (m) {
  case 0:  snprintf(l2, sizeof l2, PSTR("P%02u %.6s"), braids_presetno, braids_osc.name);   // the OLED shows 10 characters break;
  case 1:  snprintf(l2, sizeof l2, PSTR("P%02u"), seq.cycle_touch_element); break;
  case 2:  strcpy(l2, PSTR("PUSH:EDIT")); break;
  case 25:
    if (braids_osc.midi_channel == MIDI_CHANNEL_OMNI) strcpy(l2, PSTR("OMNI"));
    else if (braids_osc.midi_channel >= MIDI_CHANNEL_OFF) strcpy(l2, PSTR("OFF"));
    else snprintf(l2, sizeof l2, PSTR("%u"), braids_osc.midi_channel);
    break;
  default:
    switch (m) {
    case 3:  v = braids_osc.sound_intensity; break;
    case 4:  v = braids_osc.algo; break;
    case 5:  v = braids_osc.color; break;
    case 6:  v = braids_osc.timbre; break;
    case 7:  v = braids_osc.coarse; break;
    case 8:  v = braids_osc.env_attack; break;
    case 9:  v = braids_osc.env_decay; break;
    case 10: v = braids_osc.env_sustain; break;
    case 11: v = braids_osc.env_release; break;
    case 12: v = braids_osc.filter_mode; break;
    case 13: v = braids_osc.filter_freq_from; break;
    case 14: v = braids_osc.filter_freq_to; break;
    case 15: v = braids_osc.filter_resonance; break;
    case 16: v = braids_osc.filter_speed; break;
    case 17: v = braids_osc.filter_lfo_intensity; break;
    case 18: v = braids_osc.filter_lfo_speed; break;
    case 19: v = braids_osc.rev_send; break;
    case 20: v = braids_osc.flanger; break;
    case 21: v = braids_osc.flanger_spread; break;
    case 22: v = braids_osc.delay_send_1; break;
    case 23: v = braids_osc.delay_send_2; break;
    case 24: v = (int32_t)braids_osc.pan - (PANORAMA_MIN + PANORAMA_MAX) / 2; break;
    }
    snprintf(l2, sizeof l2, (m == 7 || m == 24) ? PSTR("%+ld") : PSTR("%ld"), (long)v);
    break;
  }
  oled_info(back_text, braids_oled_names[m], l2, global_edit_state);
#endif
}

FLASHMEM void UI_func_braids(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    static constexpr char BRAIDS[] = "BRAIDS";
    // Auto create missing folders if needed
    if (!SD.exists(BRAIDS)) {
      SD.mkdir(BRAIDS);
    }
    // setup function
    registerTouchHandler(handle_touchscreen_braids);
    registerScope(250, 0, 62, 50);
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    virtual_keyboard_smart_preselect_mode();
    seq.cycle_touch_element = 1;
    drawVirtualKeyboard();

    print_braids_static_texts();
    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) && LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver)) {
      generic_temp_select_menu = 0;
    }
    generic_full_draw_required = true;
    update_selective_values_braids();
    generic_full_draw_required = false;
    braids_oled();
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == 0) {
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 25);
        if (generic_temp_select_menu == 1 && global_edit_state == false)
          seq.cycle_touch_element = braids_presetno;
      }
      else {
        if (generic_temp_select_menu == 0) //select patch
        {
          braids_presetno = constrain(braids_presetno + e.dir * e.speed, 0, 99);

          if (global_edit_state) // load preset 
          {
            if (check_sd_braids_patch_exists(braids_presetno))
            {
              load_sd_braids_json(braids_presetno, 1);
              generic_full_draw_required = true;
              update_selective_values_braids();
              generic_full_draw_required = false;
            }
          }
        }
        else if (generic_temp_select_menu == 1 && global_edit_state) // save slot select
        {
          seq.cycle_touch_element = constrain(seq.cycle_touch_element + e.dir * e.speed, 1, 99);
          // load_sd_braids_json(seq.cycle_touch_element, 2);
          get_sd_braids_name(seq.cycle_touch_element, 1);
          generic_full_draw_required = true;
          update_selective_values_braids();
          generic_full_draw_required = false;
        }
        else  if (generic_temp_select_menu == 3)
          braids_osc.sound_intensity = constrain(braids_osc.sound_intensity + e.dir * e.speed, 0, 100);
        else if (generic_temp_select_menu == 4)
          braids_osc.algo = constrain(braids_osc.algo + e.dir, 0, 42);
        else if (generic_temp_select_menu == 5)
          braids_osc.color = constrain(braids_osc.color + e.dir * e.speed, 0, 255);
        else if (generic_temp_select_menu == 6)
          braids_osc.timbre = constrain(braids_osc.timbre + e.dir * e.speed, 0, 255);
        else if (generic_temp_select_menu == 7)
          braids_osc.coarse = constrain(braids_osc.coarse + e.dir, -36, 36);
        else if (generic_temp_select_menu == 8)
          braids_osc.env_attack = constrain(braids_osc.env_attack + e.dir, 0, 255);
        else if (generic_temp_select_menu == 9)
          braids_osc.env_decay = constrain(braids_osc.env_decay + e.dir, 0, 255);
        else if (generic_temp_select_menu == 10)
          braids_osc.env_sustain = constrain(braids_osc.env_sustain + e.dir, 0, 50);
        else if (generic_temp_select_menu == 11)
          braids_osc.env_release = constrain(braids_osc.env_release + e.dir, 0, 99);
        else if (generic_temp_select_menu == 12)
          braids_osc.filter_mode = constrain(braids_osc.filter_mode + e.dir, 0, 3);
        else if (generic_temp_select_menu == 13)
          braids_osc.filter_freq_from = constrain(braids_osc.filter_freq_from + e.dir * 80, 0, 15000);
        else if (generic_temp_select_menu == 14)
          braids_osc.filter_freq_to = constrain(braids_osc.filter_freq_to + e.dir * 80, 0, 15000);
        else if (generic_temp_select_menu == 15)
          braids_osc.filter_resonance = constrain(braids_osc.filter_resonance + e.dir, 0, 99);
        else if (generic_temp_select_menu == 16)
          braids_osc.filter_speed = constrain(braids_osc.filter_speed + e.dir * 5, 0, 999);
        else if (generic_temp_select_menu == 17)
          braids_osc.filter_lfo_intensity = constrain(braids_osc.filter_lfo_intensity + e.dir * 80, 0, 15000);
        else if (generic_temp_select_menu == 18)
          braids_osc.filter_lfo_speed = constrain(braids_osc.filter_lfo_speed + e.dir, 0, 255);
        else if (generic_temp_select_menu == 19)
          braids_osc.rev_send = constrain(braids_osc.rev_send + e.dir, 0, REVERB_SEND_MAX);
        else if (generic_temp_select_menu == 20)
          braids_osc.flanger = constrain(braids_osc.flanger + e.dir, 0, REVERB_SEND_MAX);
        else if (generic_temp_select_menu == 21)
          braids_osc.flanger_spread = constrain(braids_osc.flanger_spread + e.dir, 0, REVERB_SEND_MAX);
        else if (generic_temp_select_menu == 22)
          braids_osc.delay_send_1 = constrain(braids_osc.delay_send_1 + e.dir, 0, DELAY_LEVEL_MAX);
        else if (generic_temp_select_menu == 23)
          braids_osc.delay_send_2 = constrain(braids_osc.delay_send_2 + e.dir, 0, DELAY_LEVEL_MAX);
        else if (generic_temp_select_menu == 24)
          braids_osc.pan = constrain(braids_osc.pan + e.dir, PANORAMA_MIN, PANORAMA_MAX);
        else if (generic_temp_select_menu == 25)
          braids_osc.midi_channel = constrain(braids_osc.midi_channel + e.dir, 0, 17);
      }
    }

    if (e.pressed) // handle button presses during menu >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>

    {
      if (generic_temp_select_menu == 1 && global_edit_state) // save 
      {
        display.setTextSize(1);
        setCursor_textGrid_small(30, 1);
        if (check_sd_braids_patch_exists(seq.cycle_touch_element) == false && seq.cycle_touch_element == braids_presetno)
          strcpy(braids_osc.name, PSTR("MyNewPresetName"));

        if (save_sd_braids_json(seq.cycle_touch_element, 1))
        {
          display.setTextColor(COLOR_SYSTEXT, DARKGREEN);
          display.print(F("SAVED!"));
          flush_sysex();
          delay(100);
          braids_presetno = seq.cycle_touch_element;
        }
        else
        {
          display.setTextColor(COLOR_SYSTEXT, RED);
          display.print(F("FAILED"));
          flush_sysex();
        }
        delay(500);
        global_edit_state = 0;
        setCursor_textGrid_small(13, 1);
        _print_braids_patchname(braids_presetno, 1);
      }
      else if (generic_temp_select_menu == 2 && global_edit_state == false) // edit name
      {
        LCDML.OTHER_jumpToFunc(UI_func_set_braids_name);
        global_edit_state = 0;
      }
      else
        global_edit_state = !global_edit_state;
    }

    // button check end <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<
    braids_update_single_setting();
    update_selective_values_braids();
    braids_oled();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    unregisterScope();
    seq.cycle_touch_element = 0;
    encoderDir[ENC_R].reset();
    if (generic_temp_select_menu != 2)
      display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_cv_page(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    // setup function
    registerTouchHandler(handle_touchscreen_cv_screen);
    registerScope(250, 0, 62, 50);
    if (configuration.sys.cv_midi_channel == MIDI_CHANNEL_OMNI)
      configuration.sys.cv_midi_channel = 1;

    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    virtual_keyboard_smart_preselect_mode();
    seq.cycle_touch_element = 1;
    drawVirtualKeyboard();

    display.setTextSize(1);
    global_edit_state = 0;
    generic_temp_select_menu = 0;

    setCursor_textGrid_small(1, 1);
    display.setTextColor(RED);
    display.print(F("MIDI/CV TRANSLATE PAGE"));

    setCursor_textGrid_small(30, 1);

    display.setTextColor(GREY1);
    setCursor_textGrid_small(1, 3);
    display.print(F("MIDI INPUT VALUE"));
    setCursor_textGrid_small(1, 4);
    display.print(F("MIDI INPUT NOTE"));
    setCursor_textGrid_small(1, 5);
    display.print(F("CV OUTPUT VALUE"));

    setCursor_textGrid_small(1, 6);
    display.print(F("VELOCITY CV3 [C]"));
    setCursor_textGrid_small(1, 7);
    display.print(F("OUTPUT VELOCITY"));

    setCursor_textGrid_small(1, 8);
    display.print(F("MIDI CHANNEL"));
    setCursor_textGrid_small(1, 9);
    display.print(F("MIDI CC > CV2 [B]"));
    setCursor_textGrid_small(1, 10);
    display.print(F("MIDI CC > CV4 [D]"));
    setCursor_textGrid_small(1, 11);
    display.print(F("NOTE TRANSP.>CV1 [A]"));

    display.setTextColor(COLOR_SYSTEXT);
    setCursor_textGrid_small(22, 8);
    print_formatted_number(configuration.sys.cv_midi_channel, 2);
    setCursor_textGrid_small(22, 9);
    print_formatted_number(configuration.sys.dac_cv_2, 2);
    setCursor_textGrid_small(22, 10);
    print_formatted_number(configuration.sys.dac_cv_4, 2);
    setCursor_textGrid_small(22, 11);
    print_formatted_number(configuration.sys.dac_cv_transpose, 2);

    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, RED);
    if (configuration.sys.dac_5v)
    {
      setCursor_textGrid_small(34, 10);
      display.print(PSTR("0-5V MODE"));
    }

    else
    {
      setCursor_textGrid_small(33, 10);
      display.print(PSTR("0-10V MODE"));
    }

    display.setTextSize(1);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) &&
      LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver)) {
      generic_temp_select_menu = 0;
    }
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == false)
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 3);
      else if (generic_temp_select_menu == 0)
      {
        configuration.sys.cv_midi_channel = constrain(configuration.sys.cv_midi_channel + (e.dir * e.speed), 1, 16);
        //if (seq.cycle_touch_element == 1 )
        ts.virtual_keyboard_midi_channel = configuration.sys.cv_midi_channel;
      }
      else if (generic_temp_select_menu == 1)
        configuration.sys.dac_cv_2 = constrain(configuration.sys.dac_cv_2 + (e.dir * e.speed), 0, 99);
      else if (generic_temp_select_menu == 2)
        configuration.sys.dac_cv_4 = constrain(configuration.sys.dac_cv_4 + (e.dir * e.speed), 0, 99);
      else if (generic_temp_select_menu == 3)
        configuration.sys.dac_cv_transpose = constrain(configuration.sys.dac_cv_transpose + (e.dir * e.speed), 0, 36);
    }
    if (e.pressed) // handle button presses during menu >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
    {
      global_edit_state = !global_edit_state;
    }
    // button check end <<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<<

    display.setTextSize(1);
    setModeColor(0);
    setCursor_textGrid_small(22, 8);
    print_formatted_number(configuration.sys.cv_midi_channel, 2, 0, 1);
    setModeColor(1);
    setCursor_textGrid_small(22, 9);
    print_formatted_number(configuration.sys.dac_cv_2, 2, 1, 1);
    setModeColor(2);
    setCursor_textGrid_small(22, 10);
    print_formatted_number(configuration.sys.dac_cv_4, 2, 2, 1);
    setModeColor(3);
    setCursor_textGrid_small(22, 11);
    print_formatted_number(configuration.sys.dac_cv_transpose, 2, 3, 1);

  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    display.fillScreen(COLOR_BACKGROUND);

    seq.cycle_touch_element = 0;
    global_edit_state = 0;
    generic_temp_select_menu = 0;

    unregisterTouchHandler();
    unregisterScope();
    encoderDir[ENC_R].reset();
  }
}

extern bool chord_autostart;



extern void print_sampler_keyboard(int x, int y);
extern uint8_t chord_input[];







FLASHMEM void show_empty_folder_notice() {
  if (fm.sd_sum_files == 0)
  {
    uint8_t xoffset = (fm.active_window == 1) ? 27 : 0;

    display.setTextSize(1);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * (3 + xoffset), CHAR_height_small * 7);
    display.print(PSTR("EMPTY FOLDER"));
    fm.sd_selected_file = 0;      // Force highlight on ".."
    fm.sd_cap_rows = 0;           // No scrolling past ".."
  }

}

#ifdef SECOND_SD
extern void  fill_up_with_spaces_right_window();

FLASHMEM void _print_file_and_folder_copy_info(uint8_t f)
{
  display.setTextSize(1);
  display.setCursor(CHAR_width_small, (CHAR_height_small * 23) + 5);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  if (fm.sd_mode == FM_COPY_TO_EXTERNAL && fm.SD_CARD_READER_EXT && f == fm.sd_selected_file)
  {
    display.print(F("COPY ["));
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    display.print(fm.sd_temp_name.c_str());
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("] TO EXTERNAL SD CARD"));
    // print_empty_spaces(9, 1);
    fill_up_with_spaces_right_window();
  }
  else if (fm.sd_mode == FM_COPY_TO_INTERNAL && fm.SD_CARD_READER_EXT && f == fm.sd_selected_file)
  {
    display.print(F("COPY ["));
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    display.print(fm.sd_temp_name.c_str());
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("] TO INTERNAL SD CARD"));
    //print_empty_spaces(9, 1);
    fill_up_with_spaces_right_window();
  }
  else if (fm.SD_CARD_READER_EXT && f == fm.sd_selected_file)
    // print_empty_spaces(40, 1);
    fill_up_with_spaces_right_window();
}
#endif


FLASHMEM void sd_printDirectory(bool forceReload)
{
  if (forceReload || fm.sd_new_name != fm.sd_prev_dir)
  {
#ifdef COMPILE_FOR_PSRAM
    if (fm.sd_mode == FM_COPY_TO_PSRAM)
    {
      fm.sd_prev_dir = PSTR("/CUSTOM/");
      fm.sd_new_name = PSTR("/CUSTOM/");
    }
#endif

    load_sd_directory();
  }

  uint8_t xoffset = 0;
#ifdef  SECOND_SD
  if (fm.SD_CARD_READER_EXT && fm.active_window == 1)
  {
    xoffset = 27;
  }
#endif

  fm.sd_is_folder = false;
  fm.sd_cap_rows = 10;

  // Draw the top line: ".." or "/"
  if (fm.sd_parent_folder && fm.sd_folder_depth > 0)
  {
    fm.sd_is_folder = true;
    fm.sd_temp_name = PSTR("..");
    display.setTextColor(COLOR_SYSTEXT, COLOR_PITCHSMP);
  }
  else
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);

  if (fm.sd_folder_depth > 0)
  {
#if defined ESP_DISPLAY
    display.drawLocalBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, BITMAP_FOLDER, YELLOW);
#else
    drawBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, special_chars[BITMAP_FOLDER], 8, 8, YELLOW);
#endif

    display.setCursor(CHAR_width_small * 3 + xoffset * CHAR_width_small, 4 * 11);
    display.print(PSTR(".."));
  }
  else
  {

#if defined ESP_DISPLAY
    display.drawLocalBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, BITMAP_FOLDER, COLOR_BACKGROUND);
#else
    drawBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, special_chars[BITMAP_FOLDER], 8, 8, COLOR_BACKGROUND);
#endif
    display.setCursor(CHAR_width_small * 3 + xoffset * CHAR_width_small, 4 * 11);
    display.print(PSTR("/ "));
  }

  // ======== Empty-folder handling (do this BEFORE the file-loop) ========
  // number of available entries after paging (defensive)
  uint16_t availableCount = 0;
  if (fm.sd_sum_files > fm.sd_skip_files) availableCount = fm.sd_sum_files - fm.sd_skip_files;
  else availableCount = 0;

  if (availableCount == 0)
  {
    // Force selection to top and disable scrolling/paging
    fm.sd_selected_file = 0;
    fm.sd_skip_files = 0;
    fm.sd_cap_rows = 0;

    // If we are in a subfolder, treat top as parent entry
    if (fm.sd_folder_depth > 0) {
      fm.sd_parent_folder = true;
      fm.sd_temp_name = PSTR("..");
      fm.sd_is_folder = true;
    }
    else {
      fm.sd_parent_folder = false; // at root there is no parent
      fm.sd_temp_name = "/";
      fm.sd_is_folder = false;
    }

    // clear the file-list area for this pane so no ghost entries remain
    checkWebRemote();
    display.fillRect(CHAR_width_small + xoffset * CHAR_width_small,
      5 * 11 - 1,
      CHAR_width_small * 26 - 6,
      11 * 11,
      COLOR_BACKGROUND);

    // Draw the top line with proper highlight if needed
    if (fm.sd_folder_depth > 0) {
      // show ".." highlighted so cursor is visibly on it
#if defined ESP_DISPLAY
      display.drawLocalBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, BITMAP_FOLDER, COLOR_BACKGROUND);
#else
      drawBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, special_chars[BITMAP_FOLDER], 8, 8, YELLOW);
#endif
      display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP); // inverted highlight
      display.setCursor(CHAR_width_small * 3 + xoffset * CHAR_width_small, 4 * 11);
      display.print(PSTR(".."));
    }
    else {
#if defined ESP_DISPLAY
      display.drawLocalBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, BITMAP_FOLDER, COLOR_BACKGROUND);
#else
      drawBitmap(CHAR_width_small + xoffset * CHAR_width_small, 4 * 11 - 1, special_chars[BITMAP_FOLDER], 8, 8, COLOR_BACKGROUND);
#endif
      display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
      display.setCursor(CHAR_width_small * 3 + xoffset * CHAR_width_small, 4 * 11);
      display.print(PSTR("/ "));
    }

    // Draw the "(empty folder)" notice (non-selectable)
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * (3 + xoffset), (5 + 1) * 11);
    display.print(PSTR("EMPTY FOLDER"));

    return; // skip the normal file list loop
  }
  // ======== end empty-folder handling ========


  // Normal file loop (safe indexing)
  uint8_t rows_drawn = 0;
  for (uint8_t f = 0; f < 11; f++)
  {
    uint16_t idx = fm.sd_skip_files + f;
    if (idx >= fm.sd_sum_files)
    {
      // no more files to draw, set cap_rows safely
      if (rows_drawn == 0) fm.sd_cap_rows = 0;
      else fm.sd_cap_rows = rows_drawn - 1;

      checkWebRemote();
      display.fillRect(CHAR_width_small + xoffset * CHAR_width_small, f * 11 + 5 * 11 - 1, CHAR_width_small * 26 - 6, (11 - f) * 11, COLOR_BACKGROUND);
      break;
    }

    storage_file_t sd_entry = sdcard_infos.files[idx];

    if (sd_entry.isDirectory)
    {
#if defined ESP_DISPLAY
      display.drawLocalBitmap(CHAR_width_small + xoffset * CHAR_width_small, f * 11 - 1 + 5 * 11, BITMAP_FOLDER, YELLOW);
#else
      drawBitmap(CHAR_width_small + xoffset * CHAR_width_small, f * 11 - 1 + 5 * 11, special_chars[BITMAP_FOLDER], 8, 8, YELLOW);
#endif
      if (f == fm.sd_selected_file && fm.sd_parent_folder == false)
        display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
      else
        display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);

      show_smallfont_noGrid(f * 11 + 5 * 11, CHAR_width_small * 3 + xoffset * CHAR_width_small, 17, sd_entry.name.c_str());
      display.setCursor(CHAR_width_small * 20 + xoffset * CHAR_width_small, f * 11 + 5 * 11);
      display.setTextColor(DX_DARKCYAN, COLOR_BACKGROUND);
      display.print(PSTR(" DIR  "));
    }
    else
    {
#if defined ESP_DISPLAY
      display.drawLocalBitmap(CHAR_width_small + xoffset * CHAR_width_small, f * 11 - 1 + 5 * 11, BITMAP_FOLDER, COLOR_BACKGROUND);
#else
      drawBitmap(CHAR_width_small + xoffset * CHAR_width_small, f * 11 - 1 + 5 * 11, special_chars[BITMAP_FOLDER], 8, 8, COLOR_BACKGROUND);
#endif

      if (sd_entry.name.length() > FILENAME_MAX_LEN - 1 && f == fm.sd_selected_file)
        display.setTextColor(COLOR_BACKGROUND, RED);
      else if (sd_entry.name.length() > FILENAME_MAX_LEN - 1)
        display.setTextColor(RED, COLOR_BACKGROUND);
      else if (f == fm.sd_selected_file && fm.sd_parent_folder == false)
        display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
      else
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      show_smallfont_noGrid(f * 11 + 5 * 11, CHAR_width_small * 3 + xoffset * CHAR_width_small, 16, sd_entry.name.c_str());
      display.setTextColor(COLOR_DRUMS, COLOR_BACKGROUND);
      display.setCursor(CHAR_width_small * 19 + xoffset * CHAR_width_small, f * 11 + 5 * 11);
      if (int(sd_entry.size / 1024) > 0)
      {
        display.printf(PSTR("%4d"), sd_entry.size / 1024);
        display.print(PSTR(" KB"));
      }
      else
      {
        display.printf(PSTR("%4d"), sd_entry.size);
        display.print(PSTR(" B "));
      }
    }

    if (f == fm.sd_selected_file && fm.sd_parent_folder == false)
      fm.sd_temp_name = sd_entry.name;
    if (f == fm.sd_selected_file && sd_entry.isDirectory)
      fm.sd_is_folder = true;

    rows_drawn++;
  } // end for
}


#if defined COMPILE_FOR_PSRAM
FLASHMEM void psram_printCustomSamplesList()
{
  fm.psram_cap_rows = 9;

  for (uint8_t i = 6; i < 16; i++)
  {
    const int16_t slotIndex = (int16_t)(i - 6) + (int16_t)fm.psram_skip_files; // 0..N
    const bool isSelected = (i == (fm.psram_selected_file + 6));
    const bool isFocused = (fm.active_window == 1);
    const bool isCopyTarget = (slotIndex == fm_psram_copy_target);

    // --- Left index column ---
    if (isFocused && isSelected) {
      display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
    }
    else if (isCopyTarget) {
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    }
    else {
      display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    }

    display.setCursor(CHAR_width_small * 29, i * 11);
    display.printf(PSTR("%02d"), i - 5 + fm.psram_skip_files);

    // --- Sample name ---
    if (isFocused && isSelected) {
      display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
    }
    else if (isCopyTarget) {
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    }
    else {
      if (drum_config[i + fm.psram_skip_files].len == 0 || drum_config[i + fm.psram_skip_files].len > 10000000)
        display.setTextColor(GREY2, COLOR_BACKGROUND);
      else
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    }

    show_smallfont_noGrid(i * 11, CHAR_width_small * 32, 12, drum_config[i + fm.psram_skip_files].name);

    // --- Size column (unchanged) ---
    display.setTextColor(COLOR_DRUMS, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * 45, i * 11);

    if (int(drum_config[i + fm.psram_skip_files].len / 1024) > 0)
    {
      display.printf(PSTR("%4d"), ((drum_config[i + fm.psram_skip_files].len) / 1024) * 2);
      display.print(PSTR(" KB"));
    }
    else
    {
      display.printf(PSTR("%4d"), (drum_config[i + fm.psram_skip_files].len) * 2);
      display.print(PSTR(" B "));
    }
  }
}
#endif

uint8_t msp_scroll_offset;

FLASHMEM void print_sampler_keyboard(int x, int y)
{
  uint8_t offset[5] = { 1, 2, 2, 4, 6 }; //+ is the offset to left
  int offcount = 0;
  checkWebRemote();
  // draw white keys
  for (uint8_t i = 0; i < 7; i++)
  {
    if (x * CHAR_width_small + 6 * i < DISPLAY_WIDTH - 8)
      display.fillRect(x * CHAR_width_small + 6 * i, y + 23, 5, 15, COLOR_SYSTEXT); // pianoroll white key
  }
  for (uint8_t i = 0; i < 12; i++)
  {
    if (seq.piano[i] == 1)
    {
      if (x * CHAR_width_small + 4 * i - offset[offcount] < DISPLAY_WIDTH - 10)
        display.fillRect(x * CHAR_width_small + 4 * i - offset[offcount], y + 23, 4, 8, COLOR_BACKGROUND); // BLACK key
      offcount++;
      if (offcount == 5)
        offcount = 0;
    }
  }
}




FLASHMEM void print_note_name_and_octave(uint8_t note)
{
  char buffer[6];
  if (note == 0) {
    strcpy(buffer, PSTR("C1 "));
  }
  else {
    const char* names[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    uint8_t n = note % 12;
    uint8_t oct = note / 12 - 1;
    const char* name = names[n];
    uint8_t len = strlen(name);  // 1 or 2
    if (len == 1) {
      snprintf(buffer, sizeof(buffer), PSTR("%s%d "), name, oct);  // e.g., "C4 "
    }
    else {
      snprintf(buffer, sizeof(buffer), PSTR("%s%d"), name, oct);   // e.g., "C#4"
    }
  }
  display.print(buffer);
}

FLASHMEM uint8_t get_distance(uint8_t a, uint8_t b)
{
  if (a == b)
    return 0;
  else if (a > b)
    return a - b;
  else
    return b - a;
}

FLASHMEM void calc_low_high(uint8_t preset) {
  uint8_t result = 200;
  uint8_t result_zone = 99;

  for (uint8_t zone = 0; zone < NUM_MULTISAMPLE_ZONES; zone++) {
    msz[preset][zone].low = 0;
    msz[preset][zone].high = 0;
  }
  for (uint8_t key = 24; key < 110; key++) {
    for (uint8_t zone = 0; zone < NUM_MULTISAMPLE_ZONES; zone++) {
      if (get_distance(msz[preset][zone].rootnote, key) < result) {
        result = get_distance(msz[preset][zone].rootnote, key);
        result_zone = zone;
      }
    }
    if (msz[preset][result_zone].rootnote > key && msz[preset][result_zone].rootnote != 0) {
      if (msz[preset][result_zone].low > msz[preset][result_zone].rootnote - result || msz[preset][result_zone].low == 0)
        msz[preset][result_zone].low = msz[preset][result_zone].rootnote - result;
    }
    else {
      if (msz[preset][result_zone].high < msz[preset][result_zone].rootnote + result && msz[preset][result_zone].rootnote != 0)
        msz[preset][result_zone].high = msz[preset][result_zone].rootnote + result;
    }

    result = 200;
    result_zone = 99;
  }
}

FLASHMEM uint16_t get_multisample_zone_color(uint8_t row) {
  // 16 distinct colors using all available colors
  switch (row) {
    // First 8 zones - original colors
  case 0: return COLOR_PITCHSMP;    // 0x159A
  case 1: return DX_DARKCYAN;       // 0x030D
  case 2: return COLOR_CHORDS;      // 0xE2FA
  case 3: return COLOR_ARP;         // 0xFC80
  case 4: return COLOR_DRUMS;       // 0xFE4F
  case 5: return GREEN;             // 0x07E0
  case 6: return MIDDLEGREEN;       // 0x1500
  case 7: return YELLOW;            // 0xFFEB

    // Next 8 zones - using remaining colors and variations
  case 8: return DARKGREEN;
  case 9: return PINK;
  case 10: return COLOR_INSTR;
  case 11: return COLOR_PITCHSMP;
  case 12: return DX_DARKCYAN;
  case 13: return COLOR_CHORDS;
  case 14: return COLOR_ARP;
  case 15: return COLOR_DRUMS;

  default: return COLOR_SYSTEXT;
  }
}

FLASHMEM void sub_MultiSample_setColor(uint8_t row, uint8_t column) {
  uint16_t temp_color = 0;
  uint16_t temp_background = 0;

  // Check if this cell should be highlighted
  bool should_highlight = false;

  if (generic_temp_select_menu == row + 3) {
    // This is the selected row
    if (!global_edit_state) {
      // When navigating: highlight if this is the selected column
      should_highlight = (seq.selected_track == column);
    }
    else {
      // When editing: highlight if this is the selected column
      should_highlight = (seq.selected_track == column);
    }
  }

  if (should_highlight) {
    if (!global_edit_state) {
      // Navigation highlight: inverted colors
      temp_color = COLOR_BACKGROUND;
      temp_background = COLOR_SYSTEXT;
    }
    else {
      // Edit highlight: red background
      temp_background = RED;
      temp_color = COLOR_SYSTEXT;
    }
  }
  else {
    // Normal state
    temp_background = COLOR_BACKGROUND;
    temp_color = get_multisample_zone_color(row);
    // Special case for row 0
    if (row == 0) {
      temp_color = COLOR_PITCHSMP;
    }
  }

  display.setTextColor(temp_color, temp_background);
}

FLASHMEM void print_multisampler_panbar(uint8_t x, uint8_t y, uint8_t input_value, uint8_t selected_option)
{
  checkWebRemote();

  if (selected_option == generic_temp_select_menu - 3 && seq.selected_track == 5 && global_edit_state)
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 3 * CHAR_width_small + 1, 7, RED);
  else if (selected_option == generic_temp_select_menu - 3 && seq.selected_track == 5)
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 3 * CHAR_width_small + 1, 7, COLOR_SYSTEXT);
  else
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 3 * CHAR_width_small + 1, 7, GREY2);

  checkWebRemote();
  display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1, 10 * y + 1, 3 * CHAR_width_small - 1, 7 - 2, COLOR_BACKGROUND);
  checkWebRemote();
  if (input_value == 20)
    display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + input_value / 2.83, 10 * y + 1, 3, 5, COLOR_SYSTEXT);
  else
    display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + input_value / 2.83, 10 * y + 1, 3, 5, COLOR_PITCHSMP);
  display.console = false;
}

FLASHMEM void print_multisampler_tunebar(uint8_t x, uint8_t y, uint8_t input_value, uint8_t selected_option)
{
  checkWebRemote();

  if (selected_option == generic_temp_select_menu - 3 && seq.selected_track == 7 && global_edit_state)
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 3 * CHAR_width_small + 1, 7, RED);
  else if (selected_option == generic_temp_select_menu - 3 && seq.selected_track == 7)
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 3 * CHAR_width_small + 1, 7, COLOR_SYSTEXT);
  else
    display.drawRect(CHAR_width_small * x + 4 * CHAR_width_small, 10 * y, 3 * CHAR_width_small + 1, 7, GREY2);

  checkWebRemote();
  display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1, 10 * y + 1, 3 * CHAR_width_small - 1, 7 - 2, COLOR_BACKGROUND);
  checkWebRemote();
  if (input_value == 100)
    display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + input_value / 14, 10 * y + 1, 3, 5, COLOR_SYSTEXT);
  else
    display.fillRect(CHAR_width_small * x + 4 * CHAR_width_small + 1 + input_value / 14, 10 * y + 1, 3, 5, COLOR_PITCHSMP);
  display.console = false;
}

#if defined COMPILE_FOR_PSRAM

FLASHMEM uint8_t get_zone_display_index(uint8_t zone) {
  return zone - msp_scroll_offset;
}

FLASHMEM bool is_zone_visible(uint8_t zone) {
  return zone >= msp_scroll_offset && zone < msp_scroll_offset + MSP_VISIBLE_ZONES;
}
#ifdef ESP_DISPLAY
extern void sendZoneLine(uint8_t zone, uint8_t row,
  uint8_t rootnote, uint8_t low, uint8_t high,
  uint8_t playmode, uint8_t vol, uint8_t pan,
  uint8_t rev, uint8_t tune,
  const char* filename);
#endif

FLASHMEM void print_msp_zone_text(uint8_t zone, bool fullrefresh_values) {

  uint8_t display_index = get_zone_display_index(zone);
  uint8_t yoffset = 7;

  // Only draw if zone is visible
  if (!is_zone_visible(zone)) return;

  display.setTextSize(1);

  // Root note
  sub_MultiSample_setColor(zone, 0);
  setCursor_textGrid_small(2, display_index + yoffset);
  print_note_name_and_octave(msz[seq.active_multisample][zone].rootnote);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  // Low note
  setCursor_textGrid_small(7, display_index + yoffset);
  sub_MultiSample_setColor(zone, 1);
  print_note_name_and_octave(msz[seq.active_multisample][zone].low);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  // High note
  setCursor_textGrid_small(11, display_index + yoffset);
  sub_MultiSample_setColor(zone, 2);
  print_note_name_and_octave(msz[seq.active_multisample][zone].high);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);


  // Play mode
  char tmp[4];
  sub_MultiSample_setColor(zone, 3);
  setCursor_textGrid_small(16, display_index + yoffset);

  if (msz[seq.active_multisample][zone].playmode != 0) {
    uint8_t offset_x = 0;
    if (msz[seq.active_multisample][zone].playmode == 1)
      offset_x = 1;
    else if (msz[seq.active_multisample][zone].playmode == 3)
      offset_x = 2;
    else if (msz[seq.active_multisample][zone].playmode == 5)
      offset_x = 3;
    else if (msz[seq.active_multisample][zone].playmode == 7)
      offset_x = 4;

    display.write(23);
    display.setCursor(display.getCursorX() - 5 + offset_x, display.getCursorY());
    display.write(24);

    if (offset_x < 4) {
      checkWebRemote();
      if (global_edit_state && seq.selected_track == 3)
        display.fillRect(display.getCursorX(), display.getCursorY(), 4 - offset_x, 8, RED);
      else
        display.fillRect(display.getCursorX(), display.getCursorY(), 4 - offset_x, 8, COLOR_BACKGROUND);
    }
  }
  else {
    display.write(21);
    display.setCursor(display.getCursorX() - 1, display.getCursorY());
    display.write(22);
  }

  // Volume
  sub_MultiSample_setColor(zone, 4);
  show_smallfont_noGrid((display_index + yoffset) * (CHAR_height_small + 2),
    19 * CHAR_width_small, 3,
    itoa(msz[seq.active_multisample][zone].vol, tmp, 10));

  // Pan
  sub_MultiSample_setColor(zone, 5);
  print_multisampler_panbar(19, yoffset + display_index,
    msz[seq.active_multisample][zone].pan, zone);

  // Reverb
  sub_MultiSample_setColor(zone, 6);
  show_smallfont_noGrid((display_index + yoffset) * (CHAR_height_small + 2),
    27 * CHAR_width_small, 3,
    itoa(msz[seq.active_multisample][zone].rev, tmp, 10));

  // Tune
  sub_MultiSample_setColor(zone, 7);
  print_multisampler_tunebar(27, yoffset + display_index,
    msz[seq.active_multisample][zone].tune, zone);

  // Filename
  setCursor_textGrid_small(36, display_index + yoffset);
  sub_MultiSample_setColor(zone, 8);

  char zoneText[18]; // enough for "[" + 14 chars + "]" + null
  const char* content;
  if (msz[seq.active_multisample][zone].entry_number == 0 &&
    global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 8) {
    content = PSTR("CLEAR ZONE ?");
  }
  else {
    content = msz[seq.active_multisample][zone].filename;
  }
  // Create a fixed-width string of 14 characters by padding with spaces
  char fixedContent[15];
  int len = strlen(content);
  int i;
  for (i = 0; i < 14; i++) {
    if (i < len) fixedContent[i] = content[i];
    else fixedContent[i] = ' ';
  }
  fixedContent[14] = '\0';
  snprintf(zoneText, sizeof(zoneText), PSTR("[%s]"), fixedContent);
  display.print(zoneText);

}

FLASHMEM void print_msp_keyboard_zone(uint8_t zone) {
  uint8_t y_offset = 180;  // Adjusted to make room for 16 zones
  uint8_t zone_height = 3;  // height for 1 zones

  // Don't draw if zone has no range
  if (msz[seq.active_multisample][zone].low == 0 &&
    msz[seq.active_multisample][zone].high == 0) {
    checkWebRemote();
    display.fillRect(1, y_offset + zone * zone_height,
      DISPLAY_WIDTH - 2, zone_height, COLOR_BACKGROUND);
    return;
  }

  // Clamp values
  if (msz[seq.active_multisample][zone].low < 25)
    msz[seq.active_multisample][zone].low = 24;
  if (msz[seq.active_multisample][zone].high > 109)
    msz[seq.active_multisample][zone].high = 109;

  uint8_t zone_y = y_offset + zone * zone_height;

  // Left background
  checkWebRemote();
  display.fillRect(1, zone_y,
    2 * CHAR_width_small + msz[seq.active_multisample][zone].low * 3.5 - (24 * 3.5) - 1,
    zone_height, COLOR_BACKGROUND);

  // Zone range
  checkWebRemote();
  if (zone == generic_temp_select_menu - 3)
    display.fillRect(2 * CHAR_width_small + msz[seq.active_multisample][zone].low * 3.5 - (24 * 3.5),
      zone_y,
      (msz[seq.active_multisample][zone].high - msz[seq.active_multisample][zone].low) * 3.5 + 2.5 + 1,
      zone_height, get_multisample_zone_color(zone));
  else
    display.fillRect(2 * CHAR_width_small + msz[seq.active_multisample][zone].low * 3.5 - (24 * 3.5),
      zone_y,
      (msz[seq.active_multisample][zone].high - msz[seq.active_multisample][zone].low) * 3.5 + 2.5 + 1,
      zone_height, GREY3);

  checkWebRemote();
  // Right background
  display.fillRect(2 * CHAR_width_small + msz[seq.active_multisample][zone].high * 3.5 - (24 * 3.5) + 3.5 + 1,
    zone_y,
    DISPLAY_WIDTH - (msz[seq.active_multisample][zone].high * 3.5) + (18 * 3.5),
    zone_height, COLOR_BACKGROUND);

  checkWebRemote();
  // Root note marker
  if (zone == generic_temp_select_menu - 3)
    display.fillRect(2 * CHAR_width_small + msz[seq.active_multisample][zone].rootnote * 3.5 - (24 * 3.5) + 1,
      zone_y + 1,
      3.5 + 1, zone_height - 1, COLOR_SYSTEXT);
  else
    display.fillRect(2 * CHAR_width_small + msz[seq.active_multisample][zone].rootnote * 3.5 - (24 * 3.5) + 1,
      zone_y + 1,
      3.5 + 1, zone_height - 1, get_multisample_zone_color(zone));

}

FLASHMEM void draw_msp_scrollbar() {
  uint16_t scrollbar_x = DISPLAY_WIDTH - 4;  // Right border, 4 pixels from edge
  uint8_t scrollbar_y = 7 * (CHAR_height_small + 2);  // Start at zone list
  uint8_t scrollbar_height = MSP_VISIBLE_ZONES * (CHAR_height_small + 2);

  // Calculate thumb size
  uint8_t thumb_height = (MSP_VISIBLE_ZONES * scrollbar_height) / NUM_MULTISAMPLE_ZONES;
  if (thumb_height < 4) thumb_height = 4;

  // Calculate thumb position
  uint16_t thumb_pos_range = scrollbar_height - thumb_height;
  uint16_t scroll_range = NUM_MULTISAMPLE_ZONES - MSP_VISIBLE_ZONES;
  uint16_t thumb_y;

  if (scroll_range > 0) {
    thumb_y = scrollbar_y + (msp_scroll_offset * thumb_pos_range) / scroll_range;
  }
  else {
    thumb_y = scrollbar_y;  // No scrolling needed
  }

  // Clamp thumb position
  if (thumb_y < scrollbar_y) thumb_y = scrollbar_y;
  if (thumb_y > scrollbar_y + scrollbar_height - thumb_height)
    thumb_y = scrollbar_y + scrollbar_height - thumb_height;

  // Draw scrollbar background
  display.fillRect(scrollbar_x, scrollbar_y, 3, scrollbar_height, GREY2);

  // Draw thumb
  display.fillRect(scrollbar_x, thumb_y, 3, thumb_height, COLOR_SYSTEXT);
}


FLASHMEM void print_msp_zone_number()
{

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid_small(50, 4);
  if (generic_temp_select_menu - 3 >= 0)
  {
    _print_midi_channel(generic_temp_select_menu - 3 + 1);
  }
  else
  {
    display.print(F("--"));
  }
  display.setTextColor(GREY2, COLOR_BACKGROUND);
}

FLASHMEM void print_msp_all_zones() {

  if (seq.active_multisample >= NUM_MULTISAMPLES) {
    // Clear zone area and maybe show message
    checkWebRemote();
    display.fillRect(0, 7 * (CHAR_height_small + 2),
      DISPLAY_WIDTH - 4,
      MSP_VISIBLE_ZONES * (CHAR_height_small + 2),
      COLOR_BACKGROUND);
    // display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    // setCursor_textGrid_small(1, 10);
    // display.print("JUMP TO RENAME");
    return;
  }

  // Clear visible zone text area (entire width except scrollbar)
  display.fillRect(0, 7 * (CHAR_height_small + 2),
    DISPLAY_WIDTH - 4,  // Width up to scrollbar
    MSP_VISIBLE_ZONES * (CHAR_height_small + 2),
    COLOR_BACKGROUND);

  // Draw text for visible zones
  for (uint8_t i = 0; i < MSP_VISIBLE_ZONES; i++) {
    uint8_t zone = msp_scroll_offset + i;
    if (zone < NUM_MULTISAMPLE_ZONES) {
      print_msp_zone_text(zone, true);
    }
  }

  // Draw keyboard zones for all 16 zones
  for (uint8_t zone = 0; zone < NUM_MULTISAMPLE_ZONES; zone++) {
    print_msp_keyboard_zone(zone);
  }

  // Draw scrollbar at right border
  draw_msp_scrollbar();
}

extern void print_msp_velocity_to_filter_button();

// a tap on a zone: select this row and column (called by handle_touchscreen_msp())
FLASHMEM void msp_touch_zone(uint16_t x, uint16_t y)
{
  if (global_edit_state || seq.active_multisample >= NUM_MULTISAMPLES) return;
  const uint8_t line = (y - 7 * (CHAR_height_small + 2)) / (CHAR_height_small + 2);
  const uint8_t zone = msp_scroll_offset + line;
  if (line >= MSP_VISIBLE_ZONES || zone >= NUM_MULTISAMPLE_ZONES) return;

  static const uint8_t column_end[8] = { 6, 10, 15, 18, 22, 26, 30, 35 };   // ROOT LOW HIGH PM VOL PAN REV TUNE | FILENAME
  uint8_t column = 0;
  while (column < 8 && x / CHAR_width_small > column_end[column]) column++;

  const uint8_t prev = generic_temp_select_menu;
  generic_temp_select_menu = zone + 3;
  seq.selected_track = column;
  if (prev > 2 && prev != generic_temp_select_menu) {
    print_msp_zone_text(prev - 3, false);
    print_msp_keyboard_zone(prev - 3);
  }
  print_msp_zone_text(zone, false);
  print_msp_keyboard_zone(zone);
  print_msp_zone_number();
  LCDML.BT_right();                    // (nothing on this page: lets it update help text and header)
}

FLASHMEM void UI_func_MultiSamplePlay(uint8_t param) {

  static uint8_t last_multisample = 222;
  static uint8_t last_scroll_offset = 0;
  static uint8_t last_selected_zone = 255;
  static uint8_t last_selected_track = 0;
  static bool last_edit_state = false;
  static uint8_t last_root_notes[NUM_MULTISAMPLE_ZONES] = { 0 };

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
#if defined ESP_DISPLAY
    sendVolumeIconsMode(false);
#endif
    registerTouchHandler(handle_touchscreen_msp);
    global_edit_state = false;
    generic_temp_select_menu = 0;
    seq.selected_track = 0;
    msp_scroll_offset = 0;

    if (seq.active_multisample == NUM_MULTISAMPLES)
    {
      last_multisample = 255;   // invalidate to force name redraw
      seq.active_multisample = 0;
    }

    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    encoderDir[ENC_L].reset();

    print_msp_velocity_to_filter_button();
    display.setTextSize(1);
    for (uint8_t d = 0; d < NUM_DRUMS; d++)
    {
      display.setCursor(d * 2 * CHAR_width_small + 14, 3);
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print("-");
    }

    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    for (uint8_t oct = 0; oct < 8; oct++)
    {
      print_sampler_keyboard(oct * 7 + 2, 130);
      display.setCursor(CHAR_width_small * 2 + oct * 42, 171);
      display.print(oct + 1);
    }
    display.setTextSize(1);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 4);
    display.print(F("VOLUME"));
    setCursor_textGrid_small(23, 4);
    display.print(F("MIDI CHANNEL"));
    setCursor_textGrid_small(45, 4);
    display.print(F("ZONE "));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("--"));
    display.setCursor(2 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("ROOT"));
    display.setCursor(7 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("LOW"));
    display.setCursor(11 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("HIGH"));
    display.setCursor(16 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("PM"));
    display.setCursor(19 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("VOL"));
    display.setCursor(23 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("PAN"));
    display.setCursor(27 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("REV"));
    display.setCursor(31 * CHAR_width_small, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("TUNE"));
    display.setCursor(36 * CHAR_width_small + 2, (6) * (CHAR_height_small + 2) - 2);
    display.print(F("FILENAME"));

    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    show(1, 4, 11, msp[seq.active_multisample].name);
    last_multisample = seq.active_multisample;

    display.setTextColor(GREY2, COLOR_BACKGROUND);
    setCursor_textGrid(3, 1);
    display.print(F("["));
    setCursor_textGrid(15, 1);
    display.print(F("]"));
    display.setTextSize(1);

    print_msp_all_zones();

    // Initialize state tracking
   // last_multisample = seq.active_multisample;
    last_scroll_offset = msp_scroll_offset;
    last_selected_zone = (generic_temp_select_menu > 2 && generic_temp_select_menu <= 18) ? generic_temp_select_menu - 3 : 255;
    last_selected_track = seq.selected_track;
    last_edit_state = global_edit_state;
    for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
      last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
    }
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    // (the rows above the zones, RENAME: any valid zone, it is not used there)
    multisample_zone_t& zoneEdited = msz[min(seq.active_multisample, (uint8_t)(NUM_MULTISAMPLES - 1))]
      [generic_temp_select_menu > 2 ? generic_temp_select_menu - 3 : 0];
    const EncoderEvents e_right = getEncoderEvents(ENC_R);
    // Left encoder is handled globally; we detect changes via state tracking.

    // Helper to redraw current zone text after editing
    auto redrawCurrentZoneText = [&]() {
      if (generic_temp_select_menu > 2) {
        uint8_t zone = generic_temp_select_menu - 3;
        if (is_zone_visible(zone)) {
          print_msp_zone_text(zone, false);
        }
      }
      };

    // ========== RIGHT ENCODER: zone navigation & value editing ==========
    // Handle scroll wheel for zone scrolling when not editing
    if (e_right.turned && !global_edit_state && generic_temp_select_menu >= 3 && generic_temp_select_menu <= 18) {
      bool scroll_changed = false;
      if (e_right.dir > 0 && generic_temp_select_menu == msp_scroll_offset + MSP_VISIBLE_ZONES + 2 &&
        msp_scroll_offset < NUM_MULTISAMPLE_ZONES - MSP_VISIBLE_ZONES) {
        msp_scroll_offset++;
        scroll_changed = true;
      }
      else if (e_right.dir < 0 && generic_temp_select_menu == msp_scroll_offset + 3 && msp_scroll_offset > 0) {
        msp_scroll_offset--;
        scroll_changed = true;
      }

      if (scroll_changed) {
        print_msp_all_zones();
        // Immediately update the last scroll offset to prevent duplicate redraw
        last_scroll_offset = msp_scroll_offset;
        // Also update the stored root notes (they may have changed)
        for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
          last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
        }
      }
    }

    if (e_right.turned) {
      if (global_edit_state && generic_temp_select_menu == 0)
      {
        uint8_t old_multisample = seq.active_multisample;
        int8_t dir = e_right.dir;
        int16_t new_value = seq.active_multisample + dir;

        // Clamp to valid range
        if (new_value < 0) new_value = 0;
        else if (new_value > NUM_MULTISAMPLES) new_value = NUM_MULTISAMPLES;

        // Only act if the value actually changed
        if (new_value != old_multisample) {
          seq.active_multisample = new_value;

          if (seq.active_multisample < NUM_MULTISAMPLES)
          {
            // Left the sentinel? Force redraw of name 
            if (old_multisample == NUM_MULTISAMPLES) {
              last_multisample = 255;   // invalidate to force name redraw
            }
            calc_low_high(seq.active_multisample);
            print_msp_all_zones();
            print_msp_velocity_to_filter_button();
            // Update tracking variables
            last_scroll_offset = msp_scroll_offset;
            for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
              last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
            }
          }
          else
          {
            // Reached the rename sentinel
            helptext_r(F("PUSH JUMPS TO RENAME MENU"));
            display.setTextSize(2);
            display.setTextColor(COLOR_SYSTEXT, RED);
            show(1, 4, 11, PSTR("RENAME?"));
            // Clear the zone area to avoid showing stale data
            display.fillRect(0, 7 * (CHAR_height_small + 2),
              DISPLAY_WIDTH - 4,
              MSP_VISIBLE_ZONES * (CHAR_height_small + 2),
              COLOR_BACKGROUND);
            display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

          }
        }
        // If new_value == old_multisample, do absolutely nothing – no redraw
      }
      if (global_edit_state && generic_temp_select_menu == 1)
      {
        msp[seq.active_multisample].sound_intensity = constrain(msp[seq.active_multisample].sound_intensity + e_right.dir * e_right.speed, 0, 100);
        redrawCurrentZoneText();
      }
      if (global_edit_state && generic_temp_select_menu == 2)
      {
        msp[seq.active_multisample].midi_channel = constrain(msp[seq.active_multisample].midi_channel + e_right.dir, 0, 17);
        redrawCurrentZoneText();
      }

      if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 8) // file name selection
      {
#if  defined COMPILE_FOR_PSRAM
        zoneEdited.entry_number = constrain(zoneEdited.entry_number + e_right.dir * e_right.speed, 0, NUM_DRUMSET_CONFIG - 1);
        if (seq_any_running())
          stop_all_drum_slots();

        if ((zoneEdited.entry_number) - 1 >= 0)
          fill_msz(drum_config[zoneEdited.entry_number - 1].filename, seq.active_multisample, generic_temp_select_menu - 3, zoneEdited.entry_number - 1);
        redrawCurrentZoneText();
#endif
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 7) // tune/pitch
      {
        zoneEdited.tune = constrain(zoneEdited.tune + e_right.dir * e_right.speed, 1, 200);
        redrawCurrentZoneText();
      }
      if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 6) // reverb send selection
      {
        zoneEdited.rev = constrain(zoneEdited.rev + e_right.dir * e_right.speed, 0, 100);
        redrawCurrentZoneText();
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 5) // pan selection
      {
        zoneEdited.pan = constrain(zoneEdited.pan + e_right.dir * e_right.speed, PANORAMA_MIN, PANORAMA_MAX);
        redrawCurrentZoneText();
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 4) // volume selection
      {
        zoneEdited.vol = constrain(zoneEdited.vol + e_right.dir * e_right.speed, 0, 100);
        redrawCurrentZoneText();
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 3) // playmode selection
      {
        zoneEdited.playmode = constrain(zoneEdited.playmode + e_right.dir, 0, 6);
        if (zoneEdited.playmode > 1 && zoneEdited.playmode % 2 == 0)
        {
          if (e_right.up)
            zoneEdited.playmode++;
          else if (e_right.down)
            zoneEdited.playmode--;
        }
        redrawCurrentZoneText();
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 2) // high selection
      {
        zoneEdited.high = constrain(zoneEdited.high + e_right.dir * e_right.speed, 24, 109);
        if (generic_temp_select_menu > 2) {
          print_msp_keyboard_zone(generic_temp_select_menu - 3);
        }
        redrawCurrentZoneText();
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 1) // low selection
      {
        zoneEdited.low = constrain(zoneEdited.low + e_right.dir * e_right.speed, 24, 109);
        if (generic_temp_select_menu > 2) {
          print_msp_keyboard_zone(generic_temp_select_menu - 3);
        }
        redrawCurrentZoneText();
      }
      else if (global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 0) // root note selection
      {
        zoneEdited.rootnote = constrain(zoneEdited.rootnote + e_right.dir * e_right.speed, 24, 109);
        if (generic_temp_select_menu > 2) {
          print_msp_keyboard_zone(generic_temp_select_menu - 3);
        }
        redrawCurrentZoneText();
      }
      else if (global_edit_state == false) // no option is selected, scroll parameter rows
      {
        // Navigation through 16 zones (menu positions 3-18)
        uint8_t old_menu = generic_temp_select_menu;
        generic_temp_select_menu = constrain(generic_temp_select_menu + e_right.dir, 0, 18);

        // Adjust scroll offset if needed to keep selected zone visible
        if (generic_temp_select_menu >= 3 && generic_temp_select_menu <= 18) {
          uint8_t zone_idx = generic_temp_select_menu - 3;
          if (zone_idx < msp_scroll_offset) {
            msp_scroll_offset = zone_idx;
            print_msp_all_zones();
            last_scroll_offset = msp_scroll_offset;
            for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
              last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
            }
          }
          else if (zone_idx >= msp_scroll_offset + MSP_VISIBLE_ZONES) {
            msp_scroll_offset = zone_idx - MSP_VISIBLE_ZONES + 1;
            print_msp_all_zones();
            last_scroll_offset = msp_scroll_offset;
            for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
              last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
            }
          }
          else {
            // Zone is visible, update only affected zones
            if (old_menu >= 3 && old_menu <= 18) {
              uint8_t old_zone = old_menu - 3;
              if (is_zone_visible(old_zone)) {
                print_msp_zone_text(old_zone, false);
              }
            }
            if (is_zone_visible(zone_idx)) {
              print_msp_zone_text(zone_idx, false);
            }
          }
        }
        print_msp_zone_number();
      }
    }

    // ========== BUTTON PRESS: toggle edit mode / confirm ==========
    if (LCDML.BT_checkEnter())
    {
      if (global_edit_state && generic_temp_select_menu == 0 && seq.active_multisample == NUM_MULTISAMPLES)
      {
        seq.active_multisample = 0;
        LCDML.OTHER_jumpToFunc(UI_func_set_multisample_name);
      }
      else if (generic_temp_select_menu > 2 && zoneEdited.entry_number == 0 && global_edit_state && generic_temp_select_menu > 2 && seq.selected_track == 8)
      {
        // clear zone
        msz[seq.active_multisample][generic_temp_select_menu - 3].rootnote = 0;
        msz[seq.active_multisample][generic_temp_select_menu - 3].rev = 0;
        msz[seq.active_multisample][generic_temp_select_menu - 3].high = 0;
        msz[seq.active_multisample][generic_temp_select_menu - 3].low = 0;
        msz[seq.active_multisample][generic_temp_select_menu - 3].vol = 100;
        msz[seq.active_multisample][generic_temp_select_menu - 3].tune = 100;
        msz[seq.active_multisample][generic_temp_select_menu - 3].psram_entry_number = 0;
        memset(msz[seq.active_multisample][generic_temp_select_menu - 3].filename, 0, sizeof(msz[seq.active_multisample][generic_temp_select_menu - 3].filename));
        redrawCurrentZoneText();
      }
      if (global_edit_state == false) {
        global_edit_state = true;
      }
      else {
        global_edit_state = false;
      }
    }

    // ========== HELP TEXT ==========
    if (generic_temp_select_menu > 2) {
      if (global_edit_state) {
        helptext_l(F("MOVE X"));
        helptext_r(F("EDIT VALUE"));
      }
      else {
        helptext_l(F("MOVE X"));
        helptext_r(F("MOVE Y"));
      }
    }
    else {
      helptext_l(back_text);
      if (generic_temp_select_menu == 0 && seq.active_multisample != NUM_MULTISAMPLES)
        helptext_r(F("SEL. MULTISAMPLE"));
      else if (generic_temp_select_menu == 1)
        helptext_r(F("CHANGE VOLUME"));
      else if (generic_temp_select_menu == 2)
        helptext_r(F("SEL. MIDI CHANNEL"));
    }

    // ========== INCREMENTAL REDRAW (state tracking) ==========
    // 1. Multisample changed
    if (seq.active_multisample != last_multisample) {
      print_msp_all_zones();

      last_scroll_offset = msp_scroll_offset;
      last_selected_zone = (generic_temp_select_menu > 2 && generic_temp_select_menu <= 18) ? generic_temp_select_menu - 3 : 255;
      last_selected_track = seq.selected_track;
      last_edit_state = global_edit_state;
      for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
        last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
      }
    }
    // 2. Scroll offset changed (only if not already handled)
    else if (msp_scroll_offset != last_scroll_offset) {
      print_msp_all_zones();
      last_scroll_offset = msp_scroll_offset;
      for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
        last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
      }
    }
    else {
      uint8_t current_selected_zone = (generic_temp_select_menu > 2 && generic_temp_select_menu <= 18) ? generic_temp_select_menu - 3 : 255;
      bool edit_state_changed = (global_edit_state != last_edit_state);
      bool selection_changed = (current_selected_zone != last_selected_zone);
      bool track_changed = (seq.selected_track != last_selected_track);
      bool root_note_changed = false;
      for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
        if (msz[seq.active_multisample][i].rootnote != last_root_notes[i]) {
          root_note_changed = true;
          break;
        }
      }

      // 3. Selection, track, or edit state changed
      if (selection_changed || track_changed || edit_state_changed) {
        // Redraw text of old and new selected zone (if visible)
        if (last_selected_zone < NUM_MULTISAMPLE_ZONES && is_zone_visible(last_selected_zone)) {
          print_msp_zone_text(last_selected_zone, false);
        }
        if (current_selected_zone < NUM_MULTISAMPLE_ZONES && is_zone_visible(current_selected_zone)) {
          print_msp_zone_text(current_selected_zone, false);
        }
        // Redraw keyboard zones for old and new selection
        if (last_selected_zone < NUM_MULTISAMPLE_ZONES) {
          print_msp_keyboard_zone(last_selected_zone);
        }
        if (current_selected_zone < NUM_MULTISAMPLE_ZONES) {
          print_msp_keyboard_zone(current_selected_zone);
        }
        last_selected_zone = current_selected_zone;
        last_selected_track = seq.selected_track;
        last_edit_state = global_edit_state;
      }

      // 4. Root note changed
      if (root_note_changed) {
        for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
          if (msz[seq.active_multisample][i].rootnote != last_root_notes[i]) {
            print_msp_keyboard_zone(i);
          }
        }
        for (uint8_t i = 0; i < NUM_MULTISAMPLE_ZONES; i++) {
          last_root_notes[i] = msz[seq.active_multisample][i].rootnote;
        }
      }
    }

    // ========== STATIC ELEMENTS (multisample name, volume, MIDI channel) ==========
    display.setTextSize(2);

    if (seq.active_multisample < NUM_MULTISAMPLES)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);

      if (generic_temp_select_menu == 0 || (generic_temp_select_menu == 1 && global_edit_state == false))
      {
        setCursor_textGrid(1, 1);
        setModeColor(0);
        print_formatted_number(seq.active_multisample + 1, 2, 0, 2);
      }

      if (seq.active_multisample != last_multisample)
      {


        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

        show(1, 4, 11, msp[seq.active_multisample].name);
        last_multisample = seq.active_multisample;
      }
      setModeColor(1);
      display.setTextSize(1);
      setCursor_textGrid_small(9, 4);
      print_small_intbar(9, 4, msp[seq.active_multisample].sound_intensity, 1, 1, 0);

      setModeColor(2);
      setCursor_textGrid_small(36, 4);
      _print_midi_channel(msp[seq.active_multisample].midi_channel);
    }
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
#if defined ESP_DISPLAY
    sendVolumeIconsMode(true);
#endif
    last_multisample = 209;
    encoderDir[ENC_R].reset();
    encoderDir[ENC_L].reset();
    unregisterTouchHandler();
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }
}
#else
FLASHMEM void UI_func_MultiSamplePlay(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_l(back_text);
    setCursor_textGrid(1, 1);
    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("NOT AVAILABLE IN THIS FIRMWARE"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ;
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}
#endif

#ifdef COMPILE_FOR_PSRAM
static drum_config_t previewSlot;
extern PitchSamplePlayer WAV_preview_PSRAM;
FLASHMEM void previewWavSlot(drum_config_t& slot) {
  if (slot.drum_data != NULL && slot.len > 0) {
    WAV_preview_PSRAM.playRaw((int16_t*)slot.drum_data, slot.len, slot.numChannels);
  }
}
#endif

FLASHMEM void previewWavFilemanager() {
#ifdef COMPILE_FOR_PSRAM
  bool isWav = (!fm.sd_is_folder && fm.sd_temp_name.endsWith(PSTR(".wav")));

  // Internal SD, left window
  if (fm.active_window == 0 && isWav) {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
    fm.sd_full_name = fm.sd_new_name + "/" + fm.sd_temp_name;
    sampleLoader.loadSampleToDrums(fm.sd_full_name, previewSlot, SD);
    if (previewSlot.drum_data != nullptr) previewWavSlot(previewSlot);
  }
  // PSRAM, right window (when using internal SD)
  else if (!fm.SD_CARD_READER_EXT && fm.active_window == 1) {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SAMPLE"), TouchButton::BUTTON_ACTIVE);
    previewWavSlot(drum_config[fm.psram_selected_file + 6 + fm.psram_skip_files]);
  }
#ifdef SECOND_SD
  // External SD, right window
  else if (fm.SD_CARD_READER_EXT && fm.active_window == 1 && isWav) {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], "PLAY", "SAMPLE", TouchButton::BUTTON_ACTIVE);
    fm.sd_full_name = fm.sd_new_name + "/" + fm.sd_temp_name;
    sampleLoader.loadSampleToDrums(fm.sd_full_name, previewSlot, SD_EXTERNAL);
    if (previewSlot.drum_data != nullptr) previewWavSlot(previewSlot);
  }
#endif

  delay(100);
  TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SAMPLE"), TouchButton::BUTTON_NORMAL);
#endif
}

#ifdef COMPILE_FOR_PSRAM

// Decide if a PSRAM custom slot is "free".
// We require: no audio loaded + filepath empty + name equals the default "CUSTOMxx".
static FLASHMEM bool fm_is_psram_slot_free(uint16_t customIdx)
{
  if (customIdx >= NUM_CUSTOM_SAMPLES) return false;

  const uint16_t si = customIdx + NUM_STATIC_PITCHED_SAMPLES;

  const bool noAudioLoaded = (drum_config[si].drum_data == nullptr) || (drum_config[si].len == 0);
  const bool noFilePath = (customSamples[customIdx].filepath[0] == '\0');

  char expected[16];
  snprintf(expected, sizeof(expected), PSTR("CUSTOM%02d"), (int)customIdx + 1);

  // Name must match default label OR be empty (some builds might leave it empty until first use)
  const bool nameIsDefault = (strncmp(drum_config[si].name, expected, sizeof(drum_config[si].name)) == 0)
    || (drum_config[si].name[0] == '\0');

  return noAudioLoaded && noFilePath && nameIsDefault;
}

// Returns next free custom slot index [0..NUM_CUSTOM_SAMPLES-1] starting AFTER startIdx.
// Wraps around. Returns -1 if none is free.
static FLASHMEM int16_t fm_find_next_free_psram_slot(int16_t startIdx)
{
  if (NUM_CUSTOM_SAMPLES == 0) return -1;

  for (int16_t step = 1; step <= (int16_t)NUM_CUSTOM_SAMPLES; ++step)
  {
    const int16_t idx = (startIdx + step) % (int16_t)NUM_CUSTOM_SAMPLES;
    if (fm_is_psram_slot_free((uint16_t)idx))
      return idx;
  }
  return -1;
}

// Move selection (white bar) to an absolute custom slot index and keep it visible in the list.
static FLASHMEM void fm_select_psram_slot(uint16_t absCustomIndex)
{
  if (absCustomIndex >= NUM_CUSTOM_SAMPLES) return;

  if (absCustomIndex < (uint16_t)fm.psram_skip_files)
  {
    fm.psram_skip_files = absCustomIndex;
  }
  else if (absCustomIndex > (uint16_t)(fm.psram_skip_files + fm.psram_cap_rows))
  {
    fm.psram_skip_files = absCustomIndex - fm.psram_cap_rows;
  }

  fm.psram_selected_file = (int16_t)absCustomIndex - (int16_t)fm.psram_skip_files;

  // clamps
  const int16_t maxSkip = max(0, (int16_t)NUM_CUSTOM_SAMPLES - (int16_t)fm.psram_cap_rows - 1);
  fm.psram_skip_files = constrain(fm.psram_skip_files, 0, maxSkip);
  fm.psram_selected_file = constrain(fm.psram_selected_file, 0, fm.psram_cap_rows);
}

#endif



FLASHMEM void sd_card_count_files_from_directory(const char* dir_name)
{
  fm.sd_sum_files = 0;
  File dir = SD.open(dir_name);

  while (true)
  {
    File entry = dir.openNextFile();
    if (!entry)
    {
      // no more files
      break;
    }
    //    if (entry.isDirectory()) {
    //      count++;
    //    } else {
    // }
    fm.sd_sum_files++;
    entry.close();
  }

  dir.close();
}

FLASHMEM void sd_go_parent_folder()
{
  if (fm.sd_folder_depth < 2)
  {
    fm.sd_folder_depth = 0;
    fm.sd_skip_files = 0;
    fm.sd_new_name = "/";
  }
  else
  {
    // path has at least one parent folder
    for (uint8_t count = fm.sd_new_name.length(); count > 0; count--)
    {
      if (fm.sd_new_name[count] == 0x2f)
      {
        fm.sd_new_name[count] = '\0';
        break;
      }
    }
    fm.sd_folder_depth--;
  }

  fm.sd_selected_file = 0;
}
FLASHMEM void sd_update_display()
{
  sd_printDirectory(true);

  display.setCursor(CHAR_width_small * 24, 1 * CHAR_height_small);
  display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
  print_formatted_number(fm.sd_sum_files, 3);
  show_smallfont_noGrid(3 * CHAR_height_small, CHAR_width_small * 7, 20, fm.sd_new_name.c_str());
  show_smallfont_noGrid(5 * CHAR_height_small, CHAR_width_small * 1, 20, fm.sd_temp_name.c_str());

}

FLASHMEM void _print_filemanager_header()
{
  display.setTextSize(1);

  display.setCursor(CHAR_width_small * 1, 1 * CHAR_height_small);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(F("SD CARD"));
  display.setCursor(CHAR_width_small * 9, 1 * CHAR_height_small);

  display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
  display.print(F("INTERN"));

  display.setTextColor(GREY1);

  display.setCursor(CHAR_width_small * 16, 1 * CHAR_height_small);
  display.print(F("FILES:"));
  display.setCursor(CHAR_width_small * 1, 2 * CHAR_height_small);
  display.print(F("TYPE:"));
  display.setTextColor(COLOR_PITCHSMP);
  display.print(sdcard_infos.type);
  display.setCursor(CHAR_width_small * 11, 2 * CHAR_height_small);
  uint32_t volumesize = volume.blocksPerCluster(); // clusters are collections of blocks
  volumesize *= volume.clusterCount();  // we'll have a lot of clusters
  if (volumesize < 0X800000)
  {
    volumesize *= 512;  // SD card blocks are always 512 bytes
    volumesize /= 1024;
  }
  else
  {
    volumesize /= 2;
  }
  display.setTextColor(GREY1);
  display.print(F("TOTAL: "));
  display.setTextColor(COLOR_PITCHSMP);
  volumesize /= 1024;
  display.print(volumesize);
  display.print(F(" MB"));
}



FLASHMEM void reset_file_manager_folder()
{
  fm.sd_new_name = "/";
  fm.sd_full_name = "/";
  fm.sd_prev_dir = "";
  fm.sd_temp_name = "/";
  fm.sd_skip_files = 0;
  fm.sd_selected_file = 0;
  fm.sd_is_folder = false;

}

#if defined COMPILE_FOR_PSRAM
FLASHMEM void print_psram_stats_filemanager()
{
  uint32_t total_data_size = 0;
  uint32_t psram_size = external_psram_size * 1048576;
  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(CHAR_width_small * 29, 1 * CHAR_height_small);
  display.print(F("PSRAM"));
  display.setCursor(CHAR_width_small * 44, 1 * CHAR_height_small);
  if (psram_size != 0)
  {
    display.printf(PSTR("%05d KB"), (int)psram_size / 1024);
  }
  for (int i = 0; i < NUM_DRUMSET_CONFIG; i++) {
    total_data_size = total_data_size + drum_config[i].len;
  }
  total_data_size = psram_size - psram_free_bytes;
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.setCursor(CHAR_width_small * 29, 3 * CHAR_height_small);
  display.print(F("MEMORY USED/FREE:"));
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(CHAR_width_small * 29, 5 * CHAR_height_small);
  display.printf(PSTR("%05d KB/%05d KB  USED"), (int)total_data_size / 1024, (int)(psram_size / 1024));
  display.setCursor(CHAR_width_small * 38, 6 * CHAR_height_small);
  display.printf(PSTR("%05d KB  FREE"), (int)(psram_size / 1024 - total_data_size / 1024));
  fm.psram_sum_files = NUM_CUSTOM_SAMPLES;
}




FLASHMEM void previewWavFile(String filename) {
  WAV_preview_PSRAM.stop();
  sampleLoader.loadSampleToDrums(filename, previewSlot, SD);
  if (previewSlot.drum_data != nullptr) {
    previewWavSlot(previewSlot);
  }
}
#endif

FLASHMEM void previewWavSliceEditor() {
#ifdef COMPILE_FOR_PSRAM
  if (page_is(UI_func_slice_editor)) {
    if (fm.sample_source > 1 && fm.sample_source < 4) {// MSP
      previewWavFile(msz[fm.sample_source - 2][temp_int].filename);
    }
    else if (fm.sample_source == 4) {// PSRAM
      const uint8_t n = current_slice_count();
      if (n == 0) {
        previewWavSlot(drum_config[temp_int]);
      }
      else {
        if (generic_temp_select_menu < 6) {
          generic_temp_select_menu = 6;
        }
        global_edit_state = 0;
        print_updated_slices_text();

        const uint8_t s = get_current_sliced_sample_in_ui();
        const uint8_t sliceNumber = min((uint8_t)((generic_temp_select_menu - 6) / 2), (uint8_t)(n - 1));
        const drum_config_s& sample = drum_config[selected_slice_sample[s]];

        if (sample.drum_data != nullptr && slice_end[s][sliceNumber] > slice_start[s][sliceNumber])
          WAV_preview_PSRAM.playRaw((int16_t*)sample.drum_data + slice_start[s][sliceNumber], slice_end[s][sliceNumber] - slice_start[s][sliceNumber], sample.numChannels);
      }
    }
  }
#endif
}


FLASHMEM void file_manager_clear_text_line()
{
  checkWebRemote();
  display.fillRect(2, CHAR_height_small * 23 + 5, (53 * CHAR_width_small) + 4, 8, COLOR_BACKGROUND);
}

// Consolidated error/info display function
FLASHMEM void showError(const char* message) {
  file_manager_clear_text_line();
  display.setCursor(CHAR_width_small * 1, 23 * CHAR_height_small + 5);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(message);
  //fill_up_with_spaces_left_window_filemanager();
}

#ifdef COMPILE_FOR_PSRAM 
#ifdef SECOND_SD
FLASHMEM void previewWavFileFromExternal(String filename) {
  WAV_preview_PSRAM.stop();
  sampleLoader.loadSampleToDrums(filename, previewSlot, SD_EXTERNAL); // Pass SD_EXTERNAL instance
  if (previewSlot.drum_data != nullptr) {
    previewWavSlot(previewSlot);
  }
}
#endif
#endif

FLASHMEM void _print_filemanager_sd_extern_header()
{
  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(CHAR_width_small * 29, 1 * CHAR_height_small);
  display.print(F("SD CARD"));
  display.setCursor(CHAR_width_small * 37, 1 * CHAR_height_small);
  display.setTextColor(COLOR_SYSTEXT, RED);
  display.print(F("EXTERN"));

  // Add path label aligned with left side
  display.setCursor(CHAR_width_small * 29, 3 * CHAR_height_small);
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  display.print(F("PATH:"));
}

// Enhanced file progress display
FLASHMEM void showCopyProgress(const char* path, uint32_t copied, uint32_t total) {
  // file_manager_clear_text_line();

   // Display path (truncate if too long)
  display.setCursor(CHAR_width_small * 1, 23 * CHAR_height_small + 5);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  // Calculate available display width
  int maxWidth = (26 * CHAR_width_small) - CHAR_width_small;

  // Display truncated path if needed
  int pathLen = strlen(path);
  if (pathLen * CHAR_width_small > maxWidth) {
    int startPos = pathLen - (maxWidth / CHAR_width_small) + 3;
    display.print(PSTR("..."));
    display.print(path + startPos);

  }
  else {
    display.print(path);
  }
  fill_up_with_spaces_left_window_filemanager();
  // Progress bar
  if (total > 0) {
    int progressWidth = (26 * CHAR_width_small) * copied / total;
    display.fillRect(CHAR_width_small * 27, CHAR_height_small * 23 + 5,
      progressWidth, 8, RED);
  }
}


// File copy function with enhanced feedback
FLASHMEM bool copyFileWithProgress(File& source, File& dest, const char* path) {
  uint32_t length = source.size();
  uint32_t count = 0;
  char buf[256];

  while (count < length) {
    if (count % 8192 == 0 || count == length - 1) {
      showCopyProgress(path, count, length);
    }

    uint16_t toRead = min(sizeof(buf), length - count);
    uint16_t n = source.read(buf, toRead);
    if (n == 0) break;

    if (dest.write(buf, n) != n) {
      showError(PSTR("Write failed"));
      return false;
    }
    count += n;
  }

  display.fillRect(CHAR_width_small * 27, CHAR_height_small * 23 + 5,
    (26 * CHAR_width_small) + 4 + 1, 8, COLOR_BACKGROUND);
  return true;
}

#ifdef COMPILE_FOR_PSRAM
#ifdef SECOND_SD
FLASHMEM bool copyFolderRecursive(const char* sourcePath, const char* destPath, bool internalToExternal) {
  // Open source directory (correct SD card)
  File sourceDir = internalToExternal ? SD.open(sourcePath) : SD_EXTERNAL.open(sourcePath);
  if (!sourceDir || !sourceDir.isDirectory()) {
    showError("Invalid source dir");
    return false;
  }

  // Create destination directory (correct SD card)
  if (internalToExternal) {
    if (!SD_EXTERNAL.exists(destPath)) {
      if (!SD_EXTERNAL.mkdir(destPath)) {
        showError("Can't create dest dir");
        sourceDir.close();
        return false;
      }
    }
  }
  else {
    if (!SD.exists(destPath)) {
      if (!SD.mkdir(destPath)) {
        showError("Can't create dest dir");
        sourceDir.close();
        return false;
      }
    }
  }

  while (true) {
    File entry = sourceDir.openNextFile();
    if (!entry) break;

    const char* name = entry.name();
    // Skip hidden files and macOS metadata
    if (name[0] == '.' || strstr(name, "._") != nullptr) {
      entry.close();
      continue;
    }

    char sourceFull[CONFIG_FILENAME_LEN];
    char destFull[CONFIG_FILENAME_LEN];
    snprintf(sourceFull, sizeof(sourceFull), "%s/%s", sourcePath, name);
    snprintf(destFull, sizeof(destFull), "%s/%s", destPath, name);

    if (entry.isDirectory()) {
      if (!copyFolderRecursive(sourceFull, destFull, internalToExternal)) {
        entry.close();
        sourceDir.close();
        return false;
      }
    }
    else {
      // Remove existing file before copying
      if (internalToExternal) {
        if (SD_EXTERNAL.exists(destFull)) {
          if (!SD_EXTERNAL.remove(destFull)) {
            showError("Can't remove dest file");
            entry.close();
            sourceDir.close();
            return false;
          }
        }
      }
      else {
        if (SD.exists(destFull)) {
          if (!SD.remove(destFull)) {
            showError("Can't remove dest file");
            entry.close();
            sourceDir.close();
            return false;
          }
        }
      }

      // Open destination file (correct SD card)
      File destFile = internalToExternal ?
        SD_EXTERNAL.open(destFull, FILE_WRITE) :
        SD.open(destFull, FILE_WRITE);

      if (!destFile) {
        showError("Can't create file");
        entry.close();
        sourceDir.close();
        return false;
      }

      if (!copyFileWithProgress(entry, destFile, sourceFull)) {
        entry.close();
        destFile.close();
        sourceDir.close();
        return false;
      }
      destFile.close();
    }
    entry.close();
  }

  sourceDir.close();
  return true;
}
#endif
#endif


#ifdef COMPILE_FOR_PSRAM
#ifdef SECOND_SD
// Helper functions for explicit SD card access
FLASHMEM File openSourceFile(const char* path, bool internalToExternal) {
  return internalToExternal ? SD.open(path) : SD_EXTERNAL.open(path);
}

FLASHMEM File openDestFile(const char* path, bool internalToExternal, uint8_t mode = FILE_WRITE) {
  return internalToExternal ? SD_EXTERNAL.open(path, mode) : SD.open(path, mode);
}

FLASHMEM bool existsDest(const char* path, bool internalToExternal) {
  return internalToExternal ? SD_EXTERNAL.exists(path) : SD.exists(path);
}

FLASHMEM bool removeDest(const char* path, bool internalToExternal) {
  return internalToExternal ? SD_EXTERNAL.remove(path) : SD.remove(path);
}

FLASHMEM bool mkdirDest(const char* path, bool internalToExternal) {
  return internalToExternal ? SD_EXTERNAL.mkdir(path) : SD.mkdir(path);
}

#endif
#endif

#ifdef COMPILE_FOR_PSRAM
#ifdef SECOND_SD
// Unified copy function using explicit SD card accessors
FLASHMEM bool copyItem(const char* sourcePath, const char* destPath, bool internalToExternal) {
  File sourceItem = openSourceFile(sourcePath, internalToExternal);
  if (!sourceItem) {
    showError("Source not found");
    return false;
  }

  if (sourceItem.isDirectory()) {
    // Handle folder copy
    if (!copyFolderRecursive(sourcePath, destPath, internalToExternal)) {
      sourceItem.close();
      return false;
    }
  }
  else {
    // Handle file copy
    if (existsDest(destPath, !internalToExternal) && !removeDest(destPath, !internalToExternal)) {
      showError("Can't remove dest");
      sourceItem.close();
      return false;
    }

    File destFile = openDestFile(destPath, !internalToExternal);
    if (!destFile) {
      showError("Can't create dest");
      sourceItem.close();
      return false;
    }

    bool success = copyFileWithProgress(sourceItem, destFile, sourcePath);
    destFile.close();
    if (!success) {
      sourceItem.close();
      return false;
    }
  }
  sourceItem.close();
  return true;
}

// Main copy interface
FLASHMEM void file_manager_copy(bool internalToExternal) {
  // Build paths safely
  String sourcePath = String(fm.sd_new_name) + "/" + String(fm.sd_temp_name);
  String destPath = String(fm.sd_new_name) + "/" + String(fm.sd_temp_name);

  // Ensure parent directory exists on destination
  if (!existsDest(fm.sd_new_name.c_str(), !internalToExternal) &&
    !mkdirDest(fm.sd_new_name.c_str(), !internalToExternal)) {
    showError("Can't create dir");
    return;
  }

  if (!copyItem(sourcePath.c_str(), destPath.c_str(), internalToExternal)) {
    showError("Copy failed");
  }

  fm.sd_mode = 99; // Return to file manager
}
#endif
#endif

//#endif

// Recursive folder deletion for internal SD
FLASHMEM bool deleteFolderInternalSD(const String& path) {
  File dir = SD.open(path.c_str());  // Added .c_str() here
  if (!dir || !dir.isDirectory()) {
    showError(PSTR("Not a directory"));
    return false;
  }

  bool success = true;
  while (File entry = dir.openNextFile()) {
    String entryPath = path + "/" + entry.name();
    if (entry.isDirectory()) {
      success &= deleteFolderInternalSD(entryPath);
    }
    else {
      if (!SD.remove(entryPath.c_str())) {
        showError(PSTR("Failed to delete file"));
        success = false;
      }
    }
    entry.close();
  }
  dir.close();
  if (!SD.rmdir(path.c_str())) {  // Added .c_str() here
    showError(PSTR("Failed to remove dir"));
    success = false;
  }
  return success;
}

#ifdef SECOND_SD
// Recursive folder deletion for external SD
FLASHMEM bool deleteFolderExternalSD(const String& path) {
  File dir = SD_EXTERNAL.open(path.c_str());  // Added .c_str() here
  if (!dir || !dir.isDirectory()) {
    showError("Not a directory");
    return false;
  }

  bool success = true;
  while (File entry = dir.openNextFile()) {
    String entryPath = path + "/" + entry.name();
    if (entry.isDirectory()) {
      success &= deleteFolderExternalSD(entryPath);
    }
    else {
      if (!SD_EXTERNAL.remove(entryPath.c_str())) {
        showError("Failed to delete file");
        success = false;
      }
    }
    entry.close();
  }
  dir.close();
  if (!SD_EXTERNAL.rmdir(path.c_str())) {  // Added .c_str() here
    showError("Failed to remove dir");
    success = false;
  }
  return success;
}
#endif

extern void print_file_manager_delete_button();
extern uint8_t previous_delete_item_type;
FLASHMEM void show_delete_info_psram()
{
  const uint8_t customSampleIndex = fm.psram_selected_file + fm.psram_skip_files;
  const uint8_t sampleIndex = customSampleIndex + NUM_STATIC_PITCHED_SAMPLES;
  if (drum_config[sampleIndex].drum_data != nullptr)
  {
    String confirmMsg = PSTR("DELETE ");
    confirmMsg += drum_config[sampleIndex].name;
    confirmMsg += PSTR("? PUSH ENC[R] TO CONFIRM");
    showError(confirmMsg.c_str());
    fill_up_with_spaces_left_window_filemanager();
  }
  else
  {
    showError("");
    fill_up_with_spaces_left_window_filemanager();
  }
}

// -----------------------------------------------------------------------------
// File Manager: force immediate refresh after directory changes.
// This avoids needing a "dummy" encoder rotation to redraw the file list.
// -----------------------------------------------------------------------------
static FLASHMEM void fm_refresh_sd_view_after_nav()
{
  // Reload directory model
  load_sd_directory();

  // Redraw directory list
  sd_printDirectory(false);

  // Refresh UI elements that depend on mode/selection
  print_file_manager_buttons();
  print_file_manager_delete_button();
  print_file_manager_active_border();
  file_manager_clear_text_line();
}

FLASHMEM void UI_func_file_manager(uint8_t param)
{
  static constexpr char CUSTOM_DIR[] = "CUSTOM";
  static constexpr char RECORDINGS_DIR[] = "RECORDINGS";
  static constexpr char MIDI_DIR[] = "MIDI";
  static constexpr char BRAIDS[] = "BRAIDS";

#ifdef  SECOND_SD
  static constexpr char DRUMS[] = "DRUMS";
#endif

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    registerTouchHandler(handle_touchscreen_file_manager);
    // handleStop(); 

    menuhelper_previous_val = 199;  //fake value to draw all touch buttons at start
    if (sd_card_internal > 0)
    {
      // Auto create missing folders if needed
      if (!SD.exists(CUSTOM_DIR)) {
        SD.mkdir(CUSTOM_DIR);
      }
      if (!SD.exists(RECORDINGS_DIR)) {
        SD.mkdir(RECORDINGS_DIR);
      }
      if (!SD.exists(MIDI_DIR)) {
        SD.mkdir(MIDI_DIR);
      }
      if (!SD.exists(BRAIDS)) {
        SD.mkdir(BRAIDS);
      }
    }
#ifdef SECOND_SD
    if (!SD_EXTERNAL.exists(CUSTOM_DIR)) {
      SD_EXTERNAL.mkdir(CUSTOM_DIR);
    }
    if (!SD_EXTERNAL.exists(RECORDINGS_DIR)) {
      SD_EXTERNAL.mkdir(RECORDINGS_DIR);
    }
    if (!SD_EXTERNAL.exists(MIDI_DIR)) {
      SD_EXTERNAL.mkdir(MIDI_DIR);
    }
    if (!SD_EXTERNAL.exists(BRAIDS)) {
      SD_EXTERNAL.mkdir(BRAIDS);
    }
    if (!SD_EXTERNAL.exists(DRUMS)) {
      SD_EXTERNAL.mkdir(DRUMS);
    }
#endif

    fm.sd_mode = FM_BROWSE_FILES;
    fm.active_window = 0;

    reset_file_manager_folder();
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    _print_filemanager_header();
    display.setTextSize(1);
    display.setCursor(CHAR_width_small * 1, 3 * CHAR_height_small);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("PATH:"));

#ifdef COMPILE_FOR_PSRAM
    if (fm.SD_CARD_READER_EXT == false)
    {
      print_psram_stats_filemanager();
      fm.active_window = 1;
      psram_printCustomSamplesList();
      fm.active_window = 0;
    }
#endif

#ifdef  SECOND_SD
    if (fm.SD_CARD_READER_EXT) {
      _print_filemanager_sd_extern_header();
      fm.active_window = 1;
      fm.sd_new_name[0] = 0x2f;
      load_sd_directory();
      sd_printDirectory(false);
      fm.active_window = 0;
    }
#endif

    print_file_manager_buttons();
    print_file_manager_delete_button();
    print_file_manager_active_border();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {

      if (fm.active_window == 0 || fm.SD_CARD_READER_EXT) { // left window, SDCARD OR External SD Card right window
        if (e.down) {
          if (fm.sd_selected_file == fm.sd_cap_rows && fm.sd_cap_rows > 8 && fm.sd_skip_files < fm.sd_sum_files - fm.sd_cap_rows - 1)
            fm.sd_skip_files++;
          if (fm.sd_selected_file == 0 && fm.sd_parent_folder == true) {
            fm.sd_is_folder = true;
            fm.sd_selected_file = 0;
            fm.sd_parent_folder = false;
          }
          else
            fm.sd_selected_file = constrain(fm.sd_selected_file + 1, 0, fm.sd_cap_rows);
        }
        else if (e.up) {
          if (fm.sd_selected_file == 0 && fm.sd_skip_files > 0)
            fm.sd_skip_files--;
          else if (fm.sd_selected_file == 0 && fm.sd_skip_files == 0) {
            if (fm.sd_folder_depth > 0)
              fm.sd_parent_folder = true;
          }
          fm.sd_selected_file = constrain(fm.sd_selected_file - 1, 0, fm.sd_cap_rows);
        }
      }
#ifdef COMPILE_FOR_PSRAM
      if (fm.active_window == 1 && fm.SD_CARD_READER_EXT == false) { // right window, PSRAM
        if (e.down) {
          if (fm.psram_selected_file == fm.psram_cap_rows && fm.psram_cap_rows > 8 && fm.psram_skip_files < fm.psram_sum_files - fm.psram_cap_rows - 1)
            fm.psram_skip_files++;

          fm.psram_selected_file = constrain(fm.psram_selected_file + 1, 0, fm.psram_cap_rows);
        }
        else if (e.up) {
          if (fm.psram_selected_file == 0 && fm.psram_skip_files > 0)
            fm.psram_skip_files--;

          fm.psram_selected_file = constrain(fm.psram_selected_file - 1, 0, fm.psram_cap_rows);
        }
      }
#endif

      if (fm.sd_selected_file > fm.sd_cap_rows) fm.sd_selected_file = fm.sd_cap_rows;
      if (fm.sd_selected_file < 0) fm.sd_selected_file = 0;

      print_file_manager_delete_button();
    }


    if (e.pressed) {

      // NEW: In File Manager browse mode, clicking a FILE goes to parent directory.
      // Clicking a DIRECTORY must keep working (enter directory), so we trigger this only when NOT a folder.
      if (fm.sd_mode == FM_BROWSE_FILES &&
        (fm.active_window == 0 || fm.SD_CARD_READER_EXT) &&
        !fm.sd_is_folder)
      {
        // If already at root, do nothing
        if (fm.sd_folder_depth == 0 || fm.sd_new_name == "/") {
          return; // consume click, avoids accidental file action
        }

        // Go to parent (same logic you already use for "..")
        if (fm.sd_folder_depth < 2) {
          fm.sd_folder_depth = 0;
          fm.sd_new_name = "/";
          fm.sd_parent_folder = false;
        }
        else {
          const int lastSlash = fm.sd_new_name.lastIndexOf("/");
          fm.sd_new_name = fm.sd_new_name.substring(0, lastSlash);
          fm.sd_folder_depth--;
        }

        // Reset selection and refresh listing
        fm.sd_selected_file = 0;
        fm.sd_skip_files = 0;
        load_sd_directory();

        // Optional UI refresh
        sd_printDirectory(false);
        print_file_manager_buttons();
        print_file_manager_delete_button();
        file_manager_clear_text_line();
        return; // IMPORTANT: do not continue with normal press handling
      }


      if (fm.sd_mode == FM_DELETE_FROM_PSRAM) {
        const uint8_t customSampleIndex = fm.psram_selected_file + fm.psram_skip_files;
        const uint8_t sampleIndex = customSampleIndex + NUM_STATIC_PITCHED_SAMPLES;

        // Unload the sample from memory
        if (drum_config[sampleIndex].drum_data != nullptr) {
          sampleLoader.unloadSample(drum_config[sampleIndex].drum_data, drum_config[sampleIndex].len * 2);
          drum_config[sampleIndex].drum_data = nullptr;
          drum_config[sampleIndex].len = 0;
          drum_config[sampleIndex].filename[0] = '\0';
          // drum_config[sampleIndex].name[0] = 'EMPTY\0';
          sprintf(drum_config[sampleIndex].name, PSTR("CUSTOM%02d"), customSampleIndex + 1);
          customSamples[customSampleIndex].filepath[0] = '\0';
        }
#if defined(COMPILE_FOR_PSRAM)
        print_psram_stats_filemanager();
        psram_printCustomSamplesList();
#endif
        // fm.sd_mode = FM_BROWSE_FILES;
        print_file_manager_buttons();

      }

      else if (fm.sd_mode == FM_DELETE_FILE_OR_FOLDER) {
        // Show deleting message
        String deletingMsg = PSTR("Deleting: ");
        deletingMsg += fm.sd_temp_name;
        showError(deletingMsg.c_str());

        // Declare and initialize success variable
        bool delete_success = false;
        fm.sd_full_name = fm.sd_new_name + "/" + fm.sd_temp_name;

        // Determine if item is a folder
        bool isFolder = false;
        if (fm.active_window == 0) { // Internal SD
          File f = SD.open(fm.sd_full_name.c_str());
          if (f) {
            isFolder = f.isDirectory();
            f.close();
          }
        }
#ifdef SECOND_SD
        else if (fm.active_window == 1) { // External SD
          File f = SD_EXTERNAL.open(fm.sd_full_name.c_str());
          if (f) {
            isFolder = f.isDirectory();
            f.close();
          }
        }
#endif

        // Perform deletion
        if (isFolder) {
          if (fm.active_window == 0) {
            delete_success = deleteFolderInternalSD(fm.sd_full_name);
          }
#ifdef SECOND_SD
          else if (fm.active_window == 1) {
            delete_success = deleteFolderExternalSD(fm.sd_full_name);
          }
#endif
        }
        else {
          if (fm.active_window == 0) {
            delete_success = SD.remove(fm.sd_full_name.c_str());
          }
#ifdef SECOND_SD
          else if (fm.active_window == 1) {
            delete_success = SD_EXTERNAL.remove(fm.sd_full_name.c_str());
          }
#endif
        }


        // Refresh directory listing
        if (fm.active_window == 0) {
          load_sd_directory();
        }
#ifdef SECOND_SD
        else if (fm.SD_CARD_READER_EXT && fm.active_window == 1) {
          load_sd_directory();
        }
#endif

        // Show result
        if (delete_success) {

          // Clear any delete messages
          file_manager_clear_text_line();

          // Update buttons to reflect browse mode
          print_file_manager_buttons();
          print_file_manager_delete_button();
        }
        else {

          // Stay in delete mode for retry
          print_file_manager_delete_button();
        }

        // Reset selection
        // fm.sd_selected_file = 0;
        // fm.sd_skip_files = 0;
        // fm.sd_temp_name = "";

        // Stay in delete mode
        print_file_manager_delete_button();
        // fm.sd_mode = FM_BROWSE_FILES;
        print_file_manager_buttons();
        print_file_manager_delete_button();

      }

      if (fm.sd_is_folder)
      {
        // ---------------------------------------------------------------------------
        // FOLDER CLICK HANDLING (single source of truth)
        // - ".." is NOT a real directory name and must NEVER be appended to the path.
        // - In BROWSE mode: enter directory (or go parent if "..")
        // - In COPY > PSRAM: allow directory navigation while keeping COPY > PSRAM active
        // ---------------------------------------------------------------------------

        // Cache current mode because COPY modes must survive directory navigation
        const uint8_t modeBeforeNav = fm.sd_mode;

        // --- Handle ".." first (works in ANY mode) ---
        if (fm.sd_temp_name == PSTR(".."))
        {
          if (fm.sd_folder_depth < 2)
          {
            fm.sd_folder_depth = 0;
            fm.sd_new_name = "/";
            fm.sd_parent_folder = false;
          }
          else
          {
            const int lastSlash = fm.sd_new_name.lastIndexOf("/");
            fm.sd_new_name = fm.sd_new_name.substring(0, lastSlash);
            fm.sd_folder_depth--;
          }

          fm.sd_selected_file = 0;
          fm.sd_skip_files = 0;
          fm.sd_parent_folder = false;

          fm_refresh_sd_view_after_nav();


          // Restore mode (important for COPY > PSRAM and other copy modes)
          fm.sd_mode = modeBeforeNav;

          // UI refresh (optional but keeps UX responsive)
          print_file_manager_buttons();
          print_file_manager_delete_button();
          file_manager_clear_text_line();

          return; // consume click
        }

        // --- Copy actions that trigger on folder click (external/internal SD copy) ---
#ifdef SECOND_SD
        if (fm.SD_CARD_READER_EXT && fm.active_window == 0 && fm.sd_mode == FM_COPY_TO_EXTERNAL)
        {
          file_manager_copy(true);   // internal -> external
          return;
        }
        else if (fm.SD_CARD_READER_EXT && fm.active_window == 1 && fm.sd_mode == FM_COPY_TO_INTERNAL)
        {
          file_manager_copy(false);  // external -> internal
          return;
        }
#endif

        // --- Directory navigation ---
        // Enter a real directory when:
        // - browsing, or
        // - COPY > PSRAM is active (we allow navigation in this mode too)
        if (fm.sd_mode == FM_BROWSE_FILES || fm.sd_mode == FM_COPY_TO_PSRAM)
        {
          if (fm.sd_folder_depth > 0)
          {
            fm.sd_new_name.append("/");
          }

          fm.sd_new_name.append(fm.sd_temp_name);
          fm.sd_folder_depth++;

          fm.sd_selected_file = 0;
          fm.sd_skip_files = 0;
          fm.sd_parent_folder = false;

          fm_refresh_sd_view_after_nav();


          // Keep previous mode (important for COPY > PSRAM)
          fm.sd_mode = modeBeforeNav;

          print_file_manager_buttons();
          print_file_manager_delete_button();
          file_manager_clear_text_line();

          return; // consume click
        }

        // --- Optional UI button (kept from your original code) ---
        if (fm.SD_CARD_READER_EXT == false)
        {
          TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SAMPLE"), TouchButton::BUTTON_NORMAL);
        }

        return; // folder click handled
      }

      else { // is a file
        switch (fm.sd_mode) {

#ifdef COMPILE_FOR_PSRAM
        case FM_COPY_TO_PSRAM:
          if (fm.sd_temp_name.endsWith(PSTR(".wav")) && fm.sd_temp_name.length() <= FILENAME_MAX_LEN - 1) {
            fm.sd_full_name = fm.sd_new_name + "/" + fm.sd_temp_name;
            const uint8_t customSampleIndex = fm.psram_selected_file + fm.psram_skip_files;
            const uint8_t sampleIndex = customSampleIndex + NUM_STATIC_PITCHED_SAMPLES;
            sampleLoader.loadSampleToDrums(fm.sd_full_name, drum_config[sampleIndex], SD);
            if (drum_config[sampleIndex].drum_data != nullptr) {
              customSamples[customSampleIndex].start = 0;    // 0%
              customSamples[customSampleIndex].end = 1000;  // 100%
              customSamples[customSampleIndex].loopType = 0; // loop_type::looptype_none
              strcpy(customSamples[customSampleIndex].filepath, fm.sd_new_name.c_str());
              drum_config[sampleIndex].drum_class = DRUM_POLY; // default is poly
              strcpy(drum_config[sampleIndex].filename, fm.sd_temp_name.c_str());
              strip_extension(fm.sd_temp_name.c_str(), drum_config[sampleIndex].name, 14);
              // NEW (refined): move selection to next truly free CUSTOM slot
              const int16_t nextFree = fm_find_next_free_psram_slot((int16_t)customSampleIndex);
              if (nextFree >= 0) {
                fm_psram_copy_target = nextFree;  // set this to highlight next free slot
                fm_select_psram_slot((uint16_t)nextFree);
              }
              else {
                fm_psram_copy_target = -1;
                // NEW: PSRAM FULL
                showError(PSTR("PSRAM FULL"));
                delay(1000);
                // keep selection on the slot just used
              }
              print_psram_stats_filemanager();
              psram_printCustomSamplesList();
            }
          }
          else
          {
            showError(PSTR("FILENAME TOO LONG OR INVALID"));
            delay(1000);
          }

          break;

#endif

#ifdef  SECOND_SD
        case FM_COPY_TO_EXTERNAL:
          file_manager_copy(true); // To copy from internal to external SD:

          break;
        case FM_COPY_TO_INTERNAL:
          file_manager_copy(false);// To copy from external to internal SD:

          break;
#endif

          // default:
          // case FM_PLAY_SAMPLE:
          //   previewWavFilemanager();
          //   break;

        }
      }

      if (fm.sd_mode == 99) {
        fm.sd_mode = FM_BROWSE_FILES;

        // NEW: leaving COPY/temporary modes -> clear PSRAM COPY target highlight
        fm_psram_copy_target = -1;

        print_file_manager_buttons();
      }
    }

  } //loop end

  // show files
  if (fm.active_window == 0 && fm.SD_CARD_READER_EXT == false)
  {
    fm.sd_new_name[0] = 0x2f;
    load_sd_directory();
    sd_printDirectory(false);

    display.setCursor(CHAR_width_small * 22, 1 * CHAR_height_small);
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    print_formatted_number(fm.sd_sum_files, 4);
    show_smallfont_noGrid(3 * CHAR_height_small, CHAR_width_small * 7, 19, fm.sd_new_name.c_str());
  }
#ifdef  SECOND_SD
  if (fm.SD_CARD_READER_EXT)
  {
    fm.sd_new_name[0] = 0x2f;
    load_sd_directory();
    sd_printDirectory(false);
  }
#endif

#ifdef COMPILE_FOR_PSRAM
  else if (fm.active_window == 1 && fm.SD_CARD_READER_EXT == false)
  {
    psram_printCustomSamplesList();
  }
#endif

#ifdef  SECOND_SD
  _print_file_and_folder_copy_info(fm.sd_selected_file);
#endif

  // DRAW DELETE MESSAGE LAST - AFTER EVERYTHING ELSE
  if (fm.sd_mode == FM_DELETE_FILE_OR_FOLDER) {

    if (fm.sd_temp_name == PSTR(".."))
    {
      fm.sd_mode = FM_BROWSE_FILES;
      menuhelper_previous_val = 98;
      print_file_manager_delete_button();
      menuhelper_previous_val = 89;
      print_file_manager_buttons();
      file_manager_clear_text_line();
    }
    else
    {
      String confirmMsg = PSTR("DELETE: ");
      confirmMsg += fm.sd_temp_name;
      confirmMsg += PSTR("? PUSH ENC[R] TO CONFIRM");

      // Clear only the message area
      file_manager_clear_text_line();
      display.setCursor(CHAR_width_small * 1, 23 * CHAR_height_small + 5);
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      display.print(confirmMsg);

    }
  }

  else if (fm.sd_mode == FM_DELETE_FROM_PSRAM) {
    show_delete_info_psram();
  }

  else
  {
    file_manager_clear_text_line();
  }

  print_file_manager_delete_button();


  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {

#ifdef COMPILE_FOR_PSRAM
    if (previewSlot.drum_data != nullptr) {
      WAV_preview_PSRAM.stop();
      sampleLoader.unloadSample(previewSlot.drum_data, previewSlot.len * 2); // 16bit value
      previewSlot.len = 0;
    }
#endif
    unregisterTouchHandler();
    previous_delete_item_type = 98;
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }
}


FLASHMEM void update_selective_values_midi_thru()
{
  display.setTextSize(1);

  // Master THRU (parameter 0) – now at row 4
  if (menu_item_check(0))
  {
    setCursor_textGrid_small(26, 4);
    setModeColor(0);
    if (configuration.sys.soft_midi_thru)
      display.print(F("ON "));
    else
      display.print(F("OFF"));
  }

  bool master_on = (configuration.sys.soft_midi_thru != 0);

  // MICRO USB -> DIN/TRS (parameter 1) – row 6
  if (menu_item_check(1))
  {
    setCursor_textGrid_small(26, 6);
    if (!master_on)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(configuration.sys.thru_usb_to_din ? F("ON ") : F("OFF"));
    }
    else
    {
      setModeColor(1);
      display.print(configuration.sys.thru_usb_to_din ? F("ON ") : F("OFF"));
    }
  }

  // MICRO USB -> USB HOST (parameter 2) – row 7
  if (menu_item_check(2))
  {
    setCursor_textGrid_small(26, 7);
    if (!master_on)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(configuration.sys.thru_usb_to_host ? F("ON ") : F("OFF"));
    }
    else
    {
      setModeColor(2);
      display.print(configuration.sys.thru_usb_to_host ? F("ON ") : F("OFF"));
    }
  }

  // DIN/TRS -> MICRO USB (parameter 3) – row 8
  if (menu_item_check(3))
  {
    setCursor_textGrid_small(26, 8);
    if (!master_on)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(configuration.sys.thru_din_to_usb ? F("ON ") : F("OFF"));
    }
    else
    {
      setModeColor(3);
      display.print(configuration.sys.thru_din_to_usb ? F("ON ") : F("OFF"));
    }
  }

  // DIN/TRS -> USB HOST (parameter 4) – row 9
  if (menu_item_check(4))
  {
    setCursor_textGrid_small(26, 9);
    if (!master_on)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(configuration.sys.thru_din_to_host ? F("ON ") : F("OFF"));
    }
    else
    {
      setModeColor(4);
      display.print(configuration.sys.thru_din_to_host ? F("ON ") : F("OFF"));
    }
  }

  // USB HOST -> MICRO USB (parameter 5) – row 10
  if (menu_item_check(5))
  {
    setCursor_textGrid_small(26, 10);
    if (!master_on)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(configuration.sys.thru_host_to_usb ? F("ON ") : F("OFF"));
    }
    else
    {
      setModeColor(5);
      display.print(configuration.sys.thru_host_to_usb ? F("ON ") : F("OFF"));
    }
  }

  // USB HOST -> DIN/TRS (parameter 6) – row 11
  if (menu_item_check(6))
  {
    setCursor_textGrid_small(26, 11);
    if (!master_on)
    {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(configuration.sys.thru_host_to_din ? F("ON ") : F("OFF"));
    }
    else
    {
      setModeColor(6);
      display.print(configuration.sys.thru_host_to_din ? F("ON ") : F("OFF"));
    }
  }
}

FLASHMEM void UI_func_midi_soft_thru(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    clear_bottom_half_screen_without_backbutton();
    encoderDir[ENC_R].reset();
    display.setTextSize(1);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    // Header at row 2 (row 1 is empty)
    setCursor_textGrid_small(1, 2);
    display.print(F("MIDI SOFT THRU"));

    // Static labels – shifted down accordingly
    setCursor_textGrid_small(1, 4);

    display.print(F("GLOBAL THRU"));
    setCursor_textGrid_small(1, 6);
    display.print(F("MICRO USB -> DIN/TRS"));
    setCursor_textGrid_small(1, 7);
    display.print(F("MICRO USB -> USB HOST"));
    setCursor_textGrid_small(1, 8);
    display.print(F("DIN/TRS   -> MICRO USB"));
    setCursor_textGrid_small(1, 9);
    display.print(F("DIN/TRS   -> USB HOST"));
    setCursor_textGrid_small(1, 10);
    display.print(F("USB HOST  -> MICRO USB"));
    setCursor_textGrid_small(1, 11);
    display.print(F("USB HOST  -> DIN/TRS"));

    // Descriptive text (grey, 3 lines, after a blank line)
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    setCursor_textGrid_small(1, 17);
    display.print(F("WHEN GLOBAL ON: MIDI FROM A PORT IS SENT TO OUTPUTS,"));
    setCursor_textGrid_small(1, 18);
    display.print(F("PER ENABLED ROUTES. GLOBAL OFF DISABLES ALL ROUTING."));

    helptext_l(back_text);
    helptext_r(F("< > SELECT   PUSH EDIT"));

    generic_temp_select_menu = 0;
    generic_full_draw_required = true;
    update_selective_values_midi_thru();
    generic_full_draw_required = false;
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    bool master_on = (configuration.sys.soft_midi_thru != 0);

    if (e.turned) {
      if (!global_edit_state) {
        int8_t direction = e.dir;
        int8_t new_menu = generic_temp_select_menu;

        if (master_on) {
          new_menu = constrain(generic_temp_select_menu + direction, 0, 6);
        }
        else {
          new_menu = 0;
        }

        if (new_menu != generic_temp_select_menu) {
          generic_temp_select_menu = new_menu;
          generic_full_draw_required = true;
        }
      }
      else {
        if (generic_temp_select_menu == 0) {
          configuration.sys.soft_midi_thru = constrain(configuration.sys.soft_midi_thru + e.dir, 0, 1);
          generic_full_draw_required = true;
        }
        else if (master_on) {
          switch (generic_temp_select_menu) {
          case 1: configuration.sys.thru_usb_to_din = !configuration.sys.thru_usb_to_din; break;
          case 2: configuration.sys.thru_usb_to_host = !configuration.sys.thru_usb_to_host; break;
          case 3: configuration.sys.thru_din_to_usb = !configuration.sys.thru_din_to_usb; break;
          case 4: configuration.sys.thru_din_to_host = !configuration.sys.thru_din_to_host; break;
          case 5: configuration.sys.thru_host_to_usb = !configuration.sys.thru_host_to_usb; break;
          case 6: configuration.sys.thru_host_to_din = !configuration.sys.thru_host_to_din; break;
          }
          generic_full_draw_required = true;
        }
      }
    }

    if (e.pressed) {
      global_edit_state = !global_edit_state;
      generic_full_draw_required = true;
    }

    update_selective_values_midi_thru();
    generic_full_draw_required = false;
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    save_sys_flag = true;
    save_sys = 0;
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void _show_midi_channel(const __FlashStringHelper* _txt, uint8_t line, uint8_t midi_channel, uint8_t instance = 0)
{
  char text[21];
  const char* txt = (const char*)_txt;

  if (0 == instance)
    snprintf_P(text, sizeof(text), PSTR("%s"), txt);
  else
    snprintf_P(text, sizeof(text), PSTR("%s%d"), txt, instance);

  setCursor_textGrid_small(15, line);
  display.setTextColor(GREY1);
  display.print(text);
  display.setTextColor(COLOR_SYSTEXT);
  setCursor_textGrid_small(40, line);

  _print_midi_channel(midi_channel); // deals with OMNI and OFF itself
}

FLASHMEM void UI_func_sd_content_not_found(uint8_t param)
{
  if (LCDML.FUNC_setup())
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    generic_temp_select_menu = 0;
    configuration.sys.screen_saver_mode = 4; // no screensaver
    LCDML.SCREEN_disable();
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    display.setTextSize(1);
    setCursor_textGrid_small(2, 1);
    display.print(F("WELCOME TO MDT! "));
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("UNFORTUNATELY THERE IS AN ISSUE:"));
    display.setTextSize(2);
    setCursor_textGrid_small(2, 3);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("*ERROR*"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setTextSize(1);
    setCursor_textGrid_small(2, 5);
    display.print(F("DEFAULT DATA FROM THE SD CARD "));
    display.setTextColor(COLOR_SYSTEXT, RED);
    display.print(F("NOT FOUND"));
    setCursor_textGrid_small(2, 6);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("MDT "));
    display.setTextColor(COLOR_SYSTEXT, RED);
    display.print(F("CAN NOT"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F(" LOAD ANY PRESET OR PERFORMANCE "));
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    display.print(F(":_("));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 8);
#if defined (MDT_CIRCLE)
    display.print(F("HAVE YOU COPIED THE SD CONTENT TO MDT ? "));
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 10);
    display.print(F("Please copy all Files/Directories from:"));
    setCursor_textGrid_small(2, 11);
    display.print(F("/addon/SD/ (MDT release package)"));
    setCursor_textGrid_small(2, 12);
    display.print(F("into the SD folder of MDT, PortMaster:"));
    setCursor_textGrid_small(2, 13);
    display.print(F("/roms/MDT_SD/ (e.g. /roms/MDT_SD)"));
    setCursor_textGrid_small(2, 14);
    display.print(F("Linux: folder of --sd-dir (default ~/mdt)"));
#else
    display.print(F("HAVE YOU COPIED THE SD CONTENT TO YOUR SD CARD ? "));
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 10);
    display.print(F("Please copy all Files/Directories from:"));
    setCursor_textGrid_small(2, 11);
    display.print(F("/addon/SD/"));
    setCursor_textGrid_small(2, 12);
    display.print(F("to the root of your SD Card (FAT32) and"));
    setCursor_textGrid_small(2, 13);
    display.print(F("insert the card in SD Slot of the Teensy 4.1"));
#endif
    setCursor_textGrid_small(2, 15);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("PLEASE ALSO CHECK:"));
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 17);
    display.print(F("codeberg.org/positionhigh/MicroDexed-touch/releases"));
    setCursor_textGrid_small(2, 18);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("and the FAQ for further information"));
    setCursor_textGrid_small(2, 19);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("DISCORD CHAT: "));
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("https://discord.gg/XCYk5P8GzF"));

    registerTouchHandler(handle_touchscreen_sd_content_not_found);
    TouchButton::drawButton(GRID.X[0], GRID.Y[5], PSTR("GO"), PSTR("MAIN"), TouchButton::BUTTON_NORMAL);
  }
  if (LCDML.FUNC_loop())
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      // nothing yet
    }
    if (e.pressed) {
      // nothing yet
    }
  }
  // ****** STABLE END *********
  if (LCDML.FUNC_close())
  {
    unregisterTouchHandler();
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

// ---- MIDI channels: the engines per MIDI channel and the setup (port/ENGINES_PLAN.md steps 4, 5c) ----
// A row per place an engine can be, each engine of this build in exactly one:
//   SEQ      in the setup, MIDI channel OFF: no MIDI input, the sequencer's
//            tracks play it
//   CH 1..16 in the setup, on that channel (a layer when several)
//   OMNI     in the setup, on OMNI
//   OFF      left out of the setup (engines.h, step 3): no MIDI, no
//            sequencer, not on the mixer, its mixer strip free for the
//            plugin slots
// Nothing of its own is saved: the engines' channels and setup flags
// (engines.json) as before. A plugin slot is listed while it holds a plugin
// (then it is in the setup: never on the OFF row). Right encoder: a row;
// push: the row's checkbox list of the engines, column-major in three
// columns ("[x] DX1": on this row; "[ ] MS1 (2)": where it is, greyed).
// Turn: the highlight; push: checked -> it moves to this row (from OFF:
// into the setup, refused with the reason while a plugin slot uses its
// mixer strip); unchecked -> to the OFF row (a plugin slot: refused, it is
// emptied on the Synth Plugins page). On the OMNI row the engines that
// don't take OMNI are greyed and can't be checked. The back push
// (ui_back()) or the list's [BACK] item closes the list. A long push on a
// row (not OFF): its engines to the OFF row (the plugin slots stay).

#define MBC_ROWS 19       // SEQ, channels 1..16, OMNI, OFF
#define MBC_ROW_SEQ 0
#define MBC_ROW_OMNI 17
#define MBC_ROW_OFF 18
#define MBC_Y0 1          // grid row of SEQ (OFF on 19: above the back button)
#define MBC_NAMES_X 7     // grid column of the names
#define MBC_NAMES_W 45    // their characters (to column 51)
#define MBC_HINT_Y 21     // the hints / message line, right of the back button
#define MBC_LIST_Y0 3     // the list's first grid row
#define MBC_LIST_ROWS 11  // per column
#define MBC_LIST_COLS 3
#define MBC_COL_W 16      // a column's characters
#define MBC_BACK_X 46     // [BACK], top right
static_assert(ENGINE_COUNT <= MBC_LIST_ROWS * MBC_LIST_COLS, "the list fits all engines");

static uint8_t mbc_row;     // the selected row
static uint8_t mbc_sel;     // the list's highlight: 0 [BACK], 1.. the engines
static bool mbc_list;       // the list is open
static uint32_t mbc_seen;   // mbc_state() when drawn
// the hint line's message (what a push or long push did, why it was
// refused), RAM2 on the Teensy (set in the page's setup)
struct mbc_msg_t {
  bool on;
  bool refused;   // red
  char text[44];
};
DMAMEM static mbc_msg_t mbc_msg;

// listed (rows and lists): every engine of this build, a plugin slot only
// while it holds a plugin
static FLASHMEM bool mbc_listed(uint8_t i)
{
  return engine_present(i) && (engine_get(i)->kind != ENGINE_PLUGIN || engine_enabled(i));
}

// the row an engine is on
static FLASHMEM uint8_t mbc_row_of(uint8_t i)
{
  if (!engine_enabled(i))
    return MBC_ROW_OFF;
  const uint8_t channel = engine_channel(i);
  return channel == MIDI_CHANNEL_OMNI ? MBC_ROW_OMNI : channel >= MIDI_CHANNEL_OFF || channel == 0 ? MBC_ROW_SEQ : channel;
}

static FLASHMEM bool mbc_on_row(uint8_t i, uint8_t row)
{
  return mbc_listed(i) && mbc_row_of(i) == row;
}

// the engines' rows, hashed: changed elsewhere (My Kontrol, MIDI, a loaded
// performance, the Synth Plugins page) -> redraw
static FLASHMEM uint32_t mbc_state(void)
{
  uint32_t h = 2166136261u;
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    h = (h ^ (mbc_listed(i) ? mbc_row_of(i) : 0xFE)) * 16777619u;
  return h;
}

// can be checked on this row: on the OMNI row only an engine whose channel
// rule takes OMNI
static FLASHMEM bool mbc_checkable(uint8_t i, uint8_t row)
{
  return row != MBC_ROW_OMNI || engine_takes_omni(i);
}

// the list's engines (table order); the count
static FLASHMEM uint8_t mbc_list_engines(uint8_t* list)
{
  uint8_t n = 0;
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    if (mbc_listed(i))
      list[n++] = i;
  return n;
}

// a row's name: "SEQ", "CH 5", "OMNI", "OFF" (short: "SEQ", "5", "OMN", "OFF")
static FLASHMEM void mbc_row_name(char* buf, size_t size, uint8_t row, bool short_form)
{
  if (row == MBC_ROW_SEQ)
    strcpy_P(buf, PSTR("SEQ"));
  else if (row == MBC_ROW_OMNI)
    strcpy_P(buf, short_form ? PSTR("OMN") : PSTR("OMNI"));
  else if (row == MBC_ROW_OFF)
    strcpy_P(buf, PSTR("OFF"));
  else
    snprintf_P(buf, size, short_form ? PSTR("%u") : PSTR("CH%2u"), row);
}

static FLASHMEM void mbc_spaces(uint8_t col, uint8_t to)
{
  while (col++ < to)
    display.print(F(" "));
}

static FLASHMEM void mbc_draw_row(uint8_t row)
{
  const bool sel = row == mbc_row;
  display.setTextSize(1);
  setCursor_textGrid_small(1, MBC_Y0 + row);
  if (sel)
    display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
  else
    display.setTextColor(row >= 1 && row <= 16 ? GREY2 : GREY1, COLOR_BACKGROUND);
  char name[6];
  mbc_row_name(name, sizeof name, row, false);
  display.print(name);
  if (sel)
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  mbc_spaces(strlen(name), 4);

  // the names, as many as fit, then "+N" (the OFF row's greyed: left out)
  uint8_t total = 0;
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    if (mbc_on_row(i, row))
      total++;
  setCursor_textGrid_small(MBC_NAMES_X, MBC_Y0 + row);
  uint8_t col = 0, k = 0;
  for (uint8_t i = 0; i < ENGINE_COUNT && k < total; i++) {
    if (!mbc_on_row(i, row))
      continue;
    const char* sname = engine_get(i)->short_name;
    const uint8_t len = strlen(sname);
    const uint8_t reserve = k + 1 < total ? 4 : 0;  // " +NN" for the rest
    if (col + (col ? 1 : 0) + len + reserve > MBC_NAMES_W)
      break;
    if (col) {
      display.print(F(" "));
      col++;
    }
    display.setTextColor(row == MBC_ROW_OFF ? GREY2 : sel ? COLOR_SYSTEXT : GREY1, COLOR_BACKGROUND);
    display.print(sname);
    col += len;
    k++;
  }
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  if (k < total) {
    char more[6];
    snprintf_P(more, sizeof more, PSTR(" +%u"), total - k);
    display.print(more);
    col += strlen(more);
  }
  mbc_spaces(col, MBC_NAMES_W);
}

static FLASHMEM void mbc_set_msg(bool refused)
{
  mbc_msg.on = true;
  mbc_msg.refused = refused;
}

// the line below the rows / the list: the message, the list's hints, else
// the OMNI warning, else the channels with a layer, else the rows' hints
static FLASHMEM void mbc_draw_hint_line(void)
{
  display.setTextSize(1);
  setCursor_textGrid_small(9, MBC_HINT_Y);
  uint8_t col = 9;
  if (mbc_msg.on) {
    display.setTextColor(mbc_msg.refused ? RED : COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(mbc_msg.text);
    col += strlen(mbc_msg.text);
  } else if (mbc_list) {
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(mbc_row == MBC_ROW_OFF ? F("PUSH: LEAVE OUT") : mbc_row == MBC_ROW_SEQ ? F("PUSH: HERE / OFF") : F("PUSH: HERE / SEQ"));
    col += mbc_row == MBC_ROW_OFF ? 15 : 16;
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("   BACK: DONE"));
    col += 13;
  } else {
    const uint8_t omni = count_omni();
    const uint8_t layers = omni ? 0 : count_midi_channel_duplicates(false);
    if (omni) {
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      display.print(F("WARNING: "));
      display.setTextColor(RED, COLOR_BACKGROUND);
      display.print(omni);
      display.print(omni == 1 ? F(" INSTRUMENT ON OMNI") : F(" INSTRUMENTS ON OMNI"));
      col += 9 + (omni < 10 ? 1 : 2) + (omni == 1 ? 19 : 20);
    } else if (layers) {
      // several engines on a channel: fine when done on purpose (a layer)
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(F("NOTICE: "));
      display.print(layers);
      display.print(layers == 1 ? F(" CHANNEL WITH A LAYER") : F(" CHANNELS WITH A LAYER"));
      col += 8 + (layers < 10 ? 1 : 2) + (layers == 1 ? 21 : 22);
    } else {
      display.setTextColor(GREY2, COLOR_BACKGROUND);
      display.print(F("PUSH: EDIT   LONG PUSH: ALL OFF"));
      col += 30;
    }
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  mbc_spaces(col, 53);
  helptext_r(mbc_list ? (mbc_row == MBC_ROW_OFF ? F("OUT") : mbc_row == MBC_ROW_SEQ ? F("HERE/OFF") : F("HERE/SEQ")) : F("OPEN"));
}

// the rows view or the list: everything above the back button
static FLASHMEM void mbc_clear(void)
{
  checkWebRemote();
  display.fillRect(0, 0, DISPLAY_WIDTH, MBC_HINT_Y * 10 - 6, COLOR_BACKGROUND);
}

static FLASHMEM void mbc_draw_rows(void)
{
  display.setTextSize(1);
  display.setCursor(CHAR_width_small, 1);   // the header above the SEQ row
  display.setTextColor(RED, COLOR_BACKGROUND);
  display.print(F("MIDI CHANNELS"));
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  display.setCursor(MBC_NAMES_X * CHAR_width_small + 12 * CHAR_width_small, 1);
  display.print(F("SEQ: SEQUENCER ONLY  OFF: OUT"));
  for (uint8_t row = 0; row < MBC_ROWS; row++)
    mbc_draw_row(row);
}

// one item of the list: "[x] DX1", "[ ] MS1 (2)"; k: its place (0..)
static FLASHMEM void mbc_draw_item(uint8_t k, uint8_t i, uint8_t n)
{
  const uint8_t rows = (n + MBC_LIST_COLS - 1) / MBC_LIST_COLS;   // column-major, as the rows
  const uint8_t x = 1 + (k / rows) * (MBC_COL_W + 1);
  const uint8_t y = MBC_LIST_Y0 + k % rows;
  const bool checked = mbc_on_row(i, mbc_row);
  const bool grey = !checked && !mbc_checkable(i, mbc_row);
  const bool sel = mbc_sel == k + 1;
  setCursor_textGrid_small(x, y);
  if (sel)
    display.setTextColor(COLOR_BACKGROUND, grey ? GREY2 : COLOR_SYSTEXT);
  else
    display.setTextColor(grey ? GREY3 : checked ? COLOR_SYSTEXT : GREY1, COLOR_BACKGROUND);
  display.print(checked ? F("[x] ") : F("[ ] "));
  const char* name = engine_get(i)->short_name;
  display.print(name);
  uint8_t col = 4 + strlen(name);
  display.setTextColor(grey ? GREY3 : GREY2, COLOR_BACKGROUND);
  mbc_spaces(col, 8);   // the rows in a column
  col = col < 8 ? 8 : col;
  if (!checked) {   // where it is now
    char row[6], where[8];
    mbc_row_name(row, sizeof row, mbc_row_of(i), true);
    snprintf_P(where, sizeof where, PSTR("(%s)"), row);
    display.print(where);
    col += strlen(where);
  }
  mbc_spaces(col, MBC_COL_W);
}

static FLASHMEM void mbc_draw_back(void)
{
  setCursor_textGrid_small(MBC_BACK_X, 1);
  display.setTextColor(mbc_sel == 0 ? COLOR_BACKGROUND : COLOR_SYSTEXT, mbc_sel == 0 ? COLOR_SYSTEXT : DX_DARKCYAN);
  display.print(F("[BACK]"));
}

static FLASHMEM void mbc_draw_list(void)
{
  display.setTextSize(1);
  setCursor_textGrid_small(1, 1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  char name[6];
  mbc_row_name(name, sizeof name, mbc_row, false);
  display.print(name);
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  display.print(mbc_row == MBC_ROW_OFF ? F("  [x]: LEFT OUT OF THE SETUP")
                : mbc_row == MBC_ROW_SEQ ? F("  [x]: THE SEQUENCER ONLY, NO MIDI IN")
                : mbc_row == MBC_ROW_OMNI ? F("  [x]: PLAYS ON OMNI")
                : F("  [x]: PLAYS ON THIS CHANNEL"));
  mbc_draw_back();
  uint8_t list[ENGINE_COUNT];
  const uint8_t n = mbc_list_engines(list);
  for (uint8_t k = 0; k < n; k++)
    mbc_draw_item(k, list[k], n);
  // below: what OFF and grey mean
  setCursor_textGrid_small(1, MBC_LIST_Y0 + MBC_LIST_ROWS + 1);
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  display.print(F("OFF: OUT OF THE SETUP: NO MIDI, NO SEQUENCER, NOT"));
  setCursor_textGrid_small(1, MBC_LIST_Y0 + MBC_LIST_ROWS + 2);
  display.print(F("ON THE MIXER (ITS STRIP FREE FOR THE PLUGIN SLOTS)"));
  setCursor_textGrid_small(1, MBC_LIST_Y0 + MBC_LIST_ROWS + 3);
  if (mbc_row == MBC_ROW_OMNI)
    display.print(F("GREY: PLAYS ITS OWN CHANNEL ONLY, NOT OMNI"));
}

static FLASHMEM void mbc_open_list(bool open)
{
  mbc_list = open;
  mbc_sel = 1;   // the first engine
  mbc_msg.on = false;
  mbc_clear();
  if (open)
    mbc_draw_list();
  else
    mbc_draw_rows();
  mbc_draw_hint_line();
}

// the highlighted engine, -1: [BACK] or none
static FLASHMEM int8_t mbc_selected(void)
{
  uint8_t list[ENGINE_COUNT];
  const uint8_t n = mbc_list_engines(list);
  return mbc_sel == 0 || mbc_sel > n ? -1 : (int8_t)list[mbc_sel - 1];
}

// an engine onto a row (the setup flag and the channel); false: refused,
// the message says why
static FLASHMEM bool mbc_move(uint8_t i, uint8_t row)
{
  if (row == MBC_ROW_OFF) {
    if (engine_get(i)->kind == ENGINE_PLUGIN) {   // out = empty: not from here
      snprintf_P(mbc_msg.text, sizeof mbc_msg.text, PSTR("%s: EMPTY IT ON THE SYNTH PLUGINS PAGE"),
                 engine_get(i)->short_name);
      mbc_set_msg(true);
      return false;
    }
    return engine_set_enabled(i, false);   // its channel stays
  }
  if (!engine_enabled(i) && !engine_set_enabled(i, true)) {
    const int8_t slot = engine_strip_user(i);
    if (slot >= 0) {   // a plugin slot uses its mixer strip
      const char* pl = engine_get(ENGINE_ROW_PL1 + slot)->short_name;
      snprintf_P(mbc_msg.text, sizeof mbc_msg.text, PSTR("%s USES ITS MIXER STRIP: EMPTY %s FIRST"), pl, pl);
      mbc_set_msg(true);
    }
    return false;
  }
  engine_set_channel(i, row == MBC_ROW_SEQ ? MIDI_CHANNEL_OFF : row == MBC_ROW_OMNI ? MIDI_CHANNEL_OMNI : row);
  return true;
}

// a push on the list's item: [BACK] closes, an engine moves here (checked);
// unchecked on a channel or OMNI it moves to SEQ (still played by the
// sequencer), unchecked on SEQ to the OFF row (out of the setup); on the
// OFF row a checked one stays
static FLASHMEM void mbc_push(void)
{
  if (mbc_sel == 0) {
    mbc_open_list(false);
    return;
  }
  const int8_t i = mbc_selected();
  if (i < 0)
    return;
  const bool had_msg = mbc_msg.on;
  mbc_msg.on = false;
  if (mbc_on_row(i, mbc_row)) {
    if (mbc_row == MBC_ROW_SEQ)
      mbc_move(i, MBC_ROW_OFF);
    else if (mbc_row != MBC_ROW_OFF)
      mbc_move(i, MBC_ROW_SEQ);
  } else if (mbc_checkable(i, mbc_row))
    mbc_move(i, mbc_row);
  if (mbc_msg.on || had_msg)
    mbc_draw_hint_line();
}

// a long push on a row (rows view): all its engines to the OFF row, the
// plugin slots stay (emptied on the Synth Plugins page); on the OFF row
// nothing. The hint line says how many
static FLASHMEM void mbc_row_off(void)
{
  if (mbc_row == MBC_ROW_OFF)
    return;
  uint8_t n = 0, kept = 0;
  for (uint8_t i = 0; i < ENGINE_COUNT; i++)
    if (mbc_on_row(i, mbc_row)) {
      if (engine_get(i)->kind == ENGINE_PLUGIN)
        kept++;
      else if (engine_set_enabled(i, false))
        n++;
    }
  char name[6];
  mbc_row_name(name, sizeof name, mbc_row, false);
  if (mbc_row >= 1 && mbc_row <= 16)
    snprintf_P(name, sizeof name, PSTR("CH %u"), mbc_row);
  size_t len;
  if (n || !kept)
    len = snprintf_P(mbc_msg.text, sizeof mbc_msg.text, n == 1 ? PSTR("%s: 1 ENGINE OFF") : PSTR("%s: %u ENGINES OFF"), name, n);
  else
    len = snprintf_P(mbc_msg.text, sizeof mbc_msg.text, PSTR("%s:"), name);
  if (kept && len < sizeof mbc_msg.text)
    snprintf_P(mbc_msg.text + len, sizeof mbc_msg.text - len, kept == 1 ? PSTR("%s1 PLUGIN SLOT KEPT") : PSTR("%s%u PLUGIN SLOTS KEPT"),
               n ? PSTR(", ") : PSTR(" "), kept);
  mbc_set_msg(false);
  mbc_draw_hint_line();   // (the rows are redrawn by the loop: the engines moved)
}

// the back push (ui_back()): the list open: closed, the page stays (true)
FLASHMEM bool UI_midi_channels_back(void)
{
  if (!mbc_list)
    return false;
  mbc_open_list(false);
  mbc_seen = mbc_state();
  return true;
}

FLASHMEM void UI_func_midi_channels(uint8_t param)
{
  if (LCDML.FUNC_setup())
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    LCDML.FUNC_setLoopInterval(100);  // the loop also without input: changes made elsewhere redrawn
    mbc_row = 1;   // channel 1
    mbc_msg.on = false;
    mbc_open_list(false);
    mbc_seen = mbc_state();
  }

  if (LCDML.FUNC_loop())
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    const uint8_t old_row = mbc_row, old_sel = mbc_sel;
    const bool was_list = mbc_list;

    if (!mbc_list) {
      if (e.turned)
        mbc_row = constrain(mbc_row + e.dir, 0, MBC_ROWS - 1);
      if (e.longPressed)
        mbc_row_off();
      else if (e.pressed)
        mbc_open_list(true);
    } else {
      uint8_t list[ENGINE_COUNT];
      const uint8_t n = mbc_list_engines(list);
      if (e.turned)
        mbc_sel = constrain(mbc_sel + e.dir, 0, n);
      if (e.pressed && !e.longPressed)
        mbc_push();
    }

    if (mbc_list != was_list) {
      mbc_seen = mbc_state();   // drawn in full just now
      return;
    }
    if (mbc_state() != mbc_seen) {   // changed here or elsewhere: all again
      mbc_seen = mbc_state();
      if (mbc_list) {
        uint8_t list[ENGINE_COUNT];
        const uint8_t n = mbc_list_engines(list);
        if (mbc_sel > n)
          mbc_sel = n;
        mbc_clear();   // the number of engines may have changed
        mbc_draw_list();
      } else
        for (uint8_t r = 0; r < MBC_ROWS; r++)
          mbc_draw_row(r);
      mbc_draw_hint_line();
    }
    else if (!mbc_list && old_row != mbc_row) {
      mbc_draw_row(old_row);
      mbc_draw_row(mbc_row);
      if (mbc_msg.on) {   // the message was about the row before
        mbc_msg.on = false;
        mbc_draw_hint_line();
      }
    }
    else if (mbc_list && old_sel != mbc_sel) {
      uint8_t list[ENGINE_COUNT];
      const uint8_t n = mbc_list_engines(list);
      for (uint8_t k = 0; k < n; k++)
        if (k + 1 == old_sel || k + 1 == mbc_sel)
          mbc_draw_item(k, list[k], n);
      mbc_draw_back();
      if (mbc_msg.on) {   // the message was about the engine before
        mbc_msg.on = false;
        mbc_draw_hint_line();
      }
    }
  }

  if (LCDML.FUNC_close())
  {
    mbc_list = false;
    check_and_confirm_midi_channels = false;
    encoderDir[ENC_R].reset();
    helptext_r("");
    display.fillScreen(COLOR_BACKGROUND);
  }
}




// 1 = Sequencer. 2, 4, 9 and 11 were the pages of the old sequencers (Pattern
// Editor, Tracker, Live Sequencer, Chord Arranger): saved settings with them
// open the Sequencer, the selection skips them.
FLASHMEM static bool startup_page_is_old(uint8_t v) { return v == 2 || v == 4 || v == 9 || v == 11; }

FLASHMEM static const char* startup_page_name(uint8_t v)
{
  switch (v) {
  case 0: return PSTR("DX VOICE SEL.");
  case 3: return PSTR("MICROSYNTH");
  case 5: return PSTR("MULTISAMPLE");
  case 6: return PSTR("EPIANO");
  case 7: return PSTR("BRAIDS");
  case 8: return PSTR("MASTER MIXER");
  case 10: return PSTR("MAIN MENU");
  case 12: return PSTR("NOISEMAKER");
  case 50: return PSTR("SYSTEM INFO");
  default: return PSTR("SEQUENCER");
  }
}

FLASHMEM static void startup_page_step(int8_t dir)
{
  uint8_t& sp = configuration.sys.load_at_startup_page;
  if (startup_page_is_old(sp)) sp = 1;
  if (dir > 0) {
    if (sp >= 12) sp = 50;                                 // the system info page is the last one
    else do sp++; while (startup_page_is_old(sp));
  }
  else if (sp > 12) sp = 12;
  else if (sp > 0) do sp--; while (startup_page_is_old(sp));
}

// the two lines under the list: the boot screen in small, in the selected colors;
// RANDOM: a square of each scheme
FLASHMEM static void sys_boot_colors_preview()
{
  constexpr int16_t X = 2 * CHAR_width_small, Y = 18 * (CHAR_height_small + 2), Y2 = Y + CHAR_height_small + 2;
  const uint8_t n = configuration.sys.boot_colors;
  if (n == 0) {
    pk_text(X, Y, PSTR("OTHER COLORS AT EACH START, ONE OF THESE:"), 41, GREY1, COLOR_BACKGROUND);
    for (uint8_t i = 1; boot_colors_name(i) != nullptr; i++) {
      pk_fill(X + (i - 1) * 14, Y2, 6, 8, boot_colors_get(i, 0));
      pk_fill(X + (i - 1) * 14 + 6, Y2, 5, 8, boot_colors_get(i, i == 1 ? 3 : 1));
    }
    return;
  }
  auto part = [&](uint8_t column, const char* text, uint8_t color) {
    pk_text(X + column * CHAR_width_small, Y, text, strlen(text), boot_colors_get(n, color), COLOR_BACKGROUND);
  };
  part(0, "WELCOME TO", 0);
  part(11, "*4", 2);
  part(14, "MICRODEXED", 1);
  part(25, "7%", 2);
  part(28, "LOADING", 3);
  part(36, "SAMPLES", 5);
  part(44, "61%", 4);
  for (uint8_t i = 0; i < 47; i++)                         // the bar, its head light
    pk_fill(X + i * 6, Y2, 5, 8, boot_colors_get(n, i < 28 ? 3 : i == 28 ? 4 : 8));
}

FLASHMEM void _system_settings_long_help_texts()
{
  static uint8_t previous_select_menu = 255;
  const uint8_t sel = sys_row_to_item(generic_temp_select_menu);   // the item

  //Exit if the selected menu item is unchanged
  if (generic_temp_select_menu != previous_select_menu) {
    previous_select_menu = generic_temp_select_menu;
  }
  else {
    if (sel != 9 && sel != SYS_ITEM_START_PERF && sel != SYS_ITEM_BOOT_COLORS)
      return;
  }

  setCursor_textGrid_small(2, 18);
  print_empty_spaces(47, 1);
  setCursor_textGrid_small(2, 19);
  print_empty_spaces(47, 1);

  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 18);

  if (sel == SYS_ITEM_START_PERF) {
    display.print(F("THE PERFORMANCE LOADED AT POWER ON: "));
    const uint8_t n = configuration.sys.load_at_startup_performance;
    setCursor_textGrid_small(2, 19);
    if (n > PERFORMANCE_NUM_MAX) display.print(F("THE ONE THAT WAS LOADED LAST"));
    else if (check_sd_performance_exists(n)) {
      seq.name_temp[0] = '\0';
      get_sd_performance_name_json(n);
      display.print(seq.name_temp[0] ? seq.name_temp : "- NO NAME -");
    }
    else display.print(F("- EMPTY SLOT -"));
  }
  else if (sel == SYS_ITEM_START_PAGE) {
    display.print(F("THE PAGE SHOWN AT POWER ON"));
  }
  else if (sel == SYS_ITEM_MONO) {
    display.print(F("MONO: BOTH SIDES MIXED, ON BOTH OUTPUTS OR ON"));
    setCursor_textGrid_small(2, 19);
    display.print(F("THE RIGHT (R) OR THE LEFT (L) ONE ONLY"));
  }
  else if (sel == SYS_ITEM_BOOT_COLORS) {
    sys_boot_colors_preview();
  }
  else if (sel == SYS_ITEM_KEYB_POLY) {
    display.print(F("NOTES AT THE SAME TIME ON THE TOUCH KEYBOARD."));
    setCursor_textGrid_small(2, 19);
#if defined CAPACITIVE_TOUCH_DISPLAY
    display.print(F("THIS TOUCH SCREEN CAN SEE 2 FINGERS"));
#elif defined RA_DISPLAY
    display.print(F("THIS TOUCH SCREEN CAN SEE 4 FINGERS AND MORE"));
#elif !defined MDT_CIRCLE
    display.print(F("THIS TOUCH SCREEN CAN SEE 1 FINGER ONLY"));
#endif
  }
  else if (sel == SYS_ITEM_FAVORITES) {
    display.print(F("WHICH VOICES THE VOICE SELECT PAGE STEPS"));
    setCursor_textGrid_small(2, 19);
    display.print(F("THROUGH: ALL, FAVORITES, OTHERS, RANDOM"));
  }
  else if (sel == 8) {
    setCursor_textGrid_small(2, 18);
    display.print(F("DEFAULT VALUE IS 183. DO NOT TOUCH UNLESS YOUR "));
    setCursor_textGrid_small(2, 19);
    display.print(F("DISPLAY IS UNCOMMON. RESULTS VARY WITH RUNTIME!"));
  }

  else if (sel == 9) {

    if (MicroDexed[0]->getEngineType() == 0)
    {
      setCursor_textGrid_small(2, 18);
      display.print(F("MODERN: THIS IS THE ORIGINAL 24-BIT MUSIC-     "));
      setCursor_textGrid_small(2, 19);
      display.print(F("SYNTHESIZER-FOR-ANDROID IMPLEMENTATION         "));
    }
    else if (MicroDexed[0]->getEngineType() == 1)
    {
      setCursor_textGrid_small(2, 18);
      display.print(F("MARK I: BASED ON THE OPL SERIES BUT AT A HIGHER"));
      setCursor_textGrid_small(2, 19);
      display.print(F("RESOLUTION. TARGET IS TO BE CLOSEST TO REAL DX7"));
    }
    else if (MicroDexed[0]->getEngineType() == 2)
    {
      setCursor_textGrid_small(2, 18);
      display.print(F("OPL: THIS IS AN EXPERIMENTAL IMPLEMENTATION OF "));
      setCursor_textGrid_small(2, 19);
      display.print(F("THE REVERSED ENGINEERED OPL FAMILY CHIPS, 8-BIT"));
    }
  }
  else if (sel == 10) {
    setCursor_textGrid_small(2, 18);
    display.print(F("ENABLE TO SKIP WARNINGS ABOUT DUPLICATE MIDI-  "));
    setCursor_textGrid_small(2, 19);
    display.print(F("CHANNELS OR MIDI SYNC IS SET TO EXTERNAL SOURCE"));
  }

  else if (sel == 11) {
    setCursor_textGrid_small(2, 18);
    display.print(F("TRANSMIT SYSEX WHEN CHANGING DEXED VOICE OR ROM"));
    setCursor_textGrid_small(2, 19);
    print_empty_spaces(47, 1);
  }

  else if (sel == 12) {
    setCursor_textGrid_small(2, 18);
    display.print(F("TRANSMIT MIDI CC ON VOICE CHANGE & STARTUP"));
    setCursor_textGrid_small(2, 19);
    print_empty_spaces(47, 1);
  }
  else if (sel == 14 || sel == 15) {
    setCursor_textGrid_small(2, 18);
    display.print(F("SET ENCODER RGB COLORS FOR DEFAULT AND"));
    setCursor_textGrid_small(2, 19);
    display.print(F("EDIT/ACTIVATED MODE"));
  }
  else if (sel == 34) {
    setCursor_textGrid_small(2, 18);
    display.print(F("GLOBAL BRIGHTNESS FOR BOTH LED RINGS"));
    setCursor_textGrid_small(2, 19);
    display.print(F("OFF = RINGS DISABLED "));
  }
#ifdef NEW_INTERFACE
  else if (sel == 36) {
    setCursor_textGrid_small(2, 18);
    display.print(F("TRACK CENTRED MAIN PAGE INSTEAD OF THE MENU."));
    setCursor_textGrid_small(2, 19);
    display.print(F("CHANGES WHEN YOU LEAVE THIS PAGE."));
  }
#endif
#ifdef GALACTIC_REVERBS
  else if (sel == SYS_ITEM_REVERB_TYPE) {
    setCursor_textGrid_small(2, 18);
    display.print(F("PLATE OR GALACTIC 1-3. SAVED WITH PERFORMANCE."));
    setCursor_textGrid_small(2, 19);
#if defined(MDT_CIRCLE)
    display.print(F("SETTINGS: MASTER EFFECTS > DELAY+REVERB.      "));
#else
    display.print(F("GALACTIC NEEDS PSRAM. SETTINGS: MASTER EFFECTS"));
#endif
  }
#endif
}

#if defined (RGB_ENCODERS) && defined (MCP_23008) || defined (RGB_ENCODERS) && defined (MCP_23017) 

extern void set_custom_enc_colors();
#endif

FLASHMEM void _render_rgb_enc_preview_system_settings(uint8_t line, uint8_t value)
{
  bool red, green, blue;
  red = bitRead(value, 0);
  green = bitRead(value, 1);
  blue = bitRead(value, 2);
  checkWebRemote();
  display.fillRect(280, 10 * (line), 16, 8, RGB24toRGB565(red * 254, green * 254, blue * 254));
  display.console = false;

#if defined (RGB_ENCODERS) && defined (MCP_23008) || defined (RGB_ENCODERS) && defined (MCP_23017) 

  set_custom_enc_colors();
#endif

}

FLASHMEM void _render_misc_settings(uint8_t scroll_position, uint8_t total_menu_items)
{
  const uint8_t max_visible_settings = SYS_LINES;
  const uint8_t LABEL_WIDTH = 42;
  const uint8_t VALUE_WIDTH = 8;

#if defined LED_RINGS
  const uint8_t PREVIEW_COL = 36;
#endif

  auto left_justify = [](char* dst, const char* src, uint8_t width) {
    uint8_t len = strlen(src);
    if (len > width) len = width;
    memcpy(dst, src, len);
    if (len < width) memset(dst + len, ' ', width - len);
    };

#if defined LED_RINGS
  auto schemeIndexFor = [](int idx) -> int {
    if (idx == 25 || idx == 26) return 24;
    if (idx == 28 || idx == 29) return 27;
    if (idx == 31 || idx == 32) return 30;
    return -1;
    };
#endif

#if defined LED_RINGS
  auto drawSchemePreview = [&](int schemeIdx, int line) {
    uint16_t preview_x = PREVIEW_COL * CHAR_width_small;
    uint16_t preview_y = line * 10;
    display.fillRect(preview_x, preview_y, 4 * CHAR_width_small, 7, COLOR_BACKGROUND);

    uint8_t ring = 0;
    uint8_t scheme, custom_start, custom_end;
    switch (schemeIdx) {
    case 24:
      ring = 0;
      scheme = configuration.sys.left_volume_color_scheme;
      custom_start = configuration.sys.left_volume_custom_start;
      custom_end = configuration.sys.left_volume_custom_end;
      break;
    case 27:
      ring = 0;
      scheme = configuration.sys.left_seq_color_scheme;
      custom_start = configuration.sys.left_seq_custom_start;
      custom_end = configuration.sys.left_seq_custom_end;
      break;
    case 30:
      ring = 1;
      scheme = configuration.sys.right_edit_color_scheme;
      custom_start = configuration.sys.right_edit_custom_start;
      custom_end = configuration.sys.right_edit_custom_end;
      break;
    default: return;
    }
    draw_led_gradient_preview(ring, preview_x, preview_y, 4 * CHAR_width_small, 7,
      scheme, custom_start, custom_end,
      configuration.sys.led_brightness_gradient);
    };
#endif

  auto render_label = [&](uint8_t setting_index, uint8_t line) {
    setCursor_textGrid_small(2, line);
    char label[LABEL_WIDTH + 1];
    memset(label, ' ', LABEL_WIDTH);
    label[LABEL_WIDTH] = '\0';

    const __FlashStringHelper* base = nullptr;
    switch (setting_index) {
    case SYS_ITEM_START_PERF: base = F("STARTUP PERFORMANCE"); break;
    case SYS_ITEM_START_PAGE: base = F("STARTUP PAGE"); break;
    case SYS_ITEM_MONO: base = F("STEREO / MONO"); break;
    case SYS_ITEM_FAVORITES: base = F("VOICE SELECT SHOWS"); break;
    case SYS_ITEM_BOOT_COLORS: base = F("BOOT SCREEN COLORS"); break;
    case SYS_ITEM_KEYB_POLY: base = F("KEYBOARD POLYPHONY"); break;
    case 0:  base = F("GAMEPAD/NATIVE KEY SPEED"); break;
    case 1:  base = F("SCREENSAVER START"); break;
    case 2:  base = F("SCREENSAVER MODE"); break;
    case 3:  base = F("DISPLAY ROTATION"); break;
    case 4:  base = F("TOUCH SCREEN ROTATION"); break;
    case 5:  base = F("SWAP ENCODER DIRECTION (A/B PINS)"); break;
    case 6:  base = F("SKIP BOOT ANIMATION"); break;
    case 7:  base = F("INVERT COLORS (EXPERIMENTAL)"); break;
    case 8:  base = F("DISPLAY BRIGHTNESS"); break;
    case 9:  base = F("DEXED ENGINE"); break;
    case 10: base = F("SKIP MIDI CHANNEL & MIDI SYNC WARNINGS"); break;
    case 11: base = F("SEND SYSEX ON VOICE CHANGE"); break;
    case 12: base = F("SEND MIDI CC DUMPS"); break;
    case 13: base = F("SWAP MIDI ACTIVITY LEDS"); break;
    case 14: base = F("RGB ENCODER DEFAULT COLOR"); break;
    case 15: base = F("RGB ENCODER EDITOR COLOR"); break;
    case 16: base = F("ANALOG VOLUME CONTROL"); break;
    case 17: base = F("EXT. SUSTAIN PEDAL/DAMPER"); break;
    case 18: base = F("EXTERNAL CV CLOCK INPUT"); break;
    case 19: base = F("MIDI INPUT CC -> CV2 [B]"); break;
    case 20: base = F("MIDI INPUT CC -> CV4 [D]"); break;
    case 21: base = F("NOTE TRANSPOSE -> CV1 [A]"); break;
    case 22: base = F("CV STANDARD RANGE"); break;
    case 23: base = F("LED RING EDIT MODE OFFSET"); break;
    case 24: base = F("LEFT RING: VOLUME COLOR"); break;
    case 25: base = F("LEFT RING: VOL CUSTOM START"); break;
    case 26: base = F("LEFT RING: VOL CUSTOM END"); break;
    case 27: base = F("LEFT: SEQ STEP COLOR"); break;
    case 28: base = F("LEFT: SEQ STEP CUSTOM START"); break;
    case 29: base = F("LEFT: SEQ STEP CUSTOM END"); break;
    case 30: base = F("RIGHT: EDIT MODE COLOR"); break;
    case 31: base = F("RIGHT: EDIT CUSTOM START"); break;
    case 32: base = F("RIGHT: EDIT CUSTOM END"); break;
    case 33: base = F("LED BRIGHTNESS GRADIENT"); break;
    case 34: base = F("GLOBAL LED RING BRIGHTNESS"); break;
    case 35: base = F("XIAO BLUETOOTH BRIDGE"); break;
#ifdef NEW_INTERFACE
    case 36: base = F("NEW TRACK INTERFACE"); break;
#endif
#ifdef GALACTIC_REVERBS
    case SYS_ITEM_REVERB_TYPE: base = F("MASTER REVERB TYPE"); break;
#endif

    }

    uint8_t base_len = 0;
    if (base) {
      base_len = strlen_P((PGM_P)base);
      if (base_len > LABEL_WIDTH) base_len = LABEL_WIDTH;
      memcpy_P(label, (PGM_P)base, base_len);
    }

    bool append_na = false;
    switch (setting_index) {
    case 3: case 4:
#if defined ESP_DISPLAY
      append_na = true;
#endif
      break;
    case 14: case 15:
#ifndef RGB_ENCODERS
      append_na = true;
#endif
      break;
    case 16: case 17: case 18: case 19: case 20: case 21: case 22:
#ifndef MCP_CV
      append_na = true;
#endif
      break;
    case 23: case 24: case 25: case 26: case 27: case 28: case 29: case 30: case 31: case 32: case 33: case 34:
#if !(defined(LED_RINGS) || defined(LED_DEBUG))
      append_na = true;
#endif
      break;
    }
    if (append_na) {
      const char na[] = " [NA]";
      uint8_t na_len = sizeof(na) - 1;
      uint8_t available = LABEL_WIDTH - na_len;
      if (base_len > available) {
        base_len = available;
        memcpy_P(label, (PGM_P)base, base_len);
      }
      memcpy(label + base_len, na, na_len);
    }
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(label);
    };

  auto render_value = [&](uint8_t setting_index, uint8_t line) {
    setModeColor(sys_item_to_row(setting_index));          // (the selection is a row)
    setCursor_textGrid_small(42, line);

    char val_buf[VALUE_WIDTH + 1];
    memset(val_buf, ' ', VALUE_WIDTH);
    val_buf[VALUE_WIDTH] = '\0';

    if (setting_index >= SYS_ITEM_START) {                 // these need more room
      char tmp[15];
      setCursor_textGrid_small(36, line);
      if (setting_index == SYS_ITEM_START_PERF) {
        if (configuration.sys.load_at_startup_performance > PERFORMANCE_NUM_MAX) strcpy_P(tmp, PSTR("LAST"));
        else snprintf(tmp, sizeof(tmp), PSTR("%02d"), configuration.sys.load_at_startup_performance);
      }
      else if (setting_index == SYS_ITEM_START_PAGE) strlcpy(tmp, startup_page_name(configuration.sys.load_at_startup_page), sizeof(tmp));
      else if (setting_index == SYS_ITEM_BOOT_COLORS) strlcpy(tmp, boot_colors_name(configuration.sys.boot_colors), sizeof(tmp));
      else if (setting_index == SYS_ITEM_KEYB_POLY) {
        if (configuration.sys.keyboard_poly == 1) strcpy_P(tmp, PSTR("MONO"));
        else snprintf_P(tmp, sizeof(tmp), PSTR("%d NOTES"), configuration.sys.keyboard_poly);
      }
      else if (setting_index == SYS_ITEM_MONO)
        strcpy_P(tmp, configuration.sys.mono == 0 ? PSTR("STEREO") : configuration.sys.mono == 1 ? PSTR("MONO") : configuration.sys.mono == 2 ? PSTR("MONO R") : PSTR("MONO L"));
      else
        strcpy_P(tmp, configuration.sys.favorites == 0 ? PSTR("ALL") : configuration.sys.favorites == 1 ? PSTR("FAVORITES") : configuration.sys.favorites == 2 ? PSTR("NON-FAVORITES") : PSTR("RANDOM NON-FAV"));
      display.printf(PSTR("%-14s"), tmp);
      return;
    }

    switch (setting_index) {
    case 0: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%3dms"), configuration.sys.gamepad_speed);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 1: {
      uint8_t start = configuration.sys.screen_saver_start;
      char tmp[VALUE_WIDTH + 1];
      const char* unit = (start > 1) ? PSTR("MINS") : PSTR("MIN ");
      if (start < 10) {
        snprintf(tmp, sizeof(tmp), PSTR("%02d %s"), start, unit);
      }
      else {
        snprintf(tmp, sizeof(tmp), PSTR("%02d %s"), start, unit);
      }
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 2: {
      const char* mode_str = "";
      switch (configuration.sys.screen_saver_mode) {
      case ScreenSaver::RANDOM:      mode_str = "RANDOM  "; break;
      case ScreenSaver::QIX:         mode_str = "QIX     "; break;
      case ScreenSaver::CUBE:        mode_str = "CUBE    "; break;
      case ScreenSaver::SWARM:       mode_str = "SWARM   "; break;
      case ScreenSaver::TERRAIN:     mode_str = "TERRAIN "; break;
      case ScreenSaver::GAMEOFLIFE:  mode_str = "GO LIFE "; break;
      case ScreenSaver::CM5_I:       mode_str = "CM5 I   "; break;
      case ScreenSaver::CM5_II:      mode_str = "CM5 II  "; break;
      case ScreenSaver::BLACKSCREEN: mode_str = "BLACK   "; break;
      case ScreenSaver::DISABLED:    mode_str = "OFF     "; break;
      default:                       mode_str = PSTR("ERROR   "); break;
      }
      left_justify(val_buf, mode_str, VALUE_WIDTH);
      break;
    }
    case 3: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%02d"), configuration.sys.display_rotation);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 4: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%02d"), configuration.sys.touch_rotation);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 5: {
      const char* str = configuration.sys.reverse_encoder_pins ? PSTR("ON ") : PSTR("OFF");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 6: {
      const char* str = configuration.sys.boot_anim_skip ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 7: {
      const char* str = configuration.sys.invert_colors ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 8: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%3d"), configuration.sys.brightness);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 9: {
      uint8_t engine = MicroDexed[0]->getEngineType();
      const char* e_str = (engine == 0) ? PSTR("MSFA   ") : (engine == 1) ? PSTR("MK-I   ") : PSTR("OPL    ");
      left_justify(val_buf, e_str, VALUE_WIDTH);
      break;
    }
    case 10: {
      const char* str = configuration.sys.skip_midi_channel_warning ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 11: {
      const char* str = configuration.sys.send_sysex_on_voice_change ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 12: {
      const char* str = configuration.sys.send_midi_cc ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 13: {
      const char* str = configuration.sys.swap_midi_leds ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 14:
    case 15: {
      uint8_t color = (setting_index == 14) ? configuration.sys.rgb_enc_color_def
        : configuration.sys.rgb_enc_color_sel;
      char num[4];
      snprintf(num, sizeof(num), PSTR("%02d"), color);
      uint8_t num_len = strlen(num);
      display.print(num);
      if (num_len < VALUE_WIDTH) {
        char spaces[VALUE_WIDTH + 1];
        memset(spaces, ' ', VALUE_WIDTH - num_len);
        spaces[VALUE_WIDTH - num_len] = '\0';
        display.print(spaces);
      }
      setCursor_textGrid_small(42 + num_len, line);
      _render_rgb_enc_preview_system_settings(line, color);
      return;
    }
    case 16: {
      const char* str = configuration.sys.vol_control ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 17: {
      const char* str = configuration.sys.sus_pedal ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 18: {
      const char* str = configuration.sys.ext_clock ? PSTR("YES") : PSTR("NO ");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 19: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%02d"), configuration.sys.dac_cv_2);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 20: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%02d"), configuration.sys.dac_cv_4);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 21: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%02d"), configuration.sys.dac_cv_transpose);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
    case 22: {
      const char* str = configuration.sys.dac_5v ? PSTR("0-5V ") : PSTR("0-10V");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
    case 23: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%2d"), configuration.sys.led_ring_start_offset);
      left_justify(val_buf, tmp, VALUE_WIDTH);
      break;
    }
#if defined LED_RINGS
    case 24:
    case 27:
    case 30: {
      const char* name = scheme_names[
        (setting_index == 24) ? configuration.sys.left_volume_color_scheme :
          (setting_index == 27) ? configuration.sys.left_seq_color_scheme :
          configuration.sys.right_edit_color_scheme
      ];
      left_justify(val_buf, name, VALUE_WIDTH);

      uint8_t ring = 0;
      uint8_t scheme, custom_start, custom_end;
      if (setting_index == 24) {
        ring = 0;
        scheme = configuration.sys.left_volume_color_scheme;
        custom_start = configuration.sys.left_volume_custom_start;
        custom_end = configuration.sys.left_volume_custom_end;
      }
      else if (setting_index == 27) {
        ring = 0;
        scheme = configuration.sys.left_seq_color_scheme;
        custom_start = configuration.sys.left_seq_custom_start;
        custom_end = configuration.sys.left_seq_custom_end;
      }
      else { // 30
        ring = 1;
        scheme = configuration.sys.right_edit_color_scheme;
        custom_start = configuration.sys.right_edit_custom_start;
        custom_end = configuration.sys.right_edit_custom_end;
      }
      uint16_t preview_x = PREVIEW_COL * CHAR_width_small;
      uint16_t preview_y = line * 10;
      display.fillRect(preview_x, preview_y, 4 * CHAR_width_small, 7, COLOR_BACKGROUND);
      draw_led_gradient_preview(ring, preview_x, preview_y, 4 * CHAR_width_small, 7,
        scheme, custom_start, custom_end,
        configuration.sys.led_brightness_gradient);
      break;
    }
    case 25:
    case 26:
    case 28:
    case 29:
    case 31:
    case 32: {
      int value;
      if (setting_index == 25) value = configuration.sys.left_volume_custom_start;
      else if (setting_index == 26) value = configuration.sys.left_volume_custom_end;
      else if (setting_index == 28) value = configuration.sys.left_seq_custom_start;
      else if (setting_index == 29) value = configuration.sys.left_seq_custom_end;
      else if (setting_index == 31) value = configuration.sys.right_edit_custom_start;
      else                          value = configuration.sys.right_edit_custom_end;

      char tmp[VALUE_WIDTH + 1];
      if (value <= 100) {
        snprintf(tmp, sizeof(tmp), PSTR("%3d"), value);          // hue
      }
      else {
        snprintf(tmp, sizeof(tmp), PSTR("G%02d"), value - 101);  // greyscale
      }
      left_justify(val_buf, tmp, VALUE_WIDTH);

      uint16_t preview_x = PREVIEW_COL * CHAR_width_small;
      uint16_t preview_y = line * 10;
      display.fillRect(preview_x, preview_y, 4 * CHAR_width_small, 7, COLOR_BACKGROUND);

      uint8_t r, g, b;
      custom_value_to_rgb((uint8_t)value, r, g, b);
      display.fillRect(preview_x, preview_y, 4 * CHAR_width_small, 7,
        RGB24toRGB565(r, g, b));

      int schemeIdx = schemeIndexFor(setting_index);
      if (schemeIdx >= 0) {
        int schemeLine = SYS_TOP + (sys_item_to_row(schemeIdx) - scroll_position);
        if (schemeLine >= SYS_TOP && schemeLine < SYS_TOP + max_visible_settings) {
          drawSchemePreview(schemeIdx, schemeLine);
        }
      }
      break;
    }
    case 33: {
      char tmp[VALUE_WIDTH + 1];
      snprintf(tmp, sizeof(tmp), PSTR("%3d"), configuration.sys.led_brightness_gradient);
      left_justify(val_buf, tmp, VALUE_WIDTH);

      uint16_t preview_x = PREVIEW_COL * CHAR_width_small;
      uint16_t preview_y = line * 10;
      display.fillRect(preview_x, preview_y, 4 * CHAR_width_small, 7, COLOR_BACKGROUND);
      uint8_t grad = configuration.sys.led_brightness_gradient;
      for (uint16_t px = 0; px < 4 * CHAR_width_small; px++) {
        float pos = (float)px / (4 * CHAR_width_small - 1);
        uint8_t ledIdx = (uint8_t)(pos * 23.0f);
        float factor = get_led_brightness_factor(ledIdx, grad);
        uint8_t val = (uint8_t)(255 * factor);
        uint16_t color = RGB24toRGB565(val, val, val);
        display.drawLine(preview_x + px, preview_y, preview_x + px, preview_y + 7, color);
      }

      // Redraw visible scheme previews (24,27,30)
      int schemeLines[3] = { 24, 27, 30 };
      for (int i = 0; i < 3; i++) {
        int idx = schemeLines[i];
        int lineIdx = SYS_TOP + (sys_item_to_row(idx) - scroll_position);
        if (lineIdx >= SYS_TOP && lineIdx < SYS_TOP + max_visible_settings) {
          drawSchemePreview(idx, lineIdx);
        }
      }
      break;
    }
    case 34: {
      const char* str;
      switch (configuration.sys.led_brightness) {
      case 0:  str = "OFF "; break;
      case 1:  str = "LOW "; break;
      case 2:  str = "MID "; break;
      case 3:  str = "HIGH"; break;
      default: str = PSTR("??? "); break;
      }
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }

#endif


    case 35: {
      const char* str = configuration.sys.bluetooth_enabled ? PSTR("ON ") : PSTR("OFF");
      left_justify(val_buf, str, VALUE_WIDTH);
      break;
    }
#ifdef NEW_INTERFACE
    case 36: {
      left_justify(val_buf, configuration.sys.new_interface ? PSTR("ON ") : PSTR("OFF"), VALUE_WIDTH);
      break;
    }
#endif
#ifdef GALACTIC_REVERBS
    case SYS_ITEM_REVERB_TYPE: {
      static const char* const names[] = { "PLATE", "GALACTIC", "GALACT 2", "GALACT 3" };
      left_justify(val_buf, names[configuration.fx.reverb_type <= REVERB_TYPE_MAX ? configuration.fx.reverb_type : 0], VALUE_WIDTH);
      break;
    }
#endif


    } // end switch

    display.print(val_buf);
    };

  if (scroll_position != previous_scroll_position) {
    for (uint8_t i = 0; i < max_visible_settings; i++) {
      uint8_t idx = scroll_position + i;
      if (idx >= total_menu_items) break;
      render_label(sys_row_to_item(idx), SYS_TOP + i);
#if defined ESP_DISPLAY
      delay(1);
#endif
    }
  }

  for (uint8_t i = 0; i < max_visible_settings; i++) {
    uint8_t idx = scroll_position + i;
    if (idx >= total_menu_items) break;
    if (menu_item_check(idx) || scroll_position != previous_scroll_position) {
      render_value(sys_row_to_item(idx), SYS_TOP + i);
    }
  }

  if (scroll_position != previous_scroll_position)
    previous_scroll_position = scroll_position;

  pk_scrollbar(DISPLAY_WIDTH - 5, SYS_TOP * 10, SYS_LINES * 10, total_menu_items, SYS_LINES, scroll_position);
  _system_settings_long_help_texts();
}

DMAMEM static uint8_t sys_scroll;               // the first row shown

// the scroll position that shows the selected row
FLASHMEM static void sys_scroll_to_selection()
{
  if (generic_temp_select_menu < sys_scroll) sys_scroll = generic_temp_select_menu;
  else if (generic_temp_select_menu >= sys_scroll + SYS_LINES) sys_scroll = generic_temp_select_menu - SYS_LINES + 1;
}

FLASHMEM static void sys_draw_buttons()
{
  TouchButton::drawButton(GRID.X[1], GRID.Y[5], PSTR("PAGE"), PSTR("UP"), TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("PAGE"), PSTR("DN"), TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[3], GRID.Y[5], "", "-", TouchButton::BUTTON_ACTIVE);
  TouchButton::drawButton(GRID.X[4], GRID.Y[5], "", "+", TouchButton::BUTTON_ACTIVE);
  TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("TOUCH"), PSTR("TEST"), TouchButton::BUTTON_NORMAL);
}

// tap a row: select it, - / +: change its value
FLASHMEM static void handle_touchscreen_system_settings()
{
  int16_t x, y;
  if (!pk_tap(x, y)) return;
  const int row = sys_scroll + (y - SYS_TOP * 10) / 10;
  if (y >= SYS_TOP * 10 && y < (SYS_TOP + SYS_LINES) * 10) {
    if (row >= SYS_ROW_COUNT) return;
    global_edit_state = false;
    generic_temp_select_menu = row;
  }
  else if (pk_on_button(x, y, 1, 5) || pk_on_button(x, y, 2, 5)) {
    global_edit_state = false;
    generic_temp_select_menu = constrain((int)generic_temp_select_menu + (x < GRID.X[2] ? -SYS_LINES : SYS_LINES), 0, SYS_ROW_COUNT - 1);
  }
  else if (pk_on_button(x, y, 3, 5) || pk_on_button(x, y, 4, 5)) {
    global_edit_state = true;
    if (x < GRID.X[4]) {
      encoderDir[ENC_R].Up(true);
      LCDML.BT_up();
    }
    else {
      encoderDir[ENC_R].Down(true);
      LCDML.BT_down();
    }
    return;
  }
  else if (pk_on_button(x, y, 5, 5)) {
    static bool ok = false;
    ok = !ok;
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("TOUCH"), ok ? PSTR("OK") : PSTR("TEST"), ok ? TouchButton::BUTTON_HIGHLIGHTED : TouchButton::BUTTON_NORMAL);
    return;
  }
  else return;
  sys_scroll_to_selection();
  previous_scroll_position = 255;                          // (all values: the old row loses its mark)
  _render_misc_settings(sys_scroll, SYS_ROW_COUNT);
}

// first_item: the row that is selected when the page opens
FLASHMEM static void system_settings_page(uint8_t first_item)
{
  uint8_t& scroll_position = sys_scroll;
  const uint8_t total_menu_items = SYS_ROW_COUNT;

  if (LCDML.FUNC_setup())
  {
    encoderDir[ENC_R].reset();
    generic_temp_select_menu = sys_item_to_row(first_item);
    global_edit_state = false;
    sys_scroll = 0;
    sys_scroll_to_selection();
    previous_scroll_position = 255;
    pk_armed = false;
    pk_page(PSTR("SYSTEM SETTINGS"), PSTR("STARTUP, SOUND, DISPLAY, MIDI, CONTROLS"));
    sys_draw_buttons();
    registerTouchHandler(handle_touchscreen_system_settings);
    _render_misc_settings(scroll_position, total_menu_items);
  }

  if (LCDML.FUNC_loop())
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);

    if (e.turned) {
      if (!global_edit_state) {
        generic_temp_select_menu = constrain(generic_temp_select_menu + (e.dir * 1), 0, total_menu_items - 1);
        sys_scroll_to_selection();
      }
      else {
        save_sys_flag = true;
        save_sys = SAVE_SYS_MS / 2;

        switch (sys_row_to_item(generic_temp_select_menu)) {
        case SYS_ITEM_START_PERF: {                        // LAST (255), 0..99
          uint8_t& p = configuration.sys.load_at_startup_performance;
          const int v = constrain((p > PERFORMANCE_NUM_MAX ? -1 : (int)p) + e.dir * e.speed, -1, PERFORMANCE_NUM_MAX);
          p = v < 0 ? 255 : v;
          break;
        }
        case SYS_ITEM_START_PAGE: startup_page_step(e.dir); break;
        case SYS_ITEM_MONO:
          configuration.sys.mono = constrain(configuration.sys.mono + e.dir, MONO_MIN, MONO_MAX);
          stereo2mono.stereo(configuration.sys.mono == 0);
          set_volume(configuration.sys.vol, configuration.sys.mono);
          break;
        case SYS_ITEM_BOOT_COLORS: {
          const int v = max(configuration.sys.boot_colors + e.dir, 0);
          if (boot_colors_name(v) != nullptr) configuration.sys.boot_colors = v;
          break;
        }
        case SYS_ITEM_KEYB_POLY: configuration.sys.keyboard_poly = constrain(configuration.sys.keyboard_poly + e.dir, 1, 4); break;
        case SYS_ITEM_FAVORITES: configuration.sys.favorites = constrain(configuration.sys.favorites + e.dir, 0, 3); break;
        case 0: configuration.sys.gamepad_speed = constrain(configuration.sys.gamepad_speed + (e.dir * 10), GAMEPAD_SPEED_MIN, GAMEPAD_SPEED_MAX); break;
        case 1:
          configuration.sys.screen_saver_start = constrain(configuration.sys.screen_saver_start + (e.dir * 1), SCREEN_SAVER_START_MIN, SCREEN_SAVER_START_MAX);
          setup_screensaver();
          break;
        case 2: configuration.sys.screen_saver_mode = constrain(configuration.sys.screen_saver_mode + (e.dir * 1), SCREEN_SAVER_MODE_MIN, SCREEN_SAVER_MODE_MAX); setup_screensaver(); break;
#if !defined (ESP_DISPLAY) && !defined (MDT_CIRCLE)
        case 3: configuration.sys.display_rotation = constrain(configuration.sys.display_rotation + (e.dir * 1), DISPLAY_ROTATION_MIN, DISPLAY_ROTATION_MAX); display.setRotation(configuration.sys.display_rotation); break;
        case 4: configuration.sys.touch_rotation = constrain(configuration.sys.touch_rotation + (e.dir * 1), TOUCH_ROTATION_MIN, TOUCH_ROTATION_MAX); break;
#endif
#if !defined (MDT_CIRCLE)
        case 5: configuration.sys.reverse_encoder_pins = !configuration.sys.reverse_encoder_pins; _setup_rotation_and_encoders(false); break;
#endif
#ifndef ESP_DISPLAY
        case 7: configuration.sys.invert_colors = !configuration.sys.invert_colors; display.invertDisplay(!configuration.sys.invert_colors); break;
#endif
#if !defined (ESP_DISPLAY) && !defined (MDT_CIRCLE)
        case 8: configuration.sys.brightness = constrain(configuration.sys.brightness + (e.dir * ENCODER[ENC_R].speed()), 100, 200); break;
#endif
        case 9: {
          configuration.sys.dexed_engine_type = constrain(configuration.sys.dexed_engine_type + (e.dir * 1), 0, 2);
          for (uint8_t instance_id = 0; instance_id < NUM_DEXED; instance_id++)
            MicroDexed[instance_id]->setEngineType(configuration.sys.dexed_engine_type);
          break;
        }
        case 10: configuration.sys.skip_midi_channel_warning = !configuration.sys.skip_midi_channel_warning; break;
        case 11: configuration.sys.send_sysex_on_voice_change = !configuration.sys.send_sysex_on_voice_change; break;
        case 12: configuration.sys.send_midi_cc = !configuration.sys.send_midi_cc; break;
        case 13: {
          configuration.sys.swap_midi_leds = !configuration.sys.swap_midi_leds;
#if defined MIDI_ACTIVITY_LIGHTS
          set_midi_led_pins();
#endif
          break;
        }
        case 14: configuration.sys.rgb_enc_color_def = constrain(configuration.sys.rgb_enc_color_def + (e.dir * 1), 1, 8); break;
        case 15: configuration.sys.rgb_enc_color_sel = constrain(configuration.sys.rgb_enc_color_sel + (e.dir * 1), 1, 8); break;
        case 16: configuration.sys.vol_control = !configuration.sys.vol_control; break;
        case 17: configuration.sys.sus_pedal = !configuration.sys.sus_pedal; break;
        case 18: {
          configuration.sys.ext_clock = !configuration.sys.ext_clock;
          // external clock input: the sequencer follows it (slave)
          useq_set_clock_mode(configuration.sys.ext_clock ? USEQ_CLOCK_SLAVE : USEQ_CLOCK_INTERNAL);
          break;
        }
        case 19: configuration.sys.dac_cv_2 = constrain(configuration.sys.dac_cv_2 + (e.dir * 1), 0, 99); break;
        case 20: configuration.sys.dac_cv_4 = constrain(configuration.sys.dac_cv_4 + (e.dir * 1), 0, 99); break;
        case 21: configuration.sys.dac_cv_transpose = constrain(configuration.sys.dac_cv_transpose + (e.dir * 1), 0, 36); break;
        case 22: configuration.sys.dac_5v = constrain(configuration.sys.dac_5v + (e.dir * 1), 0, 1); break;

          // New LED ring cases (23‑32)
        case 23:
          configuration.sys.led_ring_start_offset = constrain(configuration.sys.led_ring_start_offset + e.dir, 0, 23);
          led_ring_preview_mode = true;
          break;
        case 24:
          configuration.sys.left_volume_color_scheme = constrain(configuration.sys.left_volume_color_scheme + e.dir, 0, 10);
          led_ring_preview_mode = true;
          break;
        case 25:
          configuration.sys.left_volume_custom_start =
            constrain(configuration.sys.left_volume_custom_start + e.dir, 0, 200);
          led_ring_preview_mode = true;
          break;

        case 26:
          configuration.sys.left_volume_custom_end =
            constrain(configuration.sys.left_volume_custom_end + e.dir, 0, 200);
          led_ring_preview_mode = true;
          break;
        case 27:
          configuration.sys.left_seq_color_scheme = constrain(configuration.sys.left_seq_color_scheme + e.dir, 0, 10);
          led_ring_preview_mode = true;
          break;
        case 28:
          configuration.sys.left_seq_custom_start =
            constrain(configuration.sys.left_seq_custom_start + e.dir, 0, 200);
          led_ring_preview_mode = true;
          break;

        case 29:
          configuration.sys.left_seq_custom_end =
            constrain(configuration.sys.left_seq_custom_end + e.dir, 0, 200);
          led_ring_preview_mode = true;
          break;
        case 30:
          configuration.sys.right_edit_color_scheme = constrain(configuration.sys.right_edit_color_scheme + e.dir, 0, 10);
          led_ring_preview_mode = true;
          break;
        case 31:
          configuration.sys.right_edit_custom_start =
            constrain(configuration.sys.right_edit_custom_start + e.dir, 0, 200);
          led_ring_preview_mode = true;
          break;

        case 32:
          configuration.sys.right_edit_custom_end =
            constrain(configuration.sys.right_edit_custom_end + e.dir, 0, 200);
          led_ring_preview_mode = true;
          break;
        case 33:
          configuration.sys.led_brightness_gradient = constrain(configuration.sys.led_brightness_gradient + e.dir, 0, 100);
          led_ring_preview_mode = true;
          break;
        case 34:
          configuration.sys.led_brightness = constrain((int)configuration.sys.led_brightness + e.dir, 0, 3);
          led_ring_preview_mode = true;
          break;

        case 35:
          configuration.sys.bluetooth_enabled = !configuration.sys.bluetooth_enabled;
#if defined (NO_BLUETOOTH)
          ;
#elif !defined(ESP_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE) && !defined (MDT_CIRCLE)  || defined (RA_DISPLAY) && !defined (ONBOARD_BUTTON_INTERFACE)  ||  (defined(OLED_DISPLAYS) && defined (RA_DISPLAY))
          xiao_midi_set_enabled(configuration.sys.bluetooth_enabled);
#endif
          save_sys_flag = true;
          save_sys = 0;
          break;
#ifdef NEW_INTERFACE
        case 36:   // takes effect when this page is left
          configuration.sys.new_interface = !configuration.sys.new_interface;
          save_sys_flag = true;
          save_sys = 0;
          break;
#endif
#ifdef GALACTIC_REVERBS
        case SYS_ITEM_REVERB_TYPE:
          reverb_change_type(e.dir);
          break;
#endif

        }
      }
      _render_misc_settings(scroll_position, total_menu_items);
      set_sys_params();
    }

    if (e.pressed) {
      global_edit_state = !global_edit_state;
      _render_misc_settings(scroll_position, total_menu_items);
    }
  }

  if (LCDML.FUNC_close())
  {
#if defined LED_RINGS || defined LED_DEBUG
    led_ring_preview_mode = false;
    update_left_led_ring();
    update_right_led_ring();
#endif
    unregisterTouchHandler();
    global_edit_state = false;
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    previous_scroll_position = 255;
  }
}

FLASHMEM void UI_func_system_settings(uint8_t param) { system_settings_page(SYS_ITEM_START_PERF); }
FLASHMEM void UI_func_startup_performance(uint8_t param) { system_settings_page(SYS_ITEM_START_PERF); }
FLASHMEM void UI_func_startup_page(uint8_t param) { system_settings_page(SYS_ITEM_START_PAGE); }
FLASHMEM void UI_func_stereo_mono(uint8_t param) { system_settings_page(SYS_ITEM_MONO); }
FLASHMEM void UI_func_favorites(uint8_t param) { system_settings_page(SYS_ITEM_FAVORITES); }

FLASHMEM void _setup_rotation_and_encoders(bool init)
{
  // #if defined RA_DISPLAY && defined MUSIKANDMORE
  //   display.setRotation(0);
  // #endif

  // #if defined RA_DISPLAY
  //   touch.setRotation(configuration.sys.touch_rotation);
  // #endif

#ifndef RA_DISPLAY
  display.setRotation(configuration.sys.display_rotation);
#endif

#if defined GENERIC_DISPLAY
  touch.setRotation(configuration.sys.touch_rotation);
#endif

  ENCODER[ENC_L].swap_encoder_input_pins(configuration.sys.reverse_encoder_pins);
  ENCODER[ENC_R].swap_encoder_input_pins(configuration.sys.reverse_encoder_pins);
}

#ifdef MIDI_ACTIVITY_LIGHTS
FLASHMEM void set_midi_led_pins()
{
  if (configuration.sys.swap_midi_leds)
  {
    LED_MIDI_IN = 36;
    LED_MIDI_OUT = 40;
  }
  else
  { // default
    LED_MIDI_IN = 40;
    LED_MIDI_OUT = 36;
  }
}
#endif

FLASHMEM void update_braids_volume()
{
  for (uint8_t instance_id = 0; instance_id < NUM_BRAIDS; instance_id++)
    braids_mixer.gain(instance_id, volume_transform(mapfloat(braids_osc.sound_intensity, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 0.7)));
}

/* ==========================================================================
   MIXER page
   --------------------------------------------------------------------------
   One vertical channel strip per engine in the setup (the engine table,
   engines.h; left-out engines, i.e. the MIDI channels page's OFF row, and
   empty plugin slots not shown), ordered as that page's rows: SEQ first
   (MIDI channel OFF: no MIDI input, the sequencer's tracks play it), then
   MIDI channel 1..16, then OMNI; the engines of one channel (a layer)
   next to each other in the table's order, the channel shown once above
   them. Rows sharing one level (the slices with the drums, the LXR Drums'
   note voice with their drum channel) are one strip, where the first of
   them sorts. REVERB return and MASTER (stereo meters) last.
   The strips use two rows on one column grid, computed at run time from
   their number: row 1 across the full width, row 2 the rest between the
   info panel of the selected strip (bottom left, with a horizontal fader)
   and REVERB / MASTER. When even the narrowest strips don't fit, the
   instrument strips scroll with the selection (the title line says which
   are shown). Bottom row: BACK, MUTE, SOLO, LEVEL -, LEVEL +.
   Every strip has a level lane with fader cap and a live dB meter.

   Touch : tap a fader to select it, drag up/down on it to change the
           level (relative drag, so a tap never makes the level jump).
           The wide horizontal fader in the info panel controls the
           selected channel: drag left/right for fine adjustment.
           MUTE / SOLO / LEVEL - / LEVEL + in the bottom row act on the
           selected channel (LEVEL buttons repeat while held). With MASTER
           selected, MUTE becomes CLEAR M/S. A colored line under each
           label shows MUTE (red) / SOLO (yellow).
   Encoder (right): turn = select channel, push = edit mode,
           turn in edit mode = change level, push again = leave edit mode,
           hold = MUTE -> SOLO -> off for the selected channel.

   The levels, meters and names come per engine kind (engine_level(),
   engine_set_level(), engine_peak(): below; the table's names), so an
   engine kind needs no code of its own here. MUTE / SOLO, the levels shown
   and the selection are kept per engine row (a strip's id: its row,
   MX_REV, MX_MST), so they follow an engine to another channel.

   RAM1 notes (Teensy 4.x): all code is FLASHMEM, all strings live in flash
   (PROGMEM / F() / PSTR), the page state (incl. MUTE/SOLO, the strip list,
   its layout and the meters) lives in RAM2 (DMAMEM). No heap use apart
   from the std::string temporaries TouchButton::drawButton() always makes.
   ========================================================================== */

extern AudioAnalyzePeak* trio_peak_l[NUM_TRIO_INST];
extern AudioAnalyzePeak* trio_peak_r[NUM_TRIO_INST];
extern AudioAnalyzePeak* analog_peak_l[NUM_ANALOG_INST];
extern AudioAnalyzePeak* analog_peak_r[NUM_ANALOG_INST];
// Synth Drums mixer strip (synth_drums_glue.cpp): peak taps and the level on the master mixers
extern AudioAnalyzePeak synth_drums_peak_l;
extern AudioAnalyzePeak synth_drums_peak_r;
extern uint8_t synth_drums_level_get(void);
extern void synth_drums_set_level(uint8_t level);
#ifdef LXR_DRUMS
#include "lxr_drums/lxrdrums.h"   // the LXR strip: lxrdrums_level, lxrdrums_peak()
#endif

// every mixer level is 0..100; the code below relies on that
static_assert(SOUND_INTENSITY_MIN == 0 && SOUND_INTENSITY_MAX == 100 &&
  REVERB_LEVEL_MIN == 0 && REVERB_LEVEL_MAX == 100 &&
  VOLUME_MIN == 0 && VOLUME_MAX == 100, "mixer page assumes 0..100 level ranges");

// ---- the engines' levels and meters (engines.h) ----
FLASHMEM uint8_t engine_level(uint8_t index)
{
  if (!engine_present(index))
    return 0;
  const mdt_engine* e = engine_get(index);
  const uint8_t n = e->instance;
  switch (e->kind) {
  case ENGINE_DEXED:       return configuration.dexed[n].sound_intensity;
#ifdef GRANULAR
  case ENGINE_GRANULAR:    return granular_params.volume;
#endif
  case ENGINE_EPIANO:      return configuration.epiano.sound_intensity;
  case ENGINE_TRIO:        return trio_osc[n].sound_intensity;
  case ENGINE_ANALOG:      return analog_osc[n].sound_intensity;
  case ENGINE_MICROSYNTH:  return microsynth[n].sound_intensity;
  case ENGINE_BRAIDS:      return braids_osc.sound_intensity;
  case ENGINE_MULTISAMPLE: return msp[n].sound_intensity;
  case ENGINE_DRUMS:
  case ENGINE_SLICES: {
    const float f = seq.drums_volume * (100.0f / VOL_MAX_FLOAT) + 0.5f;
    return (f <= 0.0f) ? 0 : (f >= 100.0f) ? 100 : (uint8_t)f;
  }
  case ENGINE_SYNTHDRUMS:  return synth_drums_level_get();
#ifdef LXR_DRUMS
  case ENGINE_LXR_DRUMS:
  case ENGINE_LXR_NOTE:    return lxrdrums_level;
#endif
#ifdef SYNTH_PLUGINS
  case ENGINE_PLUGIN:      return plugin_slot[n].volume;
#endif
  default:                 return 0;
  }
}

FLASHMEM bool engine_set_level(uint8_t index, uint8_t level)
{
  const uint8_t v = level > 100 ? 100 : level;
  if (!engine_present(index) || v == engine_level(index))
    return false;
  const mdt_engine* e = engine_get(index);
  const uint8_t n = e->instance;
  switch (e->kind) {
  case ENGINE_DEXED:
    configuration.dexed[n].sound_intensity = v;
    MD_sendControlChange(configuration.dexed[n].midi_channel, 7, v);
    MicroDexed[n]->setGain(midi_volume_transform(map(v, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127)));
    break;
#ifdef GRANULAR
  case ENGINE_GRANULAR:
    granular_params.volume = v;
    break;
#endif
  case ENGINE_EPIANO:
    configuration.epiano.sound_intensity = v;
    ep.setVolume(mapfloat(v, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 1.0));
    break;
  case ENGINE_TRIO:
    trio_osc[n].sound_intensity = v;
    trio_update_instance(n);
    break;
  case ENGINE_ANALOG:
    analog_osc[n].sound_intensity = v;
    analog_update_instance(n);
    break;
  case ENGINE_MICROSYNTH:
    microsynth[n].sound_intensity = v;
    break;
  case ENGINE_BRAIDS:
    braids_osc.sound_intensity = v;
    update_braids_volume();
    break;
  case ENGINE_MULTISAMPLE:
    msp[n].sound_intensity = v;
    break;
  case ENGINE_DRUMS:
  case ENGINE_SLICES:
    seq.drums_volume = mapfloat(v, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0.0, VOL_MAX_FLOAT);
    master_mixer_r.gain(MASTER_MIX_CH_DRUMS, volume_transform(seq.drums_volume));
    master_mixer_l.gain(MASTER_MIX_CH_DRUMS, volume_transform(seq.drums_volume));
    break;
  case ENGINE_SYNTHDRUMS:
    synth_drums_set_level(v);
    break;
#ifdef LXR_DRUMS
  case ENGINE_LXR_DRUMS:
  case ENGINE_LXR_NOTE:
    lxrdrums_level = v;
    lxrdrums_update_volume();
    break;
#endif
#ifdef SYNTH_PLUGINS
  case ENGINE_PLUGIN:
    plugin_slot[n].volume = v;
    plugin_update_volume();
    break;
#endif
  default:
    return false;
  }
  return true;
}

FLASHMEM static float mx_pk(AudioAnalyzePeak& p)
{
  return p.available() ? p.read() : 0.0f;
}

FLASHMEM static float mx_pk2(AudioAnalyzePeak& l, AudioAnalyzePeak& r)
{
  const float a = mx_pk(l);
  const float b = mx_pk(r);
  return a > b ? a : b;
}

FLASHMEM float engine_peak(uint8_t index)
{
  if (!engine_present(index))
    return 0.0f;
  const mdt_engine* e = engine_get(index);
  const uint8_t n = e->instance;
  switch (e->kind) {
  case ENGINE_DEXED:
    switch (n) {
    case 0: return mx_pk(microdexed_peak_0);
    case 1: return mx_pk(microdexed_peak_1);
#if (NUM_DEXED > 2)
    case 2: return mx_pk(microdexed_peak_2);
    case 3: return mx_pk(microdexed_peak_3);
#endif
    default: return 0.0f;
    }
  case ENGINE_EPIANO:      return mx_pk2(ep_peak_l, ep_peak_r);
  case ENGINE_TRIO:        return mx_pk2(*trio_peak_l[n], *trio_peak_r[n]);
  case ENGINE_ANALOG:      return mx_pk2(*analog_peak_l[n], *analog_peak_r[n]);
  case ENGINE_MICROSYNTH:  return mx_pk(n ? microsynth_peak_osc_1 : microsynth_peak_osc_0);
  case ENGINE_BRAIDS:      return mx_pk2(braids_peak_l, braids_peak_r);
  case ENGINE_MULTISAMPLE: {
    // the multisample players have no analyzer: the note-on level, decaying with every read
    const float p = ts.msp_peak[n] * (1.0f / 127.0f);
    ts.msp_peak[n] = (uint8_t)((ts.msp_peak[n] * 15) >> 4);
    return p;
  }
  case ENGINE_DRUMS:
  case ENGINE_SLICES:      return mx_pk2(drum_mixer_peak_l, drum_mixer_peak_r);
  case ENGINE_SYNTHDRUMS:  return mx_pk2(synth_drums_peak_l, synth_drums_peak_r);
#ifdef LXR_DRUMS
  case ENGINE_LXR_DRUMS:
  case ENGINE_LXR_NOTE:    return lxrdrums_peak();
#endif
#ifdef SYNTH_PLUGINS
  case ENGINE_PLUGIN:      return mx_pk2(plugin_peak[n][0], plugin_peak[n][1]);
#endif
  default:                 return 0.0f;  // granular: no peak object
  }
}

// ---- strip ids: the engine row whose level it is (engine_level_row()), REVERB, MASTER ----
static constexpr uint8_t MX_REV = ENGINE_COUNT;
static constexpr uint8_t MX_MST = ENGINE_COUNT + 1;
static constexpr uint8_t MX_IDS = ENGINE_COUNT + 2;   // ids, also the most strips there can be
// the strips of the MIXER lines of midi_cc_params.h (the levels no instrument parameter covers)
static constexpr uint8_t MX_SP1 = ENGINE_ROW_MP1;
static constexpr uint8_t MX_SP2 = ENGINE_ROW_MP2;
static constexpr uint8_t MX_DRM = ENGINE_ROW_DRM;
static constexpr uint8_t MX_SDR = ENGINE_ROW_SDR;

// ---- group colors (RGB565) ----
static constexpr uint16_t MX_C_DEXED = 0x3CDF;  // sky blue
static constexpr uint16_t MX_C_EP = 0xFC80;     // orange
static constexpr uint16_t MX_C_MSYN = 0x07F4;   // teal
static constexpr uint16_t MX_C_BRAIDS = 0xF81F; // magenta
static constexpr uint16_t MX_C_ANALOG = 0xC31F; // violet (TRIO + ANALOG)
static constexpr uint16_t MX_C_SAMPLE = 0xFE4F; // peach (multisample, drums, granular)
static constexpr uint16_t MX_C_PLUGIN = 0xFEA0; // amber (synth plugin slots)
static constexpr uint16_t MX_C_REVERB = 0x867F; // lilac
static constexpr uint16_t MX_C_MASTER = 0xFFFF; // white

// ---- geometry (320x240) ----
// per row: the channel line, label, MUTE/SOLO status line, fader frame,
// value. Both rows use the same lane height, so dragging feels the same everywhere.
static constexpr int16_t MX_ROW2_DY = 96;                     // row 2 = row 1 moved down
static constexpr int16_t MX_HDR_Y = 13;                       // row 1 channel line (the MIDI channel of a group)
static constexpr int16_t MX_HDR_H = 9;
static constexpr int16_t MX_LBL_Y = MX_HDR_Y + MX_HDR_H;      // row 1 label
static constexpr int16_t MX_LBL_H = 11;
static constexpr int16_t MX_ST_Y = MX_LBL_Y + MX_LBL_H + 1;   // row 1 MUTE/SOLO status line
static constexpr int16_t MX_ST_H = 3;
static constexpr int16_t MX_BODY_Y = MX_ST_Y + MX_ST_H + 2;   // row 1 fader frame
static constexpr int16_t MX_BODY_H = 64 - MX_HDR_H;           // (the channel line took its height)
static constexpr int16_t MX_LANE_OFS = 2;                     // lane top inside the frame
static constexpr int16_t MX_LANE_H = MX_BODY_H - 4;           // 51 px
static constexpr int16_t MX_VAL_DY = MX_BODY_H + 3;           // value text below the frame
static constexpr int16_t MX_ROW_H = MX_VAL_DY + 10 + (MX_BODY_Y - MX_HDR_Y); // touchable height of a row
static constexpr int16_t MX_LVL_W = 5;                        // level lane width

// All strips on one column grid of MX_COLS_MIN..MAX columns sharing the full
// width exactly (column c spans c * DISPLAY_WIDTH / cols .. (c + 1) * ...,
// its strip leaves 1 px on each side): row 1 the first instrument strips,
// row 2 the others, then REVERB and MASTER, in the last columns; the info
// panel (bottom left, above the buttons) takes the columns before them, top
// and bottom as the row 2 strips. The layout takes the widest strips that
// leave the info panel MX_INFO_W_MIN.
static constexpr uint8_t MX_COLS_MIN = 8;                     // the widest strips: 40 px
static constexpr uint8_t MX_COLS_MAX = DISPLAY_WIDTH / (3 * CHAR_width_small + 2);   // the narrowest: their 3 letter labels
static constexpr int16_t MX_INFO_X = 1;
static constexpr int16_t MX_INFO_Y = MX_HDR_Y + MX_ROW2_DY;   // 109
static constexpr int16_t MX_INFO_H = MX_BODY_Y + MX_ROW2_DY + MX_VAL_DY + 8 - MX_INFO_Y;
static constexpr int16_t MX_BTN_Y = 205;                      // GRID row 5: BACK, MUTE, SOLO, LEVEL -, LEVEL +
// info panel layout (inside MX_INFO_X/Y/W/H; its width at run time)
static constexpr int16_t MX_INFO_BAR_Y = MX_INFO_Y + 30;   // big horizontal level bar
static constexpr int16_t MX_INFO_BAR_H = 10;
static constexpr int16_t MX_INFO_BAR_X = MX_INFO_X + 9;
static constexpr int16_t MX_INFO_CH_Y = MX_INFO_BAR_Y + MX_INFO_BAR_H + 8;   // the MIDI channel line
static constexpr int16_t MX_INFO_HINT_Y = MX_INFO_Y + MX_INFO_H - 15;   // at the panel's bottom
// the panel's width: the big name (at most 9 characters) and the level (3 digits) beside it; the hint line
static constexpr int16_t MX_INFO_W_MIN = MX_INFO_BAR_X + 4 + 30 * CHAR_width_small - MX_INFO_X;
static_assert(9 + 9 * CHAR_width + 6 + 3 * CHAR_width + 6 <= MX_INFO_W_MIN, "info panel too narrow for name and level");
// touch area of the horizontal fader: the bar plus a finger-sized margin
static constexpr int16_t MX_HF_X = MX_INFO_BAR_X - 6;
static constexpr int16_t MX_HF_Y = MX_INFO_BAR_Y - 8;
static constexpr int16_t MX_HF_H = MX_INFO_BAR_H + 16;
static_assert(MX_HF_Y >= MX_INFO_Y + 6 + 16, "horizontal fader touch area overlaps the channel name");
static_assert(MX_HF_Y + MX_HF_H <= MX_INFO_CH_Y, "horizontal fader touch area overlaps the channel line");
static_assert(MX_INFO_CH_Y + 8 <= MX_INFO_HINT_Y, "the channel line overlaps the hint bar");
static_assert(MX_HF_X >= 0, "horizontal fader touch area leaves the display");

static constexpr int16_t MX_ZONE_YEL = MX_LANE_H * 3 / 4;  // -12 dB
static constexpr int16_t MX_ZONE_RED = MX_LANE_H * 9 / 10; // ~-5 dB

static_assert(MX_LANE_H < 256, "meter heights are stored in uint8_t");
static_assert(DISPLAY_WIDTH / MX_COLS_MAX - 2 >= 3 * CHAR_width_small, "instrument strips too narrow for their 3 letter labels");
static_assert(DISPLAY_WIDTH / MX_COLS_MAX - 2 - 4 - MX_LVL_W - 1 >= 4, "instrument strips too narrow for a meter");
static_assert(MX_BODY_Y + MX_ROW2_DY + MX_VAL_DY + 10 <= MX_BTN_Y, "row 2 strips overlap the button row");
static_assert(MX_BODY_Y + MX_VAL_DY + 10 <= MX_INFO_Y, "row 1 overlaps row 2");
static_assert(MX_BODY_Y + MX_ROW2_DY + MX_VAL_DY + 8 <= 240, "row 2 does not fit the display");
static_assert(MX_INFO_Y + MX_INFO_H < MX_BTN_Y, "info panel overlaps the button row");
static_assert(MX_BTN_Y == GRID.Y[5], "mixer button row must match the touch button grid");
static_assert(MX_COLS_MIN >= 2 && MX_COLS_MIN <= MX_COLS_MAX, "mixer columns");

// ---- mute / solo ----
// MUTE and SOLO never touch the audio graph. A silenced channel gets engine
// level 0 through the normal level path (so every engine, its sends and all
// code that re-reads sound_intensity agree), and the mixer remembers the
// level to restore. The fader keeps showing (and editing) that level.
//   instruments: MUTE + SOLO (any SOLO silences every instrument without SOLO)
//   REVERB:      MUTE only (SOLO does not affect the reverb return)
//   MASTER:      the MUTE button becomes CLEAR M/S (clear all MUTE and SOLO)
// A bit per strip id: per engine row, so MUTE / SOLO follow an engine to
// another channel. They apply to the strips shown (mx_id_active()).
static_assert(MX_IDS <= 32, "mute/solo masks are 32 bit");
static constexpr uint32_t MX_INSTR_MASK = (uint32_t)((1ul << ENGINE_COUNT) - 1);
static constexpr uint32_t MX_MUTE_MASK = (uint32_t)(MX_INSTR_MASK | (1ul << MX_REV)); // channels that can be muted
static constexpr uint32_t mx_bit(uint8_t i) { return (uint32_t)(1ul << i); }

// ---- page state: lives in RAM2 and survives leaving the page ----
enum : uint8_t {
  MX_T_IDLE = 0,  // no finger on the screen
  MX_T_OTHER,     // touch that started outside the faders (or hit a button)
  MX_T_ARMED,     // finger down on a fader, not moved yet
  MX_T_DRAG,      // dragging a fader
  MX_T_BTN,       // holding LEVEL - / LEVEL +
  MX_T_H_ARMED,   // finger down on the horizontal fader in the info panel
  MX_T_H_DRAG     // dragging the horizontal fader
};

// "MXE1": the state per engine row (port/ENGINES_PLAN.md step 5b; before it
// per strip of a fixed layout: "MXML" / "MXMT", not converted: reset)
static constexpr uint32_t MX_MAGIC = 0x4D584531;

// the strips in their order and their layout (mx_build(), mx_layout())
typedef struct {
  uint8_t n;               // strips, REVERB and MASTER the last two
  uint8_t ids[MX_IDS];     // strip ids
  uint8_t rows[MX_IDS];    // the engine row that places a strip (its label, its channel); REV / MST: the id
  uint8_t cols;            // columns of the grid
  uint8_t row2;            // instrument strips in row 2
  uint8_t vis;             // instrument strips shown (fewer than n - 2: scrolling)
  uint8_t first;           // the first one shown
  int16_t info_w;          // the info panel's width
} mx_list_t;

typedef struct {
  uint32_t magic;          // MX_MAGIC once initialised (RAM2 holds garbage after power-up)
  uint8_t sel;             // selected strip id
  uint8_t touch;           // MX_T_*
  int8_t step;             // -1 / +1 while a LEVEL button is held
  uint8_t v0;              // level when the drag started
  int16_t p0;              // touch position (y, or x for the horizontal fader) when the drag started
  uint8_t fit;             // test aid: at most this many instrument strips shown (0: what fits)
  uint32_t mute;           // MUTE pressed
  uint32_t solo;           // SOLO pressed
  uint32_t silenced;       // engine level is held at 0 by the mixer, real level in saved[]
  uint32_t t_next;         // next auto-repeat of a LEVEL button (millis)
  uint32_t t_poll;         // next check for level changes from elsewhere (millis)
  uint32_t sig;            // the strip list's signature (rebuilt when it changes)
  uint8_t shown[MX_IDS];   // level currently drawn per strip id
  uint8_t saved[MX_IDS];   // level to restore for silenced channels
  uint8_t peak[MX_IDS + 2];  // meter heights drawn per id (REVERB, MASTER right: the last two)
  mx_list_t l;             // the strips shown
} mx_state_t;

#if defined(MDT_CIRCLE)
static mx_state_t mx;
#else
static DMAMEM mx_state_t mx;
#endif

// RAM2 is not zero-initialised: accept the stored state only if it is sane
FLASHMEM static bool mx_state_valid()
{
  if (mx.magic != MX_MAGIC || mx.sel >= MX_IDS || mx.fit > MX_IDS)
    return false;
  if ((mx.mute & ~MX_MUTE_MASK) || (mx.solo & ~MX_INSTR_MASK) || (mx.silenced & ~MX_MUTE_MASK))
    return false;
  for (uint8_t i = 0; i < MX_IDS; i++)
    if (mx.saved[i] > 100)
      return false;
  return true;
}

FLASHMEM static void mx_state_init()
{
  if (!mx_state_valid()) {
    memset(&mx, 0, sizeof(mx));
    mx.magic = MX_MAGIC;
  }
}

// an id with a level: REVERB, MASTER, an engine of this build owning its level
FLASHMEM static bool mx_id_valid(uint8_t id)
{
  if (id == MX_REV || id == MX_MST)
    return true;
  return id < ENGINE_COUNT && engine_present(id) && engine_level_row(id) == id;
}

// ---- the strip list ----
// sort key: the MIDI channels page's row (engine_channel_group(): SEQ 0,
// channels 1..16, OMNI 17; an engine out of the setup isn't listed)
FLASHMEM static uint8_t mx_key(uint8_t row)
{
  return engine_channel_group(row);
}

// the engines in the setup by channel (a layer together, the table's order
// within), a strip per level (where the first of its rows sorts), REVERB, MASTER
FLASHMEM static void mx_build(mx_list_t& l)
{
  uint8_t cand[ENGINE_COUNT], key[ENGINE_COUNT], m = 0;
  for (uint8_t i = 0; i < ENGINE_COUNT; i++) {
    if (!engine_present(i) || !engine_enabled(i))
      continue;
    const uint8_t k = mx_key(i);
    uint8_t j = m++;
    for (; j > 0 && key[j - 1] > k; j--) {   // insertion: stable, table order within a channel
      cand[j] = cand[j - 1];
      key[j] = key[j - 1];
    }
    cand[j] = i;
    key[j] = k;
  }
  l.n = 0;
  uint32_t done = 0;
  for (uint8_t j = 0; j < m; j++) {
    const uint8_t id = engine_level_row(cand[j]);
    if (done & mx_bit(id))
      continue;
    done |= mx_bit(id);
    l.ids[l.n] = id;
    l.rows[l.n++] = cand[j];
  }
  l.ids[l.n] = l.rows[l.n] = MX_REV;
  l.n++;
  l.ids[l.n] = l.rows[l.n] = MX_MST;
  l.n++;
}

FLASHMEM static int16_t mx_col_x(const mx_list_t& l, int16_t c)
{
  return (int16_t)((int32_t)c * DISPLAY_WIDTH / l.cols);
}

// the info panel's width with cols columns and k instrument strips in row 2
FLASHMEM static int16_t mx_info_w(const mx_list_t& l, uint8_t k)
{
  return mx_col_x(l, l.cols - k - 2) + 1 - 2 - MX_INFO_X;
}

// the widest columns that leave the info panel its width, for the
// instrument strips shown (all, or as many as fit: scrolling); the first
// shown such that the selected strip is
FLASHMEM static void mx_layout(mx_list_t& l, uint8_t sel, uint8_t fit)
{
  const uint8_t ni = l.n - 2;
  // the most instrument strips there is room for: the narrowest columns
  l.cols = MX_COLS_MAX;
  uint8_t kmax = 0;
  while (kmax + 3 <= l.cols && mx_info_w(l, kmax + 1) >= MX_INFO_W_MIN)
    kmax++;
  uint8_t most = l.cols + kmax;
  if (fit > 0 && fit < most)
    most = fit;
  l.vis = ni < most ? ni : most;
  for (uint8_t c = MX_COLS_MIN; c <= MX_COLS_MAX; c++) {
    l.cols = c;
    l.row2 = l.vis > c ? l.vis - c : 0;
    if (c >= l.row2 + 2 && mx_info_w(l, l.row2) >= MX_INFO_W_MIN)
      break;
  }
  l.info_w = mx_info_w(l, l.row2);
  // scrolling: the selected instrument strip shown, else as before
  uint8_t p = 0;
  while (p < ni && l.ids[p] != sel)
    p++;
  if (p < ni) {
    if (p < l.first)
      l.first = p;
    else if (p >= l.first + l.vis)
      l.first = p - l.vis + 1;
  }
  if (l.first > ni - l.vis)
    l.first = ni - l.vis;
}

// the list's signature: ids, the rows placing them, their channels, the
// plugins' names, the layout's limit
FLASHMEM static uint32_t mx_signature(const mx_list_t& l, uint8_t fit)
{
  uint32_t h = 2166136261u ^ fit;
  for (uint8_t p = 0; p < l.n; p++) {
    h = (h ^ l.ids[p]) * 16777619u;
    h = (h ^ l.rows[p]) * 16777619u;
    if (l.rows[p] < ENGINE_COUNT)
      h = (h ^ engine_channel(l.rows[p])) * 16777619u;
#ifdef SYNTH_PLUGINS
    const mdt_engine* e = engine_get(l.ids[p]);
    if (e && e->kind == ENGINE_PLUGIN)
      h = (h ^ (uint32_t)(uintptr_t)plugin_slot[e->instance].desc) * 16777619u;
#endif
  }
  return h;
}

// position of a strip id in a list, -1: not there
FLASHMEM static int8_t mx_list_pos(const mx_list_t& l, uint8_t id)
{
  for (uint8_t p = 0; p < l.n; p++)
    if (l.ids[p] == id)
      return (int8_t)p;
  return -1;
}

FLASHMEM static int8_t mx_pos(uint8_t id) { return mx_list_pos(mx.l, id); }

// a strip's short name (the test aid's): the placing row's, REV, MST
FLASHMEM static const char* mx_short(const mx_list_t& l, uint8_t p)
{
  const uint8_t r = l.rows[p];
  return r == MX_REV ? PSTR("REV") : r == MX_MST ? PSTR("MST") : engine_get(r)->short_name;
}

// ---- geometry of the strip at position p ----
FLASHMEM static bool mx_fx(uint8_t p) { return p + 2 >= mx.l.n; }   // REVERB, MASTER

FLASHMEM static bool mx_visible(uint8_t p)
{
  return mx_fx(p) || (p >= mx.l.first && p < mx.l.first + mx.l.vis);
}

FLASHMEM static bool mx_row2(uint8_t p)
{
  return mx_fx(p) || p - mx.l.first >= mx.l.cols;
}

FLASHMEM static int16_t mx_col(uint8_t p)
{
  if (mx_fx(p))
    return mx.l.cols - (mx.l.n - p);
  const int16_t k = p - mx.l.first;
  return k < mx.l.cols ? k : mx.l.cols - mx.l.row2 - 2 + (k - mx.l.cols);
}

FLASHMEM static int16_t mx_x(uint8_t p) { return mx_col_x(mx.l, mx_col(p)) + 1; }
FLASHMEM static int16_t mx_w(uint8_t p) { return mx_col_x(mx.l, mx_col(p) + 1) - mx_col_x(mx.l, mx_col(p)) - 2; }
FLASHMEM static int16_t mx_dy(uint8_t p) { return mx_row2(p) ? MX_ROW2_DY : 0; }
FLASHMEM static int16_t mx_lane_top(uint8_t p) { return MX_BODY_Y + mx_dy(p) + MX_LANE_OFS; }
FLASHMEM static int16_t mx_lane_bot(uint8_t p) { return mx_lane_top(p) + MX_LANE_H; } // exclusive
FLASHMEM static int16_t mx_met_x(uint8_t p) { return mx_x(p) + 2 + MX_LVL_W + 1; }
FLASHMEM static int16_t mx_met_w(uint8_t p) { return mx_w(p) - 4 - MX_LVL_W - 1; }
FLASHMEM static int16_t mx_row2_x() { return mx_col_x(mx.l, mx.l.cols - mx.l.row2 - 2) + 1; }
FLASHMEM static int16_t mx_bar_w() { return mx.l.info_w - 17; }

// ---- names and colors ----
FLASHMEM static uint16_t mx_color(uint8_t id)
{
  if (id == MX_REV)
    return MX_C_REVERB;
  if (id == MX_MST)
    return MX_C_MASTER;
  const mdt_engine* e = engine_get(id);
  switch (e ? e->kind : 0xFF) {
  case ENGINE_DEXED:      return MX_C_DEXED;
  case ENGINE_EPIANO:     return MX_C_EP;
  case ENGINE_MICROSYNTH: return MX_C_MSYN;
  case ENGINE_BRAIDS:     return MX_C_BRAIDS;
  case ENGINE_TRIO:
  case ENGINE_ANALOG:     return MX_C_ANALOG;
  case ENGINE_PLUGIN:     return MX_C_PLUGIN;
  default:                return MX_C_SAMPLE;
  }
}

// the strip label (3 characters): the placing row's short name
FLASHMEM static const char* mx_label(uint8_t p) { return mx_short(mx.l, p); }

// the name in the info panel (at most 9 characters): a plugin slot's plugin, else the engine's
FLASHMEM static const char* mx_name(uint8_t p)
{
  const uint8_t r = mx.l.rows[p];
  if (r == MX_REV)
    return PSTR("REVERB");
  if (r == MX_MST)
    return PSTR("MASTER");
  const mdt_engine* e = engine_get(r);
#ifdef SYNTH_PLUGINS
  if (e->kind == ENGINE_PLUGIN && plugin_slot[e->instance].desc)
    return plugin_slot[e->instance].desc->name;
#endif
  return e->name;
}

// ---- engine level access (what the sound engines really use) ----
FLASHMEM static uint8_t mx_raw_get(uint8_t id)
{
  if (id == MX_REV)
    return configuration.fx.reverb_level;
  if (id == MX_MST)
    return configuration.sys.vol;
  return engine_level(id);
}

// writes the engine level and pushes it to the audio engine; false if nothing changed
FLASHMEM static bool mx_raw_set(uint8_t id, int16_t value)
{
  const uint8_t v = (uint8_t)constrain(value, 0, 100);
  if (v == mx_raw_get(id))
    return false;
  if (id == MX_REV) {
    configuration.fx.reverb_level = v;
    const float g = volume_transform(mapfloat(v, REVERB_LEVEL_MIN, REVERB_LEVEL_MAX, 0.0, VOL_MAX_FLOAT));
    master_mixer_r.gain(MASTER_MIX_CH_REVERB, g);
    master_mixer_l.gain(MASTER_MIX_CH_REVERB, g);
    return true;
  }
  if (id == MX_MST) {
    configuration.sys.vol = v;
    set_volume(configuration.sys.vol, configuration.sys.mono);
    return true;
  }
  return engine_set_level(id, v);
}

// ---- user level (what the fader shows) ----
FLASHMEM static bool mx_is_silenced(uint8_t id) { return mx.silenced & mx_bit(id); }

FLASHMEM static uint8_t mx_level(uint8_t id)
{
  return mx_is_silenced(id) ? mx.saved[id] : mx_raw_get(id);
}

// a silenced channel only remembers the new level; false if nothing changed
FLASHMEM static bool mx_set_level(uint8_t id, int16_t value)
{
  if (!mx_is_silenced(id))
    return mx_raw_set(id, value);
  const uint8_t v = (uint8_t)constrain(value, 0, 100);
  if (v == mx.saved[id])
    return false;
  mx.saved[id] = v;
  return true;
}

FLASHMEM static bool mx_wants_silence(uint8_t id)
{
  if (!(MX_MUTE_MASK & mx_bit(id)))
    return false;                       // MASTER
  if (mx.mute & mx_bit(id))
    return true;
  return (id < ENGINE_COUNT) && mx.solo && !(mx.solo & mx_bit(id));
}

// the strips shown (in the setup) take MUTE / SOLO: the others keep their
// state until they are back (a left-out engine is silent anyway; an empty
// plugin slot's volume is set by the next plugin, a performance)
FLASHMEM static bool mx_id_active(uint8_t id)
{
  return mx_id_valid(id) && mx_pos(id) >= 0;
}

// brings the engine levels in line with the MUTE/SOLO buttons
FLASHMEM static void mx_apply_mutes()
{
  for (uint8_t id = 0; id < MX_IDS; id++) {
    if (!mx_id_active(id))
      continue;
    const bool want = mx_wants_silence(id);
    if (want && !mx_is_silenced(id)) {
      mx.saved[id] = mx_raw_get(id);
      mx_raw_set(id, 0);
      mx.silenced |= mx_bit(id);
    }
    else if (!want && mx_is_silenced(id)) {
      mx.silenced &= ~mx_bit(id);
      if (mx_raw_get(id) == 0)          // nobody changed it meanwhile
        mx_raw_set(id, mx.saved[id]);
    }
  }
}

// A silenced channel whose engine level was changed elsewhere (MIDI CC7,
// another page, loading a performance): the outside change wins, its MUTE
// is released, and if it was silenced by SOLO all SOLOs are released.
FLASHMEM static bool mx_adopt_outside_changes()
{
  bool changed = false;
  for (uint8_t id = 0; id < MX_IDS; id++) {
    if (mx_id_active(id) && mx_is_silenced(id) && mx_raw_get(id) != 0) {
      if (!(mx.mute & mx_bit(id)))
        mx.solo = 0;
      mx.mute &= ~mx_bit(id);
      mx.silenced &= ~mx_bit(id);
      changed = true;
    }
  }
  if (changed)
    mx_apply_mutes();
  return changed;
}

// ---- drawing ----
FLASHMEM static uint16_t mx_dim(uint16_t c)
{
  return (c >> 1) & 0x7BEF; // half brightness per RGB565 channel
}

FLASHMEM static void mx_draw_label(uint8_t p)
{
  const uint8_t id = mx.l.ids[p];
  const bool selected = (id == mx.sel);
  const uint16_t c = mx_color(id);
  const uint16_t bg = selected ? c : mx_dim(c);
  const int16_t x = mx_x(p);
  const int16_t w = mx_w(p);
  // wide strips show the full name, narrow ones the short label; a plugin
  // slot its slot (the same plugin can be in several)
  const mdt_engine* e = engine_get(id);
  const bool slot = e && e->kind == ENGINE_PLUGIN;
  const char* t = !slot && (int16_t)(strlen(mx_name(p)) * CHAR_width_small + 4) <= w ? mx_name(p) : mx_label(p);
  const int16_t len = strlen(t);

  checkWebRemote();
  display.fillRect(x, MX_LBL_Y + mx_dy(p), w, MX_LBL_H, bg);
  display.setTextSize(1);
  display.setTextColor(selected ? COLOR_BACKGROUND : COLOR_SYSTEXT, bg);
  display.setCursor(x + (w - len * CHAR_width_small) / 2 + 1, MX_LBL_Y + mx_dy(p) + 2);
  display.print(t);
}

// MUTE / SOLO status line between label and fader: red = MUTE, yellow = SOLO
FLASHMEM static void mx_draw_status(uint8_t p)
{
  const uint8_t id = mx.l.ids[p];
  uint16_t c = COLOR_BACKGROUND;
  if (mx.mute & mx_bit(id))
    c = RED;
  else if (mx.solo & mx_bit(id))
    c = YELLOW;
  checkWebRemote();
  display.fillRect(mx_x(p), MX_ST_Y + mx_dy(p), mx_w(p), MX_ST_H, c);
}

// the channel line above each row: per group of strips on one MIDI
// channel (a layer: several), its channel once and a line over the group
FLASHMEM static void mx_draw_channels()
{
  for (uint8_t r = 0; r < 2; r++) {
    const int16_t y = MX_HDR_Y + (r ? MX_ROW2_DY : 0);
    const int16_t x0 = r ? mx_row2_x() - 1 : 0;
    checkWebRemote();
    display.fillRect(x0, y, DISPLAY_WIDTH - x0, MX_HDR_H, COLOR_BACKGROUND);
    for (uint8_t p = mx.l.first; p < mx.l.first + mx.l.vis; p++) {
      if (mx_row2(p) != (r == 1))
        continue;
      const uint8_t key = mx_key(mx.l.rows[p]);
      if (p > mx.l.first && mx_row2(p - 1) == mx_row2(p) && mx_key(mx.l.rows[p - 1]) == key)
        continue;                       // not the first of its group in this row
      uint8_t q = p;
      while (q + 1 < mx.l.first + mx.l.vis && mx_row2(q + 1) == mx_row2(p) && mx_key(mx.l.rows[q + 1]) == key)
        q++;
      const int16_t x = mx_x(p);
      const int16_t end = mx_x(q) + mx_w(q);
      char buf[4];
      if (key >= 1 && key <= 16)
        snprintf_P(buf, sizeof(buf), PSTR("%u"), key);
      else
        strcpy_P(buf, key == 17 ? PSTR("OMN") : PSTR("SEQ"));   // SEQ: no MIDI input, the sequencer plays it
      const int16_t tx = x + 1 + (int16_t)strlen(buf) * CHAR_width_small + 2;
      display.setTextSize(1);
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      display.setCursor(x + 1, y);
      display.print(buf);
      if (tx < end)
        display.fillRect(tx, y + 3, end - tx, 1, GREY2);   // (fillRect: every display driver has it, the ESP's no drawFast*Line)
      display.fillRect(end - 1, y + 3, 1, 4, GREY2);     // the group's end
    }
  }
}

// one bottom-row button in TouchButton geometry; style 0 = off, 1 = MUTE on, 2 = SOLO on, 3 = not available
FLASHMEM static void mx_draw_bottom_button(int16_t x, const char* label, const char* sub, uint8_t style)
{
  const ColorCombo off = TouchButton::getColors(TouchButton::BUTTON_NORMAL);
  const ColorCombo na = TouchButton::getColors(TouchButton::BUTTON_INACTIVE);
  uint16_t bg = off.bg, fg = off.text;
  if (style == 1) { bg = RED; fg = COLOR_SYSTEXT; }
  else if (style == 2) { bg = YELLOW; fg = COLOR_BACKGROUND; }
  else if (style == 3) { bg = na.bg; fg = na.text; }
  checkWebRemote();
  display.fillRect(x, MX_BTN_Y, TouchButton::BUTTON_SIZE_X, TouchButton::BUTTON_SIZE_Y, bg);
  display.setTextColor(fg, bg);
  display.setTextSize(1);
  display.setCursor(x + 5, MX_BTN_Y + 5);
  display.print(label);
  display.setTextSize(2);
  display.setCursor(x + (TouchButton::BUTTON_SIZE_X - (int16_t)strlen(sub) * CHAR_width) / 2, MX_BTN_Y + 15);
  display.print(sub);
}

// MUTE + SOLO buttons for the selected channel
FLASHMEM static void mx_draw_ms_buttons()
{
  const uint8_t i = mx.sel;
  const uint32_t b = mx_bit(i);
  if (i == MX_MST)
    mx_draw_bottom_button(GRID.X[1], PSTR("CLEAR"), PSTR("M/S"), (mx.mute | mx.solo) ? 0 : 3);
  else
    mx_draw_bottom_button(GRID.X[1], PSTR("MUTE"), (mx.mute & b) ? PSTR("ON") : PSTR("OFF"), (mx.mute & b) ? 1 : 0);

  if (MX_INSTR_MASK & b)
    mx_draw_bottom_button(GRID.X[2], PSTR("SOLO"), (mx.solo & b) ? PSTR("ON") : PSTR("OFF"), (mx.solo & b) ? 2 : 0);
  else
    mx_draw_bottom_button(GRID.X[2], PSTR("SOLO"), PSTR("-"), 3);
}

// selected = red outline, edit mode = double red outline
FLASHMEM static void mx_draw_frame(uint8_t p)
{
  const bool selected = (mx.l.ids[p] == mx.sel);
  const int16_t x = mx_x(p);
  const int16_t y = MX_BODY_Y + mx_dy(p);
  checkWebRemote();
  display.drawRect(x, y, mx_w(p), MX_BODY_H, selected ? RED : GREY3);
  display.drawRect(x + 1, y + 1, mx_w(p) - 2, MX_BODY_H - 2, (selected && global_edit_state) ? RED : COLOR_BACKGROUND);
}

FLASHMEM static void mx_draw_level(uint8_t p, uint8_t v)
{
  const int16_t lx = mx_x(p) + 2;
  const int16_t bot = mx_lane_bot(p);
  const int16_t h = (int16_t)v * MX_LANE_H / 100;
  const bool silent = mx_is_silenced(mx.l.ids[p]);

  checkWebRemote();
  if (h < MX_LANE_H)
    display.fillRect(lx, mx_lane_top(p), MX_LVL_W, MX_LANE_H - h, COLOR_BACKGROUND);
  if (h > 0)
    display.fillRect(lx, bot - h, MX_LVL_W, h, silent ? GREY3 : mx_dim(mx_color(mx.l.ids[p])));
  // fader cap
  display.fillRect(lx, bot - (h < 2 ? 2 : h), MX_LVL_W, 2, silent ? GREY2 : COLOR_SYSTEXT);
}

FLASHMEM static void mx_draw_value(uint8_t p, uint8_t v)
{
  char buf[4];
  snprintf_P(buf, sizeof(buf), PSTR("%3u"), v);
  display.setTextSize(1);
  display.setTextColor(mx.l.ids[p] == mx.sel ? COLOR_SYSTEXT : GREY2, COLOR_BACKGROUND);
  display.setCursor(mx_x(p) + (mx_w(p) - 3 * CHAR_width_small) / 2, MX_BODY_Y + mx_dy(p) + MX_VAL_DY);
  display.print(buf);
}

FLASHMEM static void mx_draw_strip(uint8_t p)
{
  checkWebRemote();
  display.fillRect(mx_x(p) + 2, MX_BODY_Y + mx_dy(p) + 2, mx_w(p) - 4, MX_BODY_H - 4, COLOR_BACKGROUND);

  const uint8_t id = mx.l.ids[p];
  const uint8_t v = mx_level(id);
  mx_draw_label(p);
  mx_draw_status(p);
  mx_draw_frame(p);
  mx_draw_level(p, v);
  mx_draw_value(p, v);
  mx.shown[id] = v;
}

FLASHMEM static void mx_draw_info_value()
{
  const uint8_t v = mx.shown[mx.sel];
  const bool silent = mx_is_silenced(mx.sel);
  char buf[4];
  snprintf_P(buf, sizeof(buf), PSTR("%3u"), v);
  display.setTextSize(2);
  display.setTextColor(silent ? GREY2 : COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(MX_INFO_X + mx.l.info_w - 6 - 3 * CHAR_width, MX_INFO_Y + 6);
  display.print(buf);

  // big level bar of the selected channel (outline drawn once in mx_draw_page)
  const int16_t bw = mx_bar_w();
  const int16_t f = (int16_t)v * bw / 100;
  checkWebRemote();
  if (f > 0)
    display.fillRect(MX_INFO_BAR_X, MX_INFO_BAR_Y, f, MX_INFO_BAR_H, silent ? GREY3 : mx_dim(mx_color(mx.sel)));
  if (f < bw)
    display.fillRect(MX_INFO_BAR_X + f, MX_INFO_BAR_Y, bw - f, MX_INFO_BAR_H, COLOR_BACKGROUND);
}

// a MIDI CC mapping message (midi_cc_mapping.h) shown in the hint bar for a while
#define MX_MSG_MS 2500
static char mx_msg_buf[31];          // the hint bar holds 30 small characters
static uint32_t mx_msg_until = 0;

FLASHMEM static void mx_draw_info_hint()
{
  const uint16_t bg = global_edit_state ? RED : COLOR_BACKGROUND;
  checkWebRemote();
  display.fillRect(MX_INFO_BAR_X - 1, MX_INFO_HINT_Y, mx_bar_w() + 2, 15, bg);
  display.setTextSize(1);
  display.setTextColor(global_edit_state ? COLOR_SYSTEXT : GREY2, bg);
  display.setCursor(MX_INFO_BAR_X + 4, MX_INFO_HINT_Y + 4);
  if (mx_msg_buf[0]) {
    display.setTextColor(global_edit_state ? COLOR_SYSTEXT : YELLOW, bg);
    display.print(mx_msg_buf);
  }
  else if (global_edit_state)
    display.print(F("TURN:LEVEL  PUSH:DONE HOLD:M/S"));
  else
    display.print(F("TURN:SELECT PUSH:EDIT HOLD:M/S"));
}

FLASHMEM static void mx_draw_info()
{
  const int8_t p = mx_pos(mx.sel);
  if (p < 0)
    return;
  const int16_t iw = mx.l.info_w;
  checkWebRemote();
  display.fillRect(MX_INFO_X + 3, MX_INFO_Y, iw - 3, MX_INFO_BAR_Y - 1 - MX_INFO_Y, COLOR_BACKGROUND);
  display.fillRect(MX_INFO_X, MX_INFO_Y, 3, MX_INFO_H, mx_color(mx.sel));
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(MX_INFO_X + 9, MX_INFO_Y + 6);
  display.print(mx_name(p));
  // the MIDI channel (an engine's), its layer
  display.fillRect(MX_INFO_BAR_X - 1, MX_INFO_CH_Y, mx_bar_w() + 2, 8, COLOR_BACKGROUND);
  const uint8_t r = mx.l.rows[p];
  if (r < ENGINE_COUNT) {
    const uint8_t key = mx_key(r);
    uint8_t layer = 0;
    for (uint8_t q = 0; q + 2 < mx.l.n; q++)
      layer += mx_key(mx.l.rows[q]) == key;
    char buf[32];
    if (key >= 1 && key <= 16)
      snprintf_P(buf, sizeof(buf), PSTR("MIDI CH %u"), key);
    else
      strcpy_P(buf, key == 17 ? PSTR("MIDI CH OMNI") : PSTR("SEQ: SEQUENCER ONLY"));
    if (layer > 1 && key >= 1)
      snprintf_P(buf + strlen(buf), sizeof(buf) - strlen(buf), PSTR("  LAYER OF %u"), layer);
    display.setTextSize(1);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(MX_INFO_BAR_X, MX_INFO_CH_Y);
    display.print(buf);
  }
  mx_draw_info_value();
  mx_draw_info_hint();
}

// the title line; scrolling: which instrument strips are shown
FLASHMEM static void mx_draw_title()
{
  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setCursor(2, 3);
  display.print(F("MIXER"));
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  char buf[24];
  const uint8_t ni = mx.l.n - 2;
  if (mx.l.vis < ni)
    snprintf_P(buf, sizeof(buf), PSTR("%c STRIPS %u-%u OF %u %c"), mx.l.first > 0 ? '<' : ' ', mx.l.first + 1,
               mx.l.first + mx.l.vis, ni, mx.l.first + mx.l.vis < ni ? '>' : ' ');
  else
    strcpy_P(buf, PSTR("DRAG TO SET LEVEL"));
  checkWebRemote();
  display.fillRect(DISPLAY_WIDTH - 21 * CHAR_width_small - 2, 3, 21 * CHAR_width_small, 8, COLOR_BACKGROUND);
  display.setCursor(DISPLAY_WIDTH - (int16_t)strlen(buf) * CHAR_width_small - 2, 3);
  display.print(buf);
}

// the strips, the channel lines, the info panel (after a new list or layout: all of it)
FLASHMEM static void mx_draw_page()
{
  checkWebRemote();
  display.fillRect(0, 0, DISPLAY_WIDTH, MX_BTN_Y, COLOR_BACKGROUND);
  memset(mx.peak, 0, sizeof(mx.peak));
  mx_draw_title();
  display.drawRect(MX_INFO_BAR_X - 1, MX_INFO_BAR_Y - 1, mx_bar_w() + 2, MX_INFO_BAR_H + 2, GREY3);

  for (uint8_t p = 0; p < mx.l.n; p++)
    if (mx_visible(p))
      mx_draw_strip(p);
  mx_draw_channels();

  mx_draw_info();
  mx_draw_ms_buttons();
  TouchButton::drawButton(GRID.X[3], GRID.Y[5], PSTR("LEVEL"), PSTR("-"), TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("LEVEL"), PSTR("+"), TouchButton::BUTTON_NORMAL);
}

// the strip list again (setup, channels, plugins, layout changed): true if it did
FLASHMEM static bool mx_rebuild(bool force)
{
  mx_list_t l;
  mx_build(l);
  l.first = mx.l.first;
  // the selection: kept by its id; gone (left out): the strip now where it was
  if (mx_list_pos(l, mx.sel) < 0) {
    const int8_t old = mx_pos(mx.sel);
    uint8_t p = old < 0 ? 0 : (uint8_t)old;
    if (p >= l.n - 2)
      p = l.n > 2 ? l.n - 3 : l.n - 1;
    mx.sel = l.ids[p];
  }
  mx_layout(l, mx.sel, mx.fit);
  const uint32_t sig = mx_signature(l, mx.fit) ^ ((uint32_t)l.first << 24);
  if (!force && sig == mx.sig)
    return false;
  mx.sig = sig;
  mx.l = l;
  return true;
}

// ---- interaction ----
FLASHMEM static void mx_select_pos(int16_t s)
{
  s = constrain(s, 0, mx.l.n - 1);
  const int8_t old = mx_pos(mx.sel);
  if (s == old)
    return;
  mx.sel = mx.l.ids[s];
  if (!mx_visible(s)) {                 // scrolls
    mx_rebuild(true);
    mx_draw_page();
    return;
  }
  if (old >= 0) {
    mx_draw_frame(old);
    mx_draw_label(old);
    mx_draw_value(old, mx.shown[mx.l.ids[old]]);
  }
  mx_draw_frame(s);
  mx_draw_label(s);
  mx_draw_value(s, mx.shown[mx.sel]);
  mx_draw_info();
  mx_draw_ms_buttons();
}

// redraws strip p if its level differs from what is on screen
FLASHMEM static void mx_refresh(uint8_t p)
{
  const uint8_t id = mx.l.ids[p];
  const uint8_t v = mx_level(id);
  if (v == mx.shown[id])
    return;
  mx.shown[id] = v;
  if (!mx_visible(p))
    return;
  mx_draw_level(p, v);
  mx_draw_value(p, v);
  if (id == mx.sel)
    mx_draw_info_value();
}

// after MUTE/SOLO changed: redraw buttons and fader colors of all strips
FLASHMEM static void mx_refresh_all_states()
{
  for (uint8_t p = 0; p < mx.l.n; p++) {
    const uint8_t id = mx.l.ids[p];
    mx.shown[id] = mx_level(id);
    if (!mx_visible(p))
      continue;
    mx_draw_status(p);
    mx_draw_level(p, mx.shown[id]);
    mx_draw_value(p, mx.shown[id]);
  }
  mx_draw_info_value();
  mx_draw_ms_buttons();
}

// ---- right LED ring and OLEDs (MAM boards) ----
// The ring shows the selected channel's level while it is edited and for a moment
// after a level change without edit mode (touch fader, LEVEL - / + buttons).
#define MX_LED_HOLD_MS 1500
static uint32_t mx_led_until = 0;

FLASHMEM static uint8_t mx_led_ring_value(int16_t& value, int16_t& minVal, int16_t& maxVal)
{
  if (!global_edit_state && (int32_t)(millis() - mx_led_until) >= 0) return 1;
  value = mx_level(mx.sel);
  minVal = 0;
  maxVal = 100;
  return 2;
}

// left OLED: BACK (and START / STOP SEQ.); right OLED: the selected channel, its
// level ("LVL 80"), M = muted, S = solo; "> 80" while the level is edited
FLASHMEM static void mx_oled_update()
{
#ifdef OLED_DISPLAYS
  helptext_oled_l(back_text);
  char out[21], l2[11];
  const char* ms = (mx.mute & mx_bit(mx.sel)) ? PSTR(" M") : ((mx.solo & mx_bit(mx.sel)) ? PSTR(" S") : PSTR(""));
  snprintf(l2, sizeof l2, global_edit_state ? PSTR("> %d%s") : PSTR("LVL %d%s"), mx_level(mx.sel), ms);   // "LVL 100 M": 9
  const int8_t p = mx_pos(mx.sel);
  snprintf(out, sizeof out, PSTR("%-10.10s%s"), p >= 0 ? mx_name(p) : PSTR(""), l2);
  helptext_oled_r(out);
#endif
}

// ---- MIDI CC mappings (midi_cc_mapping.h, included further down) ----
// Level access (by strip id) for the MIXER lines of midi_cc_params.h: through the mixer, so a
// silenced (MUTE / SOLO) channel only remembers the new level. Before the
// mixer page was ever opened its RAM2 state is garbage: then the engine level.
FLASHMEM static uint8_t mx_cc_get(uint8_t i)
{
  if (i >= MX_IDS) return 0;
  return mx_state_valid() ? mx_level(i) : mx_raw_get(i);
}

FLASHMEM static bool mx_cc_set(uint8_t i, int16_t value)
{
  if (i >= MX_IDS) return false;
  return mx_state_valid() ? mx_set_level(i, value) : mx_raw_set(i, value);
}

// a message in the info panel's hint bar (only called while the mixer is shown)
FLASHMEM static void mx_show_msg(const char* m)
{
  strlcpy(mx_msg_buf, m, sizeof(mx_msg_buf));
  mx_msg_until = millis() + MX_MSG_MS;
  mx_draw_info_hint();
}

FLASHMEM static void mx_change(uint8_t id, int16_t value)
{
  mx_led_until = millis() + MX_LED_HOLD_MS;
  const int8_t p = mx_pos(id);
  if (mx_set_level(id, value) && p >= 0)
    mx_refresh(p);
  mx_oled_update();
}

FLASHMEM static void mx_toggle_mute(uint8_t i)
{
  if (MX_MUTE_MASK & mx_bit(i))
    mx.mute ^= mx_bit(i);
  mx_apply_mutes();
  mx_refresh_all_states();
}

FLASHMEM static void mx_toggle_solo(uint8_t i)
{
  if (MX_INSTR_MASK & mx_bit(i))
    mx.solo ^= mx_bit(i);
  mx_apply_mutes();
  mx_refresh_all_states();
}

FLASHMEM static void mx_clear_mute_solo()
{
  mx.mute = 0;
  mx.solo = 0;
  mx_apply_mutes();
  mx_refresh_all_states();
}

// encoder long press: instruments cycle off -> MUTE -> SOLO -> off,
// REVERB toggles MUTE, MASTER clears all
FLASHMEM static void mx_cycle_mute_solo(uint8_t i)
{
  const uint32_t b = mx_bit(i);
  if (i == MX_MST) {
    mx_clear_mute_solo();
    return;
  }
  if (i == MX_REV) {
    mx_toggle_mute(i);
    return;
  }
  if (!(mx.mute & b) && !(mx.solo & b)) {
    mx.mute |= b;
  }
  else if ((mx.mute & b) && !(mx.solo & b)) {
    mx.mute &= ~b;
    mx.solo |= b;
  }
  else {
    mx.mute &= ~b;
    mx.solo &= ~b;
  }
  mx_apply_mutes();
  mx_refresh_all_states();
}

// strip position under the finger, -1 = none
FLASHMEM static int8_t mx_hit(int16_t tx, int16_t ty)
{
  for (uint8_t p = 0; p < mx.l.n; p++) {
    if (!mx_visible(p))
      continue;
    const int16_t y = MX_HDR_Y + mx_dy(p);
    if (ty < y || ty >= y + MX_ROW_H)
      continue;
    const int16_t x = mx_x(p);
    if (tx >= x - 1 && tx < x + mx_w(p) + 1)
      return (int8_t)p;
  }
  return -1;
}

// ---- meters ----
// peak (0..1) -> meter height, -48 dB .. 0 dB
FLASHMEM static uint8_t mx_peak_h(float p)
{
  if (!(p > 0.004f)) // also catches NaN
    return 0;
  if (p >= 1.0f)
    return MX_LANE_H;
  const float h = (20.0f * log10f(p) + 48.0f) * (MX_LANE_H / 48.0f);
  return (h <= 0.0f) ? 0 : (h >= MX_LANE_H) ? MX_LANE_H : (uint8_t)h;
}

// fill meter heights [a, b) using the green / yellow / red zones
FLASHMEM static void mx_meter_fill(int16_t x, int16_t w, int16_t bot, int16_t a, int16_t b)
{
  if (a < MX_ZONE_YEL) {
    const int16_t e = b < MX_ZONE_YEL ? b : MX_ZONE_YEL;
    display.fillRect(x, bot - e, w, e - a, GREEN);
  }
  if (b > MX_ZONE_YEL && a < MX_ZONE_RED) {
    const int16_t s = a > MX_ZONE_YEL ? a : MX_ZONE_YEL;
    const int16_t e = b < MX_ZONE_RED ? b : MX_ZONE_RED;
    display.fillRect(x, bot - e, w, e - s, YELLOW);
  }
  if (b > MX_ZONE_RED) {
    const int16_t s = a > MX_ZONE_RED ? a : MX_ZONE_RED;
    display.fillRect(x, bot - b, w, b - s, RED);
  }
}

FLASHMEM static void mx_meter(int16_t x, int16_t w, int16_t bot, uint8_t slot, float peak)
{
  const uint8_t h = mx_peak_h(peak);
  uint8_t& d = mx.peak[slot];
  checkWebRemote();
  if (h > d) {
    mx_meter_fill(x, w, bot, d, h);
    d = h;
  }
  else if (d > 0) {
    const uint8_t fall = d >= 2 ? 2 : 1;
    display.fillRect(x, bot - d, w, fall, COLOR_BACKGROUND);
    d -= fall;
  }
}

FLASHMEM static void mx_update_meters()
{
  for (uint8_t p = 0; p < mx.l.n; p++) {
    if (!mx_visible(p))
      continue;
    const uint8_t id = mx.l.ids[p];
    const int16_t x = mx_met_x(p);
    if (id < ENGINE_COUNT) {
      mx_meter(x, mx_met_w(p), mx_lane_bot(p), id, engine_peak(id));
      continue;
    }
    // REVERB, MASTER: stereo
    const bool rev = (id == MX_REV);
    const float l = rev ? mx_pk(reverb_return_peak_l) : mx_pk(master_peak_l);
    const float r = rev ? mx_pk(reverb_return_peak_r) : mx_pk(master_peak_r);
    const int16_t half = (mx_met_w(p) - 1) / 2;
    mx_meter(x, half, mx_lane_bot(p), id, l);
    mx_meter(x + half + 1, half, mx_lane_bot(p), MX_IDS + (rev ? 0 : 1), r);
  }
}

// called by handle_touchscreen_mixer() (touch.cpp) every TOUCH_MAX_REFRESH_RATE_MS
FLASHMEM void mixer_touch_update(void)
{
  mx_oled_update();     // selection, level, edit mode, MUTE / SOLO (only a changed text is sent)
  if (numTouchPoints > 0) {
    const int16_t tx = ts.p.x;
    const int16_t ty = ts.p.y;

    switch (mx.touch) {
    case MX_T_IDLE: {
      mx.touch = MX_T_OTHER;
      const int8_t s = mx_hit(tx, ty);
      if (s >= 0) {
        // latch the shared touch flag, so sliding onto BACK while dragging does not quit the page
        TouchButton::isAreaPressed(0, 0, DISPLAY_WIDTH, MX_BTN_Y);
        mx_select_pos(s);
        mx.touch = MX_T_ARMED;
        mx.p0 = ty;
      }
      else if (tx >= MX_HF_X && tx < MX_HF_X + mx_bar_w() + 12 && ty >= MX_HF_Y && ty < MX_HF_Y + MX_HF_H) {
        TouchButton::isAreaPressed(0, 0, DISPLAY_WIDTH, MX_BTN_Y);
        mx.touch = MX_T_H_ARMED;
        mx.p0 = tx;
      }
      else if (TouchButton::isPressed(GRID.X[1], GRID.Y[5])) { // MUTE, or CLEAR M/S on MASTER
        if (mx.sel == MX_MST)
          mx_clear_mute_solo();
        else
          mx_toggle_mute(mx.sel);
      }
      else if (TouchButton::isPressed(GRID.X[2], GRID.Y[5])) { // SOLO
        mx_toggle_solo(mx.sel);
      }
      else if (TouchButton::isPressed(GRID.X[3], GRID.Y[5]) || TouchButton::isPressed(GRID.X[4], GRID.Y[5])) {
        mx.step = (tx >= GRID.X[4]) ? 1 : -1;
        mx.touch = MX_T_BTN;
        mx_change(mx.sel, (int16_t)mx_level(mx.sel) + mx.step);
        mx.t_next = millis() + 400;
      }
      break;
    }

    case MX_T_ARMED: // small dead zone, so a tap only selects
      if (ty - mx.p0 > 3 || mx.p0 - ty > 3) {
        mx.touch = MX_T_DRAG;
        mx.p0 = ty;
        mx.v0 = mx_level(mx.sel);
      }
      break;

    case MX_T_DRAG:
      mx_change(mx.sel, (int16_t)mx.v0 + (int16_t)(((int32_t)(mx.p0 - ty) * 100) / MX_LANE_H));
      break;

    case MX_T_H_ARMED: // same dead zone as the vertical faders
      if (tx - mx.p0 > 3 || mx.p0 - tx > 3) {
        mx.touch = MX_T_H_DRAG;
        mx.p0 = tx;
        mx.v0 = mx_level(mx.sel);
      }
      break;

    case MX_T_H_DRAG: // relative, about 2 px per step: finer than the vertical faders
      mx_change(mx.sel, (int16_t)mx.v0 + (int16_t)(((int32_t)(tx - mx.p0) * 100) / mx_bar_w()));
      break;

    case MX_T_BTN:
      if ((int32_t)(millis() - mx.t_next) >= 0) {
        mx_change(mx.sel, (int16_t)mx_level(mx.sel) + mx.step);
        mx.t_next = millis() + 60;
      }
      break;

    default:
      break;
    }
  }
  else {
    mx.touch = MX_T_IDLE;
  }

  mx_update_meters();

  // follow changes made elsewhere: the strips (setup, channels, plugins),
  // the levels (MIDI CC, remote, other pages)
  if ((int32_t)(millis() - mx.t_poll) >= 0) {
    mx.t_poll = millis() + 150;
    if (mx_rebuild(false)) {
      mx_adopt_outside_changes();
      mx_apply_mutes();                 // an engine back in the setup: SOLO silences it
      mx_draw_page();
      return;
    }
    if (mx_adopt_outside_changes())
      mx_refresh_all_states();
    for (uint8_t p = 0; p < mx.l.n; p++)
      mx_refresh(p);
    if (mx_msg_buf[0] && (int32_t)(millis() - mx_msg_until) >= 0) {   // MIDI CC message over
      mx_msg_buf[0] = '\0';
      mx_draw_info_hint();
    }
  }
}

FLASHMEM void UI_func_mixer(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    unregisterScope();
    encoderDir[ENC_R].reset();
    global_edit_state = false;

    // MUTE/SOLO and the selection survive leaving the page; garbage after power-up does not
    mx_state_init();
    mx.touch = MX_T_IDLE;
    mx.t_poll = millis();
    mx_rebuild(true);
    mx_msg_buf[0] = '\0';         // no MIDI CC message left from the last visit
    mx_adopt_outside_changes();   // e.g. a performance was loaded meanwhile
    mx_apply_mutes();

    display.fillScreen(COLOR_BACKGROUND);
    mx_draw_page();
    registerTouchHandler(handle_touchscreen_mixer);
    set_led_ring_source(mx_led_ring_value);       // right LED ring: the selected level
    mx_oled_update();
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (!global_edit_state)
        mx_select_pos((int16_t)mx_pos(mx.sel) + e.dir);
      else
        mx_change(mx.sel, (int16_t)mx_level(mx.sel) + e.dir * (int16_t)e.speed);
    }
    if (e.longPressed) {
      mx_cycle_mute_solo(mx.sel);
    }
    else if (e.pressed) {
      global_edit_state = !global_edit_state;
      const int8_t p = mx_pos(mx.sel);
      if (p >= 0)
        mx_draw_frame(p);
      mx_draw_info_hint();
    }
    mx_oled_update();
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    set_led_ring_source(NULL);
    encoderDir[ENC_R].reset();
    global_edit_state = false;
    display.fillScreen(COLOR_BACKGROUND);
  }
}

// test aid of the ports' control command "mixer": the strips in their order
// (the page's list, built afresh: also while another page is open).
// "mixer": strips=N order=EP,MS1,...,REV,MST groups=1:EP/2:MS1/6:DX1,DX2/.../OFF:TR1
// sel=ID mute=A,B solo=C silenced=... cols= row2= first= shown= SHORT=LEVEL...
// (the level the fader shows); "mixer SHORT" (or REV, MST): that strip's
// position and geometry (x, y of its fader frame's top, w, h), level, raw
// (the engine's variable), mute, solo, channel; "mixer fit N": at most N
// instrument strips shown (0: what fits), to see the scrolling
FLASHMEM void mixer_command(const char* args, char* reply, size_t size)
{
  while (*args == ' ')
    args++;
  mx_state_init();
  if (strncmp_P(args, PSTR("fit"), 3) == 0) {
    const long n = strtol(args + 3, NULL, 10);
    mx.fit = (uint8_t)constrain(n, 0, (long)MX_IDS);
    snprintf_P(reply, size, PSTR("fit=%u"), mx.fit);
    return;
  }
  mx_list_t l;
  mx_build(l);
  l.first = mx.l.first;
  mx_layout(l, mx.sel, mx.fit);
  if (*args) {
    for (uint8_t p = 0; p < l.n; p++) {
      if (strcmp(args, mx_short(l, p)) != 0)
        continue;
      const mx_list_t keep = mx.l;      // the geometry helpers read mx.l
      mx.l = l;
      const uint8_t id = l.ids[p];
      snprintf_P(reply, size, PSTR("pos=%u visible=%u x=%d y=%d w=%d h=%d level=%u raw=%u mute=%u solo=%u channel=%u"),
                 p, mx_visible(p) ? 1 : 0, mx_x(p), MX_BODY_Y + mx_dy(p), mx_w(p), MX_BODY_H, mx_level(id),
                 mx_raw_get(id), (mx.mute & mx_bit(id)) ? 1 : 0, (mx.solo & mx_bit(id)) ? 1 : 0,
                 l.rows[p] < ENGINE_COUNT ? engine_channel(l.rows[p]) : 0);
      mx.l = keep;
      return;
    }
    snprintf_P(reply, size, PSTR("error=no strip %s"), args);
    return;
  }
  size_t n = snprintf_P(reply, size, PSTR("strips=%u order="), l.n);
  for (uint8_t p = 0; p < l.n && n < size; p++)
    n += snprintf_P(reply + n, size - n, PSTR("%s%s"), p ? PSTR(",") : PSTR(""), mx_short(l, p));
  n += snprintf_P(reply + n, n < size ? size - n : 0, PSTR(" groups="));
  for (uint8_t p = 0; p + 2 < l.n && n < size; p++) {
    const uint8_t key = mx_key(l.rows[p]);
    const bool start = p == 0 || mx_key(l.rows[p - 1]) != key;
    if (start && key >= 1 && key <= 16)
      n += snprintf_P(reply + n, size - n, PSTR("%s%u:"), p ? PSTR("/") : PSTR(""), key);
    else if (start)
      n += snprintf_P(reply + n, size - n, PSTR("%s%s:"), p ? PSTR("/") : PSTR(""), key == 17 ? PSTR("OMNI") : PSTR("SEQ"));
    else
      n += snprintf_P(reply + n, size - n, PSTR(","));
    if (n < size)
      n += snprintf_P(reply + n, size - n, PSTR("%s"), mx_short(l, p));
  }
  const char* const sets[3] = { PSTR(" mute="), PSTR(" solo="), PSTR(" silenced=") };
  const uint32_t masks[3] = { mx.mute, mx.solo, mx.silenced };
  for (uint8_t s = 0; s < 3 && n < size; s++) {
    n += snprintf_P(reply + n, size - n, PSTR("%s"), sets[s]);
    bool any = false;
    for (uint8_t id = 0; id < MX_IDS && n < size; id++)
      if (masks[s] & mx_bit(id)) {
        const char* name = id == MX_REV ? PSTR("REV") : id == MX_MST ? PSTR("MST") : engine_get(id)->short_name;
        n += snprintf_P(reply + n, size - n, PSTR("%s%s"), any ? PSTR(",") : PSTR(""), name);
        any = true;
      }
    if (!any && n < size)
      n += snprintf_P(reply + n, size - n, PSTR("-"));
  }
  const int8_t sp = mx_list_pos(l, mx.sel);
  if (n < size)
    n += snprintf_P(reply + n, size - n, PSTR(" sel=%s cols=%u row2=%u first=%u shown=%u"),
                    sp >= 0 ? mx_short(l, sp) : PSTR("-"), l.cols, l.row2, l.first, l.vis);
  for (uint8_t p = 0; p < l.n && n < size; p++)
    n += snprintf_P(reply + n, size - n, PSTR(" %s=%u"), mx_short(l, p), mx_level(l.ids[p]));
}

// ---- SIDECHAIN page: the targets ------------------------------------------
// menu 0..3: TRIGGER, SOURCE, SPEED, STEPS; 4..16 the targets, each a row:
// the send (COMPRESSED) and 100 - send (UNCOMPRESSED)
enum : uint8_t {
  SC_MENU_FIRST = 4,
  SC_MENU_MSYNTH1 = 7,      // MSYNTH1 / MSYNTH2 share one send
  SC_MENU_FX = 14,          // DELAY A, DELAY B, REVERB
  SC_MENU_LAST = 16
};
static const char sc_names[SC_MENU_LAST - SC_MENU_FIRST + 1][8] PROGMEM = {
  "DEXED1", "DEXED2", "EPIANO", "MSYNTH1", "MSYNTH2", "BRAIDS",
  "TRIO1", "TRIO2", "ANALOG1", "ANALOG2",
  "DELAY A", "DELAY B", "REVERB"
};
FLASHMEM static uint8_t sc_row(uint8_t m) { return (uint8_t)(m + 6); }   // rows 10..22

// the send of a target (NULL: not a target)
FLASHMEM static uint8_t* sc_send_ptr(uint8_t m)
{
  switch (m) {
  case 4:  return &configuration.dexed[0].sidechain_send;
  case 5:  return &configuration.dexed[1].sidechain_send;
  case 6:  return &configuration.epiano.sidechain_send;
  case 7:
  case 8:  return &microsynth[0].sidechain_send;      // both MicroSynths: one sidechain input
  case 9:  return &braids_osc.sidechain_send;
  case 10: return &trio_osc[0].sidechain_send;
  case 11: return &trio_osc[1].sidechain_send;
  case 12: return &analog_osc[0].sidechain_send;
  case 13: return &analog_osc[1].sidechain_send;
  case 14: return &configuration.fx.delay1_sidechain_send;
  case 15: return &configuration.fx.delay2_sidechain_send;
  case 16: return &configuration.fx.reverb_sidechain_send;
  default: return NULL;
  }
}

// both bars of a target row (sel: the menu item for the highlight, 99 = none)
FLASHMEM static void sc_print_row(uint8_t m, uint8_t sel)
{
  const uint8_t* p = sc_send_ptr(m);
  if (!p) return;
  print_small_intbar(11, sc_row(m), *p, sel, 1, 1);
  print_small_intbar(23, sc_row(m), 100 - *p, 99, 1, 1);
}

FLASHMEM void print_sidechain_static_texts()
{
  setCursor_textGrid_small(1, 1);
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(F("SIDECHAIN"));
  helptext_l(back_text);
  helptext_r(F("< > SELECT PARAM"));
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  setCursor_textGrid_small(1, 4);
  display.print(F("TRIGGER"));

  setCursor_textGrid_small(1, 5);
  display.print(F("SOURCE"));

  setCursor_textGrid_small(1, 6);
  display.print(F("SPEED"));

  setCursor_textGrid_small(19, 6);
  display.print(F("OR"));
  setCursor_textGrid_small(25, 6);
  display.print(F("/16 STEPS"));

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid_small(1, 8);
  display.print(F("TARGETS"));

  display.setTextColor(GREY2, COLOR_BACKGROUND);
  setCursor_textGrid_small(11, 8);
  display.print(F("COMPRESSED"));
  setCursor_textGrid_small(23, 8);
  display.print(F("UNCOMPRESSED"));

  // the target rows: names, then (below) both bars of every row
  for (uint8_t m = SC_MENU_FIRST; m <= SC_MENU_LAST; m++) {
    setCursor_textGrid_small(1, sc_row(m));
    display.print(sc_names[m - SC_MENU_FIRST]);
  }

  // display.setTextSize(2);

  setModeColor(0);
  setCursor_textGrid_small(11, 4);
  if (sidechain_active)
  {
    display.print(F("ON "));
  }
  else
  {
    display.print(F("OFF"));
  }

  setModeColor(1);
  setCursor_textGrid_small(11, 5);
  print_formatted_number(sidechain_sample_number, 3);
  show_no_grid(6 * CHAR_height_small + 2, 15 * CHAR_width_small, 14, basename(drum_config[sidechain_sample_number].name));

  for (uint8_t m = SC_MENU_FIRST; m <= SC_MENU_LAST; m++)
    sc_print_row(m, m);


  char displayname[8] = { 0, 0, 0, 0, 0, 0, 0 };
  setCursor_textGrid_small(11, 6);
  snprintf_P(displayname, sizeof(displayname), PSTR("%04d"), sidechain_speed);
  display.print(displayname);

  setCursor_textGrid_small(16, 6);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.print(PSTR("MS"));

  setCursor_textGrid_small(23, 6);
  snprintf_P(displayname, sizeof(displayname), PSTR("%02d"), sidechain_steps);
  display.print(displayname);

  setCursor_textGrid_small(36, 6);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  print_formatted_number(seq_current_bpm(), 3);
  setCursor_textGrid_small(40, 6);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.print(PSTR("BPM"));


  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void print_sidechain_editor_values()
{
  char displayname[8] = { 0, 0, 0, 0, 0, 0, 0 };
  if (menu_item_check(0))
  {
    setModeColor(0);
    setCursor_textGrid_small(11, 4);
    if (sidechain_active)
    {
      display.print(F("ON "));
    }
    else
    {
      display.print(F("OFF"));
    }
  }

  if (menu_item_check(1))
  {
    setModeColor(1);
    setCursor_textGrid_small(11, 5);
    print_formatted_number(sidechain_sample_number, 3, 1, 1);
    show_no_grid(6 * CHAR_height_small + 2, 15 * CHAR_width_small, 14, basename(drum_config[sidechain_sample_number].name));
  }

  if (menu_item_check(3))
  {
    setModeColor(3);
    setCursor_textGrid_small(23, 6);
    //  snprintf_P(displayname, sizeof(displayname), PSTR("%02d"), sidechain_steps);
    //  display.print(displayname);
    print_formatted_number(sidechain_steps, 2, 3, 1);

    setCursor_textGrid_small(11, 6);
    snprintf_P(displayname, sizeof(displayname), PSTR("%04d"), sidechain_speed);
    display.print(displayname);
  }

  if (menu_item_check(2))
  {
    setModeColor(2);
    setCursor_textGrid_small(11, 6);
    //snprintf_P(displayname, sizeof(displayname), PSTR("%04d"), sidechain_speed);
    //display.print(displayname);
    print_formatted_number(sidechain_speed, 4, 2, 1);
  }



  for (uint8_t m = SC_MENU_FIRST; m <= SC_MENU_LAST; m++) {
    if (menu_item_check(m)) {
      setModeColor(m);
      sc_print_row(m, m);
      // MSYNTH1 / MSYNTH2 share one send (one sidechain input): show both
      if (m == SC_MENU_MSYNTH1) sc_print_row(SC_MENU_MSYNTH1 + 1, 99);
      if (m == SC_MENU_MSYNTH1 + 1) sc_print_row(SC_MENU_MSYNTH1, 99);
    }
  }
}

extern void set_sidechain_levels();

FLASHMEM void UI_func_sidechain(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();

    seq.temp_active_menu = 0;
    generic_temp_select_menu = 0;
    // global_edit_state=false;
    display.fillScreen(COLOR_BACKGROUND);

    print_sidechain_static_texts();
    print_sidechain_editor_values();
    //print_sidechain_level_indicators();
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned)
    {
      if (!global_edit_state)
      {
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir * 1, 0, SC_MENU_LAST);
      }

      else if (global_edit_state)
      {

        if (generic_temp_select_menu == 0) // sidechain on/off
        {
          sidechain_active = !sidechain_active;
        }

        else  if (generic_temp_select_menu == 1) // sidechain sample
        {
          sidechain_sample_number = constrain(sidechain_sample_number + e.dir * 1, 0, NUM_DRUMSET_CONFIG - 1);
        }

        if (generic_temp_select_menu == 2) // sidechain speed
        {
          sidechain_speed = constrain(sidechain_speed + e.dir * e.speed, 0, 5000);
        }
        if (generic_temp_select_menu == 3) // sidechain 1/16 steps
        {
          sidechain_steps = constrain(sidechain_steps + e.dir * 1, 1, 16);
          sidechain_speed = uint16_t(60000 / seq_current_bpm() / 4) * sidechain_steps;
        }

        else if (uint8_t* p = sc_send_ptr(generic_temp_select_menu)) // a target's send
        {
          *p = constrain(*p + e.dir * e.speed, 0, 100);
        }
      }
    }

    if (LCDML.BT_checkEnter())
    {
      global_edit_state = !global_edit_state;

    } // buttons END

    print_sidechain_editor_values();
    //print_sidechain_level_indicators();
    set_sidechain_levels();

    //   if (global_edit_state)
    //     helptext_r(F("SIDECHAIN TIME"));
    //   else
    //     helptext_r(F("< > SELECT INST"));
    //   display.setTextSize(2);

  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_smart_filter(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(1, 1);
    display.print(F("Drm Smart Filter"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      seq.smartfilter = !seq.smartfilter;
    }

    setCursor_textGrid(1, 2);
    if (seq.smartfilter)
      display.print(F("[ON ]"));
    else
      display.print(F("[OFF]"));
  }

  // #ifdef DEBUG
  //   print_used_samples();
  // #endif

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
  }
}

uint8_t dexed_onscreen_algo = 0;

FLASHMEM void print_voice_select_fav_search_button()
{
  switch (configuration.sys.favorites) {
  case 0:
    TouchButton::drawButton(GRID.X[5], GRID.Y[2], PSTR("ALL"), PSTR("PRESET"), TouchButton::BUTTON_NORMAL);
    break;

  case 1:
    TouchButton::drawButton(GRID.X[5], GRID.Y[2], PSTR("FAVs."), PSTR("ONLY"), TouchButton::BUTTON_NORMAL);
    break;

  case 2:
    TouchButton::drawButton(GRID.X[5], GRID.Y[2], PSTR("NON"), PSTR("FAVs."), TouchButton::BUTTON_NORMAL);
    break;

  case 3:
    TouchButton::drawButton(GRID.X[5], GRID.Y[2], PSTR("RND"), PSTR("NONFAV"), TouchButton::BUTTON_NORMAL);
    break;
  }
}

FLASHMEM void draw_algo(bool forceDraw)
{
  const uint8_t algo = MicroDexed[selected_instance_id]->getAlgorithm();
  if (forceDraw || (dexed_onscreen_algo != algo)) {
    UI_draw_FM_algorithm(algo, 120, 90);
    dexed_onscreen_algo = algo;
  }
}

FLASHMEM void set_algo(uint8_t value)
{
  MicroDexed[selected_instance_id]->setAlgorithm(value);
}
FLASHMEM uint8_t get_algo()
{
  return MicroDexed[selected_instance_id]->getAlgorithm();
}

FLASHMEM void panic_dexed_current_instance()
{
  MicroDexed[selected_instance_id]->panic();
}

FLASHMEM void print_voice_settings_in_dexed_voice_select(bool fullrefresh_text, bool fullrefresh_values)
{
  char note_name[4];
  display.setTextSize(1);

  // static content
  if (fullrefresh_text)
  {
    display.setTextSize(2);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(2 * CHAR_width_small, 2 * CHAR_height_small + 3);
    display.print(F("B"));

    display.setCursor(2 * CHAR_width_small, 4 * CHAR_height_small + 5);
    display.print(F("V"));

    display.setTextSize(1);

    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setCursor(2 * CHAR_width_small, 6);
    display.print(F("POOL "));
    display.setCursor(CHAR_width_small * 22, 6);
    display.print(F("DEXED"));
    setCursor_textGrid_small(2, 6);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("VOLUME"));
    setCursor_textGrid_small(2, 7);
    display.print(F("TRANSP."));
    if (seq.cycle_touch_element != 1)
    {
      setCursor_textGrid_small(2, 9);
      display.print(F("PAN"));
      setCursor_textGrid_small(2, 10);
      display.print(F("LOW NOTE"));
      setCursor_textGrid_small(2, 11);
      display.print(F("HI NOTE"));
      setCursor_textGrid_small(2, 12);
      display.print(F("MIDI CH"));

      setCursor_textGrid_small(2, 13);
      display.print(F("VOICE"));
      setCursor_textGrid_small(16, 13);
      display.print(F("FX"));

      setCursor_textGrid_small(2, 14);
      display.print(F("CHORUS"));
      setCursor_textGrid_small(2, 15);
      display.print(F("DELAY1"));
      setCursor_textGrid_small(2, 16);
      display.print(F("DELAY2"));
      setCursor_textGrid_small(2, 17);
      display.print(F("REVERB"));

      checkWebRemote();
      display.drawLine(1, CHAR_height * 5 - 2, DISPLAY_WIDTH - 2, CHAR_height * 5 - 2, GREY4);
      display.drawLine(CHAR_width * 18, 1, CHAR_width * 18, CHAR_height * 5 - 2, GREY4);
    }
    setCursor_textGrid_small(22, 9);
    display.setTextSize(1);
    display.setTextColor(GREY1);
    if (seq.cycle_touch_element != 1)
    {
      display.print(F("ALGO"));
      print_voice_select_fav_search_button();
      TouchButton::drawButton(GRID.X[5], GRID.Y[3], PSTR("CHANGE"), PSTR("ALGO"), TouchButton::BUTTON_NORMAL);
      TouchButton::drawButton(GRID.X[4], GRID.Y[5] - 23, PSTR("EDIT"), PSTR("VOICE"), TouchButton::BUTTON_NORMAL);
      draw_algo();
    }
  }

  display.setTextSize(1);
  if (menu_item_check(0) || fullrefresh_values)
  {
    setModeColor(0);
    display.setCursor(CHAR_width_small * 7, 6);
    print_formatted_number(configuration.dexed[selected_instance_id].pool, 2, 0, 1);
  }
  if (menu_item_check(4) || fullrefresh_values)
  {
    print_small_intbar(11, 6, configuration.dexed[selected_instance_id].sound_intensity, 4, 1, 1);
  }
  if (menu_item_check(5) || menu_item_check(0) || menu_item_check(2) || menu_item_check(3) || fullrefresh_values)
  {
    setModeColor(5);
    setCursor_textGrid_small(11, 7);
    print_formatted_number_signed(configuration.dexed[selected_instance_id].transpose - 24, 2, 5, 1);
  }
  if (seq.cycle_touch_element != 1 && !category_mode_active)
  {

    if (menu_item_check(6) || fullrefresh_values)
      print_small_panbar(11, 9, configuration.dexed[selected_instance_id].pan, 6);
    if (menu_item_check(7) || fullrefresh_values)
    {
      setModeColor(7);
      setCursor_textGrid_small(11, 10);
      print_formatted_number(configuration.dexed[selected_instance_id].lowest_note, 3, 7, 1);
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      getNoteName(note_name, configuration.dexed[selected_instance_id].lowest_note);
      setCursor_textGrid_small(15, 10);
      display.print(note_name);
    }
    if (menu_item_check(8) || fullrefresh_values)
    {
      setModeColor(8);
      setCursor_textGrid_small(11, 11);
      print_formatted_number(configuration.dexed[selected_instance_id].highest_note, 3, 8, 1);
      getNoteName(note_name, configuration.dexed[selected_instance_id].highest_note);
      setCursor_textGrid_small(15, 11);
      display.setTextColor(GREY1, COLOR_BACKGROUND);
      display.print(note_name);
    }
    if (menu_item_check(9) || fullrefresh_values)
    {
      setCursor_textGrid_small(11, 12);
      setModeColor(9);
      _print_midi_channel(configuration.dexed[selected_instance_id].midi_channel);
#if defined GLOW
      set_glow_show_text_no_grid(11 * CHAR_width_small, 12 * (CHAR_height_small + 2), 4, get_midi_channel_name(configuration.dexed[selected_instance_id].midi_channel), 9, 1);
#endif
    }

    if (menu_item_check(10) || fullrefresh_values)
    {
      setModeColor(10);
      // setCursor_textGrid_small(2, 13);
      // display.print(F("VOICE"));
      show_no_grid(13 * (CHAR_height_small + 2), 2 * CHAR_width_small, 5, PSTR("VOICE"), 10, 1);
    }
    if (menu_item_check(11) || fullrefresh_values)
    {
      setModeColor(11);
      // setCursor_textGrid_small(16, 13);
      // display.print(F("FX"));
      show_no_grid(13 * (CHAR_height_small + 2), 16 * CHAR_width_small, 2, PSTR("FX"), 11, 1);
    }

    if (menu_item_check(12) || fullrefresh_values)
      print_small_intbar(9, 14, configuration.fx.chorus_level[selected_instance_id], 12, 1, 1);

    if (menu_item_check(13) || fullrefresh_values)
      print_small_intbar(9, 15, configuration.fx.delay_level1[selected_instance_id], 13, 1, 1);

    if (menu_item_check(14) || fullrefresh_values)
      print_small_intbar(9, 16, configuration.fx.delay_level2[selected_instance_id], 14, 1, 1);

    if (menu_item_check(15) || fullrefresh_values)
      print_small_intbar(9, 17, configuration.fx.reverb_send[selected_instance_id], 15, 1, 1);

    if (menu_item_check(16) || fullrefresh_values)
    {
      setModeColor(16);
      setCursor_textGrid_small(28, 6);
      print_formatted_number(seq_current_bpm(), 3, 16, 1);
    }
  }
}

FLASHMEM void print_dexed_bank_and_voice(bool changed);
FLASHMEM void draw_favorite_icon(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);

// Redraw everything on the voice-select page that depends on the
// currently displayed instance, bypassing menu_item_check() gating.
// Only called when MIDI has changed the voice of that instance.
FLASHMEM void UI_voice_select_apply_midi_redraw(void)
{
  // The voice-name editor overlays the page and owns the same rows.
  // Don't clobber it; on exit it triggers FUNC_setup() which redraws all.
  if (seq.cycle_touch_element == 2) {
    return;
  }

  draw_favorite_icon(
    configuration.dexed[selected_instance_id].pool,
    configuration.dexed[selected_instance_id].bank,
    configuration.dexed[selected_instance_id].voice,
    selected_instance_id);

  print_dexed_bank_and_voice(true);
  print_voice_settings_in_dexed_voice_select(false, true);

  if (seq.cycle_touch_element != 1 &&
    dexed_live_mod.active_button == 0 &&
    !category_mode_active)
  {
    draw_algo();
  }
}

FLASHMEM void increment_dexed_instance_in_voice_select_round_robin()
{
  increment_dexed_instance_round_robin();
  print_voice_settings_in_dexed_voice_select(false, true);
  UI_update_instance_icons();
};

FLASHMEM void UI_update_instance_icons()
{
  display.setTextSize(1);

  for (uint8_t i = 0; i < NUM_DEXED; i++)
  {
    checkWebRemote();
    if (i == selected_instance_id)
      display.fillRect((13 + i) * CHAR_width + 10, 5, 9, 9, COLOR_SYSTEXT);
    else
      display.fillRect((13 + i) * CHAR_width + 10, 5, 9, 9, GREY2);

    display.setCursor((13 + i) * CHAR_width + 12, 6);

    if (configuration.dexed[i].polyphony == 0)
      display.setTextColor(RED, COLOR_SYSTEXT);
    else
      if (i == selected_instance_id)
        display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
      else
        display.setTextColor(COLOR_BACKGROUND, GREY2);

    display.print(i + 1);

  }
  display.console = false;
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void printLiveModButtons(void) {
  for (uint8_t step = 0; step < 4; step++) {
    printLiveModButton(step);
  }
}

FLASHMEM void printLiveModButton(int8_t step) {
  const char* labels[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
  if (seq.cycle_touch_element != 1) {
    char buf[5];
    snprintf(buf, 5, PSTR("%+03i"), dexed_live_mod.live_adsr_values[selected_instance_id][step]);
    const TouchButton::Color c = (dexed_live_mod.active_button - 1) == step ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL;
    TouchButton::drawButton(GRID.X[step], GRID.Y[5] - 23, labels[step], buf, c);
  }
}

FLASHMEM void print_voice_select_default_help()
{
  // In category mode we show a minimal help (or skip)
  if (category_mode_active) {
    return;
  }

  if (seq.cycle_touch_element != 1) {
    helptext_l(back_text);   // back_text is already a flash string

    const __FlashStringHelper* rightHelp = nullptr;

    if (global_edit_state) {
      rightHelp = F("EDIT VALUE");
    }
    else {
      switch (generic_temp_select_menu) {
      case 0:  rightHelp = F("SEL. POOL"); break;
      case 1:  rightHelp = F("SEL. DEXED INSTANCE"); break;
      case 2:  rightHelp = F("SEL. BANK"); break;
      case 3:  rightHelp = F("SEL. VOICE"); break;
      case 4:  rightHelp = F("ADJ. VOLUME"); break;
      case 5:  rightHelp = F("ADJ. TRANSPOSE"); break;
      case 6:  rightHelp = F("ADJ. PAN"); break;
      case 7:  rightHelp = F("SET LOWEST NOTE"); break;
      case 8:  rightHelp = F("SET HIGHEST NOTE"); break;
      case 9:  rightHelp = F("SET MIDI CHANNEL"); break;
      case 10: rightHelp = F("AUDIO SETTINGS"); break;
      case 11: rightHelp = F("GO TO EFFECTS"); break;
      case 12: rightHelp = F("ADJ. CHORUS"); break;
      case 13: rightHelp = F("ADJ. DELAY1"); break;
      case 14: rightHelp = F("ADJ. DELAY2"); break;
      case 15: rightHelp = F("ADJ. REVERB"); break;
      case 16: rightHelp = F("ADJ. BPM"); break;
      default: rightHelp = F("SEL. VOICE"); break;
      }
    }
    helptext_r(rightHelp);

    // static hints (long/short press actions)
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(0, DISPLAY_HEIGHT - (CHAR_height_small * 2) - 2);
    display.print(F("LONG:"));
    display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
    if (seq_any_running())
      display.print(F("STOP SEQUENCER "));
    else
      display.print(F("START SEQUENCER"));
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.setCursor(CHAR_width_small * 25 + 2, DISPLAY_HEIGHT - (CHAR_height_small * 2) - 2);
    display.print(F("SHORT:"));
    display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
    if (global_edit_state == 1)
      display.print(F("APPLY"));
    else
      display.print(F(" EDIT"));
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F(" LONG:"));
    display.setTextColor(COLOR_ARP, COLOR_BACKGROUND);
    display.print(F("TOGGLE INST"));
  }
}

FLASHMEM void loadDexedOrigADSR(int instance) {
  for (int adsr = 0; adsr < 4; adsr++) {
    for (int op = 0; op < 6; op++) {
      const uint8_t rate = MicroDexed[instance]->getOPRate(op, adsr);
      dexed_live_mod.orig_adsr_values[instance][adsr][op] = rate;
    }
  }
}

FLASHMEM void UI_func_voice_select_touch_loop(EncoderEvents e)
{
  uint8_t step = dexed_live_mod.active_button - 1; // buttons 1-4 -> ADSR 0-3

  if (e.turned) {
    const int8_t valueTemp = constrain(dexed_live_mod.live_adsr_values[selected_instance_id][step] + e.dir * e.speed, -MAX_PERF_MOD, +MAX_PERF_MOD);
    if (valueTemp != dexed_live_mod.live_adsr_values[selected_instance_id][step]) {
      dexed_live_mod.live_adsr_values[selected_instance_id][step] = valueTemp;
      for (uint8_t i = 0; i < 6; i++) {
        MicroDexed[selected_instance_id]->setOPRate(i, step, dexed_live_mod.orig_adsr_values[selected_instance_id][step][i] - dexed_live_mod.live_adsr_values[selected_instance_id][step]);
      }
      printLiveModButton(step);
    }
  }

  else if (e.pressed) {
    dexed_live_mod.active_button = 0;
    printLiveModButton(step);
    print_voice_select_default_help();
  }
}

FLASHMEM void reset_live_modifier(uint8_t step)
{
  if (dexed_live_mod.live_adsr_values[selected_instance_id][step] != 0) {
    dexed_live_mod.live_adsr_values[selected_instance_id][step] = 0;
    for (int op = 0; op < 6; op++) {
      MicroDexed[selected_instance_id]->setOPRate(op, step, dexed_live_mod.orig_adsr_values[selected_instance_id][step][op]);
    }
    printLiveModButton(step);
  }
}

FLASHMEM void reset_live_modifiers()
{
  for (int step = 0; step < 4; step++) {
    reset_live_modifier(step);
  }
}

FLASHMEM void UI_func_voice_select_loop(EncoderEvents e) {
  bool changed = true;
  uint8_t old_bank, old_voice;

  // -----------------------------------------------------------------
  // 1. FILTER NAVIGATION (category mode + filter mode + filter active)
  // -----------------------------------------------------------------
  if (category_mode_active && category_edit_mode == 1 && selected_category_count > 0) {
    old_bank = configuration.dexed[selected_instance_id].bank;
    old_voice = configuration.dexed[selected_instance_id].voice;

    if (e.down) {
      find_next_matching_voice();
    }
    else if (e.up) {
      find_previous_matching_voice();
    }

    changed = (old_bank != configuration.dexed[selected_instance_id].bank ||
      old_voice != configuration.dexed[selected_instance_id].voice);
  }

  // -----------------------------------------------------------------
  // 2. FAVORITE NAVIGATION (not in category mode, favorites active)
  // -----------------------------------------------------------------
  else if (!category_mode_active && configuration.sys.favorites != 0) {
    old_bank = configuration.dexed[selected_instance_id].bank;
    old_voice = configuration.dexed[selected_instance_id].voice;

    switch (configuration.sys.favorites) {
    case 1: // only Favorites
      if (e.down) locate_next_favorite();
      else locate_previous_favorite();
      break;
    case 2: // only non‑Favorites
      if (e.down) locate_next_non_favorite();
      else locate_previous_non_favorite();
      break;
    case 3: // random non‑Favorites
      locate_random_non_favorite();
      break;
    }

    changed = (old_bank != configuration.dexed[selected_instance_id].bank ||
      old_voice != configuration.dexed[selected_instance_id].voice);
  }

  // -----------------------------------------------------------------
  // 3. NORMAL NAVIGATION (all other cases)
  //    – Not in category mode and favorites off
  //    – In category mode but assign mode (or filter empty)
  // -----------------------------------------------------------------
  else {
    int8_t tempValue = 0;
    switch (generic_temp_select_menu) {
    case 2: // MENU_VOICE_BANK
      tempValue = constrain(configuration.dexed[selected_instance_id].bank + e.dir * e.speed, 0, MAX_BANKS - 1);
      changed = (tempValue != configuration.dexed[selected_instance_id].bank);
      configuration.dexed[selected_instance_id].bank = tempValue;
      break;

    case 3: // MENU_VOICE_SOUND
      tempValue = configuration.dexed[selected_instance_id].voice + e.dir;
      // Handle bank wrap when moving beyond first/last voice
      if (tempValue < 0) {
        if (configuration.dexed[selected_instance_id].bank > 0) {
          tempValue = MAX_VOICES - 1;
          configuration.dexed[selected_instance_id].bank--;
        }
        else {
          changed = false;
          tempValue = 0;
        }
      }
      else if (tempValue >= MAX_VOICES) {
        if (configuration.dexed[selected_instance_id].bank + 1 < MAX_BANKS) {
          tempValue = 0;
          configuration.dexed[selected_instance_id].bank++;
        }
        else {
          changed = false;
          tempValue = MAX_VOICES - 1;
        }
      }
      if (tempValue != configuration.dexed[selected_instance_id].voice) {
        changed = true;
      }
      configuration.dexed[selected_instance_id].voice = tempValue;
      break;
    }
  }

  // -----------------------------------------------------------------
  // 4. If the voice changed, load it and update the UI
  // -----------------------------------------------------------------
  if (changed) {
    load_sd_voice(configuration.dexed[selected_instance_id].pool,
      configuration.dexed[selected_instance_id].bank,
      configuration.dexed[selected_instance_id].voice,
      selected_instance_id);
    reset_live_modifiers();

    // In assign mode, update the category buttons to reflect the new voice's tags
    if (category_mode_active && category_edit_mode == 0) {
      update_category_buttons_for_new_voice();
    }
  }
}

FLASHMEM void drawVoiceNameButton() {
  if (seq.cycle_touch_element != 1)
    TouchButton::drawButton(GRID.X[5], GRID.Y[5] - 23, PSTR("VOICE"), PSTR("NAME"), TouchButton::BUTTON_NORMAL);
}

// Helper function to save voice name and exit naming mode
FLASHMEM void save_voice_name_and_exit() {
  strncpy(g_voice_name[selected_instance_id], edit_string_global, 10);
  MicroDexed[selected_instance_id]->getName(g_voice_name[selected_instance_id]);

  // Now save to SD card
  save_sd_voice(configuration.dexed[selected_instance_id].pool,
    configuration.dexed[selected_instance_id].bank,
    configuration.dexed[selected_instance_id].voice,
    selected_instance_id);

  load_sd_voice(configuration.dexed[selected_instance_id].pool,
    configuration.dexed[selected_instance_id].bank,
    configuration.dexed[selected_instance_id].voice,
    selected_instance_id);

  // Exit naming mode
  seq.cycle_touch_element = 0;
  edit_mode_global = false;
  unregisterTouchHandler();
  virtual_typewriter_active = false;
  LCDML.OTHER_jumpToFunc(UI_func_voice_select);
}

FLASHMEM void UI_func_set_voice_name(uint8_t param)
{
  static uint8_t mode;
  static uint8_t ui_select_name_state;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    registerTouchHandler(handle_generic_virtual_typewriter_touch);
    voice_name_page_active = true;
    mode = 0;
    setCursor_textGrid(1, 1);
    display.print(F("VOICE NAME"));
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    const EncoderEvents e = getEncoderEvents(ENC_R);

    if (e.turned) {
      if (mode == 1) {
        ui_select_name_state = UI_select_name(2, 2, 10, false);
      }
    }
    else if (e.pressed) {
      if (mode == 1) {
        ui_select_name_state = UI_select_name(2, 2, 10, false);
        if (ui_select_name_state == true)
        {
          mode = 0xff;

          save_voice_name_and_exit();
        }
      }
    }
    else if (mode == 0)
    {
      mode = 1;
      strcpy(edit_string_global, g_voice_name[selected_instance_id]);
      setCursor_textGrid(1, 2);
      display.print(F("[          ] "));
      ui_select_name_state = UI_select_name(2, 2, 10, true);
      virtual_typewriter_init(0);
      virtual_typewriter_active = true;
    }
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    seq.cycle_touch_element = 0;
    voice_name_page_active = false;
    unregisterTouchHandler();
    virtual_typewriter_active = false;
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void  print_dexed_bank_and_voice(bool changed) {
  display.setTextSize(2);
  display.setTextColor(GREY2, COLOR_BACKGROUND);
  display.setCursor(5 * CHAR_width_small, 2 * CHAR_height_small + 3);

  if (menu_item_check(0) || changed)
  {
    if (configuration.dexed[selected_instance_id].bank < 100)
      print_formatted_number(configuration.dexed[selected_instance_id].bank, 2);
  }
  if (menu_item_check(1) || changed)
  {
    display.setCursor(5 * CHAR_width_small, 4 * CHAR_height_small + 5);
    print_formatted_number(configuration.dexed[selected_instance_id].voice + 1, 2);
  }
  if (menu_item_check(2) || changed)
  {
    setModeColor(2);
    show_no_grid(2 * CHAR_height_small + 3, 11 * CHAR_width_small, 8, g_bank_name[selected_instance_id], 2, 2);
  }
  if (menu_item_check(3) || changed)
  {
    setModeColor(3);
    show_no_grid(4 * CHAR_height_small + 5, 11 * CHAR_width_small, 10, g_voice_name[selected_instance_id], 3, 2);
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}


FLASHMEM void UI_func_voice_select(uint8_t param)
{
  static  bool changed = true;
  // if (generic_active_function > 98)
  //   generic_active_function = 0;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
#if defined ESP_DISPLAY
    sendEditMode(false);
#endif

    registerTouchHandler(handle_touchscreen_voice_select);
    dexed_onscreen_algo = 88;
    display.fillScreen(COLOR_BACKGROUND);
    registerScope(217, 40, 50, 48);
    ts.fav_buttton_state = 0;
    seq.cycle_touch_element = 0;

    if (LCDML.MENU_getLastActiveFunctionID() != page_id(UI_func_volume) &&
      LCDML.MENU_getLastActiveFunctionID() != page_id(mFunc_screensaver)) {
      generic_temp_select_menu = 3;
    }

    // Top row buttons

    draw_favorite_icon(configuration.dexed[selected_instance_id].pool,
      configuration.dexed[selected_instance_id].bank,
      configuration.dexed[selected_instance_id].voice,
      selected_instance_id);

    TouchButton::drawVirtualKeyboardButton(GRID.X[5], GRID.Y[0]);
    TouchButton::drawButton(GRID.X[5], GRID.Y[1], PSTR("VOICE"), PSTR("CAT"), TouchButton::BUTTON_NORMAL);

    print_voice_settings_in_dexed_voice_select(true, true);
    print_voice_select_default_help();
    printLiveModButtons();
    drawVoiceNameButton();
    UI_update_instance_icons();

    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    display.setTextSize(1);
    setCursor_textGrid_small(22, 6);
    display.print(F("P#"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    setCursor_textGrid_small(32, 6);
    display.print(F("BPM"));
    setCursor_textGrid_small(22, 7);
    display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
    print_formatted_number(configuration.sys.performance_number, 2);
    display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
    show_smallfont_noGrid(9 * CHAR_height_small - 2, CHAR_width_small * 25, 10, seq.name);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    virtual_keyboard_smart_preselect_mode();
    encoderDir[ENC_R].reset();

    // Ensure category mode is off when entering
    category_mode_active = false;
    //selected_category_count = 0;
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);

    if (seq.cycle_touch_element == 2)  //voice name editor
    {
      ;
    }
    else  if (dexed_live_mod.active_button != 0) { // handle live modify buttons
      UI_func_voice_select_touch_loop(e);
    }

    // handle main entries
    else {
      if (e.turned) {

        if (global_edit_state == 0) {
          generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 16);
          print_voice_select_default_help();
        }
        else if (global_edit_state == 1) {
          switch (generic_temp_select_menu) {
          case 0: // pool select
            configuration.dexed[selected_instance_id].pool = constrain(configuration.dexed[selected_instance_id].pool + e.dir, 0, DEXED_POOLS - 1);
            if (load_sd_voice(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, selected_instance_id) == false) {
              load_sd_voice(configuration.dexed[selected_instance_id].pool, 0, 0, selected_instance_id);
            }
            changed = true;
            break;

          case 1: // dexed select
            if (e.down) {
              changed = increment_dexed_instance();
            }
            else if (e.up) {
              changed = decrement_dexed_instance();
            }
            if (changed) {
              print_voice_settings_in_dexed_voice_select(false, true);
              UI_update_instance_icons();
              printLiveModButtons();
              drawVoiceNameButton();

              // draw_favorite_icon(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, selected_instance_id);

              load_sd_voice(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, selected_instance_id);
            }
            break;

          case 2: // bank select
          case 3: // voice select
            UI_func_voice_select_loop(e);
            changed = true;
            break;

          case 4: // volume
            configuration.dexed[selected_instance_id].sound_intensity = constrain(configuration.dexed[selected_instance_id].sound_intensity + e.dir * e.speed, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX);
            MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 7, configuration.dexed[selected_instance_id].sound_intensity);
            MicroDexed[selected_instance_id]->setGain(midi_volume_transform(map(configuration.dexed[selected_instance_id].sound_intensity, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127)));
            break;

          case 5: // transpose
            configuration.dexed[selected_instance_id].transpose = constrain(configuration.dexed[selected_instance_id].transpose + e.dir, TRANSPOSE_MIN, TRANSPOSE_MAX);
            MicroDexed[selected_instance_id]->setTranspose(configuration.dexed[selected_instance_id].transpose);
            MicroDexed[selected_instance_id]->notesOff();
            send_sysex_param(configuration.dexed[selected_instance_id].midi_channel, 144, configuration.dexed[selected_instance_id].transpose, 0);
            break;

          case 6: // panorama
            configuration.dexed[selected_instance_id].pan = constrain(configuration.dexed[selected_instance_id].pan + e.dir * e.speed, PANORAMA_MIN, PANORAMA_MAX);
            MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 10, map(configuration.dexed[selected_instance_id].pan, PANORAMA_MIN, PANORAMA_MAX, 0, 127));
            dexed_mono2stereo[selected_instance_id]->panorama(mapfloat(configuration.dexed[selected_instance_id].pan, PANORAMA_MIN, PANORAMA_MAX, -1.0, 1.0));
            break;

          case 7: // lowest note
            configuration.dexed[selected_instance_id].lowest_note = constrain(configuration.dexed[selected_instance_id].lowest_note + e.dir * e.speed, INSTANCE_LOWEST_NOTE_MIN, INSTANCE_LOWEST_NOTE_MAX);
            break;

          case 8: // highest note
            configuration.dexed[selected_instance_id].highest_note = constrain(configuration.dexed[selected_instance_id].highest_note + e.dir * e.speed, INSTANCE_HIGHEST_NOTE_MIN, INSTANCE_HIGHEST_NOTE_MAX);
            break;

          case 9: // MIDI CHANNEL
            configuration.dexed[selected_instance_id].midi_channel = constrain(configuration.dexed[selected_instance_id].midi_channel + e.dir, MIDI_CHANNEL_MIN, MIDI_CHANNEL_MAX + 1);
            break;

          case 12: // chorus
            configuration.fx.chorus_level[selected_instance_id] = constrain(configuration.fx.chorus_level[selected_instance_id] + e.dir * e.speed, CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX);
            MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 93, configuration.fx.chorus_level[selected_instance_id]);
            dexed_chorus_mixer_r[selected_instance_id].gain(1, mapfloat(configuration.fx.chorus_level[selected_instance_id], CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, 0.0, 0.5));
            dexed_chorus_mixer_l[selected_instance_id].gain(1, mapfloat(configuration.fx.chorus_level[selected_instance_id], CHORUS_LEVEL_MIN, CHORUS_LEVEL_MAX, 0.0, 0.5));
            break;

          case 13: // DELAY (1)
            configuration.fx.delay_level1[selected_instance_id] = constrain(configuration.fx.delay_level1[selected_instance_id] + e.dir * e.speed, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
            set_dexed_delay_level(0, selected_instance_id, configuration.fx.delay_level1[selected_instance_id]);
            break;

          case 14: // DELAY (2)
            configuration.fx.delay_level2[selected_instance_id] = constrain(configuration.fx.delay_level2[selected_instance_id] + e.dir * e.speed, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
            set_dexed_delay_level(1, selected_instance_id, configuration.fx.delay_level2[selected_instance_id]);
            break;

          case 15: // REVERB SEND
            configuration.fx.reverb_send[selected_instance_id] = constrain(configuration.fx.reverb_send[selected_instance_id] + e.dir * e.speed, REVERB_SEND_MIN, REVERB_SEND_MAX);
            MD_sendControlChange(configuration.dexed[selected_instance_id].midi_channel, 91, configuration.fx.reverb_send[selected_instance_id]);
            reverb_mixer_r.gain(selected_instance_id, volume_transform(mapfloat(configuration.fx.reverb_send[selected_instance_id], REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
            reverb_mixer_l.gain(selected_instance_id, volume_transform(mapfloat(configuration.fx.reverb_send[selected_instance_id], REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, VOL_MAX_FLOAT)));
            break;

          case 16: // BPM
            seq_set_bpm(constrain((int)(seq_current_bpm() + 0.5f) + e.dir, 40, 240));
            update_seq_speed();
            break;
          }
        }
      }

      if (e.pressed) // handle button presses during menu >>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>>
      {
        switch (generic_temp_select_menu) {
        case 10:
          LCDML.FUNC_setGBAToLastFunc();
          LCDML.OTHER_jumpToFunc(UI_func_dexed_audio);
          break;

        case 11:
          LCDML.FUNC_setGBAToLastFunc();
          LCDML.OTHER_jumpToFunc(UI_func_master_effects);
          break;

        default:
          global_edit_state = !global_edit_state;
          print_voice_select_default_help();
          break;
        }
      }
    }

    if (seq.cycle_touch_element != 2) { // not in voice name editor

      if (e.longPressed && dexed_live_mod.active_button != 99)
      {
        increment_dexed_instance_in_voice_select_round_robin();
        print_voice_select_default_help();
        if (seq.cycle_touch_element == 0) {
          virtual_keyboard_smart_preselect_mode();
        }
        changed = true;
        // if (changed)
        //  draw_favorite_icon(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, selected_instance_id);

        printLiveModButtons();
        drawVoiceNameButton();
      }

      if (seq.cycle_touch_element == 1 && generic_temp_select_menu > 5) {
        generic_temp_select_menu = 5;
      }

      if (category_mode_active && generic_temp_select_menu > 5) {
        generic_temp_select_menu = 5;
      }

      if (menu_item_check(0))
      {
        setModeColor(0);
        display.setTextSize(1);
        display.setCursor(CHAR_width_small * 2, 6);
        display.print(F("POOL"));
      }

      if (menu_item_check(1))
      {
        setModeColor(1);
        display.setTextSize(1);
        show_no_grid(6, CHAR_width_small * 22, 5, PSTR("DEXED"), 1, 1);
      }

      // if (generic_temp_select_menu != 1)
      // {
      if (changed)
        draw_favorite_icon(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, selected_instance_id);
      // }

      print_dexed_bank_and_voice(changed);

      if (seq.cycle_touch_element != 1)
      {
        if (dexed_live_mod.active_button == 0 && !category_mode_active) {
          draw_algo();
        }
      }
      print_voice_settings_in_dexed_voice_select(false, false);
      changed = false;
    }

  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    unregisterScope();
    changed = true;
#if defined ESP_DISPLAY
    if (global_edit_state == false)
      sendEditMode(false);
#endif

    checkWebRemote();
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    dexed_live_mod.active_button = 0;
  }
}

// ==================
// DEXED voice editor
// ==================

// a single dexed voice parameter definition
struct voice_param
{
  const char* name;
  uint8_t max;
};

// list of all dexed voice operator parameter definitions.
// actual parameters are repeating this six times plus the global voice parameters.
const struct voice_param voice_op_params[] = {
    {"R1", 99},
    {"R2", 99},
    {"R3", 99},
    {"R4", 99},
    {"L1", 99},
    {"L2", 99},
    {"L3", 99},
    {"L4", 99},
    {"LEV SCL BRK PT", 99},
    {"SCL LEFT DEPTH", 99},
    {"SCL RGHT DEPTH", 99},
    {"SCL LEFT CURVE", 3},
    {"SCL RGHT CURVE", 3},
    {"OSC RATE SCALE", 7},
    {"AMP MOD SENS", 3},
    {"KEY VEL SENS", 7},
    {"OUTPUT LEV", 99},
    {"OSC MODE", 1},
    {"FREQ COARSE", 31},
    {"FREQ FINE", 99},
    {"OSC DETUNE", 14} };
const uint8_t num_voice_op_params = 21;

// list of all dexed global voice parameter definitions.
const struct voice_param voice_params[] = {
    {"R1", 99},
    {"R2", 99},
    {"R3", 99},
    {"R4", 99},
    {"L1", 99},
    {"L2", 99},
    {"L3", 99},
    {"L4", 99},
    {"ALGORITHM", 31},
    {"FEEDBACK", 7},
    {"OSC KEY SYNC", 1},
    {"LFO SPEED", 99},
    {"LFO DELAY", 99},
    {"LFO PITCH MOD DEP", 99},
    {"LFO AMP MOD DEP", 99},
    {"LFO SYNC", 1},
    {"LFO WAVE", 4},
    {"LFO PTCH M. SENS", 7},
    {"TRANSPOSE", 48},
    {"NAME", 127} };
const uint8_t num_voice_params = 19; // omit name for now

uint8_t current_voice_op = 5; // currently selected operator for edits

// the dexed engine global voice parameter getter and setters.
// all parameter values are uint8_t values, starting with 0.
// They are defined in the dexed VoiceData array:
// -Operator parameters are stored six times repeated for all six operators.
//  They are load and stored to the engine depending on the current selected_instance_id.
// -Global voice parameters go after the operator values, starting with DEXED_VOICE_OFFSET.
//  They are load and stored to the engine depending on the current selected_instance_id and current_voice_op operator.
//

FLASHMEM void dexed_op_number_renderer(Editor* editor, bool refresh)
{
  uint8_t mode = editor->get();
  print_small_scaled_bar(editor->x, editor->y, mode + 1, 1, 6, editor->select_id, 1, NULL);
}
FLASHMEM void dexed_algo_number_renderer(Editor* editor, bool refresh)
{
  uint8_t mode = editor->get();
  print_small_scaled_bar(editor->x, editor->y, mode + 1, 0, 31, editor->select_id, 1, NULL);
}
FLASHMEM int16_t dexed_getter(Editor* param)
{
  int8_t addr = param->select_id - 1 < num_voice_params ? param->select_id - 1 + DEXED_VOICE_OFFSET : param->select_id - 2 - num_voice_params + current_voice_op * num_voice_op_params;
  return MicroDexed[selected_instance_id]->getVoiceDataElement(addr);
};
FLASHMEM void dexed_setter(Editor* param, int16_t value)
{
  uint8_t addr = param->select_id - 1 < num_voice_params ? param->select_id - 1 + DEXED_VOICE_OFFSET : param->select_id - 2 - num_voice_params + current_voice_op * num_voice_op_params;
  MicroDexed[selected_instance_id]->setVoiceDataElement(addr, value);
};

// allow switching the currently edited operator.
FLASHMEM int16_t dexed_op_getter(Editor* param)
{
  return 5 - current_voice_op;  //dexed operators seem to be reversed when comparing with dexed on pc
};
FLASHMEM void dexed_op_setter(Editor* param, int16_t value)
{
  current_voice_op = 5 - value; //dexed operators seem to be reversed when comparing with dexed on pc
  ui.draw_editors(true); // as half of the editors have changed when a different operator is selected.
};

// the dexed voice edior, showing an UI for all 144 parameters of the current voice
// as not all editors fit on screen, only the global parameters and one set of operator parameters is shown.
// The current operator can be selected to access all parameters.
FLASHMEM void UI_func_voice_editor(uint8_t param)
{

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    ui.reset();

    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    setCursor_textGrid_small(1, 0);
    display.print(F("DEXED VOICE EDITOR"));

    ui.setCursor(0, 1);

    // allow switching between mutliple instances (also by long button press)
    addInstanceEditor(&dexed_voice_name_renderer);

    // voice global parameters
    display.setTextSize(1);
    setCursor_textGrid_small(0, 4);

    display.print(F("PITCH EG"));
    // display PITCH EG editor in two columns to save space
    ui.setCursor(0, 5);
    for (uint8_t i = 0; i < 4; i++)
      ui.addEditor(voice_params[i].name, 0, voice_params[i].max, &dexed_getter, &dexed_setter);
    ui.setCursor(14, 5);
    for (uint8_t i = 4; i < 8; i++)
      ui.addEditor(voice_params[i].name, 0, voice_params[i].max, &dexed_getter, &dexed_setter);
    ui.setCursor(0, 9);

    ui.addEditor(voice_params[8].name, 0, voice_params[8].max, &dexed_getter, &dexed_setter, &dexed_algo_number_renderer);
    setCursor_textGrid_small(10, 9);
    display.print(F("ALGORITHM"));

    // display the remaining global editors
    for (uint8_t i = 9; i < num_voice_params; i++)
      ui.addEditor(voice_params[i].name, 0, voice_params[i].max, &dexed_getter, &dexed_setter);

    // operator parameter set selector
    setCursor_textGrid_small(37, 3);
    display.print(F("EDIT OPERATOR"));

    ui.setCursor(27, 3);
    ui.addEditor((const char*)F(""), 0, 5, dexed_op_getter, dexed_op_setter, &dexed_op_number_renderer);
    ui.enableLeftEncoderEditor(); // also select operator by left encoder

    setCursor_textGrid_small(31, 4);
    display.print(F("EG RATE"));
    setCursor_textGrid_small(45, 4);
    display.print(F("EG LEVEL"));

    // display OPERATOR EG editor in two columns to save space
    ui.setCursor(27, 5);
    for (uint8_t i = 0; i < 4; i++)
      ui.addEditor(voice_op_params[i].name, 0, voice_op_params[i].max, &dexed_getter, &dexed_setter);
    ui.setCursor(41, 5);
    for (uint8_t i = 4; i < 8; i++)
      ui.addEditor(voice_op_params[i].name, 0, voice_op_params[i].max, &dexed_getter, &dexed_setter);
    ui.setCursor(27, 9);
    // display the remaining operator editors
    for (uint8_t i = 8; i < num_voice_op_params; i++)
      ui.addEditor(voice_op_params[i].name, 0, voice_op_params[i].max, &dexed_getter, &dexed_setter);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    ui.clear();
    encoderDir[ENC_R].reset();
    dexed_live_mod.active_button = 0;
  }
}

// ======================
// Dexed controller setup
// ======================

// display modes a controller can interact
FLASHMEM void dexed_mode_renderer(Editor* editor, bool refresh)
{
  prepare_multi_options(editor, refresh);
  display.print(PSTR("          "));
  setCursor_textGrid_small(editor->x, editor->y);
  uint8_t mode = editor->get();
  if (mode == 0)
    display.print(PSTR("LINEAR"));
  if (mode == 1)
    display.print(PSTR("REV.LINEAR"));
  if (mode == 2)
    display.print(PSTR("DIRECT"));
}

// display the targets a controller can be assigned to (multiple choice bit field)
FLASHMEM void dexed_assign_renderer(Editor* editor, bool refresh)
{
  prepare_multi_options(editor, refresh);
  display.print(PSTR("          "));
  setCursor_textGrid_small(editor->x, editor->y);
  uint8_t mode = editor->get();
  if (mode & 1)
    display.print(PSTR("PTH "));
  if (mode & 2)
    display.print(PSTR("AMP "));
  if (mode & 4)
    display.print(PSTR("EG"));
}

// compare edited parameter location to a given one and send SysEx message if they match
FLASHMEM void send_sysex_if_changed(uint8_t id, uint8_t* valuePtr, uint8_t* changedValuePtr)
{
  if (valuePtr == changedValuePtr)
    send_sysex_param(configuration.dexed[selected_instance_id].midi_channel, id, *((uint8_t*)valuePtr), 2);
}

// apply changed controller values (all at once)
// SysEx messages are only send for the actual chaged parameter.
//

FLASHMEM void dexed_controller_setter(Editor* editor, int16_t value)
{

  // call base setter to store editor value into our dexed parameter storage.
  dexed_current_instance_setter(editor, value);

  // send all editor changes to dexed engine.
  MicroDexed[selected_instance_id]->setPBController(configuration.dexed[selected_instance_id].pb_range, configuration.dexed[selected_instance_id].pb_step);
  MicroDexed[selected_instance_id]->setMWController(configuration.dexed[selected_instance_id].mw_range, configuration.dexed[selected_instance_id].mw_assign, configuration.dexed[selected_instance_id].mw_mode);
  MicroDexed[selected_instance_id]->setFCController(configuration.dexed[selected_instance_id].fc_range, configuration.dexed[selected_instance_id].fc_assign, configuration.dexed[selected_instance_id].fc_mode);
  MicroDexed[selected_instance_id]->setBCController(configuration.dexed[selected_instance_id].bc_range, configuration.dexed[selected_instance_id].bc_assign, configuration.dexed[selected_instance_id].bc_mode);
  MicroDexed[selected_instance_id]->setATController(configuration.dexed[selected_instance_id].at_range, configuration.dexed[selected_instance_id].at_assign, configuration.dexed[selected_instance_id].at_mode);
  MicroDexed[selected_instance_id]->ControllersRefresh();

  // send SysEx only for the value actually named by editor value pointer
  // to make sure we don't spam around SysEx messages for unchanged values!
  send_sysex_if_changed(65, &configuration.dexed[selected_instance_id].pb_range, (uint8_t*)editor->value);
  send_sysex_if_changed(66, &configuration.dexed[selected_instance_id].pb_step, (uint8_t*)editor->value);
  send_sysex_if_changed(70, &configuration.dexed[selected_instance_id].mw_range, (uint8_t*)editor->value);
  send_sysex_if_changed(71, &configuration.dexed[selected_instance_id].mw_assign, (uint8_t*)editor->value);
  send_sysex_if_changed(72, &configuration.dexed[selected_instance_id].fc_range, (uint8_t*)editor->value);
  send_sysex_if_changed(73, &configuration.dexed[selected_instance_id].fc_assign, (uint8_t*)editor->value);
  send_sysex_if_changed(74, &configuration.dexed[selected_instance_id].bc_range, (uint8_t*)editor->value);
  send_sysex_if_changed(75, &configuration.dexed[selected_instance_id].bc_assign, (uint8_t*)editor->value);
  send_sysex_if_changed(76, &configuration.dexed[selected_instance_id].at_range, (uint8_t*)editor->value);
  send_sysex_if_changed(77, &configuration.dexed[selected_instance_id].at_assign, (uint8_t*)editor->value);
}

// UI page to configure and assign the plentyful controllers a dexed engine can get input from:
//   Pitch Bend wheel, Modulation wheel, Foot pedal controller, Breath Controller, After Touch Pressure.
// Each of them (except pitch bend) can be assigned to zero or more of the controller channels:
//   Pitch modulation, Amplitude modulation, EG bias (a static offset to the operator EG values)
// The range and mapping can be altered for every controller.
//
FLASHMEM void UI_func_dexed_controllers(uint8_t param)
{

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    ui.reset();
    ui.setCursor(1, 1);
    // allow switching which dexed instance to edit
    addInstanceEditor(&dexed_voice_name_renderer);

    ui.setCursor(1, 5);
    ui.printLn(PSTR("PITCH BEND WHEEL"));
    ui.addEditor(PSTR("PB RANGE"), PB_RANGE_MIN, PB_RANGE_MAX, &configuration.dexed[0].pb_range,
      &dexed_current_instance_getter, &dexed_controller_setter);
    ui.addEditor(PSTR("PB STEP"), PB_STEP_MIN, PB_STEP_MAX, &configuration.dexed[0].pb_step,
      &dexed_current_instance_getter, &dexed_controller_setter);

    ui.printLn("");
    ui.printLn(PSTR("MODULATION WHEEL"));
    ui.addEditor(PSTR("MW RANGE"), MW_RANGE_MIN, MW_RANGE_MAX, &configuration.dexed[0].mw_range, &dexed_current_instance_getter, &dexed_controller_setter);
    ui.addEditor(PSTR("MW ASSIGN"), MW_ASSIGN_MIN, MW_ASSIGN_MAX, &configuration.dexed[0].mw_assign, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_assign_renderer);
    ui.addEditor(PSTR("MW MODE"), MW_MODE_MIN, MW_MODE_MAX, &configuration.dexed[0].mw_mode, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_mode_renderer);
    ui.printLn("");

    ui.printLn(PSTR("FOOT CONTROLLER"));
    ui.addEditor(PSTR("FC RANGE"), FC_RANGE_MIN, FC_RANGE_MAX, &configuration.dexed[0].fc_range, &dexed_current_instance_getter, &dexed_controller_setter);
    ui.addEditor(PSTR("FC ASSIGN"), FC_ASSIGN_MIN, FC_ASSIGN_MAX, &configuration.dexed[0].fc_assign, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_assign_renderer);
    ui.addEditor(PSTR("FC MODE"), FC_MODE_MIN, FC_MODE_MAX, &configuration.dexed[0].fc_mode, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_mode_renderer);

    ui.setCursor(29, 5);
    ui.printLn(PSTR("BREATH CONTROLLER"));

    ui.addEditor(PSTR("BC RANGE"), BC_RANGE_MIN, BC_RANGE_MAX, &configuration.dexed[0].bc_range, &dexed_current_instance_getter, &dexed_controller_setter);
    ui.addEditor(PSTR("BC ASSIGN"), BC_ASSIGN_MIN, BC_ASSIGN_MAX, &configuration.dexed[0].bc_assign, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_assign_renderer);
    ui.addEditor(PSTR("BC MODE"), BC_MODE_MIN, BC_MODE_MAX, &configuration.dexed[0].bc_mode, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_mode_renderer);

    ui.printLn("");
    ui.printLn(PSTR("AFTERTOUCH"));

    ui.addEditor(PSTR("AT RANGE"), AT_RANGE_MIN, AT_RANGE_MAX, &configuration.dexed[0].at_range, &dexed_current_instance_getter, &dexed_controller_setter);
    ui.addEditor(PSTR("AT ASSIGN"), AT_ASSIGN_MIN, AT_ASSIGN_MAX, &configuration.dexed[0].at_assign, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_assign_renderer);
    ui.addEditor(PSTR("AT MODE"), AT_MODE_MIN, AT_MODE_MAX, &configuration.dexed[0].at_mode, &dexed_current_instance_getter, &dexed_controller_setter, &dexed_mode_renderer);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    ui.clear();
  }
}



FLASHMEM void UI_func_volume(uint8_t param)
{
  static uint8_t old_volume;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
#if defined ESP_DISPLAY
    sendGlowStop();
#endif
    registerTouchHandler(handle_touchscreen_menu);
    registerScope(230, 18, 87, 64);
    old_volume = configuration.sys.vol;
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    encoderDir[ENC_L].reset();
    back_from_volume = 0;

    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(1, 1);
    display.print(F("MASTER VOLUME"));

    if (multiband_active)
    {
      multiband_active = false;
      display.setTextSize(2);
      setCursor_textGrid(1, 4);
      display.setTextColor(RED, COLOR_BACKGROUND);
      display.print(F("MULTIBAND"));
      setCursor_textGrid(1, 5);
      display.print(F("DEACTIVATED"));
      display.setTextSize(2);
      //swap multiband test
      mb_set_master();
      // mb_set_mutes();
      // mb_set_compressor();
    }
    if (LCDML.MENU_getLastActiveFunctionID() == 0xff && ts.keyb_in_menu_activated == false)
      TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("MULTI"), PSTR("BAND"), multiband_active ? TouchButton::BUTTON_RED : TouchButton::BUTTON_NORMAL);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_L);
    if (e.turned) {
      back_from_volume = 0;
      const uint8_t volChange = (e.speed > 5) ? e.speed / 2 : 1;
      configuration.sys.vol = constrain(configuration.sys.vol + e.dir * volChange, VOLUME_MIN, VOLUME_MAX);
    }
    else {
      const EncoderEvents e = getEncoderEvents(ENC_R);
      if (e.turned || e.pressed) {
        back_from_volume = BACK_FROM_VOLUME_MS;
      }
    }

    // Master Volume
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    // setCursor_textGrid(1, 1);
    // display.print(F("Master Volume"));
    display_bar_int(PSTR("MASTER VOL."), configuration.sys.vol, 1.0, VOLUME_MIN, VOLUME_MAX, 3, false, false, false);
    set_volume(configuration.sys.vol, configuration.sys.mono);
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    unregisterScope();
    encoderDir[ENC_L].reset();
    if (old_volume != configuration.sys.vol)
    {
      save_sys_flag = true;
      save_sys = SAVE_SYS_MS / 2;
    }
  }
}

FLASHMEM void _print_instances_in_save_voice()
{
  for (uint8_t i = 0; i < NUM_DEXED; i++)
  {
    if (i == selected_instance_id)
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    else
      display.setTextColor(GREY2, COLOR_BACKGROUND);

    // Display instance number
    setCursor_textGrid(1 + (i * 5), 2);
    display.print(i + 1);

    // Display voice name below instance number (using smaller text)
    display.setTextSize(1); // Smaller text for voice names

    // Position voice name below instance number
    setCursor_textGrid(1 + (i * 5), 3);

    // Truncate voice name if too long for display
    char display_name[10];
    strncpy(display_name, g_voice_name[i], 9);
    display_name[8] = '\0';

    // Handle empty voice names
    if (strlen(g_voice_name[i]) == 0) {
      strcpy(display_name, PSTR("---"));
    }

    display.print(display_name);

    // Reset text size for other elements
    display.setTextSize(2);
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void UI_func_save_voice(uint8_t param)
{
  static bool yesno;
  static uint8_t mode;
  // bank and voice of the instance before a destination was chosen: put back
  // if nothing is saved (RAM2, set when the destination is chosen)
  DMAMEM static uint8_t old_instance, old_bank, old_voice;
  DMAMEM static char old_bank_name[BANK_NAME_LEN];

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    clear_bottom_half_screen_without_backbutton();
    checkWebRemote();
    display.fillRect(CHAR_width * 18, 0, 9 * CHAR_width, CHAR_height * 5, COLOR_BACKGROUND);

    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    yesno = false;
    mode = 0;
    old_instance = 0xff;
    registerTouchHandler(handle_step_buttons);

    display.setTextSize(2);
    setCursor_textGrid(1, 1);
    display.print(F("Save Instance"));
    _print_instances_in_save_voice();

    draw_step_buttons(PSTR("SELECT"), PSTR("OK"));
    helptext_r(F("< > SELECT INSTANCE"));
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setTextSize(2);
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      switch (mode)
      {
      case 0: // Instance selection
        if (e.down) {
          increment_dexed_instance();
        }
        if (e.up) {
          decrement_dexed_instance();
        }
        _print_instances_in_save_voice();
        break;

      case 1: // Bank selection
        configuration.dexed[selected_instance_id].bank = constrain(configuration.dexed[selected_instance_id].bank + e.dir * e.speed, 0, MAX_BANKS - 1);

        // get bank name from sysex on SD
        get_bank_name(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, g_bank_name[selected_instance_id]);

        show(2, 1, 2, configuration.dexed[selected_instance_id].bank);
        show(2, 5, 10, g_bank_name[selected_instance_id]);
        break;

      case 2: // Voice selection
        configuration.dexed[selected_instance_id].voice = constrain(configuration.dexed[selected_instance_id].voice + e.dir * e.speed, 0, MAX_VOICES - 1);

        // Get the destination voice name (what will be overwritten) using a temporary variable
        char dest_voice_name[11];
        get_voice_name(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, dest_voice_name);

        show(2, 1, 2, configuration.dexed[selected_instance_id].voice + 1);
        show(2, 5, 10, dest_voice_name);  // Show destination voice name, not source
        break;

      case 3: // Yes/No selection
        yesno = !yesno;
        show(2, 2, 3, yesno ? PSTR("YES") : PSTR("NO"));
        break;
      }
    }
    else if (e.pressed)
    {
      mode++;
      switch (mode)
      {
      case 1:
        old_instance = selected_instance_id;
        old_bank = configuration.dexed[old_instance].bank;
        old_voice = configuration.dexed[old_instance].voice;
        strlcpy(old_bank_name, g_bank_name[old_instance], sizeof(old_bank_name));
        setCursor_textGrid(1, 1);
        display.print(F("Save to Bank "));
        show(2, 1, 2, configuration.dexed[selected_instance_id].bank);
        show(2, 5, 10, g_bank_name[selected_instance_id]);
        show(2, 3, 2, PSTR(" ["));
        show(2, 15, 3, PSTR("]  "));
        checkWebRemote();
        display.fillRect(CHAR_width * 1, CHAR_height * 3, 20 * CHAR_width, CHAR_height * 1, COLOR_BACKGROUND);
        helptext_r(F("< > SELECT DESTINATION BANK"));
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        break;

      case 2:
        show(1, 1, 14, PSTR("Save to Voice "));
        // show(1, 16, 2, configuration.dexed[selected_instance_id].bank);
        show(2, 1, 2, configuration.dexed[selected_instance_id].voice + 1);
        {
          char dest_voice_name[VOICE_NAME_LEN];      // what will be overwritten
          get_voice_name(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, dest_voice_name);
          show(2, 5, 10, dest_voice_name);
        }
        helptext_r(F("< > SELECT DESTINATION VOICE"));
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        break;

      case 3:
        show(1, 1, 16, PSTR("Overwrite?"));
        show(2, 1, 15, PSTR("[NO"));
        show(2, 5, 1, "]");
        helptext_r(F("< > YES / NO"));
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        break;
      default:
        if (yesno == true)
        {
          if (save_sd_voice(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice, selected_instance_id)) {
            old_instance = 0xff;                     // the instance now is the saved voice
            show(2, 1, 16, PSTR("Done."));
          }
          else {
            show(2, 1, 16, PSTR("Error: not saved"));
          }
          delay(MESSAGE_WAIT_TIME);
        }
        mode = 0xff;
        LCDML.FUNC_goBackToMenu();
        break;
      }
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    if (old_instance < NUM_DEXED) {
      configuration.dexed[old_instance].bank = old_bank;
      configuration.dexed[old_instance].voice = old_voice;
      strlcpy(g_bank_name[old_instance], old_bank_name, BANK_NAME_LEN);
      old_instance = 0xff;
    }
    unregisterTouchHandler();
    if (mode < 0xff)
    {
      _cancel_message_old_menus();
    }
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_sysex_receive_bank(uint8_t param)
{
  static bool yesno;
  static uint8_t mode;

  static uint8_t ui_select_name_state;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    yesno = false;
    mode = 0;
    sysex_pool_number = configuration.dexed[selected_instance_id].pool;
    sysex_bank_number = configuration.dexed[selected_instance_id].bank;
    memset(receive_bank_filename, 0, sizeof(receive_bank_filename));
    registerTouchHandler(handle_step_buttons);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(1, 1);
    pk_fill(0, 0, DISPLAY_WIDTH, 13, COLOR_BACKGROUND);
    pk_fill(0, 13, DISPLAY_WIDTH, 2, COLOR_PITCHSMP);
    pk_text(4, 3, PSTR("MIDI RECEIVE BANK"), 17, COLOR_SYSTEXT, COLOR_BACKGROUND);
    pk_text(4 + 20 * CHAR_width_small, 3, PSTR("32 DX7 VOICES AS SYSEX"), 30, RED, COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(3, 2);
    display.print(F("["));
    setCursor_textGrid(15, 2);
    display.print(F("]"));
    get_bank_name(configuration.dexed[selected_instance_id].pool, sysex_bank_number, tmp_bank_name);
    strcpy(receive_bank_filename, tmp_bank_name);

    show(2, 1, 2, sysex_bank_number);
    show(2, 4, 10, strcmp(receive_bank_filename, sError) == 0 ? PSTR("- EMPTY -") : receive_bank_filename);
    draw_step_buttons(PSTR("SELECT"), PSTR("OK"));
    helptext_r(F("< > SELECT DESTINATION BANK"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    // OK was touched on the keyboard: already waiting for the bank
    if (mode == 2 && !virtual_typewriter_active && strstr(receive_bank_filename, PSTR(".syx")) != NULL)
      mode = 0xff;

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      switch (mode) {
      case 0:
        sysex_pool_number = configuration.dexed[selected_instance_id].pool;
        sysex_bank_number = constrain(sysex_bank_number + e.dir * e.speed, 0, MAX_BANKS - 1);
        get_bank_name(configuration.dexed[selected_instance_id].pool, sysex_bank_number, tmp_bank_name);
        strcpy(receive_bank_filename, tmp_bank_name);
        show(2, 1, 2, sysex_bank_number);
        show(2, 4, 10, strcmp(receive_bank_filename, sError) == 0 ? PSTR("- EMPTY -") : receive_bank_filename);
        break;

      case 1:
        yesno = !yesno;
        show(2, 13, 3, yesno ? PSTR("YES") : PSTR("NO"));
        break;

      case 2:
        ui_select_name_state = UI_select_name(2, 2, BANK_NAME_LEN - 1, false);
        break;
      }
    }

    if (e.pressed) {
      if (mode == 0)
      {
        if (strcmp(receive_bank_filename, sError) == 0)   // a free bank: nothing to overwrite
        {
          yesno = true;
          strcpy(receive_bank_filename, PSTR("NONAME"));
          strcpy(edit_string_global, receive_bank_filename);
          mode = 2;
          setCursor_textGrid(1, 2);
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          display.print(F("[          ]    "));
          ui_select_name_state = UI_select_name(2, 2, BANK_NAME_LEN - 1, true);
        }
        else
        {
          mode = 1;
          strcpy(edit_string_global, receive_bank_filename);
          setCursor_textGrid(1, 2);
          display.print(F("Overwrite: [NO ]"));
          helptext_r(F("< > YES / NO"));
        }
      }
      else if (mode == 1 && yesno == true)
      {
        mode = 2;
        setCursor_textGrid(1, 2);
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        display.print(F("[          ]    "));
        ui_select_name_state = UI_select_name(2, 2, BANK_NAME_LEN - 1, true);
      }
      else if (mode == 2)
      {
        ui_select_name_state = UI_select_name(2, 2, BANK_NAME_LEN - 1, false);

        if (ui_select_name_state == true)
        {
          if (yesno == true)
          {

            mode = 0xff;
            virtual_typewriter_waitforsysex();
            /// Storing is done in SYSEX code
          }
        }
      }
      else if (mode >= 1 && yesno == false)
      {
        LOG.println(mode, DEC);
        memset(receive_bank_filename, 0, sizeof(receive_bank_filename));
        mode = 0xff;
        _cancel_message_old_menus();
        LCDML.FUNC_goBackToMenu();
      }
    }

    if (mode == 0)
    {
      strcpy(edit_string_global, receive_bank_filename);
    }

    if (mode == 2 && virtual_typewriter_active == false)
    {
      clear_step_buttons();
      helptext_r("");
      display.setTextSize(2);
      registerTouchHandler(handle_generic_virtual_typewriter_touch);
      virtual_typewriter_init(0);
      virtual_typewriter_active = true;
    }

    encoderDir[ENC_R].reset();
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    memset(receive_bank_filename, 0, sizeof(receive_bank_filename));
    unregisterTouchHandler();
    virtual_typewriter_active = false;
    display.fillScreen(COLOR_BACKGROUND);
    if (mode < 0xff)
    {
      _cancel_message_old_menus();
    }
  }
}

FLASHMEM void UI_func_set_performance_name(uint8_t param)
{
  static uint8_t mode;
  static uint8_t ui_select_name_state;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    registerTouchHandler(handle_generic_virtual_typewriter_touch);
    mode = 0;
    setCursor_textGrid(1, 1);
    display.print(F("PERFORMANCE NAME"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (mode == 1) {
        ui_select_name_state = UI_select_name(2, 2, 10, false);
      }
    }
    else if (e.pressed) {
      if (mode == 1) {
        ui_select_name_state = UI_select_name(2, 2, 10, false);
        if (ui_select_name_state == true)
        {
          mode = 0xff;
          update_performance_name();
        }
      }
    }

    else if (mode == 0)
    {
      mode = 1;
      strcpy(edit_string_global, seq.name);
      setCursor_textGrid(1, 2);
      display.print(F("[          ]    "));
      ui_select_name_state = UI_select_name(2, 2, 10, true);
      virtual_typewriter_init(0);
      virtual_typewriter_active = true;
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    virtual_typewriter_active = false;
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_set_multisample_name(uint8_t param)
{
  static uint8_t mode;
  static uint8_t ui_select_name_state;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    registerTouchHandler(handle_generic_virtual_typewriter_touch);

    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    helptext_r(F("< > SELECT, PUSH TO EDIT NAME"));
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    mode = 0;
    setCursor_textGrid(1, 1);

    display.print(F("MULTISAMPLE NAME"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (mode == 0) {
        seq.active_multisample = constrain(seq.active_multisample + e.dir * e.speed, 0, NUM_MULTISAMPLES - 1);
      }
      else if (mode == 2) {
        ui_select_name_state = UI_select_name(2, 4, BANK_NAME_LEN - 1, false);
      }
    }

    else if (e.pressed) {
      if (mode == 2)
      {
        ui_select_name_state = UI_select_name(2, 4, BANK_NAME_LEN - 1, false);
        if (ui_select_name_state == true)
        {
          mode = 0xff;
          update_multisample_name();
        }

      }
      if (mode == 0) {
        mode = 1;
      }
    }
    if (mode == 0)
    {
      setCursor_textGrid(1, 2);
      display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
      print_formatted_number(seq.active_multisample, 2);
      setCursor_textGrid(3, 2);
      display.print(F("["));
      setCursor_textGrid(15, 2);
      display.print(F("]"));
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      show(2, 4, 11, msp[seq.active_multisample].name);
    }
    if (mode == 1)
    {
      mode = 2;
      strcpy(edit_string_global, msp[seq.active_multisample].name);
      setCursor_textGrid(3, 2);
      ui_select_name_state = UI_select_name(2, 4, BANK_NAME_LEN - 1, true);
      setCursor_textGrid(15, 2);
      display.print(F("]"));
      virtual_typewriter_init(0);
      virtual_typewriter_active = true;

    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    unregisterTouchHandler();
    display.fillScreen(COLOR_BACKGROUND);
    virtual_typewriter_active = false;
    encoderDir[ENC_R].reset();
  }
}

FLASHMEM void UI_func_sysex_send_bank(uint8_t param)
{
  static uint8_t pool_number;
  static uint8_t bank_number;
  static uint8_t mode;
  static uint8_t sysex_send_channel;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
    pool_number = configuration.dexed[selected_instance_id].pool;
    bank_number = configuration.dexed[selected_instance_id].bank;
    mode = 0;
    sysex_send_channel = 1;
    strcpy(tmp_bank_name, g_bank_name[selected_instance_id]);
    setCursor_textGrid(1, 1);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("MIDI Send Bank"));
    show(2, 3, 1, "[");
    show(2, 15, 1, "]");
    show(2, 1, 2, configuration.dexed[selected_instance_id].bank);
    show(2, 4, 10, tmp_bank_name);
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      switch (mode)
      {
      case 0: // Bank selection
        bank_number = constrain(bank_number + e.dir, 0, MAX_BANKS - 1);
        get_bank_name(configuration.dexed[selected_instance_id].pool, bank_number, tmp_bank_name);
#ifdef DEBUG
        LOG.printf("send bank sysex %d - bank:[%s]\n", bank_number, tmp_bank_name);
#endif
        show(2, 1, 2, bank_number);
        show(2, 4, 10, tmp_bank_name);
        break;

      case 1: // Channel selection
        sysex_send_channel = constrain(sysex_send_channel + e.dir, 1, 16);
        show(2, 1, 16, PSTR("Channel"));
        show(2, 12, 2, sysex_send_channel);
        break;
      }
    }

    if (e.pressed) {

      mode++;
      switch (mode)
      {
      case 1:
        show(2, 1, 16, PSTR("Channel"));
        show(2, 12, 2, sysex_send_channel);
        helptext_r(F("< > SELECT CHANNEL"));
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        break;

      case 2:
        if (strcmp(PSTR("*ERROR*"), tmp_bank_name) != 0)
        {
          char filename[FILENAME_LEN + 10];
          snprintf_P(filename, sizeof(filename), PSTR("/%s/%d/%d/%s.syx"), DEXED_CONFIG_PATH, pool_number, bank_number, tmp_bank_name);
#ifdef DEBUG
          LOG.print(F("Send bank "));
          LOG.print(filename);
          LOG.println(F(" from SD."));
#endif
          File sysex = SD.open(filename);
          if (!sysex)
          {
#ifdef DEBUG
            LOG.println(F("Cannot read from SD."));
#endif
            show(2, 1, 16, PSTR("Read error."));
            bank_number = 0xff;
          }
          else
          {
            uint8_t bank_data[4104];
            sysex.read(bank_data, 4104);
            sysex.close();

            show(2, 1, 16, PSTR("Sending Ch"));
            show(2, 12, 2, sysex_send_channel);
            send_sysex_bank(sysex_send_channel, bank_data);

            show(2, 1, 16, PSTR("Done."));
            bank_number = 0xff;
          }
        }
        else
        {
          show(2, 1, 16, PSTR("No bank."));
          bank_number = 0xff;
        }
        mode = 0xff;
        delay(MESSAGE_WAIT_TIME);
        LCDML.FUNC_goBackToMenu();
      }
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();

    if (bank_number < 0xff)
    {
      _cancel_message_old_menus();
    }
  }
}

FLASHMEM void UI_func_sysex_send_voice(uint8_t param)
{
  static uint8_t mode;
  static uint8_t pool_number;
  static uint8_t bank_number;
  static uint8_t voice_number;
  static uint8_t sysex_send_channel;

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    clear_bottom_half_screen_without_backbutton();
    //The back button should be there automatically but it is not, need further check
    //TouchButton::drawButton(GRID.X[0], GRID.Y[5], "GO", back_text, TouchButton::BUTTON_NORMAL);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    mode = 0;
    pool_number = configuration.dexed[selected_instance_id].pool;
    bank_number = configuration.dexed[selected_instance_id].bank;
    voice_number = configuration.dexed[selected_instance_id].voice;
    sysex_send_channel = 1;

    strcpy(tmp_bank_name, g_bank_name[selected_instance_id]);
    strcpy(tmp_voice_name, g_voice_name[selected_instance_id]);
    MicroDexed[selected_instance_id]->getName(tmp_voice_name);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(1, 1);
    display.print(F("MIDI Send Voice"));
    show(2, 1, 2, bank_number);
    show(2, 5, 10, g_bank_name[selected_instance_id]);
    show(2, 4, 1, "[");
    show(2, 15, 1, "]");
    helptext_r(F("< > SELECT BANK"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      switch (mode)
      {
      case 0: // Bank selection
        bank_number = constrain(bank_number + e.dir, 0, MAX_BANKS - 1);
        get_bank_name(pool_number, bank_number, tmp_bank_name);
        show(2, 1, 2, bank_number);
        show(2, 5, 10, tmp_bank_name);
        get_voice_name(pool_number, bank_number, voice_number, tmp_voice_name);
        break;

      case 1: // Voice selection
        voice_number = constrain(voice_number + e.dir, 0, MAX_VOICES - 1);
        get_voice_name(pool_number, bank_number, voice_number, tmp_voice_name);
        MicroDexed[selected_instance_id]->getName(tmp_voice_name);
        show(2, 1, 2, voice_number + 1);
        show(2, 5, 10, tmp_voice_name);
        break;

      case 2: // Channel selection
        sysex_send_channel = constrain(sysex_send_channel + e.dir, 1, 16);
        show(2, 1, 16, PSTR("Channel"));
        show(2, 12, 2, sysex_send_channel);
        break;
      }
    }
    if (e.pressed) {
      mode++;

      switch (mode) {
      case 1:
        show(2, 1, 2, voice_number + 1);
        show(2, 5, 10, tmp_voice_name);
        helptext_r(F("< > SELECT VOICE"));
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        break;
      case 2:
        show(2, 1, 16, PSTR("Channel"));
        show(2, 12, 2, sysex_send_channel);
        helptext_r(F("< > SELECT CHANNEL"));
        display.setTextSize(2);
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        break;
      case 3:
        if (strcmp(PSTR("*ERROR*"), tmp_bank_name) != 0)
        {
          char filename[FILENAME_LEN + 10];
          snprintf(filename, sizeof(filename), PSTR("/%s/%d/%d/%s.syx"), DEXED_CONFIG_PATH, pool_number, bank_number, tmp_bank_name);
#ifdef DEBUG
          LOG.print(F("Send voice "));
          LOG.print(voice_number);
          LOG.print(F(" of "));
          LOG.print(filename);
          LOG.println(F(" from SD."));
#endif
          File sysex = SD.open(filename);
          if (!sysex)
          {
#ifdef DEBUG
            LOG.println(F("Cannot read from SD."));
#endif
            show(2, 1, 16, PSTR("Read error."));
            bank_number = 0xff;
          }
          else
          {
            uint8_t voice_data[155];
            uint8_t encoded_voice_data[128];

            sysex.seek(6 + (voice_number * 128));
            sysex.read(encoded_voice_data, 128);

            MicroDexed[selected_instance_id]->decodeVoice(voice_data, encoded_voice_data);

            show(2, 1, 16, PSTR("Sending Ch"));
            show(2, 12, 2, sysex_send_channel);
            send_sysex_voice(sysex_send_channel, voice_data);

            delay(MESSAGE_WAIT_TIME);
            show(2, 1, 16, PSTR("Done."));
            sysex.close();

            bank_number = 0xff;
          }
        }
        else
        {
          show(2, 1, 16, PSTR("No voice."));
          bank_number = 0xff;
        }
        mode = 0xff;
        delay(MESSAGE_WAIT_TIME);
        LCDML.FUNC_goBackToMenu();
        break;
      }
    }
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    if (mode < 0xff)
    {
      _cancel_message_old_menus();
    }
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}



extern uint8_t vtw_x;

FLASHMEM bool UI_select_name(uint8_t y, uint8_t x, uint8_t len, bool init)
{
  static uint8_t edit_value;
  static uint8_t last_char_pos;

  vtw_x = x;

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  if (init) {
    edit_mode_global = false;
    edit_pos_global = 0;

    edit_value = search_accepted_char(edit_string_global[edit_pos_global]);
    last_char_pos = strlen(edit_string_global);
    string_trim(edit_string_global); // just to be sure
    display.setTextSize(2);
    display.setTextColor(GREY3, COLOR_BACKGROUND);
    setCursor_textGrid(x + len + 3, y);
    display.print(PSTR(" OK "));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(x, y);
    edit_len_global = len;
    //virtual_typewriter_update_display();
    return false;
  }


  // Encoder handling
  if (LCDML.BT_checkDown() || LCDML.BT_checkUp()) {

    if (LCDML.BT_checkDown())
    {
      if (edit_mode_global == true)
      {
        edit_value = search_accepted_char(edit_string_global[edit_pos_global]);

        if (edit_value < sizeof(accepted_chars) - 2)
          edit_value++;
        if (edit_value == 0 && edit_string_global[constrain(edit_pos_global + 1, 0, len)] > 0)
          edit_value = 1;
        edit_string_global[edit_pos_global] = accepted_chars[edit_value];
        // display.setTextColor(COLOR_BACKGROUND, COLOR_DRUMS);
        // setCursor_textGrid(x + edit_pos_global, y);
        // display.print(edit_string_global[edit_pos_global]);
        // display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      }
      else
      {

        if (edit_pos_global == len - 1)
        {
          edit_pos_global++;
          display.setTextColor(COLOR_SYSTEXT, DARKGREEN);
          setCursor_textGrid(x + len + 3, y);
          display.print(PSTR("[OK]"));
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

        }
        else
          // if (edit_string[edit_pos] != 0 && edit_string[edit_pos] != 32)
          if (edit_string_global[edit_pos_global] != 0)
          {
            edit_pos_global = constrain(edit_pos_global + 1, 0, len);
            if (edit_pos_global < len - 1)
            {
              // setCursor_textGrid(x + edit_pos_global, y);
              // display.setTextColor(COLOR_BACKGROUND, COLOR_PITCHSMP);
              // display.print(edit_string_global[edit_pos_global]); // highlight current char
              // display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
            }
            // if (edit_pos_global > 0)
            // {
            //   display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
            //   setCursor_textGrid(x + edit_pos_global - 1, y);
            //   display.print(edit_string_global[edit_pos_global - 1]); // normal char to the left
            // }
          }
        // else
         // {
         //   if (edit_pos_global + 1 > last_char_pos)
         //     edit_pos_global = len;
         // }

      }
    }
    else if (LCDML.BT_checkUp())
    {
      if (edit_mode_global == true)
      {
        edit_value = search_accepted_char(edit_string_global[edit_pos_global]);
        if (edit_value >= 1)
          edit_value--;
        if (edit_value == 0 && edit_string_global[constrain(edit_pos_global + 1, 0, len)] > 0)
          edit_value = 0;
        edit_string_global[edit_pos_global] = accepted_chars[edit_value];
        // display.setTextColor(COLOR_BACKGROUND, COLOR_DRUMS);
        // setCursor_textGrid(x + edit_pos_global, y);
        // display.print(edit_string_global[edit_pos_global]);
        // display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      }
      else
      {
        if (edit_pos_global == len)
        {
          display.setTextColor(GREY3, COLOR_BACKGROUND);
          setCursor_textGrid(x + len + 3, y);
          display.print(PSTR("[OK]"));
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
        }

        if (edit_pos_global > last_char_pos)
          edit_pos_global = last_char_pos;
        else
          edit_pos_global = constrain(edit_pos_global - 1, 0, len);
      }
    }

  }
  if (LCDML.BT_checkEnter()) {
    if (edit_pos_global == len) {
      edit_pos_global = 0;
      edit_mode_global = false;
      return true;
    }
    else {
      edit_mode_global = !edit_mode_global;
      // virtual_typewriter_update_display();
      return false;
    }
  }

  virtual_typewriter_update_display();

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  encoderDir[ENC_R].reset();

  return false;
}



extern FLASHMEM uint8_t search_accepted_char(uint8_t c)
{
  // if (c == 0)
  //   c = 32;

  for (uint8_t i = 0; i < sizeof(accepted_chars) - 1; i++)
  {
#ifdef DEBUG
    LOG.print(i, DEC);
    LOG.print(F(":"));
    LOG.print(c);
    LOG.print(F("=="));
    LOG.println(accepted_chars[i], DEC);
#endif
    if (c == accepted_chars[i])
      return (i);
  }
  return (0);
}

FLASHMEM void display_int(int16_t var, uint8_t size, bool zeros, bool brackets, bool sign)
{
  display_float(float(var), size, 0, zeros, brackets, sign);
}

FLASHMEM void display_float(float var, uint8_t size_number, uint8_t size_fraction, bool zeros, bool brackets, bool sign)
{
  char s[display_cols + 3];

  if (size_fraction > 0)
  {
    if (zeros == true && sign == true)
      snprintf_P(s, sizeof(s), PSTR("%+0*.*f"), size_number + size_fraction + 2, size_fraction, var);
    else if (zeros == true && sign == false)
      snprintf_P(s, sizeof(s), PSTR("%0*.*f"), size_number + size_fraction + 1, size_fraction, var);
    else if (zeros == false && sign == true)
      snprintf_P(s, sizeof(s), PSTR("%+*.*f"), size_number + size_fraction + 2, size_fraction, var);
    else if (zeros == false && sign == false)
      snprintf_P(s, sizeof(s), PSTR("%*.*f"), size_number + size_fraction + 1, size_fraction, var);
  }
  else
  {
    if (zeros == true && sign == true)
      snprintf_P(s, sizeof(s), PSTR("%+0*d"), size_number + 1, int(var));
    else if (zeros == true && sign == false)
      snprintf_P(s, sizeof(s), PSTR("%0*d"), size_number, int(var));
    else if (zeros == false && sign == true)
      snprintf_P(s, sizeof(s), PSTR("%+*d"), size_number + 1, int(var));
    else if (zeros == false && sign == false)
      snprintf_P(s, sizeof(s), PSTR("%*d"), size_number, int(var));
  }

  if (brackets == true)
  {
    char tmp[display_cols + 1];

    strcpy(tmp, s);
    sprintf(s, PSTR("[%s]"), tmp);
  }

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(s);
  display.setTextColor(COLOR_SYSTEXT);
}

FLASHMEM void display_bar_int(const char* title, uint32_t value, float factor, int32_t min_value, int32_t max_value, uint8_t size, bool zeros, bool sign, bool init)
{
  display_bar_float(title, float(value), factor, min_value, max_value, size, 0, zeros, sign, init);
}

FLASHMEM void display_bar_float(const char* title, float value, float factor, int32_t min_value, int32_t max_value, uint8_t size_number, uint8_t size_fraction, bool zeros, bool sign, bool init)
{
  uint8_t size;
  // float v;
  // float _vi = 0.0;
  // uint8_t vf;
  // uint8_t vi;

  if (size_fraction == 0)
    size = size_number;
  else
    size = size_number + size_fraction + 1;
  if (sign == true)
    size++;

  // v = float((value - min_value) * (display_cols - size)) / (max_value - min_value);
  // vf = uint8_t(modff(v, &_vi) * 10.0 + 0.5);
  // vi = uint8_t(_vi);

  if (sign == true)
    size += 1;

  // Title
  if (init == true)
    show(1, 1, display_cols - 2, title);

  // Value
  display.setCursor(CHAR_width * (display_cols - size - 3), CHAR_height * 2);
  display_float(value * factor, size_number, size_fraction, zeros, false, sign); // TBD

  // Bar
  // if (vi == 0)
  checkWebRemote();
  if (value == 0)
  {
    display.fillRect(CHAR_width, 2 * CHAR_height, 12 * CHAR_width, CHAR_height - 2, COLOR_BACKGROUND);
  }
  else
  {
    display.fillRect(CHAR_width, 2 * CHAR_height, value * 1.43, CHAR_height - 2, COLOR_SYSTEXT);
    display.fillRect(CHAR_width + value * 1.43, 2 * CHAR_height, (max_value - value) * 1.43 + 1, CHAR_height - 2, COLOR_BACKGROUND);
  }
}

FLASHMEM inline void display_meter_int(const char* title, uint32_t value, float factor, float offset, int32_t min_value, int32_t max_value, uint8_t size, bool zeros, bool sign, bool init)
{
  display_meter_float(title, float(value), factor, offset, min_value, max_value, size, 0, zeros, sign, init);
}

FLASHMEM void display_meter_float(const char* title, float value, float factor, float offset, int32_t min_value, int32_t max_value, uint8_t size_number, uint8_t size_fraction, bool zeros, bool sign, bool init)
{
  uint8_t size = 0;
  float v;
  // float _vi = 0.0;
  // uint8_t vf;
  // uint8_t vi;

  if (size_fraction == 0)
    size = size_number;
  else
    size = size_number + size_fraction + 1;
  if (sign == true)
    size++;

  // v = float((value - min_value) * (display_cols - size)) / (max_value - min_value);
  v = float((value - min_value) * (16 * 8 + 2 - size)) / (max_value - min_value);
  // vf = uint8_t(modff(v, &_vi) * 10.0 + 0.5);
  // vi = uint8_t(_vi);

  if (init == true)
  {
    // Title
    display.setCursor(CHAR_width, CHAR_height);
    display.print(title);
    checkWebRemote();
    display.drawRect(CHAR_width, 2 * CHAR_height + 2, CHAR_width * 11 + 1, CHAR_height - 5, GREY1);
  }

  // Value

  display.setCursor((display_cols - size - 3) * CHAR_width, CHAR_height * 2);

  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print((value + offset) * factor);

  // new gauge
  checkWebRemote();
  display.fillRect(CHAR_width + 1, 2 * CHAR_height + 4, v + 2, 8, COLOR_BACKGROUND);
  display.fillRect(CHAR_width + v + 5, 2 * CHAR_height + 4, CHAR_width * 10 + 7 - v, 8, COLOR_BACKGROUND);
  display.fillRect(CHAR_width + v + 1, 2 * CHAR_height + 4, 4, 8, COLOR_SYSTEXT);
}

FLASHMEM void string_trim(char* s)
{
  int i;

  while (isspace(*s))
    s++; // skip left side white spaces
  for (i = strlen(s) - 1; (isspace(s[i])); i--)
    ; // skip right side white spaces
  s[i + 1] = '\0';
}

FLASHMEM void locate_previous_non_favorite()
{
  // find prev. non fav in current bank
  do
  {
    if (configuration.dexed[selected_instance_id].voice == 0)
    {
      configuration.dexed[selected_instance_id].voice = 32; //+1
      configuration.dexed[selected_instance_id].bank--;

      if (configuration.dexed[selected_instance_id].bank < 1) {
        configuration.dexed[selected_instance_id].bank = MAX_BANKS - 1;
      }
      favsearcher++;
    }
    configuration.dexed[selected_instance_id].voice--;
    favsearcher++;
  } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
    selected_instance_id) == true &&
    favsearcher < 170);
  favsearcher = 0;
}

FLASHMEM void locate_previous_favorite()
{
  // worst case, nothing found below voice 0 /  bank 0 - start loop at last bank
  if (configuration.dexed[selected_instance_id].voice < 2 && configuration.dexed[selected_instance_id].bank == 0 && favsearcher < 170)
  {
    configuration.dexed[selected_instance_id].bank = MAX_BANKS - 1;
    configuration.dexed[selected_instance_id].voice = 32;
  }
  else

    if (configuration.dexed[selected_instance_id].voice == 0 && configuration.dexed[selected_instance_id].bank < MAX_BANKS - 1)
    { // if at begin of any other bank
      configuration.dexed[selected_instance_id].bank--;
      configuration.dexed[selected_instance_id].voice = 32;
    }

  if (configuration.dexed[selected_instance_id].voice >= 0 && configuration.dexed[selected_instance_id].bank >= 0)
  {
    print_fav_search_text(FAV_LEFT);

    do
    { // first find previous fav in current bank

      if (configuration.dexed[selected_instance_id].voice == 0)
      {

        if (configuration.dexed[selected_instance_id].bank == 0)
        {
          configuration.dexed[selected_instance_id].bank = MAX_BANKS - 1;
          configuration.dexed[selected_instance_id].voice = 32;
        }
        else
          configuration.dexed[selected_instance_id].bank--;
        configuration.dexed[selected_instance_id].voice = 32;
      }
      else

        configuration.dexed[selected_instance_id].voice--;
      favsearcher++;

    } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
      selected_instance_id) == false &&
      configuration.dexed[selected_instance_id].voice >= 1 && favsearcher < 36);

    // if found, we are done. else quick check in previous banks

    if (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
      selected_instance_id) == false &&
      configuration.dexed[selected_instance_id].voice >= 0 && configuration.dexed[selected_instance_id].bank >= 0 && favsearcher < 170)
    {
      configuration.dexed[selected_instance_id].voice = 32;

      do
      { // seek for previous bank
        configuration.dexed[selected_instance_id].bank--;
        favsearcher++;
      } while (quick_check_favorites_in_bank(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, selected_instance_id) == false && favsearcher < 132 && configuration.dexed[selected_instance_id].bank >= 0);

      do
      { // last try to search if a bank with fav was found

        configuration.dexed[selected_instance_id].voice--;
        favsearcher++;
      } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
        selected_instance_id) == false &&
        configuration.dexed[selected_instance_id].voice >= 1 && favsearcher < 170);
    }
  }
  favsearcher = 0;
}

FLASHMEM void locate_next_favorite()
{
  bool RollOver = false;
  if (configuration.dexed[selected_instance_id].voice > 30 && configuration.dexed[selected_instance_id].bank >= MAX_BANKS - 1)
  { // if at end of all banks
    configuration.dexed[selected_instance_id].bank = 0;
    configuration.dexed[selected_instance_id].voice = 0;
    RollOver = true;
  }
  else if (configuration.dexed[selected_instance_id].voice > 30 && configuration.dexed[selected_instance_id].bank < MAX_BANKS - 1)
  { // if at end of any other bank
    configuration.dexed[selected_instance_id].bank++;
    configuration.dexed[selected_instance_id].voice = 0;
  }

  if (configuration.dexed[selected_instance_id].voice <= 30 && configuration.dexed[selected_instance_id].bank <= MAX_BANKS)
  {
    print_fav_search_text(FAV_RIGHT);

    do
    { // first find next fav in current bank

      if (RollOver == false)
        configuration.dexed[selected_instance_id].voice++;
      else
        RollOver = true;
      favsearcher++;

    } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
      selected_instance_id) == false &&
      configuration.dexed[selected_instance_id].voice <= 32 && favsearcher < 36);

    // if found, we are done. else quick check in next banks

    if (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
      selected_instance_id) == false &&
      configuration.dexed[selected_instance_id].bank < MAX_BANKS && favsearcher < 170)
    {
      configuration.dexed[selected_instance_id].voice = 0;

      do
      { // seek in next bank

        configuration.dexed[selected_instance_id].bank++;
        if (configuration.dexed[selected_instance_id].bank > MAX_BANKS - 1 && favsearcher < 190)
        {
          configuration.dexed[selected_instance_id].bank = 0;
          configuration.dexed[selected_instance_id].voice = 0;
        }
        favsearcher++;
      } while (quick_check_favorites_in_bank(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, selected_instance_id) == false && favsearcher < 132);

      if (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
        selected_instance_id) == false &&
        configuration.dexed[selected_instance_id].voice <= 32 && favsearcher < 190)
      {
        do
        { // last bank to search if a fav can be found

          configuration.dexed[selected_instance_id].voice++;
          favsearcher++;
        } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
          selected_instance_id) == false &&
          favsearcher < 170);
      }
    }
  }
  favsearcher = 0;
}

FLASHMEM void locate_next_non_favorite()
{
  // find next non-fav in current bank
  do
  {
    configuration.dexed[selected_instance_id].voice++;
    if (configuration.dexed[selected_instance_id].voice > 31)
    {
      configuration.dexed[selected_instance_id].voice = 0;
      configuration.dexed[selected_instance_id].bank++;
      if (configuration.dexed[selected_instance_id].bank > MAX_BANKS - 1) {
        configuration.dexed[selected_instance_id].bank = 0;
      }
      favsearcher++;
    }
    favsearcher++;
  } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
    selected_instance_id) == true &&
    favsearcher < 170);
  favsearcher = 0;
}

FLASHMEM void locate_random_non_favorite()
{
  // find random non-fav
  do
  {
    configuration.dexed[selected_instance_id].voice = random(32);
    configuration.dexed[selected_instance_id].bank = random(MAX_BANKS - 1);
    favsearcher++;
  } while (check_favorite(configuration.dexed[selected_instance_id].pool, configuration.dexed[selected_instance_id].bank, configuration.dexed[selected_instance_id].voice,
    selected_instance_id) == true &&
    favsearcher < 100);
  favsearcher = 0;
}

FLASHMEM bool check_favorite(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id)
{
  p = constrain(p, 0, DEXED_POOLS - 1);
  b = constrain(b, 0, MAX_BANKS - 1);
  v = constrain(v, 0, MAX_VOICES - 1);
  char tmp[CONFIG_FILENAME_LEN];
  File myFav;
  if (sd_card_internal > 0)
  {
    snprintf_P(tmp, sizeof(tmp), PSTR("/%s/%d/%s/%d/%d.fav"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b, v);
#ifdef DEBUG
    LOG.print(F("check if Voice is a Favorite: "));
    LOG.print(tmp);
    LOG.println();
#endif
    if (SD.exists(tmp))
    { // is Favorite
#ifdef DEBUG
      LOG.println(F(" - It is in Favorites."));
#endif
      return true;
    }
    else
    { // it was not a favorite

#ifdef DEBUG
      LOG.println(F(" - It is not in Favorites."));
#endif
      return false;
    }
  }
  else
    return false;
}

FLASHMEM float eraseBytesPerSecond(const unsigned char* id)
{
  if (id[0] == 0x20)
    return 152000.0; // Micron
  if (id[0] == 0x01)
    return 500000.0; // Spansion
  if (id[0] == 0xEF)
    return 419430.0; // Winbond
  if (id[0] == 0xC2)
    return 279620.0; // Macronix
  return 320000.0;   // guess?
}

FLASHMEM void load_sd_directory_files_only()
{

  File sd_root = SD.open(PSTR("/MIDI"));

  fm.sd_sum_files = 0;
  sdcard_infos.files.clear();

  while (true)
  {
    File sd_entry = sd_root.openNextFile();
    if (!sd_entry)
      break;

    if (sd_entry.isDirectory() == false && strstr(sd_entry.name(), PSTR("._")) == NULL)
    {

      //new code
      storage_file_s entry;
      entry.name = sd_entry.name();
      entry.size = sd_entry.size();
      entry.isDirectory = sd_entry.isDirectory();
      sdcard_infos.files.emplace_back(entry);

      fm.sd_sum_files++;
    }

    sd_entry.close();
  }
  sd_root.close();

  // clear all the unused files in array

    // for (uint8_t i = fm.sd_sum_files; i < MAX_FILES; i++)
    // {
    //   strcpy(sdcard_infos.files[i].name, "");
    //   sdcard_infos.files[i].size = 0;
    //   sdcard_infos.files[i].isDirectory = false;
    // }

   //old
   // qsort(sdcard_infos.files, fm.sd_sum_files, sizeof(storage_file_t), compare_files_by_name);

  //new
  std::sort(sdcard_infos.files.begin(), sdcard_infos.files.end(), compare_files_by_name);

}

#if defined SMFPLAYER
uint8_t smf_line = 14;
extern bool smf_playing;
bool smf_track_state[16] = { 1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1 };
uint8_t smf_track_inst[16] = { 1,1,1,1,1,1,1,1,1,8,1,1,1,1,1,1 };
static uint32_t smf_autoclear_last_check_ms = 0;

// ---------- SMF note cascade UI ----------
static const uint8_t  SMF_CASCADE_TOPLINE = 14;       // existing area (14..23)
static const uint8_t  SMF_CASCADE_LINES = 10;       // 14..23 inclusive
static const uint8_t  SMF_CASCADE_ROWS = 9;        // rows below top bar (line 15..23)
static const uint16_t SMF_ROW_H = 9;        // matches current usage (smf_line * 9)
static const uint16_t SMF_COL_W = (CHAR_width_small * 3);
static const uint16_t SMF_X_OFFSET = (CHAR_width_small * 2);
static const uint16_t SMF_TOPBAR_EXTRA_X = CHAR_width_small; // 1 char to the right
// FLASHMEM static inline uint16_t _smf_bar_x(uint8_t ch) { return _smf_col_x(ch) + SMF_TOPBAR_EXTRA_X; }
// FLASHMEM static inline uint16_t _smf_bar_w(void) { return SMF_COL_W - SMF_TOPBAR_EXTRA_X; }

static char    smf_cascade[16][SMF_CASCADE_ROWS][3];  // 2 chars + '\0' (e.g. "C#")
static uint8_t smf_last_active_note[16];              // 255 = none
static bool    smf_note_active[16][128];              // per-channel note state

FLASHMEM static inline uint16_t _smf_col_x(uint8_t ch) {
  return SMF_X_OFFSET + (ch * SMF_COL_W);
}


// text X offset inside each 3-char column (keeps your original alignment)
FLASHMEM static inline uint16_t _smf_text_x(uint8_t ch) {
  return _smf_col_x(ch) + (CHAR_width_small * 1);
}

FLASHMEM static inline uint16_t _smf_line_y(uint8_t line) {
  return line * SMF_ROW_H;
}

FLASHMEM static void smf_ui_clear_channel(uint8_t ch) {
  checkWebRemote();
  smf_last_noteon_note[ch] = 255;
  // Draw the continuous GREY3 topbar ONCE (avoid per-channel fragmented blocks)
  if (ch == 0) {
    const uint16_t bar_x = _smf_col_x(0) + CHAR_width_small;         // shift right by 1 char
    const uint16_t bar_y = _smf_line_y(SMF_CASCADE_TOPLINE);
    const uint16_t bar_right = _smf_col_x(15) + SMF_COL_W;           // last channel (0..15)
    const uint16_t bar_w = bar_right - bar_x;

    display.fillRect(bar_x, bar_y, bar_w, SMF_ROW_H, GREY3);
  }

  // Rows below: RESTORED (full width, black, original behavior)
  display.fillRect(_smf_col_x(ch),
    _smf_line_y(SMF_CASCADE_TOPLINE + 1),
    SMF_COL_W,
    SMF_ROW_H * SMF_CASCADE_ROWS,
    COLOR_BACKGROUND);

  display.console = false;

  for (uint8_t r = 0; r < SMF_CASCADE_ROWS; r++) {
    smf_cascade[ch][r][0] = '\0';
  }
  smf_last_active_note[ch] = 255;
  for (uint8_t n = 0; n < 128; n++) {
    smf_note_active[ch][n] = false;
  }
}

FLASHMEM static void smf_ui_draw_topbar(uint8_t ch) {
  // NOTE:
  // The continuous GREY3 bar is drawn elsewhere (e.g. in smf_ui_clear_channel when ch==0).
  // This function must NOT draw any GREY3 rectangles, otherwise the bar becomes fragmented.

  display.setTextColor(GREY1, GREY3);
  display.setCursor(_smf_text_x(ch), _smf_line_y(SMF_CASCADE_TOPLINE));

  if (smf_last_active_note[ch] < 128) {
    char tmp[3];
    snprintf_P(tmp, sizeof(tmp), PSTR("%-2s"), noteNames[smf_last_active_note[ch] % 12]);
    display.print(tmp);
  }
  else {
    // Clear the 2-char note field for this channel (keeps background GREY3)
    display.print(F("  "));
  }
}

FLASHMEM static void smf_ui_redraw_cascade(uint8_t ch) {
  for (uint8_t r = 0; r < SMF_CASCADE_ROWS; r++) {
    const uint8_t line = SMF_CASCADE_TOPLINE + 1 + r;

    checkWebRemote();
    display.fillRect(_smf_col_x(ch),
      _smf_line_y(line),
      SMF_COL_W,
      SMF_ROW_H,
      COLOR_BACKGROUND);
    display.console = false;

    display.setTextColor(GREEN, COLOR_BACKGROUND);
    display.setCursor(_smf_text_x(ch), _smf_line_y(line));

    if (smf_cascade[ch][r][0] != '\0') {
      display.print(smf_cascade[ch][r]);
    }
    else {
      display.print(F("  "));
    }
  }
}

FLASHMEM static void smf_ui_push_note(uint8_t ch, const char* note2) {
  // shift down: last row drops off
  for (int r = SMF_CASCADE_ROWS - 1; r > 0; r--) {
    smf_cascade[ch][r][0] = smf_cascade[ch][r - 1][0];
    smf_cascade[ch][r][1] = smf_cascade[ch][r - 1][1];
    smf_cascade[ch][r][2] = '\0';
  }
  smf_cascade[ch][0][0] = note2[0];
  smf_cascade[ch][0][1] = note2[1];
  smf_cascade[ch][0][2] = '\0';

  smf_ui_redraw_cascade(ch);
}

FLASHMEM static void smf_ui_update_active(uint8_t ch, uint8_t note, bool on) {
  if (note >= 128) return;
  smf_note_active[ch][note] = on;

  if (on) {
    smf_last_active_note[ch] = note;  // show most recent active note
  }
  else {
    // if we just released the displayed note, pick another active one (if any)
    if (smf_last_active_note[ch] == note) {
      smf_last_active_note[ch] = 255;
      for (int n = 127; n >= 0; n--) {
        if (smf_note_active[ch][n]) {
          smf_last_active_note[ch] = (uint8_t)n;
          break;
        }
      }
    }
  }
  smf_ui_draw_topbar(ch);
}

FLASHMEM static void smf_ui_reset_cascade_all(void)
{
  if (!page_is(UI_func_midiplayer))
    return;

  for (uint8_t ch = 0; ch < 16; ch++)
  {
    smf_ui_clear_channel(ch);
    smf_ui_draw_topbar(ch);
    smf_ui_redraw_cascade(ch);
  }
}

static uint32_t smf_last_activity_ms[16] = { 0 };
static bool     smf_channel_has_history[16] = { false };

FLASHMEM static bool smf_channel_has_active_notes(uint8_t ch)
{
  for (uint8_t n = 0; n < 128; n++) {
    if (smf_note_active[ch][n]) return true;
  }
  return false;
}

FLASHMEM static void smf_ui_autoclear_inactive_channels_cb(uint32_t now_ms)
{
  // Only if we are on the SMF player page
  if (!page_is(UI_func_midiplayer))
    return;

  for (uint8_t ch = 0; ch < 16; ch++)
  {
    if (!smf_channel_has_history[ch])
      continue;

    // Do not clear if channel still holds notes
    if (smf_channel_has_active_notes(ch))
      continue;

    if (now_ms - smf_last_activity_ms[ch] >= 1000)
    {
      smf_ui_clear_channel(ch);
      smf_ui_draw_topbar(ch);
      smf_ui_redraw_cascade(ch);
      smf_channel_has_history[ch] = false;
    }
  }
}


// first note #35, B2, Acoustic BD
uint8_t smf_gm_mapping[48] = {
  MIDI_C5, //Acoustic Bass Drum 35
  MIDI_C5, //Bass Drum 1 36
  MIDI_CIS5, //Side Stick 37
  MIDI_B6, //Acoustic Snare 38
  MIDI_DIS5, //Hand Clap 39
  MIDI_E5, //Electric Snare 40
  MIDI_F3, //Low Floor Tom 41
  MIDI_G6, //Closed HH 42
  MIDI_A3, //High Floor Tom 43
  MIDI_GIS3, //Pedal HH 44
  MIDI_F3, //Low Tom 45
  MIDI_A6, //Open HH 46
  MIDI_A7, //Low-Mid Tom 47
  MIDI_C7, //Hi-Mid Tom 48
  MIDI_CIS4, //Crash 49
  MIDI_A3, //High Tom 50
  MIDI_AIS4, //Ride 51
  MIDI_CIS4, //Chinese Cymb 52
  MIDI_F4, //Ride Bell 53
  MIDI_FIS6, //Tamb 54
  MIDI_CIS4, //Splash Cymb 55
  MIDI_GIS6, //Cowbell 56
  MIDI_A4, //Crash 2 57
  MIDI_C6, //Vibraslap 58
  MIDI_AIS4, //Ride Cymb 59
  MIDI_A5, //Hi Bongo 60
  MIDI_GIS5, //Low Bongo 61
  MIDI_A5, //Mute Hi Conga 62
  MIDI_GIS5, //Open Hi Conga 63 
  MIDI_A5, //Low Conga 64
  MIDI_AIS6, //High Timbale 65
  MIDI_AIS6, //Low Timbale 66
  MIDI_AIS6, //High Agogo 67
  MIDI_AIS6, //Low Agogo 68 
  MIDI_D5, //Cabasa 69
  MIDI_D5, //Maracas 70
  MIDI_D5, //Short Whistle 71
  MIDI_D5, //Long Whistle 72
  MIDI_D5, //Short Guiro 73
  MIDI_D5, //Long Guiro 74
  MIDI_CIS7, //Claves 75
  MIDI_AIS6, //Hi Wood Block 76
  MIDI_AIS6, //Low Wood Block 77
  MIDI_AIS5, //Mute Cuica 78
  MIDI_AIS5, //Open Cuica 79
  MIDI_C6, //Mute Triange 80
  MIDI_CIS6, //Open Triangle 81
  MIDI_D5, //Shaker 82

};

//   midireader reader;
//   reader.open(filename);
//   //   setCursor_textGrid_small(0, 0);
//   //    display.print(filename);
//   // display.print("   ");

FLASHMEM static inline void smf_note_to_str(uint8_t note, char out3[3]) {
  snprintf_P(out3, 3, PSTR("%-2s"), noteNames[note % 12]);
}

FLASHMEM void midiCallback(midi_event* pev)
// Called by the MIDIFile library when a file event needs to be processed
// thru the midi communications interface.
// This callback is set up in the setup() function.
{
  char tmp[10];
  uint8_t inst_channel = 0;
  uint8_t in_note = 0;

  if ((pev->data[0] >= 0x80) && (pev->data[0] <= 0xa0) && smf_track_state[pev->channel] == 1)
  {
    //Serial.write(pev->data[0] | pev->channel);
    //Serial.write(&pev->data[1], pev->size-1);

    if (smf_track_inst[pev->channel] == 1)
      inst_channel = configuration.dexed[0].midi_channel;
    else if (smf_track_inst[pev->channel] == 2)
      inst_channel = configuration.dexed[1].midi_channel;

#if defined(DRUMS_FILTERS) 
    else if (smf_track_inst[pev->channel] == 3)
      inst_channel = configuration.dexed[2].midi_channel;

    else if (smf_track_inst[pev->channel] == 4)
      inst_channel = configuration.dexed[3].midi_channel;
#endif

    else if (smf_track_inst[pev->channel] == 5)
      inst_channel = microsynth[0].midi_channel;
    else if (smf_track_inst[pev->channel] == 6)
      inst_channel = microsynth[1].midi_channel;

    else if (smf_track_inst[pev->channel] == 7)
      inst_channel = configuration.epiano.midi_channel;
    else if (smf_track_inst[pev->channel] == 8)
      inst_channel = drum_midi_channel;
    else if (smf_track_inst[pev->channel] == 9)
      inst_channel = braids_osc.midi_channel;

    if (smf_track_inst[pev->channel] == 8) //basic GM drum mapping
    {
      in_note = smf_gm_mapping[pev->data[1] - 35];
    }
    else
      in_note = pev->data[1];

    snprintf_P(tmp, sizeof(tmp), PSTR("%-2s"), noteNames[pev->data[1] % 12]);

    const uint8_t status = pev->data[0] & 0xF0;
    const uint8_t vel = pev->data[2];

    // NOTE OFF can be either 0x80 or 0x90 with velocity 0
    const bool isNoteOn = (status == 0x90) && (vel > 0);
    const bool isNoteOff = (status == 0x80) || ((status == 0x90) && (vel == 0));

    if (isNoteOn)
    {
      smf_last_activity_ms[pev->channel] = millis();
      smf_channel_has_history[pev->channel] = true;

      if (page_is(UI_func_midiplayer))
      {
        const uint8_t ch = pev->channel;

        // Remember this NOTE ON (will be pushed to cascade on NOTE OFF)
        smf_last_noteon_note[ch] = pev->data[1];

        // Topbar shows current active note
        smf_ui_update_active(ch, pev->data[1], true);
      }


      handleNoteOn(inst_channel, in_note, vel, 0);
    }
    else if (isNoteOff)
    {
      smf_last_activity_ms[pev->channel] = millis();
      smf_channel_has_history[pev->channel] = true;

      if (page_is(UI_func_midiplayer))
      {
        const uint8_t ch = pev->channel;
        const uint8_t note = pev->data[1];

        // Push to cascade when the note ends (so cascade advances even without new notes)
        char tmp2[3];
        snprintf_P(tmp2, sizeof(tmp2), PSTR("%-2s"), noteNames[note % 12]);
        smf_ui_push_note(ch, tmp2);

        // Update active-note tracking for topbar
        smf_ui_update_active(ch, note, false);

        // Optional: if you want, clear "last noteon" only when the same note ends
        if (smf_last_noteon_note[ch] == note)
          smf_last_noteon_note[ch] = 255;
      }
      handleNoteOff(inst_channel, in_note, vel, 0);
    }

    flush_sysex();

    // ---- Auto-clear inactive channels even during playback (throttled) ----
    const uint32_t now_ms = millis();
    if (now_ms - smf_autoclear_last_check_ms >= 50) // 20 Hz is enough
    {
      smf_autoclear_last_check_ms = now_ms;
      smf_ui_autoclear_inactive_channels_cb(now_ms);
    }


    //    if (smf_line > 23)
    //        smf_line = 14;

    //--------------------
       // usbMIDI.send(pev->data[0], pev->data[1],pev->data[2],pev->channel, 0);
  }
}

FLASHMEM void _print_smf_track_state()
{
  for (uint8_t f = 0; f < 16; f++)
  {
    display.setCursor(
      SMF_X_OFFSET + f * (CHAR_width_small * 3) + (CHAR_width_small * 1),
      11 * CHAR_height_small + 5
    );
    if (generic_temp_select_menu == f + 2 && smf_track_state[f])
      display.setTextColor(COLOR_BACKGROUND, MIDDLEGREEN);
    else   if (generic_temp_select_menu == f + 2 && smf_track_state[f] == false)
      display.setTextColor(COLOR_BACKGROUND, RED);
    else
    {
      if (smf_track_state[f])
        display.setTextColor(MIDDLEGREEN, COLOR_BACKGROUND);
      else
        display.setTextColor(RED, COLOR_BACKGROUND);
    }
    print_formatted_number(f + 1, 2);
  }
}

FLASHMEM void _print_smf_track_instruments()
{
  for (uint8_t f = 0; f < 16; f++)
  {
    display.setCursor(
      SMF_X_OFFSET + f * (CHAR_width_small * 3) + (CHAR_width_small * 1),
      12 * CHAR_height_small + 5
    );

    if (generic_temp_select_menu == f + 2 + 16 && smf_track_inst[f] != 8)
    {
      display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
    }
    else if (smf_track_inst[f] != 8)
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    else
      if (generic_temp_select_menu == f + 2 + 16 && smf_track_inst[f] == 8)
        display.setTextColor(COLOR_BACKGROUND, COLOR_DRUMS);
      else
        display.setTextColor(COLOR_DRUMS, COLOR_BACKGROUND);

    if (smf_track_inst[f] == 1)
      display.print(PSTR("D1"));
    else if (smf_track_inst[f] == 2)
      display.print(PSTR("D2"));
    else if (smf_track_inst[f] == 3)
      display.print(PSTR("D3"));
    else if (smf_track_inst[f] == 4)
      display.print(PSTR("D4"));
    else  if (smf_track_inst[f] == 5)
      display.print(PSTR("M1"));
    else  if (smf_track_inst[f] == 6)
      display.print(PSTR("M2"));
    else  if (smf_track_inst[f] == 7)
      display.print(PSTR("EP"));
    else  if (smf_track_inst[f] == 8)
      display.print(PSTR("DR"));
    else  if (smf_track_inst[f] == 9)
      display.print(PSTR("BR"));
    else
      display.print(PSTR("??"));
  }
}

// FLASHMEM void midiSilence(void)
// // Turn everything off on every channel.
// // Some midi files are badly behaved and leave notes hanging, so between songs turn
// // off all the notes and sound
// {
//   midi_event ev;

//   // All sound off
//   // When All Sound Off is received all oscillators will turn off, and their volume
//   // envelopes are set to zero as soon as possible.
//   ev.size = 0;
//   ev.data[ev.size++] = 0xb0;
//   ev.data[ev.size++] = 120;
//   ev.data[ev.size++] = 0;

//   for (ev.channel = 0; ev.channel < 16; ev.channel++)
//     midiCallback(&ev);
// }

FLASHMEM void play_midi_file()
{
  int i;
  sprintf(filename, PSTR("/MIDI/%s"), sdcard_infos.files[generic_menu].name.c_str());
  // SMF.load("/MIDI/HIDNSEEK.mid");
  i = SMF.load(filename);

  setCursor_textGrid_small(33, 7);
  display.print(F("                   "));
  setCursor_textGrid_small(33, 7);
  if (i == 0) {
    display.setTextColor(GREEN, COLOR_BACKGROUND);
    display.print(F("OK "));
  }
  else
  {
    display.setTextColor(RED, COLOR_BACKGROUND);
    if (i == 1)
      display.print(F("BLANK FILENAME"));
    else if (i == 2)
      display.print(F("ERROR OPEN FILE"));
    else if (i == 3)
      display.print(F("NOT A MIDI FILE"));
    else if (i == 4)
      display.print(F("HEADER SIZE ERR."));
    else if (i == 5)
      display.print(F("NOT TYPE 0 OR 1"));
    else if (i == 6)
      display.print(F("FMT 0 BUT MORE TRKS"));
    else if (i == 7)
      display.print(F("MORE TRKS REQUIRED"));
    else
      display.print(i);

  }
}
FLASHMEM void print_smf_parameters()
{
  if (smf_playing == false)
  {
    display.setTextColor(GREY2, COLOR_BACKGROUND);

    // Format placeholder (1 char)
    setCursor_textGrid_small(33, 3);
    display.print(F("-"));

    // Track count placeholder (2 chars)
    setCursor_textGrid_small(49, 3);
    display.print(F("--"));

    // Tempo placeholder (3 chars)
    setCursor_textGrid_small(33, 4);
    display.print(F("---"));

    // Time signature placeholder
    setCursor_textGrid_small(49, 4);
    display.print(F("-/-"));
    return;
  }

  // smf_playing == true
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  // ---- Clear fields first (prevents leftover '-' when numbers are shorter) ----

  // Format field width = 1
  setCursor_textGrid_small(33, 3);
  display.print(F(" "));

  // Track count field width = 2
  setCursor_textGrid_small(49, 3);
  display.print(F("  "));

  // Tempo field width = 3
  setCursor_textGrid_small(33, 4);
  display.print(F("   "));

  // (Optional) clear time signature field width = 3 (e.g., "4/4")
  setCursor_textGrid_small(49, 4);
  display.print(F("   "));

  // ---- Print actual values ----

  setCursor_textGrid_small(33, 3);
  display.print(SMF.getFormat());

  setCursor_textGrid_small(49, 3);
  display.print(SMF.getTrackCount());

  setCursor_textGrid_small(33, 4);
  display.print(SMF.getTempo());

  setCursor_textGrid_small(49, 4);
  display.print(SMF.getTimeSignature() >> 8);
  display.print(F("/"));
  display.print(SMF.getTimeSignature() & 0xf);
}

FLASHMEM void UI_func_midiplayer(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    if (sd_card_internal > 0)
    {
      // Auto create missing folders if needed
      if (!SD.exists(PSTR("MIDI")))
      {
        SD.mkdir(PSTR("MIDI"));
      }
    }
    fm.sd_sum_files = 0;
    global_edit_state = 0;
    generic_menu = 0;

    if (smf_playing)
      generic_temp_select_menu = 1;
    else
      generic_temp_select_menu = 0;

    fm.sd_mode = FM_BROWSE_FILES;
    fm.active_window = 0;
    fm.sd_cap_rows = 3;

    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_r(F("SELECT MIDI FILE"));
    helptext_l(back_text);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.setTextSize(1);
    setCursor_textGrid_small(1, 1);
    display.print(F("MIDI FILE PLAYER"));

    setCursor_textGrid_small(1, 3);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("FILE BROWSER"));

    setCursor_textGrid_small(20, 1);
    display.print(F("SONG NAME:"));

    setCursor_textGrid_small(20, 3);
    display.print(F("MIDI FORMAT:"));
    setCursor_textGrid_small(37, 3);
    display.print(F("NUM.TRACKS:"));
    setCursor_textGrid_small(20, 4);
    display.print(F("SONG TEMPO:"));
    setCursor_textGrid_small(37, 4);
    display.print(F("TIME SIG:"));

    setCursor_textGrid_small(20, 6);
    display.print(F("STATUS:"));
    setCursor_textGrid_small(20, 7);
    display.print(F("ERROR CODE:"));

    print_smf_parameters();

    load_sd_directory_files_only();
    // init cascade UI area
    for (uint8_t ch = 0; ch < 16; ch++) {
      smf_ui_clear_channel(ch);
      smf_ui_draw_topbar(ch);
      smf_ui_redraw_cascade(ch);
    }

  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.turned) {
      if (global_edit_state == 0)
      {
        generic_temp_select_menu = constrain(generic_temp_select_menu + e.dir, 0, 17 + 16);
      }
      else if (global_edit_state == 1)
      {
        if (generic_temp_select_menu == 0)
        {
          if (e.down)
          {
            if (fm.sd_selected_file == fm.sd_cap_rows && fm.sd_cap_rows > 2 && fm.sd_skip_files < fm.sd_sum_files - fm.sd_cap_rows - 1)
              fm.sd_skip_files++;
          }
          else
          {
            if (fm.sd_selected_file == 0 && fm.sd_skip_files > 0)
              fm.sd_skip_files--;
          }
          if (constrain(fm.sd_selected_file + e.dir, 0, fm.sd_cap_rows) < fm.sd_sum_files)
            fm.sd_selected_file = constrain(fm.sd_selected_file + e.dir, 0, fm.sd_cap_rows);
        }
      }
    }
    if (e.pressed && fm.sd_sum_files != 0) // handle button presses during menu
    {
      if (generic_temp_select_menu > 1 && generic_temp_select_menu < 18)
      {
        smf_track_state[generic_temp_select_menu - 2] = !smf_track_state[generic_temp_select_menu - 2];
      }
      else  if (generic_temp_select_menu > 17)
      {
        smf_track_inst[generic_temp_select_menu - 18]++;
        if (smf_track_inst[generic_temp_select_menu - 18] > 9)
          smf_track_inst[generic_temp_select_menu - 18] = 1;
      }

      else if (generic_temp_select_menu == 1 && smf_playing == false)
      {
        // Clear old note history before starting playback again
        smf_ui_reset_cascade_all();

        smf_playing = true;
        helptext_r(F("STOP PLAYING"));
        play_midi_file();
        global_edit_state = false;
        print_smf_parameters();

      }
      else if (generic_temp_select_menu == 1 && smf_playing)
      {
        //midiSilence();
        for (uint8_t instance_id = 0; instance_id < NUM_DEXED; instance_id++)
        {
          MicroDexed[instance_id]->panic();
        }

        SMF.close();
        smf_playing = false;
        global_edit_state = false;
        print_smf_parameters();
        helptext_r(F("START PLAYING"));
      }
      else
        global_edit_state = !global_edit_state;
    }

    if (fm.sd_sum_files == 0)
    {
      helptext_r(F("NO FILES IN MIDI FOLDER"));
      display.setTextColor(RED, COLOR_BACKGROUND);
    }
    else
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid_small(37, 0);
    display.print(PSTR("FILES: "));
    display.print(fm.sd_sum_files);

    if (fm.sd_sum_files != 0)
    {
      for (uint8_t f = 0; f < 4; f++)
      {
        if (f < fm.sd_sum_files)
        {
          storage_file_t sd_entry = sdcard_infos.files[fm.sd_skip_files + f];

          if (f == fm.sd_selected_file && fm.sd_parent_folder == false && global_edit_state && generic_temp_select_menu == 0)
          {
            display.setTextColor(COLOR_SYSTEXT, RED);
            generic_menu = fm.sd_skip_files + f;
          }
          else if (f == fm.sd_selected_file && fm.sd_parent_folder == false && generic_temp_select_menu == 0)
          {
            display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);
            generic_menu = fm.sd_skip_files + f;
          }
          else if (f == fm.sd_selected_file && fm.sd_parent_folder == false && generic_temp_select_menu != 0)
          {
            display.setTextColor(COLOR_BACKGROUND, GREY1);
            generic_menu = fm.sd_skip_files + f;
          }
          else
          {
            display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
          }
          show_smallfont_noGrid(f * 11 + 4 * 11, CHAR_width_small * 1, 17, sd_entry.name.c_str());
        }
        else
        {
          display.setTextColor(GREY3, COLOR_BACKGROUND);
          show_smallfont_noGrid(f * 11 + 4 * 11, CHAR_width_small * 1, 17, PSTR("---EMPTY---"));
        }
      }

      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      sprintf(filename, PSTR("%s"), sdcard_infos.files[generic_menu].name.c_str());
      show_smallfont_noGrid(CHAR_height_small * 1 + 2, CHAR_width_small * 33, 18, filename);

      if (generic_temp_select_menu == 0 && global_edit_state == false)
        helptext_r(F("SELECT MIDI FILE"));
      else if (generic_temp_select_menu == 1 && smf_playing == false)
        helptext_r(F("START PLAYING"));
      else  if (generic_temp_select_menu == 1 && smf_playing)
        helptext_r(F("STOP PLAYING"));

      else if (generic_temp_select_menu > 1 && generic_temp_select_menu < 18)
      {
        helptext_r(F("MUTE/UNMUTE TRACK"));
      }
      else  if (generic_temp_select_menu > 17)
      {
        helptext_r(F("SELECT INSTR."));
      }

      if (global_edit_state && generic_temp_select_menu == 1)
        display.setTextColor(COLOR_SYSTEXT, RED);
      else   if (global_edit_state == false && generic_temp_select_menu == 1)
        display.setTextColor(COLOR_BACKGROUND, COLOR_SYSTEXT);

      else
        display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

      setCursor_textGrid_small(33, 6);
      if (smf_playing)
        display.print(PSTR("PLAYING"));
      else
        display.print(PSTR("STOPPED"));

      _print_smf_track_state();
      _print_smf_track_instruments();

    }
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#else
FLASHMEM void UI_func_midiplayer(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_l(back_text);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.setTextSize(1);
    setCursor_textGrid_small(1, 1);
    display.print(F("MIDI FILE PLAYER"));
    setCursor_textGrid_small(1, 3);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("NOT AVAILABLE IN THIS CONFIGURATION"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}
#endif

FLASHMEM void UI_func_test_mute(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_r(F("CONFIRM"));
    helptext_l(back_text);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setTextSize(2);
    setCursor_textGrid(1, 1);
    display.print(F("TEST MENU"));
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    if (LCDML.BT_checkEnter())
    {
      if (seq.DAC_mute_state)
        dac_unmute();
      else
        dac_mute();
    }
    setCursor_textGrid(1, 2);
    if (seq.DAC_mute_state)
      display.print(F("UNMUTE DAC"));
    else
      display.print(F("MUTE DAC  "));
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#if !defined PSRAM  //PSRAM TEST can only run when a non-psram firmware is loaded
extern void psram_test();
#endif

// Extras/Test > Audio Benchmark (audio_benchmark.h): the same short audio
// load on every device, its time per block, the Teensy 4.1 as 100 %, and
// the devices measured so far (AUDIO_BENCH_FILE) as bars
// the small lines under the title: one large line (CHAR_height) higher than
// the text grid, the title is in the top line
#define BENCH_TOP_Y(row) ((row) * 10 - CHAR_height)
#define BENCH_LIST_Y (102 - CHAR_height)
#define BENCH_LIST_ROW 11
#define BENCH_LIST_ROWS 11
#define BENCH_BAR_X 156
#define BENCH_BAR_W 112
#define BENCH_SCROLL_X (DISPLAY_WIDTH - 5)
#define BENCH_STATUS_Y (DISPLAY_HEIGHT - CHAR_height_small - 10)   // above BACK / RUN

static uint8_t bench_scroll = 0;   // the first line shown

// the bars: linear, the best device fills the bar (200 % is twice as long as 100 %)
FLASHMEM static uint16_t audio_benchmark_bar(float score, float best)
{
  if (score <= 0 || best <= 0) return 1;
  const float w = BENCH_BAR_W * score / best;
  return w < 1 ? 1 : (w > BENCH_BAR_W ? BENCH_BAR_W : (uint16_t)(w + 0.5f));
}

FLASHMEM static uint8_t audio_benchmark_scroll_max(void)
{
  const uint8_t n = audio_benchmark_count();
  return n > BENCH_LIST_ROWS ? n - BENCH_LIST_ROWS : 0;
}

// scrolled so that this device's line is in view
FLASHMEM static void audio_benchmark_scroll_to_own(void)
{
  for (uint8_t i = 0; i < audio_benchmark_count(); i++)
    if (!audio_benchmark_entry(i).reference && strcmp(audio_benchmark_entry(i).device, MDT_DEVICE_NAME) == 0)
    {
      if (i < bench_scroll) bench_scroll = i;
      else if (i >= bench_scroll + BENCH_LIST_ROWS) bench_scroll = i - BENCH_LIST_ROWS + 1;
    }
  if (bench_scroll > audio_benchmark_scroll_max()) bench_scroll = audio_benchmark_scroll_max();
}

FLASHMEM static void audio_benchmark_draw_list(void)
{
  const uint8_t n = audio_benchmark_count();
  const uint16_t h = BENCH_LIST_ROW * BENCH_LIST_ROWS;
  checkWebRemote();
  display.fillRect(0, BENCH_LIST_Y, DISPLAY_WIDTH, h, COLOR_BACKGROUND);
  if (n == 0) return;
  if (bench_scroll > audio_benchmark_scroll_max()) bench_scroll = audio_benchmark_scroll_max();
  const float best = audio_benchmark_score(audio_benchmark_entry(0));
  for (uint8_t row = 0; row < BENCH_LIST_ROWS && bench_scroll + row < n; row++)
  {
    const uint8_t i = bench_scroll + row;
    const audio_bench_entry_t& e = audio_benchmark_entry(i);
    const bool mine = !e.reference && strcmp(e.device, MDT_DEVICE_NAME) == 0;
    const bool ref = e.reference;
    const float score = audio_benchmark_score(e);
    const uint16_t y = BENCH_LIST_Y + row * BENCH_LIST_ROW;
    char line[32];
    display.setTextSize(1);
    display.setTextColor(mine ? GREEN : (ref ? COLOR_SYSTEXT : GREY1), COLOR_BACKGROUND);
    display.setCursor(0, y);
    snprintf(line, sizeof line, "%02d %-22.22s", i + 1, e.device);
    display.print(line);
    const uint16_t w = audio_benchmark_bar(score, best);
    checkWebRemote();
    display.fillRect(BENCH_BAR_X, y, w, CHAR_height_small - 1, mine ? GREEN : (ref ? GREY1 : GREY2));
    if (w < BENCH_BAR_W)
    {
      checkWebRemote();
      display.fillRect(BENCH_BAR_X + w, y, BENCH_BAR_W - w, CHAR_height_small - 1, GREY4);
    }
    display.setCursor(BENCH_BAR_X + BENCH_BAR_W + 4, y);
    snprintf(line, sizeof line, "%5d%%", (int)(score + 0.5f));
    display.print(line);
  }
  // the scrollbar (ENC_R): always there, full while the whole list fits
  {
    uint16_t th = h, ty = BENCH_LIST_Y;
    if (n > BENCH_LIST_ROWS)
    {
      th = h * BENCH_LIST_ROWS / n < 6 ? 6 : h * BENCH_LIST_ROWS / n;
      ty = BENCH_LIST_Y + (uint32_t)(h - th) * bench_scroll / audio_benchmark_scroll_max();
    }
    checkWebRemote();
    display.fillRect(BENCH_SCROLL_X, BENCH_LIST_Y, 5, h, GREY4);
    checkWebRemote();
    display.fillRect(BENCH_SCROLL_X, ty, 5, th, GREY1);
  }
}

FLASHMEM static void audio_benchmark_draw(bool full)
{
  const audio_bench_result_t& r = audio_benchmark_result();
  char line[60];
  display.setTextSize(1);
  if (full)
  {
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.setCursor(0, BENCH_TOP_Y(4));
    snprintf(line, sizeof line, "%d DEXED VOICES, %d RUNS OF %d BLOCKS, FX SENDS 50%%", 16, AUDIO_BENCH_RUNS, AUDIO_BENCH_BLOCKS);
    display.print(line);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setCursor(0, BENCH_TOP_Y(5));
    display.print(F("                  TIME     LOAD   TEENSY=100%"));
    display.setCursor(0, BENCH_TOP_Y(6));
    display.print(F("NO EFFECTS"));
    display.setCursor(0, BENCH_TOP_Y(7));
    display.print(F("REVERB + DELAYS"));
    audio_benchmark_load();
    audio_benchmark_scroll_to_own();
    audio_benchmark_draw_list();
  }
  const float ref[2] = { AUDIO_BENCH_REF_DRY_US, AUDIO_BENCH_REF_FX_US };
  for (uint8_t k = 0; k < 2; k++)
  {
    display.setCursor(18 * CHAR_width_small, BENCH_TOP_Y(6 + k));
    if (!r.valid)
      snprintf(line, sizeof line, "%-26s", audio_benchmark_running() ? "..." : "-");
    else if (ref[k] > 0 && r.time_us[k] > 0)
      snprintf(line, sizeof line, "%5d US %3d.%d %%  %5d %%", (int)(r.time_us[k] + 0.5f), (int)r.load_percent[k],
               (int)(r.load_percent[k] * 10) % 10, (int)(ref[k] / r.time_us[k] * 100.0f + 0.5f));
    else
      snprintf(line, sizeof line, "%5d US %3d.%d %%      -  ", (int)(r.time_us[k] + 0.5f), (int)r.load_percent[k],
               (int)(r.load_percent[k] * 10) % 10);
    display.setTextColor(r.valid ? COLOR_SYSTEXT : GREY1, COLOR_BACKGROUND);
    display.print(line);
  }
  // the MAX line: while it runs its progress
  display.setCursor(0, BENCH_TOP_Y(8));
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  if (audio_benchmark_running())
  {
    display.setTextColor(RED, COLOR_BACKGROUND);
    snprintf(line, sizeof line, "RUNNING %3d %%                                ", audio_benchmark_progress());
  }
  else if (r.valid)
    snprintf(line, sizeof line, "MAX: %d US / %d US PER BLOCK OF %d US        ", (int)(r.time_max_us[0] + 0.5f),
             (int)(r.time_max_us[1] + 0.5f), (int)(1000000.0f * AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE_EXACT + 0.5f));
  else
    snprintf(line, sizeof line, "%-50s", "");
  display.print(line);
  display.setCursor(0, BENCH_STATUS_Y);
  if (audio_benchmark_running())
    snprintf(line, sizeof line, "%-50s", "");
  else if (r.valid)
  {
    display.setTextColor(audio_benchmark_list_saved() ? GREEN : RED, COLOR_BACKGROUND);
    if (audio_benchmark_list_saved())
    {
      char done[52];
      snprintf(done, sizeof done, "DONE: %d DEVICES IN " AUDIO_BENCH_FILE ". ENC_R: AGAIN", audio_benchmark_file_lines());
      snprintf(line, sizeof line, "%-50s", done);
    }
    else
      snprintf(line, sizeof line, "%-50s", "DONE, NOT SAVED: " AUDIO_BENCH_FILE " NOT READABLE");
  }
  else
  {
    display.setTextColor(RED, COLOR_BACKGROUND);
    snprintf(line, sizeof line, "%-50s", seq_any_running() ? "STOP THE SEQUENCER, THEN PUSH ENC_R" : "PUSH ENC_R TO START");
  }
  display.print(line);
  if (!full && r.valid && !audio_benchmark_running())
  {
    audio_benchmark_scroll_to_own();
    audio_benchmark_draw_list();             // the new result is in the list now
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void UI_func_audio_benchmark(uint8_t param)
{
  static uint8_t last_progress = 255;
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    checkWebRemote();
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_l(back_text);
    helptext_r(F("RUN"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setTextSize(2);
    setCursor_textGrid(0, 0);
    display.print(F("AUDIO BENCHMARK"));
    LCDML.FUNC_setLoopInterval(20);
    audio_benchmark_start();                 // at once (not while the sequencer plays)
    last_progress = 255;
    audio_benchmark_draw(true);
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.pressed && !audio_benchmark_running())
      audio_benchmark_start();
    else if (e.turned && !audio_benchmark_running())   // the list (the scrollbar)
    {
      const uint8_t old = bench_scroll;
      if (e.down && bench_scroll < audio_benchmark_scroll_max()) bench_scroll++;
      else if (e.up && bench_scroll > 0) bench_scroll--;
      if (bench_scroll != old) audio_benchmark_draw_list();
    }
    const bool running = audio_benchmark_poll();
    const uint8_t progress = running ? audio_benchmark_progress() : (audio_benchmark_result().valid ? 101 : 102);
    if (progress != last_progress)
    {
      last_progress = progress;
      audio_benchmark_draw(false);
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    audio_benchmark_abort();               // (left while it runs: everything back)
    encoderDir[ENC_R].reset();
    checkWebRemote();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

FLASHMEM void UI_func_test_psram(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
#ifdef PSRAM
    ;
#else
    helptext_r(F("START"));
#endif
    helptext_l(back_text);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.setTextSize(2);
    setCursor_textGrid(1, 1);
    display.print(F("TEST PSRAM CHIP"));
    setCursor_textGrid_small(2, 4);
    display.setTextSize(1);
#ifdef PSRAM
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("PSRAM TEST NOT POSSIBLE WHILE IT IS IN USE"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 6);
    display.print(F("FLASH A GENERIC MDT VERSION OR WHEN COMPILING"));
    setCursor_textGrid_small(2, 7);
    display.print(F("FROM SOURCE, DO NOT INCLUDE PSRAM OPTION"));
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 10);
    display.print(F("FAQ AND OTHER HELP IS AVAILABLE AT:"));
    setCursor_textGrid_small(2, 12);
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("https://"));
    setCursor_textGrid_small(2, 13);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.print(F("codeberg.org/positionhigh/MicroDexed-touch/wiki"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
#else
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("TEST SHOULD RUN AROUND 52 SECONDS FOR 8 MB CHIP"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid_small(2, 5);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("PUSH ENC_R TO START"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
#endif
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.pressed)
    {
#ifndef PSRAM
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      psram_test();
#endif
    }
    // setCursor_textGrid(1, 2);
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#if defined(ESP_DISPLAY) || defined (NO_BLUETOOTH) || (!defined(OLED_DISPLAYS) && defined (MUSIKANDMORE)) || (!defined (MUSIKANDMORE) && defined( ONBOARD_BUTTON_INTERFACE)) || (defined (MUSIKANDMORE) && !defined (RA_DISPLAY) ) || defined (MDT_CIRCLE) 

FLASHMEM void UI_func_bluetooth_devices(uint8_t param)
{
  if (LCDML.FUNC_setup()) {

    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(RED, COLOR_BACKGROUND);
    setCursor_textGrid_small(0, 0);
    display.setTextSize(1);
    display.print(F("BLUETOOTH EITHER HANDLED BY ESP OR NOT SUPPORTED"));
  }
  if (LCDML.FUNC_loop()) {
    ;
  }
  if (LCDML.FUNC_close()) {

    display.fillScreen(COLOR_BACKGROUND);
  }
}

#elif (defined(OLED_DISPLAYS) && defined (RA_DISPLAY))  || !defined( ONBOARD_BUTTON_INTERFACE)  

static constexpr uint8_t BT_VISIBLE_ROWS = 8;
static constexpr uint8_t BT_ROW_Y0 = 6;   // small-font grid rows 6..13
static constexpr uint8_t BT_NAME_COLS = 42;  // reserve columns for name

static uint8_t bt_list_scroll = 0;
static uint8_t bt_selected = 0;
static bool    bt_scanned = false;

FLASHMEM void bt_list_receiver(uint8_t index, uint8_t total,
  bool is_midi, const char* name) {
  (void)total;
  if (index < bt_list_scroll) return;
  uint8_t row = index - bt_list_scroll;
  if (row >= BT_VISIBLE_ROWS) return;

  display.setTextSize(1);                 // <-- added
  uint8_t y = BT_ROW_Y0 + row;

  setCursor_textGrid_small(1, y);
  if (is_midi) display.setTextColor(GREEN, COLOR_BACKGROUND);
  else         display.setTextColor(GREY1, COLOR_BACKGROUND);

  if (index < 10)  display.print('0');
  if (index < 100) display.print((char)('0' + (index / 10) % 10));
  display.print((char)('0' + (index % 10)));
  display.print(' ');

  display.print(is_midi ? 'M' : ' ');
  display.print(' ');

  const char* nm = name ? name : "";
  uint8_t n = 0;
  const uint8_t name_cols = (BT_NAME_COLS > 2) ? (BT_NAME_COLS - 2) : 0;
  while (nm[n] != '\0' && n < name_cols) {
    display.print(nm[n]);
    n++;
  }
  while (n < name_cols) {
    display.print(' ');
    n++;
  }

  setCursor_textGrid_small(0, y);
  if (index == bt_selected) {
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F(">"));
  }
  else {
    display.setTextColor(COLOR_BACKGROUND, COLOR_BACKGROUND);
    display.print(F(" "));
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void bt_draw_marker(uint8_t index, bool selected) {
  if (index < bt_list_scroll) return;
  uint8_t row = index - bt_list_scroll;
  if (row >= BT_VISIBLE_ROWS) return;
  display.setTextSize(1);                 // <-- added
  setCursor_textGrid_small(0, BT_ROW_Y0 + row);
  if (selected) {
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F(">"));
  }
  else {
    display.setTextColor(COLOR_BACKGROUND, COLOR_BACKGROUND);
    display.print(F(" "));
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void bt_clear_window(void) {
  checkWebRemote();
  display.fillRect(0, BT_ROW_Y0 * 10,
    DISPLAY_WIDTH, BT_VISIBLE_ROWS * 10, COLOR_BACKGROUND);
  display.console = false;
}

FLASHMEM void bt_request_window(void) {
  bt_clear_window();
  xiao_midi_request_list(bt_list_scroll, BT_VISIBLE_ROWS);
}

FLASHMEM void bt_refresh_status_header(void) {
  setCursor_textGrid_small(0, 2);
  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  for (uint8_t i = 0; i < 53; i++) display.print(" ");
  setCursor_textGrid_small(0, 2);

  if (!bt_enabled) {
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("BT DISABLED "));
  }
  else if (bt_connected) {
    display.setTextColor(GREEN, COLOR_BACKGROUND);
    display.print(F("CONNECTED: "));
    display.print(bt_connected_name);
  }
  else if (bt_scanning) {
    display.setTextColor(DX_DARKCYAN, COLOR_BACKGROUND);
    display.print(F("SCANNING..."));
  }
  else {
    display.setTextColor(GREY1, COLOR_BACKGROUND);
    display.print(F("NOT CONNECTED"));
  }
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}

FLASHMEM void bt_draw_touch_buttons(void) {
  TouchButton::drawButton(GRID.X[0], GRID.Y[5], PSTR("BACK"), "", TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[1], GRID.Y[5], PSTR("SCAN"), PSTR("NOW"), TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[2], GRID.Y[5], PSTR("STOP"), PSTR("SCAN"), TouchButton::BUTTON_NORMAL);
  TouchButton::drawButton(GRID.X[4], GRID.Y[5], PSTR("CONNECT"), PSTR("DEVICE"), TouchButton::BUTTON_ACTIVE);

  if (bt_enabled) {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("BT"), PSTR("ON"), TouchButton::BUTTON_HIGHLIGHTED);
  }
  else {
    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("BT"), PSTR("OFF"), TouchButton::BUTTON_RED);
  }
}

// Row selection via touch anywhere inside the list strip.
FLASHMEM void bt_handle_touch_select(void) {
  if (numTouchPoints == 0) return;

  if (ts.p.y < BT_ROW_Y0 * 10)                       return;
  if (ts.p.y >= (BT_ROW_Y0 + BT_VISIBLE_ROWS) * 10)  return;
  if (ts.p.x >= DISPLAY_WIDTH - 4)                    return;

  uint8_t row = (ts.p.y - (BT_ROW_Y0 * 10)) / 10;
  uint8_t idx = bt_list_scroll + row;
  if (idx >= bt_device_count) return;

  if (idx != bt_selected) {
    bt_draw_marker(bt_selected, false);
    bt_selected = idx;
    bt_draw_marker(bt_selected, true);
  }
}

FLASHMEM void handle_touchscreen_bluetooth(void)
{
  // ---- Header refresh: only when the visible state changed --------
  static uint8_t last_status_gen = 0;
  if (bt_status_generation != last_status_gen) {
    last_status_gen = bt_status_generation;
    bt_refresh_status_header();
    bt_draw_touch_buttons();
  }

  // ---- List refresh: when the list contents changed ---------------
  static uint8_t last_list_gen = 0;
  if (bt_list_generation != last_list_gen) {
    last_list_gen = bt_list_generation;
    if (bt_enabled) bt_request_window();
  }

  // ---- Row selection ---------------------------------------------
  bt_handle_touch_select();

  // ---- Touch buttons ---------------------------------------------
  if (TouchButton::isPressed(GRID.X[0], GRID.Y[5])) {
    LCDML.BT_quit();
    return;
  }
  if (TouchButton::isPressed(GRID.X[1], GRID.Y[5])) {
    if (bt_enabled) xiao_midi_start_scan();
    return;
  }
  if (TouchButton::isPressed(GRID.X[2], GRID.Y[5])) {
    if (bt_enabled) xiao_midi_stop_scan();
    return;
  }
  if (TouchButton::isPressed(GRID.X[4], GRID.Y[5])) {
    if (bt_enabled && bt_device_count > 0) xiao_midi_connect_index(bt_selected);
    return;
  }
  if (TouchButton::isPressed(GRID.X[5], GRID.Y[5])) {
    configuration.sys.bluetooth_enabled = !configuration.sys.bluetooth_enabled;
    xiao_midi_set_enabled(configuration.sys.bluetooth_enabled);

    if (configuration.sys.bluetooth_enabled) {
      xiao_midi_set_list_callback(&bt_list_receiver);
      bt_list_scroll = 0;
      bt_selected = 0;
      bt_clear_window();
      xiao_midi_request_status();
      bt_request_window();
    }
    else {
      bt_list_scroll = 0;
      bt_selected = 0;
      bt_clear_window();
    }

    bt_draw_touch_buttons();
    bt_refresh_status_header();
    return;
  }
}

FLASHMEM void UI_func_bluetooth_devices(uint8_t param)
{
  if (LCDML.FUNC_setup()) {
    registerTouchHandler(handle_touchscreen_bluetooth);
    encoderDir[ENC_R].reset();
    encoderDir[ENC_L].reset();

    bt_list_scroll = 0;
    bt_selected = 0;
    bt_scanned = false;

    if (configuration.sys.bluetooth_enabled && !bt_enabled) {
      xiao_midi_set_enabled(true);
    }

    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(RED, COLOR_BACKGROUND);
    setCursor_textGrid_small(0, 0);
    display.print(F("BLUETOOTH DEVICES"));

    display.setTextSize(1);
    setCursor_textGrid_small(0, 4);
    display.setTextColor(GREY2, COLOR_BACKGROUND);
    display.print(F("IDX M NAME"));

    bt_draw_touch_buttons();
    bt_refresh_status_header();

    xiao_midi_set_list_callback(&bt_list_receiver);
    xiao_midi_request_status();
    if (bt_enabled) {
      bt_request_window();
    }
  }

  if (LCDML.FUNC_loop()) {
    // Encoder navigation only. All touch / async redraw lives in the
    // registered touch handler above.
    const EncoderEvents eR = getEncoderEvents(ENC_R);
    const EncoderEvents eL = getEncoderEvents(ENC_L);

    if (eR.turned && bt_enabled && bt_device_count > 0) {
      uint8_t prev = bt_selected;

      if (eR.down) {
        if (bt_selected + 1 < bt_device_count) bt_selected++;
      }
      else {
        if (bt_selected > 0) bt_selected--;
      }

      if (bt_selected != prev) {
        if (bt_selected < bt_list_scroll) {
          bt_list_scroll = bt_selected;
          bt_request_window();
        }
        else if (bt_selected >= bt_list_scroll + BT_VISIBLE_ROWS) {
          bt_list_scroll = bt_selected - BT_VISIBLE_ROWS + 1;
          bt_request_window();
        }
        else {
          bt_draw_marker(prev, false);
          bt_draw_marker(bt_selected, true);
        }
      }
    }

    if (eL.turned && bt_enabled && bt_device_count > BT_VISIBLE_ROWS) {
      int16_t new_scroll = (int16_t)bt_list_scroll + eL.dir;
      int16_t max_scroll = (int16_t)bt_device_count - BT_VISIBLE_ROWS;
      if (max_scroll < 0) max_scroll = 0;
      if (new_scroll < 0) new_scroll = 0;
      if (new_scroll > max_scroll) new_scroll = max_scroll;

      if ((uint8_t)new_scroll != bt_list_scroll) {
        bt_list_scroll = (uint8_t)new_scroll;
        if (bt_selected < bt_list_scroll)
          bt_selected = bt_list_scroll;
        else if (bt_selected >= bt_list_scroll + BT_VISIBLE_ROWS)
          bt_selected = bt_list_scroll + BT_VISIBLE_ROWS - 1;
        bt_request_window();
      }
    }
  }

  if (LCDML.FUNC_close()) {
    unregisterTouchHandler();
    xiao_midi_set_list_callback(nullptr);
    encoderDir[ENC_R].reset();
    encoderDir[ENC_L].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#endif

#if defined RA_DISPLAY
extern bool ra_panel_initialised;
#endif

FLASHMEM void sub_touchscreen_test_page_init()
{
#if defined RA_DISPLAY
  display.fillRect(0, 0, 400, 240, COLOR_BACKGROUND);
  ra_panel_initialised = false;
#else
  display.fillScreen(COLOR_BACKGROUND);
#endif

  encoderDir[ENC_R].reset();
  helptext_r(F("CLEAR"));
  helptext_l(back_text);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setTextSize(2);
  setCursor_textGrid(1, 1);
  display.print(F("TEST TOUCHSCREEN"));
  setCursor_textGrid_small(2, 4);
  display.setTextSize(1);
  display.setTextColor(GREY1, COLOR_BACKGROUND);
  display.print(F("TEST TOUCH INPUT ON THE SCREEN"));
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 5);
  display.setTextColor(RED, COLOR_BACKGROUND);
  display.print(F("PUSH ENC_R TO CLEAR SCREEN"));
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  draw_button_on_grid(42, 1, PSTR("CLEAR"), PSTR("SCRN"), 0);
};

#if defined RA_DISPLAY
extern bool ra_panel_initialised;
#endif

FLASHMEM void UI_func_test_touchscreen(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    registerTouchHandler(handle_touchscreen_test_touchscreen);
    sub_touchscreen_test_page_init();
  }
  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    if (LCDML.BT_checkEnter())
    {
      sub_touchscreen_test_page_init();
    }
  }
  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    unregisterTouchHandler();
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

#if defined RA_DISPLAY
    display.fillRect(0, 0, 400, 240, COLOR_BACKGROUND);
    ra_panel_initialised = false;
#else
    display.fillScreen(COLOR_BACKGROUND);
#endif

  }
}





FLASHMEM void draw_favorite_icon(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id)
{
  p = constrain(p, 0, DEXED_POOLS - 1);
  b = constrain(b, 0, MAX_BANKS - 1);
  v = constrain(v, 0, MAX_VOICES - 1);
  char tmp[CONFIG_FILENAME_LEN];
  checkWebRemote();
  if (sd_card_internal > 0) {
    display.setTextSize(1);
    sprintf(tmp, PSTR("/%s/%d/%s/%d/%d.fav"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b, v);
    if (SD.exists(tmp)) { // is Favorite
      display.fillRect(4 * CHAR_width + 18, 5, 9, 9, GREEN);
      display.setCursor(4 * CHAR_width + 20, 6);
      display.setTextColor(COLOR_BACKGROUND, GREEN);
      display.print(F("F"));
      if (ts.fav_buttton_state != 2) {
        TouchButton::drawButton(GRID.X[4], GRID.Y[0], PSTR("REMOVE"), PSTR("FAV"), TouchButton::BUTTON_RED);
        ts.fav_buttton_state = 2;
      }
    }
    else {
      // it is not a favorite
      display.fillRect(4 * CHAR_width + 18, 5, 9, 9, GREY2);
      display.setCursor(4 * CHAR_width + 20, 6);
      display.setTextColor(COLOR_BACKGROUND, GREY2);
      display.print(F("F"));
      if (ts.fav_buttton_state != 1) {
        TouchButton::drawButton(GRID.X[4], GRID.Y[0], PSTR("SET AS"), PSTR("FAV"), TouchButton::BUTTON_ACTIVE);
        ts.fav_buttton_state = 1;
      }
    }
  }
}

FLASHMEM bool quick_check_favorites_in_bank(uint8_t p, uint8_t b, uint8_t instance_id)
{
  p = constrain(p, 0, DEXED_POOLS - 1);
  b = constrain(b, 0, MAX_BANKS - 1);
  char tmp[CONFIG_FILENAME_LEN];

  if (sd_card_internal > 0)
  {
    snprintf_P(tmp, sizeof(tmp), PSTR("/%s/%d/%s/%d"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b);
#ifdef DEBUG
    LOG.print(F("check if there is a Favorite in Bank: "));
    LOG.print(tmp);
    LOG.println();
#endif
    if (SD.exists(tmp))
    { // this bank HAS at least 1 favorite(s)
#ifdef DEBUG
      LOG.println(F("quickcheck found a FAV in bank!"));
#endif
      return (true);
    }
    else
    { // no favorites in bank stored
      return (false);
#ifdef DEBUG
      LOG.println(F(" - It is no Favorite in current Bank."));
#endif
    }
  }
  else
    return false;
}

FLASHMEM void save_favorite(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id)
{
#ifdef DEBUG
  LOG.println(F("Starting saving Favorite."));
#endif
  p = constrain(p, 0, DEXED_POOLS - 1);
  b = constrain(b, 0, MAX_BANKS - 1);
  v = constrain(v, 0, MAX_VOICES - 1);
  char tmp[CONFIG_FILENAME_LEN];
  char tmpfolder[CONFIG_FILENAME_LEN];
  File myFav;
  uint8_t i = 0, countfavs = 0;
  if (sd_card_internal > 0)
  {
    snprintf_P(tmp, sizeof(tmp), PSTR("/%s/%d/%s/%d/%d.fav"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b, v);
    snprintf_P(tmpfolder, sizeof(tmpfolder), PSTR("/%s/%d/%s/%d"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b);
#ifdef DEBUG
    LOG.println(F("Save Favorite to SD card..."));
    LOG.println(tmp);
#endif
    if (!SD.exists(tmp))
    { // create Favorite Semaphore
      if (!SD.exists(tmpfolder))
      {
        SD.mkdir(tmpfolder);
      }
      myFav = SD.open(tmp, FILE_WRITE);
      myFav.close();
#ifdef DEBUG
      LOG.println(F("Favorite saved..."));
#endif
      // fav symbol
      draw_favorite_icon(p, b, v, instance_id);

#ifdef DEBUG
      LOG.println(F("Added to Favorites..."));
#endif
    }
    else
    { // delete the file, is no longer a favorite
      SD.remove(tmp);
      draw_favorite_icon(p, b, v, instance_id);
#ifdef DEBUG
      LOG.println(F("Removed from Favorites..."));
#endif
      for (i = 0; i < 32; i++)
      { // if no other favs exist in current bank, remove folder
        snprintf_P(tmp, sizeof(tmp), PSTR("/%s/%d/%s/%d/%d.fav"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b, i);
        if (SD.exists(tmp))
          countfavs++;
      }
      if (countfavs == 0)
      {
        snprintf_P(tmp, sizeof(tmp), PSTR("/%s/%d/%s/%d"), DEXED_CONFIG_PATH, p, FAV_CONFIG_PATH, b);
        SD.rmdir(tmp);
#ifdef DEBUG
        LOG.println(F("Fav count in bank:"));
        LOG.print(countfavs);
        LOG.println(F("Removed folder since no voice in bank flagged as favorite any more"));
#endif
      }

      ////remove fav symbol
      draw_favorite_icon(p, b, v, instance_id);

#ifdef DEBUG
      LOG.println(F("Removed from Favorites..."));
#endif
    }
  }
}

FLASHMEM char* basename(const char* filename)
{
  const char* p = strrchr(filename, '/');
  return (char*)(p ? p + 1 : filename);
}

#if defined COMPILE_FOR_PSRAM
FLASHMEM void fill_msz(char filename[], const uint8_t preset_number, const uint8_t zone_number, const uint8_t psram_entry)
{
  // fill the multisample zone information
  strcpy(msz[preset_number][zone_number].filename, basename(filename));

  if (psram_entry >= 0) {
    msz[preset_number][zone_number].psram_entry_number = psram_entry;
  }

  // Search root note from filename
  char root_note[4];
  memset(root_note, 0, sizeof(root_note));

  MatchState ms;
  ms.Target(filename);

  char result = ms.Match(PSTR("[-_ ][A-G]#?[0-9]"));
  if (result > 0)
  {
    memcpy(root_note, filename + ms.MatchStart + 1, ms.MatchLength - 1);
#ifdef DEBUG
    LOG.print(F("Found match at: "));
    LOG.println(ms.MatchStart + 1);
    LOG.print(F("Match length: "));
    LOG.println(ms.MatchLength - 1);
    LOG.print(F("Match root note: "));
    LOG.println(root_note);
#endif

    // get midi note from the root note string
    uint8_t offset = 0;
    switch (root_note[0])
    {
    case 'A':
      offset = 9;
      break;
    case 'B':
      offset = 11;
      break;
    case 'C':
      offset = 0;
      break;
    case 'D':
      offset = 2;
      break;
    case 'E':
      offset = 4;
      break;
    case 'F':
      offset = 5;
      break;
    case 'G':
      offset = 7;
      break;
    }

    if (root_note[ms.MatchLength - 2 - 1] == '#')
    {
      offset++;
    }
    uint8_t midi_root = (root_note[ms.MatchLength - 1 - 1] - '0' + 1) * 12 + offset;
#ifdef DEBUG
    LOG.printf("root note found: %s\n", root_note);
    LOG.printf("midi root note found: %d\n", midi_root);
#endif
    msz[preset_number][zone_number].rootnote = midi_root;

    // recalculate low and high notes for all zones
    calc_low_high(preset_number);
  }
  else
  {
#ifdef DEBUG
    LOG.println("No match.");
#endif
  }

#ifdef DEBUG
  LOG.print(F("MSZ preset #"));
  LOG.print(preset_number);
  LOG.print(F(" - zone #"));
  LOG.print(zone_number);
  LOG.print(F(": "));
  LOG.print(msz[preset_number][zone_number].filename);
  LOG.print(F(" root: "));
  LOG.println(msz[preset_number][zone_number].rootnote);
#endif
}
#endif

/*************************************************************************
  RLE_Uncompress() - Uncompress a block of data using an RLE decoder.
   in      - Input (compressed) buffer.
   out     - Output (uncompressed) buffer. This buffer must be large
             enough to hold the uncompressed data.
   insize  - Number of input bytes.
*************************************************************************/

FLASHMEM void RLE_Uncompress(const unsigned char* in, unsigned char* out,
  unsigned int insize)
{
  unsigned char marker, symbol;
  unsigned int i, inpos, outpos, count;

  /* Do we have anything to uncompress? */
  if (insize < 1)
  {
    return;
  }
  /* Get marker symbol from input stream */
  inpos = 0;
  marker = in[inpos++];

  /* Main decompression loop */
  outpos = 0;
  do
  {
    symbol = in[inpos++];
    if (symbol == marker)
    {
      /* We had a marker byte */
      count = in[inpos++];
      if (count <= 2)
      {
        /* Counts 0, 1 and 2 are used for marker byte repetition
           only */
        for (i = 0; i <= count; ++i)
        {
          out[outpos++] = marker;
        }
      }
      else
      {
        if (count & 0x80)
        {
          count = ((count & 0x7f) << 8) + in[inpos++];
        }
        symbol = in[inpos++];
        for (i = 0; i <= count; ++i)
        {
          out[outpos++] = symbol;
        }
      }
    }
    else
    {
      /* No marker, plain copy */
      out[outpos++] = symbol;
    }
  }

  while (inpos < insize);
}

FLASHMEM void splash_draw_header()
{
  display.setCursor(57, 7);
  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.print(F("m   i   c   r   o"));
  display.fillRect(3, 25, DISPLAY_WIDTH - 7, 2, GREY2);
  display.setTextSize(1);
}
FLASHMEM void splash_draw_D()
{
  checkWebRemote();

  display.fillRect(3, 34, 89, 2, COLOR_PITCHSMP);
  display.fillRect(3, 39, 97, 2, COLOR_PITCHSMP);
  display.fillRect(3, 44, 102, 2, COLOR_PITCHSMP);
  display.fillRect(3, 49, 25, 2, COLOR_PITCHSMP);
  display.fillRect(83, 49, 27, 2, COLOR_PITCHSMP);
  display.fillRect(3, 54, 25, 2, COLOR_PITCHSMP);
  display.fillRect(87, 54, 26, 2, COLOR_PITCHSMP);
  display.fillRect(3, 59, 25, 2, COLOR_PITCHSMP);
  display.fillRect(90, 59, 25, 2, COLOR_PITCHSMP);
  display.fillRect(3, 64, 25, 2, COLOR_PITCHSMP);
  display.fillRect(92, 64, 25, 2, COLOR_PITCHSMP);
  display.fillRect(3, 69, 25, 2, COLOR_PITCHSMP);
  display.fillRect(94, 69, 25, 2, COLOR_PITCHSMP);
  display.fillRect(3, 74, 25, 2, COLOR_PITCHSMP);
  display.fillRect(95, 74, 24, 2, COLOR_PITCHSMP);
  display.fillRect(3, 79, 25, 2, COLOR_PITCHSMP);
  display.fillRect(94, 79, 25, 2, COLOR_PITCHSMP);
  display.fillRect(3, 84, 25, 2, COLOR_PITCHSMP);
  display.fillRect(92, 84, 25, 2, COLOR_PITCHSMP);
  display.fillRect(3, 89, 25, 2, COLOR_PITCHSMP);
  display.fillRect(90, 89, 25, 2, COLOR_PITCHSMP);
  display.fillRect(3, 94, 25, 2, COLOR_PITCHSMP);
  display.fillRect(87, 94, 26, 2, COLOR_PITCHSMP);
  display.fillRect(3, 99, 25, 2, COLOR_PITCHSMP);
  display.fillRect(83, 99, 27, 2, COLOR_PITCHSMP);
  display.fillRect(3, 104, 102, 2, COLOR_PITCHSMP);
  display.fillRect(3, 109, 97, 2, COLOR_PITCHSMP);
  display.fillRect(3, 114, 89, 2, COLOR_PITCHSMP);
  if (remote_active)
    display.console = false;
}

FLASHMEM void splash_draw_X(uint8_t c)
{
  uint16_t colors[2] = { COLOR_PITCHSMP, COLOR_SYSTEXT };

  checkWebRemote();
  display.fillRect(107, 34, 27, 2, colors[c]);
  display.fillRect(186, 34, 27, 2, colors[c]);
  display.fillRect(112, 39, 27, 2, colors[c]);
  display.fillRect(181, 39, 27, 2, colors[c]);
  display.fillRect(117, 44, 27, 2, colors[c]);
  display.fillRect(176, 44, 27, 2, colors[c]);
  display.fillRect(122, 49, 27, 2, colors[c]);
  display.fillRect(172, 49, 27, 2, colors[c]);
  display.fillRect(127, 54, 27, 2, colors[c]);
  display.fillRect(167, 54, 27, 2, colors[c]);
  display.fillRect(132, 59, 27, 2, colors[c]);
  display.fillRect(162, 59, 27, 2, colors[c]);
  display.fillRect(137, 64, 46, 2, colors[c]);
  display.fillRect(142, 69, 36, 2, colors[c]);
  display.fillRect(147, 74, 26, 2, colors[c]);
  display.fillRect(142, 79, 36, 2, colors[c]);
  display.fillRect(137, 84, 46, 2, colors[c]);
  display.fillRect(132, 89, 27, 2, colors[c]);
  display.fillRect(162, 89, 28, 2, colors[c]);
  display.fillRect(127, 94, 27, 2, colors[c]);
  display.fillRect(167, 94, 28, 2, colors[c]);
  display.fillRect(122, 99, 27, 2, colors[c]);
  display.fillRect(172, 99, 27, 2, colors[c]);
  display.fillRect(117, 104, 27, 2, colors[c]);
  display.fillRect(176, 104, 27, 2, colors[c]);
  display.fillRect(112, 109, 27, 2, colors[c]);
  display.fillRect(181, 109, 28, 2, colors[c]);
  display.fillRect(107, 114, 27, 2, colors[c]);
  display.fillRect(186, 114, 27, 2, colors[c]);
  if (remote_active)
    display.console = false;
}

FLASHMEM void splash_draw_reverseD()
{
  checkWebRemote();
  display.fillRect(227, 34, 89, 2, COLOR_PITCHSMP);
  display.fillRect(220, 39, 96, 2, COLOR_PITCHSMP);
  display.fillRect(214, 44, 102, 2, COLOR_PITCHSMP);
  display.fillRect(291, 49, 25, 2, COLOR_PITCHSMP);
  display.fillRect(210, 49, 27, 2, COLOR_PITCHSMP);
  display.fillRect(291, 54, 25, 2, COLOR_PITCHSMP);
  display.fillRect(207, 54, 26, 2, COLOR_PITCHSMP);
  display.fillRect(291, 59, 25, 2, COLOR_PITCHSMP);
  display.fillRect(204, 59, 25, 2, COLOR_PITCHSMP);
  display.fillRect(291, 64, 25, 2, COLOR_PITCHSMP);
  display.fillRect(202, 64, 25, 2, COLOR_PITCHSMP);
  display.fillRect(291, 69, 25, 2, COLOR_PITCHSMP);
  display.fillRect(200, 69, 25, 2, COLOR_PITCHSMP);
  display.fillRect(291, 74, 25, 2, COLOR_PITCHSMP);
  display.fillRect(199, 74, 24, 2, COLOR_PITCHSMP);
  display.fillRect(291, 79, 25, 2, COLOR_PITCHSMP);
  display.fillRect(200, 79, 25, 2, COLOR_PITCHSMP);
  display.fillRect(291, 84, 25, 2, COLOR_PITCHSMP);
  display.fillRect(202, 84, 25, 2, COLOR_PITCHSMP);
  display.fillRect(291, 89, 25, 2, COLOR_PITCHSMP);
  display.fillRect(204, 89, 25, 2, COLOR_PITCHSMP);
  display.fillRect(291, 94, 25, 2, COLOR_PITCHSMP);
  display.fillRect(207, 94, 26, 2, COLOR_PITCHSMP);
  display.fillRect(291, 99, 25, 2, COLOR_PITCHSMP);
  display.fillRect(210, 99, 27, 2, COLOR_PITCHSMP);
  display.fillRect(214, 104, 102, 2, COLOR_PITCHSMP);
  display.fillRect(220, 109, 96, 2, COLOR_PITCHSMP);
  display.fillRect(227, 114, 89, 2, COLOR_PITCHSMP);
  if (remote_active)
    display.console = false;
}

FLASHMEM void splash_screen1()
{ // orig, first mdt logo
  splash_draw_header();
  splash_draw_D();
  splash_draw_reverseD();
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  display.setTextSize(1);
  display.setCursor(0, 124);
  display.print(F("(c) 2018-2021 H.WIRTZ"));
  display.setCursor(0, 133);
  display.print(F("(c) 2021-2023 H.WIRTZ, M.KOSLOWSKI, D.PERBAL"));
  display.setCursor(0, 142);
  display.print(F("(c) 2024-2026 H.WIRTZ, M.KOSLOWSKI, D.PERBAL, D.WEBER"));
}


// FLASHMEM void draw_logo2(uint8_t yoffset, uint8_t progress)
// {
//   if (progress > 10) { // progress 0-10
//     return;
//   }
//   const uint8_t incrementY = 11 - progress;

//   unsigned char splash[23360]; // 73 x 320
//   RLE_Uncompress(splash_image, splash, sizeof(splash_image));
//   uint16_t c;
//   uint16_t color;

//   if (remote_active) {
//     checkWebRemote();
//   }

//   for (uint8_t y = incrementY; y < 73; y += incrementY) {
//     for (uint16_t x = 0; x < DISPLAY_WIDTH; x++) {
//       const uint8_t data = splash[x + y * DISPLAY_WIDTH];
//       if (data != 0) {
//         if (data > 130 || y < 26 || (x < 163 && y < 46) || x > 241 || x < 80 || (x > 189 && y > 64)) {
//           color = RGB24toRGB565(data, data, data);
//         }
//         else {
//           color = RGB24toRGB565(0, data * 1.4, data * 1.8); // cyan
//         }
//         for (uint16_t s = 3; s < 200; s++) {
//           if (data == splash[(x + s) + y * DISPLAY_WIDTH] && x + s < DISPLAY_WIDTH) {
//             c++;
//           }
//           else {
//             break;
//           }
//         }
//         if (color > 0) {
//           if (c > 0) {
//             display.fillRect(x, y + yoffset, c + 1, 1, color);
//             x = x + c;
//           }
//           else {
//             display.drawPixel(x, y + yoffset, color);
//           }
//         }
//       }
//       c = 0;
//       if (y < 26 && x > 132) {
//         break;
//       }
//     }
//   }
//   if (remote_active) {
//     display.console = false;
//   }
// }

FLASHMEM void draw_logo2(uint8_t yoffset, uint8_t progress)
{
  if (progress > 10) return;
  const uint8_t incrementY = 11 - progress;

  // Decompress splash (73x320, 1 byte per pixel)
#if defined (MDT_CIRCLE) 
  unsigned char splash[23360];
#elif defined(COMPILE_FOR_PSRAM)
  static EXTMEM unsigned char splash[23360];   // the PSRAM: only used while booting, the RAM2 is short
#else
  static DMAMEM unsigned char splash[23360];   // ← lives in RAM2, not stack
#endif

  RLE_Uncompress(splash_image, splash, sizeof(splash_image));

  checkWebRemote();

  for (uint8_t y = incrementY; y < 73; y += incrementY)
  {
    uint16_t x = 0;
    while (x < 320)
    {
      uint8_t data = splash[x + y * 320];
      if (data != 0)
      {
        // Determine color (identical to original logic)
        uint16_t color;
        if (data > 130 || y < 26 || (x < 163 && y < 46) ||
          x > 241 || x < 80 || (x > 189 && y > 64))
        {
          color = RGB24toRGB565(data, data, data);       // grayscale
        }
        else
        {
          color = RGB24toRGB565(0, (uint8_t)(data * 1.4f),
            (uint8_t)(data * 1.8f)); // cyan
        }
        if (color != 0)
        {
          // Correct run detection: count all consecutive identical pixels
          uint16_t run = 1;
          while (x + run < 320 && splash[x + run + y * 320] == data)
            run++;

          // Draw the entire run with a single fillRect

          display.fillRect(x, y + yoffset, run, 1, color);

#if defined ESP_DISPLAY
          delayMicroseconds(1);
#endif

          x += run;       // skip the whole run
          continue;       // avoid double increment
        }
      }
      x++;
      // Original early exit for top rows
      if (y < 26 && x > 132) break;
    }
  }
  if (remote_active) display.console = false;
}

FLASHMEM void splash_screen2()
{  // modern mdt logo
  display.setTextColor(COLOR_SYSTEXT);
  display.setTextSize(1);
  display.setCursor(1, 90);
  display.print(F("(c) 2018-2021 H.WIRTZ"));
  display.setCursor(1, 100);
  display.print(F("(c) 2021-2023 H.WIRTZ, M.KOSLOWSKI, D.PERBAL"));
  display.setCursor(1, 110);
  display.print(F("(c) 2024-2026 H.WIRTZ, M.KOSLOWSKI, D.PERBAL, D.WEBER"));
  display.setCursor(1 + CHAR_width_small * 4, 128);
  display.setTextColor(GREY2);
  display.print(F("https://codeberg.org/positionhigh/"));
}

int UI_FM_offset_x = 0;
int UI_FM_offset_y = 0;
#define LINE_SZ 2

FLASHMEM void displayOp(char id, int _gridX, int _gridY, char link, char fb)
{
  //  bool opOn = opStatus[6-id] == '1';
  bool opOn = true;
  int x = _gridX * 24;
  x += 3 + UI_FM_offset_x;
  int y = _gridY * 21;
  y += 5 + UI_FM_offset_y;

  // Draw OP
  checkWebRemote();
  display.fillRect(x, y, 13, 11, _gridY == 3 ? MIDDLEGREEN : DX_DARKCYAN);
  display.setTextSize(1);
  if (opOn)
  {
    display.setTextColor(COLOR_SYSTEXT, _gridY == 3 ? MIDDLEGREEN : DX_DARKCYAN);
  }
  else
  {
    display.setTextColor(RED, GREY4);
  }
  display.setCursor(x + 4, y + 2);
  display.print(id + 0);

  // Draw lines
  const uint16_t color = opOn ? GREY2 : RED;

  checkWebRemote();
  switch (link)
  {
  case 0: // LINE DOWN
    display.fillRect(x + 6, y + 11, LINE_SZ, 10, color);
    break;
  case 1: // ARROW TO RIGHT
    display.fillRect(x + 6, y + 11, LINE_SZ, 6, color);
    display.fillRect(x + 6, y + 15, 25, LINE_SZ, color);
    break;
  case 2: // ARROW TO RIGHT JOIN
    display.fillRect(x + 6, y + 11, LINE_SZ, 6, color);
    break;
  case 3: // ARROW TO RIGHT AND DOWN
    display.fillRect(x + 6, y + 11, LINE_SZ, 10, color);
    display.fillRect(x + 6, y + 16, 25, LINE_SZ, color);
    display.fillRect(x + 31, y + 16, LINE_SZ, 5, color);
    break;
  case 4: // ARROW TO RIGHT+LEFT AND DOWN
    display.fillRect(x + 6, y + 11, LINE_SZ, 10, color);
    display.fillRect(x + 6, y + 16, 25, LINE_SZ, color);
    display.fillRect(x + 30, y + 16, LINE_SZ, 5, color);
    display.fillRect(x - 17, y + 16, 25, LINE_SZ, color);
    display.fillRect(x - 18, y + 16, LINE_SZ, 5, color);
    break;
  case 6:
    display.fillRect(x + 6, y + 11, LINE_SZ, 6, color);
    display.fillRect(x + 6, y + 15, 50, LINE_SZ, color);
    break;
  case 7: // ARROW TO LEFT
    display.fillRect(x + 6, y + 11, LINE_SZ, 6, color);
    display.fillRect(x - 17, y + 15, 25, LINE_SZ, color);
    break;
  case 8: // ARROW TO LEFT JOIN
    display.fillRect(x + 6, y + 11, LINE_SZ, 6, color);
    break;
  }


  switch (fb)
  {
  case 0:
    break;
  case 1: // single OP feedback
    display.fillRect(x + 6, y - 4, LINE_SZ, 4, color);
    display.fillRect(x + 6, y - 4, 10, LINE_SZ, color);
    display.fillRect(x + 15, y - 4, LINE_SZ, 19, color);
    display.fillRect(x + 6, y + 13, 10, LINE_SZ, color);
    break;
  case 2: // ALGO 4: 3 OPs feedback
    display.fillRect(x + 6, y - 4, LINE_SZ, 5, color);
    display.fillRect(x + 6, y - 4, 10, LINE_SZ, color);
    display.fillRect(x + 15, y - 4, LINE_SZ, 62, color);
    display.fillRect(x + 6, y + 56, 10, LINE_SZ, color);
    break;
  case 3: // ALGO 6: 2 OPs feedback
    display.fillRect(x + 6, y - 4, LINE_SZ, 5, color);
    display.fillRect(x + 6, y - 4, 10, LINE_SZ, color);
    display.fillRect(x + 15, y - 4, LINE_SZ, 45, color);
    display.fillRect(x + 6, y + 36, 10, LINE_SZ, color);
    break;
  case 4: // single OP feedback to the left
    display.fillRect(x + 6, y - 4, LINE_SZ, 4, color);
    display.fillRect(x - 4, y - 4, 10, LINE_SZ, color);
    display.fillRect(x - 4, y - 4, LINE_SZ, 19, color);
    display.fillRect(x - 4, y + 13, 10, LINE_SZ, color);
    break;
  }
}

FLASHMEM void UI_draw_FM_algorithm(uint8_t algo, uint8_t x, uint8_t y)
{
  UI_FM_offset_x = x;
  UI_FM_offset_y = y;

  checkWebRemote();
  display.fillRect(x + 75, y, 50, 22, COLOR_BACKGROUND);
  display.fillRect(x, y + 22, 150, 70, COLOR_BACKGROUND);

  setCursor_textGrid_small(27, 9);
  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  print_formatted_number(algo + 1, 2);

  switch (algo)
  {
  case 0:
    displayOp(6, 3, 0, 0, 1);
    displayOp(5, 3, 1, 0, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 1:
    displayOp(6, 3, 0, 0, 0);
    displayOp(5, 3, 1, 0, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 1);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 2:
    displayOp(6, 3, 1, 0, 1);
    displayOp(5, 3, 2, 0, 0);
    displayOp(4, 3, 3, 2, 0);
    displayOp(3, 2, 1, 0, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 3:
    displayOp(6, 3, 1, 0, 2);
    displayOp(5, 3, 2, 0, 0);
    displayOp(4, 3, 3, 2, 0);
    displayOp(3, 2, 1, 0, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 4:
    displayOp(6, 4, 2, 0, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 1, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 5:
    displayOp(6, 4, 2, 0, 3);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 1, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 6:
    displayOp(6, 4, 1, 0, 1);
    displayOp(5, 4, 2, 7, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 7:
    displayOp(6, 4, 1, 0, 0);
    displayOp(5, 4, 2, 7, 0);
    displayOp(4, 3, 2, 0, 4);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 8:
    displayOp(6, 4, 1, 0, 0);
    displayOp(5, 4, 2, 7, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 1);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 9:
    displayOp(6, 2, 2, 0, 0);
    displayOp(5, 1, 2, 1, 0);
    displayOp(4, 2, 3, 1, 0);
    displayOp(3, 3, 1, 0, 1);
    displayOp(2, 3, 2, 0, 0);
    displayOp(1, 3, 3, 2, 0);
    break;
  case 10:
    displayOp(6, 2, 2, 0, 1);
    displayOp(5, 1, 2, 1, 0);
    displayOp(4, 2, 3, 1, 0);
    displayOp(3, 3, 1, 0, 0);
    displayOp(2, 3, 2, 0, 0);
    displayOp(1, 3, 3, 2, 0);
    break;
  case 11:
    displayOp(6, 3, 2, 7, 0);
    displayOp(5, 2, 2, 0, 0);
    displayOp(4, 1, 2, 1, 0);
    displayOp(3, 2, 3, 6, 0);
    displayOp(2, 4, 2, 0, 1);
    displayOp(1, 4, 3, 2, 0);
    break;
  case 12:
    displayOp(6, 3, 2, 7, 1);
    displayOp(5, 2, 2, 0, 0);
    displayOp(4, 1, 2, 1, 0);
    displayOp(3, 2, 3, 6, 0);
    displayOp(2, 4, 2, 0, 0);
    displayOp(1, 4, 3, 2, 0);
    break;
  case 13:
    displayOp(6, 3, 1, 0, 1);
    displayOp(5, 2, 1, 1, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 14:
    displayOp(6, 4, 1, 7, 0);
    displayOp(5, 3, 1, 0, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 2, 0);
    displayOp(2, 2, 2, 0, 4);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 15:
    displayOp(6, 4, 1, 0, 1);
    displayOp(5, 4, 2, 7, 0);
    displayOp(4, 3, 1, 0, 0);
    displayOp(3, 3, 2, 0, 0);
    displayOp(2, 2, 2, 1, 0);
    displayOp(1, 3, 3, 0, 0);
    break;
  case 16:
    displayOp(6, 4, 1, 0, 0);
    displayOp(5, 4, 2, 7, 0);
    displayOp(4, 3, 1, 0, 0);
    displayOp(3, 3, 2, 0, 0);
    displayOp(2, 2, 2, 1, 4);
    displayOp(1, 3, 3, 0, 0);
    break;
  case 17:
    displayOp(6, 4, 0, 0, 0);
    displayOp(5, 4, 1, 0, 0);
    displayOp(4, 4, 2, 7, 0);
    displayOp(3, 3, 2, 0, 4);
    displayOp(2, 2, 2, 1, 0);
    displayOp(1, 3, 3, 0, 0);
    break;
  case 18:
    displayOp(6, 3, 2, 3, 4);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 1, 0, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 19:
    displayOp(6, 4, 2, 0, 0);
    displayOp(5, 3, 2, 1, 0);
    displayOp(4, 4, 3, 2, 0);
    displayOp(3, 1, 2, 3, 4);
    displayOp(2, 2, 3, 6, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 20:
    displayOp(6, 3, 2, 3, 0);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 1, 2, 3, 1);
    displayOp(2, 2, 3, 1, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 21:
    displayOp(6, 3, 2, 4, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 3, 1, 0);
    displayOp(2, 1, 2, 0, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 22: // CC
    displayOp(6, 3, 2, 3, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 2, 0, 0);
    displayOp(2, 2, 3, 1, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 23: // CC
    displayOp(6, 3, 2, 4, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 3, 1, 0);
    displayOp(2, 1, 3, 1, 0);
    displayOp(1, 0, 3, 1, 0);
    break;
  case 24: // CC
    displayOp(6, 3, 2, 3, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 3, 1, 0);
    displayOp(2, 1, 3, 1, 0);
    displayOp(1, 0, 3, 1, 0);
    break;
  case 25:
    displayOp(6, 4, 2, 0, 1);
    displayOp(5, 3, 2, 1, 0);
    displayOp(4, 4, 3, 2, 0);
    displayOp(3, 2, 2, 0, 0);
    displayOp(2, 2, 3, 6, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 26:
    displayOp(6, 4, 2, 0, 0);
    displayOp(5, 3, 2, 1, 0);
    displayOp(4, 4, 3, 2, 0);
    displayOp(3, 2, 2, 0, 1);
    displayOp(2, 2, 3, 6, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 27:
    displayOp(6, 4, 3, 2, 0);
    displayOp(5, 3, 1, 0, 1);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 1, 0);
    displayOp(2, 2, 2, 0, 0);
    displayOp(1, 2, 3, 1, 0);
    break;
  case 28:
    displayOp(6, 4, 2, 0, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 1, 0);
    displayOp(2, 2, 3, 1, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 29:
    displayOp(6, 4, 3, 2, 0);
    displayOp(5, 3, 1, 0, 1);
    displayOp(4, 3, 2, 0, 0);
    displayOp(3, 3, 3, 1, 0);
    displayOp(2, 2, 3, 1, 0);
    displayOp(1, 1, 3, 1, 0);
    break;
  case 30:
    displayOp(6, 4, 2, 0, 1);
    displayOp(5, 4, 3, 2, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 3, 1, 0);
    displayOp(2, 1, 3, 1, 0);
    displayOp(1, 0, 3, 1, 0);
    break;
  case 31:
    displayOp(6, 5, 3, 2, 1);
    displayOp(5, 4, 3, 1, 0);
    displayOp(4, 3, 3, 1, 0);
    displayOp(3, 2, 3, 1, 0);
    displayOp(2, 1, 3, 1, 0);
    displayOp(1, 0, 3, 1, 0);
    break;
  default:
    break;
  }
}

FLASHMEM void _draw_volmeter(int x, int y, uint8_t meter, float height)
{
  // draw bar
  checkWebRemote();
  if (height > ts.displayed_peak[meter])
  {
    // draw a rainbow gradient rectangle, but only up to the old displayed_peak
    display.fillRectRainbow(x, y, 17, height, ts.displayed_peak[meter]);
    ts.displayed_peak[meter] = height;
  }
  else
  {
    if (ts.displayed_peak[meter] > 1)
    {
      display.fillRect(x, y - (ts.displayed_peak[meter]), 17, 2, COLOR_BACKGROUND);
      ts.displayed_peak[meter] = ts.displayed_peak[meter] - 2;
    }
    else if (ts.displayed_peak[meter] > 0)
    {
      display.fillRect(x, y - (ts.displayed_peak[meter]), 17, 1, COLOR_BACKGROUND);
      ts.displayed_peak[meter] = ts.displayed_peak[meter] - 1;
    }
  }
}

FLASHMEM void draw_volmeters_multiband_compressor()
{
  float l, r;
  l = mb_before_l.read();
  r = mb_before_r.read();

  float meters[4] = {
    l,
    r,
    multiband_active ? mb_after_l.read() : l,
    multiband_active ? mb_after_r.read() : r,
  };
  int y = 228;

  display.setTextSize(1);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

  for (uint8_t i = 0; i < 4; i++) {
    int x = CHAR_width_small * i * 4 + (i >= 2 ? 38 * CHAR_width_small : 0);

    // draw text
    display.setCursor(x, 60);

    int height = mapfloat(meters[i], 0.0, 1.0, 0, 70);

    // draw bar
    _draw_volmeter(x, y, i, height);
  }
}

FLASHMEM void clear_volmeter(int x, int y)
{
  display.console = false;
  display.fillRect(x, y - 100, 17, 100, COLOR_BACKGROUND);
}

#ifdef GRANULAR
extern AudioChromaticGranularPoly granularPoly;

// Parameter descriptor structure
struct ParamDesc {
  const char* name;
  int16_t min;
  int16_t max;
};

FLASHMEM void updateGranularPan() {
  float pan = granular_params.pan / 100.0f; // Convert to -1.0 to 1.0

  // Calculate left and right gains using equal power panning
  float leftGain, rightGain;

  if (pan <= 0) {
    // Pan left or center
    leftGain = 1.0f;
    rightGain = 1.0f + pan; // pan is negative or zero, so rightGain <= 1.0
  }
  else {
    // Pan right
    leftGain = 1.0f - pan;
    rightGain = 1.0f;
  }

  // Ensure gains are never negative
  leftGain = max(0.0f, leftGain);
  rightGain = max(0.0f, rightGain);

  // Apply the gains directly to the master mixer channels for granular //swapped seems correct
  master_mixer_r.gain(MASTER_MIX_CH_GRANULAR, volume_transform(leftGain));
  master_mixer_l.gain(MASTER_MIX_CH_GRANULAR, volume_transform(rightGain));
}

FLASHMEM void updateGranularFilters() {
  float frequency, resonance;

  // Convert UI values to usable ranges
  // Assuming filter_freq is 0-127, map to reasonable frequency range
  frequency = map(granular_params.filter_freq, 0, 100, 90, 8000);  // 80Hz to 8kHz

  // Convert resonance (0-127 to 0.7-5.0 Q factor)
  resonance = map(granular_params.filter_resonance, 0, 100, 70, 500) / 100.0;  // 0.7 to 5.0

  // Apply filter mode and settings to both channels
  switch (granular_params.filter_mode) {
  case 0: // Bypass (no filtering)
    granular_filter_l.setLowpass(0, 20000, 0.7);  // Wide open lowpass
    granular_filter_r.setLowpass(0, 20000, 0.7);
    break;

  case 1:  // Low pass
    granular_filter_l.setLowpass(0, frequency / 1.5, resonance);
    granular_filter_r.setLowpass(0, frequency / 1.5, resonance);
    break;

  case 2:  // High pass  
    granular_filter_l.setHighpass(0, frequency, resonance);
    granular_filter_r.setHighpass(0, frequency, resonance);
    break;

  case 3:  // Band pass
    granular_filter_l.setBandpass(0, frequency, resonance);
    granular_filter_r.setBandpass(0, frequency, resonance);
    break;

  case 4:  // Notch
    granular_filter_l.setNotch(0, frequency, resonance);
    granular_filter_r.setNotch(0, frequency, resonance);
    break;
  }
}

FLASHMEM void updateGranularParams() {

  if (granular_params.active) {
    // Update the polyphonic granular with current parameters
    granularPoly.setParams(granular_params);
    updateGranularPan();
    updateGranularFilters();
    global_delay_in_mixer[0]->gain(18, mapfloat(granular_params.delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.3f));
    global_delay_in_mixer[1]->gain(18, mapfloat(granular_params.delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.3f));
    reverb_mixer_r.gain(REVERB_MIX_CH_GRANULAR, volume_transform(mapfloat(granular_params.rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 1.8f)));
    reverb_mixer_l.gain(REVERB_MIX_CH_GRANULAR, volume_transform(mapfloat(granular_params.rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 1.8f)));

    // Also update sample data if the sample selection changed
    static uint8_t last_sample_note = 255; // Initialize with invalid value
    if (granular_params.sample_note != last_sample_note) {
      last_sample_note = granular_params.sample_note;

      if (granular_params.sample_note < NUM_DRUMSET_CONFIG &&
        drum_config[granular_params.sample_note].drum_data != NULL) {

        uint32_t sampleFrames = drum_config[granular_params.sample_note].len /
          (drum_config[granular_params.sample_note].numChannels * sizeof(int16_t));
        granularPoly.setSampleData((const int16_t*)drum_config[granular_params.sample_note].drum_data,
          sampleFrames);
      }
    }

  }
}

FLASHMEM void drawGranularWaveform(bool fullRedraw) {
  uint8_t saved_active_sample = activeSample;
  const drum_config_t& slot = drum_config[granular_params.sample_note];

  // Extended to full display width (320 pixels)
  // Adjusted Y position to account for moved grain indicators
  uint16_t plotX = 0;
  uint16_t plotY = 32;
  uint16_t plotW = 320 - 1;
  uint16_t plotH = 58;  // Reduced height to fit display with new layout

  static int16_t lastPosX = -1;
  static int16_t lastSpreadL = -1;
  static int16_t lastSpreadR = -1;
  static int16_t lastDensity = -1;

  // Compute sample length in frames
  uint32_t sampleFrames = slot.len / (sizeof(int16_t) * slot.numChannels);
  if (sampleFrames == 0) sampleFrames = 1;

  // Recompute X coordinates for full width
  uint16_t posX = plotX + (granular_params.grain_position * plotW) / 100;
  uint16_t spreadPixels = (granular_params.spread * plotW) / 100;
  int16_t spreadL = (int16_t)posX - (spreadPixels / 2);
  int16_t spreadR = (int16_t)posX + (spreadPixels / 2);
  if (spreadL < (int16_t)plotX) spreadL = plotX;
  if (spreadR > (int16_t)(plotX + plotW)) spreadR = plotX + plotW;

  uint8_t numTicks = map(granular_params.density, 0, 100, 1, 10);

  if (fullRedraw) {
    // Full waveform draw with extended width
    drawSampleWaveform(plotX, plotY, plotW, plotH,
      (int16_t*)slot.drum_data, slot.len, slot.numChannels,
      plotX, plotX + plotW);

    lastPosX = -1;
    lastSpreadL = -1;
    lastSpreadR = -1;
    lastDensity = -1;
  }

  // ---- Update spread lines ----
  if (spreadL != lastSpreadL) {
    if (lastSpreadL >= 0) {
      drawSampleWaveform(plotX, plotY, plotW, plotH,
        (int16_t*)slot.drum_data, slot.len, slot.numChannels,
        lastSpreadL, lastSpreadL + 1);
    }
    lastSpreadL = spreadL;
  }

  if (spreadR != lastSpreadR) {
    if (lastSpreadR >= 0) {
      drawSampleWaveform(plotX, plotY, plotW, plotH,
        (int16_t*)slot.drum_data, slot.len, slot.numChannels,
        lastSpreadR, lastSpreadR + 1);
    }
    lastSpreadR = spreadR;
  }

  // ---- Update position line ----
  if (posX != lastPosX) {
    if (lastPosX >= 0) {
      drawSampleWaveform(plotX, plotY, plotW, plotH,
        (int16_t*)slot.drum_data, slot.len, slot.numChannels,
        lastPosX, lastPosX + 1);
    }
    lastPosX = posX;
  }

  // ---- Draw overlays in correct order ----
  if (granular_params.spread > 0) {
    display.drawLine(spreadL, plotY, spreadL, plotY + plotH, GREY1);
    display.drawLine(spreadR, plotY, spreadR, plotY + plotH, GREY1);
  }
  display.drawLine(posX, plotY, posX, plotY + plotH, RED);

  // ---- Update density ticks ----
  if (numTicks != lastDensity) {
    // Erase old ticks
    if (lastDensity > 0) {
      for (uint8_t i = 0; i < lastDensity; i++) {
        uint16_t tickX = plotX + (i * plotW) / lastDensity;
        drawSampleWaveform(plotX, plotY, plotW, plotH,
          (int16_t*)slot.drum_data, slot.len, slot.numChannels,
          tickX, tickX + 1);
      }
    }
    // Draw new ticks
    checkWebRemote();
    display.fillRect(plotX, plotY + plotH + 4, plotW - 1, 4, GREY3);
    for (uint8_t i = 0; i < numTicks; i++) {
      uint16_t tickX = plotX + (i * plotW) / numTicks;
      display.drawLine(tickX, plotY + plotH + 4, tickX, plotY + plotH + 7, GREY1);
    }
    lastDensity = numTicks;
  }

  activeSample = saved_active_sample;
}


// Static functions for parameter access
FLASHMEM static int16_t granular_get_param_value(uint8_t param_index) {
  switch (param_index) {
  case 0: return granular_params.sample_note;
  case 1: return granular_params.grain_size;
  case 2: return granular_params.grain_position;
  case 3: return granular_params.spread;
  case 4: return granular_params.density;
  case 5: return granular_params.volume;
  case 6: return granular_params.semitones;
  case 7: return granular_params.attack;
  case 8: return granular_params.release;
  case 9: return granular_params.filter_mode;
  case 10: return granular_params.filter_freq;
  case 11: return granular_params.filter_resonance;
  case 12: return granular_params.rev_send;
  case 13: return granular_params.delay_send_1;
  case 14: return granular_params.delay_send_2;
  case 15: return granular_params.pan;
  case 16: return granular_params.midi_channel;
  case 17: return granular_params.play_mode;  // NEW: Play mode
  default: return 0;
  }
}

FLASHMEM void granular_set_param_value(uint8_t param_index, int16_t value) {
  switch (param_index) {
  case 0:
    granular_params.sample_note = value; break;
  case 1: granular_params.grain_size = value; break;
  case 2: granular_params.grain_position = value; break;
  case 3: granular_params.spread = value; break;
  case 4: granular_params.density = value; break;
  case 5: granular_params.volume = value; break;
  case 6: granular_params.semitones = value; break;
  case 7: granular_params.attack = value; break;
  case 8: granular_params.release = value; break;
  case 9: granular_params.filter_mode = value;
    updateGranularFilters();
    break;
  case 10: granular_params.filter_freq = value;
    updateGranularFilters();
    break;
  case 11: granular_params.filter_resonance = value;
    updateGranularFilters();
    break;
  case 12: granular_params.rev_send = value;
    reverb_mixer_r.gain(REVERB_MIX_CH_GRANULAR, volume_transform(mapfloat(granular_params.rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 1.8f)));
    reverb_mixer_l.gain(REVERB_MIX_CH_GRANULAR, volume_transform(mapfloat(granular_params.rev_send, REVERB_SEND_MIN, REVERB_SEND_MAX, 0.0, 1.8f)));
    break;
  case 13: granular_params.delay_send_1 = value;
    global_delay_in_mixer[0]->gain(18, mapfloat(granular_params.delay_send_1, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.3f));
    break;
  case 14: granular_params.delay_send_2 = value;
    global_delay_in_mixer[1]->gain(18, mapfloat(granular_params.delay_send_2, DELAY_LEVEL_MIN, DELAY_LEVEL_MAX, 0.0, 1.3f));
    break;
  case 15: granular_params.pan = value;
    updateGranularPan();
    break;
  case 16: granular_params.midi_channel = value; break;
  case 17: granular_params.play_mode = value; break;  // NEW: Play mode
  }
  updateGranularParams();
}

// =======================================================
// Updated parameter functions with visual gauges
// =======================================================

// Generic gauge renderer for granular parameters
FLASHMEM static void granularGaugeRenderer(Editor* e, bool refresh, const char* label, int16_t value) {

  // Draw the visual gauge
  print_small_scaled_bar(e->x, e->y, value, e->limit_min, e->limit_max, e->select_id, 1, NULL);
  setCursor_textGrid_small(e->x + 10, e->y);
  // display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setModeColor(e->select_id);
  display.printf(PSTR("%s"), label);
}

// Custom panorama renderer that matches the drum page style
FLASHMEM static void granularPanRenderer(Editor* e, bool refresh) {
  // Draw the visual gauge similar to drum page
  print_small_scaled_bar(e->x, e->y, granular_params.pan, e->limit_min, e->limit_max, e->select_id, 1, NULL);
  setCursor_textGrid_small(e->x + 10, e->y);
  setModeColor(e->select_id);
  display.printf(F("PANORAMA"));
}

// Custom getter and setter for panorama parameter
FLASHMEM static int16_t granularPanGetter(Editor* e) {
  return granular_params.pan;
}

FLASHMEM static void granularPanSetter(Editor* e, int16_t v) {
  granular_set_param_value(15, v);
}

// Replace the existing pan parameter functions with our custom ones
#undef GRANULAR_PARAM_FUNCTIONS
#define GRANULAR_PARAM_FUNCTIONS(index, label) \
static int16_t granularGetter_##index(Editor* e) { return granular_get_param_value(index); } \
static void    granularSetter_##index(Editor* e, int16_t v) { granular_set_param_value(index, v); } \
static void    granularRenderer_##index(Editor* e, bool refresh) { \
    granularGaugeRenderer(e, refresh, label, granular_get_param_value(index)); \
}

// Generate standard params with gauges
GRANULAR_PARAM_FUNCTIONS(1, PSTR("GRAIN SIZE"))
GRANULAR_PARAM_FUNCTIONS(2, PSTR("POSITION"))
GRANULAR_PARAM_FUNCTIONS(3, PSTR("SPREAD"))
GRANULAR_PARAM_FUNCTIONS(4, PSTR("DENSITY"))
GRANULAR_PARAM_FUNCTIONS(5, PSTR("VOLUME"))
GRANULAR_PARAM_FUNCTIONS(6, PSTR("PITCH"))
GRANULAR_PARAM_FUNCTIONS(7, PSTR("ATTACK"))
GRANULAR_PARAM_FUNCTIONS(8, PSTR("RELEASE"))
GRANULAR_PARAM_FUNCTIONS(10, PSTR("FILTER FREQ"))
GRANULAR_PARAM_FUNCTIONS(11, PSTR("FILTER RESO"))
GRANULAR_PARAM_FUNCTIONS(12, PSTR("REVERB"))
GRANULAR_PARAM_FUNCTIONS(13, PSTR("DELAY1"))
GRANULAR_PARAM_FUNCTIONS(14, PSTR("DELAY2"))

// Special cases with custom rendering
FLASHMEM static int16_t granularSampleGetter(Editor* e) { return granular_params.sample_note; }
FLASHMEM static void    granularSampleSetter(Editor* e, int16_t v) { granular_set_param_value(0, v); }
FLASHMEM static void granularSampleRenderer(Editor* e, bool refresh) {
  setCursor_textGrid_small(e->x, e->y);
  setModeColor(e->select_id);

  if (granular_params.sample_note < NUM_DRUMSET_CONFIG &&
    drum_config[granular_params.sample_note].name[0] != '\0') {

    uint32_t sample_size_bytes = drum_config[granular_params.sample_note].len * sizeof(int16_t);
    char size_str[20];
    const char* ch_str = PSTR("MONO");

    if (drum_config[granular_params.sample_note].numChannels == 2) {
      ch_str = PSTR("STEREO");
    }
    if (sample_size_bytes >= 1024 * 1024) {
      uint32_t size_mb_main = sample_size_bytes / (1024 * 1024);
      uint32_t size_mb_rem = (sample_size_bytes % (1024 * 1024)) / (1024 * 1024 / 100);
      sprintf(size_str, PSTR("%lu.%02lu MB"), (unsigned long)size_mb_main, (unsigned long)size_mb_rem);
    }
    else {
      uint32_t size_kb = sample_size_bytes / 1024;
      sprintf(size_str, PSTR("%lu KB"), (unsigned long)size_kb);
    }
    display.printf(PSTR("%02d: %-34s (%s) %7s"), granular_params.sample_note,
      drum_config[granular_params.sample_note].name, ch_str, size_str);
  }
}

FLASHMEM static int16_t granularFilterModeGetter(Editor* e) { return granular_params.filter_mode; }
FLASHMEM static void    granularFilterModeSetter(Editor* e, int16_t v) { granular_set_param_value(9, v); }
FLASHMEM static void    granularFilterModeRenderer(Editor* e, bool refresh) {
  static const char* modes[] = { "OFF", "LP ", "BP ", "HP " };

  // Draw gauge for filter mode
  print_small_scaled_bar(e->x, e->y, granular_params.filter_mode,
    e->limit_min, e->limit_max, e->select_id, 1, NULL);
  setCursor_textGrid_small(e->x + 10, e->y);
  setModeColor(e->select_id);
  display.printf(PSTR("FILTER MODE: %s"), modes[granular_params.filter_mode]);
}

FLASHMEM static int16_t granularMidiGetter(Editor* e) { return granular_params.midi_channel; }
FLASHMEM static void    granularMidiSetter(Editor* e, int16_t v) { granular_set_param_value(16, v); }
FLASHMEM static void    granularMidiRenderer(Editor* e, bool refresh) {

  // Draw gauge for MIDI channel
  print_small_scaled_bar(e->x, e->y, granular_params.midi_channel,
    e->limit_min, e->limit_max, e->select_id, 1, NULL);
  setCursor_textGrid_small(e->x + 10, e->y);
  setModeColor(e->select_id);
  display.printf(PSTR("MIDI CH:"));
  _print_midi_channel(granular_params.midi_channel);

}

FLASHMEM static int16_t granularPlayModeGetter(Editor* e) { return granular_params.play_mode; }
FLASHMEM static void    granularPlayModeSetter(Editor* e, int16_t v) { granular_set_param_value(17, v); }
FLASHMEM static void    granularPlayModeRenderer(Editor* e, bool refresh) {
  static const char* modes[] = { "FORWARD", "REVERSE", "RANDOM " };

  print_small_scaled_bar(e->x, e->y, granular_params.play_mode,
    e->limit_min, e->limit_max, e->select_id, 1, NULL);
  setCursor_textGrid_small(e->x + 10, e->y);
  setModeColor(e->select_id);
  display.printf(PSTR("PLAY MODE: %s"), modes[granular_params.play_mode]);
}

extern void  display_granular_status();

// redraw the waveform when position / spread / density or the sample changed
// (from the page loop, and from midi_cc_mapping.h when a CC changed them)
FLASHMEM void granular_page_refresh_waveform()
{
  static uint8_t last_sample_index = granular_params.sample_note;
  static int last_position = -1, last_spread = -1, last_density = -1;

  if (last_position != granular_params.grain_position ||
    last_spread != granular_params.spread ||
    last_density != granular_params.density)
  {
    drawGranularWaveform(false);
    last_position = granular_params.grain_position;
    last_spread = granular_params.spread;
    last_density = granular_params.density;
  }
  else if (last_sample_index != granular_params.sample_note)
  {
    drawGranularWaveform(true);
    last_sample_index = granular_params.sample_note;
  }
}

FLASHMEM void UI_func_granular(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    registerTouchHandler(handle_touchscreen_granular);
    ui.reset();
    ui.clear();
    display_granular_status();

    TouchButton::drawButton(GRID.X[5], GRID.Y[5], PSTR("PLAY"), PSTR("SAMPLE"), TouchButton::BUTTON_NORMAL);

    // Header
    setCursor_textGrid_small(0, 0);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("GRANULAR SYNTH"));

    // Waveform
    drawGranularWaveform(true);

    // SAMPLE selector with gauge
    ui.setCursor(0, 11);
    ui.addEditor(PSTR("SAMPLE"), 0, NUM_DRUMSET_CONFIG - 2,
      granularSampleGetter,
      granularSampleSetter,
      granularSampleRenderer);

    // First column with gauges
    ui.setCursor(0, 13);
    ui.addCustomEditor(PSTR("GRAIN SIZE"), 0, 100, &granular_params.grain_size, granularGetter_1, granularSetter_1, granularRenderer_1);
    ui.addCustomEditor(PSTR("POSITION"), 0, 100, &granular_params.grain_position, granularGetter_2, granularSetter_2, granularRenderer_2);
    ui.addCustomEditor(PSTR("SPREAD"), 0, 100, &granular_params.spread, granularGetter_3, granularSetter_3, granularRenderer_3);
    ui.addCustomEditor(PSTR("DENSITY"), 0, 100, &granular_params.density, granularGetter_4, granularSetter_4, granularRenderer_4);
    ui.addCustomEditor(PSTR("VOLUME"), 0, 100, &granular_params.volume, granularGetter_5, granularSetter_5, granularRenderer_5);
    ui.addCustomEditor(PSTR("PITCH"), 0, 100, &granular_params.semitones, granularGetter_6, granularSetter_6, granularRenderer_6);
    ui.addCustomEditor(PSTR("ATTACK"), 0, 100, &granular_params.attack, granularGetter_7, granularSetter_7, granularRenderer_7);
    ui.addCustomEditor(PSTR("RELEASE"), 0, 100, &granular_params.release, granularGetter_8, granularSetter_8, granularRenderer_8);

    // Second column with gauges
    ui.setCursor(22, 13);
    ui.addCustomEditor(PSTR("PLAY MODE"), 0, 2, &granular_params.play_mode, granularPlayModeGetter, granularPlayModeSetter, granularPlayModeRenderer);  // NEW
    ui.addCustomEditor(PSTR("FILTER MODE"), 0, 3, &granular_params.filter_mode, granularFilterModeGetter, granularFilterModeSetter, granularFilterModeRenderer);
    ui.addCustomEditor(PSTR("FILTER FREQ"), 0, 100, &granular_params.filter_freq, granularGetter_10, granularSetter_10, granularRenderer_10);
    ui.addCustomEditor(PSTR("FILTER RESO"), 0, 100, &granular_params.filter_resonance, granularGetter_11, granularSetter_11, granularRenderer_11);
    ui.addCustomEditor(PSTR("REVERB"), 0, 100, &granular_params.rev_send, granularGetter_12, granularSetter_12, granularRenderer_12);
    ui.addCustomEditor(PSTR("DELAY1"), 0, 100, &granular_params.delay_send_1, granularGetter_13, granularSetter_13, granularRenderer_13);
    ui.addCustomEditor(PSTR("DELAY2"), 0, 100, &granular_params.delay_send_2, granularGetter_14, granularSetter_14, granularRenderer_14);
    ui.addCustomEditor(PSTR("PAN"), -99, 99, &granular_params.pan, granularPanGetter, granularPanSetter, granularPanRenderer);
    ui.addEditor(PSTR("MIDI CH"), 1, 17, granularMidiGetter, granularMidiSetter, granularMidiRenderer);
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ui.handle_input();
    granular_page_refresh_waveform();
  }

  if (LCDML.FUNC_close()) // ****** CLOSE *********
  {
    unregisterTouchHandler();
    ui.clear();
  }
}
#else
FLASHMEM void UI_func_granular(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    display.fillScreen(COLOR_BACKGROUND);
    encoderDir[ENC_R].reset();
    helptext_l(back_text);
    setCursor_textGrid(1, 1);
    display.setTextSize(1);
    display.setTextColor(RED, COLOR_BACKGROUND);
    display.print(F("NOT AVAILABLE IN THIS FIRMWARE"));
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ;
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.fillScreen(COLOR_BACKGROUND);
  }

}

#endif


#if defined MUSIKANDMORE
/******************************************************************************
  I2C HELPER: known chip names for common I2C addresses
  Returns nullptr if the address is not in our list.
******************************************************************************/
FLASHMEM const char* i2c_get_known_chip(byte address)
{
  switch (address)
  {
  case 0x00: return "AS3935";
  case 0x01: return "AS3935,EncoderV2";
  case 0x02: return "AS3935,EncoderV2";
  case 0x03: return "AS3935,EncoderV2";
  case 0x04: return "AS3935,EncoderV2";
  case 0x0A: return "SGTL5000";                       // MCLK required
  case 0x0B: return "SMBusBattery?";
  case 0x0C: return "AK8963";
  case 0x10: return "CS4272";
  case 0x11: return "Si4713";
  case 0x13: return "VCNL4000,AK4558";
  case 0x18: return "LIS331DLH";
  case 0x19: return "LSM303,LIS331DLH";
  case 0x1A: return "WM8731";
  case 0x1C: return "LIS3MDL";
  case 0x1D: return "LSM303D,LSM9DS0,ADXL345,MMA7455L,LSM9DS1,LIS3DSH";
  case 0x1E: return "LSM303D,HMC5883L,FXOS8700,LIS3DSH";
  case 0x20: return "ENCODER-MINI-V2,MCP23017,MCP23008";
  case 0x21: return "MCP23017,MCP23008,ENCODER-MINI-V2";
  case 0x22: return "MCP23017,MCP23008,ENCODER-MINI-V2";
  case 0x23: return "MCP23017,MCP23008,ENCODER-MINI-V2";
  case 0x24: return "ENCODER-MINI-V2,MCP23017,MCP23008";
  case 0x25: return "ENCODER-MINI-V2,MCP23017,MCP23008";
  case 0x26: return "ENCODER-MINI-V2,MCP23017,MCP23008";
  case 0x27: return "ENCODER-MINI-V2,MCP23017,MCP23008";
  case 0x28: return "BNO055,EM7180,CAP1188";
  case 0x29: return "TSL2561,VL6180,TSL2591,BNO055,CAP1188";
  case 0x2A: return "SGTL5000,CAP1188";
  case 0x2B: return "CAP1188";
  case 0x2C: return "MCP44XX ePot";
  case 0x2D: return "MCP44XX ePot";
  case 0x2E: return "MCP44XX ePot";
  case 0x2F: return "MCP44XX ePot";
  case 0x33: return "MAX11614,MAX11615";
  case 0x34: return "MAX11612,MAX11613";
  case 0x35: return "MAX11616,MAX11617";
  case 0x38: return "RA8875 7inch Touch";
  case 0x39: return "TSL2561,APDS9960";
  case 0x3C: return "SSD1306,DigisparkOLED";
  case 0x3D: return "SSD1306";
  case 0x40: return "RA8875 5inch Touch";
  case 0x41: return "STMPE610,PCA9685";
  case 0x42: return "PCA9685";
  case 0x43: return "PCA9685";
  case 0x44: return "PCA9685,SHT3X";
  case 0x45: return "PCA9685,SHT3X";
  case 0x46: return "PCA9685";
  case 0x47: return "PCA9685";
  case 0x48: return "ADS1015,ADS1115,PN532,TMP102,PCF8591";
  case 0x49: return "ADS1015,ADS1115,TSL2561,PCF8591";
  case 0x4A: return "ADS1015,ADS1115";
  case 0x4B: return "ADS1015,ADS1115,TMP102";
  case 0x50: return "EEPROM";
  case 0x51: return "EEPROM";
  case 0x52: return "Nunchuk,EEPROM";
  case 0x53: return "ADXL345,EEPROM";
  case 0x54: return "EEPROM";
  case 0x55: return "EEPROM";
  case 0x56: return "EEPROM";
  case 0x57: return "EEPROM";
  case 0x58: return "TPA2016,MAX21100";
  case 0x5A: return "MPR121";
  case 0x60: return "MPL3115,MCP4725,MCP4728,TEA5767,Si5351";
  case 0x61: return "MCP4725,AtlasEzoDO";
  case 0x62: return "LidarLite,MCP4725,AtlasEzoORP";
  case 0x63: return "RGB_LED_RING,MCP4725,AtlasEzoPH";
    // case 0x64: return "AtlasEzoEC";
    // case 0x66: return "AtlasEzoRTD";
  case 0x68: return "DS1307,DS3231,MPU6050,MPU9050,MPU9250,ITG3200,ITG3701,LSM9DS0,L3G4200D";
  case 0x69: return "MPU6050,MPU9050,MPU9250,ITG3701,L3G4200D";
  case 0x6A: return "LSM9DS1";
  case 0x6B: return "LSM9DS0";
  case 0x6C: return "RGB_LED_RING";
    // case 0x70: return "HT16K33";
    // case 0x71: return "SFE7SEG,HT16K33";
    // case 0x72: return "HT16K33";
    // case 0x73: return "HT16K33";
    // case 0x76: return "MS5607,MS5611,MS5637,BMP280";
    // case 0x77: return "BMP085,BMA180,BMP280,MS5611";
  default:   return nullptr;
  }
}

#include <Wire.h>

FLASHMEM void UI_func_i2c_scanner(uint8_t param)
{
  static bool    need_scan = true;
  static uint8_t devices_found = 0;

  // ---- layout (small-font grid: x * 6 px, y * 10 px) -------------------
  constexpr uint8_t X_START = 2;    // address column
  constexpr uint8_t X_NAME_START = 7;    // name column ("0xNN  " = 6 cols)
  constexpr uint8_t NAME_PER_LINE = 40;   // chars per line before wrapping
  constexpr uint8_t Y_SUMMARY = 4;    // "FOUND: N DEVICE(S)"
  constexpr uint8_t Y_START = 6;    // first device row
  constexpr uint8_t Y_MAX = 22;   // last usable row
  // ----------------------------------------------------------------------

  // ---- I2C clock (matches boot code) -----------------------------------
  constexpr uint32_t I2C_CLOCK_SCAN = 100000;  // robust during scan
  constexpr uint32_t I2C_CLOCK_RUNTIME = 400000;  // restored after scan
  // ----------------------------------------------------------------------

  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();

    // Wire is already initialised by the boot code (MCP23017 / encoders).
    // Do not call Wire.begin() or touch pinMode() here.

    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid(1, 1);
    display.print(F("I2C SCANNER"));

    helptext_l(back_text);
    helptext_r(F("PUSH ENC_R TO RESCAN"));

    need_scan = true;
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    const EncoderEvents e = getEncoderEvents(ENC_R);
    if (e.pressed || e.longPressed) need_scan = true;

    if (need_scan)
    {
      need_scan = false;

      display.setTextSize(1);

      // ---- Clear display (title + help line stay put) ----------------
      checkWebRemote();
      display.fillRect(0, 32, DISPLAY_WIDTH, DISPLAY_HEIGHT - 50, COLOR_BACKGROUND);
      display.console = false;

      // ---- Placeholder rows ------------------------------------------
      setCursor_textGrid_small(X_START, Y_SUMMARY);
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      display.print(F("FOUND: ... DEVICE(S)  "));
      display.setTextColor(GREY1, COLOR_BACKGROUND);

      // ================================================================
      //  SCAN PHASE
      //  - 100 kHz I2C
      //  - audio interrupts off
      //  - CPU interrupts off
      //  - no display access inside this block
      // ================================================================
      bool found[128] = { false };

      Wire.setClock(I2C_CLOCK_SCAN);   // slow and forgiving

      AudioNoInterrupts();             // pause audio DMA
      noInterrupts();                  // mask all IRQs

      for (uint8_t address = 1; address < 127; address++)
      {
        Wire.beginTransmission(address);
        uint8_t error = Wire.endTransmission();
        if (error == 0) found[address] = true;
      }

      interrupts();                    // IRQs first (display / SPI need them)
      AudioInterrupts();               // then audio back on

      Wire.setClock(I2C_CLOCK_RUNTIME); // restore runtime bus speed

      // ================================================================
      //  DRAW PHASE (interrupts active again)
      // ================================================================
      uint8_t y_pos = Y_START;
      devices_found = 0;

      for (uint8_t address = 1; address < 127 && y_pos <= Y_MAX; address++)
      {
        if (!found[address]) continue;

        // ---- Address ------------------------------------------------
        setCursor_textGrid_small(X_START, y_pos);
        display.setTextColor(GREEN, COLOR_BACKGROUND);
        display.print(F("0x"));
        if (address < 16) display.print(F("0"));
        display.print(address, HEX);
        display.print(F("  "));

        // ---- Chip name with wrapping --------------------------------
        const char* chip = i2c_get_known_chip(address);
        if (chip != nullptr)
        {
          display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

          const size_t len = strlen(chip);
          size_t pos = 0;
          while (pos < len && y_pos <= Y_MAX)
          {
            const size_t remain = len - pos;
            const size_t chunk = (remain > NAME_PER_LINE) ? NAME_PER_LINE : remain;

            char buf[NAME_PER_LINE + 1];
            memcpy(buf, chip + pos, chunk);
            buf[chunk] = '\0';
            display.print(buf);
            pos += chunk;

            if (pos < len)
            {
              y_pos++;
              if (y_pos > Y_MAX) break;
              setCursor_textGrid_small(X_NAME_START, y_pos);
            }
          }
        }

        y_pos++;
        devices_found++;

        // ---- Blank separator line between devices -------------------
        y_pos++;
      }

      // ---- Final summary ---------------------------------------------
      setCursor_textGrid_small(X_START, Y_SUMMARY);
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
      display.print(F("FOUND: "));
      display.print(devices_found);
      display.print(F(" DEVICE(S)  "));

      if (devices_found == 0)
      {
        setCursor_textGrid_small(X_START, Y_START);
        display.setTextColor(RED, COLOR_BACKGROUND);
        display.print(F("NO I2C DEVICES RESPONDED."));
        setCursor_textGrid_small(X_START, Y_START + 2);
        display.setTextColor(GREY1, COLOR_BACKGROUND);
        display.print(F("CHECK WIRING / PULL-UPS / POWER."));
      }

      display.setTextSize(2);
      display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    }
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
    encoderDir[ENC_R].reset();
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}
#endif

#if defined MUSIKANDMORE
/***********************************************************************
   MAM INFO PAGE

   Design:
   - Content is rendered directly from the JSON document on demand.
     No line buffer is kept in RAM.
   - CRC32 is computed incrementally over individual JSON fields.
     No concatenation buffer is needed.
   - The JSON document is allocated on page entry and freed on page exit.

   Permanent RAM usage while this page is closed: < 100 bytes.

   Features:
   - jsonVersion, securityCode, notes displayed
   - CRC32 verification (v2: includes notes field; v3: also includes
     ESP firmware when displayOption == 'ESP 7"')
   - Error screen when file is missing/empty/invalid
   - Custom scrollbar with incremental thumb redraw
   - Dividers drawn as real lines
   - Long fields (ESP FW, Core-PCB name, Core-PCB serial) wrap into
     50-char chunks so 60-char filenames fit on screen
***********************************************************************/



// ---- Layout constants ----
static const uint8_t  MAM_VISIBLE = 20;
static const uint8_t  MAM_START_ROW = 3;
static const uint8_t  MAM_LINE_LEN = 51;
static const uint16_t MAM_SB_X = 312;
static const uint16_t MAM_SB_W = 3;
static const uint16_t MAM_SB_Y = MAM_START_ROW * 10;
static const uint16_t MAM_SB_H = MAM_VISIBLE * 10;

// ---- Small permanent state (~80 bytes total) ----
static uint16_t mam_scroll_pos = 0;
static uint16_t mam_total_lines = 0;
static uint8_t  mam_mode = 0;         // 1=loaded, 2=error
static bool     mam_needs_redraw = true;
static char     mam_error_msg[64] = { 0 };

// Scrollbar cache
static uint16_t mam_sb_last_y = 0xFFFF;
static uint16_t mam_sb_last_h = 0;
static bool     mam_sb_track_drawn = false;

// ---- Temporary session state (freed on page close) ----
static DynamicJsonDocument* mam_doc = nullptr;

#define MAM_STR(key)  (const char*)((*mam_doc)[(key)] | "")


// =====================================================================
//  Incremental CRC32 — no concat buffer needed
// =====================================================================
FLASHMEM uint32_t mam_compute_crc(void)
{
  uint32_t crc = 0xFFFFFFFFu;
  bool first = true;

  auto addByte = [&](uint8_t b) {
    crc ^= b;
    for (uint8_t j = 0; j < 8; j++) {
      if (crc & 1u) crc = (crc >> 1) ^ 0xEDB88320u;
      else          crc >>= 1;
    }
    };
  auto addStr = [&](const char* s) {
    if (!s) return;
    while (*s) addByte((uint8_t)*s++);
    };
  auto sep = [&]() {
    if (first) { first = false; return; }
    addByte('|');
    };

  sep(); addStr((*mam_doc)[PSTR("serial")] | "");
  sep(); addStr((*mam_doc)[PSTR("charge")] | "");

  {
    const char* disp = (*mam_doc)[PSTR("displayOption")] | "";
    sep();
    if (strcmp(disp, PSTR("Other")) == 0)
      addStr((*mam_doc)[PSTR("otherDisplay")] | PSTR("Andere (nicht spezifiziert)"));
    else
      addStr(disp);
  }
  sep(); addStr((*mam_doc)[PSTR("displayNote")] | "");

  // ---- ESP 7" only: internal ESP firmware is part of the CRC (JSON v3) ----
  // Matches the web editor: the segment exists only when
  // displayOption == 'ESP 7"'. All other files (ILI9341 / RA8875 / Other)
  // keep their exact legacy checksum and continue to verify.
  // The firmware value may be up to 60 chars (full filename) — addStr()
  // reads until the terminating NUL, so arbitrary length is fine here.
  {
    const char* disp = (*mam_doc)[PSTR("displayOption")] | "";
    if (strcmp(disp, PSTR("ESP 7\"")) == 0) {
      sep();
      addStr((*mam_doc)[PSTR("espFirmware")] | "");
    }
  }

  sep(); addStr((*mam_doc)[PSTR("customerNumber")] | "");
  sep(); addStr((*mam_doc)[PSTR("customerName")] | "");
  sep(); addStr((*mam_doc)[PSTR("customerEmail")] | "");
  sep(); addStr((*mam_doc)[PSTR("customerPhone")] | "");
  sep(); addStr((*mam_doc)[PSTR("customerAddress")] | "");
  sep(); addStr((*mam_doc)[PSTR("purchaseDate")] | "");

  {
    JsonArray core = (*mam_doc)[PSTR("coreFields")].as<JsonArray>();
    for (JsonObject item : core) {
      sep(); addStr((const char*)(item[PSTR("name")] | ""));
      sep(); addStr((const char*)(item[PSTR("serial")] | ""));
    }
  }
  {
    JsonObject feat = (*mam_doc)[PSTR("features")].as<JsonObject>();
    sep(); addStr((bool)(feat[PSTR("ledRing")] | false) ? PSTR("true") : PSTR("false"));
    sep(); addStr((bool)(feat[PSTR("buttonInterface")] | false) ? PSTR("true") : PSTR("false"));
    sep(); addStr((bool)(feat[PSTR("oledDisplays")] | false) ? PSTR("true") : PSTR("false"));
  }
  {
    JsonArray pcbs = (*mam_doc)[PSTR("additionalPcbs")].as<JsonArray>();
    for (JsonObject item : pcbs) {
      sep(); addStr((const char*)(item[PSTR("name")] | ""));
      sep(); addStr((const char*)(item[PSTR("revision")] | ""));
      sep(); addStr((const char*)(item[PSTR("serial")] | ""));
    }
  }
  {
    JsonArray enc = (*mam_doc)[PSTR("enclosureParts")].as<JsonArray>();
    for (JsonObject item : enc) {
      sep(); addStr((const char*)(item[PSTR("name")] | ""));
      sep(); addStr((const char*)(item[PSTR("material")] | ""));
    }
  }

  sep(); addStr((*mam_doc)[PSTR("notes")] | "");

  return crc ^ 0xFFFFFFFFu;
}


// =====================================================================
//  Walk through all renderable items.
//  render=true  : draws items [start, start+count)
//  render=false : counts all items (count is ignored)
//  Returns the total number of items.
//
//  Notes are split on \n / \r / \r\n and each logical line is
//  word-wrapped into 50-char chunks. Empty chunks are skipped so
//  no "ghost rows" appear and the row counter stays in sync.
// =====================================================================
FLASHMEM uint16_t mam_walk(bool render, uint16_t start, uint16_t count)
{
  uint16_t n = 0;
  const uint16_t end = (count == 0) ? 0xFFFF : (uint16_t)(start + count);
  bool stop = false;
  char buf[MAM_LINE_LEN];

  auto emitText = [&](uint16_t color, const char* text) {
    if (stop) return;
    if (render && n >= start && n < end) {
      uint8_t row = (uint8_t)(n - start);
      setCursor_textGrid_small(0, MAM_START_ROW + row);
      display.setTextColor(color, COLOR_BACKGROUND);
      display.print(text);
    }
    n++;
    if (n >= end) stop = true;
    };

  auto emitDivider = [&](uint16_t color) {
    if (stop) return;
    if (render && n >= start && n < end) {
      uint8_t row = (uint8_t)(n - start);
      uint16_t y_row = (MAM_START_ROW + row) * 10;
      checkWebRemote();
      display.drawLine(0, y_row + 4, MAM_SB_X - 4, y_row + 4, color);
      display.console = false;
    }
    n++;
    if (n >= end) stop = true;
    };

  // Wrap a long value into 50-char chunks and emit each chunk as a row.
  // Used for ESP firmware and (potentially) long core-PCB fields.
  // prefix is printed once at the start of the first chunk.
  auto emitWrapped = [&](uint16_t color, const char* prefix,
    const char* value, uint16_t cont_color = 0) {
      if (!value || value[0] == '\0') return;
      const size_t plen = prefix ? strlen(prefix) : 0;
      const size_t vlen = strlen(value);

      // If the whole "prefix + value" fits on one 50-char row, do it in one go.
      if (plen + vlen <= 50) {
        snprintf(buf, sizeof(buf), PSTR("%s%s"), prefix ? prefix : "", value);
        emitText(color, buf);
        return;
      }

      // Otherwise: emit prefix on its own line, then wrap the value.
      if (plen > 0) emitText(color, prefix);

      size_t pos = 0;
      while (pos < vlen && !stop) {
        size_t chunk = vlen - pos;
        if (chunk > 50) chunk = 50;
        memcpy(buf, value + pos, chunk);
        buf[chunk] = 0;
        emitText(cont_color ? cont_color : color, buf);
        pos += chunk;
      }
    };

  // ---- Header ----
  {
    int32_t v = (*mam_doc)[PSTR("jsonVersion")].as<int32_t>();
    if (v == 0) v = 1;
    snprintf(buf, sizeof(buf),
      PSTR("MUSIKANDMORE MDT - mam.json (FILE FORMAT: V%ld)"), (long)v);
    emitText(RED, buf);
    emitDivider(GREY3);
  }

  // ---- Customer ----
  emitText(RED, PSTR("CUSTOMER"));
  snprintf(buf, sizeof(buf), PSTR("No:      %s"), MAM_STR(PSTR("customerNumber")));  emitText(COLOR_SYSTEXT, buf);
  snprintf(buf, sizeof(buf), PSTR("Name:    %s"), MAM_STR(PSTR("customerName")));    emitText(COLOR_SYSTEXT, buf);
  snprintf(buf, sizeof(buf), PSTR("E-Mail:  %s"), MAM_STR(PSTR("customerEmail")));   emitText(COLOR_SYSTEXT, buf);
  snprintf(buf, sizeof(buf), PSTR("Phone:   %s"), MAM_STR(PSTR("customerPhone")));   emitText(COLOR_SYSTEXT, buf);
  snprintf(buf, sizeof(buf), PSTR("Address: %s"), MAM_STR(PSTR("customerAddress"))); emitText(COLOR_SYSTEXT, buf);
  snprintf(buf, sizeof(buf), PSTR("Bought:  %s"), MAM_STR(PSTR("purchaseDate")));    emitText(COLOR_SYSTEXT, buf);

  emitDivider(GREY3);
  {
    const char* sc = (*mam_doc)[PSTR("securityCode")] | "";
    if (strlen(sc) == 0) sc = (*mam_doc)[PSTR("secretCode")] | "";
    if (sc && strlen(sc) >= 4) {
      snprintf(buf, sizeof(buf), PSTR("SECURITY CODE: %s"), sc);
      emitText(COLOR_PITCHSMP, buf);
    }
    else {
      emitText(RED, PSTR("SECURITY CODE: not present"));
    }
  }
  emitDivider(GREY3);

  // ---- Device ----
  emitText(RED, PSTR("DEVICE"));
  snprintf(buf, sizeof(buf), PSTR("Serial:  %s"), MAM_STR(PSTR("serial"))); emitText(COLOR_SYSTEXT, buf);
  snprintf(buf, sizeof(buf), PSTR("Charge:  %s"), MAM_STR(PSTR("charge"))); emitText(COLOR_SYSTEXT, buf);
  emitDivider(GREY3);

  // ---- Display ----
  emitText(RED, PSTR("DISPLAY"));
  snprintf(buf, sizeof(buf), PSTR("Option:  %s"), MAM_STR(PSTR("displayOption"))); emitText(COLOR_SYSTEXT, buf);
  if ((*mam_doc)[PSTR("otherDisplay")].is<const char*>()) {
    snprintf(buf, sizeof(buf), PSTR("Other:   %s"), MAM_STR(PSTR("otherDisplay")));
    emitText(COLOR_SYSTEXT, buf);
  }
  snprintf(buf, sizeof(buf), PSTR("Note:    %s"), MAM_STR(PSTR("displayNote")));
  emitText(COLOR_SYSTEXT, buf);

  // ESP internal firmware (only shown when displayOption == 'ESP 7"')
  // The value may be up to 60 chars (full filename). Reuse emitWrapped()
  // so a long value wraps cleanly into 50-char chunks on the display.
  {
    const char* disp = (*mam_doc)[PSTR("displayOption")] | "";
    if (strcmp(disp, PSTR("ESP 7\"")) == 0) {
      const char* fw = (*mam_doc)[PSTR("espFirmware")] | "";
      if (fw && fw[0] != '\0') {
        emitWrapped(COLOR_PITCHSMP, PSTR("ESP FW:  "), fw);
      }
      else {
        emitText(GREY1, PSTR("ESP FW:  (not set)"));
      }
    }
  }
  emitDivider(GREY3);

  // ---- Core PCB ----
  // Field #4 ("Firmware-Version") may hold a full 60-char filename now.
  // The name is emitted via emitWrapped() so long entries wrap instead of
  // being truncated by the 50-char line buffer. All four entries use the
  // same code path, so nothing is special-cased by index — a short name
  // still lands on a single row.
  emitText(RED, PSTR("CORE PCB (4 components)"));
  {
    JsonArray core = (*mam_doc)[PSTR("coreFields")].as<JsonArray>();
    uint8_t idx = 1;
    for (JsonObject item : core) {
      char prefix[8];
      snprintf(prefix, sizeof(prefix), PSTR("%u. "), (unsigned)idx);

      const char* name = (const char*)(item[PSTR("name")] | "");
      emitWrapped(COLOR_SYSTEXT, prefix, name, COLOR_SYSTEXT);

      const char* serial = (const char*)(item[PSTR("serial")] | "");
      if (serial && serial[0] != '\0') {
        emitWrapped(GREY1, PSTR("   SN: "), serial, GREY1);
      }
      idx++;
    }
  }
  emitDivider(GREY3);

  // ---- Features ----
  emitText(RED, PSTR("OPTIONAL FEATURES"));
  {
    JsonObject feat = (*mam_doc)[PSTR("features")].as<JsonObject>();
    snprintf(buf, sizeof(buf), PSTR("LED-RINGS:%s  BUTTONS:%s  OLED:%s"),
      (bool)(feat[PSTR("ledRing")] | false) ? PSTR("[X]") : PSTR("[ ]"),
      (bool)(feat[PSTR("buttonInterface")] | false) ? PSTR("[X]") : PSTR("[ ]"),
      (bool)(feat[PSTR("oledDisplays")] | false) ? PSTR("[X]") : PSTR("[ ]"));
    emitText(COLOR_SYSTEXT, buf);
  }
  emitDivider(GREY3);

  // ---- Additional PCBs ----
  emitText(RED, PSTR("ADDITIONAL PCBs (max 3)"));
  {
    JsonArray pcbs = (*mam_doc)[PSTR("additionalPcbs")].as<JsonArray>();
    uint8_t idx = 1;
    for (JsonObject item : pcbs) {
      char prefix[8];
      snprintf(prefix, sizeof(prefix), PSTR("%u. "), (unsigned)idx);
      emitWrapped(COLOR_SYSTEXT, prefix, (const char*)(item[PSTR("name")] | ""), COLOR_SYSTEXT);
      emitWrapped(GREY1, PSTR("   Rev: "), (const char*)(item[PSTR("revision")] | ""), GREY1);
      emitWrapped(GREY1, PSTR("   SN:  "), (const char*)(item[PSTR("serial")] | ""), GREY1);
      idx++;
    }
  }
  emitDivider(GREY3);

  // ---- Enclosure parts ----
  emitText(RED, PSTR("ENCLOSURE PARTS (max 3)"));
  {
    JsonArray enc = (*mam_doc)[PSTR("enclosureParts")].as<JsonArray>();
    uint8_t idx = 1;
    for (JsonObject item : enc) {
      char prefix[8];
      snprintf(prefix, sizeof(prefix), PSTR("%u. "), (unsigned)idx);
      emitWrapped(COLOR_SYSTEXT, prefix, (const char*)(item[PSTR("name")] | ""), COLOR_SYSTEXT);
      emitWrapped(GREY1, PSTR("   Mat: "), (const char*)(item[PSTR("material")] | ""), GREY1);
      idx++;
    }
  }
  emitDivider(GREY3);

  // ---- Notes (newline-aware, skip-empty-chunks version) ----
  emitText(RED, PSTR("NOTES"));
  {
    const char* notes = (*mam_doc)[PSTR("notes")] | "";
    if (notes && strlen(notes) > 0) {
      size_t len = strlen(notes);
      size_t pos = 0;

      while (pos < len && !stop) {
        // Find the end of the current logical line (up to \n or \r)
        size_t lineEnd = pos;
        while (lineEnd < len && notes[lineEnd] != '\n' && notes[lineEnd] != '\r') {
          lineEnd++;
        }

        // Word-wrap this logical line into 50-char chunks
        size_t linePos = pos;
        while (linePos < lineEnd && !stop) {
          size_t remaining = lineEnd - linePos;
          size_t chunk = (remaining > 50) ? 50 : remaining;

          // Try to break at a word boundary
          if (chunk == 50) {
            size_t bp = linePos + 50;
            while (bp > linePos && notes[bp] != ' ' && notes[bp] != '\t') bp--;
            if (bp > linePos) chunk = bp - linePos;
          }

          memcpy(buf, notes + linePos, chunk);
          buf[chunk] = 0;

          // Trim trailing whitespace for display only
          size_t displayLen = chunk;
          while (displayLen > 0 && (buf[displayLen - 1] == ' ' || buf[displayLen - 1] == '\t')) {
            buf[displayLen - 1] = 0;
            displayLen--;
          }

          // Skip empty chunks — avoids ghost rows and keeps the row
          // counter aligned with what's actually visible
          if (displayLen > 0) {
            emitText(COLOR_SYSTEXT, buf);
          }

          // Advance by the FULL chunk size, not the trimmed one
          linePos += chunk;

          // Skip leading spaces for the next chunk
          while (linePos < lineEnd && (notes[linePos] == ' ' || notes[linePos] == '\t')) {
            linePos++;
          }
        }

        // Skip the newline sequence (\r, \n, or \r\n)
        pos = lineEnd;
        if (pos < len && notes[pos] == '\r') pos++;
        if (pos < len && notes[pos] == '\n') pos++;
      }
    }
    else {
      emitText(GREY1, PSTR("(no notes)"));
    }
  }
  emitDivider(GREY3);

  // ---- Checksum ----
  emitText(RED, PSTR("CHECKSUM VERIFICATION"));
  {
    uint32_t stored = (*mam_doc)[PSTR("checksum")].as<uint32_t>();
    uint32_t computed = mam_compute_crc();

    snprintf(buf, sizeof(buf), PSTR("Stored:   %08lX"), (unsigned long)stored);
    emitText(COLOR_SYSTEXT, buf);
    snprintf(buf, sizeof(buf), PSTR("Computed: %08lX"), (unsigned long)computed);
    emitText(COLOR_SYSTEXT, buf);
    if (stored == computed) {
      emitText(MIDDLEGREEN, PSTR("Status:   OK - data verified"));
    }
    else {
      emitText(RED, PSTR("Status:   MISMATCH!"));
      emitText(RED, PSTR("          File may be corrupted."));
    }
  }

  return n;
}


// =====================================================================
//  Scrollbar (incremental redraw)
// =====================================================================
FLASHMEM void mam_draw_scrollbar(bool force_full = false)
{
  const bool needs_scrollbar = (mam_total_lines > MAM_VISIBLE);

  if (!needs_scrollbar) {
    if (mam_sb_track_drawn) {
      checkWebRemote();
      display.fillRect(MAM_SB_X, MAM_SB_Y, MAM_SB_W, MAM_SB_H, COLOR_BACKGROUND);
      display.console = false;
      mam_sb_track_drawn = false;
      mam_sb_last_y = 0xFFFF;
      mam_sb_last_h = 0;
    }
    return;
  }

  if (!mam_sb_track_drawn || force_full) {
    checkWebRemote();
    display.fillRect(MAM_SB_X, MAM_SB_Y, MAM_SB_W, MAM_SB_H, GREY2);
    display.console = false;
    mam_sb_track_drawn = true;
    mam_sb_last_y = 0xFFFF;
    mam_sb_last_h = 0;
  }

  uint16_t thumb_h = (uint16_t)((uint32_t)MAM_SB_H * MAM_VISIBLE / mam_total_lines);
  if (thumb_h < 10) thumb_h = 10;

  const uint16_t max_scroll = mam_total_lines - MAM_VISIBLE;
  uint16_t thumb_y = 0;
  if (max_scroll > 0)
    thumb_y = (uint16_t)((uint32_t)mam_scroll_pos *
      (MAM_SB_H - thumb_h) / max_scroll);

  if (!force_full && thumb_y == mam_sb_last_y && thumb_h == mam_sb_last_h)
    return;

  if (mam_sb_last_y != 0xFFFF) {
    checkWebRemote();
    display.fillRect(MAM_SB_X, MAM_SB_Y + mam_sb_last_y, MAM_SB_W, mam_sb_last_h, GREY2);
    display.console = false;
  }
  checkWebRemote();
  display.fillRect(MAM_SB_X, MAM_SB_Y + thumb_y, MAM_SB_W, thumb_h, COLOR_SYSTEXT);
  display.console = false;

  mam_sb_last_y = thumb_y;
  mam_sb_last_h = thumb_h;
}


// =====================================================================
//  Error screen
// =====================================================================
FLASHMEM void mam_show_error(const char* msg)
{
  checkWebRemote();
  display.fillScreen(COLOR_BACKGROUND);

  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
  setCursor_textGrid_small(0, 1);
  display.print(F("MAM INFO"));

  display.setTextSize(2);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(0, 4);
  display.print(F("!! ERROR !!"));

  display.setTextSize(1);
  display.setTextColor(RED, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 8);
  display.print(msg);

  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 11);
  display.print(F("Expected file:"));
  display.setTextColor(COLOR_PITCHSMP, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 12);
  display.print(F("/mam.json (in SD root)"));

  display.setTextColor(GREY1, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 15);
  display.print(F("Please check:"));
  setCursor_textGrid_small(2, 16);
  display.print(F("- SD card inserted & readable"));
  setCursor_textGrid_small(2, 17);
  display.print(F("- mam.json placed in root dir"));
  setCursor_textGrid_small(2, 18);
  display.print(F("- Filename all lowercase"));

  display.setTextColor(MIDDLEGREEN, COLOR_BACKGROUND);
  setCursor_textGrid_small(2, 21);
  display.print(F("Press ENC_R to retry"));

  display.setTextSize(2);
  display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
}


// =====================================================================
//  Main UI function
// =====================================================================
FLASHMEM void UI_func_mam_info(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    encoderDir[ENC_R].reset();
    mam_scroll_pos = 0;
    mam_total_lines = 0;
    mam_mode = 0;
    mam_needs_redraw = true;
    memset(mam_error_msg, 0, sizeof(mam_error_msg));

    mam_sb_track_drawn = false;
    mam_sb_last_y = 0xFFFF;
    mam_sb_last_h = 0;

    helptext_l(back_text);
    helptext_r(F("< > SCROLL"));

    // Safety: free any leftover document
    if (mam_doc) {
      delete mam_doc;
      mam_doc = nullptr;
    }

    // ---- Open file ----
    File f = SD.open(PSTR("/mam.json"), FILE_READ);
    if (!f) {
      mam_mode = 2;
      strncpy(mam_error_msg, PSTR("File /mam.json not found!"),
        sizeof(mam_error_msg) - 1);
      mam_show_error(mam_error_msg);
      helptext_r(F("RETRY"));
      return;
    }

    size_t file_size = f.size();
    if (file_size == 0) {
      f.close();
      mam_mode = 2;
      strncpy(mam_error_msg, PSTR("File /mam.json is empty!"),
        sizeof(mam_error_msg) - 1);
      mam_show_error(mam_error_msg);
      helptext_r(F("RETRY"));
      return;
    }

    if (file_size > 16384) {
      f.close();
      mam_mode = 2;
      snprintf(mam_error_msg, sizeof(mam_error_msg),
        PSTR("File too big: %u bytes (max 16384)"), (unsigned)file_size);
      mam_show_error(mam_error_msg);
      helptext_r(F("RETRY"));
      return;
    }

    // ---- Allocate JSON doc (freed in FUNC_close) ----
    mam_doc = new DynamicJsonDocument(6144);
    if (!mam_doc) {
      f.close();
      mam_mode = 2;
      strncpy(mam_error_msg, PSTR("Out of memory!"),
        sizeof(mam_error_msg) - 1);
      mam_show_error(mam_error_msg);
      helptext_r(F("RETRY"));
      return;
    }

    DeserializationError err = deserializeJson(*mam_doc, f);
    f.close();

    if (err) {
      mam_mode = 2;
      snprintf(mam_error_msg, sizeof(mam_error_msg),
        PSTR("JSON error: %s"), err.c_str());
      mam_show_error(mam_error_msg);
      helptext_r(F("RETRY"));
      return;
    }

    // ---- Header ----
    display.fillScreen(COLOR_BACKGROUND);
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    setCursor_textGrid_small(0, 1);
    display.print(F("MAM INFO"));

    // ---- Count items (render=false, count=0 → walks entire list) ----
    mam_total_lines = mam_walk(false, 0, 0);

    // ---- Render first page ----
    display.setTextSize(1);
    mam_walk(true, 0, MAM_VISIBLE);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    // ---- Scrollbar ----
    mam_draw_scrollbar(true);
    mam_mode = 1;

    {
      const char* security_code = (*mam_doc)[PSTR("securityCode")] | "";
      if (strlen(security_code) == 0)
        security_code = (*mam_doc)[PSTR("secretCode")] | "";
#if defined OLED_DISPLAYS
      bool security_present = (security_code && strlen(security_code) >= 4);
#endif

#if defined OLED_DISPLAYS
      if (security_present)
        mam_show_code_on_right_oled(security_code);
      else
        mam_clear_right_oled();
#endif
    }
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    // ---- Error state ----
    if (mam_mode == 2) {
      helptext_r(F("RETRY"));
      if (LCDML.BT_checkEnter()) LCDML.FUNC_setup();
      return;
    }
    if (mam_mode != 1) return;

    // ---- Scroll input ----
    const EncoderEvents e = getEncoderEvents(ENC_R);
    const uint16_t max_scroll = (mam_total_lines > MAM_VISIBLE)
      ? (mam_total_lines - MAM_VISIBLE) : 0;

    if (e.turned) {
      uint16_t new_pos = mam_scroll_pos;
      if (e.down)
        new_pos = (new_pos < max_scroll) ? (new_pos + 1) : max_scroll;
      else
        new_pos = (new_pos > 0) ? (new_pos - 1) : 0;

      if (new_pos != mam_scroll_pos) {
        mam_scroll_pos = new_pos;
        mam_needs_redraw = true;
      }
    }

    if (!mam_needs_redraw) return;
    mam_needs_redraw = false;

    // 1) Clear content area
    checkWebRemote();
    display.fillRect(0, MAM_START_ROW * 10, MAM_SB_X,
      MAM_VISIBLE * 10 + 2, COLOR_BACKGROUND);
    display.console = false;

    // 2) Re-render visible portion
    display.setTextSize(1);
    mam_walk(true, mam_scroll_pos, MAM_VISIBLE);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);

    // 3) Scrollbar
    mam_draw_scrollbar(false);
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {
#if defined OLED_DISPLAYS
    mam_clear_right_oled();
#endif
    // Free the JSON document — returns memory to the heap
    if (mam_doc) {
      delete mam_doc;
      mam_doc = nullptr;
    }

    mam_sb_track_drawn = false;
    mam_sb_last_y = 0xFFFF;
    mam_sb_last_h = 0;

    encoderDir[ENC_R].reset();
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#undef MAM_STR

#else
FLASHMEM void UI_func_mam_info(uint8_t param)
{
  if (LCDML.FUNC_setup()) // ****** SETUP *********
  {
    ;
  }

  if (LCDML.FUNC_loop()) // ****** LOOP *********
  {
    ;
  }

  if (LCDML.FUNC_close()) // ****** STABLE END *********
  {

    encoderDir[ENC_R].reset();
    display.setTextSize(2);
    display.setTextColor(COLOR_SYSTEXT, COLOR_BACKGROUND);
    display.fillScreen(COLOR_BACKGROUND);
  }
}

#endif

#include "ambient/ambient_garden_impl.h"
#include "synth_drums/synth_drums_page.h"
#include "lxr_drums/lxrdrums_page.h"
#include "plugins/plugins_page.h"

// MIDI CC -> instrument parameters, auto-learn, the MIDI MAPPINGS page.
// The parameter list is midi_cc_params.h.
#include "midi_cc_mapping.h"

// A controller's preset step on the Analog Synths page's presets (My Kontrol's
// preset buttons): the ANALOG (trio: TRIO) instance's preset index + dir,
// applied, the page's editors redrawn if it is open (as a MIDI CC preset
// change); the preset's name.
FLASHMEM const char* as_preset_step(uint8_t inst, bool trio, int dir)
{
  if (inst >= (trio ? NUM_TRIO_INST : NUM_ANALOG_INST))
    return nullptr;
  const uint8_t count = trio ? TRIO_NPRESETS : ANALOG_NPRESETS;
  uint8_t& idx = trio ? as_trio_preset_idx[inst] : as_analog_preset_idx[inst];
  idx = (uint8_t)((idx + count + dir % count) % count);
  if (trio)
    as_apply_trio_preset(inst, idx);
  else
    as_apply_analog_preset(inst, idx);
  scc_full_redraw = true;
  return trio ? TRIO_PRESETS[idx].name : ANALOG_PRESETS[idx].name;
}

// NEW_INTERFACE: the alternative, track centred user interface. It edits
// the instruments through the parameter table of midi_cc_mapping.h (static
// to this file), so it is included here, after it.
#include "new_ui.h"

bool ui_screensaver_running(void)
{
  const uint8_t id = LCDML.FUNC_getID(); // 0xff: the menu
  return id != 0xff && id == page_id(mFunc_screensaver);
}

