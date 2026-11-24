/*
   MicroDexed-touch

   Virtual input for external controllers (My Kontrol keyboards, ...):
   encoder turns, encoder pushes and page jumps, carried out by
   lcdml_menu_control() exactly like the two hardware encoders.
   - turns go into the encoder positions, one detent per pass, so fast
     turns are spent like a real encoder's
   - pushes hold the encoder button down for a short (or long) press, through the
     same edge detection as the hardware button (back, enter, the volume
     page, the live sequencer's grid editor, ...)
   - jumps open a page from the menu control, not from inside a page

   Call from the loop context (where the UI runs).

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#ifndef VIRTUAL_INPUT_H
#define VIRTUAL_INPUT_H

#include <stdint.h>
#include "LCDMenuLib2_typedef.h"

// encoder ENC_L or ENC_R (UI.h); steps > 0 turn clockwise
void virtual_input_turn(uint8_t encoder, int steps);
// a push of encoder ENC_L (back) or ENC_R (enter); long_press: held longer
// than LONG_BUTTON_PRESS (e.g. sequencer start, instance toggle)
void virtual_input_push(uint8_t encoder, bool long_press = false);

void virtual_input_jump_root(void);                   // the main menu
void virtual_input_jump_func(LCDML_FuncPtr_pu8 func); // a page by its function
void virtual_input_jump_id(uint8_t id);               // a page by its LCDML id
// the unified sequencer's page on a tab: 0 SONG, 1 CHAIN, 2 PATT, 3 LIVE,
// 4 TRACK, 5 MORE (useq_open_page())
void virtual_input_jump_sequencer(uint8_t tab);
// the sequencer's LIVE tab in one of its views: 0 TRK, 1 MTX (the mute
// matrix), 2 PART, 3 KEYS, 4 CHORD, 5 SONG (useq_open_live())
void virtual_input_jump_live(uint8_t mode);

// the page of an instrument the unified sequencer plays (a track's
// destination, useq_track_dest()), its instance selected on the page
// (Dexed, microsynth, multisample, analog / trio); external MIDI: the MIDI
// channels page. Open it with virtual_input_jump_func().
LCDML_FuncPtr_pu8 virtual_input_instrument_page(uint8_t dest);

// shortcut button 1..4 (e.g. a board's extra buttons, the Zynthian V4's
// S1..S4): main menu, voice select, the sequencer's PATT and SONG tabs
void virtual_input_shortcut(uint8_t button);

// from lcdml_menu_control(), after the hardware encoders and buttons were read
void virtual_input_menu_control(int8_t* encoder_position, bool* button);

#endif
