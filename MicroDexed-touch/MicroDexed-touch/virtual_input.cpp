/*
   MicroDexed-touch

   Virtual input for external controllers, see virtual_input.h.

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.
*/

#include <Arduino.h>
#include "config.h"
#include "UI.h"
#include "LCDMenuLib2.h"
#include "virtual_input.h"
#include "sequencer.h"
#include "sequencer/unified_sequencer.h" // useq_open_page(), useq_open_live()
#include "sequencer/unified_seq_engine.h" // UseqInstrument, USEQ_DEST_CV

extern LCDMenuLib2 LCDML;
extern sequencer_t seq;
extern uint8_t selected_instance_id;
extern uint8_t microsynth_selected_instance;
extern uint8_t as_inst;
extern void UI_func_synth_drums(uint8_t param);
extern void UI_func_lxr_drums(uint8_t param);
extern void UI_func_plugins(uint8_t param);
extern uint8_t plugin_page_slot;

static const uint32_t PUSH_MS = 80;    // a short press (BUT_DEBOUNCE_MS .. LONG_BUTTON_PRESS)
static const uint32_t LONG_PUSH_MS = LONG_BUTTON_PRESS + 100;
static const uint32_t RELEASE_MS = 80; // between two pushes

static int virtual_turns[NUM_ENCODER];
// pending pushes, in order: true = long
static const uint8_t PUSH_QUEUE = 8;
static bool virtual_push_queue[NUM_ENCODER][PUSH_QUEUE];
static uint8_t virtual_push_in[NUM_ENCODER], virtual_push_out[NUM_ENCODER];
static bool virtual_pressed[NUM_ENCODER];
static uint32_t virtual_push_until[NUM_ENCODER];

enum { JUMP_NONE, JUMP_ROOT, JUMP_FUNC, JUMP_ID, JUMP_SEQUENCER, JUMP_LIVE };
static uint8_t jump_kind = JUMP_NONE;
static LCDML_FuncPtr_pu8 jump_func;
static uint8_t jump_id;
static uint8_t jump_tab;  // JUMP_SEQUENCER: the tab, JUMP_LIVE: the LIVE view

FLASHMEM void virtual_input_turn(uint8_t encoder, int steps)
{
  if (encoder < NUM_ENCODER)
    virtual_turns[encoder] += steps;
}

FLASHMEM void virtual_input_push(uint8_t encoder, bool long_press)
{
  if (encoder >= NUM_ENCODER)
    return;
  const uint8_t next = (virtual_push_in[encoder] + 1) % PUSH_QUEUE;
  if (next == virtual_push_out[encoder])
    return; // full
  virtual_push_queue[encoder][virtual_push_in[encoder]] = long_press;
  virtual_push_in[encoder] = next;
}

FLASHMEM void virtual_input_jump_root(void)
{
  jump_kind = JUMP_ROOT;
}

FLASHMEM void virtual_input_jump_func(LCDML_FuncPtr_pu8 func)
{
  jump_func = func;
  jump_kind = JUMP_FUNC;
}

FLASHMEM void virtual_input_jump_id(uint8_t id)
{
  jump_id = id;
  jump_kind = JUMP_ID;
}

FLASHMEM void virtual_input_jump_sequencer(uint8_t tab)
{
  jump_tab = tab;
  jump_kind = JUMP_SEQUENCER;
}

FLASHMEM void virtual_input_jump_live(uint8_t mode)
{
  jump_tab = mode;
  jump_kind = JUMP_LIVE;
}

FLASHMEM LCDML_FuncPtr_pu8 virtual_input_instrument_page(uint8_t dest)
{
  switch (dest)
  {
  case USEQ_INS_DX1: case USEQ_INS_DX2: case USEQ_INS_DX3: case USEQ_INS_DX4:
    selected_instance_id = dest - USEQ_INS_DX1;
    return UI_func_voice_select;
  case USEQ_INS_EPIANO: return UI_func_epiano;
  case USEQ_INS_MSYNTH1: case USEQ_INS_MSYNTH2:
    microsynth_selected_instance = dest - USEQ_INS_MSYNTH1;
    return UI_func_microsynth;
  case USEQ_INS_BRAIDS: return UI_func_braids;
  case USEQ_INS_MSP1: case USEQ_INS_MSP2:
    seq.active_multisample = dest - USEQ_INS_MSP1;
    return UI_func_MultiSamplePlay;
  case USEQ_INS_SLICES: return UI_func_slice_editor;
  case USEQ_INS_GRANULAR: return UI_func_granular;
  case USEQ_INS_TRIO: case USEQ_INS_ANALOG: case USEQ_INS_TRIO2: case USEQ_INS_ANALOG2:
    as_inst = dest == USEQ_INS_TRIO2 || dest == USEQ_INS_ANALOG2 ? 1 : 0; // the page shows that instance
    return UI_func_analog_synths;
  case USEQ_INS_DRUM: return UI_func_drums;
  case USEQ_INS_SYNTHDRUMS: return UI_func_synth_drums;
  case USEQ_INS_LXRDRUMS: return UI_func_lxr_drums;
  case USEQ_DEST_CV: return UI_func_cv_page;
  default:
#ifdef SYNTH_PLUGINS
    if (useq_ins_plugin_slot(dest) >= 0) { // the Synth Plugins page on that slot
      plugin_page_slot = useq_ins_plugin_slot(dest);
      return UI_func_plugins;
    }
#endif
    return UI_func_midi_channels; // external MIDI
  }
}

FLASHMEM void virtual_input_shortcut(uint8_t button)
{
  switch (button)
  {
  case 1: virtual_input_jump_root(); break;
  case 2: virtual_input_jump_func(UI_func_voice_select); break;
  case 3: virtual_input_jump_sequencer(2); break; // the sequencer's PATT tab
  case 4: virtual_input_jump_sequencer(0); break; // the sequencer's SONG tab
  default: break;
  }
}

FLASHMEM void virtual_input_menu_control(int8_t* encoder_position, bool* button)
{
  const uint32_t now = millis();

  for (uint8_t i = 0; i < NUM_ENCODER; i++)
  {
    // one detent per pass (4 counts; clockwise counts down), unless the
    // hardware encoder moved
    if (virtual_turns[i] != 0 && encoder_position[i] == 0)
    {
      const int dir = virtual_turns[i] > 0 ? 1 : -1;
      encoder_position[i] = -4 * dir;
      virtual_turns[i] -= dir;
    }

    // button: false = pressed
    if (virtual_pressed[i])
    {
      if ((int32_t)(now - virtual_push_until[i]) >= 0)
      {
        virtual_pressed[i] = false;
        virtual_push_until[i] = now + RELEASE_MS;
      }
      else
        button[i] = false;
    }
    else if (virtual_push_out[i] != virtual_push_in[i] && (int32_t)(now - virtual_push_until[i]) >= 0)
    {
      const bool long_press = virtual_push_queue[i][virtual_push_out[i]];
      virtual_push_out[i] = (virtual_push_out[i] + 1) % PUSH_QUEUE;
      virtual_pressed[i] = true;
      virtual_push_until[i] = now + (long_press ? LONG_PUSH_MS : PUSH_MS);
      button[i] = false;
    }
  }

  switch (jump_kind)
  {
  case JUMP_ROOT: LCDML.MENU_goRoot(); break;
  case JUMP_FUNC: LCDML.OTHER_jumpToFunc(jump_func); break;
  case JUMP_ID:   LCDML.OTHER_jumpToID(jump_id); break;
  case JUMP_SEQUENCER: useq_open_page(jump_tab); break;
  case JUMP_LIVE: useq_open_live(jump_tab); break;
  default: break;
  }
  jump_kind = JUMP_NONE;
}
