#if defined APC

// ============================================================================
//  Akai APC Mini (Mk2, Mk1 with -D APC=1) for the sequencer
//
//  Ported from the MDTracker version to the unified sequencer. The pads work
//  as before; what they show and edit is now the sequencer's data:
//
//  PATTERN mode (sequencer page open)
//    rows 8 / 7   notes of 16 steps (1-8 / 9-16), around the tracker cursor
//                 of the pattern editor (steps 17-32 when the cursor is there)
//    rows 5 / 4   velocity of these steps
//    row 2        drum patterns: 8 drum samples to choose (scroll with arrows)
//    rows 1-3     tonal patterns: 24 notes to choose
//    row 1        drum patterns: volume of the 8 samples
//    faders 1-8   drum sample volume / pan / sends / pitch / filter / envelope
//                 (bottom buttons), or with the velocity buttons the velocity
//                 of steps 1-8 / 9-16
//    right        pattern up / down, start / stop, velocity rows, insert mode
//  SONG mode     (Shift + 2nd right button): the song grid, 8 tracks x 8 rows
//  MUTE MATRIX   (Shift + 3rd right button): 8 tracks with activity
//
//  The pattern is the one of the pattern editor (useqSel.pattern), new notes
//  go to its insert layer. Every edit takes an undo snapshot.
// ============================================================================

#include <Arduino.h>
#include "apc.h"
#include "config.h"
#include "drums.h"
#include "sequencer.h"
#include <LCDMenuLib2.h>
#ifdef ESP_DISPLAY
#include "esp32.h"
#elif defined RA_DISPLAY
#include "display/RA8875.h"
#else
#include "display/ILI9341_t3n.h"
#endif
#include "UI.h"
#include "sequencer/unified_seq_ui.h"
#include "sequencer/unified_seq_engine.h"
#include "sequencer/unified_seq_store.h"
#include "sequencer/unified_seq_transport.h"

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
extern void handleStart();
extern void handleStop();
extern bool global_edit_state;
extern void print_small_scaled_bar(uint8_t x, uint8_t y, int16_t input_value,
                                   int16_t limit_min, int16_t limit_max,
                                   int16_t selected_option, boolean show_bar,
                                   const char* zero_name = NULL);
extern LCDMenuLib2 LCDML;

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
static uint8_t  last_activeSample_selected_by_sample_pad;
static uint8_t  apc_trigger_print_source_selection_volume;

// ---------------------------------------------------------------------------
//  The pattern of the pattern editor
// ---------------------------------------------------------------------------
static inline uint8_t apc_pat(void) { return useqSel.pattern; }

// drum pattern (drum / slice view, or a LIVE pattern on a drum track) or tonal
FLASHMEM bool apc_pattern_is_drum(void)
{
  if (!useqStore.isReady()) return false;
  const uint8_t v = useqStore.header(apc_pat()).viewHint;
  if (v == USEQ_VIEW_DRUM || v == USEQ_VIEW_SLICE) return true;
  if (v == USEQ_VIEW_LIVE) return useq_dest_is_drum(useq_track_dest(useqStore.track(useqSel.track)));
  return false;
}

// first step of the 16 steps on the pads: the page of the tracker cursor
static uint8_t apc_page_base(void)
{
  return (uint8_t)((useq_patt_cursor_step() / 16) * 16);
}

// the event a pad step shows: in a drum pattern the selected sample first,
// else the first note-like event of the step in the editor's layers
static int32_t apc_step_event(uint8_t step)
{
  const uint8_t p = apc_pat();
  if (!useqStore.isReady() || step >= useqStore.header(p).length) return -1;
  const uint8_t mask = useq_patt_layer_mask();
  uint16_t first;
  const uint16_t cnt = useqStore.stepNotes(p, step, first);
  const UseqNote* n = useqStore.notes(p);
  int32_t any = -1;
  const bool drum = apc_pattern_is_drum();
  const uint8_t selNote = (activeSample < NUM_DRUMSET_CONFIG) ? drum_config[activeSample].midinote : 0;
  for (uint16_t i = first; i < first + cnt; i++) {
    const UseqNote& e = n[i];
    if (!((mask >> e.layer()) & 1) || !useq_kind_is_note(e.kind())) continue;
    if (drum) {
      if (e.kind() == USEQ_KIND_PITCHED_DRUM && selNote > 209 && e.aux == selNote - 210) return i;
      if (e.kind() == USEQ_KIND_NOTE && e.note == selNote) return i;
    }
    if (any < 0) any = i;
  }
  return any;
}

// remove note-like events of a step (in the editor's layers); true if any
static bool apc_clear_step(uint8_t step, int16_t onlyNote = -1, int16_t onlySample = -1)
{
  const uint8_t p = apc_pat(), mask = useq_patt_layer_mask();
  bool removed = false;
  for (;;) {
    uint16_t first;
    const uint16_t cnt = useqStore.stepNotes(p, step, first);
    const UseqNote* n = useqStore.notes(p);
    int32_t hit = -1;
    for (uint16_t i = first; i < first + cnt; i++) {
      const UseqNote& e = n[i];
      if (!((mask >> e.layer()) & 1) || !useq_kind_is_note(e.kind())) continue;
      if (onlySample >= 0 && !(e.kind() == USEQ_KIND_PITCHED_DRUM && e.aux == onlySample)) continue;
      if (onlyNote >= 0 && !(e.kind() == USEQ_KIND_NOTE && e.note == onlyNote)) continue;
      hit = i;
      break;
    }
    if (hit < 0) break;
    useqStore.removeNoteAt(p, (uint16_t)hit);
    removed = true;
  }
  return removed;
}

static void apc_play_step(uint8_t step)
{
  useq_preview_step(useqSel.track, apc_pat(), step, useq_patt_layer_mask());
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
  if (apc_scroll_message == false && apc_pattern_is_drum())
  {
    for (uint8_t i = 0; i < 8; i++)  // volume of the 8 drum samples
      sub_print_volume_pad(drum_config[APC_SAMPLE_SCROLL_OFFSET + i - 10].vol_max, i, 5);
  }
}

// One step on the grid:
//   notes   steps  1-8  -> row 8  (pads 56-63)
//   notes   steps  9-16 -> row 7  (pads 48-55)
//   vel     steps  1-8  -> row 5  (pads 32-39)
//   vel     steps  9-16 -> row 4  (pads 24-31)
FLASHMEM void apc_redraw_pattern_step(uint8_t step)
{
  if (APC_MODE != APC_PATTERN_EDITOR) return;
  if (apc_scroll_message != false)    return;
  if (step >= 16)                     return;

  const int32_t idx = apc_step_event((uint8_t)(apc_page_base() + step));
  const uint8_t note_pad = (step < 8) ? (uint8_t)(64 - 8 + step) : (uint8_t)(64 - 16 - 8 + step);
  const uint8_t vel_pad = (step < 8) ? (uint8_t)(64 - 32 + step) : (uint8_t)(64 - 32 - 8 - 8 + step);
  if (idx < 0) {
    apc(note_pad, 0, 6);
    apc(vel_pad, 0, 6);
    return;
  }
  const UseqNote& e = useqStore.notes(apc_pat())[idx];
  if (e.kind() == USEQ_KIND_PITCHED_DRUM) {
    apc(note_pad, 36, 6);                      // pitched sample
    sub_print_volume_pad(e.vel, vel_pad, 3);
  }
  else {
    apc(note_pad, e.note & 0x7F, 6);
    sub_print_volume_pad(e.vel, vel_pad, 45);
  }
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

  if (apc_pattern_is_drum())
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
    if (apc_pattern_is_drum())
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

// ---------------------------------------------------------------------------
//  Song mode and mute matrix
// ---------------------------------------------------------------------------
// the 8 tracks the APC shows: the group of 8 of the selected track
static uint8_t apc_track_base(void)
{
  return (uint8_t)((useqSel.track / 8) * 8);
}

FLASHMEM void apc_mute_matrix()
{
  if (APC_MODE != APC_MUTE_MATRIX || !useqStore.isReady()) return;
  // 8 tracks in 2 rows of 4: top pad = mute state, pad above = activity
  const uint8_t base = apc_track_base();
  uint8_t track_count = 0;
  for (uint8_t y = 0; y < 2; y++)
  {
    for (uint8_t x = 0; x < 4; x++)
    {
      const uint8_t t = (uint8_t)(base + track_count);
      const uint8_t padMute = (uint8_t)(64 - 16 + x * 2 - 8 * y * 3);
      const uint8_t padAct = (uint8_t)(64 - 8 + x * 2 - 8 * y * 3);
      if (t >= USEQ_NUM_TRACKS) { apc(padMute, 0, 6); apc(padAct, 0, 6); track_count++; continue; }
      const bool muted = useqStore.track(t).flags & USEQ_TRK_MUTE;
      apc(padMute, muted ? 1 : 78, 6);
      if (useq_ui_track_active(t)) {
        const bool drum = useq_dest_is_drum(useq_track_dest(useqStore.track(t)));
        apc(padAct, muted ? 2 : (drum ? 124 : 40), 6);
      }
      else
        apc(padAct, 0, 6);
      track_count++;
    }
  }
}

// 8 tracks (the group of the selected track) x 8 song rows around the cursor
FLASHMEM void apc_song()
{
  if (APC_MODE != APC_SONG || !useqStore.isReady()) return;
  const uint8_t base = apc_track_base();
  const uint8_t top = (uint8_t)((useqSel.row / 8) * 8);
  for (uint8_t x = 0; x < 8; x++)
  {
    for (uint8_t y = 0; y < 8; y++)
    {
      const uint8_t t = (uint8_t)(base + x), row = (uint8_t)(top + y);
      const uint8_t pad = (uint8_t)(64 - 8 + x - (y * 8));
      const bool cursor = t == useqSel.track && row == useqSel.row && global_edit_state == false;
      const uint8_t c = (t < USEQ_SONG_TRACKS && row < USEQ_SONG_ROWS) ? useqStore.songCell(row, t) : USEQ_NONE;
      if (c != USEQ_NONE)
        apc(pad, (uint8_t)((c * 3 + 1) & 0x7F), cursor ? 11 : 6);
      else
        apc(pad, cursor ? 5 : 0, cursor ? 11 : 6);
    }
  }
}

// ---------------------------------------------------------------------------
//  Periodic refresh (main loop)
// ---------------------------------------------------------------------------
static uint32_t apc_shown_key = 0xFFFFFFFFUL;    // what the pattern grid shows
static elapsedMillis apc_refresh_ms = 0;

FLASHMEM void apc_force_redraw(void) { apc_shown_key = 0xFFFFFFFFUL; }

/* Called cyclically from the Arduino loop() - not from MIDI interrupt. */
FLASHMEM void apc_trigger_print_in_lcd(void)
{
  if (apc_refresh_ms >= 50 && apc_scroll_message == false && useqStore.isReady())
  {
    apc_refresh_ms = 0;
    if (APC_MODE == APC_PATTERN_EDITOR)
    {
      // redraw when the pattern, its content, the 16-step page or the
      // selected drum sample changed (from the pads, the faders or the editor)
      uint32_t key = useqStore.version(apc_pat());
      key = key * 31u + apc_pat();
      key = key * 31u + apc_page_base();
      key = key * 31u + activeSample;
      key = key * 31u + useq_patt_layer_mask();
      if (key != apc_shown_key) {
        apc_shown_key = key;
        apc_redraw_pattern_all();
      }
    }
    else if (APC_MODE == APC_MUTE_MATRIX)
      apc_mute_matrix();
    else if (APC_MODE == APC_SONG)
    {
      static uint32_t songKey = 0;
      uint32_t key = (uint32_t)useqSel.row * 997u + useqSel.track * 31u + (global_edit_state ? 1 : 0);
      for (uint8_t y = 0; y < 8; y++)
        for (uint8_t x = 0; x < 8; x++) {
          const uint8_t t = (uint8_t)(apc_track_base() + x), row = (uint8_t)((useqSel.row / 8) * 8 + y);
          if (t < USEQ_SONG_TRACKS && row < USEQ_SONG_ROWS) key = key * 33u + useqStore.songCell(row, t);
        }
      if (key != songKey) { songKey = key; apc_song(); }
    }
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

  const bool drum = apc_pattern_is_drum();
  if (drum)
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
    if (!drum)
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

      // velocity of the step shown on this column (steps 1-8 or 9-16);
      // the grid follows through the pattern version (apc_trigger_print_in_lcd)
      if ((APC_BUTTONS_RIGHT[3] || APC_BUTTONS_RIGHT[4]) && useqStore.isReady())
      {
        const uint8_t step = (uint8_t)(apc_page_base() + (in1 - 48) + (APC_BUTTONS_RIGHT[4] ? 8 : 0));
        const int32_t idx = apc_step_event(step);
        if (idx >= 0)
          useqStore.setNoteVelocity(apc_pat(), (uint16_t)idx, in2 > 0 ? in2 : 1);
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
  if (!useqStore.isReady()) return;
  uint8_t input_step;
  if (inData1 >= 64 - 8)
    input_step = inData1 - 56;
  else
    input_step = inData1 - 48 + 8;
  const uint8_t p = apc_pat();
  const uint8_t step = (uint8_t)(apc_page_base() + input_step);
  if (step >= useqStore.header(p).length) return;   // past the pattern end

  if (APC_BUTTONS_RIGHT[6] || apc_shift_key)  // insert mode or shift-delete
  {
    const uint8_t layer = useq_patt_insert_layer();
    useqStore.snapshot(p);

    if (apc_shift_key)
    {
      apc_clear_step(step);                        // the step's notes go
    }
    else if (apc_pattern_is_drum())               // drum / slice
    {
      if (activeSample < NUM_DRUMSET_CONFIG &&
          drum_config[activeSample].midinote > 209)       // pitched sample
      {
        const uint8_t sample = (uint8_t)(drum_config[activeSample].midinote - 210);
        if (!apc_clear_step(step, -1, sample))      // not there yet: insert
        {
          const uint8_t pitch = (temp_int > 24 && temp_int < 128) ? (uint8_t)temp_int : 24;
          useqStore.insertNote(p, useq_make_note(step, 0, pitch, 100, USEQ_TICKS_PER_STEP, layer,
                                                 USEQ_KIND_PITCHED_DRUM, sample));
          apc_play_step(step);
        }
      }
      else if (activeSample < NUM_DRUMSET_CONFIG)         // normal sample: toggle
      {
        const uint8_t note = drum_config[activeSample].midinote;
        if (!apc_clear_step(step, note))
        {
          useqStore.insertNote(p, useq_make_note(step, 0, note, 120, USEQ_TICKS_PER_STEP, layer));
          apc_play_step(step);
        }
      }
    }
    else  // tonal instrument: one note per step
    {
      const int32_t idx = apc_step_event(step);
      const bool same = idx >= 0 && useqStore.notes(p)[idx].note == temp_int;
      if (temp_int == 109 || same)                  // 109: delete
      {
        apc_clear_step(step);
      }
      else if (temp_int >= 0 && temp_int < 128)
      {
        apc_clear_step(step);
        const bool chord = useqStore.header(p).viewHint == USEQ_VIEW_CHORD;
        useqStore.insertNote(p, chord
          ? useq_make_note(step, 0, (uint8_t)temp_int, 120, USEQ_TICKS_PER_STEP, layer, USEQ_KIND_CHORD,
                           useq_chord_aux(USEQ_CHORD_MAJOR, 3))
          : useq_make_note(step, 0, (uint8_t)temp_int, 120, USEQ_TICKS_PER_STEP, layer));
        apc_play_step(step);
      }
    }
    apc_force_redraw();
  }
  else  // edit mode: the tracker cursor goes to the step, sync APC scroll offsets
  {
    APC_BUTTONS_RIGHT[0] = true;
    APC_BUTTONS_RIGHT[1] = true;
    APC_BUTTONS_RIGHT[3] = false;
    APC_BUTTONS_RIGHT[4] = false;

    useq_patt_set_cursor_step(step);
    const int32_t idx = apc_step_event(step);
    if (idx >= 0 && useqStore.notes(p)[idx].kind() != USEQ_KIND_PITCHED_DRUM)
    {
      const int16_t note = useqStore.notes(p)[idx].note;
      const int16_t off = (input_step > 7) ? note - input_step : note - input_step - 8;
      if (off > 0)
      {
        if (apc_pattern_is_drum())
          APC_SAMPLE_SCROLL_OFFSET = (uint8_t)off;
        else
          APC_TONAL_SCROLL_OFFSET = (uint8_t)off;
      }
    }
    apc_print_volume_pads();
    apc_play_step(step);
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

      apc_force_redraw();
    }
  }
}

FLASHMEM void apc_print_pattern_number()
{
  snprintf_P(apc_scrolltext, sizeof(apc_scrolltext), PSTR("%02d"), apc_pat());
  apc_scroll_counter = 0;
  apc_scroll_message = 2;
}

FLASHMEM void check_and_clear_row3()
{
  if (apc_pattern_is_drum())  // drum or sliced
  {
    for (uint8_t i = 0; i < 8; i++)
      apc(16 + i, 0, 6);
  }
}

// pattern up / down: the pattern editor follows (useqSel.pattern)
FLASHMEM void apc_pattern_change(uint8_t inData1)
{
  int16_t p = apc_pat();
  if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_UP)
    p = constrain(p + 1, 0, USEQ_USER_PATTERNS - 1);
  else if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_DOWN)
    p = constrain(p - 1, 0, USEQ_USER_PATTERNS - 1);
  useqSel.pattern = (uint8_t)p;

  if (apc_pattern_is_drum())  // drum or sliced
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
  apc_force_redraw();
}

// ---------------------------------------------------------------------------
//  The sequencer page opens / closes (unified_seq_ui.cpp)
// ---------------------------------------------------------------------------
FLASHMEM void apc_sequencer_page_opened(void)
{
  if (APC_MODE == APC_OFF)
    APC_MODE = APC_PATTERN_EDITOR;
  if (APC_MODE == APC_PATTERN_EDITOR)
  {
    if (apc_scroll_message == false)
      apc_clear_grid();
    apc_print_right_buttons();
    apc_set_bottom_button((int8_t)APC_EDIT_VOLUME);
    apc_print_volume_pads();
    print_apc_source_selection_pads();
  }
  apc_force_redraw();
}

FLASHMEM void apc_sequencer_page_closed(void)
{
  APC_MODE = APC_OFF;
  apc_clear_grid();
  apc_clear_right_buttons();
  apc_clear_bottom_buttons();
}

FLASHMEM void apc_NoteOn(byte inChannel, byte inData1, byte inData2)
{
  if (inData1 == APC_MINI_BUTTON_RIGHT_SEQ_START_STOP && !apc_shift_key)
  {
    if (!seq_any_running())
      handleStart();
    else
      handleStop();
  }

  if (inData1 == APC_MINI_BUTTON_RIGHT_PATTERN_EDITOR && apc_shift_key)
  {
    APC_MODE = APC_PATTERN_EDITOR;
    apc_clear_grid();
    apc_print_right_buttons();
    apc_force_redraw();
    apc_print_volume_pads();
    print_apc_source_selection_pads();
    apc_set_bottom_button((int8_t)APC_EDIT_VOLUME);
  }
  else if (inData1 == APC_MINI_BUTTON_RIGHT_SONG_EDITOR && apc_shift_key)
  {
    APC_MODE = APC_SONG;
    apc_clear_grid();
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
      // the mute pads of the 8 tracks (group of the selected track)
      uint8_t pad_count = 0;
      for (uint8_t y = 0; y < 2; y++)
      {
        for (uint8_t x = 0; x < 4; x++)
        {
          const uint8_t t = (uint8_t)(apc_track_base() + pad_count);
          if (inData1 == 64 - 16 + x * 2 - 8 * y * 3 && t < USEQ_NUM_TRACKS)
          {
            const bool muted = useqStore.track(t).flags & USEQ_TRK_MUTE;
            useqEngine.requestMute(t, !muted, USEQ_MUTE_NOW);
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
      if (apc_pattern_is_drum())
        APC_SAMPLE_SCROLL_OFFSET++;
      else
        APC_TONAL_SCROLL_OFFSET++;
      inChannel = 99;
    }
    else if (inData1 == APC_MINI_BUTTON_BOTTOM_SAMPLE_M1)
    {
      if (apc_pattern_is_drum())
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
      if (apc_pattern_is_drum())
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
      if (apc_pattern_is_drum())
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
          (APC_BUTTONS_RIGHT[6] && (!apc_pattern_is_drum())))
      {
        APC_BUTTONS_RIGHT[5] = false;
        APC_BUTTONS_RIGHT[6] = false;
        APC_BUTTONS_RIGHT[7] = false;
      }
      else if ((APC_PREVIOUS_NOTE != 254) ||
               (!apc_pattern_is_drum()))
      {
        if (inData1 == APC_MINI_BUTTON_RIGHT_ENABLE_PADSEL)
          APC_BUTTONS_RIGHT[6] = true;

        if (!apc_pattern_is_drum())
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
             (apc_pattern_is_drum()))
    {
      inChannel = drum_midi_channel;
      set_apc_pad_selection(inData1);
      APC_PREVIOUS_NOTE = inData1;
      apc_print_volume_pads();
      apc_force_redraw();
      last_activeSample_selected_by_sample_pad = activeSample;
    }
    else if (inData1 < 24 && !apc_pattern_is_drum())
    {
      set_apc_pad_selection(inData1);
      APC_PREVIOUS_NOTE = inData1;
      apc_print_volume_pads();
    }
    else if (inData1 >= 64 - 16 && inData1 < 64)
    {
      apc_insert_pattern_step(inData1);
      if (APC_BUTTONS_RIGHT[0] || APC_BUTTONS_RIGHT[6] ||
          APC_BUTTONS_RIGHT[3] || APC_BUTTONS_RIGHT[4])
        inChannel = 99;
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
