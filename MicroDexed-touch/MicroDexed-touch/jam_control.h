/*
   MicroDexed-touch

   The Maschine Jam's workflows (port/MASCHINE_JAM_WORKFLOW_PLAN.md):
   views on the pads, the buttons held as modifiers, pinning, the transport.
   jam_control.cpp is the control, maschine_jam.cpp the driver (HID reports,
   LEDs, blinking, strips, level meters). This header is the interface
   between the two. Build flag MASCHINE_JAM.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#ifndef JAM_CONTROL_H
#define JAM_CONTROL_H

#include <stdint.h>
#include <stddef.h>

#ifdef MASCHINE_JAM

// buttons: bits of input report 1 (from byte 2), checked with cabl
enum
{
  JAM_SONG,
  JAM_SCENE1,                       // .. + 7, above the pads
  JAM_STEP = JAM_SCENE1 + 8,
  JAM_PAD_MODE,
  JAM_CLEAR,
  JAM_DUPLICATE,
  JAM_UP,
  JAM_LEFT,
  JAM_RIGHT,
  JAM_DOWN,
  JAM_NOTE_REPEAT,
  JAM_PAD1,                         // .. + 63, row major from the top left
  JAM_GROUP_A = JAM_PAD1 + 64,      // .. + 7, below the pads
  JAM_MST = JAM_GROUP_A + 8,
  JAM_GRP,
  JAM_IN,
  JAM_CUE,
  JAM_BROWSE,
  JAM_MACRO,
  JAM_LEVEL,
  JAM_AUX,
  JAM_CONTROL,
  JAM_AUTO,
  JAM_PERFORM,
  JAM_NOTES,
  JAM_LOCK,
  JAM_TUNE,
  JAM_SWING,
  JAM_SHIFT,
  JAM_PLAY,
  JAM_REC,
  JAM_PAGE_LEFT,
  JAM_PAGE_RIGHT,
  JAM_TEMPO,
  JAM_GRID,
  JAM_SOLO,
  JAM_MUTE,
  JAM_SELECT,
  JAM_ENCODER_TOUCH,
  JAM_ENCODER_PUSH,
  JAM_BUTTONS
};

// mono LEDs (output report 0x80), brightness 0..127
enum
{
  JAM_LED_SONG, JAM_LED_STEP, JAM_LED_PAD_MODE, JAM_LED_CLEAR, JAM_LED_DUPLICATE,
  JAM_LED_UP, JAM_LED_LEFT, JAM_LED_RIGHT, JAM_LED_DOWN, JAM_LED_NOTE_REPEAT,
  JAM_LED_BROWSE = 16,
  JAM_LED_SHIFT = 27, JAM_LED_PLAY, JAM_LED_REC, JAM_LED_PAGE_LEFT, JAM_LED_PAGE_RIGHT,
  JAM_LED_TEMPO, JAM_LED_GRID, JAM_LED_SOLO, JAM_LED_MUTE, JAM_LED_SELECT,
  JAM_LED_LEVEL_LEFT1,              // .. + 7, bottom to top
  JAM_LED_LEVEL_RIGHT1 = JAM_LED_LEVEL_LEFT1 + 8,
  JAM_MONO_LEDS = JAM_LED_LEVEL_RIGHT1 + 8
};
static const uint8_t JAM_DIM = 0x0C, JAM_ON = 0x7F;

// palette of the RGB LEDs: hue * 4 + level (0 dim, 1 medium, 2 full, 3 pale)
enum { JAM_RED = 1, JAM_ORANGE = 2, JAM_YELLOW = 5, JAM_GREEN = 7, JAM_CYAN = 9,
       JAM_BLUE = 11, JAM_PURPLE = 14, JAM_WHITE = 17 };
static inline uint8_t jam_colour(unsigned hue, unsigned level = 2)
{
  return hue == 0 ? 0 : hue * 4 + (level & 3);
}

// how an RGB LED shows its colour: solid, pulsing (full / dim), blinking
enum { JAM_SOLID, JAM_PULSE, JAM_BLINK };

// ---- the driver (maschine_jam.cpp), for the control ----

bool jam_held(unsigned button);
void jam_pad(unsigned x, unsigned y, uint8_t colour, uint8_t mode = JAM_SOLID); // x, y 0..7 from the top left
void jam_scene(unsigned n, uint8_t colour, uint8_t mode = JAM_SOLID);           // n 0..7
void jam_group(unsigned n, uint8_t colour, uint8_t mode = JAM_SOLID);           // n 0..7
void jam_light(unsigned led, uint8_t brightness);                               // mono LEDs
void jam_clear_grid(void); // pads, scene and group buttons off
void jam_strip(unsigned strip, unsigned leds, uint8_t colour); // a bar of 0..11 LEDs from the bottom

// ---- the control (jam_control.cpp), for the driver ----

void jam_control_attached(void);
void jam_control_button(unsigned button, bool on);
void jam_control_encoder(int steps);
void jam_control_strip(unsigned strip, int position); // 0..1023, -1: released
void jam_control_loop(void); // every few ms: the screen's page, the LEDs
void jam_control_state(char* reply, size_t size); // "jam state", key=value ...

#endif

#endif
