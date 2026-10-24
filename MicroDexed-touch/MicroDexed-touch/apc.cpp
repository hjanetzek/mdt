#if defined APC

#include <Arduino.h>
#include "apc.h"
#include "config.h"
#include "drums.h"
#include "sequencer.h"
#include <LCDMenuLib2.h>
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "RA8875.h"
#else
#include "ILI9341_t3n.h"
#endif
#include "UI.h"
#include "ui_mdtracker.h"   // 2024-DEC-19: MDTracker redraw API

extern void apc(uint8_t a, uint8_t b, uint8_t c);
extern drum_config_t drum_config[NUM_DRUMSET_CONFIG];
extern config_t configuration;
extern uint8_t activeSample;
extern uint8_t drum_midi_channel;
extern uint8_t APC_SAMPLE_SCROLL_OFFSET;
extern uint8_t APC_TONAL_SCROLL_OFFSET;
extern uint8_t APC_PREVIOUS_NOTE;
extern uint8_t APC_MODE;
enum_apcmixmod_t apc_mixmod = APC_EDIT_INIT_INVALID;
extern bool APC_BUTTONS_RIGHT[8];
extern void pattern_editor_play_current_step(uint8_t step);
extern void handleStart();
extern void handleStop();
extern void print_small_scaled_bar(uint8_t x, uint8_t y, int16_t input_value,
                                   int16_t limit_min, int16_t limit_max,
                                   int16_t selected_option, boolean show_bar,
                                   const char* zero_name = NULL);
extern LCDMenuLib2 LCDML;

// 2024-DEC-19: Removed externs belonging to the old seq_pattern_editor /
// seq_vel_editor (both now stubbed with #if 0 in UI.cpp):
//   print_current_sample_and_pitch_buffer
//   print_track_steps_detailed
//   seq_printAllSeqSteps / seq_printAllVelocitySteps
//   insert_pattern_step
//   _seq_pattern_change / _velocity_editor_change_pattern
//   print_content_type
//   virtual_keyboard_smart_preselect_mode / update_latch_button
// All display refresh now goes through mdtracker_force_full_redraw() /
// mdtracker_invalidate_step() from ui_mdtracker.h.

#if defined ESP_DISPLAY
extern espdisplay display;
#elif defined RA_DISPLAY
extern RA8875 display;
#else
extern ILI9341_t3n display;
#endif

extern sequencer_t seq;
extern int apc_scroll_counter;
extern char apc_scrolltext[16];
extern uint8_t apc_scroll_message;
extern bool apc_shift_key;
extern int temp_int;
uint8_t apc_out_channel;
extern void print_chain_matrix_in_song_page();
static sint16_t trigger_print_sample_or_step;
static uint8_t  last_activeSample_selected_by_sample_pad;
static uint8_t  apc_trigger_print_source_selection_volume;

// Simple wrapper so the APC-agnostic file does not need to know which
// page is currently displayed.
static inline bool apc_mdtracker_page_active(void)
{
  return LCDML.FUNC_getID() ==
         LCDML.OTHER_getIDFromFunction(UI_func_mdtracker_pattern_editor);
}

FLASHMEM void set_apc_velocity_pad(uint8_t inData1)
{
  APC_BUTTONS_RIGHT[0] = false;
  APC_BUTTONS_RIGHT[1] = false;
  APC_BUTTONS_RIGHT[5] = false;
  APC_BUTTONS_RIGHT[6] = false;
  APC_BUTTONS_RIGHT[7] = false;

  if (inData1 > 23 && inData1 < 32)          // lower row
  {
    APC_BUTTONS_RIGHT[3] = false;
    APC_BUTTONS_RIGHT[4] = true;
  }
  else if (inData1 > 31 && inData1 < 40)     // upper row
  {
    APC_BUTTONS_RIGHT[3] = true;
    APC_BUTTONS_RIGHT[4] = false;
  }
}

FLASHMEM void sub_print_volume_pad(uint8_t in, uint8_t pos, uint8_t col)
{
#if (APC != 1) // regular apc mini mk2
  if (in < 10)
    apc(pos, 0, 6);
  else if (in < 40)
    apc(pos, col, 1);
  else if (in < 60)
    apc(pos, col, 2);
  else if (in < 70)
    apc(pos, col, 3);
  else if (in < 80)
    apc(pos, col, 4);
  else if (in < 100)
    apc(pos, col, 5);
  else
    apc(pos, col, 6);
#else
  // Mk1 has no brightness – send only on/off
  if (in < 10)
    apc(pos, 0, 6);
  else if (in > 40)
    apc(pos, col, 6);
#endif
}

extern void apc_drawChar(int x, unsigned char c);

FLASHMEM void apc_print_volume_pads()
{
  if (apc_scroll_message == false)
  {
    for (uint8_t i = 0; i < 8; i++)  // Velocity Pads
      if (seq.content_type[seq.active_pattern] == 0 ||
          seq.content_type[seq.active_pattern] == 3)  // sample or sliced
        sub_print_volume_pad(drum_config[APC_SAMPLE_SCROLL_OFFSET + i - 10].vol_max,
                             i, 5);
  }
}

// 2024-DEC-19: APC grid pattern-content display for MDTracker.
// The old seq_printAllSeqSteps() / seq_printAllVelocitySteps() carried
// `#if defined APC` blocks that painted the 16 steps on the pad grid.
// MDTracker owns the LCD now, but the APC grid still needs its own view.
// Pad layout (identical to the old code):
//   notes   steps  1-8  → row 8  (pads 56-63)
//   notes   steps  9-16 → row 7  (pads 48-55)
//   vel     steps  1-8  → row 5  (pads 32-39)
//   vel     steps  9-16 → row 4  (pads 24-31)
// Volume (row 1) and selection (row 2) overlays are drawn separately by
// apc_print_volume_pads() / print_apc_source_selection_pads(), exactly as
// before; they overwrite pattern content where the regions overlap.
FLASHMEM void apc_redraw_pattern_step(uint8_t step)
{
  if (APC_MODE != APC_PATTERN_EDITOR) return;
  if (apc_scroll_message != false)    return;
  if (step >= 16)                     return;

  const uint8_t pat  = seq.active_pattern;
  const uint8_t ct   = seq.content_type[pat];
  const uint8_t note = seq.note_data[pat][step];
  const uint8_t vel  = seq.vel[pat][step];

  // --- Note cell ---
  const uint8_t note_pad = (step < 8) ? (uint8_t)(64 - 8 + step)
                                      : (uint8_t)(64 - 16 - 8 + step);
  if (ct == 0 || ct == 3) {
    if (vel < 210) apc(note_pad, note, 6);
    else           apc(note_pad, (uint8_t)(vel - 64), 6);
  }
  else {
    apc(note_pad, note, 6);
  }

  // --- Velocity cell ---
  const uint8_t vel_pad = (step < 8) ? (uint8_t)(64 - 32 + step)
                                     : (uint8_t)(64 - 32 - 8 - 8 + step);
  if (vel < 210) sub_print_volume_pad(vel, vel_pad, 45);
  else           sub_print_volume_pad(vel, vel_pad, 3);
}


FLASHMEM void apc_redraw_pattern_all()
{
  if (APC_MODE != APC_PATTERN_EDITOR) return;
  for (uint8_t i = 0; i < 16; i++)
    apc_redraw_pattern_step(i);
}

FLASHMEM void apc_clear_grid()
{
  for (uint8_t i = 0; i < 64; i++)
    apc(i, 0, 6);
}

FLASHMEM void apc_clear_right_buttons()
{
  for (uint8_t i = 0; i < 8; i++)
    apc(APC_MINI_BUTTON_RIGHT_FIRST + i, 0, 1);
}

FLASHMEM void apc_clear_bottom_buttons()
{
  for (uint8_t i = 0; i < 8; i++)
    apc(APC_MINI_BUTTON_BOTTOM_FIRST + i, 0, 1);

  if (apc_mixmod < APC_EDIT_INIT_INVALID)
    apc_mixmod = APC_EDIT_INIT_INVALID;
}

FLASHMEM void apc_set_bottom_button(int8_t volpansenddev)
{
  int new_mixmod;

  if (seq.content_type[seq.active_pattern] == 0 ||
      seq.content_type[seq.active_pattern] == 3)  // drum or sliced
  {
    switch (volpansenddev)
    {
      case APC_EDIT_VOLUME:
      case APC_EDIT_PAN:
      case APC_EDIT_P8_ENVATT:
      case APC_EDIT_M1_ENVSUS:
      case APC_EDIT_P1_ENVREL:
        new_mixmod = volpansenddev;
        break;
      case APC_EDIT_M8_ENVHOLD:
        if (APC_EDIT_M8_ENVHOLD <= apc_mixmod && apc_mixmod < APC_EDIT_M8_ENVDEC &&
            apc_mixmod < APC_EDIT_INIT_INVALID)
          new_mixmod = (int8_t)apc_mixmod + 1;
        else
          new_mixmod = APC_EDIT_M8_ENVHOLD;
        break;
      case APC_EDIT_SEND_REV:
        if (APC_EDIT_SEND_REV <= apc_mixmod && apc_mixmod < APC_EDIT_SEND_DLAY2 &&
            apc_mixmod < APC_EDIT_INIT_INVALID)
          new_mixmod = (int8_t)apc_mixmod + 1;
        else
          new_mixmod = APC_EDIT_SEND_REV;
        break;
      case APC_EDIT_DEV_PITCH:
        if (APC_EDIT_DEV_PITCH <= apc_mixmod && apc_mixmod < APC_EDIT_DEV_RESO &&
            apc_mixmod < APC_EDIT_INIT_INVALID)
          new_mixmod = (int8_t)apc_mixmod + 1;
        else
          new_mixmod = APC_EDIT_DEV_PITCH;
        break;
      default:
        new_mixmod = (int)apc_mixmod;
        break;
    }

    if (abs(new_mixmod - (int)apc_mixmod) >= APC_EDIT_OFFSET / 2 ||
        apc_mixmod >= APC_EDIT_INIT_INVALID)
    {
      for (int i = 0; i < 8; i++)
        if (i == new_mixmod / 10)
          apc(APC_MINI_BUTTON_BOTTOM_FIRST + i, 1, 1);
        else
          apc(APC_MINI_BUTTON_BOTTOM_FIRST + i, 0, 1);
    }
    apc_mixmod = (enum_apcmixmod_t)new_mixmod;
  }
  else
  {
    apc_clear_bottom_buttons();
  }
}

FLASHMEM void apc_print_right_buttons()
{
  for (uint8_t i = 0; i < 8; i++)
  {
    if (APC_BUTTONS_RIGHT[i])
      apc(APC_MINI_BUTTON_RIGHT_FIRST + i, 1, 1);
    else
      apc(APC_MINI_BUTTON_RIGHT_FIRST + i, 0, 1);
  }
}

FLASHMEM void print_apc_source_selection_pads()
{
  if (apc_scroll_message == false)
  {
    if (seq.content_type[seq.active_pattern] == 0 ||
        seq.content_type[seq.active_pattern] == 3)  // drum or sliced
    {
      for (uint8_t i = 0; i < 8; i++)
      {
        if (i == activeSample - APC_SAMPLE_SCROLL_OFFSET + 10 && APC_BUTTONS_RIGHT[6])
          apc(8 + i, 8 + i + APC_SAMPLE_SCROLL_OFFSET, 11);
        else
          apc(8 + i, 8 + i + APC_SAMPLE_SCROLL_OFFSET, 6);
      }
    }
    else  // tonal instrument
    {
      for (uint8_t i = 0; i < 24; i++)
      {
        if (i == temp_int - APC_TONAL_SCROLL_OFFSET && APC_BUTTONS_RIGHT[6])
          apc(i, APC_TONAL_SCROLL_OFFSET + i, 11);
        else
          apc(i, APC_TONAL_SCROLL_OFFSET + i, 6);
      }
    }
  }
}

// 2024-DEC-19: fader events arrive in bursts (many per frame while dragging).
// Accumulate APC LED updates here and flush at most every 50 ms 
// from the periodic path, instead of firing 2 MIDI msgs per CC.
static uint16_t apc_pending_vel_redraws = 0;
static elapsedMillis apc_last_vel_led_ms = 0;
static constexpr uint16_t APC_VEL_LED_MIN_MS = 50;

/* Called cyclically from the Arduino loop() - not from MIDI interrupt. */
FLASHMEM void apc_trigger_print_in_lcd(void)
{

  // 2024-DEC-19: coalesced APC LED feedback for velocity faders.
// Only send when at least APC_VEL_LED_MIN_MS has elapsed since the last
// flush, so a fast drag produces at most 25 APC MIDI updates per second
// instead of one per incoming CC.
if (apc_pending_vel_redraws && apc_last_vel_led_ms >= APC_VEL_LED_MIN_MS) {
  for (uint8_t s = 0; s < 16; s++) {
    if (apc_pending_vel_redraws & (1u << s))
      apc_redraw_pattern_step(s);
  }
  apc_pending_vel_redraws = 0;
  apc_last_vel_led_ms = 0;
}

  if (trigger_print_sample_or_step)
  {
       if (apc_mdtracker_page_active())
    {
      if (trigger_print_sample_or_step == -1)
      {
        // 2024-DEC-19: sample selection only changes the cursor row's
        // "INSERT?" preview and the SEL field in the status bar. No need
        // to redraw the header, captions, all rows, both info lines, or
        // any of the six touch buttons.
        mdtracker_invalidate_cursor_row();
      }
      else if (trigger_print_sample_or_step >= 1000 &&
               trigger_print_sample_or_step <  1016)
      {
        mdtracker_invalidate_step((uint8_t)(trigger_print_sample_or_step - 1000));
      }
    }

    // 2024-DEC-19: keep APC grid in sync (notes + velocity for that step).
    if (trigger_print_sample_or_step == -1) {
      apc_redraw_pattern_all();                                     // <-- NEW
    }
    else if (trigger_print_sample_or_step >= 1000 &&
             trigger_print_sample_or_step <  1016) {
      apc_redraw_pattern_step((uint8_t)(trigger_print_sample_or_step - 1000)); // <-- NEW
    }
    trigger_print_sample_or_step = 0;
  }

  if (apc_trigger_print_source_selection_volume)
    apc_trigger_print_source_selection_volume--;

  if (apc_trigger_print_source_selection_volume == 1u && APC_BUTTONS_RIGHT[6])
  {
    apc_print_volume_pads();
    print_apc_source_selection_pads();
  }
}

FLASHMEM void set_apc_pad_selection(uint8_t pad)
{
  APC_BUTTONS_RIGHT[0] = false;
  APC_BUTTONS_RIGHT[1] = false;
  APC_BUTTONS_RIGHT[3] = false;
  APC_BUTTONS_RIGHT[4] = false;

  if (seq.content_type[seq.active_pattern] == 0 ||
      seq.content_type[seq.active_pattern] == 3)  // sample or sliced
  {
    for (uint8_t i = 0; i < 8; i++)
      if (pad - 8 == i)
        activeSample = APC_SAMPLE_SCROLL_OFFSET + i;
  }
  else  // tonal instrument
  {
    for (uint8_t i = 0; i < 24; i++)
      if (pad == i)
        temp_int = APC_TONAL_SCROLL_OFFSET + i;
  }

  if (pad == APC_PREVIOUS_NOTE && APC_BUTTONS_RIGHT[6])
  {
    APC_BUTTONS_RIGHT[6] = false;
    APC_BUTTONS_RIGHT[5] = false;
    APC_BUTTONS_RIGHT[7] = false;
  }
  else if (APC_BUTTONS_RIGHT[6] == false)
  {
    APC_BUTTONS_RIGHT[6] = true;
    if (seq.content_type[seq.active_pattern] == 1 ||
        seq.content_type[seq.active_pattern] == 2)
    {
      APC_BUTTONS_RIGHT[5] = true;
      APC_BUTTONS_RIGHT[7] = true;
    }
  }
  apc_print_right_buttons();
}

FLASHMEM void apc_fader_control(uint8_t in1, uint8_t in2)
{
  uint8_t old_activeSample;
  for (uint8_t i = 0; i < 8; i++)
  {
    if (in1 - 48 == i)
    {
      if (APC_BUTTONS_RIGHT[6])  // sample select mode
      {
        old_activeSample = activeSample;
        activeSample = in1 - 48 + APC_SAMPLE_SCROLL_OFFSET - 10;
        if (activeSample < sizeof(drum_config) / sizeof(drum_config[0]))
        {
          int16_t position_y;
          int16_t input_value;
          int16_t limit_min = 0, limit_max = 100;
          if (LCDML.FUNC_getID() == LCDML.OTHER_getIDFromFunction(UI_func_drums) &&
              last_activeSample_selected_by_sample_pad == activeSample + 10)
            position_y = 1;
          else
            position_y = 0;

          uint8_t scale_0_100  = (uint8_t)((int32_t)(in2 * 788) / 1000);
          int8_t  scale_m99_99 = (int8_t)((((int32_t)in2 - 64) * 1571) / 1000) + 1;
          input_value = scale_0_100;

          switch (apc_mixmod) {
            case APC_EDIT_VOLUME:
              drum_config[activeSample].vol_max = scale_0_100;
              if (position_y) { position_y = 3; limit_max = 200; }
              break;
            case APC_EDIT_P8_ENVATT:
              drum_config[activeSample].env_attack = scale_0_100;
              if (position_y) position_y = 11;
              break;
            case APC_EDIT_PAN:
              drum_config[activeSample].pan = scale_m99_99;
              if (position_y) { position_y = 4; input_value = scale_m99_99;
                                limit_min = -99; limit_max = 99; }
              break;
            case APC_EDIT_M8_ENVHOLD:
              drum_config[activeSample].env_hold = scale_0_100;
              if (position_y) position_y = 12;
              break;
            case APC_EDIT_M8_ENVDEC:
              drum_config[activeSample].env_decay = scale_0_100;
              if (position_y) position_y = 13;
              break;
            case APC_EDIT_M1_ENVSUS:
              drum_config[activeSample].env_sustain = scale_0_100;
              if (position_y) position_y = 14;
              break;
            case APC_EDIT_P1_ENVREL:
              drum_config[activeSample].env_release = scale_0_100;
              if (position_y) position_y = 15;
              break;
            case APC_EDIT_SEND_REV:
              drum_config[activeSample].reverb_send = scale_0_100;
              if (position_y) position_y = 5;
              break;
            case APC_EDIT_SEND_DLAY1:
              drum_config[activeSample].delay1 = scale_0_100;
              if (position_y) position_y = 6;
              break;
            case APC_EDIT_SEND_DLAY2:
              drum_config[activeSample].delay2 = scale_0_100;
              if (position_y) position_y = 7;
              break;
            case APC_EDIT_DEV_PITCH:
              scale_0_100 = (uint8_t)((int32_t)(in2 * 788) / 500);
              drum_config[activeSample].pitch = scale_0_100;
              if (position_y) { position_y = 8; input_value = scale_0_100;
                                limit_max = 200; }
              break;
            case APC_EDIT_DEV_CUTOFF:
              drum_config[activeSample].filter_freq = scale_0_100;
              if (position_y) position_y = 18;
              break;
            case APC_EDIT_DEV_RESO:
              drum_config[activeSample].filter_q = scale_0_100;
              if (position_y) position_y = 19;
              break;
            case APC_EDIT_INIT_INVALID:
            default:
              position_y = 0;
              break;
          }
          if (position_y)
            print_small_scaled_bar(0, position_y, input_value,
                                   limit_min, limit_max, 1, 1, NULL);
        }
        else
          activeSample = old_activeSample;
      }

   if (APC_BUTTONS_RIGHT[3])   // steps 1-8
{
  if (seq.vel[seq.active_pattern][in1 - 48] < 210)
  {
    seq.vel[seq.active_pattern][in1 - 48] = in2;
    if (apc_mdtracker_page_active())
      mdtracker_invalidate_velocity_step((uint8_t)(in1 - 48));   // <-- was _step
  }
}
if (APC_BUTTONS_RIGHT[4])   // steps 9-16
{
  if (seq.vel[seq.active_pattern][in1 - 48 + 8] < 210)
  {
    seq.vel[seq.active_pattern][in1 - 48 + 8] = in2;
    if (apc_mdtracker_page_active())
      mdtracker_invalidate_velocity_step((uint8_t)(in1 - 48 + 8)); // <-- was _step
  }
}
    }
  }

  if (APC_BUTTONS_RIGHT[6] &&
      activeSample < sizeof(drum_config) / sizeof(drum_config[0]))
  {
    apc_trigger_print_source_selection_volume = 255u;
  }
}

FLASHMEM void apc_insert_pattern_step(uint8_t inData1)
{
  uint8_t input_step;
  if (inData1 >= 64 - 8)
    input_step = inData1 - 56;
  else
    input_step = inData1 - 48 + 8;

  if (APC_BUTTONS_RIGHT[6] || apc_shift_key)  // insert mode or shift-delete
  {
    const uint8_t pat = seq.active_pattern;
    const uint8_t ct  = seq.content_type[pat];

    if (apc_shift_key)
    {
      seq.note_data[pat][input_step] = 0;
      seq.vel[pat][input_step]       = 0;
    }
    else if (ct == 0 || ct == 3)  // drum / slice
    {
      if (activeSample < NUM_DRUMSET_CONFIG &&
          drum_config[activeSample].midinote > 209)       // pitched sample
      {
        if (seq.note_data[pat][input_step] == 0)
        {
          seq.vel[pat][input_step] = drum_config[activeSample].midinote;
          seq.note_data[pat][input_step] =
            (temp_int > 24) ? (uint8_t)temp_int : 24;
          pattern_editor_play_current_step(input_step);
        }
        else
        {
          seq.vel[pat][input_step] = drum_config[activeSample].midinote;
        }
      }
      else if (activeSample < NUM_DRUMSET_CONFIG)         // normal sample
      {
        if (seq.note_data[pat][input_step] == drum_config[activeSample].midinote)
        {
          seq.note_data[pat][input_step] = 0;
          seq.vel[pat][input_step]       = 0;
        }
        else
        {
          seq.note_data[pat][input_step] = drum_config[activeSample].midinote;
          seq.vel[pat][input_step]       = 120;
          pattern_editor_play_current_step(input_step);
        }
      }
    }
    else  // tonal instrument
    {
      if (temp_int == 109 || seq.note_data[pat][input_step] == temp_int)
      {
        seq.note_data[pat][input_step] = 0;
        seq.vel[pat][input_step]       = 0;
      }
      else if (temp_int == 110)   // latch
      {
        seq.note_data[pat][input_step] = 130;
      }
      else if (seq.note_data[pat][input_step] != temp_int)
      {
        seq.note_data[pat][input_step] = (uint8_t)temp_int;
        seq.vel[pat][input_step]       = (ct == 2) ? 200 : 120;
        pattern_editor_play_current_step(input_step);
      }
    }

       if (apc_mdtracker_page_active())
    {
      // 2024-DEC-19: Only the modified row and, if its text changed, the
      // SEL field in the status bar need to repaint. Do NOT call
      // mdtracker_force_full_redraw() — that redraws the entire page
      // (header, captions, all rows, both info lines, all six touch
      // buttons) on every pad press, which is pure flicker.
      mdtracker_invalidate_step(input_step);
    }
    apc_redraw_pattern_step(input_step);
  }
  else  // edit mode: navigate to step, sync APC scroll offsets
  {
    APC_BUTTONS_RIGHT[0] = true;
    APC_BUTTONS_RIGHT[1] = true;
    APC_BUTTONS_RIGHT[3] = false;
    APC_BUTTONS_RIGHT[4] = false;

    if (input_step > 7)
    {
      if (seq.vel[seq.active_pattern][input_step] < 210)
      {
        if (seq.note_data[seq.active_pattern][input_step] - input_step > 0)
        {
          if (seq.content_type[seq.active_pattern] == 0 ||
              seq.content_type[seq.active_pattern] == 3)
            APC_SAMPLE_SCROLL_OFFSET =
              seq.note_data[seq.active_pattern][input_step] - input_step;
          else
            APC_TONAL_SCROLL_OFFSET =
              seq.note_data[seq.active_pattern][input_step] - input_step;
        }
      }
    }
    else
    {
      if (seq.vel[seq.active_pattern][input_step] < 210)
      {
        if (seq.note_data[seq.active_pattern][input_step] - input_step - 8 > 0)
        {
          if (seq.content_type[seq.active_pattern] == 0 ||
              seq.content_type[seq.active_pattern] == 3)
            APC_SAMPLE_SCROLL_OFFSET =
              seq.note_data[seq.active_pattern][input_step] - input_step - 8;
          else
            APC_TONAL_SCROLL_OFFSET =
              seq.note_data[seq.active_pattern][input_step] - input_step - 8;
        }
      }
    }
    apc_print_volume_pads();
    pattern_editor_play_current_step(input_step);
  }
  apc_print_right_buttons();
}

FLASHMEM void apc_drawString_Background()
{
  uint8_t len = strlen(apc_scrolltext);
  if (apc_scroll_counter == 0)
  {
    if (apc_scroll_message == true)
      apc_clear_grid();
    else
    {
      for (uint8_t i = 0; i < 6; i++)
        apc(23 + i * 8, 0, 6);
    }
    delay(50);
  }

  if (apc_scroll_message == true)
  {
    for (uint8_t i = 0; i < len; i++)
      apc_drawChar(8 + i * 6 - apc_scroll_counter, apc_scrolltext[i]);
    delay(60);
  }
  else
  {
    for (uint8_t i = 0; i < len; i++)
      apc_drawChar(i * 4, apc_scrolltext[i]);
    delay(30);
  }

  if (apc_scroll_message && apc_scroll_counter < len * 6 + 8)
    apc_scroll_counter++;
  else
  {
    apc_scroll_message = false;
    apc_scroll_counter = 0;

    delay(50);
    if (APC_MODE == APC_PATTERN_EDITOR)
    {
      apc_clear_grid();
      apc_print_right_buttons();
      apc_redraw_pattern_all();                               // <-- NEW
      apc_print_volume_pads();
      print_apc_source_selection_pads();

      if (apc_mdtracker_page_active())
        mdtracker_force_full_redraw();
    }
  }
}

FLASHMEM void apc_print_pattern_number()
{
  snprintf_P(apc_scrolltext, sizeof(apc_scrolltext), PSTR("%02d"),
             seq.active_pattern);
  apc_scroll_counter = 0;
  apc_scroll_message = 2;
}

FLASHMEM void check_and_clear_row3()
{
  if (seq.content_type[seq.active_pattern] == 0 ||
      seq.content_type[seq.active_pattern] == 3)  // drum or sliced
  {
    for (uint8_t i = 0; i < 8; i++)
      apc(16 + i, 0, 6);
  }
}

FLASHMEM void apc_pattern_change(uint8_t inData1)
{
  if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_UP)
    seq.active_pattern = constrain(seq.active_pattern + 1, 0, NUM_SEQ_PATTERN - 1);
  else if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_DOWN)
    seq.active_pattern = constrain(seq.active_pattern - 1, 0, NUM_SEQ_PATTERN - 1);

  if (seq.content_type[seq.active_pattern] == 0 ||
      seq.content_type[seq.active_pattern] == 3)  // drum or sliced
  {
    if (apc_mixmod >= APC_EDIT_INIT_INVALID)
      apc_set_bottom_button(APC_EDIT_VOLUME);
  }
  else
    apc_clear_bottom_buttons();

  APC_BUTTONS_RIGHT[0] = true;
  APC_BUTTONS_RIGHT[1] = true;
  APC_BUTTONS_RIGHT[3] = false;
  APC_BUTTONS_RIGHT[4] = false;
  APC_BUTTONS_RIGHT[5] = false;
  APC_BUTTONS_RIGHT[6] = false;
  APC_BUTTONS_RIGHT[7] = false;

  apc_print_pattern_number();
  check_and_clear_row3();
  apc_redraw_pattern_all();                                   // <-- NEW
}

extern void draw_button_on_grid(uint8_t x, uint8_t y, const char* t1,
                                const char* t2, uint8_t color);

FLASHMEM void apc_mute_matrix()
{
  if (APC_MODE == APC_MUTE_MATRIX)
  {
    uint8_t track_count = 0;
    for (uint8_t y = 0; y < 2; y++)
    {
      for (uint8_t x = 0; x < 4; x++)
      {
        if (seq.track_mute[track_count])
          apc(64 - 16 + x * 2 - 8 * y * 3, 1, 6);
        else
          apc(64 - 16 + x * 2 - 8 * y * 3, 78, 6);

        if (seq.content_type[seq.current_pattern[track_count]] > 0) // Inst.
        {
          if (seq.note_data[seq.current_pattern[track_count]][seq.step] > 12 &&
              seq.note_data[seq.current_pattern[track_count]][seq.step] != 99)
          {
            if (seq.track_mute[track_count])
              apc(64 - 8 + x * 2 - 8 * y * 3, 2, 6);
            else
              apc(64 - 8 + x * 2 - 8 * y * 3, 40, 6);
          }
          else
          {
            apc(64 - 8 + x * 2 - 8 * y * 3, 0, 6);
          }
        }
        else if (seq.vel[seq.current_pattern[track_count]][seq.step] < 210)
        {
          bool found = false;
          for (uint8_t n = 0; n < NUM_DRUMSET_CONFIG - 1; n++)
          {
            if (seq.note_data[seq.current_pattern[track_count]][seq.step] ==
                drum_config[n].midinote)
            {
              found = true;
              if (seq.track_mute[track_count])
                apc(64 - 8 + x * 2 - 8 * y * 3, 2, 6);
              else
                apc(64 - 8 + x * 2 - 8 * y * 3, 124, 6);
              break;
            }
          }
          if (found == false)
            apc(64 - 8 + x * 2 - 8 * y * 3, 0, 6);
        }
        else if (seq.vel[seq.current_pattern[track_count]][seq.step] > 209)
        {
          if (seq.track_mute[track_count])
            apc(64 - 8 + x * 2 - 8 * y * 3, 2, 6);
          else
            apc(64 - 8 + x * 2 - 8 * y * 3, 36, 6);
        }
        track_count++;
      }
    }
  }
}

FLASHMEM void apc_song()
{
  for (uint8_t x = 0; x < NUM_SEQ_TRACKS; x++)
  {
    for (uint8_t y = 0; y < 16; y++)  // visible song steps
    {
      if (seq.song[x][y + seq.scrollpos] < 99)
      {
        if (y == seq.cursor_scroll && x == seq.selected_track &&
            seq.edit_state == false && seq.loop_edit_step == 0 &&
            seq.tracktype_or_instrument_assign == 0)
          apc(64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 11);
        else
          apc(64 - 8 + x - (y * 8), seq.song[x][y + seq.scrollpos] * 3 + 1, 6);
      }
      else
      {
        if (y == seq.cursor_scroll && x == seq.selected_track &&
            seq.edit_state == false && seq.loop_edit_step == 0 &&
            seq.tracktype_or_instrument_assign == 0)
          apc(64 - 8 + x - (y * 8), 5, 11);
        else
          apc(64 - 8 + x - (y * 8), 0, 6);
      }
    }
  }
}

FLASHMEM void apc_NoteOn(byte inChannel, byte inData1, byte inData2)
{
  if (inData1 == APC_MINI_BUTTON_RIGHT_SEQ_START_STOP && !apc_shift_key)
  {
    if (!seq.running)
      handleStart();
    else
      handleStop();
  }

  if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_EDITOR && apc_shift_key)
  {
    APC_MODE = APC_PATTERN_EDITOR;
    apc_clear_grid();
    apc_print_right_buttons();
    apc_redraw_pattern_all();                                 // <-- NEW
    apc_print_volume_pads();
    print_apc_source_selection_pads();
    apc_set_bottom_button((int8_t)APC_EDIT_VOLUME);
    if (apc_mdtracker_page_active())
      mdtracker_force_full_redraw();
  }
  else if (inData1 == APC_MINI_BUTTON_RIGHT_SONG_EDITOR && apc_shift_key)
  {
    APC_MODE = APC_SONG;
    apc_clear_bottom_buttons();
    apc_song();
  }
  else if (inData1 == APC_MINI_BUTTON_RIGHT_MUTE_MATRIX && apc_shift_key)
  {
    APC_MODE = APC_MUTE_MATRIX;
    apc_clear_grid();
    apc_clear_bottom_buttons();
    apc_mute_matrix();
  }

  if (APC_MODE == APC_MUTE_MATRIX)
  {
    if (inData1 > 23 && inData1 < 64 - 8)
    {
      uint8_t pad_count = 0;
      char buf[4];
      uint8_t spacerx = 90;
      for (uint8_t y = 0; y < 2; y++)
      {
        for (uint8_t x = 0; x < 4; x++)
        {
          if (inData1 == 64 - 16 + x * 2 - 8 * y * 3)
          {
            seq.track_mute[pad_count] = !seq.track_mute[pad_count];
            if (LCDML.FUNC_getID() ==
                LCDML.OTHER_getIDFromFunction(UI_func_seq_mute_matrix))
              TouchButton::drawButton(x * spacerx, 95 + y * 55, "TRACK:",
                itoa(pad_count + 1, buf, 10),
                seq.track_mute[pad_count] ? TouchButton::BUTTON_NORMAL
                                          : TouchButton::BUTTON_ACTIVE);
          }
          pad_count++;
        }
      }
    }
    apc_mute_matrix();
  }
  else if (APC_MODE == APC_PATTERN_EDITOR)
  {
    if (inData1 == APC_MINI_BUTTON_BOTTOM_VOLUME)
      apc_set_bottom_button((int8_t)APC_EDIT_VOLUME);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_PAN)
      apc_set_bottom_button((int8_t)APC_EDIT_PAN);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SEND)
      apc_set_bottom_button((int8_t)APC_EDIT_SEND_REV);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_DEVICE)
      apc_set_bottom_button((int8_t)APC_EDIT_DEV_PITCH);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_P8 && apc_shift_key)
      apc_set_bottom_button((int8_t)APC_EDIT_P8_ENVATT);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_M8 && apc_shift_key)
      apc_set_bottom_button((int8_t)APC_EDIT_M8_ENVHOLD);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_M1 && apc_shift_key)
      apc_set_bottom_button((int8_t)APC_EDIT_M1_ENVSUS);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_P1 && apc_shift_key)
      apc_set_bottom_button((int8_t)APC_EDIT_P1_ENVREL);
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_P1)
    {
      if (seq.content_type[seq.active_pattern] == 0 ||
          seq.content_type[seq.active_pattern] == 3)
        APC_SAMPLE_SCROLL_OFFSET++;
      else
        APC_TONAL_SCROLL_OFFSET++;
      inChannel = 99;
    }
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_M1)
    {
      if (seq.content_type[seq.active_pattern] == 0 ||
          seq.content_type[seq.active_pattern] == 3)
      {
        if (APC_SAMPLE_SCROLL_OFFSET > 10)
          APC_SAMPLE_SCROLL_OFFSET--;
      }
      else
      {
        if (APC_TONAL_SCROLL_OFFSET > 10)
          APC_TONAL_SCROLL_OFFSET--;
      }
      inChannel = 99;
    }
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_M8)
    {
      if (seq.content_type[seq.active_pattern] == 0 ||
          seq.content_type[seq.active_pattern] == 3)
      {
        APC_SAMPLE_SCROLL_OFFSET = (APC_SAMPLE_SCROLL_OFFSET - 8 > 9)
          ? APC_SAMPLE_SCROLL_OFFSET - 8 : 10;
      }
      else
      {
        APC_TONAL_SCROLL_OFFSET = (APC_TONAL_SCROLL_OFFSET - 8 > 9)
          ? APC_TONAL_SCROLL_OFFSET - 8 : 10;
      }
      inChannel = 99;
    }
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_P8)
    {
      if (seq.content_type[seq.active_pattern] == 0 ||
          seq.content_type[seq.active_pattern] == 3)
        APC_SAMPLE_SCROLL_OFFSET += 8;
      else
        APC_TONAL_SCROLL_OFFSET += 8;
      inChannel = 99;
    }

    if (APC_SAMPLE_SCROLL_OFFSET < 10)
      APC_SAMPLE_SCROLL_OFFSET = 10;
    else if (APC_SAMPLE_SCROLL_OFFSET >= NUM_DRUMSET_CONFIG + 1)
      APC_SAMPLE_SCROLL_OFFSET = NUM_DRUMSET_CONFIG + 1;

    if (APC_TONAL_SCROLL_OFFSET < 10)
      APC_TONAL_SCROLL_OFFSET = 10;
    if (APC_TONAL_SCROLL_OFFSET >= 160)
      APC_TONAL_SCROLL_OFFSET = 160;

    if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_UP ||
        inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_DOWN)
      if (!apc_shift_key)
        apc_pattern_change(inData1);

    if (inData1 == APC_MINI_BUTTON_RIGHT_VELOCITY_UPPER ||
        inData1 == APC_MINI_BUTTON_RIGHT_VELOCITY_LOWER)
    {
      APC_BUTTONS_RIGHT[0] = false;
      APC_BUTTONS_RIGHT[1] = false;
      APC_BUTTONS_RIGHT[6] = false;
    }
    if (inData1 == APC_MINI_BUTTON_RIGHT_VELOCITY_UPPER)
    {
      APC_BUTTONS_RIGHT[3] = true;
      APC_BUTTONS_RIGHT[4] = false;
    }
    else if (inData1 == APC_MINI_BUTTON_RIGHT_VELOCITY_LOWER)
    {
      APC_BUTTONS_RIGHT[3] = false;
      APC_BUTTONS_RIGHT[4] = true;
    }
    else if (inData1 == APC_MINI_BUTTON_RIGHT_ENABLE_PADSEL ||
             inData1 == APC_MINI_BUTTON_RIGHT_DISAB1_PADSEL ||
             inData1 == APC_MINI_BUTTON_RIGHT_DISAB2_PADSEL)
    {
      if ((APC_BUTTONS_RIGHT[6] && inData1 == APC_MINI_BUTTON_RIGHT_ENABLE_PADSEL) ||
          (APC_BUTTONS_RIGHT[6] && (seq.content_type[seq.active_pattern] == 1 ||
                                     seq.content_type[seq.active_pattern] == 2)))
      {
        APC_BUTTONS_RIGHT[5] = false;
        APC_BUTTONS_RIGHT[6] = false;
        APC_BUTTONS_RIGHT[7] = false;
      }
      else if ((APC_PREVIOUS_NOTE != 254) ||
               (seq.content_type[seq.active_pattern] == 1 ||
                seq.content_type[seq.active_pattern] == 2))
      {
        if (inData1 == APC_MINI_BUTTON_RIGHT_ENABLE_PADSEL)
          APC_BUTTONS_RIGHT[6] = true;

        if (seq.content_type[seq.active_pattern] == 1 ||
            seq.content_type[seq.active_pattern] == 2)
        {
          APC_BUTTONS_RIGHT[5] = true;
          APC_BUTTONS_RIGHT[6] = true;
          APC_BUTTONS_RIGHT[7] = true;
        }
        APC_BUTTONS_RIGHT[0] = false;
        APC_BUTTONS_RIGHT[1] = false;
        APC_BUTTONS_RIGHT[3] = false;
        APC_BUTTONS_RIGHT[4] = false;
      }
    }
    else if ((inData1 > 7 && inData1 < 16) &&
             (seq.content_type[seq.active_pattern] == 0 ||
              seq.content_type[seq.active_pattern] == 3))
    {
      inChannel = drum_midi_channel;
      set_apc_pad_selection(inData1);
      APC_PREVIOUS_NOTE = inData1;
      apc_print_volume_pads();
      trigger_print_sample_or_step = -1;
      last_activeSample_selected_by_sample_pad = activeSample;
    }
    else if (inData1 < 24 && seq.content_type[seq.active_pattern] == 1)
    {
      set_apc_pad_selection(inData1);
      APC_PREVIOUS_NOTE = inData1;
      apc_print_volume_pads();
      trigger_print_sample_or_step = APC_TONAL_SCROLL_OFFSET + inData1;
    }
    else if (inData1 >= 64 - 16 && inData1 < 64)
    {
      apc_insert_pattern_step(inData1);
      if (APC_BUTTONS_RIGHT[0] || APC_BUTTONS_RIGHT[6] ||
          APC_BUTTONS_RIGHT[3] || APC_BUTTONS_RIGHT[4])
        inChannel = 99;
      trigger_print_sample_or_step = 1000 + inData1 - (64 - 16);
    }
    else if (inData1 > 23 && inData1 < 40)   // velocity step selector
    {
      inChannel = drum_midi_channel;
      set_apc_velocity_pad(inData1);
      if (APC_BUTTONS_RIGHT[3] || APC_BUTTONS_RIGHT[4])
        inChannel = 99;
    }
    else if (inData1 > (APC_MINI_BUTTON_BOTTOM_FIRST + 3) &&
             inData1 < (APC_MINI_BUTTON_BOTTOM_FIRST + 8))
    {
      apc_print_volume_pads();
    }
    else
    {
      inChannel = 99;
    }
    apc_out_channel = inChannel;
  }
}

#endif