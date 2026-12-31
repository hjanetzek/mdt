/*
   MicroDexed

   MicroDexed is a port of the Dexed sound engine
   (https://github.com/asb2m10/dexed) for the Teensy-3.5/3.6/4.x with audio shield.
   Dexed ist heavily based on https://github.com/google/music-synthesizer-for-android

   (c)2018-2021 H. Wirtz <wirtz@parasitstudio.de>
   (c)2021      H. Wirtz <wirtz@parasitstudio.de>, M. Koslowski <positionhigh@gmx.de>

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

#include <Arduino.h>
#include "config.h"
#include <Wire.h>
#include <SD.h>
#include <ArduinoJson.h>
#include <TeensyTimerTool.h>
using namespace TeensyTimerTool;
#include "dexed_sd.h"
#include "synth_dexed.h"
#include "microsynth.h"
#include "braids.h"
#include "touch.h"
#include "noisemaker.h"

#include "analog/trio.h"
#include "analog/analog.h"

#if NUM_DRUMS > 0
#include "drums.h"
extern void set_drums_volume(float vol);
extern drum_config_t drum_config[];
extern CustomSample customSamples[NUM_CUSTOM_SAMPLES];
extern custom_midi_map_t custom_midi_map[NUM_CUSTOM_MIDI_MAPPINGS];
extern voice_group_config_t sample_voice_group_config[NUM_VOICE_GROUPS];
extern void init_default_sample_voice_group_config();
#endif

#ifdef COMPILE_FOR_PSRAM
extern void load_custom_samples_to_psram();
extern void unload_all_custom_samples();
#endif

extern sdcard_t sdcard_infos;
extern fm_t fm;

extern char g_voice_name[NUM_DEXED][VOICE_NAME_LEN];
extern char g_bank_name[NUM_DEXED][BANK_NAME_LEN];
extern void init_MIDI_send_CC(void);
extern void check_configuration_dexed(uint8_t instance_id);
extern void check_configuration_performance(void);
extern void check_configuration_fx(void);
extern void check_configuration_epiano(void);

extern void loadDexedOrigADSR(int instance);

extern microsynth_t microsynth[NUM_MICROSYNTH];

extern braids_t braids_osc;
extern trio_t   trio_osc[NUM_TRIO_INST];
extern analog_t analog_osc[NUM_ANALOG_INST];
extern void as_apply_trio_preset(uint8_t inst, uint8_t idx);     // UI.cpp
extern void as_apply_analog_preset(uint8_t inst, uint8_t idx);

extern uint8_t GAMEPAD_UP_0;
extern uint8_t GAMEPAD_UP_1;
extern uint8_t GAMEPAD_UP_BUTTONS;

extern uint8_t GAMEPAD_DOWN_0;
extern uint8_t GAMEPAD_DOWN_1;
extern uint8_t GAMEPAD_DOWN_BUTTONS;

extern uint8_t GAMEPAD_RIGHT_0;
extern uint8_t GAMEPAD_RIGHT_1;
extern uint8_t GAMEPAD_RIGHT_BUTTONS;

extern uint8_t GAMEPAD_LEFT_0;
extern uint8_t GAMEPAD_LEFT_1;
extern uint8_t GAMEPAD_LEFT_BUTTONS;

extern uint32_t GAMEPAD_SELECT;
extern uint32_t GAMEPAD_START;
extern uint32_t GAMEPAD_BUTTON_A;
extern uint32_t GAMEPAD_BUTTON_B;

#include "sequencer.h"
extern PeriodicTimer sequencer_timer;
extern void sequencer();
extern sequencer_t seq;

extern uint8_t drum_midi_channel;
extern uint8_t slices_midi_channel;
extern uint8_t synth_drums_midi_channel;
#include "synth_drums/synth_drums.h"
#include "synth_drums/synth_drums_glue.h"

extern float midi_volume_transform(uint8_t midi_amp);
extern void set_sample_pitch(uint8_t sample, float playbackspeed);
extern void set_sample_p_offset(uint8_t sample, float s_offset);
extern void set_sample_pan(uint8_t sample, float s_pan);
extern void set_sample_vol_max(uint8_t sample, float s_max);
extern void set_sample_reverb_send(uint8_t sample, float s_reverb);

extern void set_sample_filter_mode(uint8_t sample, uint8_t s_filter_mode);
extern void set_sample_filter_freq(uint8_t sample, float s_filter_freq);
extern void set_sample_filter_q(uint8_t sample, float s_filter_q);

extern void set_sample_delay1(uint8_t sample, float s_delay1);
extern void set_sample_delay2(uint8_t sample, float s_delay2);

extern void handleStop(void);
extern void handleStart(void);
extern void dac_mute(void);
extern void dac_unmute(void);
extern void check_configuration_sys(void);
extern uint8_t get_sample_note(uint8_t sample);
extern float get_sample_pitch(uint8_t sample);
extern float get_sample_p_offset(uint8_t sample);
extern float get_sample_pan(uint8_t sample);
extern float get_sample_vol_max(uint8_t sample);
extern float get_sample_reverb_send(uint8_t sample);
extern uint8_t get_sample_filter_mode(uint8_t sample);
extern float get_sample_filter_freq(uint8_t sample);
extern float get_sample_filter_q(uint8_t sample);

extern float get_sample_delay1(uint8_t sample);
extern float get_sample_delay2(uint8_t sample);

extern uint8_t get_sample_env_attack(uint8_t sample);
extern uint8_t get_sample_env_hold(uint8_t sample);
extern uint8_t get_sample_env_decay(uint8_t sample);
extern uint8_t get_sample_env_sustain(uint8_t sample);
extern uint8_t get_sample_env_release(uint8_t sample);
extern void set_sample_env_attack(uint8_t sample, uint8_t value);
extern void set_sample_env_hold(uint8_t sample, uint8_t value);
extern void set_sample_env_decay(uint8_t sample, uint8_t value);
extern void set_sample_env_sustain(uint8_t sample, uint8_t value);
extern void set_sample_env_release(uint8_t sample, uint8_t value);

extern multisample_t msp[NUM_MULTISAMPLES];
extern multisample_zone_t msz[NUM_MULTISAMPLES][NUM_MULTISAMPLE_ZONES];

extern bool sidechain_active;
extern uint8_t sidechain_sample_number;
extern int sidechain_speed;
extern uint8_t sidechain_steps;

File json;
char filename[CONFIG_FILENAME_LEN];
const char* sError = "*ERROR*";
// Single shared JSON document in BSS — all load/save functions are sequential so one instance is safe.

#if defined COMPILE_FOR_PROGMEM
static StaticJsonDocument<JSON_BUFFER_SIZE> g_json_doc;
#elif defined COMPILE_FOR_PSRAM
// the PSRAM: only loading and saving use it, the RAM2 is short
static StaticJsonDocument<JSON_BUFFER_SIZE> EXTMEM g_json_doc;
#else
static StaticJsonDocument<JSON_BUFFER_SIZE> DMAMEM g_json_doc; //phtodo
#endif

// the sequencer's project is part of the performance (unified_seq_io_sd.cpp)
void useq_performance_save(uint8_t number);   // writes /PERFORMANCE/<n>/useq.txt
void useq_performance_load(uint8_t number);   // reads it, or imports the old sequencers' data
extern uint8_t useq_step_preview_mode;          // unified_seq_ui.cpp: MORE / STEP PREVIEW
void useq_patt_forget_preview();                // unified_seq_ui_patt.cpp: a new project, no hand-picked preview sounds

/******************************************************************************
   SD BANK/VOICE LOADING
 ******************************************************************************/

FLASHMEM bool load_sd_voice(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id)
{
#ifdef DEBUG
  LOG.printf("load voice, bank [%d] - voice [%d]\n", b, v + 1);
#endif
  p = constrain(p, 0, DEXED_POOLS - 1);
  v = constrain(v, 0, MAX_VOICES - 1);
  b = constrain(b, 0, MAX_BANKS - 1);

  if (sd_card_internal > 0)
  {
    File sysex_dir;
    char bankdir[FILENAME_LEN];
    char bank_name[BANK_NAME_LEN];
    char voice_name[VOICE_NAME_LEN];
    uint8_t data[128];

    sprintf(bankdir, PSTR("/%s/%d/%d"), DEXED_CONFIG_PATH, p, b);

    sysex_dir = SD.open(bankdir);
    if (!sysex_dir)
    {
      strcpy(g_bank_name[instance_id], sError);
      strcpy(g_voice_name[instance_id], sError);

#ifdef DEBUG
      LOG.print(F("E : Cannot open "));
      LOG.print(bankdir);
      LOG.println(F(" on SD."));
#endif
      return (false);
    }

    File entry;
    do
    {
      entry = sysex_dir.openNextFile();
    } while (entry.isDirectory());

    if (entry.isDirectory())
    {
      entry.close();
      sysex_dir.close();
      strcpy(g_bank_name[instance_id], sError);
      strcpy(g_voice_name[instance_id], sError);
      return (false);
    }

    strip_extension(entry.name(), bank_name, BANK_NAME_LEN);
    string_toupper(bank_name);
    strcpy(g_bank_name[instance_id], bank_name);
#ifdef DEBUG
    char filename[FILENAME_LEN + 5];
    sprintf(filename, "/%s/%d/%d/%s.syx", DEXED_CONFIG_PATH, p, b, bank_name);
    LOG.print(F("Loading voice from "));
    LOG.print(filename);
    LOG.print(F(" bank:["));
    LOG.print(g_bank_name[instance_id]);
    LOG.println(F("]"));
#endif
    // search voice name
    memset(voice_name, '\0', VOICE_NAME_LEN);
    entry.seek(124 + (v * 128));
    entry.read(voice_name, min(VOICE_NAME_LEN, 10));
    string_toupper(voice_name);
    strcpy(g_voice_name[instance_id], voice_name);

    if (get_sd_voice(entry, v, data))
    {
#ifdef DEBUG
      LOG.print(F("get_sd_voice:["));
      LOG.print(g_voice_name[instance_id]);
      LOG.println(F("]"));
#endif
      uint8_t tmp_data[156];
      bool ret = MicroDexed[instance_id]->decodeVoice(tmp_data, data);
      MicroDexed[instance_id]->loadVoiceParameters(tmp_data);
#ifdef DEBUG
      show_patch(instance_id);
#endif

      entry.close();
      sysex_dir.close();
      MicroDexed[instance_id]->setTranspose(configuration.dexed[instance_id].transpose);
      configuration.dexed[instance_id].pool = p;
      configuration.dexed[instance_id].bank = b;
      configuration.dexed[instance_id].voice = v;

      uint8_t data_copy[156];
      MicroDexed[instance_id]->getVoiceData(data_copy);
      if (configuration.sys.send_sysex_on_voice_change) {
        send_sysex_voice(configuration.dexed[instance_id].midi_channel, data_copy);
      }
      if (configuration.sys.send_midi_cc) {
        init_MIDI_send_CC();
      }
      loadDexedOrigADSR(instance_id);
      return (ret);
    }
    else
    {
      strcpy(g_voice_name[instance_id], sError);
#ifdef DEBUG
      LOG.println(F("E : Cannot load voice data"));
#endif
    }
    entry.close();
    sysex_dir.close();

    return true;
  }

  strcpy(g_bank_name[instance_id], sError);
  strcpy(g_voice_name[instance_id], sError);
  return false;
}

FLASHMEM bool save_sd_voice(uint8_t p, uint8_t b, uint8_t v, uint8_t instance_id)
{
#ifdef DEBUG
  LOG.printf("save_sd_voice, b:%d - d:%d\n", b, v);
#endif
  p = constrain(p, 0, DEXED_POOLS - 1);
  v = constrain(v, 0, MAX_VOICES - 1);
  b = constrain(b, 0, MAX_BANKS - 1);

  if (sd_card_internal > 0)
  {
    File sysex;
    char filename[FILENAME_LEN];
    uint8_t data[128];

    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%d/%s.syx"), DEXED_CONFIG_PATH, p, b, g_bank_name[instance_id]);

    sysex = SD.open(filename, FILE_WRITE);
    if (!sysex)
    {
#ifdef DEBUG
      LOG.print(F("E : Cannot open "));
      LOG.print(filename);
      LOG.println(F(" on SD."));
#endif
      return (false);
    }

    MicroDexed[instance_id]->encodeVoice(data);

    if (put_sd_voice(sysex, v, data))
    {
#ifdef DEBUG
      LOG.print(F("Saving voice to "));
      LOG.print(filename);
      LOG.print(F(" ["));
      LOG.print(g_voice_name[instance_id]);
      LOG.println(F("]"));
#endif
      sysex.close();

      return (true);
    }
#ifdef DEBUG
    else
      LOG.println(F("E : Cannot load voice data"));
#endif
    sysex.close();
  }

  return (false);
}

FLASHMEM bool get_sd_voice(File sysex, uint8_t voice_number, uint8_t* data)
{
  int32_t bulk_checksum_calc = 0;
  int8_t bulk_checksum;

  if (sysex.size() != 4104) // check sysex size
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx file size wrong."));
#endif
    return (false);
  }

  sysex.seek(0);
  if (sysex.read() != 0xf0) // check sysex start-byte
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx start byte not found."));
#endif
    return (false);
  }
  if (sysex.read() != 0x43) // check sysex vendor is Yamaha
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx vendor not Yamaha."));
#endif
    return (false);
  }
  sysex.seek(4103);
  if (sysex.read() != 0xf7) // check sysex end-byte
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx end byte not found."));
#endif
    return (false);
  }
  sysex.seek(3);
  if (sysex.read() != 0x09) // check for sysex type (0x09=32 voices)
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx type not 32 voices."));
#endif
    return (false);
  }
  sysex.seek(4102); // Bulk checksum
  bulk_checksum = sysex.read();

  sysex.seek(6); // start of bulk data
  for (int n = 0; n < 4096; n++)
  {
    uint8_t d = sysex.read();
    if (n >= voice_number * 128 && n < (voice_number + 1) * 128)
      data[n - (voice_number * 128)] = d;
    bulk_checksum_calc -= d;
  }
  bulk_checksum_calc &= 0x7f;

#ifdef DEBUG
  LOG.print(F("Bulk checksum : 0x"));
  LOG.print(bulk_checksum_calc, HEX);
  LOG.print(F(" [0x"));
  LOG.print(bulk_checksum, HEX);
  LOG.println(F("]"));
#endif

  if (bulk_checksum_calc != bulk_checksum)
  {
#ifdef DEBUG
    LOG.print(F("E : Bulk checksum mismatch : 0x"));

    LOG.print(bulk_checksum_calc, HEX);
    LOG.print(F(" != 0x"));
    LOG.println(bulk_checksum, HEX);
#endif
    return (false);
  }

  // MicroDexed[0]->resetRenderTimeMax(); // necessary?

  return (true);
}

FLASHMEM bool put_sd_voice(File sysex, uint8_t voice_number, uint8_t* data)
{
  int32_t bulk_checksum_calc = 0;

  if (!sysex) return false; // Check file is valid


  // Check if file is writable
  if (sysex.size() != 4104) {
    return false;
  }

  sysex.seek(0);

  if (sysex.size() != 4104) // check sysex size
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx file size wrong."));
#endif
    return (false);
  }
  if (sysex.read() != 0xf0) // check sysex start-byte
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx start byte not found."));
#endif
    return (false);
  }
  if (sysex.read() != 0x43) // check sysex vendor is Yamaha
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx vendor not Yamaha."));
#endif
    return (false);
  }
  sysex.seek(4103);
  if (sysex.read() != 0xf7) // check sysex end-byte
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx end byte not found."));
#endif
    return (false);
  }
  sysex.seek(3);
  if (sysex.read() != 0x09) // check for sysex type (0x09=32 voices)
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx type not 32 voices."));
#endif
    return (false);
  }

  sysex.seek(6 + (voice_number * 128));
  sysex.write(data, 128);

  // checksum calculation
  sysex.seek(6); // start of bulk data
  for (int n = 0; n < 4096; n++)
  {
    uint8_t d = sysex.read();
    bulk_checksum_calc -= d;
  }
  sysex.seek(4102); // Bulk checksum
  sysex.write(bulk_checksum_calc & 0x7f);

#ifdef DEBUG
  LOG.print(F("Bulk checksum : 0x"));
  LOG.println(bulk_checksum_calc & 0x7f, HEX);
#endif

  return (true);
}

extern uint8_t sysex_pool_number;
extern uint8_t sysex_bank_number;

FLASHMEM bool save_sd_bank(const char* bank_filename, uint8_t* data)
{
  char tmp[30];
  char tmp2[35];
  //int bank_number;
  File root, entry;

  if (sd_card_internal > 0)
  {
#ifdef DEBUG
    LOG.print(F("Trying so store "));
    LOG.print(bank_filename);
    LOG.println(F("."));
#endif

    // first remove old bank => find the bank number
    //sscanf(bank_filename, "/%s/%d/%s", tmp, &bank_number, tmp2);
    //snprintf(tmp, sizeof(tmp), "/%s/%d", DEXED_CONFIG_PATH, bank_number);

    snprintf(tmp, sizeof(tmp), PSTR("/%s/%d/%d"), DEXED_CONFIG_PATH, sysex_pool_number, sysex_bank_number);
    if (!SD.exists(tmp))
      SD.mkdir(tmp);            // a free bank has no folder yet
    root = SD.open(tmp);
    while (42 == 42)
    {
      entry = root.openNextFile();
      if (entry)
      {
        if (!entry.isDirectory())
        {
#ifdef DEBUG
          LOG.print(F("Removing "));
          LOG.print(tmp);
          LOG.print(F("/"));
          LOG.println(entry.name());
#endif
          //snprintf(tmp2, sizeof(tmp2), "/%s/%s/%s", DEXED_CONFIG_PATH, tmp, entry.name());
          snprintf(tmp2, sizeof(tmp2), PSTR("%s/%s"), tmp, entry.name());
          entry.close();
#ifdef DEBUG
          LOG.printf("Remove file %s\n", tmp2);
#else
          bool r = SD.remove(tmp2);
          if (r == false)
          {
            LOG.print(F("E: cannot remove "));
            LOG.print(tmp2);
            LOG.println(F("."));
          }
#endif
          break;
        }
      }
      else
      {
        break;
      }
    }
    root.close();

    // store new bank at /DEXED/pool/bank/bank_name.syx
#ifdef DEBUG
    LOG.print(F("Storing bank as "));
    LOG.print(bank_filename);
    LOG.print(F("..."));
#endif

    snprintf(tmp, sizeof(tmp), PSTR("/%s/%d/%d/%s"), DEXED_CONFIG_PATH, sysex_pool_number, sysex_bank_number, bank_filename);
    root = SD.open(tmp, FILE_WRITE);
    // root = SD.open(bank_filename, FILE_WRITE);
    if (!root)
      return (false);

    const bool written = root.write(data, 4104) == 4104;
    root.close();
    if (!written)
      return (false);
#ifdef DEBUG
    LOG.println(F(" done."));
#endif
  }
  else
    return (false);

  return (true);
}

/******************************************************************************
   DRUM ENVELOPES
 ******************************************************************************/


FLASHMEM bool load_sd_envelopes_json(uint8_t number)
{
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, ENVELOPES_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load

      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);
        json.close();

        for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
        {

          set_sample_env_attack(i, data_json[PSTR("env_attack")][i]);

          if (data_json[PSTR("env_hold")][i] == 0 && data_json[PSTR("env_decay")][i] == 0)
          {
            set_sample_env_hold(i, 50);
            set_sample_env_decay(i, 60);
          }
          else
          {
            set_sample_env_hold(i, data_json[PSTR("env_hold")][i]);
            set_sample_env_decay(i, data_json[PSTR("env_decay")][i]);
          }
          set_sample_env_sustain(i, data_json[PSTR("env_sus")][i]);
          set_sample_env_release(i, data_json[PSTR("env_rel")][i]);
        }

        return (true);
      }
    }
    else
    {

      for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
      {
        set_sample_env_attack(i, 0);
        set_sample_env_hold(i, 50);
        set_sample_env_decay(i, 60);
        set_sample_env_sustain(i, 50);
        set_sample_env_release(i, 10);
      }

      return (true);
    }
  }
  return (false);
}

FLASHMEM bool save_sd_envelopes_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, ENVELOPES_CONFIG_NAME);

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
      {
        data_json[PSTR("env_attack")][i] = get_sample_env_attack(i);
        data_json[PSTR("env_hold")][i] = get_sample_env_hold(i);
        data_json[PSTR("env_decay")][i] = get_sample_env_decay(i);
        data_json[PSTR("env_sus")][i] = get_sample_env_sustain(i);
        data_json[PSTR("env_rel")][i] = get_sample_env_release(i);
      }

      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  return (false);
}


/******************************************************************************
   SD DRUM CUSTOM MAPPINGS
 ******************************************************************************/

FLASHMEM bool load_sd_drummappings_json(uint8_t number)
{
#if NUM_DRUMS > 0
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, DRUMS_MAPPING_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found drum mapping ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);
        json.close();
#ifdef DEBUG
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        for (uint8_t i = 0; i < NUM_CUSTOM_MIDI_MAPPINGS; i++)
        {
          custom_midi_map[i].type = data_json[PSTR("type")][i];
          custom_midi_map[i].in = data_json[PSTR("in")][i];
          custom_midi_map[i].out = data_json[PSTR("out")][i];
          custom_midi_map[i].channel = data_json[PSTR("channel")][i];
          custom_midi_map[i].sub = data_json[PSTR("sub")][i];   // (older files: 0)
          if (custom_midi_map[i].type > MM_TYPE_CC_SYNTH)
            custom_midi_map[i].type = MM_TYPE_EMPTY;
        }
        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
#endif
  return (false);
}

FLASHMEM bool save_sd_drummappings_json(uint8_t number)
{
#if NUM_DRUMS > 0
  if (sd_card_internal > 0)
  {
    number = constrain(number, 0, 99);
    if (check_performance_directory(number))
    {
      snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, DRUMS_MAPPING_NAME);

#ifdef DEBUG
      LOG.print(F("Saving drum mapping "));
      LOG.print(number);
      LOG.print(F(" to "));
      LOG.println(filename);
#endif
      if (SD.exists(filename))
      {
#ifdef DEBUG
        LOG.println(F("remove old drum mapping file"));
#endif
        SD.remove(filename);
      }
      json = SD.open(filename, FILE_WRITE);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        for (uint8_t i = 0; i < NUM_CUSTOM_MIDI_MAPPINGS; i++)
        {
          data_json[PSTR("type")][i] = custom_midi_map[i].type;
          data_json[PSTR("in")][i] = custom_midi_map[i].in;
          data_json[PSTR("out")][i] = custom_midi_map[i].out;
          data_json[PSTR("channel")][i] = custom_midi_map[i].channel;
          data_json[PSTR("sub")][i] = custom_midi_map[i].sub;
        }
#ifdef DEBUG
        LOG.println(F("Write JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        serializeJsonPretty(data_json, json);
        json.close();
        return (true);
      }
      else
      {
#ifdef DEBUG
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
#endif
        return (false);
      }
    }
    else
    {
      return (false);
    }
  }
#ifdef DEBUG
  else
  {
    LOG.println(F("E: SD card not available"));
  }
#endif
#endif
  return (false);
}

/******************************************************************************
   SD DRUMSETTINGS
 ******************************************************************************/
FLASHMEM bool load_sd_drumsettings_json(uint8_t number)
{
#if NUM_DRUMS > 0
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, DRUMS_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found drums configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        const DeserializationError error = deserializeJson(data_json, json);
        if (error)  // NoMemory (4): the arrays end early, the rest reads as 0
          LOG.printf("E : %s: JSON error %d\n", filename, (int)error.code());  // (c_str() would be RAM1 code on the Teensy)
        json.close();
#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        // LOG.println(F("length data:"));
        // LOG.println(data_json["note"].size());
        // LOG.println(F("--------------------------------------------------------------------------------------------"));

        // auto convert non-custom performances to new format. Should not hurt for new version data
        uint8_t offset1 = 0;
        uint8_t offset2 = 0;
        boolean oldformat = false;

        if (data_json[PSTR("note")].size() == 70)  // old size without custom samples
        {
          offset1 = NUM_CUSTOM_SAMPLES;
          oldformat = true;
        }

        // LOG.println(F("--------------------------------------------------------------------------------------------"));
        // LOG.print("Old Format: ");
        // LOG.print(oldformat);
        // LOG.println(F("--------------------------------------------------------------------------------------------"));

        seq.drums_volume = data_json[PSTR("drums_volume")];
        set_drums_volume(seq.drums_volume);
        for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG - 1 - offset1; i++) {
          if (oldformat) {
            offset2 = (i > 6) ? NUM_CUSTOM_SAMPLES : 0;
          }
          const uint8_t index = i + offset2;
          // conversion end

          // LOG.println(F("--------------------------------------------------------------------------------------------"));
          // LOG.print("Drum Number: ");
          // LOG.print(i);
          // LOG.print("Index: ");
          // LOG.print(index);
          // LOG.print("  Delay2: ");
          // if (data_json["d2"][i] > 0.01f)
          //   LOG.print("FOUND");
          // LOG.println();

          set_sample_pitch(index, data_json[PSTR("pitch")][i]);
          set_sample_p_offset(index, data_json[PSTR("p_offset")][i]);
          set_sample_pan(index, data_json[PSTR("pan")][i]);
          if (data_json[PSTR("vol_max")][i] > 0.01f) {
            set_sample_vol_max(index, data_json[PSTR("vol_max")][i]);
          }
          else {
            set_sample_vol_max(index, 1.00f);
          }
          set_sample_reverb_send(index, data_json[PSTR("reverb_send")][i]);
          set_sample_filter_mode(index, data_json[PSTR("f_mode")][i]);
          set_sample_filter_freq(index, data_json[PSTR("f_freq")][i]);
          set_sample_filter_q(index, data_json[PSTR("f_q")][i]);
          set_sample_delay1(index, data_json[PSTR("d1")][i]);
          set_sample_delay2(index, data_json[PSTR("d2")][i]);
        }

        if (oldformat) {
          for (uint8_t i = NUM_STATIC_PITCHED_SAMPLES; i < NUM_CUSTOM_SAMPLES + NUM_STATIC_PITCHED_SAMPLES; i++)
          {
            set_sample_filter_freq(i, 0);
          }
        }

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
#endif
  return (false);
}

FLASHMEM bool save_sd_drumsettings_json(uint8_t number)
{
#if NUM_DRUMS > 0
  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    if (check_performance_directory(number))
    {
      snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, DRUMS_CONFIG_NAME);

#ifdef DEBUG
      LOG.print(F("Saving drums config "));
      LOG.print(number);
      LOG.print(F(" to "));
      LOG.println(filename);
#endif
      if (SD.exists(filename))
      {
#ifdef DEBUG
        LOG.println(F("remove old drumsettings file"));
#endif
        SD.remove(filename);
      }
      json = SD.open(filename, FILE_WRITE);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        data_json[PSTR("drums_volume")] = seq.drums_volume;
        for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG - 1; i++)
        {

          // LOG.println(F("--------------------------------------------------------------------------------------------"));
          // LOG.print("NUM_DRUMSET_CONFIG: ");
          // LOG.print(NUM_DRUMSET_CONFIG - 1);
          // LOG.print("Drum Number: ");
          // LOG.print(i);
          // LOG.print(" Delay2: ");
          // LOG.print(get_sample_delay2(i));
          // LOG.println();

          data_json[PSTR("note")][i] = get_sample_note(i);
          data_json[PSTR("pitch")][i] = get_sample_pitch(i);
          data_json[PSTR("p_offset")][i] = get_sample_p_offset(i);
          data_json[PSTR("pan")][i] = get_sample_pan(i);
          data_json[PSTR("vol_max")][i] = get_sample_vol_max(i);
          data_json[PSTR("reverb_send")][i] = get_sample_reverb_send(i);
          data_json[PSTR("f_mode")][i] = get_sample_filter_mode(i);
          data_json[PSTR("f_freq")][i] = get_sample_filter_freq(i);
          data_json[PSTR("f_q")][i] = get_sample_filter_q(i);
          data_json[PSTR("d1")][i] = get_sample_delay1(i);
          data_json[PSTR("d2")][i] = get_sample_delay2(i);

        }
        if (data_json.overflowed())  // the arrays would be cut off silently
          LOG.printf("E : %s does not fit into JSON_BUFFER_SIZE (%u)\n", filename, (unsigned)JSON_BUFFER_SIZE);
#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Write JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        serializeJsonPretty(data_json, json);
        json.close();
        return (true);
      }
      else
      {
#ifdef DEBUG
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
#endif
        return (false);
      }
    }
    else
    {
      return (false);
    }
  }
#ifdef DEBUG
  else
  {
    LOG.println(F("E: SD card not available"));
  }
#endif
#endif
  return (false);
}

/******************************************************************************
   SD VOICECONFIG
 ******************************************************************************/
 // Shared JSON document kept in BSS (not on the stack) so repeated calls
 // from within load_sd_performance_json don't overflow the call stack.


FLASHMEM bool load_sd_voiceconfig_json(uint8_t vc, uint8_t instance_id)
{
  if (sd_card_internal > 0)
  {
    vc = constrain(vc, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s%d.json"), PERFORMANCE_CONFIG_PATH, vc, VOICE_CONFIG_NAME, instance_id + 1);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found voice configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        configuration.dexed[instance_id].pool = data_json[PSTR("pool")];
        configuration.dexed[instance_id].bank = data_json[PSTR("bank")];
        configuration.dexed[instance_id].voice = data_json[PSTR("voice")];
        configuration.dexed[instance_id].lowest_note = data_json[PSTR("lowest_note")];
        configuration.dexed[instance_id].highest_note = data_json[PSTR("highest_note")];
        configuration.dexed[instance_id].transpose = data_json[PSTR("transpose")];
        configuration.dexed[instance_id].tune = data_json[PSTR("tune")];
        configuration.dexed[instance_id].sound_intensity = data_json[PSTR("sound_intensity")];
        configuration.dexed[instance_id].pan = data_json[PSTR("pan")];
        configuration.dexed[instance_id].polyphony = data_json[PSTR("polyphony")];
        configuration.dexed[instance_id].velocity_level = data_json[PSTR("velocity_level")];
        configuration.dexed[instance_id].monopoly = data_json[PSTR("monopoly")];
        configuration.dexed[instance_id].note_refresh = data_json[PSTR("note_refresh")];
        configuration.dexed[instance_id].pb_range = data_json[PSTR("pb_range")];
        configuration.dexed[instance_id].pb_step = data_json[PSTR("pb_step")];
        configuration.dexed[instance_id].mw_range = data_json[PSTR("mw_range")];
        configuration.dexed[instance_id].mw_assign = data_json[PSTR("mw_assign")];
        configuration.dexed[instance_id].mw_mode = data_json[PSTR("mw_mode")];
        configuration.dexed[instance_id].fc_range = data_json[PSTR("fc_range")];
        configuration.dexed[instance_id].fc_assign = data_json[PSTR("fc_assign")];
        configuration.dexed[instance_id].fc_mode = data_json[PSTR("fc_mode")];
        configuration.dexed[instance_id].bc_range = data_json[PSTR("bc_range")];
        configuration.dexed[instance_id].bc_assign = data_json[PSTR("bc_assign")];
        configuration.dexed[instance_id].bc_mode = data_json[PSTR("bc_mode")];
        configuration.dexed[instance_id].at_range = data_json[PSTR("at_range")];
        configuration.dexed[instance_id].at_assign = data_json[PSTR("at_assign")];
        configuration.dexed[instance_id].at_mode = data_json[PSTR("at_mode")];
        configuration.dexed[instance_id].portamento_mode = data_json[PSTR("portamento_mode")];
        configuration.dexed[instance_id].portamento_glissando = data_json[PSTR("portamento_glissando")];
        configuration.dexed[instance_id].portamento_time = data_json[PSTR("portamento_time")];
        configuration.dexed[instance_id].op_enabled = data_json[PSTR("op_enabled")];
        configuration.dexed[instance_id].midi_channel = data_json[PSTR("midi_channel")];
        configuration.dexed[instance_id].sidechain_send = data_json[PSTR("sidechain_send")];

        check_configuration_dexed(instance_id);
        set_voiceconfig_params(instance_id);

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }

  return (false);
}



FLASHMEM bool load_sd_voiceconfig_minimal_boot_json(uint8_t vc, uint8_t instance_id)
{
  if (sd_card_internal > 0)
  {
    vc = constrain(vc, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s%d.json"), PERFORMANCE_CONFIG_PATH, vc, VOICE_CONFIG_NAME, instance_id + 1);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found voice configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        configuration.dexed[instance_id].polyphony = data_json[PSTR("polyphony")];

        return (true);
      }

    }
  }

  return (false);
}



FLASHMEM bool save_sd_voiceconfig_json(uint8_t vc, uint8_t instance_id)
{
  if (sd_card_internal > 0)
  {
    vc = constrain(vc, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s%d.json"), PERFORMANCE_CONFIG_PATH, vc, VOICE_CONFIG_NAME, instance_id + 1);

#ifdef DEBUG
    LOG.print(F("Saving voice config "));
    LOG.print(vc);
    LOG.print(F("["));
    LOG.print(instance_id);
    LOG.print(F("]"));
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      data_json[PSTR("pool")] = configuration.dexed[instance_id].pool;
      data_json[PSTR("bank")] = configuration.dexed[instance_id].bank;
      data_json[PSTR("voice")] = configuration.dexed[instance_id].voice;
      data_json[PSTR("lowest_note")] = configuration.dexed[instance_id].lowest_note;
      data_json[PSTR("highest_note")] = configuration.dexed[instance_id].highest_note;
      data_json[PSTR("transpose")] = configuration.dexed[instance_id].transpose;
      data_json[PSTR("tune")] = configuration.dexed[instance_id].tune;
      data_json[PSTR("sound_intensity")] = configuration.dexed[instance_id].sound_intensity;
      data_json[PSTR("pan")] = configuration.dexed[instance_id].pan;
      data_json[PSTR("polyphony")] = configuration.dexed[instance_id].polyphony;
      data_json[PSTR("velocity_level")] = configuration.dexed[instance_id].velocity_level;
      data_json[PSTR("monopoly")] = configuration.dexed[instance_id].monopoly;
      data_json[PSTR("note_refresh")] = configuration.dexed[instance_id].note_refresh;
      data_json[PSTR("pb_range")] = configuration.dexed[instance_id].pb_range;
      data_json[PSTR("pb_step")] = configuration.dexed[instance_id].pb_step;
      data_json[PSTR("mw_range")] = configuration.dexed[instance_id].mw_range;
      data_json[PSTR("mw_assign")] = configuration.dexed[instance_id].mw_assign;
      data_json[PSTR("mw_mode")] = configuration.dexed[instance_id].mw_mode;
      data_json[PSTR("fc_range")] = configuration.dexed[instance_id].fc_range;
      data_json[PSTR("fc_assign")] = configuration.dexed[instance_id].fc_assign;
      data_json[PSTR("fc_mode")] = configuration.dexed[instance_id].fc_mode;
      data_json[PSTR("bc_range")] = configuration.dexed[instance_id].bc_range;
      data_json[PSTR("bc_assign")] = configuration.dexed[instance_id].bc_assign;
      data_json[PSTR("bc_mode")] = configuration.dexed[instance_id].bc_mode;
      data_json[PSTR("at_range")] = configuration.dexed[instance_id].at_range;
      data_json[PSTR("at_assign")] = configuration.dexed[instance_id].at_assign;
      data_json[PSTR("at_mode")] = configuration.dexed[instance_id].at_mode;
      data_json[PSTR("portamento_mode")] = configuration.dexed[instance_id].portamento_mode;
      data_json[PSTR("portamento_glissando")] = configuration.dexed[instance_id].portamento_glissando;
      data_json[PSTR("portamento_time")] = configuration.dexed[instance_id].portamento_time;
      data_json[PSTR("op_enabled")] = configuration.dexed[instance_id].op_enabled;
      data_json[PSTR("midi_channel")] = configuration.dexed[instance_id].midi_channel;
      data_json[PSTR("sidechain_send")] = configuration.dexed[instance_id].sidechain_send;

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();

      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }

  return (false);
}

/******************************************************************************
   SD MICROSYNTH
 ******************************************************************************/
FLASHMEM bool load_sd_microsynth_json(uint8_t ms, uint8_t instance_id)
{
  if (sd_card_internal > 0)
  {
    ms = constrain(ms, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s%d.json"), PERFORMANCE_CONFIG_PATH, ms, MICROSYNTH_CONFIG_NAME, instance_id + 1);

    microsynth_reset_instance(instance_id);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found micro synth configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        microsynth[instance_id].sound_intensity = data_json[PSTR("sound_intensity")];
        microsynth[instance_id].wave = data_json[PSTR("wave")];
        microsynth[instance_id].coarse = data_json[PSTR("coarse")];
        microsynth[instance_id].detune = data_json[PSTR("detune")];
        microsynth[instance_id].trigger_noise_with_osc = data_json[PSTR("trigger_noise_with_osc")];
        microsynth[instance_id].env_attack = data_json[PSTR("env_attack")];
        microsynth[instance_id].env_decay = data_json[PSTR("env_decay")];
        microsynth[instance_id].env_sustain = data_json[PSTR("env_sustain")];
        microsynth[instance_id].env_release = data_json[PSTR("env_release")];
        microsynth[instance_id].filter_osc_mode = data_json[PSTR("filter_osc_mode")];
        microsynth[instance_id].filter_osc_freq_from = data_json[PSTR("filter_osc_freq_from")];
        microsynth[instance_id].filter_osc_freq_to = data_json[PSTR("filter_osc_freq_to")];
        microsynth[instance_id].filter_osc_speed = data_json[PSTR("filter_osc_speed")];
        microsynth[instance_id].filter_osc_resonance = data_json[PSTR("filter_osc_resonance")];
        microsynth[instance_id].noise_vol = data_json[PSTR("noise_vol")];
        microsynth[instance_id].noise_decay = data_json[PSTR("noise_decay")];
        microsynth[instance_id].filter_noise_freq_from = data_json[PSTR("filter_noise_freq_from")];
        microsynth[instance_id].filter_noise_freq_to = data_json[PSTR("filter_noise_freq_to")];
        microsynth[instance_id].filter_noise_speed = data_json[PSTR("filter_noise_speed")];
        microsynth[instance_id].filter_noise_mode = data_json[PSTR("filter_noise_mode")];
        microsynth[instance_id].filter_noise_resonance = data_json[PSTR("filter_noise_resonance")];
        microsynth[instance_id].lfo_intensity = data_json[PSTR("lfo_intensity")];
        microsynth[instance_id].lfo_mode = data_json[PSTR("lfo_mode")];
        microsynth[instance_id].lfo_delay = data_json[PSTR("lfo_delay")];
        microsynth[instance_id].lfo_speed = data_json[PSTR("lfo_speed")];
        microsynth[instance_id].pwm_from = data_json[PSTR("pwm_from")];
        microsynth[instance_id].pwm_to = data_json[PSTR("pwm_to")];
        microsynth[instance_id].pwm_speed = data_json[PSTR("pwm_speed")];
        microsynth[instance_id].rev_send = data_json[PSTR("rev_send")];
        microsynth[instance_id].chorus_send = data_json[PSTR("chorus_send")];
        microsynth[instance_id].delay_send[0] = data_json[PSTR("delay_send_1")];
        microsynth[instance_id].delay_send[1] = data_json[PSTR("delay_send_2")];
        microsynth[instance_id].midi_channel = data_json[PSTR("midi_channel")];
        microsynth[instance_id].pan = data_json[PSTR("pan")];
        microsynth[instance_id].vel_mod_filter_osc = data_json[PSTR("vel_mod_filter_osc")];
        microsynth[instance_id].vel_mod_filter_noise = data_json[PSTR("vel_mod_filter_noise")];

        microsynth[instance_id].sidechain_send = data_json[PSTR("sidechain_send")];

        microsynth_update_all_settings(instance_id);

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
  return (false);
}

FLASHMEM bool save_sd_microsynth_json(uint8_t ms, uint8_t instance_id)
{
  if (sd_card_internal > 0)
  {
    ms = constrain(ms, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s%d.json"), PERFORMANCE_CONFIG_PATH, ms, MICROSYNTH_CONFIG_NAME, instance_id + 1);

#ifdef DEBUG
    LOG.print(F("Saving microsynth config "));
    LOG.print(ms);
    LOG.print(F("["));
    LOG.print(instance_id);
    LOG.print(F("]"));
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      data_json[PSTR("sound_intensity")] = microsynth[instance_id].sound_intensity;
      data_json[PSTR("wave")] = microsynth[instance_id].wave;
      data_json[PSTR("coarse")] = microsynth[instance_id].coarse;
      data_json[PSTR("detune")] = microsynth[instance_id].detune;
      data_json[PSTR("trigger_noise_with_osc")] = microsynth[instance_id].trigger_noise_with_osc;
      data_json[PSTR("env_attack")] = microsynth[instance_id].env_attack;
      data_json[PSTR("env_decay")] = microsynth[instance_id].env_decay;
      data_json[PSTR("env_sustain")] = microsynth[instance_id].env_sustain;
      data_json[PSTR("env_release")] = microsynth[instance_id].env_release;
      data_json[PSTR("filter_osc_mode")] = microsynth[instance_id].filter_osc_mode;
      data_json[PSTR("filter_osc_freq_from")] = microsynth[instance_id].filter_osc_freq_from;
      data_json[PSTR("filter_osc_freq_to")] = microsynth[instance_id].filter_osc_freq_to;
      data_json[PSTR("filter_osc_speed")] = microsynth[instance_id].filter_osc_speed;
      data_json[PSTR("filter_osc_resonance")] = microsynth[instance_id].filter_osc_resonance;
      data_json[PSTR("noise_vol")] = microsynth[instance_id].noise_vol;
      data_json[PSTR("noise_decay")] = microsynth[instance_id].noise_decay;
      data_json[PSTR("filter_noise_freq_from")] = microsynth[instance_id].filter_noise_freq_from;
      data_json[PSTR("filter_noise_freq_to")] = microsynth[instance_id].filter_noise_freq_to;
      data_json[PSTR("filter_noise_mode")] = microsynth[instance_id].filter_noise_mode;
      data_json[PSTR("filter_noise_speed")] = microsynth[instance_id].filter_noise_speed;
      data_json[PSTR("filter_noise_resonance")] = microsynth[instance_id].filter_noise_resonance;
      data_json[PSTR("lfo_intensity")] = microsynth[instance_id].lfo_intensity;
      data_json[PSTR("lfo_mode")] = microsynth[instance_id].lfo_mode;
      data_json[PSTR("lfo_delay")] = microsynth[instance_id].lfo_delay;
      data_json[PSTR("lfo_speed")] = microsynth[instance_id].lfo_speed;
      data_json[PSTR("pwm_from")] = microsynth[instance_id].pwm_from;
      data_json[PSTR("pwm_to")] = microsynth[instance_id].pwm_to;
      data_json[PSTR("pwm_speed")] = microsynth[instance_id].pwm_speed;
      data_json[PSTR("rev_send")] = microsynth[instance_id].rev_send;
      data_json[PSTR("chorus_send")] = microsynth[instance_id].chorus_send;
      data_json[PSTR("delay_send_1")] = microsynth[instance_id].delay_send[0];
      data_json[PSTR("delay_send_2")] = microsynth[instance_id].delay_send[1];
      data_json[PSTR("midi_channel")] = microsynth[instance_id].midi_channel;
      data_json[PSTR("pan")] = microsynth[instance_id].pan;
      data_json[PSTR("vel_mod_filter_osc")] = microsynth[instance_id].vel_mod_filter_osc;
      data_json[PSTR("vel_mod_filter_noise")] = microsynth[instance_id].vel_mod_filter_noise;

      data_json[PSTR("sidechain_send")] = microsynth[instance_id].sidechain_send;

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();

      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }
  return (false);
}

/******************************************************************************
   SD FX
 ******************************************************************************/

FLASHMEM bool load_sd_fx_json(uint8_t number)
{
  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);

  load_sd_drumsettings_json(number);

  if (sd_card_internal > 0)
  {
    //snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, FX_CONFIG_NAME);
    sprintf(filename, PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, FX_CONFIG_NAME);
    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found fx configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        for (uint8_t i = 0; i < NUM_DEXED; i++)
        {
          configuration.fx.filter_cutoff[i] = data_json[PSTR("filter_cutoff")][i];
          configuration.fx.filter_resonance[i] = data_json[PSTR("filter_resonance")][i];
          configuration.fx.chorus_frequency[i] = data_json[PSTR("chorus_frequency")][i];
          configuration.fx.chorus_waveform[i] = data_json[PSTR("chorus_waveform")][i];
          configuration.fx.chorus_depth[i] = data_json[PSTR("chorus_depth")][i];
          configuration.fx.chorus_level[i] = data_json[PSTR("chorus_level")][i];
          configuration.fx.delay_multiplier[i] = data_json[PSTR("delay_multiplier")][i];
          configuration.fx.delay_time[i] = data_json[PSTR("delay_time")][i];
          configuration.fx.delay_feedback[i] = data_json[PSTR("delay_feedback")][i];
          configuration.fx.delay_level1[i] = data_json[PSTR("delay_level")][i];
          configuration.fx.delay_level2[i] = data_json[PSTR("delay_level2")][i];
          configuration.fx.delay_sync[i] = data_json[PSTR("delay_sync")][i];
          configuration.fx.delay_pan[i] = data_json[PSTR("delay_pan")][i];
          configuration.fx.reverb_send[i] = data_json[PSTR("reverb_send")][i];
          configuration.fx.delay_to_reverb[i] = data_json[PSTR("delay_to_reverb")][i];

          configuration.fx.delay_filter_mode[i] = data_json[PSTR("delay_filter_mode")][i];
          configuration.fx.delay_filter_freq[i] = data_json[PSTR("delay_filter_freq")][i];

          if (configuration.fx.delay_sync[i] > 0)
            configuration.fx.delay_time[i] = 0;
          configuration.fx.delay_level_global[i] = data_json[PSTR("delay_level_global")][i];
        }

        configuration.fx.delay1_to_delay2 = data_json[PSTR("delay1_to_delay2")];
        configuration.fx.delay2_to_delay1 = data_json[PSTR("delay2_to_delay1")];
        configuration.fx.reverb_roomsize = data_json[PSTR("reverb_roomsize")];
        configuration.fx.reverb_damping = data_json[PSTR("reverb_damping")];
        configuration.fx.reverb_lowpass = data_json[PSTR("reverb_lowpass")];
        configuration.fx.reverb_lodamp = data_json[PSTR("reverb_lodamp")];
        configuration.fx.reverb_hidamp = data_json[PSTR("reverb_hidamp")];
        configuration.fx.reverb_diffusion = data_json[PSTR("reverb_diffusion")];
        configuration.fx.reverb_level = data_json[PSTR("reverb_level")];
        // the reverb type: absent in older performances (the plate)
        configuration.fx.reverb_type = data_json[PSTR("reverb_type")] | REVERB_TYPE_PLATE;
#ifdef GALACTIC_REVERBS
        if (configuration.fx.reverb_type > REVERB_TYPE_MAX)
          configuration.fx.reverb_type = REVERB_TYPE_PLATE;
#else
        // the Galactic reverbs need the ports' RAM or the Teensy's PSRAM: a
        // Teensy build without PSRAM falls back to the plate, with the plate
        // settings stored alongside
        if (configuration.fx.reverb_type != REVERB_TYPE_PLATE)
        {
#ifdef DEBUG
          LOG.println(F("Galactic reverb in this performance: using the plate reverb"));
#endif
          configuration.fx.reverb_type = REVERB_TYPE_PLATE;
        }
#endif
#ifdef GALACTIC_REVERBS
        // Galactic reverbs' controls (absent in older performances: Airwindows' defaults)
        configuration.fx.galactic_replace = data_json[PSTR("galactic_replace")] | GALACTIC_REPLACE_DEFAULT;
        configuration.fx.galactic_brightness = data_json[PSTR("galactic_brightness")] | GALACTIC_BRIGHTNESS_DEFAULT;
        configuration.fx.galactic_detune = data_json[PSTR("galactic_detune")] | GALACTIC_DETUNE_DEFAULT;
        configuration.fx.galactic_bigness = data_json[PSTR("galactic_bigness")] | GALACTIC_BIGNESS_DEFAULT;
        configuration.fx.galactic2_drive = data_json[PSTR("galactic2_drive")] | GALACTIC2_DRIVE_DEFAULT;
        configuration.fx.galactic2_sustain = data_json[PSTR("galactic2_sustain")] | GALACTIC2_SUSTAIN_DEFAULT;
        configuration.fx.galactic2_darken = data_json[PSTR("galactic2_darken")] | GALACTIC2_DARKEN_DEFAULT;
        configuration.fx.galactic3_replace = data_json[PSTR("galactic3_replace")] | GALACTIC3_REPLACE_DEFAULT;
        configuration.fx.galactic3_brightness = data_json[PSTR("galactic3_brightness")] | GALACTIC3_BRIGHTNESS_DEFAULT;
        configuration.fx.galactic3_detune = data_json[PSTR("galactic3_detune")] | GALACTIC3_DETUNE_DEFAULT;
        configuration.fx.galactic3_derez = data_json[PSTR("galactic3_derez")] | GALACTIC3_DEREZ_DEFAULT;
        configuration.fx.galactic3_bigness = data_json[PSTR("galactic3_bigness")] | GALACTIC3_BIGNESS_DEFAULT;
#endif
        configuration.fx.ep_chorus_frequency = data_json[PSTR("ep_chorus_frequency")];
        configuration.fx.ep_chorus_waveform = data_json[PSTR("ep_chorus_waveform")];
        configuration.fx.ep_chorus_depth = data_json[PSTR("ep_chorus_depth")];
        configuration.fx.ep_chorus_level = data_json[PSTR("ep_chorus_level")];
        configuration.fx.ep_reverb_send = data_json[PSTR("ep_reverb_send")];
        configuration.fx.ep_delay_send_1 = data_json[PSTR("ep_delay1")];
        configuration.fx.ep_delay_send_2 = data_json[PSTR("ep_delay2")];

        configuration.fx.delay1_sidechain_send = data_json[PSTR("delay1_sidechain_send")];
        configuration.fx.delay2_sidechain_send = data_json[PSTR("delay2_sidechain_send")];
        configuration.fx.reverb_sidechain_send = data_json[PSTR("reverb_sidechain_send")];

        check_configuration_fx();
        set_fx_params();

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
  return (false);
}

FLASHMEM bool save_sd_fx_json(uint8_t number)
{
  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);

  save_sd_drumsettings_json(number);

  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, FX_CONFIG_NAME);

#ifdef DEBUG
    LOG.print(F("Saving fx config "));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      for (uint8_t i = 0; i < NUM_DEXED; i++)
      {
        data_json[PSTR("filter_cutoff")][i] = configuration.fx.filter_cutoff[i];
        data_json[PSTR("filter_resonance")][i] = configuration.fx.filter_resonance[i];
        data_json[PSTR("chorus_frequency")][i] = configuration.fx.chorus_frequency[i];
        data_json[PSTR("chorus_waveform")][i] = configuration.fx.chorus_waveform[i];
        data_json[PSTR("chorus_depth")][i] = configuration.fx.chorus_depth[i];
        data_json[PSTR("chorus_level")][i] = configuration.fx.chorus_level[i];
        data_json[PSTR("delay_multiplier")][i] = configuration.fx.delay_multiplier[i];
        data_json[PSTR("delay_time")][i] = configuration.fx.delay_time[i];
        data_json[PSTR("delay_feedback")][i] = configuration.fx.delay_feedback[i];
        data_json[PSTR("delay_level")][i] = configuration.fx.delay_level1[i];
        data_json[PSTR("delay_level2")][i] = configuration.fx.delay_level2[i];
        data_json[PSTR("delay_level_global")][i] = configuration.fx.delay_level_global[i];
        data_json[PSTR("delay_sync")][i] = configuration.fx.delay_sync[i];
        data_json[PSTR("delay_pan")][i] = configuration.fx.delay_pan[i];
        data_json[PSTR("reverb_send")][i] = configuration.fx.reverb_send[i];
        data_json[PSTR("delay_to_reverb")][i] = configuration.fx.delay_to_reverb[i];

        data_json[PSTR("delay_filter_mode")][i] = configuration.fx.delay_filter_mode[i];
        data_json[PSTR("delay_filter_freq")][i] = configuration.fx.delay_filter_freq[i];
      }
      data_json[PSTR("delay1_to_delay2")] = configuration.fx.delay1_to_delay2;
      data_json[PSTR("delay2_to_delay1")] = configuration.fx.delay2_to_delay1;
      data_json[PSTR("reverb_roomsize")] = configuration.fx.reverb_roomsize;
      data_json[PSTR("reverb_damping")] = configuration.fx.reverb_damping;
      data_json[PSTR("reverb_lowpass")] = configuration.fx.reverb_lowpass;
      data_json[PSTR("reverb_lodamp")] = configuration.fx.reverb_lodamp;
      data_json[PSTR("reverb_hidamp")] = configuration.fx.reverb_hidamp;
      data_json[PSTR("reverb_diffusion")] = configuration.fx.reverb_diffusion;
      data_json[PSTR("reverb_level")] = configuration.fx.reverb_level;
      data_json[PSTR("reverb_type")] = configuration.fx.reverb_type;
#ifdef GALACTIC_REVERBS
      data_json[PSTR("galactic_replace")] = configuration.fx.galactic_replace;
      data_json[PSTR("galactic_brightness")] = configuration.fx.galactic_brightness;
      data_json[PSTR("galactic_detune")] = configuration.fx.galactic_detune;
      data_json[PSTR("galactic_bigness")] = configuration.fx.galactic_bigness;
      data_json[PSTR("galactic2_drive")] = configuration.fx.galactic2_drive;
      data_json[PSTR("galactic2_sustain")] = configuration.fx.galactic2_sustain;
      data_json[PSTR("galactic2_darken")] = configuration.fx.galactic2_darken;
      data_json[PSTR("galactic3_replace")] = configuration.fx.galactic3_replace;
      data_json[PSTR("galactic3_brightness")] = configuration.fx.galactic3_brightness;
      data_json[PSTR("galactic3_detune")] = configuration.fx.galactic3_detune;
      data_json[PSTR("galactic3_derez")] = configuration.fx.galactic3_derez;
      data_json[PSTR("galactic3_bigness")] = configuration.fx.galactic3_bigness;
#endif
      data_json[PSTR("ep_chorus_frequency")] = configuration.fx.ep_chorus_frequency;
      data_json[PSTR("ep_chorus_waveform")] = configuration.fx.ep_chorus_waveform;
      data_json[PSTR("ep_chorus_depth")] = configuration.fx.ep_chorus_depth;
      data_json[PSTR("ep_chorus_level")] = configuration.fx.ep_chorus_level;
      data_json[PSTR("ep_reverb_send")] = configuration.fx.ep_reverb_send;
      data_json[PSTR("ep_delay1")] = configuration.fx.ep_delay_send_1;
      data_json[PSTR("ep_delay2")] = configuration.fx.ep_delay_send_2;

      data_json[PSTR("delay1_sidechain_send")] = configuration.fx.delay1_sidechain_send;
      data_json[PSTR("delay2_sidechain_send")] = configuration.fx.delay2_sidechain_send;
      data_json[PSTR("reverb_sidechain_send")] = configuration.fx.reverb_sidechain_send;

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }
  return (false);
}

/******************************************************************************
   SD EPIANO
 ******************************************************************************/
FLASHMEM bool load_sd_epiano_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, EPIANO_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found epiano configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        configuration.epiano.decay = data_json[PSTR("decay")];
        configuration.epiano.release = data_json[PSTR("release")];
        configuration.epiano.hardness = data_json[PSTR("hardness")];
        configuration.epiano.treble = data_json[PSTR("treble")];
        configuration.epiano.pan_tremolo = data_json[PSTR("pan_tremolo")];
        configuration.epiano.pan_lfo = data_json[PSTR("pan_lfo")];
        configuration.epiano.velocity_sense = data_json[PSTR("velocity_sense")];
        configuration.epiano.stereo = data_json[PSTR("stereo")];
        configuration.epiano.polyphony = data_json[PSTR("polyphony")];
        configuration.epiano.tune = data_json[PSTR("tune")];
        configuration.epiano.detune = data_json[PSTR("detune")];
        configuration.epiano.overdrive = data_json[PSTR("overdrive")];
        configuration.epiano.lowest_note = data_json[PSTR("lowest_note")];
        configuration.epiano.highest_note = data_json[PSTR("highest_note")];
        configuration.epiano.transpose = data_json[PSTR("transpose")];
        configuration.epiano.sound_intensity = data_json[PSTR("sound_intensity")];
        configuration.epiano.pan = data_json[PSTR("pan")];
        configuration.epiano.midi_channel = data_json[PSTR("midi_channel")];
        configuration.epiano.sidechain_send = data_json[PSTR("sidechain_send")];

        check_configuration_epiano();
        set_epiano_params();

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
  return (false);
}

FLASHMEM bool save_sd_epiano_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, EPIANO_CONFIG_NAME);

#ifdef DEBUG
    LOG.print(F("Saving epiano config "));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      data_json[PSTR("decay")] = configuration.epiano.decay;
      data_json[PSTR("release")] = configuration.epiano.release;
      data_json[PSTR("hardness")] = configuration.epiano.hardness;
      data_json[PSTR("treble")] = configuration.epiano.treble;
      data_json[PSTR("pan_tremolo")] = configuration.epiano.pan_tremolo;
      data_json[PSTR("pan_lfo")] = configuration.epiano.pan_lfo;
      data_json[PSTR("velocity_sense")] = configuration.epiano.velocity_sense;
      data_json[PSTR("stereo")] = configuration.epiano.stereo;
      data_json[PSTR("polyphony")] = configuration.epiano.polyphony;
      data_json[PSTR("tune")] = configuration.epiano.tune;
      data_json[PSTR("detune")] = configuration.epiano.detune;
      data_json[PSTR("overdrive")] = configuration.epiano.overdrive;
      data_json[PSTR("lowest_note")] = configuration.epiano.lowest_note;
      data_json[PSTR("highest_note")] = configuration.epiano.highest_note;
      data_json[PSTR("transpose")] = configuration.epiano.transpose;
      data_json[PSTR("sound_intensity")] = configuration.epiano.sound_intensity;
      data_json[PSTR("pan")] = configuration.epiano.pan;
      data_json[PSTR("midi_channel")] = configuration.epiano.midi_channel;
      data_json[PSTR("sidechain_send")] = configuration.epiano.sidechain_send;

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }

  return (false);
}




/**
 * Converts old layer mute events to the new format.
 *
 * In old automation:
 * note_in is the layer
 * note_in_velocity is the mute state: 0 - mute,  1 - unmute
 *
 * In new automation (note_in and note_in_velocity are swapped and mute states have new values):
 * note_in is the mute state: TYPE_MUTE_ON or TYPE_MUTE_OFF
 * note_in_velocity is the layer number
 *
 * This should be used when loading legacy song chunks to ensure compatibility.
 */







/******************************************************************************
   SD SYS
 ******************************************************************************/


FLASHMEM bool load_sd_sys_json(void)
{

#ifdef RGB_ENCODERS
  configuration.sys.reverse_encoder_pins = true;
#endif

  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s.json"), SYS_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.println(F("Found sys configuration"));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        configuration.sys.vol = data_json[PSTR("vol")];
        configuration.sys.mono = data_json[PSTR("mono")];
        configuration.sys.dexed_engine_type = data_json[PSTR("dexed_engine_type")];
        configuration.sys.soft_midi_thru = data_json[PSTR("soft_midi_thru")];
        configuration.sys.thru_usb_to_din = data_json[PSTR("thru_usb_to_din")] | true;
        configuration.sys.thru_usb_to_host = data_json[PSTR("thru_usb_to_host")] | true;
        configuration.sys.thru_din_to_usb = data_json[PSTR("thru_din_to_usb")] | true;
        configuration.sys.thru_din_to_host = data_json[PSTR("thru_din_to_host")] | true;
        configuration.sys.thru_host_to_usb = data_json[PSTR("thru_host_to_usb")] | true;
        configuration.sys.thru_host_to_din = data_json[PSTR("thru_host_to_din")] | true;
        configuration.sys.performance_number = data_json[PSTR("performance_number")];
        configuration.sys.favorites = data_json[PSTR("favorites")];
        configuration.sys.load_at_startup_performance = data_json[PSTR("load_at_startup_performance")];
        configuration.sys.load_at_startup_page = data_json[PSTR("load_at_startup_page")];
        configuration.sys.screen_saver_start = data_json[PSTR("screen_saver_start")];
        configuration.sys.screen_saver_mode = data_json[PSTR("screen_saver_mode")];
        configuration.sys.boot_anim_skip = data_json[PSTR("boot_anim_skip")];
        configuration.sys.boot_colors = data_json[PSTR("boot_colors")];
        configuration.sys.keyboard_poly = data_json[PSTR("keyboard_poly")];
        configuration.sys.reverse_encoder_pins = data_json[PSTR("encoder_reversed")];
        configuration.sys.invert_colors = data_json[PSTR("invert_colors")];
        configuration.sys.skip_midi_channel_warning = data_json[PSTR("skip_midi_channel_warning")];
        configuration.sys.send_sysex_on_voice_change = data_json[PSTR("send_sysex_on_voice_change")];
        configuration.sys.send_midi_cc = data_json[PSTR("send_midi_cc")];
        configuration.sys.swap_midi_leds = data_json[PSTR("swap_midi_leds")];
        configuration.sys.bluetooth_enabled = data_json[PSTR("bluetooth_enabled")] | false;
#ifdef NEW_INTERFACE
        configuration.sys.new_interface = data_json[PSTR("new_interface")] | false;
        configuration.sys.ni_compact_grid = data_json[PSTR("ni_compact_grid")] | (bool)NI_GRID_COMPACT_DEFAULT;
#endif

        configuration.sys.vol_control = data_json[PSTR("vol_control")];
        configuration.sys.sus_pedal = data_json[PSTR("sus_pedal")];
        configuration.sys.ext_clock = data_json[PSTR("ext_clock")];
        configuration.sys.dac_cv_transpose = data_json[PSTR("cvtranspose")];
        configuration.sys.dac_cv_2 = data_json[PSTR("cv2cc")];
        configuration.sys.dac_cv_4 = data_json[PSTR("cv4cc")];
        configuration.sys.dac_5v = data_json[PSTR("dac5v")];
        configuration.sys.cv_midi_channel = data_json[PSTR("cv_midi_channel")];

        // sequencer: step preview in the pattern editor (0 off, 1 when stopped, 2 always)
        useq_step_preview_mode = data_json[PSTR("useq_step_preview")] | (uint8_t)1;
        if (useq_step_preview_mode > 2) useq_step_preview_mode = 1;

        if (data_json[PSTR("rgb_enc_color_def")] > 0)
          configuration.sys.rgb_enc_color_def = data_json[PSTR("rgb_enc_color_def")];

        if (data_json[PSTR("rgb_enc_color_sel")] > 0)
          configuration.sys.rgb_enc_color_sel = data_json[PSTR("rgb_enc_color_sel")];

#ifdef RGB_ENCODERS
        configuration.sys.reverse_encoder_pins = true;
#endif

#if defined LED_RINGS || defined LED_DEBUG
        configuration.sys.led_ring_start_offset = data_json[PSTR("led_ring_start_offset")] | 12;

        configuration.sys.left_volume_color_scheme = data_json[PSTR("l_v_sch")] | 0;
        configuration.sys.left_volume_custom_start = data_json[PSTR("l_v_cs")] | 0;
        configuration.sys.left_volume_custom_end = data_json[PSTR("l_v_ce")] | 100;

        configuration.sys.left_seq_color_scheme = data_json[PSTR("l_s_sch")] | 3;
        configuration.sys.left_seq_custom_start = data_json[PSTR("l_s_cs")] | 0;
        configuration.sys.left_seq_custom_end = data_json[PSTR("l_s_ce")] | 100;

        configuration.sys.right_edit_color_scheme = data_json[PSTR("r_e_sch")] | 1;
        configuration.sys.right_edit_custom_start = data_json[PSTR("r_e_cs")] | 0;
        configuration.sys.right_edit_custom_end = data_json[PSTR("r_e_ce")] | 100;

        configuration.sys.led_brightness_gradient = data_json[PSTR("l_grad")] | 0;

        configuration.sys.led_brightness = data_json[PSTR("ring_bright")] | 1;
        configuration.sys.led_brightness = constrain(configuration.sys.led_brightness, 0, 3);

#endif

        if (data_json[PSTR("brightness")] == 0)
          configuration.sys.brightness = 183;
        else
          configuration.sys.brightness = data_json[PSTR("brightness")];

        if (data_json.containsKey(PSTR("display_rotation")))
        {
          configuration.sys.display_rotation = data_json[PSTR("display_rotation")];
          configuration.sys.touch_rotation = data_json[PSTR("touch_rotation")];
        }
        if (data_json.containsKey(PSTR("gp_speed")))
          configuration.sys.gamepad_speed = data_json[PSTR("gp_speed")];
#if defined(RA_DISPLAY) 
        if (data_json.containsKey("ra_btn_0"))
          for (uint8_t i = 0; i < 8; i++)
            configuration.sys.ra_btn_target[i] = data_json["ra_btn_" + String(i)] | i;
#endif
        if (data_json[PSTR("gp_a")] != data_json[PSTR("gp_b")])
        {
          GAMEPAD_UP_0 = data_json[PSTR("gp_up_0")];
          GAMEPAD_UP_1 = data_json[PSTR("gp_up_1")];
          GAMEPAD_DOWN_0 = data_json[PSTR("gp_down_0")];
          GAMEPAD_DOWN_1 = data_json[PSTR("gp_down_1")];
          GAMEPAD_LEFT_0 = data_json[PSTR("gp_left_0")];
          GAMEPAD_LEFT_1 = data_json[PSTR("gp_left_1")];
          GAMEPAD_RIGHT_0 = data_json[PSTR("gp_right_0")];
          GAMEPAD_RIGHT_1 = data_json[PSTR("gp_right_1")];
          GAMEPAD_SELECT = data_json[PSTR("gp_select")];
          GAMEPAD_START = data_json[PSTR("gp_start")];
          GAMEPAD_BUTTON_A = data_json[PSTR("gp_a")];
          GAMEPAD_BUTTON_B = data_json[PSTR("gp_b")];
        }

        check_configuration_sys();
        set_sys_params();

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }

  return (false);
}

FLASHMEM bool save_sd_sys_json(void)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s.json"), SYS_CONFIG_NAME);

#ifdef DEBUG
    LOG.print(F("Saving sys config to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      data_json[PSTR("vol")] = configuration.sys.vol;
      data_json[PSTR("dexed_engine_type")] = configuration.sys.dexed_engine_type;
      data_json[PSTR("mono")] = configuration.sys.mono;
      data_json[PSTR("soft_midi_thru")] = configuration.sys.soft_midi_thru;
      data_json[PSTR("thru_usb_to_din")] = configuration.sys.thru_usb_to_din;
      data_json[PSTR("thru_usb_to_host")] = configuration.sys.thru_usb_to_host;
      data_json[PSTR("thru_din_to_usb")] = configuration.sys.thru_din_to_usb;
      data_json[PSTR("thru_din_to_host")] = configuration.sys.thru_din_to_host;
      data_json[PSTR("thru_host_to_usb")] = configuration.sys.thru_host_to_usb;
      data_json[PSTR("thru_host_to_din")] = configuration.sys.thru_host_to_din;
      data_json[PSTR("performance_number")] = configuration.sys.performance_number;
      data_json[PSTR("favorites")] = configuration.sys.favorites;
      data_json[PSTR("load_at_startup_performance")] = configuration.sys.load_at_startup_performance;
      data_json[PSTR("load_at_startup_page")] = configuration.sys.load_at_startup_page;
      data_json[PSTR("display_rotation")] = configuration.sys.display_rotation;
      data_json[PSTR("touch_rotation")] = configuration.sys.touch_rotation;
      data_json[PSTR("encoder_reversed")] = configuration.sys.reverse_encoder_pins;
      data_json[PSTR("boot_anim_skip")] = configuration.sys.boot_anim_skip;
      data_json[PSTR("boot_colors")] = configuration.sys.boot_colors;
      data_json[PSTR("keyboard_poly")] = configuration.sys.keyboard_poly;
      data_json[PSTR("invert_colors")] = configuration.sys.invert_colors;
      data_json[PSTR("screen_saver_start")] = configuration.sys.screen_saver_start;
      data_json[PSTR("screen_saver_mode")] = configuration.sys.screen_saver_mode;
      data_json[PSTR("brightness")] = configuration.sys.brightness;
      data_json[PSTR("skip_midi_channel_warning")] = configuration.sys.skip_midi_channel_warning;
      data_json[PSTR("send_sysex_on_voice_change")] = configuration.sys.send_sysex_on_voice_change;
      data_json[PSTR("send_midi_cc")] = configuration.sys.send_midi_cc;
      data_json[PSTR("swap_midi_leds")] = configuration.sys.swap_midi_leds;
      data_json[PSTR("vol_control")] = configuration.sys.vol_control;
      data_json[PSTR("sus_pedal")] = configuration.sys.sus_pedal;
      data_json[PSTR("ext_clock")] = configuration.sys.ext_clock;
      data_json[PSTR("bluetooth_enabled")] = configuration.sys.bluetooth_enabled;
#ifdef NEW_INTERFACE
      data_json[PSTR("new_interface")] = configuration.sys.new_interface;
      data_json[PSTR("ni_compact_grid")] = configuration.sys.ni_compact_grid;
#endif

      data_json[PSTR("cvtranspose")] = configuration.sys.dac_cv_transpose;
      data_json[PSTR("cv2cc")] = configuration.sys.dac_cv_2;
      data_json[PSTR("cv4cc")] = configuration.sys.dac_cv_4;
      data_json[PSTR("dac5v")] = configuration.sys.dac_5v;

      data_json[PSTR("cv_midi_channel")] = configuration.sys.cv_midi_channel;
      data_json[PSTR("useq_step_preview")] = useq_step_preview_mode;

      if (configuration.sys.rgb_enc_color_def != 0)
        data_json[PSTR("rgb_enc_color_def")] = configuration.sys.rgb_enc_color_def;
      if (configuration.sys.rgb_enc_color_sel != 0)
        data_json[PSTR("rgb_enc_color_sel")] = configuration.sys.rgb_enc_color_sel;

      data_json[PSTR("gp_speed")] = configuration.sys.gamepad_speed;
#if defined(RA_DISPLAY) 
      for (uint8_t i = 0; i < 8; i++)
        data_json["ra_btn_" + String(i)] = configuration.sys.ra_btn_target[i];
#endif

      //#if defined LED_RINGS || defined LED_DEBUG
      data_json[PSTR("led_ring_start_offset")] = configuration.sys.led_ring_start_offset;
      data_json[PSTR("l_v_sch")] = configuration.sys.left_volume_color_scheme;
      data_json[PSTR("l_v_cs")] = configuration.sys.left_volume_custom_start;
      data_json[PSTR("l_v_ce")] = configuration.sys.left_volume_custom_end;
      data_json[PSTR("l_s_sch")] = configuration.sys.left_seq_color_scheme;
      data_json[PSTR("l_s_cs")] = configuration.sys.left_seq_custom_start;
      data_json[PSTR("l_s_ce")] = configuration.sys.left_seq_custom_end;
      data_json[PSTR("r_e_sch")] = configuration.sys.right_edit_color_scheme;
      data_json[PSTR("r_e_cs")] = configuration.sys.right_edit_custom_start;
      data_json[PSTR("r_e_ce")] = configuration.sys.right_edit_custom_end;
      data_json[PSTR("l_grad")] = configuration.sys.led_brightness_gradient;
      data_json[PSTR("ring_bright")] = configuration.sys.led_brightness;

      //#endif

      if (GAMEPAD_BUTTON_A != GAMEPAD_BUTTON_B)
      {
        data_json[PSTR("gp_up_0")] = GAMEPAD_UP_0;
        data_json[PSTR("gp_up_1")] = GAMEPAD_UP_1;
        data_json[PSTR("gp_down_0")] = GAMEPAD_DOWN_0;
        data_json[PSTR("gp_down_1")] = GAMEPAD_DOWN_1;
        data_json[PSTR("gp_left_0")] = GAMEPAD_LEFT_0;
        data_json[PSTR("gp_left_1")] = GAMEPAD_LEFT_1;
        data_json[PSTR("gp_right_0")] = GAMEPAD_RIGHT_0;
        data_json[PSTR("gp_right_1")] = GAMEPAD_RIGHT_1;
        data_json[PSTR("gp_select")] = GAMEPAD_SELECT;
        data_json[PSTR("gp_start")] = GAMEPAD_START;
        data_json[PSTR("gp_a")] = GAMEPAD_BUTTON_A;
        data_json[PSTR("gp_b")] = GAMEPAD_BUTTON_B;
      }

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }

  return (false);
}

/******************************************************************************
   SD NOISEMAKER
 ******************************************************************************/

#ifdef COMPILE_FOR_PSRAM

FLASHMEM void load_sd_noisemaker_json(void)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s.json"), CONFIG_NOISEMAKER);

    if (SD.exists(filename))
    {
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

        nm_params.category = data_json[PSTR("category")];
        nm_params.mode = data_json[PSTR("mode")];
        nm_params.randomizer = data_json[PSTR("randomizer")];
        nm_params.stereo_mode = data_json[PSTR("stereo_mode")];
        nm_params.stereo_width = data_json[PSTR("stereo_width")];
        nm_params.reverb_enable = data_json[PSTR("reverb_enable")];
        nm_params.reverb_room_size = data_json[PSTR("reverb_room_size")];
        nm_params.reverb_damping = data_json[PSTR("reverb_damping")];
        nm_params.reverb_wet = data_json[PSTR("reverb_wet")];
        nm_params.reverb_dry = data_json[PSTR("reverb_dry")];
        nm_params.reverb_width = data_json[PSTR("reverb_width")];
        nm_params.accent = data_json[PSTR("accent")];
        nm_params.bd_pitch = data_json[PSTR("bd_pitch")];
        nm_params.bd_pitch_env = data_json[PSTR("bd_pitch_env")];
        nm_params.bd_pitch_decay = data_json[PSTR("bd_pitch_decay")];
        nm_params.bd_attack = data_json[PSTR("bd_attack")];
        nm_params.bd_decay = data_json[PSTR("bd_decay")];
        nm_params.bd_release = data_json[PSTR("bd_release")];
        nm_params.bd_tone = data_json[PSTR("bd_tone")];
        nm_params.bd_click = data_json[PSTR("bd_click")];
        nm_params.bd_noise = data_json[PSTR("bd_noise")];
        nm_params.bd_drive = data_json[PSTR("bd_drive")];
        nm_params.bd_comp = data_json[PSTR("bd_comp")];
        nm_params.bd_spread = data_json[PSTR("bd_spread")];
        nm_params.sn_tone1 = data_json[PSTR("sn_tone1")];
        nm_params.sn_tone2 = data_json[PSTR("sn_tone2")];
        nm_params.sn_tone_mix = data_json[PSTR("sn_tone_mix")];
        nm_params.sn_pitch_env = data_json[PSTR("sn_pitch_env")];
        nm_params.sn_decay = data_json[PSTR("sn_decay")];
        nm_params.sn_noise = data_json[PSTR("sn_noise")];
        nm_params.sn_bp_freq = data_json[PSTR("sn_bp_freq")];
        nm_params.sn_bp_q = data_json[PSTR("sn_bp_q")];
        nm_params.sn_snap = data_json[PSTR("sn_snap")];
        nm_params.sn_drive = data_json[PSTR("sn_drive")];
        nm_params.sn_spread = data_json[PSTR("sn_spread")];
        nm_params.tom_pitch = data_json[PSTR("tom_pitch")];
        nm_params.tom_decay = data_json[PSTR("tom_decay")];
        nm_params.tom_pitch_env = data_json[PSTR("tom_pitch_env")];
        nm_params.tom_tone = data_json[PSTR("tom_tone")];
        nm_params.tom_noise = data_json[PSTR("tom_noise")];
        nm_params.tom_spread = data_json[PSTR("tom_spread")];
        nm_params.conga_pitch = data_json[PSTR("conga_pitch")];
        nm_params.conga_decay = data_json[PSTR("conga_decay")];
        nm_params.conga_tone = data_json[PSTR("conga_tone")];
        nm_params.conga_pitch_env = data_json[PSTR("conga_pitch_env")];
        nm_params.conga_noise = data_json[PSTR("conga_noise")];
        nm_params.conga_spread = data_json[PSTR("conga_spread")];
        nm_params.rim_decay = data_json[PSTR("rim_decay")];
        nm_params.rim_tone = data_json[PSTR("rim_tone")];
        nm_params.rim_pitch = data_json[PSTR("rim_pitch")];
        nm_params.rim_mod_freq = data_json[PSTR("rim_mod_freq")];
        nm_params.rim_noise_bp_freq = data_json[PSTR("rim_noise_bp_freq")];
        nm_params.rim_drive = data_json[PSTR("rim_drive")];
        nm_params.rim_click_level = data_json[PSTR("rim_click_level")];
        nm_params.rim_noise_level = data_json[PSTR("rim_noise_level")];
        nm_params.rim_spread = data_json[PSTR("rim_spread")];
        nm_params.clap_repeats = data_json[PSTR("clap_repeats")];
        nm_params.clap_spread = data_json[PSTR("clap_spread")];
        nm_params.clap_tail = data_json[PSTR("clap_tail")];
        nm_params.clap_bp_hz = data_json[PSTR("clap_bp_hz")];
        nm_params.clap_bp_q = data_json[PSTR("clap_bp_q")];
        nm_params.clap_decay = data_json[PSTR("clap_decay")];
        nm_params.clap_drive = data_json[PSTR("clap_drive")];
        nm_params.hh_mode = data_json[PSTR("hh_mode")];
        nm_params.hh_tone = data_json[PSTR("hh_tone")];
        nm_params.hh_noise = data_json[PSTR("hh_noise")];
        nm_params.hh_bp_hz = data_json[PSTR("hh_bp_hz")];
        nm_params.hh_bp_q = data_json[PSTR("hh_bp_q")];
        nm_params.hh_decay = data_json[PSTR("hh_decay")];
        nm_params.hh_drive = data_json[PSTR("hh_drive")];
        nm_params.hh_detune = data_json[PSTR("hh_detune")];
        nm_params.hh_spread = data_json[PSTR("hh_spread")];
        nm_params.crash_tone = data_json[PSTR("crash_tone")];
        nm_params.crash_bp_hz = data_json[PSTR("crash_bp_hz")];
        nm_params.crash_bp_q = data_json[PSTR("crash_bp_q")];
        nm_params.crash_decay = data_json[PSTR("crash_decay")];
        nm_params.crash_spread = data_json[PSTR("crash_spread")];
        nm_params.ride_tone = data_json[PSTR("ride_tone")];
        nm_params.ride_bp_hz = data_json[PSTR("ride_bp_hz")];
        nm_params.ride_bp_q = data_json[PSTR("ride_bp_q")];
        nm_params.ride_decay = data_json[PSTR("ride_decay")];
        nm_params.ride_spread = data_json[PSTR("ride_spread")];
        nm_params.cb_freq1 = data_json[PSTR("cb_freq1")];
        nm_params.cb_freq2 = data_json[PSTR("cb_freq2")];
        nm_params.cb_amp_attack = data_json[PSTR("cb_amp_attack")];
        nm_params.cb_amp_decay = data_json[PSTR("cb_amp_decay")];
        nm_params.cb_tone_balance = data_json[PSTR("cb_tone_balance")];
        nm_params.cb_noise = data_json[PSTR("cb_noise")];
        nm_params.cb_drive = data_json[PSTR("cb_drive")];
        nm_params.cb_spread = data_json[PSTR("cb_spread")];
        nm_params.claves_hz = data_json[PSTR("claves_hz")];
        nm_params.claves_decay = data_json[PSTR("claves_decay")];
        nm_params.claves_drive = data_json[PSTR("claves_drive")];
        nm_params.claves_spread = data_json[PSTR("claves_spread")];
        nm_params.mar_bp_hz = data_json[PSTR("mar_bp_hz")];
        nm_params.mar_bp_q = data_json[PSTR("mar_bp_q")];
        nm_params.mar_decay = data_json[PSTR("mar_decay")];
        nm_params.mar_spread = data_json[PSTR("mar_spread")];
        nm_params.zap_pitch_start = data_json[PSTR("zap_pitch_start")];
        nm_params.zap_pitch_end = data_json[PSTR("zap_pitch_end")];
        nm_params.zap_decay = data_json[PSTR("zap_decay")];
        nm_params.zap_spread = data_json[PSTR("zap_spread")];
        nm_params.snap_decay = data_json[PSTR("snap_decay")];
        nm_params.snap_tone = data_json[PSTR("snap_tone")];
        nm_params.snap_pitch = data_json[PSTR("snap_pitch")];
        nm_params.snap_drive = data_json[PSTR("snap_drive")];
        nm_params.snap_spread = data_json[PSTR("snap_spread")];
        nm_params.synth_midi_note = data_json[PSTR("synth_midi_note")];
        nm_params.synth_attack = data_json[PSTR("synth_attack")];
        nm_params.synth_decay = data_json[PSTR("synth_decay")];
        nm_params.synth_sustain_level = data_json[PSTR("synth_sustain_level")];
        nm_params.synth_release = data_json[PSTR("synth_release")];
        nm_params.synth_filter_cutoff = data_json[PSTR("synth_filter_cutoff")];
        nm_params.synth_filter_resonance = data_json[PSTR("synth_filter_resonance")];
        nm_params.synth_filter_env_amount = data_json[PSTR("synth_filter_env_amount")];
        nm_params.synth_filter_env_attack = data_json[PSTR("synth_filter_env_attack")];
        nm_params.synth_filter_env_decay = data_json[PSTR("synth_filter_env_decay")];
        nm_params.synth_filter_env_release = data_json[PSTR("synth_filter_env_release")];
        nm_params.synth_waveform_mix = data_json[PSTR("synth_waveform_mix")];
        nm_params.synth_octave_mix = data_json[PSTR("synth_octave_mix")];
        nm_params.synth_detune = data_json[PSTR("synth_detune")];
        nm_params.synth_noise_level = data_json[PSTR("synth_noise_level")];
        nm_params.synth_noise_decay = data_json[PSTR("synth_noise_decay")];

        nm_params.synth_pulse_width = data_json[PSTR("synth_pulse_width")];
        nm_params.synth_waveform = data_json[PSTR("synth_waveform")];

      }
    }
  }
}

FLASHMEM void save_sd_noisemaker_json(void)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s.json"), CONFIG_NOISEMAKER);

#ifdef DEBUG
    LOG.print(F("Saving sys config to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      data_json[PSTR("category")] = nm_params.category;
      data_json[PSTR("mode")] = nm_params.mode;
      data_json[PSTR("randomizer")] = nm_params.randomizer;
      data_json[PSTR("stereo_mode")] = nm_params.stereo_mode;
      data_json[PSTR("stereo_width")] = nm_params.stereo_width;
      data_json[PSTR("reverb_enable")] = nm_params.reverb_enable;
      data_json[PSTR("reverb_room_size")] = nm_params.reverb_room_size;
      data_json[PSTR("reverb_damping")] = nm_params.reverb_damping;
      data_json[PSTR("reverb_wet")] = nm_params.reverb_wet;
      data_json[PSTR("reverb_dry")] = nm_params.reverb_dry;
      data_json[PSTR("reverb_width")] = nm_params.reverb_width;
      data_json[PSTR("accent")] = nm_params.accent;
      data_json[PSTR("bd_pitch")] = nm_params.bd_pitch;
      data_json[PSTR("bd_pitch_env")] = nm_params.bd_pitch_env;
      data_json[PSTR("bd_pitch_decay")] = nm_params.bd_pitch_decay;
      data_json[PSTR("bd_attack")] = nm_params.bd_attack;
      data_json[PSTR("bd_decay")] = nm_params.bd_decay;
      data_json[PSTR("bd_release")] = nm_params.bd_release;
      data_json[PSTR("bd_tone")] = nm_params.bd_tone;
      data_json[PSTR("bd_click")] = nm_params.bd_click;
      data_json[PSTR("bd_noise")] = nm_params.bd_noise;
      data_json[PSTR("bd_drive")] = nm_params.bd_drive;
      data_json[PSTR("bd_comp")] = nm_params.bd_comp;
      data_json[PSTR("bd_spread")] = nm_params.bd_spread;
      data_json[PSTR("sn_tone1")] = nm_params.sn_tone1;
      data_json[PSTR("sn_tone2")] = nm_params.sn_tone2;
      data_json[PSTR("sn_tone_mix")] = nm_params.sn_tone_mix;
      data_json[PSTR("sn_pitch_env")] = nm_params.sn_pitch_env;
      data_json[PSTR("sn_decay")] = nm_params.sn_decay;
      data_json[PSTR("sn_noise")] = nm_params.sn_noise;
      data_json[PSTR("sn_bp_freq")] = nm_params.sn_bp_freq;
      data_json[PSTR("sn_bp_q")] = nm_params.sn_bp_q;
      data_json[PSTR("sn_snap")] = nm_params.sn_snap;
      data_json[PSTR("sn_drive")] = nm_params.sn_drive;
      data_json[PSTR("sn_spread")] = nm_params.sn_spread;
      data_json[PSTR("tom_pitch")] = nm_params.tom_pitch;
      data_json[PSTR("tom_decay")] = nm_params.tom_decay;
      data_json[PSTR("tom_pitch_env")] = nm_params.tom_pitch_env;
      data_json[PSTR("tom_tone")] = nm_params.tom_tone;
      data_json[PSTR("tom_noise")] = nm_params.tom_noise;
      data_json[PSTR("tom_spread")] = nm_params.tom_spread;
      data_json[PSTR("conga_pitch")] = nm_params.conga_pitch;
      data_json[PSTR("conga_decay")] = nm_params.conga_decay;
      data_json[PSTR("conga_tone")] = nm_params.conga_tone;
      data_json[PSTR("conga_pitch_env")] = nm_params.conga_pitch_env;
      data_json[PSTR("conga_noise")] = nm_params.conga_noise;
      data_json[PSTR("conga_spread")] = nm_params.conga_spread;
      data_json[PSTR("rim_decay")] = nm_params.rim_decay;
      data_json[PSTR("rim_tone")] = nm_params.rim_tone;
      data_json[PSTR("rim_pitch")] = nm_params.rim_pitch;
      data_json[PSTR("rim_mod_freq")] = nm_params.rim_mod_freq;
      data_json[PSTR("rim_noise_bp_freq")] = nm_params.rim_noise_bp_freq;
      data_json[PSTR("rim_drive")] = nm_params.rim_drive;
      data_json[PSTR("rim_click_level")] = nm_params.rim_click_level;
      data_json[PSTR("rim_noise_level")] = nm_params.rim_noise_level;
      data_json[PSTR("rim_spread")] = nm_params.rim_spread;
      data_json[PSTR("clap_repeats")] = nm_params.clap_repeats;
      data_json[PSTR("clap_spread")] = nm_params.clap_spread;
      data_json[PSTR("clap_tail")] = nm_params.clap_tail;
      data_json[PSTR("clap_bp_hz")] = nm_params.clap_bp_hz;
      data_json[PSTR("clap_bp_q")] = nm_params.clap_bp_q;
      data_json[PSTR("clap_decay")] = nm_params.clap_decay;
      data_json[PSTR("clap_drive")] = nm_params.clap_drive;
      data_json[PSTR("hh_mode")] = nm_params.hh_mode;
      data_json[PSTR("hh_tone")] = nm_params.hh_tone;
      data_json[PSTR("hh_noise")] = nm_params.hh_noise;
      data_json[PSTR("hh_bp_hz")] = nm_params.hh_bp_hz;
      data_json[PSTR("hh_bp_q")] = nm_params.hh_bp_q;
      data_json[PSTR("hh_decay")] = nm_params.hh_decay;
      data_json[PSTR("hh_drive")] = nm_params.hh_drive;
      data_json[PSTR("hh_detune")] = nm_params.hh_detune;
      data_json[PSTR("hh_spread")] = nm_params.hh_spread;
      data_json[PSTR("crash_tone")] = nm_params.crash_tone;
      data_json[PSTR("crash_bp_hz")] = nm_params.crash_bp_hz;
      data_json[PSTR("crash_bp_q")] = nm_params.crash_bp_q;
      data_json[PSTR("crash_decay")] = nm_params.crash_decay;
      data_json[PSTR("crash_spread")] = nm_params.crash_spread;
      data_json[PSTR("ride_tone")] = nm_params.ride_tone;
      data_json[PSTR("ride_bp_hz")] = nm_params.ride_bp_hz;
      data_json[PSTR("ride_bp_q")] = nm_params.ride_bp_q;
      data_json[PSTR("ride_decay")] = nm_params.ride_decay;
      data_json[PSTR("ride_spread")] = nm_params.ride_spread;
      data_json[PSTR("cb_freq1")] = nm_params.cb_freq1;
      data_json[PSTR("cb_freq2")] = nm_params.cb_freq2;
      data_json[PSTR("cb_amp_attack")] = nm_params.cb_amp_attack;
      data_json[PSTR("cb_amp_decay")] = nm_params.cb_amp_decay;
      data_json[PSTR("cb_tone_balance")] = nm_params.cb_tone_balance;
      data_json[PSTR("cb_noise")] = nm_params.cb_noise;
      data_json[PSTR("cb_drive")] = nm_params.cb_drive;
      data_json[PSTR("cb_spread")] = nm_params.cb_spread;
      data_json[PSTR("claves_hz")] = nm_params.claves_hz;
      data_json[PSTR("claves_decay")] = nm_params.claves_decay;
      data_json[PSTR("claves_drive")] = nm_params.claves_drive;
      data_json[PSTR("claves_spread")] = nm_params.claves_spread;
      data_json[PSTR("mar_bp_hz")] = nm_params.mar_bp_hz;
      data_json[PSTR("mar_bp_q")] = nm_params.mar_bp_q;
      data_json[PSTR("mar_decay")] = nm_params.mar_decay;
      data_json[PSTR("mar_spread")] = nm_params.mar_spread;
      data_json[PSTR("zap_pitch_start")] = nm_params.zap_pitch_start;
      data_json[PSTR("zap_pitch_end")] = nm_params.zap_pitch_end;
      data_json[PSTR("zap_decay")] = nm_params.zap_decay;
      data_json[PSTR("zap_spread")] = nm_params.zap_spread;
      data_json[PSTR("snap_decay")] = nm_params.snap_decay;
      data_json[PSTR("snap_tone")] = nm_params.snap_tone;
      data_json[PSTR("snap_pitch")] = nm_params.snap_pitch;
      data_json[PSTR("snap_drive")] = nm_params.snap_drive;
      data_json[PSTR("snap_spread")] = nm_params.snap_spread;
      data_json[PSTR("synth_midi_note")] = nm_params.synth_midi_note;
      data_json[PSTR("synth_attack")] = nm_params.synth_attack;
      data_json[PSTR("synth_decay")] = nm_params.synth_decay;
      data_json[PSTR("synth_sustain_level")] = nm_params.synth_sustain_level;
      data_json[PSTR("synth_release")] = nm_params.synth_release;
      data_json[PSTR("synth_filter_cutoff")] = nm_params.synth_filter_cutoff;
      data_json[PSTR("synth_filter_resonance")] = nm_params.synth_filter_resonance;
      data_json[PSTR("synth_filter_env_amount")] = nm_params.synth_filter_env_amount;
      data_json[PSTR("synth_filter_env_attack")] = nm_params.synth_filter_env_attack;
      data_json[PSTR("synth_filter_env_decay")] = nm_params.synth_filter_env_decay;
      data_json[PSTR("synth_filter_env_release")] = nm_params.synth_filter_env_release;
      data_json[PSTR("synth_waveform_mix")] = nm_params.synth_waveform_mix;
      data_json[PSTR("synth_octave_mix")] = nm_params.synth_octave_mix;
      data_json[PSTR("synth_detune")] = nm_params.synth_detune;
      data_json[PSTR("synth_noise_level")] = nm_params.synth_noise_level;
      data_json[PSTR("synth_noise_decay")] = nm_params.synth_noise_decay;
      data_json[PSTR("synth_pulse_width")] = nm_params.synth_pulse_width;
      data_json[PSTR("synth_waveform")] = nm_params.synth_waveform;

      serializeJsonPretty(data_json, json);
      json.close();
    }
    json.close();
  }
}

#endif

/******************************************************************************
   SD BRAIDS
 ******************************************************************************/
extern uint8_t braids_presetno;

bool save_sd_braids_json(uint8_t number, uint8_t braidsmode);
static void save_sd_braids_slot0_from_perf();

// the preset name in the file that was read; it can be missing, too long, or the file is damaged
FLASHMEM static void copy_braids_name(char* to, bool readable)
{
  const char* s = g_json_doc[PSTR("name")] | "";
  strlcpy(to, !readable ? PSTR("-DAMAGED FILE-") : s[0] ? s : PSTR("---NO NAME---"), BRAIDS_NAME_LEN + 1);
}

FLASHMEM bool get_sd_braids_name(uint8_t number, uint8_t mode)
{

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/BRAIDS/pb%02d.json"), number);
    if (SD.exists(filename))
    {
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        json.setTimeout(0);                     // at the end of a cut-off file: do not wait for more
        const bool readable = !deserializeJson(data_json, json) && !data_json.isNull();
        json.close();
        if (mode == 0)
        {
          if (check_sd_braids_patch_exists(number))
            copy_braids_name(braids_osc.name, readable);
          else
            strcpy(braids_osc.name, PSTR("-----EMPTY-----"));
        }
        else if (mode == 1)
        {
          if (check_sd_braids_patch_exists(number))
            copy_braids_name(braids_osc.temp_name, readable);
          else
            strcpy(braids_osc.temp_name, PSTR("-----EMPTY-----"));
        }
      }
      return (true);
    }
  }
  return (false);
}

FLASHMEM bool load_sd_braids_json(uint8_t number, uint8_t braidsmode)
{
  // mode 0 = default/performance , mode 1 = individual braids patch/preset system in /BRAIDS/ folder
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    if (braidsmode == 0)
      snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, BRAIDS_CONFIG_NAME);
    else if (braidsmode == 1)
      snprintf(filename, sizeof(filename), PSTR("/BRAIDS/pb%02d.json"), number);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found braids configuration"));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        json.setTimeout(0);                     // at the end of a cut-off file: do not wait for more
        const bool readable = !deserializeJson(data_json, json) && !data_json.isNull();

        json.close();
        if (!readable)
          return (false);                       // a damaged file: the sound stays as it is

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        // serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        braids_osc.sound_intensity = data_json[PSTR("vol")];
        braids_osc.algo = constrain(data_json[PSTR("algo")] | 0, 0, 42);     // (an index into tables)
        braids_osc.color = data_json[PSTR("color")];
        braids_osc.timbre = data_json[PSTR("timbre")];
        braids_osc.coarse = data_json[PSTR("coarse")];
        braids_osc.env_attack = data_json[PSTR("attack")];
        braids_osc.env_decay = data_json[PSTR("decay")];
        braids_osc.env_sustain = data_json[PSTR("sustain")];
        braids_osc.env_release = data_json[PSTR("release")];
        braids_osc.filter_mode = constrain(data_json[PSTR("filter_mode")] | 0, 0, 3);
        braids_osc.filter_freq_from = data_json[PSTR("freq_from")];
        braids_osc.filter_freq_to = data_json[PSTR("freq_to")];
        braids_osc.filter_resonance = data_json[PSTR("res")];
        braids_osc.filter_speed = data_json[PSTR("filter_speed")];
        braids_osc.rev_send = data_json[PSTR("rev")];
        braids_osc.flanger = data_json[PSTR("flanger")];
        braids_osc.flanger_spread = data_json[PSTR("flanger_spread")];
        braids_osc.delay_send_1 = data_json[PSTR("delay_1")];
        braids_osc.delay_send_2 = data_json[PSTR("delay_2")];
        braids_osc.midi_channel = data_json[PSTR("midi")];
        braids_osc.pan = data_json[PSTR("pan")];
        braids_osc.sidechain_send = data_json[PSTR("sidechain_send")];

        if (braidsmode == 0)
        {
          strcpy(braids_osc.name, PSTR("---FROM PERF---"));
          braids_presetno = 0;
          save_sd_braids_slot0_from_perf();
        }
        else if (braidsmode == 1)
        {
          if (check_sd_braids_patch_exists(number))
            copy_braids_name(braids_osc.name, readable);
          else
            strcpy(braids_osc.name, PSTR("-----EMPTY-----"));
        }
        braids_update_all_settings();
        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }

  return (false);
}

// preset slot 0 ("FROM PERF") as save_sd_braids_json(0, 1) wrote it last: braids_preset_hash()
static uint32_t braids_slot0_hash;
static bool braids_slot0_known = false;  // false: not written since boot, or written by someone else

// what save_sd_braids_json(n, 1) writes, hashed (FNV-1a)
FLASHMEM static uint32_t braids_preset_hash()
{
  const int32_t v[] = { braids_osc.sound_intensity, braids_osc.algo, braids_osc.color, braids_osc.timbre, braids_osc.coarse,
                        braids_osc.env_attack, braids_osc.env_decay, braids_osc.env_sustain, braids_osc.env_release,
                        braids_osc.filter_mode, braids_osc.filter_freq_from, braids_osc.filter_freq_to, braids_osc.filter_resonance,
                        braids_osc.filter_speed, braids_osc.rev_send, braids_osc.flanger, braids_osc.flanger_spread,
                        braids_osc.delay_send_1, braids_osc.delay_send_2, braids_osc.midi_channel, braids_osc.pan,
                        braids_osc.sidechain_send };
  uint32_t hash = 2166136261u;
  const uint8_t* p = (const uint8_t*)v;
  for (size_t i = 0; i < sizeof(v); i++)
    hash = (hash ^ p[i]) * 16777619u;
  for (const char* c = braids_osc.name; *c; c++)
    hash = (hash ^ (uint8_t)*c) * 16777619u;
  return hash;
}

// slot 0 gets the braids settings of each performance loaded: written only when they differ from what the
// card has (a write on every performance load, e.g. with PREVIEW, wore the card and took milliseconds)
FLASHMEM static void save_sd_braids_slot0_from_perf()
{
  const uint32_t hash = braids_preset_hash();
  if (braids_slot0_known && braids_slot0_hash == hash && check_sd_braids_patch_exists(0))
    return;
  if (save_sd_braids_json(0, 1))
  {
    braids_slot0_hash = hash;
    braids_slot0_known = true;
  }
}

// a new name for a preset in /BRAIDS/, its sound stays as it is in the file
FLASHMEM bool rename_sd_braids_json(uint8_t number, const char* name)
{
  if (sd_card_internal < 1)
    return (false);
  snprintf(filename, sizeof(filename), PSTR("/BRAIDS/pb%02d.json"), number);
  json = SD.open(filename);
  if (!json)
    return (false);
  auto& data_json = g_json_doc; data_json.clear();
  const bool ok = !deserializeJson(data_json, json);
  json.close();
  if (!ok)
    return (false);
  if (number == 0)
    braids_slot0_known = false;
  data_json[PSTR("name")] = name;
  SD.remove(filename);
  json = SD.open(filename, FILE_WRITE);
  if (!json)
    return (false);
  serializeJsonPretty(data_json, json);
  json.close();
  return (true);
}

FLASHMEM bool save_sd_braids_json(uint8_t number, uint8_t braidsmode)
{
  // mode 0 = default/performance , mode 1 = individual braids patch/preset system in /BRAIDS/ folder
  if (braidsmode == 1 && number == 0)
    braids_slot0_known = false;  // save_sd_braids_slot0_from_perf() sets it after a write of its own
  if (sd_card_internal > 0)
  {
    if (braidsmode == 0)
      snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, BRAIDS_CONFIG_NAME);
    else if (braidsmode == 1)
      snprintf(filename, sizeof(filename), PSTR("/BRAIDS/pb%02d.json"), number);

#ifdef DEBUG
    LOG.print(F("Saving braids"));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      data_json[PSTR("vol")] = braids_osc.sound_intensity;
      data_json[PSTR("algo")] = braids_osc.algo;
      data_json[PSTR("color")] = braids_osc.color;
      data_json[PSTR("timbre")] = braids_osc.timbre;
      data_json[PSTR("coarse")] = braids_osc.coarse;
      data_json[PSTR("attack")] = braids_osc.env_attack;
      data_json[PSTR("decay")] = braids_osc.env_decay;
      data_json[PSTR("sustain")] = braids_osc.env_sustain;
      data_json[PSTR("release")] = braids_osc.env_release;
      data_json[PSTR("filter_mode")] = braids_osc.filter_mode;
      data_json[PSTR("freq_from")] = braids_osc.filter_freq_from;
      data_json[PSTR("freq_to")] = braids_osc.filter_freq_to;
      data_json[PSTR("res")] = braids_osc.filter_resonance;
      data_json[PSTR("filter_speed")] = braids_osc.filter_speed;
      data_json[PSTR("rev")] = braids_osc.rev_send;
      data_json[PSTR("flanger")] = braids_osc.flanger;
      data_json[PSTR("flanger_spread")] = braids_osc.flanger_spread;
      data_json[PSTR("delay_1")] = braids_osc.delay_send_1;
      data_json[PSTR("delay_2")] = braids_osc.delay_send_2;
      data_json[PSTR("midi")] = braids_osc.midi_channel;
      data_json[PSTR("pan")] = braids_osc.pan;
      data_json[PSTR("sidechain_send")] = braids_osc.sidechain_send;

      if (braidsmode == 0)
        data_json[PSTR("name")] = "-FROM PERF-";
      else if (braidsmode == 1)
        data_json[PSTR("name")] = braids_osc.name;

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }

  return (false);
}


/******************************************************************************
   SD SYNTH DRUMS: a kit = per key: note, model, knobs, key settings, plus the kit's name.
   Two homes: the performance (/PERFORMANCE/<n>/synthdrm.json, saved and loaded with it) and the global presets
   (/SYNTHDRUMS/pbNN.json, picked on the Synth Drums page). The MIDI channel is not part of a kit, it lives with the
   other channel settings in sequencer.json. The mixer level ("level") is saved with the performance's file only. A performance without the file (saved before the synth drums existed)
   gets the default kit.
 ******************************************************************************/
FLASHMEM static bool synth_drums_write_file(const char* path, bool with_level = false)
{
  AudioSynthDrums& d = synth_drums();
  SD.remove(path);
  json = SD.open(path, FILE_WRITE);
  if (json)
  {
    auto& data_json = g_json_doc; data_json.clear();
    data_json[PSTR("version")] = 1;
    data_json[PSTR("name")] = synth_drums_kit_name;
    data_json[PSTR("source")] = synth_drums_kit_source;
    if (with_level)
      data_json[PSTR("level")] = synth_drums_level_get();   // the mixer's SYNTH DRM level: the performance's, not part of a global kit
    for (uint8_t k = 0; k < AudioSynthDrums::kKeys; k++)
    {
      JsonObject key = data_json[PSTR("keys")].createNestedObject();
      key[PSTR("note")] = d.note(k);
      key[PSTR("model")] = d.model(k);
      if (d.sampleName(k)[0])
        key[PSTR("sample")] = d.sampleName(k);          // the name of the drum sample the key was made with
      JsonArray knobs = key.createNestedArray(PSTR("knobs"));
      for (uint8_t i = 0; i < AudioSynthDrums::kKnobs; i++)
        knobs.add(d.knob(k, i));
      JsonArray params = key.createNestedArray(PSTR("params"));
      for (uint8_t i = 0; i < AudioSynthDrums::kKeyParams; i++)
        params.add(d.keyParam(k, (AudioSynthDrums::KeyParam)i));
    }
    serializeJsonPretty(data_json, json);
    json.close();
    return true;
  }
  return false;
}

// Reads the file into g_json_doc; false when it is missing or broken.
FLASHMEM static bool synth_drums_read_file(const char* path)
{
  if (!SD.exists(path))
  {
    return false;
  }
  json = SD.open(path);
  if (!json)
  {
    return false;
  }
  auto& data_json = g_json_doc; data_json.clear();
  DeserializationError err = deserializeJson(data_json, json);
  json.close();
  return !err;
}

// Replaces the current kit with what g_json_doc holds; whatever it lacks stays default.
FLASHMEM static void synth_drums_apply_doc()
{
  AudioSynthDrums& d = synth_drums();
  auto& data_json = g_json_doc;
  d.loadDefaultKit();
  strlcpy(synth_drums_kit_name, data_json[PSTR("name")] | "", sizeof synth_drums_kit_name);
  synth_drums_kit_source = data_json[PSTR("source")] | (int)SYNTH_DRUMS_FROM_PERFORMANCE;

  JsonArray keys = data_json[PSTR("keys")];
  uint8_t k = 0;
  for (JsonObject key : keys)
  {
    if (k >= AudioSynthDrums::kKeys)
      break;
    if (key.containsKey(PSTR("note")))
      d.setNote(k, key[PSTR("note")]);
    if (key.containsKey(PSTR("model")))
    {
      uint8_t m = key[PSTR("model")];
      if (m < AudioSynthDrums::kModels)
        d.setModel(k, m); // loads the model's default knobs first, the saved ones follow
    }
    if (key.containsKey(PSTR("sample")))
      d.setSampleName(k, key[PSTR("sample")] | "");
    JsonArray knobs = key[PSTR("knobs")];
    uint8_t i = 0;
    for (JsonVariant v : knobs)
    {
      if (i >= AudioSynthDrums::kKnobs)
        break;
      d.setKnob(k, i++, constrain((int)v, 0, 127));
    }
    JsonArray params = key[PSTR("params")];
    i = 0;
    for (JsonVariant v : params)
    {
      if (i >= AudioSynthDrums::kKeyParams)
        break;
      d.setKeyParam(k, (AudioSynthDrums::KeyParam)i++, constrain((int)v, 0, 127));
    }
    k++;
  }
}

FLASHMEM bool save_sd_synth_drums_json(uint8_t number)
{
  synth_drums_drop_stash(); // what is saved is the kit as it is now
  if (sd_card_internal <= 0)
    return false;
  // from now on the kit that plays is the performance's own kit: the page shows "00:PERF"
  synth_drums_kit_source = SYNTH_DRUMS_FROM_PERFORMANCE;
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SYNTH_DRUMS_CONFIG_NAME);
  return synth_drums_write_file(filename, true);
}

FLASHMEM bool load_sd_synth_drums_json(uint8_t number)
{
  synth_drums_drop_stash(); // a loaded performance brings its own kit
  if (sd_card_internal <= 0)
    return false;
  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SYNTH_DRUMS_CONFIG_NAME);
  if (!synth_drums_read_file(filename))
  {
    synth_drums().loadDefaultKit(); // no (or a broken) file: the default kit
    synth_drums_kit_name[0] = 0;
    synth_drums_kit_source = SYNTH_DRUMS_FROM_PERFORMANCE;
    synth_drums_set_level(100);
    return false;
  }
  synth_drums_apply_doc();
  synth_drums_set_level(constrain((int)(g_json_doc[PSTR("level")] | 100), 0, 100));   // none in older files: full
  // the kit loaded with the performance is the performance's own kit ("00:PERF"), whichever preset it was made from
  synth_drums_kit_source = SYNTH_DRUMS_FROM_PERFORMANCE;
  return true;
}

FLASHMEM bool save_sd_synth_drums_preset(uint8_t slot)
{
  if (sd_card_internal <= 0 || slot > 99)
    return false;
  if (!SD.exists(SYNTH_DRUMS_PRESET_PATH))
    SD.mkdir(SYNTH_DRUMS_PRESET_PATH);
  snprintf(filename, sizeof(filename), PSTR("%s/pb%02d.json"), SYNTH_DRUMS_PRESET_PATH, slot);
  const uint8_t old_source = synth_drums_kit_source;
  synth_drums_kit_source = slot; // the file says which slot it is
  const bool ok = synth_drums_write_file(filename);
  if (!ok)
    synth_drums_kit_source = old_source;
  return ok;
}

FLASHMEM bool load_sd_synth_drums_preset(uint8_t slot)
{
  if (sd_card_internal <= 0 || slot > 99)
    return false;
  snprintf(filename, sizeof(filename), PSTR("%s/pb%02d.json"), SYNTH_DRUMS_PRESET_PATH, slot);
  if (!synth_drums_read_file(filename))
    return false;
  synth_drums_apply_doc();
  synth_drums_kit_source = slot; // from now on the kit is tagged as coming from this global slot
  return true;
}

FLASHMEM bool get_sd_synth_drums_preset_name(uint8_t slot, char* name)
{
  name[0] = 0;
  if (sd_card_internal <= 0 || slot > 99)
    return false;
  snprintf(filename, sizeof(filename), PSTR("%s/pb%02d.json"), SYNTH_DRUMS_PRESET_PATH, slot);
  if (!synth_drums_read_file(filename))
    return false;
  strlcpy(name, g_json_doc[PSTR("name")] | "", SYNTH_DRUMS_NAME_LEN + 1);
  return true;
}

/******************************************************************************
   SD TRIO / ANALOG (Analog Synths page)
 ******************************************************************************/
FLASHMEM static bool load_sd_trio_inst(uint8_t number, uint8_t inst)
{
  trio_t& o = trio_osc[inst];
  if (number < 0) return false;
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/trio%s.json"), PERFORMANCE_CONFIG_PATH, number, inst ? "2" : "");

  if (!SD.exists(filename)) return false;
  json = SD.open(filename);
  if (!json) return false;

  auto& data_json = g_json_doc; data_json.clear();
  deserializeJson(data_json, json);
  json.close();

  o.sound_intensity = data_json[PSTR("vol")]  | (uint8_t)100;
  o.wave            = data_json[PSTR("wave")] | (uint8_t)0;
  o.int2            = data_json[PSTR("int2")] | (int8_t)0;
  o.int3            = data_json[PSTR("int3")] | (int8_t)-12;
  o.dtn             = data_json[PSTR("dtn")]  | (uint8_t)6;
  o.mode            = data_json[PSTR("mode")] | (uint8_t)0;
  o.cut             = data_json[PSTR("cut")]  | (uint8_t)80;
  o.res             = data_json[PSTR("res")]  | (uint8_t)40;
  o.pw              = data_json[PSTR("pw")]   | (uint8_t)64;
  o.ktr             = data_json[PSTR("ktr")]  | (uint8_t)0;   // 0 = older files sound unchanged
  o.env_attack      = data_json[PSTR("atk")]  | (uint8_t)10;
  o.env_decay       = data_json[PSTR("dec")]  | (uint8_t)70;
  o.env_sustain     = data_json[PSTR("sus")]  | (uint8_t)90;
  o.env_release     = data_json[PSTR("rel")]  | (uint8_t)60;
  o.rev_send        = data_json[PSTR("rev")]  | (uint8_t)0;
  o.delay_send_1    = data_json[PSTR("dly1")] | (uint8_t)0;
  o.delay_send_2    = data_json[PSTR("dly2")] | (uint8_t)0;
  o.pan             = data_json[PSTR("pan")]  | (uint8_t)20;
  o.midi_channel    = data_json[PSTR("midi")] | (uint8_t)DEFAULT_TRIO_MIDI_CHANNEL;
  o.sidechain_send  = data_json[PSTR("sc")]   | (uint8_t)0;
  o.env_to_cut      = data_json[PSTR("env_to_cut")] | (uint8_t)0;
  o.env_to_pw       = data_json[PSTR("env_to_pw")]  | (uint8_t)0;
  // velocity sensitivity (0..100 %); files saved before this existed get the defaults
  o.vel_to_amp      = constrain((int)(data_json[PSTR("vel_to_amp")] | (uint8_t)60), 0, 100);
  o.vel_to_cut      = constrain((int)(data_json[PSTR("vel_to_cut")] | (uint8_t)20), 0, 100);
  o.transpose       = constrain((int)(data_json[PSTR("transpose")] | (int8_t)0), -24, 24);
  {
    const char* n = data_json[PSTR("name")] | "";
    strncpy(o.name, n, FILENAME_MAX_LEN - 1);
    o.name[FILENAME_MAX_LEN - 1] = '\0';
  }
  trio_update_instance(inst);
  return true;
}

FLASHMEM static bool save_sd_trio_inst(uint8_t number, uint8_t inst)
{
  const trio_t& o = trio_osc[inst];
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/trio%s.json"), PERFORMANCE_CONFIG_PATH, number, inst ? "2" : "");

  SD.remove(filename);
  json = SD.open(filename, FILE_WRITE);
  if (!json) return false;

  auto& data_json = g_json_doc; data_json.clear();
  data_json[PSTR("vol")]  = o.sound_intensity;
  data_json[PSTR("wave")] = o.wave;
  data_json[PSTR("int2")] = o.int2;
  data_json[PSTR("int3")] = o.int3;
  data_json[PSTR("dtn")]  = o.dtn;
  data_json[PSTR("mode")] = o.mode;
  data_json[PSTR("cut")]  = o.cut;
  data_json[PSTR("res")]  = o.res;
  data_json[PSTR("pw")]   = o.pw;
  data_json[PSTR("ktr")]  = o.ktr;
  data_json[PSTR("atk")]  = o.env_attack;
  data_json[PSTR("dec")]  = o.env_decay;
  data_json[PSTR("sus")]  = o.env_sustain;
  data_json[PSTR("rel")]  = o.env_release;
  data_json[PSTR("rev")]  = o.rev_send;
  data_json[PSTR("dly1")] = o.delay_send_1;
  data_json[PSTR("dly2")] = o.delay_send_2;
  data_json[PSTR("pan")]  = o.pan;
  data_json[PSTR("midi")] = o.midi_channel;
  data_json[PSTR("sc")]   = o.sidechain_send;
  data_json[PSTR("name")] = o.name;

  data_json[PSTR("env_to_cut")] = o.env_to_cut;
  data_json[PSTR("env_to_pw")]  = o.env_to_pw;
  data_json[PSTR("vel_to_amp")] = o.vel_to_amp;
  data_json[PSTR("vel_to_cut")] = o.vel_to_cut;
  data_json[PSTR("transpose")]  = o.transpose;

  serializeJsonPretty(data_json, json);
  json.close();
  return true;
}

FLASHMEM static bool load_sd_analog_inst(uint8_t number, uint8_t inst)
{
  analog_t& o = analog_osc[inst];
  if (number < 0) return false;
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/analog%s.json"), PERFORMANCE_CONFIG_PATH, number, inst ? "2" : "");

  if (!SD.exists(filename)) return false;
  json = SD.open(filename);
  if (!json) return false;

  auto& data_json = g_json_doc; data_json.clear();
  deserializeJson(data_json, json);
  json.close();

  o.sound_intensity = data_json[PSTR("vol")]  | (uint8_t)100;
  o.wave            = data_json[PSTR("wave")] | (uint8_t)0;
  o.dtn             = data_json[PSTR("dtn")]  | (uint8_t)10;
  o.mix             = data_json[PSTR("mix")]  | (uint8_t)64;
  o.nois            = data_json[PSTR("nois")] | (uint8_t)0;
  o.cut             = data_json[PSTR("cut")]  | (uint8_t)90;
  o.res             = data_json[PSTR("res")]  | (uint8_t)30;
  o.drv             = data_json[PSTR("drv")]  | (uint8_t)0;
  o.ktr             = data_json[PSTR("ktr")]  | (uint8_t)64;
  o.env_attack      = data_json[PSTR("atk")]  | (uint8_t)10;
  o.env_decay       = data_json[PSTR("dec")]  | (uint8_t)70;
  o.env_sustain     = data_json[PSTR("sus")]  | (uint8_t)90;
  o.env_release     = data_json[PSTR("rel")]  | (uint8_t)60;
  o.rev_send        = data_json[PSTR("rev")]  | (uint8_t)0;
  o.delay_send_1    = data_json[PSTR("dly1")] | (uint8_t)0;
  o.delay_send_2    = data_json[PSTR("dly2")] | (uint8_t)0;
  o.pan             = data_json[PSTR("pan")]  | (uint8_t)20;
  o.midi_channel    = data_json[PSTR("midi")] | (uint8_t)DEFAULT_ANALOG_MIDI_CHANNEL;
  o.sidechain_send  = data_json[PSTR("sc")]   | (uint8_t)0;
  o.env_to_cut      = data_json[PSTR("env_to_cut")] | (uint8_t)0;
  o.env_to_pw       = data_json[PSTR("env_to_pw")]  | (uint8_t)0;
  // velocity sensitivity (0..100 %); files saved before this existed get the defaults
  o.vel_to_amp      = constrain((int)(data_json[PSTR("vel_to_amp")] | (uint8_t)60), 0, 100);
  o.vel_to_cut      = constrain((int)(data_json[PSTR("vel_to_cut")] | (uint8_t)20), 0, 100);
  o.transpose       = constrain((int)(data_json[PSTR("transpose")] | (int8_t)0), -24, 24);
  {
    const char* n = data_json[PSTR("name")] | "";
    strncpy(o.name, n, FILENAME_MAX_LEN - 1);
    o.name[FILENAME_MAX_LEN - 1] = '\0';
  }
  analog_update_instance(inst);
  return true;
}

FLASHMEM static bool save_sd_analog_inst(uint8_t number, uint8_t inst)
{
  const analog_t& o = analog_osc[inst];
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/analog%s.json"), PERFORMANCE_CONFIG_PATH, number, inst ? "2" : "");

  SD.remove(filename);
  json = SD.open(filename, FILE_WRITE);
  if (!json) return false;

  auto& data_json = g_json_doc; data_json.clear();
  data_json[PSTR("vol")]  = o.sound_intensity;
  data_json[PSTR("wave")] = o.wave;
  data_json[PSTR("dtn")]  = o.dtn;
  data_json[PSTR("mix")]  = o.mix;
  data_json[PSTR("nois")] = o.nois;
  data_json[PSTR("cut")]  = o.cut;
  data_json[PSTR("res")]  = o.res;
  data_json[PSTR("drv")]  = o.drv;
  data_json[PSTR("ktr")]  = o.ktr;
  data_json[PSTR("atk")]  = o.env_attack;
  data_json[PSTR("dec")]  = o.env_decay;
  data_json[PSTR("sus")]  = o.env_sustain;
  data_json[PSTR("rel")]  = o.env_release;
  data_json[PSTR("rev")]  = o.rev_send;
  data_json[PSTR("dly1")] = o.delay_send_1;
  data_json[PSTR("dly2")] = o.delay_send_2;
  data_json[PSTR("pan")]  = o.pan;
  data_json[PSTR("midi")] = o.midi_channel;
  data_json[PSTR("transpose")] = o.transpose;
  data_json[PSTR("sc")]   = o.sidechain_send;
  data_json[PSTR("name")] = o.name;
  data_json[PSTR("env_to_cut")] = o.env_to_cut;
  data_json[PSTR("env_to_pw")]  = o.env_to_pw;
  data_json[PSTR("vel_to_amp")] = o.vel_to_amp;
  data_json[PSTR("vel_to_cut")] = o.vel_to_cut;

  serializeJsonPretty(data_json, json);
  json.close();
  return true;
}

// TRIO 1 / TRIO 2 and ANALOG 1 / ANALOG 2: trio.json / trio2.json,
// analog.json / analog2.json. A performance saved before the second
// instance existed has no trio2.json / analog2.json: instance 2 gets its
// defaults (MIDI channel OFF), so it does not keep the previous performance.
FLASHMEM static void trio_inst_defaults(uint8_t inst)
{
  trio_t& o = trio_osc[inst];
  memset(&o, 0, sizeof(o));
  o.sound_intensity = 100;
  o.midi_channel = inst ? MIDI_CHANNEL_OFF : DEFAULT_TRIO_MIDI_CHANNEL;
  o.pan = PANORAMA_DEFAULT;
  o.rev_send = 50;
  o.env_to_cut = 40;
  o.vel_to_amp = 60;
  o.vel_to_cut = 20;
  as_apply_trio_preset(inst, 0);
}

FLASHMEM static void analog_inst_defaults(uint8_t inst)
{
  analog_t& o = analog_osc[inst];
  memset(&o, 0, sizeof(o));
  o.sound_intensity = 100;
  o.midi_channel = inst ? MIDI_CHANNEL_OFF : DEFAULT_ANALOG_MIDI_CHANNEL;
  o.pan = PANORAMA_DEFAULT;
  o.rev_send = 50;
  o.env_to_cut = 40;
  o.vel_to_amp = 60;
  o.vel_to_cut = 20;
  as_apply_analog_preset(inst, 0);
}

FLASHMEM bool load_sd_trio_json(uint8_t number)
{
  bool ok = load_sd_trio_inst(number, 0);
  for (uint8_t i = 1; i < NUM_TRIO_INST; i++)
    if (!load_sd_trio_inst(number, i)) trio_inst_defaults(i);
  return ok;
}

FLASHMEM bool save_sd_trio_json(uint8_t number)
{
  bool ok = true;
  for (uint8_t i = 0; i < NUM_TRIO_INST; i++)
    ok = save_sd_trio_inst(number, i) && ok;
  return ok;
}

#ifdef LXR_DRUMS
#include <synth_lxr.h>
extern AudioSynthLXR lxr_drums;
#include "lxr_drums/lxrdrums.h"

char lxrdrums_kit_name[9] = "Initkit";

// the kit with the performance (lxrdrums.json; performances saved before
// 2.0.13 have it as synthdrums.json, same format: as their old sequencer
// data, which useq_performance_load() imports, they keep their kit); a
// performance without one gets the init kit
FLASHMEM bool load_sd_lxrdrums_json(uint8_t number)
{
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, LXR_DRUMS_CONFIG_NAME);

  const uint16_t size = lxr_engine_kit_size();
  uint8_t params[size];
  uint8_t engines[LXR_ENGINE_SLOTS];
  bool found = false;
  int16_t morph_slot = -1;
  uint8_t morph = 0;

  if (!SD.exists(filename))
    snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, LXR_DRUMS_OLD_CONFIG_NAME);
  if (SD.exists(filename)) {
    json = SD.open(filename);
    if (json) {
      auto& data_json = g_json_doc; data_json.clear();
      if (!deserializeJson(data_json, json)) {
        JsonArray kit = data_json["kit"];
        for (uint16_t i = 0; i < size; i++)
          params[i] = i < kit.size() ? (uint8_t)kit[i] : 0;
        // the engine of each slot (without: the stock engines)
        uint8_t block[LXR_ENGINE_BLOCK_SIZE];
        lxr_engine_decode_engines(block, 0, engines);
        JsonArray engine = data_json["engines"];
        for (uint8_t i = 0; i < LXR_ENGINE_SLOTS && i < engine.size(); i++)
          engines[i] = engine[i];
        lxrdrums_note_track = min((uint8_t)(data_json["note_voice"] | 0), (uint8_t)(LXR_ENGINE_TRACKS - 1));
        morph_slot = data_json["morph_kit"] | -1;
        const int16_t morph_bank = find_sd_lxrdrums_bank(data_json["morph_bank"] | "");
        morph_slot = morph_slot >= 0 && morph_bank >= 0 ? morph_bank * LXRDRUMS_KIT_SLOTS + morph_slot % LXRDRUMS_KIT_SLOTS : -1;
        lxrdrums_reverb_send = min((uint8_t)(data_json["reverb"] | 0), (uint8_t)100);
        lxrdrums_delay_send[0] = min((uint8_t)(data_json["delay1"] | 0), (uint8_t)100);
        lxrdrums_delay_send[1] = min((uint8_t)(data_json["delay2"] | 0), (uint8_t)100);
        lxrdrums_volume[0] = min((uint8_t)(data_json["volume"][0] | 100), (uint8_t)100);
        lxrdrums_volume[1] = min((uint8_t)(data_json["volume"][1] | 100), (uint8_t)100);
        lxrdrums_level = min((uint8_t)(data_json["level"] | 100), (uint8_t)100);
        lxrdrums_split = min((uint8_t)(data_json["split"] | LXR_SPLIT_ENGINE), (uint8_t)(LXR_SPLIT_MODES - 1));
        lxrdrums_fx_mix = (data_json["fx_mix"] | 0) ? 1 : 0;
        morph = data_json["morph"] | 0;
        strncpy(lxrdrums_kit_name, data_json["name"] | "", sizeof(lxrdrums_kit_name) - 1);
        lxrdrums_kit_name[sizeof(lxrdrums_kit_name) - 1] = '\0';
        found = true;
      }
      json.close();
    }
  }

  if (found)
    lxr_drums.loadKit(params, size, engines);
  else {
    lxr_drums.loadInitKit();
    strcpy(lxrdrums_kit_name, "Initkit");
    lxrdrums_note_track = LXR_TRACK_DRUM1;
    lxrdrums_reverb_send = lxrdrums_delay_send[0] = lxrdrums_delay_send[1] = 0;
    lxrdrums_volume[0] = lxrdrums_volume[1] = 100;
    lxrdrums_level = 100;
    lxrdrums_split = LXR_SPLIT_ENGINE;
    lxrdrums_fx_mix = 0;
  }
  lxrdrums_update_sends();
  lxrdrums_update_volume();
  lxrdrums_update_split();
  load_sd_lxrdrums_morph_slot(morph_slot);
  lxr_drums.setParameter(LXR_ENGINE_PAR_MORPH, morph);
  return found;
}

FLASHMEM bool save_sd_lxrdrums_json(uint8_t number)
{
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, LXR_DRUMS_CONFIG_NAME);

  const uint16_t size = lxr_engine_kit_size();
  uint8_t params[size];
  lxr_engine_get_kit(params, size);
  uint8_t engines[LXR_ENGINE_SLOTS];
  lxr_engine_get_engines(engines);

  if (!check_performance_directory(number)) return false;
  SD.remove(filename);
  json = SD.open(filename, FILE_WRITE);
  if (!json) return false;

  auto& data_json = g_json_doc; data_json.clear();
  data_json["name"] = lxrdrums_kit_name;
  JsonArray kit = data_json.createNestedArray("kit");  // the LXR's sound parameters (PAR_*)
  for (uint16_t i = 0; i < size; i++)
    kit.add(params[i]);
  data_json["note_voice"] = lxrdrums_note_track;  // the note voice (USEQ_INS_LXRDRUMS) plays (0..6)
  // the morph kit: its slot (-1: none) and bank (the folder in /LXRKITS, "": the user bank)
  data_json["morph_kit"] = lxrdrums_morph_slot < 0 ? -1 : lxrdrums_morph_slot % LXRDRUMS_KIT_SLOTS;
  data_json["morph_bank"] = lxrdrums_morph_slot < LXRDRUMS_KIT_SLOTS ? "" : get_sd_lxrdrums_bank_name(lxrdrums_morph_slot / LXRDRUMS_KIT_SLOTS);
  data_json["morph"] = lxr_drums.getParameter(LXR_ENGINE_PAR_MORPH);  // the morph amount, 0..255
  data_json["reverb"] = lxrdrums_reverb_send;  // the sends, 0..100
  data_json["delay1"] = lxrdrums_delay_send[0];
  data_json["delay2"] = lxrdrums_delay_send[1];
  // the mixer: LO, HI volume (0..100), the voices' split (0 engine, 1 kit, 2 all LO), the FX bus' mix
  data_json["volume"][0] = lxrdrums_volume[0];
  data_json["volume"][1] = lxrdrums_volume[1];
  data_json["level"] = lxrdrums_level;  // the mixer page's LXR strip (0..100)
  data_json["split"] = lxrdrums_split;
  data_json["fx_mix"] = lxrdrums_fx_mix;
  JsonArray engine = data_json.createNestedArray("engines");  // 0 drum, 1 snare, 2 cymbal, 3 hi-hat
  for (uint8_t i = 0; i < LXR_ENGINE_SLOTS; i++)
    engine.add(engines[i]);
  serializeJson(data_json, json);
  json.close();
  return true;
}

// an LXR kit file: 8 byte name, the sound parameters (shorter files: the
// rest 0, as the LXR reads them), then OpenElixir-02's engine block (without
// one: the stock engines)
static FLASHMEM bool read_sd_lxrdrums_snd(const char* path, uint8_t* params, uint8_t* engines, char* name)
{
  if (sd_card_internal <= 0) return false;

  const uint16_t size = lxr_engine_kit_size();
  uint8_t block[LXR_ENGINE_BLOCK_SIZE];
  memset(name, 0, 9);

  File file = SD.open(path);
  if (!file) return false;
  const bool ok = file.read(name, 8) == 8;
  int n = ok ? file.read(params, size) : 0;
  int blockSize = n == size ? file.read(block, sizeof(block)) : 0;
  file.close();
  if (!ok || n < 0) return false;

  memset(params + n, 0, size - n);
  lxr_engine_decode_engines(block, blockSize > 0 ? blockSize : 0, engines);
  for (int i = 7; i >= 0 && (name[i] == ' ' || name[i] == '\0'); i--)
    name[i] = '\0';  // the LXR pads names with spaces
  return true;
}

FLASHMEM bool load_sd_lxrdrums_snd(const char* path)
{
  const uint16_t size = lxr_engine_kit_size();
  uint8_t params[size], engines[LXR_ENGINE_SLOTS];
  char name[9];
  if (!read_sd_lxrdrums_snd(path, params, engines, name)) return false;
  lxr_drums.loadKit(params, size, engines);
  strcpy(lxrdrums_kit_name, name);
  return true;
}

FLASHMEM bool save_sd_lxrdrums_snd(const char* path)
{
  if (sd_card_internal <= 0) return false;

  const uint16_t size = lxr_engine_kit_size();
  uint8_t params[size];
  lxr_engine_get_kit(params, size);
  uint8_t engines[LXR_ENGINE_SLOTS], block[LXR_ENGINE_BLOCK_SIZE];
  lxr_engine_get_engines(engines);
  const uint8_t blockSize = lxr_engine_encode_engines(engines, block);
  char name[8] = { 0 };  // not terminated if 8 characters long
  memcpy(name, lxrdrums_kit_name, strnlen(lxrdrums_kit_name, sizeof(name)));

  SD.remove(path);
  File file = SD.open(path, FILE_WRITE);
  if (!file) return false;
  const bool ok = file.write((const uint8_t*)name, 8) == 8 && file.write(params, size) == size
                  && file.write(block, blockSize) == blockSize;
  file.close();
  return ok;
}

// the banks: /LXRKITS (the user bank) and its folders (sorted by name),
// each with the kit slots NN-*.snd; the occupied slots of each bank cached
static char lxrdrums_bank_names[LXRDRUMS_KIT_BANKS][13];  // "" for the user bank
static uint8_t lxrdrums_bank_slots[LXRDRUMS_KIT_BANKS][(LXRDRUMS_KIT_SLOTS + 7) / 8];
static uint8_t lxrdrums_bank_count = 0;  // 0: not scanned

static FLASHMEM void lxrdrums_bank_dir(uint8_t bank, char* path, size_t size)
{
  if (bank == 0)
    snprintf(path, size, "%s", LXR_DRUMS_KIT_PATH);
  else
    snprintf(path, size, "%s/%s", LXR_DRUMS_KIT_PATH, lxrdrums_bank_names[bank]);
}

// the slot of a kit file name NN-*.snd, -1 if it is none
static int8_t lxrdrums_slot_of_file(const char* name)
{
  const size_t len = strlen(name);
  if (len < 7 || !isdigit((unsigned char)name[0]) || !isdigit((unsigned char)name[1]) || name[2] != '-'
      || strcasecmp(name + len - 4, ".snd") != 0)
    return -1;
  return (name[0] - '0') * 10 + (name[1] - '0');
}

FLASHMEM void scan_sd_lxrdrums_banks(void)
{
  memset(lxrdrums_bank_slots, 0, sizeof(lxrdrums_bank_slots));
  lxrdrums_bank_names[0][0] = '\0';
  lxrdrums_bank_count = 0;  // without a card: again next time
  if (sd_card_internal <= 0) return;
  lxrdrums_bank_count = 1;

  char path[32];
  for (uint8_t bank = 0; bank < lxrdrums_bank_count; bank++) {
    lxrdrums_bank_dir(bank, path, sizeof(path));
    File dir = SD.open(path);
    while (dir) {
      File entry = dir.openNextFile();
      if (!entry) break;
      const char* name = entry.name();
      if (!entry.isDirectory()) {
        const int8_t slot = lxrdrums_slot_of_file(name);
        if (slot >= 0)
          lxrdrums_bank_slots[bank][slot / 8] |= 1 << (slot % 8);
      }
      else if (bank == 0 && lxrdrums_bank_count < LXRDRUMS_KIT_BANKS && name[0] != '.'
               && strlen(name) < sizeof(lxrdrums_bank_names[0])) {
        // a bank, in order of the names
        uint8_t i = lxrdrums_bank_count++;
        while (i > 1 && strcasecmp(lxrdrums_bank_names[i - 1], name) > 0) {
          strcpy(lxrdrums_bank_names[i], lxrdrums_bank_names[i - 1]);
          i--;
        }
        strcpy(lxrdrums_bank_names[i], name);
      }
      entry.close();
    }
    if (dir) dir.close();
  }
}

FLASHMEM uint8_t get_sd_lxrdrums_bank_count(void)
{
  if (lxrdrums_bank_count == 0)
    scan_sd_lxrdrums_banks();
  return lxrdrums_bank_count ? lxrdrums_bank_count : 1;
}

FLASHMEM const char* get_sd_lxrdrums_bank_name(uint8_t bank)
{
  if (bank >= get_sd_lxrdrums_bank_count()) return "";
  return bank == 0 ? "USER" : lxrdrums_bank_names[bank];
}

FLASHMEM int16_t find_sd_lxrdrums_bank(const char* name)
{
  for (uint8_t bank = 0; bank < get_sd_lxrdrums_bank_count(); bank++)
    if (strcasecmp(name, bank == 0 ? "" : lxrdrums_bank_names[bank]) == 0)
      return bank;
  return -1;
}

FLASHMEM bool sd_lxrdrums_kit_exists(int16_t kit)
{
  if (kit < 0 || kit >= get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS) return false;
  const uint8_t slot = kit % LXRDRUMS_KIT_SLOTS;
  return lxrdrums_bank_slots[kit / LXRDRUMS_KIT_SLOTS][slot / 8] & (1 << (slot % 8));
}

FLASHMEM int16_t next_sd_lxrdrums_kit(int16_t kit, int8_t dir)
{
  const int16_t kits = get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS;
  for (kit += dir; kit >= 0 && kit < kits; kit += dir)
    if (sd_lxrdrums_kit_exists(kit))
      return kit;
  return -1;
}

// the file of a kit: NN-*.snd in its bank (as the LXR finds its kits)
FLASHMEM bool find_sd_lxrdrums_slot(int16_t kit, char* path, size_t size)
{
  if (!sd_lxrdrums_kit_exists(kit)) return false;

  char dirpath[32];
  lxrdrums_bank_dir(kit / LXRDRUMS_KIT_SLOTS, dirpath, sizeof(dirpath));
  const int8_t slot = kit % LXRDRUMS_KIT_SLOTS;
  bool found = false;
  File dir = SD.open(dirpath);
  if (dir) {
    while (!found) {
      File entry = dir.openNextFile();
      if (!entry) break;
      if (!entry.isDirectory() && lxrdrums_slot_of_file(entry.name()) == slot) {
        snprintf(path, size, "%s/%s", dirpath, entry.name());
        found = true;
      }
      entry.close();
    }
    dir.close();
  }
  return found;
}

FLASHMEM bool get_sd_lxrdrums_slot_name(int16_t kit, char* name)
{
  char path[64];
  if (!find_sd_lxrdrums_slot(kit, path, sizeof(path))) return false;

  memset(name, 0, 9);
  File file = SD.open(path);
  const bool ok = file && file.read(name, 8) == 8;
  if (file) file.close();
  for (int i = 7; i >= 0 && (name[i] == ' ' || name[i] == '\0'); i--)
    name[i] = '\0';  // the LXR pads names with spaces
  return ok;
}

FLASHMEM bool load_sd_lxrdrums_slot(int16_t kit)
{
  char path[64];
  return find_sd_lxrdrums_slot(kit, path, sizeof(path)) && load_sd_lxrdrums_snd(path);
}

int16_t lxrdrums_morph_slot = -1;
char lxrdrums_morph_name[9] = "";

// the morph kit from a kit slot; -1 or an empty slot: none
FLASHMEM bool load_sd_lxrdrums_morph_slot(int16_t kit)
{
  const uint16_t size = lxr_engine_kit_size();
  uint8_t params[size], engines[LXR_ENGINE_SLOTS];
  char path[64];
  const bool ok = find_sd_lxrdrums_slot(kit, path, sizeof(path))
                  && read_sd_lxrdrums_snd(path, params, engines, lxrdrums_morph_name);
  lxrdrums_morph_slot = ok ? kit : -1;
  if (!ok)
    lxrdrums_morph_name[0] = '\0';
  lxr_drums.loadMorphKit(ok ? params : NULL, size, engines);
  return ok;
}

// replaces the slot's file: NN-NAME.snd (the LXR's characters for the name)
FLASHMEM bool save_sd_lxrdrums_slot(int16_t kit)
{
  if (sd_card_internal <= 0 || kit < 0 || kit >= get_sd_lxrdrums_bank_count() * LXRDRUMS_KIT_SLOTS) return false;

  char path[64];
  while (find_sd_lxrdrums_slot(kit, path, sizeof(path))) {
    const bool removed = SD.remove(path);
    if (!removed) return false;
    const uint8_t slot = kit % LXRDRUMS_KIT_SLOTS;
    lxrdrums_bank_slots[kit / LXRDRUMS_KIT_SLOTS][slot / 8] &= ~(1 << (slot % 8));
    scan_sd_lxrdrums_banks();  // another file of the slot?
  }

  char name[6] = { 0 };
  for (uint8_t i = 0; i < 5 && lxrdrums_kit_name[i]; i++) {
    const char c = lxrdrums_kit_name[i];
    name[i] = isalnum((unsigned char)c) || strchr("!#$%&()-@^_`{}~", c) ? c : '_';
  }
  if (!SD.exists(LXR_DRUMS_KIT_PATH))
    SD.mkdir(LXR_DRUMS_KIT_PATH);
  char dirpath[32];
  const uint8_t slot = kit % LXRDRUMS_KIT_SLOTS;
  lxrdrums_bank_dir(kit / LXRDRUMS_KIT_SLOTS, dirpath, sizeof(dirpath));
  snprintf(path, sizeof(path), "%s/%02u-%s.snd", dirpath, slot, name);
  if (!save_sd_lxrdrums_snd(path)) return false;
  lxrdrums_bank_slots[kit / LXRDRUMS_KIT_SLOTS][slot / 8] |= 1 << (slot % 8);
  return true;
}
#endif

#include "engines.h"
#include "mixer_strips.h"

FLASHMEM static bool load_engines_json(uint8_t number)
{
  engines_enable_all();
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, ENGINES_CONFIG_NAME);

  // the file without the audio lock (as the other loaders)
  auto& data_json = g_json_doc; data_json.clear();
  bool found = false;
  if (SD.exists(filename)) {
    json = SD.open(filename);
    if (json) {
      found = !deserializeJson(data_json, json);
      json.close();
    }
  }
  if (!found)
    return false;
  JsonArray disabled = data_json["disabled"];
  for (JsonVariant v : disabled) {
    const int8_t i = engine_by_short_name(v | "");
    if (i >= 0)
      engine_set_enabled(i, false);  // unknown names (another build's table): ignored
  }
  return true;
}

FLASHMEM bool load_sd_engines_json(uint8_t number)
{
  const bool found = load_engines_json(number);
#ifdef SYNTH_PLUGINS
  mixer_strips_check();  // a plugin slot on the strip of an engine in the setup again: another strip
#endif
  return found;
}

FLASHMEM bool save_sd_engines_json(uint8_t number)
{
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, ENGINES_CONFIG_NAME);

  auto& data_json = g_json_doc; data_json.clear();
  JsonArray disabled = data_json.createNestedArray("disabled");
  for (uint8_t i = 0; i < engine_count(); i++)
    if (engine_get(i)->kind != ENGINE_PLUGIN && !engine_enabled(i))  // a plugin slot: plugins.json
      disabled.add(engine_get(i)->short_name);

  if (!check_performance_directory(number)) return false;
  SD.remove(filename);
  json = SD.open(filename, FILE_WRITE);
  if (!json) return false;
  serializeJsonPretty(data_json, json);  // (the plain serializer would be more RAM1 code on the Teensy)
  json.close();
  return true;
}

#ifdef SYNTH_PLUGINS
#include "plugins/plugins.h"

FLASHMEM bool load_sd_plugins_json(uint8_t number)
{
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, PLUGINS_CONFIG_NAME);

  // the file without the audio lock (as the other loaders), the slots after it
  auto& data_json = g_json_doc; data_json.clear();
  bool found = false;
  if (SD.exists(filename)) {
    json = SD.open(filename);
    if (json) {
      found = !deserializeJson(data_json, json);
      json.close();
    }
  }

  plugins_reset();
  if (!found)
    return false;
  JsonArray slots = data_json["slots"];
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS && i < slots.size(); i++) {
    JsonObject entry = slots[i];
    plugin_slot_t& s = plugin_slot[i];
    s.midi_channel = min((uint8_t)(entry["midi"] | DEFAULT_PLUGIN_SLOT_MIDI_CHANNEL(i)), (uint8_t)MIDI_CHANNEL_OFF);
    s.volume = min((uint8_t)(entry["volume"] | 100), (uint8_t)100);
    s.reverb_send = min((uint8_t)(entry["reverb"] | 0), (uint8_t)100);
    s.delay_send[0] = min((uint8_t)(entry["delay1"] | 0), (uint8_t)100);
    s.delay_send[1] = min((uint8_t)(entry["delay2"] | 0), (uint8_t)100);
    s.pan = (uint8_t)constrain((int)(entry["pan"] | PANORAMA_DEFAULT), PANORAMA_MIN, PANORAMA_MAX);
    const char* name = entry["plugin"] | "";
    if (!name[0])
      continue;
    const int8_t index = plugin_find(name);
    if (index < 0) {
      snprintf(plugin_message, sizeof(plugin_message), "%.20s: NOT IN THIS BUILD", name);
      continue;
    }
    if (!plugin_select(i, index))
      continue;  // plugin_message says why
    // the parameters by name (others: their defaults, a plugin's list may grow)
    JsonObject values = entry["params"];
    for (JsonPair kv : values) {
      const int16_t param = plugin_find_param(i, kv.key().c_str());
      if (param >= 0)
        plugin_set_param(i, param, kv.value().as<int16_t>());
    }
  }
  plugin_update_volume();
  plugin_update_sends();
  return true;
}

FLASHMEM bool save_sd_plugins_json(uint8_t number)
{
  if (sd_card_internal <= 0) return false;

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, PLUGINS_CONFIG_NAME);

  auto& data_json = g_json_doc; data_json.clear();
  JsonArray slots = data_json.createNestedArray("slots");
  for (uint8_t i = 0; i < NUM_PLUGIN_SLOTS; i++) {
    const plugin_slot_t& s = plugin_slot[i];
    JsonObject entry = slots.createNestedObject();
    entry["plugin"] = s.desc ? s.desc->name : "";
    entry["midi"] = s.midi_channel;
    entry["volume"] = s.volume;
    entry["reverb"] = s.reverb_send;
    entry["delay1"] = s.delay_send[0];
    entry["delay2"] = s.delay_send[1];
    entry["pan"] = s.pan;
    JsonObject values = entry.createNestedObject("params");
    for (uint8_t p = 0; s.desc && p < s.desc->num_params; p++)
      values[s.desc->param(p)->name] = plugin_get_param(i, p);
  }

  if (!check_performance_directory(number)) return false;
  SD.remove(filename);
  json = SD.open(filename, FILE_WRITE);
  if (!json) return false;
  serializeJson(data_json, json);
  json.close();
  return true;
}
#endif

/******************************************************************************
   SD VINTAGE: upstream MicroDexed-touch's vintage.json into the plugin slots

   Upstream's VintageSynthCollection keeps per engine (by its key) the
   program, MIDI channel ("midi", 0 OMNI .. 17 OFF), volume ("vol"), reverb
   and delay sends ("rev", "dly1", "dly2", 0..100), pan (PANORAMA_*), voice
   limit ("voices", 0 the default) and a key shift ("key"). Here those
   engines are synth plugins (vsc_ids.h, engines.h): a performance of
   upstream's (no plugins.json) gets them in slots. An engine is taken when
   it listens on a MIDI channel (not OFF) or the loaded song plays it (its
   USEQ_INS_VSC code): the slot already holding its plugin, else the first
   empty slot that takes it (memory, a mixer strip). Its program is the
   plugin's (the same order: MD's 25 programs, SM's 8, MT's ten tapes on
   track A with track A selected, as upstream's program change); voices
   SM's Keys and MT's Voices (MD is monophonic); the key shift has no
   counterpart (ignored). Only the engines with a plugin here: MD, SM, MT
   (port/PLUGIN_PLAN_VSC.md, "Upstream compatibility").
 ******************************************************************************/
#ifdef SYNTH_PLUGINS
#include "vsc_ids.h"
#include "engines.h"
#include "sequencer/unified_seq_types.h"
bool useq_project_uses(uint8_t code);  // unified_seq_io_sd.cpp

namespace {
struct VintageImport {
  uint8_t vsc_id;
  const char* key;      // upstream's vintage.json key (vsc::key())
  int8_t voices_param;  // the plugin's parameter for "voices", -1: none
  int8_t track_param;   // MT: its track selector (program change selects track A), -1: none
};
const VintageImport vintage_imports[] PROGMEM = {
  { VSC_ID_MINIMOOG, "minimoog", -1, -1 },   // MD: Program (0), monophonic
  { VSC_ID_SOLINA, "solina", 28, -1 },       // SM: Program (0) .. Keys (28, 1..49)
  { VSC_ID_MELLOTRON, "mellotron", 18, 4 },  // MT: Tape A (0), Track (4: 0 = A), Voices (18, 1..16)
};
}

// the slot for the engine's plugin: the one holding it, else the first empty
// one taking it; -1: none
FLASHMEM static int8_t vintage_slot(uint8_t vsc_id)
{
  const int8_t row = engine_vsc_row(vsc_id);
  if (row >= 0)
    return (int8_t)(row - ENGINE_ROW_PL1);
  const int8_t index = plugin_find(engine_vsc_plugin(vsc_id));
  if (index < 0)
    return -1;
  for (uint8_t s = 0; s < NUM_PLUGIN_SLOTS; s++)
    if (!plugin_slot[s].desc && plugin_select(s, index))
      return (int8_t)s;
  return -1;
}

// all: every engine in the file, whether used or not (the test aid);
// returns the engines imported, -1: no vintage.json
FLASHMEM int load_sd_vintage_json(uint8_t number, bool all)
{
  if (sd_card_internal <= 0) return -1;
  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  snprintf(filename, sizeof(filename), PSTR("/%s/%d/vintage.json"), PERFORMANCE_CONFIG_PATH, number);
  if (!SD.exists(filename)) return -1;
  json = SD.open(filename);
  if (!json) return -1;
  auto& data_json = g_json_doc; data_json.clear();
  const bool ok = !deserializeJson(data_json, json);
  json.close();
  if (!ok) return -1;

  int imported = 0;
  for (const VintageImport& v : vintage_imports) {
    JsonVariant e = data_json[v.key];
    if (e.isNull())
      continue;
    const uint8_t midi = (uint8_t)constrain((int)(e["midi"] | (int)MIDI_CHANNEL_OFF), 0 /* OMNI */, MIDI_CHANNEL_OFF);
    if (!all && midi == MIDI_CHANNEL_OFF && !useq_project_uses(USEQ_INS_VSC + v.vsc_id))
      continue;  // upstream has every engine in the file: only the ones played
    const int8_t slot = vintage_slot(v.vsc_id);
    if (slot < 0)
      continue;  // plugin_message says why
    plugin_slot_t& s = plugin_slot[slot];
    plugin_set_param(slot, 0, (int16_t)constrain((int)(e["program"] | 0), 0, 255));  // (clamped to the plugin's)
    if (v.track_param >= 0)
      plugin_set_param(slot, v.track_param, 0);
    const int voices = e["voices"] | 0;
    if (v.voices_param >= 0 && voices > 0)
      plugin_set_param(slot, v.voices_param, (int16_t)voices);
    s.midi_channel = midi;
    s.volume = (uint8_t)constrain((int)(e["vol"] | 100), 0, 100);
    s.reverb_send = (uint8_t)constrain((int)(e["rev"] | 20), REVERB_SEND_MIN, REVERB_SEND_MAX);
    s.delay_send[0] = (uint8_t)constrain((int)(e["dly1"] | 0), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
    s.delay_send[1] = (uint8_t)constrain((int)(e["dly2"] | 0), DELAY_LEVEL_MIN, DELAY_LEVEL_MAX);
    s.pan = (uint8_t)constrain((int)(e["pan"] | PANORAMA_DEFAULT), PANORAMA_MIN, PANORAMA_MAX);
    imported++;
  }
  plugin_update_volume();
  plugin_update_sends();
  return imported;
}
#endif

FLASHMEM bool load_sd_analog_json(uint8_t number)
{
  bool ok = load_sd_analog_inst(number, 0);
  for (uint8_t i = 1; i < NUM_ANALOG_INST; i++)
    if (!load_sd_analog_inst(number, i)) analog_inst_defaults(i);
  return ok;
}

FLASHMEM bool save_sd_analog_json(uint8_t number)
{
  bool ok = true;
  for (uint8_t i = 0; i < NUM_ANALOG_INST; i++)
    ok = save_sd_analog_inst(number, i) && ok;
  return ok;
}


/******************************************************************************
   SD MULTIBAND
 ******************************************************************************/
#include "effect/MultiBandCompressor.h"
extern MultiBandCompressor_UI_t MultiBandUIparams;
extern AudioMultiBandCompressor MultiBandCompressor;

FLASHMEM bool load_sd_multiband_json(uint8_t number)
{
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, MULTIBAND_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found multiband configuration"));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        // serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        MultiBandUIparams.master_gain = data_json[PSTR("master_gain")];
        MultiBandUIparams.master_mix = data_json[PSTR("master_mix")];
        MultiBandUIparams.crossover1 = data_json[PSTR("crossover1")];
        MultiBandUIparams.crossover2 = data_json[PSTR("crossover2")];
        MultiBandUIparams.crossover3 = data_json[PSTR("crossover3")];
        MultiBandUIparams.band1_thresh = data_json[PSTR("band1_thresh")];
        MultiBandUIparams.band1_ratio = data_json[PSTR("band1_ratio")];
        MultiBandUIparams.band1_attack = data_json[PSTR("band1_attack")];
        MultiBandUIparams.band1_release = data_json[PSTR("band1_release")];
        MultiBandUIparams.band1_gain = data_json[PSTR("band1_gain")];
        MultiBandUIparams.band2_thresh = data_json[PSTR("band2_thresh")];
        MultiBandUIparams.band2_ratio = data_json[PSTR("band2_ratio")];
        MultiBandUIparams.band2_attack = data_json[PSTR("band2_attack")];
        MultiBandUIparams.band2_release = data_json[PSTR("band2_release")];
        MultiBandUIparams.band2_gain = data_json[PSTR("band2_gain")];
        MultiBandUIparams.band3_thresh = data_json[PSTR("band3_thresh")];
        MultiBandUIparams.band3_ratio = data_json[PSTR("band3_ratio")];
        MultiBandUIparams.band3_attack = data_json[PSTR("band3_attack")];
        MultiBandUIparams.band3_release = data_json[PSTR("band3_release")];
        MultiBandUIparams.band3_gain = data_json[PSTR("band3_gain")];
        MultiBandUIparams.band4_thresh = data_json[PSTR("band4_thresh")];
        MultiBandUIparams.band4_ratio = data_json[PSTR("band4_ratio")];
        MultiBandUIparams.band4_attack = data_json[PSTR("band4_attack")];
        MultiBandUIparams.band4_release = data_json[PSTR("band4_release")];
        MultiBandUIparams.band4_gain = data_json[PSTR("band4_gain")];

        MultiBandCompressor.setUI(MultiBandUIparams);

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }

  return (false);
}

FLASHMEM bool save_sd_multiband_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, MULTIBAND_CONFIG_NAME);
#ifdef DEBUG
    LOG.print(F("Saving multiband"));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      data_json[PSTR("master_gain")] = MultiBandUIparams.master_gain;
      data_json[PSTR("master_mix")] = MultiBandUIparams.master_mix;
      data_json[PSTR("crossover1")] = MultiBandUIparams.crossover1;
      data_json[PSTR("crossover2")] = MultiBandUIparams.crossover2;
      data_json[PSTR("crossover3")] = MultiBandUIparams.crossover3;
      data_json[PSTR("band1_thresh")] = MultiBandUIparams.band1_thresh;
      data_json[PSTR("band1_ratio")] = MultiBandUIparams.band1_ratio;
      data_json[PSTR("band1_attack")] = MultiBandUIparams.band1_attack;
      data_json[PSTR("band1_release")] = MultiBandUIparams.band1_release;
      data_json[PSTR("band1_gain")] = MultiBandUIparams.band1_gain;
      data_json[PSTR("band2_thresh")] = MultiBandUIparams.band2_thresh;
      data_json[PSTR("band2_ratio")] = MultiBandUIparams.band2_ratio;
      data_json[PSTR("band2_attack")] = MultiBandUIparams.band2_attack;
      data_json[PSTR("band2_release")] = MultiBandUIparams.band2_release;
      data_json[PSTR("band2_gain")] = MultiBandUIparams.band2_gain;
      data_json[PSTR("band3_thresh")] = MultiBandUIparams.band3_thresh;
      data_json[PSTR("band3_ratio")] = MultiBandUIparams.band3_ratio;
      data_json[PSTR("band3_attack")] = MultiBandUIparams.band3_attack;
      data_json[PSTR("band3_release")] = MultiBandUIparams.band3_release;
      data_json[PSTR("band3_gain")] = MultiBandUIparams.band3_gain;
      data_json[PSTR("band4_thresh")] = MultiBandUIparams.band4_thresh;
      data_json[PSTR("band4_ratio")] = MultiBandUIparams.band4_ratio;
      data_json[PSTR("band4_attack")] = MultiBandUIparams.band4_attack;
      data_json[PSTR("band4_release")] = MultiBandUIparams.band4_release;
      data_json[PSTR("band4_gain")] = MultiBandUIparams.band4_gain;

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }

  return (false);
}


/******************************************************************************
   SD CUSTOM SAMPLES
 ******************************************************************************/

#ifdef COMPILE_FOR_PSRAM
FLASHMEM bool load_sd_samples_json(uint8_t number)
{
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SAMPLES_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found custom samples configuration"));
#endif
      json = SD.open(filename);
      if (json)
      {

        auto& data_json = g_json_doc; data_json.clear();

        deserializeJson(data_json, json);
        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        // serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif
        unload_all_custom_samples();
        // Clear stale PSRAM/DRAM state that can persist across warm resets
        memset(customSamples, 0, sizeof(CustomSample) * NUM_CUSTOM_SAMPLES);
        // Serial.println("SMP: unload done");

        for (int i = 0; i < NUM_CUSTOM_SAMPLES; i++) {
          // missing entries or too long strings (samples.json edited by hand or in the web remote)
          strlcpy(drum_config[i + NUM_STATIC_PITCHED_SAMPLES].name, data_json[i][PSTR("name")] | "", FILENAME_MAX_LEN);

          char fullpath[FULLPATH_MAX_LEN] = { 0 };
          strlcpy(fullpath, data_json[i][PSTR("filename")] | "", sizeof(fullpath));
          drum_config[i + NUM_STATIC_PITCHED_SAMPLES].filename[0] = '\0';
          char* lastSlash = strrchr(fullpath, '/');
          if (lastSlash != nullptr) {
            strlcpy(drum_config[i + NUM_STATIC_PITCHED_SAMPLES].filename, lastSlash + 1, FILENAME_MAX_LEN);
            *lastSlash = '\0';
            strcpy(customSamples[i].filepath, fullpath);
          }
          if (data_json[i].containsKey(PSTR("start"))) {
            customSamples[i].start = data_json[i][PSTR("start")];
            customSamples[i].end = data_json[i][PSTR("end")];
            customSamples[i].loopType = data_json[i][PSTR("loop")];
          }
          else {
            customSamples[i].start = 0;    // 0%
            customSamples[i].end = 1000;   // 100%
            customSamples[i].loopType = 0; // loop_type::looptype_none
          }

          uint8_t drumClass = data_json[i][PSTR("class")];
          if (drumClass == 0) {
            drumClass = DRUM_POLY;
          }
          drum_config[i + NUM_STATIC_PITCHED_SAMPLES].drum_class = drumClass;
        }
        load_custom_samples_to_psram();

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }

  return (false);
}

FLASHMEM bool save_sd_samples_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SAMPLES_CONFIG_NAME);
#ifdef DEBUG
    LOG.print(F("Saving custom samples"));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      int json_index = 0; // Separate index for JSON array
      for (int i = 0; i < NUM_CUSTOM_SAMPLES; i++) {
        // Create the full path safely using character arrays
        char fullpath[FULLPATH_MAX_LEN];

        // an empty slot (nothing loaded, or the file could not be loaded): no file, so
        // that it is not saved as "/CUSTOM01" and reported missing later
        const drum_config_t& dc = drum_config[i + NUM_STATIC_PITCHED_SAMPLES];
        if (dc.drum_data == nullptr || dc.len == 0 || dc.len > 10000000) {
          char defname[FILENAME_MAX_LEN];
          snprintf(defname, sizeof(defname), PSTR("CUSTOM%02d"), i + 1);
          data_json[json_index][PSTR("name")] = defname;
          data_json[json_index][PSTR("filename")] = "/";
          data_json[json_index][PSTR("start")] = 0;
          data_json[json_index][PSTR("end")] = 1000;
          data_json[json_index][PSTR("loop")] = 0;
          data_json[json_index][PSTR("class")] = DRUM_POLY;
          json_index++;
          continue;
        }

        // Check if the combined path will fit in the buffer
        const char* filepath = customSamples[i].filepath;
        const char* sample_filename = drum_config[i + NUM_STATIC_PITCHED_SAMPLES].filename;

        // Safe length check - use strnlen with max length
        size_t filepath_len = strnlen(filepath, FULLPATH_MAX_LEN);
        size_t filename_len = strnlen(sample_filename, FULLPATH_MAX_LEN);

        // Total needed: filepath + '/' + filename + null terminator
        if (filepath_len + filename_len + 2 > FULLPATH_MAX_LEN) {
          // Path too long, skip this entire entry
#ifdef DEBUG
          LOG.print(F("Warning: Path too long for sample "));
          LOG.print(i);
          LOG.print(F(", skipping entry: "));
          LOG.print(filepath);
          LOG.print(F("/"));
          LOG.println(sample_filename);
#endif
          continue; // Skip to next iteration
        }

        // Path fits, create full path safely
        // Build path manually to avoid snprintf warning
        char* dest = fullpath;

        // Copy filepath
        memcpy(dest, filepath, filepath_len);
        dest += filepath_len;

        // Add separator
        *dest = '/';
        dest++;

        // Copy filename
        memcpy(dest, sample_filename, filename_len);
        dest += filename_len;

        // Add null terminator
        *dest = '\0';

        // Only add entry if path was valid
        data_json[json_index][PSTR("name")] = drum_config[i + NUM_STATIC_PITCHED_SAMPLES].name;
        data_json[json_index][PSTR("filename")] = fullpath;
        data_json[json_index][PSTR("start")] = customSamples[i].start;
        data_json[json_index][PSTR("end")] = customSamples[i].end;
        data_json[json_index][PSTR("loop")] = customSamples[i].loopType;
        data_json[json_index][PSTR("class")] = drum_config[i + NUM_STATIC_PITCHED_SAMPLES].drum_class;

        json_index++; // Only increment when we add an entry
      }

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }
  return (false);
}

#endif


/******************************************************************************
   SLICES
 ******************************************************************************/

#ifdef COMPILE_FOR_PSRAM

extern uint8_t num_slices[2];
extern uint8_t selected_slice_sample[2];
extern uint32_t slice_start[2][16];
extern uint32_t slice_end[2][16];
extern uint16_t slices_scrollspeed;
extern bool slices_autoalign;

FLASHMEM bool load_sd_slices_json(uint8_t number)
{
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SLICES_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load

      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);
        json.close();

        slices_scrollspeed = data_json[PSTR("slices_scrollspeed")];
        slices_autoalign = data_json[PSTR("slices_autoalign")];

        for (int j = 0; j < 2; j++)
        {
          num_slices[j] = data_json[PSTR("num_slices")][j];
          selected_slice_sample[j] = data_json[PSTR("selected_slice_sample")][j];

          for (int i = 0; i < 16; i++)
          {
            slice_start[j][i] = data_json[PSTR("start")][j][i];
            slice_end[j][i] = data_json[PSTR("end")][j][i];
          }
        }

        return (true);
      }
    }
  }
  return (false);
}

FLASHMEM bool save_sd_slices_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SLICES_CONFIG_NAME);

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      data_json[PSTR("slices_scrollspeed")] = slices_scrollspeed;
      data_json[PSTR("slices_autoalign")] = slices_autoalign;

      for (int j = 0; j < 2; j++)
      {
        data_json[PSTR("num_slices")][j] = num_slices[j];
        data_json[PSTR("selected_slice_sample")][j] = selected_slice_sample[j];

        for (int i = 0; i < 16; i++)
        {
          data_json[PSTR("start")][j][i] = slice_start[j][i];
          data_json[PSTR("end")][j][i] = slice_end[j][i];
        }
      }

      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  return (false);
}

#endif


/******************************************************************************
   SD SIDECHAIN
 ******************************************************************************/

FLASHMEM bool load_sd_sidechain_json(uint8_t number)
{
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SIDECHAIN_CONFIG_NAME);

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found sidechain configuration"));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        // serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        sidechain_active = data_json[PSTR("active")];
        sidechain_sample_number = data_json[PSTR("sample_number")];
        if (data_json[PSTR("speed")] > 0)
          sidechain_speed = data_json[PSTR("speed")];
        if (data_json[PSTR("steps")] > 0)
          sidechain_steps = data_json[PSTR("steps")];

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }

  return (false);
}

FLASHMEM bool save_sd_sidechain_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SIDECHAIN_CONFIG_NAME);
#ifdef DEBUG
    LOG.print(F("Saving sidechain"));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      data_json[PSTR("active")] = sidechain_active;

      data_json[PSTR("sample_number")] = sidechain_sample_number;

      data_json[PSTR("speed")] = sidechain_speed;
      data_json[PSTR("steps")] = sidechain_steps;


#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
#ifdef DEBUG
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
#endif
  }

  return (false);
}

/******************************************************************************
   SD GRANULAR
 ******************************************************************************/
#ifdef GRANULAR
#include "granular.h"
extern void updateGranularParams();
extern granular_params_t granular_params;

FLASHMEM bool load_sd_granular_json(uint8_t number)
{
  if (number < 0)
    return (false);

  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, PSTR("granular"));

    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found granular configuration"));
#endif
      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);

        json.close();

        // Load granular parameters

        granular_params.sample_note = data_json[PSTR("sample_note")];
        granular_params.attack = data_json[PSTR("attack")];
        granular_params.release = data_json[PSTR("release")];
        granular_params.grain_size = data_json[PSTR("grain_size")];
        granular_params.grain_position = data_json[PSTR("grain_position")];
        granular_params.play_mode = data_json[PSTR("play_mode")];
        granular_params.semitones = data_json[PSTR("semitones")];
        granular_params.volume = data_json[PSTR("volume")];
        granular_params.density = data_json[PSTR("density")];
        granular_params.spread = data_json[PSTR("spread")];
        granular_params.filter_mode = data_json[PSTR("filter_mode")];
        granular_params.rev_send = data_json[PSTR("rev_send")];
        granular_params.filter_freq = data_json[PSTR("filter_freq")] | 0;
        granular_params.filter_resonance = data_json[PSTR("filter_resonance")];
        granular_params.delay_send_1 = data_json[PSTR("delay_send_1")];
        granular_params.delay_send_2 = data_json[PSTR("delay_send_2")];
        granular_params.pan = data_json[PSTR("pan")];
        granular_params.midi_channel = data_json[PSTR("midi_channel")] | 11;

        if (granular_params.midi_channel == 0)
          granular_params.midi_channel = DEFAULT_GRANULAR_MIDI_CHANNEL;

        updateGranularParams();
        return (true);
      }
    }

  }
  // Update the granular synth with loaded parameters
  if (granular_params.midi_channel == 0)
    granular_params.midi_channel = DEFAULT_GRANULAR_MIDI_CHANNEL;
  updateGranularParams();
  return (false);
}

FLASHMEM bool save_sd_granular_json(uint8_t number)
{
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, PSTR("granular"));

    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();

      // Save granular parameters

      data_json[PSTR("sample_note")] = granular_params.sample_note;
      data_json[PSTR("grain_size")] = granular_params.grain_size;
      data_json[PSTR("grain_position")] = granular_params.grain_position;
      data_json[PSTR("play_mode")] = granular_params.play_mode;
      data_json[PSTR("semitones")] = granular_params.semitones;
      data_json[PSTR("volume")] = granular_params.volume;
      data_json[PSTR("density")] = granular_params.density;
      data_json[PSTR("spread")] = granular_params.spread;
      data_json[PSTR("attack")] = granular_params.attack;
      data_json[PSTR("release")] = granular_params.release;
      data_json[PSTR("filter_mode")] = granular_params.filter_mode;
      data_json[PSTR("rev_send")] = granular_params.rev_send;
      data_json[PSTR("filter_freq")] = granular_params.filter_freq;
      data_json[PSTR("filter_resonance")] = granular_params.filter_resonance;
      data_json[PSTR("delay_send_1")] = granular_params.delay_send_1;
      data_json[PSTR("delay_send_2")] = granular_params.delay_send_2;
      data_json[PSTR("pan")] = granular_params.pan;
      data_json[PSTR("midi_channel")] = granular_params.midi_channel;

      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    json.close();
  }
  else
  {
    ;
  }

  return (false);
}
#endif

/******************************************************************************
   SD SEQUENCER
 ******************************************************************************/









FLASHMEM bool save_sd_performance_json(uint8_t number)
{
  bool seq_was_running = false;
  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);

  if (seq_any_running())
  {
    seq_was_running = true;
    handleStop();
  }
  dac_mute();


  check_performance_directory(number);

#ifdef DEBUG
  LOG.print(F("Write performance config "));
  LOG.println(number);
#endif

  save_sd_engines_json(number);
save_sd_trio_json(number);
save_sd_analog_json(number);

  // The sequencer data is saved by useq_performance_save() (useq.txt).
  // The files of the old sequencers (patterns, velocity, chain, transp, song,
  // fx_*, liveseq*, gridsng*, song_arranger) are left untouched, so an old
  // performance can still be imported again.
  save_sd_drummappings_json(number);
  save_sd_fx_json(number);
  save_sd_epiano_json(number);
#if defined COMPILE_FOR_PSRAM
  save_sd_multisample_presets_json(number);
#endif

  save_sd_braids_json(number, 0);
  save_sd_synth_drums_json(number);     // the Synth Drums are always built in (was #ifdef SYNTH_DRUMS: never saved)
#ifdef LXR_DRUMS
  save_sd_lxrdrums_json(number);
#endif
#ifdef SYNTH_PLUGINS
  save_sd_plugins_json(number);
#endif
  save_sd_multiband_json(number);
  save_sd_sidechain_json(number);
  save_sd_envelopes_json(number);
#ifdef COMPILE_FOR_PSRAM
  save_sd_samples_json(number);
  save_sd_slices_json(number);
#endif

#ifdef GRANULAR
  save_sd_granular_json(number);
#endif


  for (uint8_t i = 0; i < NUM_DEXED; i++)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s%d.json"), PERFORMANCE_CONFIG_PATH, number, VOICE_CONFIG_NAME, i);
#ifdef DEBUG
    LOG.print(F("Write Voice-Config for sequencer"));
    LOG.println(filename);
#endif
    if (i < 2)  //only 2 instances of microsynth
      save_sd_microsynth_json(number, i);

    save_sd_voiceconfig_json(number, i);
  }
  if (sd_card_internal > 0)
  {
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SEQUENCER_CONFIG_NAME);
#ifdef DEBUG
    LOG.print(F("Saving sequencer config "));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif

    LOG.print(F("  "));
    SD.remove(filename);
    json = SD.open(filename, FILE_WRITE);
    if (json)
    {
      auto& data_json = g_json_doc; data_json.clear();
      // sequencer.json keeps the settings that are not sequencer data
      for (uint8_t i = 0; i < FILENAME_LEN; i++)
      {
        data_json[PSTR("seq_name")][i] = seq.name[i];
      }
      data_json[PSTR("drum_midi_channel")] = drum_midi_channel;
      data_json[PSTR("slices_midi_channel")] = slices_midi_channel;
      data_json[PSTR("synth_drums_midi_channel")] = synth_drums_midi_channel;
#ifdef LXR_DRUMS
      data_json[PSTR("lxr_drums_midi_channel")] = lxrdrums_midi_channel;
      data_json[PSTR("lxr_note_midi_channel")] = lxrdrums_note_midi_channel;
#endif

      // Save voice group configuration
      for (uint8_t i = 0; i < NUM_VOICE_GROUPS; i++)
      {
        data_json[PSTR("sample_group_config")][i][PSTR("max_voices")] = sample_voice_group_config[i].max_voices;
        data_json[PSTR("sample_group_config")][i][PSTR("strategy")] = sample_voice_group_config[i].strategy;
      }

      // Save voice group assignments for all samples (internal + custom)
      for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG; i++)
      {
        data_json[PSTR("sample_voice_group")][i] = drum_config[i].voice_group;
      }

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();

      useq_performance_save(number);         // the sequencer: useq.txt
      dac_unmute();
      if (seq_was_running == true)
        handleStart();
      return (true);
    }
    // json.close();
    // AudioInterrupts();
  }
#ifdef DEBUG
  else
  {
    LOG.print(F("E : Cannot open "));
    LOG.print(filename);
    LOG.println(F(" on SD."));
  }
#endif

  return (false);
}

FLASHMEM bool check_performance_directory(uint8_t number)
{
  char dir[CONFIG_FILENAME_LEN];

  if (sd_card_internal > 0)
  {
    snprintf(dir, sizeof(dir), PSTR("/%s/%d"), PERFORMANCE_CONFIG_PATH, number);

    if (!SD.exists(dir))
    {
#ifdef DEBUG
      if (SD.mkdir(dir))
      {
        LOG.print(F("Creating directory "));
        LOG.println(dir);
      }
      else
      {
        LOG.print(F("E: Cannot create "));
        LOG.println(dir);
        return (false);
      }
#else
      SD.mkdir(dir);
#endif
    }
    return (true);
  }
#ifdef DEBUG
  else
  {
    LOG.println(F("E: SD card not available"));
  }
#endif
  return (false);
}

// seq_name is the first entry of the file: read it from the first bytes
// instead of the whole (long) file. false: not found there
FLASHMEM static bool read_performance_name_quick(const char* path, char* name, uint8_t size)
{
  char buf[400];
  File f = SD.open(path);
  if (!f)
    return (false);
  const int n = f.read(buf, sizeof(buf) - 1);
  f.close();
  if (n <= 0)
    return (false);
  buf[n] = '\0';
  const char* p = strstr(buf, "\"seq_name\"");
  if (p) p = strchr(p, '[');
  if (!p || !strchr(p, ']'))
    return (false);
  memset(name, 0, size);
  p++;
  for (uint8_t i = 0; i < size; i++)
  {
    while (*p && *p != ']' && !isdigit(*p)) p++;
    if (!isdigit(*p))
      break;
    name[i] = atoi(p);
    while (isdigit(*p)) p++;
  }
  return (true);
}

FLASHMEM void get_sd_performance_name_json(uint8_t number)
{
  memset(seq.name_temp, 0, FILENAME_LEN);
  if (sd_card_internal > 0)
  {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SEQUENCER_CONFIG_NAME);

    // first check if file exists...
    // AudioNoInterrupts();
    if (SD.exists(filename))
    {
      if (read_performance_name_quick(filename, seq.name_temp, FILENAME_LEN))
        return;
      // ... and if: load

      json = SD.open(filename);
      auto& data_json = g_json_doc; data_json.clear();
      if (json)
      {
        deserializeJson(data_json, json);
        json.close();
        // AudioInterrupts();
      }
      if (data_json[PSTR("seq_name")][0] != 0)
      {
        for (uint8_t i = 0; i < FILENAME_LEN; i++)
        {
          seq.name_temp[i] = data_json[PSTR("seq_name")][i];
        }
#ifdef DEBUG
        LOG.print(F("Get performance name for "));
        LOG.print(number);
        LOG.print(F(": "));
        LOG.print(seq.name_temp);
        LOG.println();
#endif
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("Cannot get performance name for "));
        LOG.print(number);
        LOG.println();
      }
#endif
    }
  }
}


extern uint16_t perf_load_options;
extern void update_seq_speed();

FLASHMEM bool load_sd_performance_json(uint8_t number)
{
  bool seq_was_running = false;
  if (seq_any_running())
  {
    seq_was_running = true;
    handleStop();
  }
  dac_mute();
  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);

  load_sd_engines_json(number);   // first, before the engines' own files; none: all enabled
if (bitRead(perf_load_options, perf_trio))   load_sd_trio_json(number);
if (bitRead(perf_load_options, perf_analog)) load_sd_analog_json(number);

  if (bitRead(perf_load_options, perf_epiano))
  {
    load_sd_epiano_json(number);
  }

  load_sd_drummappings_json(number);

#if defined COMPILE_FOR_PSRAM
  if (bitRead(perf_load_options, perf_samples))
    load_sd_multisample_presets_json(number);
#endif

  if (bitRead(perf_load_options, perf_braids))
    load_sd_braids_json(number, 0);

  if (bitRead(perf_load_options, perf_synthdrums))
    load_sd_synth_drums_json(number); // no file in older performances: the default kit
#ifdef LXR_DRUMS
  if (bitRead(perf_load_options, perf_lxrdrums))
    load_sd_lxrdrums_json(number);    // none: the init kit
#endif
#ifdef SYNTH_PLUGINS
  const bool plugins_found = load_sd_plugins_json(number);   // none: the slots empty
#endif


  if (bitRead(perf_load_options, perf_effects))
  {
    load_sd_multiband_json(number);
    load_sd_sidechain_json(number);
  }

  load_sd_envelopes_json(number);

#ifdef COMPILE_FOR_PSRAM
  load_sd_samples_json(number);
  load_sd_slices_json(number);
#endif

#ifdef GRANULAR
  load_sd_granular_json(number);
#endif

  configuration.sys.performance_number = number;

  if (sd_card_internal > 0)
  {
    //snprintf(filename, sizeof(filename), "/%s/%d/%s.json", PERFORMANCE_CONFIG_PATH, number, SEQUENCER_CONFIG_NAME);
    sprintf(filename, PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SEQUENCER_CONFIG_NAME);
    // first check if file exists...
    if (SD.exists(filename))
    {
      // ... and if: load
#ifdef DEBUG
      LOG.print(F("Found Performance configuration ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
#endif

      json = SD.open(filename);
      if (json)
      {
        auto& data_json = g_json_doc; data_json.clear();
        deserializeJson(data_json, json);
        json.close();

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        // Reset voice group budgets/strategies before applying performance-specific overrides
        init_default_sample_voice_group_config();

        if (bitRead(perf_load_options, perf_seq))
        {
          if (data_json[PSTR("seq_name")][0] != 0)
          {
            for (uint8_t i = 0; i < FILENAME_LEN; i++)
            {
              seq.name[i] = data_json[PSTR("seq_name")][i];
            }
          }

        }

        // A channel is taken when it was saved (OMNI is 0, so "> 0" lost a saved OMNI);
        // never saved before: the default channel stays
        if (data_json.containsKey(PSTR("drum_midi_channel")))
          drum_midi_channel = data_json[PSTR("drum_midi_channel")];
        if (data_json.containsKey(PSTR("slices_midi_channel")))
          slices_midi_channel = data_json[PSTR("slices_midi_channel")];
        if (data_json.containsKey(PSTR("synth_drums_midi_channel")))
          synth_drums_midi_channel = data_json[PSTR("synth_drums_midi_channel")];
        else if (data_json.containsKey(PSTR("loom_drums_midi_channel"))) // the name test builds used before the rename
          synth_drums_midi_channel = data_json[PSTR("loom_drums_midi_channel")];
#ifdef LXR_DRUMS
        if (data_json.containsKey(PSTR("lxr_drums_midi_channel")))
          lxrdrums_midi_channel = data_json[PSTR("lxr_drums_midi_channel")];
        if (data_json.containsKey(PSTR("lxr_note_midi_channel")))
          lxrdrums_note_midi_channel = data_json[PSTR("lxr_note_midi_channel")];
#endif

        // Load voice group configuration with validation
        if (data_json.containsKey(PSTR("sample_group_config")))
        {
          for (uint8_t i = 0; i < NUM_VOICE_GROUPS; i++)
          {
            if (data_json[PSTR("sample_group_config")][i].containsKey(PSTR("max_voices")))
            {
              uint8_t max_voices = data_json[PSTR("sample_group_config")][i][PSTR("max_voices")];
              sample_voice_group_config[i].max_voices = constrain(max_voices, 0, NUM_DRUMS);
            }

            if (data_json[PSTR("sample_group_config")][i].containsKey(PSTR("strategy")))
            {
              uint8_t strategy = data_json[PSTR("sample_group_config")][i][PSTR("strategy")];
              if (strategy <= ALLOCATION_LAST_NOTE_PRIORITY)
                sample_voice_group_config[i].strategy = (allocation_strategy_t)strategy;
            }
          }
#ifdef DEBUG
          LOG.println(F("Loaded voice group configuration from performance file"));
#endif
        }
        else
        {
          // Legacy file without sample_group_config - keep current/default settings
#ifdef DEBUG
          LOG.println(F("Legacy performance file - using default voice group configuration"));
#endif
        }

        // Load voice group assignments for all samples (internal + custom)
        if (data_json.containsKey(PSTR("sample_voice_group")))
        {
          for (uint8_t i = 0; i < NUM_DRUMSET_CONFIG; i++)
          {
            if (data_json[PSTR("sample_voice_group")][i] >= 0 && data_json[PSTR("sample_voice_group")][i] < NUM_VOICE_GROUPS)
            {
              drum_config[i].voice_group = data_json[PSTR("sample_voice_group")][i];
            }
          }
#ifdef DEBUG
          LOG.println(F("Loaded sample voice group assignments from performance file"));
#endif
        }


        for (uint8_t instance_id = 0; instance_id < NUM_DEXED; instance_id++)
        {
#ifdef DEBUG
          LOG.print(F("Load Voice-Config "));
          LOG.print(instance_id + 1);
          LOG.print(F(" for sequencer"));
#endif

          if (instance_id < 2 && bitRead(perf_load_options, perf_msynth))
            load_sd_microsynth_json(number, instance_id);

          if (bitRead(perf_load_options, perf_dexed))
          {
            load_sd_voiceconfig_json(number, instance_id);
            load_sd_voice(configuration.dexed[instance_id].pool, configuration.dexed[instance_id].bank, configuration.dexed[instance_id].voice, instance_id);
            MicroDexed[instance_id]->setGain(midi_volume_transform(map(configuration.dexed[instance_id].sound_intensity, SOUND_INTENSITY_MIN, SOUND_INTENSITY_MAX, 0, 127)));
            MicroDexed[instance_id]->panic();
          }

        }

        if (NUM_DEXED > 2)
        {
          if (configuration.dexed[2].midi_channel == 0)
            configuration.dexed[2].midi_channel = MIDI_CHANNEL_OFF;
          if (configuration.dexed[3].midi_channel == 0)
            configuration.dexed[3].midi_channel = MIDI_CHANNEL_OFF;
        }

        //load_sd_drumsettings_json(number); check if necessary phtodo

        if (bitRead(perf_load_options, perf_effects))
          load_sd_fx_json(configuration.sys.performance_number); //loaded here since bpm must be loaded first

        // the sequencer: useq.txt, or the data of the old sequencers imported
        // when this performance has no useq.txt yet
        if (bitRead(perf_load_options, perf_seq)) {
          useq_performance_load(number);
          useq_patt_forget_preview();
        }
#ifdef SYNTH_PLUGINS
        // upstream's performance: its vintage engines into the slots (after
        // the song: the engines it plays)
        if (!plugins_found)
          load_sd_vintage_json(number, false);
#endif
        dac_unmute();
        update_seq_speed();                   // tempo-synced delays follow the loaded tempo

        if (seq_was_running)
          handleStart();

        return (true);
      }
#ifdef DEBUG
      else
      {
        LOG.print(F("E : Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else
    {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
  return (false);
}

FLASHMEM bool check_sd_performance_exists(uint8_t number)
{
  if (number < 0)
    return (false);

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  // AudioNoInterrupts();
  if (sd_card_internal > 0)
  {
    char filename[CONFIG_FILENAME_LEN];

    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, SEQUENCER_CONFIG_NAME);

    // check if file exists...
    if (SD.exists(filename))
    {
      // AudioInterrupts();
      return (true);
    }
    else
    {
      // AudioInterrupts();
      return (false);
    }
  }
  else
  {
    // AudioInterrupts();
    return (false);
  }
}

FLASHMEM bool check_sd_braids_patch_exists(uint8_t number)
{
  if (number < 0)
    return (false);

  number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
  if (sd_card_internal > 0)
  {
    char filename[CONFIG_FILENAME_LEN];

    snprintf(filename, sizeof(filename), PSTR("/BRAIDS/pb%02d.json"), number);

    // check if file exists...
    if (SD.exists(filename))
    {
      return (true);
    }
    else
    {
      return (false);
    }
  }
  else
  {
    return (false);
  }
}



FLASHMEM bool check_sd_noisemaker_config_exists()
{

  if (sd_card_internal > 0)
  {
    char filename[CONFIG_FILENAME_LEN];
    snprintf(filename, sizeof(filename), PSTR("/%s.json"), CONFIG_NOISEMAKER);

    // check if file exists...
    if (SD.exists(filename))
    {
      return (true);
    }
    else
    {
      return (false);
    }
  }
  else
  {
    return (false);
  }
}


/******************************************************************************
   HELPER FUNCTIONS
 ******************************************************************************/
FLASHMEM bool get_sd_data(File sysex, uint8_t format, uint8_t* conf)
{
  uint16_t n;
  int32_t bulk_checksum_calc = 0;
  int8_t bulk_checksum;

#ifdef DEBUG
  LOG.print(F("Reading "));
  LOG.print(sysex.size());
  LOG.println(F(" bytes."));
#endif

  if (sysex.read() != 0xf0) // check sysex start-byte
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx start byte not found."));
#endif
    return (false);
  }
  if (sysex.read() != 0x67) // check sysex vendor is unofficial SYSEX-ID for MicroDexed
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx vendor not unofficial SYSEX-ID for MicroDexed."));
#endif
    return (false);
  }
  if (sysex.read() != format) // check for sysex type
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx type not found."));
#endif
    return (false);
  }
  sysex.seek(sysex.size() - 1);
  if (sysex.read() != 0xf7) // check sysex end-byte
  {
#ifdef DEBUG
    LOG.println(F("E : SysEx end byte not found."));
#endif
    return (false);
  }

  sysex.seek(sysex.size() - 2); // Bulk checksum
  bulk_checksum = sysex.read();

  sysex.seek(3); // start of bulk data
  for (n = 0; n < sysex.size() - 6; n++)
  {
    uint8_t d = sysex.read();
    bulk_checksum_calc -= d;
#ifdef DEBUG
    LOG.print(F("SYSEX data read: 0x"));
    LOG.println(d, HEX);
#endif
  }
  bulk_checksum_calc &= 0x7f;

  if (int8_t(bulk_checksum_calc) != bulk_checksum)
  {
#ifdef DEBUG
    LOG.print(F("E : Bulk checksum mismatch : 0x"));
    LOG.print(int8_t(bulk_checksum_calc), HEX);
    LOG.print(F(" != 0x"));
    LOG.println(bulk_checksum, HEX);
#endif
    return (false);
  }
#ifdef DEBUG
  else
  {
    LOG.print(F("Bulk checksum : 0x"));
    LOG.print(int8_t(bulk_checksum_calc), HEX);
    LOG.print(F(" [0x"));
    LOG.print(bulk_checksum, HEX);
    LOG.println(F("]"));
  }
#endif

  sysex.seek(3); // start of bulk data
  for (n = 0; n < sysex.size() - 6; n++)
  {
    uint8_t d = sysex.read();
    *(conf++) = d;
  }

#ifdef DEBUG
  LOG.println(F("SD data loaded."));
#endif

  return (true);
}

FLASHMEM bool write_sd_data(File sysex, uint8_t format, uint8_t* data, uint16_t len)
{
#ifdef DEBUG
  LOG.print(F("Storing SYSEX format 0x"));
  LOG.print(format, HEX);
  LOG.print(F(" with length of "));
  LOG.print(len, DEC);
  LOG.println(F(" bytes."));
#endif

  // write sysex start
  sysex.write(0xf0);
#ifdef DEBUG
  LOG.println(F("Write SYSEX start:    0xf0"));
#endif
  // write sysex vendor is unofficial SYSEX-ID for MicroDexed
  sysex.write(0x67);
#ifdef DEBUG
  LOG.println(F("Write SYSEX vendor:   0x67"));
#endif
  // write sysex format number
  sysex.write(format);
#ifdef DEBUG
  LOG.print(F("Write SYSEX format:   0x"));
  LOG.println(format, HEX);
#endif
  // write data
  sysex.write(data, len);
#ifdef DEBUG
  for (uint16_t i = 0; i < len; i++)
  {
    LOG.print(F("Write SYSEX data:     0x"));
    LOG.println(data[i], HEX);
  }
#endif
  // write checksum
  sysex.write(calc_checksum(data, len));
#ifdef DEBUG
  uint8_t checksum = calc_checksum(data, len);
  sysex.write(checksum);
  LOG.print(F("Write SYSEX checksum: 0x"));
  LOG.println(checksum, HEX);
#endif
  // write sysex end
  sysex.write(0xf7);

#ifdef DEBUG
  LOG.println(F("Write SYSEX end:      0xf7"));
#endif

  return (true);
}

FLASHMEM bool get_bank_name(uint8_t p, uint8_t b, char* bank_name)
{
#ifdef DEBUG
  LOG.printf("get bank name for bank [%d]\n", b);
#endif
  b = constrain(b, 0, MAX_BANKS - 1);

  if (sd_card_internal > 0)
  {
    File sysex_dir;
    char bankdir[FILENAME_LEN + 4];

    snprintf(bankdir, sizeof(bankdir), PSTR("/%s/%d/%d"), DEXED_CONFIG_PATH, p, b);

    sysex_dir = SD.open(bankdir);
    if (!sysex_dir)
    {
      strcpy(bank_name, sError);

#ifdef DEBUG
      LOG.print(F("E : Cannot open "));
      LOG.print(bankdir);
      LOG.println(F(" on SD."));
#endif
      return false;
    }

    File entry;
    do
    {
      entry = sysex_dir.openNextFile();
    } while (entry.isDirectory());

    if (entry.isDirectory())
    {
      strcpy(bank_name, sError);
      entry.close();
      sysex_dir.close();
      return false;
    }

    strip_extension(entry.name(), bank_name, BANK_NAME_LEN);
    string_toupper(bank_name);

    entry.close();
    sysex_dir.close();

    return true;
  }

  strcpy(bank_name, sError);
  return false;
}

FLASHMEM bool get_voice_name(uint8_t p, uint8_t b, uint8_t v, char* voice_name)
{
#ifdef DEBUG
  LOG.printf("get voice name for voice [%d]\n", v + 1);
#endif
  b = constrain(b, 0, MAX_BANKS - 1);

  if (sd_card_internal > 0)
  {
    File sysex_dir;
    char bankdir[FILENAME_LEN + 4];

    snprintf(bankdir, sizeof(bankdir), PSTR("/%s/%d/%d"), DEXED_CONFIG_PATH, p, b);

    sysex_dir = SD.open(bankdir);
    if (!sysex_dir)
    {
      strcpy(voice_name, sError);

#ifdef DEBUG
      LOG.print(F("E : Cannot open "));
      LOG.print(bankdir);
      LOG.println(F(" on SD."));
#endif
      return false;
    }

    File entry;
    do
    {
      entry = sysex_dir.openNextFile();
    } while (entry.isDirectory());

    if (entry.isDirectory())
    {
      strcpy(voice_name, sError);
      entry.close();
      sysex_dir.close();
      return false;
    }

    // load name of voices of the bank
#ifdef DEBUG
    char bank_name[BANK_NAME_LEN];
    strip_extension(entry.name(), bank_name, BANK_NAME_LEN);
    string_toupper(bank_name);
    LOG.printf("Get voice name from [/%s/%d/%d/%s.syx]\n", DEXED_CONFIG_PATH, b, p, bank_name);
#endif
    memset(voice_name, 0, VOICE_NAME_LEN);
    entry.seek(124 + (v * 128));
    entry.read(voice_name, min(VOICE_NAME_LEN, 10));
    string_toupper(voice_name);

#ifdef DEBUG
    LOG.printf("Found voice-name [%s] for bank [%d] and voice [%d]\n", voice_name, b, v + 1);
#endif

    entry.close();
    sysex_dir.close();

    return true;
  }

  strcpy(voice_name, sError);
  return false;
}

FLASHMEM uint8_t calc_checksum(uint8_t* data, uint16_t len)
{
  int32_t bulk_checksum_calc = 0;

  for (uint16_t n = 0; n < len; n++)
    bulk_checksum_calc -= data[n];

  return (bulk_checksum_calc & 0x7f);
}

FLASHMEM void strip_extension(const char* s, char* target, uint8_t len)
{
  char tmp[CONFIG_FILENAME_LEN];
  char* token;

  strncpy(tmp, s, sizeof(tmp) - 1);
  tmp[sizeof(tmp) - 1] = '\0';
  token = strtok(tmp, ".");
  // at most len - 1 characters: target has len bytes (it wrote target[len]
  // and copied names of any length)
  strncpy(target, token == NULL ? sError : token, len - 1);
  target[len - 1] = '\0';
}

FLASHMEM void string_toupper(char* s)
{
  while (*s)
  {
    *s = toupper((unsigned char)*s);
    s++;
  }
}

#if defined COMPILE_FOR_PSRAM

FLASHMEM bool save_sd_multisample_presets_json(uint8_t number) {
  if (number < 0)
    return (false);

  if (sd_card_internal > 0) {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, MULTISAMPLE_PRESETS_CONFIG_NAME);
#ifdef DEBUG
    LOG.print(F("Saving multisample slot "));
    LOG.print(number);
    LOG.print(F(" to "));
    LOG.println(filename);
#endif
    if (SD.exists(filename)) {
#ifdef DEBUG
      LOG.println(F("remove old multisample file"));
#endif
      SD.remove(filename);
    }
    json = SD.open(filename, FILE_WRITE);
    if (json) {
      char zone_filename[CONFIG_FILENAME_LEN];
      auto& data_json = g_json_doc; data_json.clear();

      for (uint8_t i = 0; i < NUM_MULTISAMPLES; i++) {
        data_json[i][PSTR("name")] = msp[i].name;
        data_json[i][PSTR("sound_intensity")] = msp[i].sound_intensity;
        data_json[i][PSTR("midi_channel")] = msp[i].midi_channel;
        data_json[i][PSTR("velocity_to_filter")] = msp[i].velocity_to_filter;

        // Save metadata about the format
        data_json[i][PSTR("num_zones")] = NUM_MULTISAMPLE_ZONES; // Save that we're using 16 zones
        data_json[i][PSTR("version")] = 2; // Version 2 for 16 zones

        for (uint8_t j = 0; j < NUM_MULTISAMPLE_ZONES; j++) { // Changed from 8 to 16
          strcpy(zone_filename, msz[i][j].filename);
          if (strchr(zone_filename, '.')) {
            *(strchr(zone_filename, '.')) = '\0';
          }
          data_json[i][PSTR("zones")][PSTR("filename")][j] = zone_filename;
          data_json[i][PSTR("zones")][PSTR("root")][j] = msz[i][j].rootnote;
          data_json[i][PSTR("zones")][PSTR("psram_no")][j] = msz[i][j].psram_entry_number;
          data_json[i][PSTR("zones")][PSTR("low")][j] = msz[i][j].low;
          data_json[i][PSTR("zones")][PSTR("high")][j] = msz[i][j].high;
          data_json[i][PSTR("zones")][PSTR("playmode")][j] = msz[i][j].playmode;
          data_json[i][PSTR("zones")][PSTR("vol")][j] = msz[i][j].vol;
          data_json[i][PSTR("zones")][PSTR("pan")][j] = msz[i][j].pan;
          data_json[i][PSTR("zones")][PSTR("rev")][j] = msz[i][j].rev;
          data_json[i][PSTR("zones")][PSTR("tune")][j] = msz[i][j].tune;
          data_json[i][PSTR("zones")][PSTR("loop_type")][j] = msz[i][j].loop_type;
          data_json[i][PSTR("zones")][PSTR("loop_start")][j] = msz[i][j].loop_start;
          data_json[i][PSTR("zones")][PSTR("loop_end")][j] = msz[i][j].loop_end;
        }
      }

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
      LOG.println(F("Write JSON data:"));
      serializeJsonPretty(data_json, Serial);
      LOG.println();
#endif
      serializeJsonPretty(data_json, json);
      json.close();
      return (true);
    }
    else {
#ifdef DEBUG
      LOG.print(F("E : Cannot open "));
      LOG.print(filename);
      LOG.println(F(" on SD."));
#endif
    }
    json.close();
  }
  return (false);
}

extern void calc_low_high(uint8_t preset);

FLASHMEM bool load_sd_multisample_presets_json(uint8_t number) {
  if (number < 0)
    return (false);

  if (sd_card_internal > 0) {
    number = constrain(number, PERFORMANCE_NUM_MIN, PERFORMANCE_NUM_MAX);
    snprintf(filename, sizeof(filename), PSTR("/%s/%d/%s.json"), PERFORMANCE_CONFIG_PATH, number, MULTISAMPLE_PRESETS_CONFIG_NAME);

    if (SD.exists(filename)) {
#ifdef DEBUG
      LOG.print(F("Found msp presets data ["));
      LOG.print(filename);
      LOG.println(F("]... loading..."));
      LOG.println(F(" "));
#endif

      json = SD.open(filename);
      if (json) {
        auto& data_json = g_json_doc; data_json.clear();
        DeserializationError error = deserializeJson(data_json, json);
        json.close();

        if (error) {
#ifdef DEBUG
          LOG.print(F("JSON deserialize error: "));
          LOG.println(error.c_str());
#endif
          return (false);
        }

#if defined(DEBUG) && defined(DEBUG_SHOW_JSON)
        LOG.println(F("Read JSON data:"));
        serializeJsonPretty(data_json, Serial);
        LOG.println();
#endif

        for (uint8_t i = 0; i < NUM_MULTISAMPLES; i++) {
          strcpy(msp[i].name, data_json[i][PSTR("name")] | "");
          msp[i].sound_intensity = data_json[i][PSTR("sound_intensity")] | 100;
          msp[i].midi_channel = data_json[i][PSTR("midi_channel")] |
            (i == 0 ? DEFAULT_MSP_MIDI_CHANNEL_INST0 : DEFAULT_MSP_MIDI_CHANNEL_INST1);

          msp[i].velocity_to_filter = data_json[i][PSTR("velocity_to_filter")];
          // Check version or num_zones to determine if we have old 8-zone or new 16-zone format
          uint8_t saved_num_zones = data_json[i][PSTR("num_zones")] | 8; // Default to 8 for old files
          uint8_t version = data_json[i][PSTR("version")] | 1; // Default to 1 for old files

          // Initialize all 16 zones with defaults
          for (uint8_t j = 0; j < NUM_MULTISAMPLE_ZONES; j++) {
            // Set defaults
            msz[i][j].rootnote = 0;
            msz[i][j].psram_entry_number = 0;
            msz[i][j].low = 0;
            msz[i][j].high = 0;
            msz[i][j].playmode = 0;
            msz[i][j].vol = 100;
            msz[i][j].pan = 20; // Center
            msz[i][j].rev = 0;
            msz[i][j].tune = 100;
            msz[i][j].loop_type = 0;
            msz[i][j].loop_start = 0;
            msz[i][j].loop_end = 0;
            memset(msz[i][j].filename, 0, sizeof(msz[i][j].filename));
          }

          // Load zones from JSON (up to saved_num_zones or NUM_MULTISAMPLE_ZONES, whichever is smaller)
          uint8_t zones_to_load = min(saved_num_zones, (uint8_t)NUM_MULTISAMPLE_ZONES);

          for (uint8_t j = 0; j < zones_to_load; j++) {
            const char* zone_filename = data_json[i][PSTR("zones")][PSTR("filename")][j] | "";
            strcpy(msz[i][j].filename, zone_filename);
            if (strlen(msz[i][j].filename) > 0)
              strcat(msz[i][j].filename, PSTR(".wav"));

            msz[i][j].rootnote = data_json[i][PSTR("zones")][PSTR("root")][j] | 0;
            msz[i][j].psram_entry_number = data_json[i][PSTR("zones")][PSTR("psram_no")][j] | 0;
            msz[i][j].low = data_json[i][PSTR("zones")][PSTR("low")][j] | 0;
            msz[i][j].high = data_json[i][PSTR("zones")][PSTR("high")][j] | 0;
            msz[i][j].playmode = data_json[i][PSTR("zones")][PSTR("playmode")][j] | 0;
            msz[i][j].vol = data_json[i][PSTR("zones")][PSTR("vol")][j] | 100;
            msz[i][j].pan = data_json[i][PSTR("zones")][PSTR("pan")][j] | 20;
            msz[i][j].rev = data_json[i][PSTR("zones")][PSTR("rev")][j] | 0;
            msz[i][j].tune = data_json[i][PSTR("zones")][PSTR("tune")][j] | 100;
            msz[i][j].loop_type = data_json[i][PSTR("zones")][PSTR("loop_type")][j] | 0;
            msz[i][j].loop_start = data_json[i][PSTR("zones")][PSTR("loop_start")][j] | 0;
            msz[i][j].loop_end = data_json[i][PSTR("zones")][PSTR("loop_end")][j] | 0;

            // For old files (version 1), set default tune if 0
            if (version == 1 && msz[i][j].tune == 0)
              msz[i][j].tune = 100;
          }

          // Recalculate zone boundaries
          //calc_low_high(i); // Not sure we need it here since it would overwrite the loaded low/high values
        }
        return (true);
      }
#ifdef DEBUG
      else {
        LOG.print(F("E: Cannot open "));
        LOG.print(filename);
        LOG.println(F(" on SD."));
      }
    }
    else {
      LOG.print(F("No "));
      LOG.print(filename);
      LOG.println(F(" available."));
#endif
    }
  }
  return (false);
}
#endif

/******************************************************************************
   SD Song Arranger
 ******************************************************************************/
 /******************************************************************************
    SD Song Arranger
  ******************************************************************************/




FLASHMEM int compare_files_by_name(storage_file_s fileA, storage_file_s fileB)
{
  String strA = fileA.name.toLowerCase();
  String strB = fileB.name.toLowerCase();

  if (strA.length() == 1)
  {
    strA = "0" + strA;
  }
  if (strB.length() == 1)
  {
    strB = "0" + strB;
  }

  if (fileA.isDirectory == fileB.isDirectory) {
    return strA < strB;
  }
  else { // sort folders before files
    return fileA.isDirectory;
  }
}

#ifdef  SECOND_SD
extern SDClass SD_EXTERNAL;
#endif



#ifdef COMPILE_FOR_PSRAM
#include <noisemaker.h>
extern NoiseMakerParams nm_params;
extern FLASHMEM void writeWavHeader(File file, unsigned int sampleRate, unsigned int channelCount);
extern FLASHMEM void encodeUint32(File& file, uint32_t value);
// Function to save the generated noise sample to the SD card
// It creates the necessary directory structure if it doesn't exist
FLASHMEM void saveNoiseToSdCard()
{
  if (!SD.begin(BUILTIN_SDCARD)) {
    Serial.println(PSTR("SD Card initialization failed!"));
    return;
  }

  uint8_t targetSlot = NUM_STATIC_PITCHED_SAMPLES + noisemaker_custom_slot;

  // Construct the full path
  char path[FULLPATH_MAX_LEN];
  snprintf(path, sizeof(path), PSTR("/CUSTOM/%s/%s"), noisemaker_short_category_names[nm_params.category], drum_config[targetSlot].filename);

  // Create directories if they don't exist
  char dir_path[FULLPATH_MAX_LEN];
  snprintf(dir_path, sizeof(dir_path), PSTR("/CUSTOM/%s"), noisemaker_short_category_names[nm_params.category]);
  if (!SD.exists(dir_path)) {
    if (!SD.mkdir(dir_path)) {
      return;
    }
  }

  if (SD.exists(path))
    SD.remove(path);

  File file;

  file = SD.open(path, FILE_WRITE);
  writeWavHeader(file, SAMPLE_RATE, drum_config[targetSlot].numChannels);

  uint32_t totalToWrite = drum_config[targetSlot].len * sizeof(int16_t);
  //uint32_t totalToWrite = drum_config[targetSlot].len * drum_config[targetSlot].numChannels * sizeof(int16_t);
  uint8_t* dataPtr = (uint8_t*)drum_config[targetSlot].drum_data;
  uint32_t totalWritten = 0;

  while (totalWritten < totalToWrite) {
    int n = file.write(dataPtr + totalWritten, totalToWrite - totalWritten);
    if (n <= 0) {
      break;
    }
    totalWritten += n;
  }

  uint32_t dataChunkSize = totalWritten;
  uint32_t mainChunkSize = 36 + dataChunkSize;

  file.seek(4);
  encodeUint32(file, mainChunkSize);
  file.seek(40);
  encodeUint32(file, dataChunkSize);

  file.flush();
  file.close();

}

FLASHMEM void saveCustomSampleToSdCard(uint8_t sample_id)
{
  if (!SD.begin(BUILTIN_SDCARD)) {
    ;
    return;
  }

  if (sample_id >= NUM_DRUMSET_CONFIG) return;

  // Get the directory path and filename
  const char* directoryPath = customSamples[sample_id - NUM_STATIC_PITCHED_SAMPLES].filepath;
  const char* fileName = drum_config[sample_id].filename;

  if (!directoryPath || strlen(directoryPath) == 0 || !fileName || strlen(fileName) == 0) {
    return;
  }

  // Construct the full file path
  char fullPath[FULLPATH_MAX_LEN]; // Use a buffer large enough for the full path
  snprintf(fullPath, sizeof(fullPath), PSTR("%s/%s"), directoryPath, fileName);

  // Check if SD card is initialized
  if (!SD.begin(BUILTIN_SDCARD)) {
    return;
  }

  // Remove existing file to prevent corruption
  if (SD.exists(fullPath)) {
    SD.remove(fullPath);
  }

  File file = SD.open(fullPath, FILE_WRITE);
  if (!file) {
    return;
  }

  writeWavHeader(file, SAMPLE_RATE, drum_config[sample_id].numChannels);

  uint32_t totalToWrite = drum_config[sample_id].len * sizeof(int16_t);
  uint8_t* dataPtr = (uint8_t*)drum_config[sample_id].drum_data;
  uint32_t totalWritten = 0;

  while (totalWritten < totalToWrite) {
    int n = file.write(dataPtr + totalWritten, totalToWrite - totalWritten);
    if (n <= 0) {
      break;
    }
    totalWritten += n;
  }

  uint32_t dataChunkSize = totalWritten;
  uint32_t mainChunkSize = 36 + dataChunkSize;

  file.seek(4);
  encodeUint32(file, mainChunkSize);
  file.seek(40);
  encodeUint32(file, dataChunkSize);

  file.flush();
  file.close();

}
#endif
