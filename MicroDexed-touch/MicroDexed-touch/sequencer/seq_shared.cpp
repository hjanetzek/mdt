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

// ============================================================================
//  seq_shared.cpp : what is left of the old sequencer.cpp
//
//  The old LSDJ sequencer and the Live Sequencer were replaced by the
//  unified sequencer (unified_seq_*). This file keeps
//    - the global "seq" with shared UI state (see sequencer.h)
//    - the number formatting helpers used by many pages
//    - the clock tick of the Ambient Garden page
//    - helpers that answer "is anything playing / which tempo" for the rest
//      of the firmware
// ============================================================================

#include "config.h"
#include "sequencer.h"
#include <LCDMenuLib2.h>
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif
#include "ambient/ambient_garden.h"
#include "sequencer/unified_seq_transport.h"
#include <TeensyTimerTool.h>
using namespace TeensyTimerTool;

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

extern bool global_edit_state;
extern LCDMenuLib2 LCDML;
extern void UI_func_ambient_garden(uint8_t param);

sequencer_t seq;

// ---------------------------------------------------------------------------
//  sequencer_timer (MicroDexed-touch.ino) is the one sequencer interrupt
//  timer. Its owner is either the sequencer (unified_seq_transport.cpp,
//  useqEngine.tick()) or, on its own page only, the Ambient Garden
//  (sequencer() below). Whoever starts takes it from the other one:
//    - handleStart() on the garden page stops the sequencer first
//    - the sequencer calls seq_timer_claim() before it starts the timer
// ---------------------------------------------------------------------------
extern PeriodicTimer sequencer_timer;

FLASHMEM void seq_timer_claim(void)
{
  if (!seq.running) return;                 // the garden does not play
  sequencer_timer.stop();                   // the garden stops, the sequencer takes the timer
  seq.running = false;
  seq.ticks = 0;
  seq.step = 0;
  ambient_garden_stop_playing();
}

// one tick of the Ambient Garden
FLASHMEM void sequencer(void)
{
  if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_ambient_garden))
    ambient_garden_sequencer();
}

FLASHMEM bool seq_any_running(void)
{
  return seq.running || useq_running();
}

FLASHMEM float seq_current_bpm(void)
{
  if (seq.running) return (float)seq.bpm;          // the Ambient Garden plays
  return useq_get_bpm();
}

extern void update_seq_speed();

FLASHMEM void seq_set_bpm(float bpm)
{
  if (seq.running) seq.bpm = (int)(bpm + 0.5f);   // the Ambient Garden plays
  else useq_set_bpm(bpm);
  update_seq_speed();
}

FLASHMEM uint8_t seq_current_step(void)
{
  if (seq.running) return seq.step & 15;
  return (uint8_t)(useqEngine.songStep() & 15);
}

FLASHMEM uint8_t seq_clock_mode(void)
{
  switch (useqEngine.clockMode()) {
  case USEQ_CLOCK_SLAVE:  return 1;
  case USEQ_CLOCK_MASTER: return 2;
  default:                return 0;
  }
}


#if defined GLOW
extern void set_glow_print_number(uint16_t x, uint8_t y, int glow_input_value, uint8_t length, uint8_t menuitem, uint8_t textsize);
extern void set_glow_print_number(uint16_t x, uint8_t y, int glow_input_value, uint8_t length, uint8_t track, uint8_t menuitem, uint8_t textsize, bool state);
extern uint8_t generic_temp_select_menu;
#endif

FLASHMEM void print_formatted_number(uint16_t number, uint8_t length)
{

  switch (length) {
  case 4:
    display.printf(PSTR("%04d"), number);
    break;

  case 3:
    display.printf(PSTR("%03d"), number);
    break;

  default:
    display.printf(PSTR("%02d"), number);
    break;
  }
}

FLASHMEM void print_formatted_number(uint16_t number, uint8_t length, uint8_t menuitem, uint8_t textsize)
{
#if defined GLOW
  if (global_edit_state == 0)
    set_glow_print_number(display.getCursorX(), display.getCursorY(), number, length, menuitem, textsize);
#endif
  print_formatted_number(number, length);
}

FLASHMEM void print_formatted_number(uint16_t number, uint8_t length, uint8_t track, uint8_t menuitem, uint8_t textsize, bool state)
{
  // song page
#if defined GLOW  && !defined ESP_DISPLAY
  if (global_edit_state == 0)
    set_glow_print_number(display.getCursorX(), display.getCursorY(), number, length, track, menuitem, textsize, state);
  else
    print_formatted_number(number, length);
#else
  print_formatted_number(number, length);
#endif

}

FLASHMEM void print_formatted_number_trailing_space(uint16_t number, uint8_t length) {
  if (length == 4) {
    display.printf(PSTR("%-4d"), number);
  }
  else {// if not 4 then length defaults to 3    
    display.printf(PSTR("%-3d"), number);
  }
}

FLASHMEM void print_formatted_number_signed(int number, uint8_t length)
{
  if (number > -1) {
    display.printf(PSTR("+%02d"), number);
  }
  else {
    display.printf(PSTR("%03d"), number); // minus sign comes automatically
  }
}
#if defined GLOW
extern void set_glow_print_formatted_number_signed(uint16_t x, uint8_t y, int input_value, uint8_t length, uint8_t menuitem, uint8_t textsize);
#endif
FLASHMEM void print_formatted_number_signed(int number, uint8_t length, uint8_t menuitem, uint8_t textsize)
{
#if defined GLOW
  if (global_edit_state == 0)
    set_glow_print_formatted_number_signed(display.getCursorX(), display.getCursorY(), number, length, menuitem, textsize);
#endif
  if (number > -1) {
    display.printf(PSTR("+%02d"), number);
  }
  else {
    display.printf(PSTR("%03d"), number); // minus sign comes automatically
  }
}

