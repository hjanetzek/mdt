#include <sys/_stdint.h>
/*
   MicroDexed

   MicroDexed is a port of the Dexed sound engine
   (https://github.com/asb2m10/dexed) for the Teensy-3.5/3.6/4.x with audio shield.
   Dexed ist heavily based on https://github.com/google/music-synthesizer-for-android

   (c)2018-2021 M. Koslowski <positionhigh@gmx.de>
                H. Wirtz <wirtz@parasitstudio.de>

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software Foundation,
   Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA
*/

#ifndef _SEQUENCER_H
#define _SEQUENCER_H

#ifdef RA_DISPLAY
#include <display/GSL1680.h>
#elif defined CAPACITIVE_TOUCH_DISPLAY
#include "display/Adafruit_FT6206.h"
#elif defined ESP_DISPLAY
#include "esp_touch.h"
#elif defined GENERIC_DISPLAY
#include "display/XPT2046_Touchscreen.h"
#elif defined CAPACITIVE_TOUCH_DISPLAY
#include "display/Adafruit_FT6206.h"
#endif

#include <avr/pgmspace.h>
#include "config.h"


// ---------------------------------------------------------------------------
//  The old LSDJ sequencer and the Live Sequencer were replaced by the unified
//  sequencer (unified_seq_*). What is left here is the shared UI state that
//  other pages keep in the global "seq" (its name is kept so those pages did
//  not need changes), and the small clock the Ambient Garden page runs on.
// ---------------------------------------------------------------------------

static const float tune_frequencies2_PGM[128] = {
    8.1758, 8.6620, 9.1770, 9.7227, 10.3009, 10.9134, 11.5623, 12.2499,
    12.9783, 13.7500, 14.5676, 15.4339, 16.3516, 17.3239, 18.3540, 19.4454,
    20.6017, 21.8268, 23.1247, 24.4997, 25.9565, 27.5000, 29.1352, 30.8677,
    32.7032, 34.6478, 36.7081, 38.8909, 41.2034, 43.6535, 46.2493, 48.9994,
    51.9131, 55.0000, 58.2705, 61.7354, 65.4064, 69.2957, 73.4162, 77.7817,
    82.4069, 87.3071, 92.4986, 97.9989, 103.8262, 110.0000, 116.5409, 123.4708,
    130.8128, 138.5913, 146.8324, 155.5635, 164.8138, 174.6141, 184.9972, 195.9977,
    207.6523, 220.0000, 233.0819, 246.9417, 261.6256, 277.1826, 293.6648, 311.1270,
    329.6276, 349.2282, 369.9944, 391.9954, 415.3047, 440.0000, 466.1638, 493.8833,
    523.2511, 554.3653, 587.3295, 622.2540, 659.2551, 698.4565, 739.9888, 783.9909,
    830.6094, 880.0000, 932.3275, 987.7666, 1046.5023, 1108.7305, 1174.6591, 1244.5079,
    1318.5102, 1396.9129, 1479.9777, 1567.9817, 1661.2188, 1760.0000, 1864.6550, 1975.5332,
    2093.0045, 2217.4610, 2349.3181, 2489.0159, 2637.0205, 2793.8259, 2959.9554, 3135.9635,
    3322.4376, 3520.0000, 3729.3101, 3951.0664, 4186.0090, 4434.9221, 4698.6363, 4978.0317,
    5274.0409, 5587.6517, 5919.9108, 6271.9270, 6644.8752, 7040.0000, 7458.6202, 7902.1328,
    8372.0181, 8869.8442, 9397.2726, 9956.0635, 10548.0818, 11175.3034, 11839.8215, 12543.8540 };

typedef struct sequencer_s
{
    // ---- UI state shared by several pages ----
    bool DAC_mute_state = false;
    uint8_t active_multisample;    // multisample currently selected in editor
    const uint8_t piano[48] = { 0,1,0,1,0,0,1,0,1,0,1,0,0,1,0,1,0,0,1,0,1,0,1,0,0,1,0,1,0,0,1,0,1,0,1,0,0,1,0,1,0,0,1,0,1,0,1,0 };
    bool midi_learn_active = false;
    uint8_t cycle_touch_element = 0; // 0 = editor, 1 = touch keyboard
    uint8_t selected_track;          // MultiSamplePlayer: selected zone
    float drums_volume;
    uint8_t temp_active_menu = 99;   // Mixer
    bool smartfilter = false;
    char name[FILENAME_LEN];         // performance name
    char name_temp[FILENAME_LEN];

    // ---- clock of the Ambient Garden page (the unified sequencer has its own) ----
    bool running = false;            // the Ambient Garden plays
    uint8_t ticks;
    uint8_t ticks_max = 7;
    uint8_t step = 0;
    int tempo_ms = 180000;
    int bpm = 102;                   // Ambient Garden tempo
} sequencer_t;

void print_formatted_number(uint16_t number, uint8_t length);
void print_formatted_number(uint16_t number, uint8_t length, uint8_t menuitem, uint8_t textsize);
void print_formatted_number(uint16_t number, uint8_t length, uint8_t track, uint8_t menuitem, uint8_t textsize, bool state);
void print_formatted_number_trailing_space(uint16_t number, uint8_t length);
void print_formatted_number_signed(int number, uint8_t length);
void print_formatted_number_signed(int number, uint8_t length, uint8_t menuitem, uint8_t textsize);

// one clock tick of the Ambient Garden (sequencer_timer)
void sequencer(void);

// any sequencer plays (the unified sequencer or the Ambient Garden)
bool seq_any_running(void);
// tempo for tempo-synced effects and displays: the unified sequencer's BPM,
// the garden's while the Ambient Garden plays
float seq_current_bpm(void);
// set the tempo that plays: the garden's while it plays, else the sequencer's
void seq_set_bpm(float bpm);
// position in 1/16 steps (0..15) of what plays, for step-synced effects
uint8_t seq_current_step(void);
// clock mode in the numbering of the old sequencer: 0 internal, 1 MIDI slave, 2 MIDI master
uint8_t seq_clock_mode(void);

#endif
