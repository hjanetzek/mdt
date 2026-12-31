/*
   MicroDexed

   MicroDexed is a port of the Dexed sound engine
   (https://github.com/asb2m10/dexed) for the Teensy-3.5/3.6/4.x with audio shield.
   Dexed ist heavily based on https://github.com/google/music-synthesizer-for-android

   (c)2018-2021 H. Wirtz <wirtz@parasitstudio.de>
   (c)2021-2026 H. Wirtz <wirtz@parasitstudio.de>, M. Koslowski <positionhigh@gmx.de>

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

#include "config.h"
#include "synth_dexed.h"

#ifndef DEXED_SYSEX_H_INCLUDED
#define DEXED_SYSEX_H_INCLUDED

bool load_sd_song_arranger_json(uint8_t number);
bool save_sd_song_arranger_json(uint8_t number);

extern uint8_t sd_card_internal;
extern AudioSynthDexed* MicroDexed[NUM_DEXED];
extern void show_patch(uint8_t instance_id);

extern void send_sysex_voice(uint8_t midi_channel, uint8_t* data);

extern uint8_t bank;
extern uint8_t voice;
extern uint8_t ui_state;
extern uint8_t ui_main_state;
extern config_t configuration;
extern uint32_t crc32(byte* calc_start, uint16_t calc_bytes);
extern void set_fx_params(void);
extern void set_voiceconfig_params(uint8_t instance_id);
extern void set_sys_params(void);
extern void set_epiano_params(void);

bool check_sd_performance_exists(uint8_t number);
bool check_sd_braids_patch_exists(uint8_t number);
void get_sd_performance_name_json(uint8_t number);

bool load_sd_voice(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);
bool save_sd_voice(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id);
bool get_sd_voice(File sysex, uint8_t voice_number, uint8_t* data);
bool put_sd_voice(File sysex, uint8_t voice_number, uint8_t* data);
bool save_sd_bank(const char* bank_filename, uint8_t* data);

bool load_sd_voiceconfig_json(uint8_t vc, uint8_t instance_id);
bool save_sd_voiceconfig_json(uint8_t vc, uint8_t instance_id);

bool load_sd_fx_json(uint8_t fx);
bool save_sd_fx_json(uint8_t fx);

bool load_sd_sys_json(void);
bool save_sd_sys_json(void);

bool load_sd_performance_json(uint8_t p);
bool save_sd_performance_json(uint8_t p);

#if defined COMPILE_FOR_PSRAM
bool load_sd_multisample_presets_json(uint8_t p);
bool save_sd_multisample_presets_json(uint8_t p);
#endif

bool check_performance_directory(uint8_t seq_number);

bool get_sd_data(File sysex, uint8_t format, uint8_t* conf);
bool write_sd_data(File sysex, uint8_t format, uint8_t* data, uint16_t len);

bool get_bank_name(uint8_t p, uint8_t b, char* bank_name);
bool get_voice_name(uint8_t p, uint8_t b, uint8_t v, char* voice_name);

uint8_t calc_checksum(uint8_t* data, uint16_t len);
void strip_extension(const char* s, char* target, uint8_t len);

void string_toupper(char* s);

int compare_files_by_name(storage_file_s a, storage_file_s b);

bool load_sd_seq_fx_inst_json(uint8_t number);
bool save_sd_seq_fx_inst_json(uint8_t number);
bool load_sd_seq_fx_cmd_json(uint8_t number);
bool save_sd_seq_fx_cmd_json(uint8_t number);
bool load_sd_seq_fx_val_json(uint8_t number);
bool save_sd_seq_fx_val_json(uint8_t number);

bool load_sd_trio_json(uint8_t number);
bool save_sd_trio_json(uint8_t number);
// the engines left out of the setup (engines.json: {"disabled": ["DX3", ..]},
// by short name, engines.h); without the file: all enabled (false)
bool load_sd_engines_json(uint8_t number);
bool save_sd_engines_json(uint8_t number);
#ifdef SYNTH_PLUGINS
// the synth plugin slots with the performance (plugins.json): per slot the
// plugin's name, its parameters by name, MIDI channel, volume and sends.
// Loading switches the slots; without the file: all empty (false)
bool load_sd_plugins_json(uint8_t number);
bool save_sd_plugins_json(uint8_t number);
// upstream's vintage.json into the plugin slots (all: every engine in it,
// else the ones on a MIDI channel or in the song): the engines imported, -1: none
int load_sd_vintage_json(uint8_t number, bool all);
#endif
bool load_sd_analog_json(uint8_t number);
bool save_sd_analog_json(uint8_t number);
#ifdef LXR_DRUMS
// LXR Drums: the kit with the performance (lxrdrums.json: the kit, its
// engines, the morph kit, sends, mixer, the note voice), and as LXR kit
// files (.snd: 8 byte name, the sound parameters, the engine block)
extern char lxrdrums_kit_name[9];
bool load_sd_lxrdrums_json(uint8_t number);
bool save_sd_lxrdrums_json(uint8_t number);
bool load_sd_lxrdrums_snd(const char* path);
bool save_sd_lxrdrums_snd(const char* path);
// kit slots 0..99 in banks: /LXRKITS (the user bank, 0) and its folders
// (sorted by name), NN-NAME.snd, named as the LXR names its kits (NN, then up
// to 5 characters of the kit name), so LXR kits and project folders can be
// copied in. A kit is bank * LXRDRUMS_KIT_SLOTS + slot (-1: none).
#define LXRDRUMS_KIT_SLOTS 100
#define LXRDRUMS_KIT_BANKS 16
void scan_sd_lxrdrums_banks(void);  // again: the banks and their kits
uint8_t get_sd_lxrdrums_bank_count(void);
const char* get_sd_lxrdrums_bank_name(uint8_t bank);  // the user bank: "USER"
int16_t find_sd_lxrdrums_bank(const char* folder);    // "": the user bank; -1: none
bool sd_lxrdrums_kit_exists(int16_t kit);
int16_t next_sd_lxrdrums_kit(int16_t kit, int8_t dir);  // the next existing kit, -1: none
bool find_sd_lxrdrums_slot(int16_t kit, char* path, size_t size);
bool get_sd_lxrdrums_slot_name(int16_t kit, char* name);  // name: 9 bytes
bool load_sd_lxrdrums_slot(int16_t kit);
bool save_sd_lxrdrums_slot(int16_t kit);
// the morph kit: a kit, -1 none (saved with the performance)
extern int16_t lxrdrums_morph_slot;
extern char lxrdrums_morph_name[9];
bool load_sd_lxrdrums_morph_slot(int16_t kit);
#endif

#endif
